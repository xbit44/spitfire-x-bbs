void retention_fault_checks(const std::filesystem::path& root,sfx::test::FakeStoragePathPolicy& policy){
    check(sfx::test::install_sqlite_write_fault_vfs("section8c-retention-io"),"retention scoped physical write fault VFS");
    try{
        auto s=options(root/"section8c-retention-io");s.busy.sqlite_timeout=std::chrono::milliseconds(20);s.busy.transaction_deadline=std::chrono::milliseconds(100);s.busy.maximum_attempts=1;
        auto retention_now = std::chrono::steady_clock::time_point{};
        s.retention_now = [&retention_now] { return retention_now; };
        db::SqliteStorage store(s,policy);const auto file=s.data_directory/"SFX.DB";
        check(store.start().succeeded() && store.shutdown().succeeded(),"retention fault fixture bootstrap");seed(file);check(store.start().succeeded(),"retention fault fixture ready");
        app::MessageActor alice{id(2),2,1,1};unsigned operation=24000;
        for(unsigned n=0;n<100;++n)check(bool(store.commit_message(request(store,alice,{app::MessageKind::public_echo,{2},{},{}},operation++))),"fault fixture posts");
        retention_policy(store,{2},{1,{}},operation++);const auto run_id=id(operation++);
        check(bool(store.begin_message_retention({true,{}},run_id)),"fault run begins");
        check(!store.begin_message_retention({true,{}},id(operation++)) && !store.check_message_integrity({true,{}},id(operation++),{}),"no overlapping manual/scheduled/check work");
        // Notices is an empty captured area, then Chat has eligible messages.
        const auto first=store.message_retention_batch({true,{}},run_id,1,{});check(bool(first) && first.value->removed_public==0,"empty area batch captured");
        {internal::SqliteConnection held(file,SQLITE_OPEN_READWRITE,std::chrono::milliseconds(100),false);held.exec("BEGIN IMMEDIATE","real controlled competing writer");
            const auto busy=store.message_retention_batch({true,{}},run_id,2,{});check(!busy && busy.status.code==app::StorageErrorCode::busy,"contention fails bounded without dropping locks");held.exec("ROLLBACK","release test writer only");}
        check(scalar(file,"SELECT count(*) FROM sfx_local_messages")==100,"busy does not mutate candidates");
        unsigned polls{};const auto cancelled=store.message_retention_batch({true,{}},run_id,2,[&]{return ++polls>=37;});
        check(!cancelled && scalar(file,"SELECT count(*) FROM sfx_local_messages")==100 && scalar(file,"SELECT count(*) FROM sfx_message_delete_scope")==0,"in-batch cancellation rolls back all uncommitted work/scopes");
        check(store.message_maintenance_run({true,{}},run_id).value->removed_public==0,"cancelled work is not optimistic count");
        unsigned tries=0,waited=0;
        const auto committed=app::run_retention_slice([&]{
            ++tries;
            return store.message_retention_batch({true,{}},run_id,2,[&]{
                if(tries==1)retention_now+=std::chrono::milliseconds(app::kMessageRetentionSqlBudgetMillis);
                return false;
            });
        },[]{return false;},[&](unsigned ms){
            waited+=ms;
            check(scalar(file,"SELECT count(*) FROM sfx_local_messages")==100 &&
                  scalar(file,"SELECT count(*) FROM sfx_message_delete_scope")==0,
                  "rolled back before retrying same sequence");
        });
        check(tries==2 && waited==5,"one forced expiry then one bounded retry");
        if(!committed){std::cerr<<"retention commit code="<<static_cast<unsigned>(committed.status.code)<<" operation="<<committed.status.operation<<"\n";}
        check(bool(committed) && committed.value->removed_public==32,"next explicit batch commits bounded32");

        // Advance the clock during the deadline case, then let it stand still
        // so the following case exercises the real SQLite WAL write.
        const auto expired = store.message_retention_batch({true, {}}, run_id, 3, [&retention_now] {
            retention_now += std::chrono::milliseconds(app::kMessageRetentionSqlBudgetMillis);
            return false;
        });
        check(!expired && expired.status.code == app::StorageErrorCode::busy &&
            expired.status.operation == "message_maintenance_deadline",
            "retention reports deadline expiry independently of contention and cancellation");
        const auto after_deadline = store.message_maintenance_run({true, {}}, run_id);
        check(after_deadline && after_deadline.value->removed_public == 32 &&
            scalar(file, "SELECT count(*) FROM sfx_local_messages") == 68 &&
            scalar(file, "SELECT count(*) FROM sfx_message_delete_scope") == 0,
            "deadline preserves earlier work and leaves the same batch eligible for explicit retry");

        tries=waited=0;
        const auto deadline=[&]{++tries;return expired;};
        const auto exhausted=app::run_retention_slice(deadline,[]{return false;},[&](unsigned ms){
            check(ms==(5U<<(tries-1)),"bounded deadline backoff");waited+=ms;
        });
        check(!exhausted && tries==4 && waited==35,"deadline exhaustion stops at four attempts");
        tries=waited=0;
        check(!app::run_retention_slice(deadline,[&]{return waited!=0;},[&](unsigned ms){waited+=ms;}) &&
              tries==1 && waited==5,"cancellation while waiting prevents another slice");
        tries=0;
        check(!app::run_retention_slice(deadline,[]{return true;},[](unsigned){check(false,"unexpected wait");}) &&
              tries==1,"cancel before backoff does not sleep");
        sfx::test::inject_next_sqlite_wal_write_fault(SQLITE_FULL);
        tries=0;
        const auto full=app::run_retention_slice([&]{
            ++tries;return store.message_retention_batch({true,{}},run_id,3,{});
        },[]{return false;},[](unsigned){check(false,"disk full must not retry");});
        check(tries==1,"physical failure ends bounded attempt immediately");
        const auto pending_fault = sfx::test::pending_sqlite_write_fault();
        const bool failed_at_wal_write = !full && full.status.code == app::StorageErrorCode::full && pending_fault == SQLITE_OK;
        if (!failed_at_wal_write) {
            std::cerr << "retention WAL fault: status=" << static_cast<unsigned>(full.status.code)
                << " operation=" << full.status.operation << " pending=" << pending_fault << '\n';
        }
        check(failed_at_wal_write, "SQLite WAL write consumes the injected disk-full fault and returns full");
        check(scalar(file,"SELECT count(*) FROM sfx_local_messages")==68 && scalar(file,"SELECT count(*) FROM sfx_message_purged_receipts")==32 && scalar(file,"SELECT count(*) FROM sfx_message_delete_scope")==0,"physical failure rolls back current batch, preserves earlier committed32");
        const auto finish=store.finish_message_retention({true,{}},run_id,app::MessageMaintenanceOutcome::failed,app::MessageMaintenanceReason::storage_failure);
        check(bool(finish) && finish.value->outcome==app::MessageMaintenanceOutcome::partial && finish.value->removed_public==32,"partial failure honestly reports committed totals");
        const auto replay=store.begin_message_retention({true,{}},run_id);check(bool(replay) && replay.value->replayed && replay.value->outcome==app::MessageMaintenanceOutcome::partial,"old run receipt never resumes/purges again");
        check(scalar(file,"SELECT count(*) FROM sfx_local_messages")==68,"failure has no immediate automatic retry");
        check(run_retention(store,operation++).removed_public==67,"next explicitly requested run reevaluates current data");
        const auto stale_id=id(operation++);check(bool(store.begin_message_retention({true,{}},stale_id)),"policy-change fixture begins");
        retention_policy(store,{2},{{},{}},operation++);
        for(std::int64_t seq=1;seq<=3;++seq)check(bool(store.message_retention_batch({true,{}},stale_id,seq,{})),"stale captured policy skips without substitution");
        const auto changed=store.finish_message_retention({true,{}},stale_id,app::MessageMaintenanceOutcome::skipped,app::MessageMaintenanceReason::policy_changed);
        check(bool(changed) && changed.value->removed_public==0 && changed.value->reason==app::MessageMaintenanceReason::policy_changed,"captured changed policy reports skipped, not success");
        const auto interrupted=id(operation++);check(bool(store.begin_message_retention({true,{}},interrupted)),"unfinished fixture run begins");
        check(store.shutdown().succeeded() && store.start().succeeded() && store.recover_interrupted_message_maintenance({true,{}}).succeeded(),"startup records interruption without executing retention");
        check(store.message_maintenance_run({true,{}},interrupted).value->outcome==app::MessageMaintenanceOutcome::interrupted && scalar(file,"SELECT count(*) FROM sfx_local_messages")==1,"restart never replays old destructive work");
        for(unsigned n=0;n<35;++n)check(run_retention(store,operation++).removed_public==0,"bounded quiet success history");
        const auto history=store.message_maintenance_history({true,{}},app::MessageMaintenanceKind::retention);
        check(bool(history) && history.value->size()==32,"retained details/history bounded32");
        check(store.begin_message_retention({true,{}},run_id).value->replayed && scalar(file,"SELECT count(*) FROM sfx_local_messages")==1,"pruned details retain minimal token reconciliation, no renewed purge");
        check(!store.begin_message_retention({false,alice},id(operation++)),"ordinary caller denied maintenance authority");
        // Stall the preceding receipt on the real writer, then put a post on
        // each side of an expiring slice in the very same queue drain.
        for(unsigned i=0;i<40;++i)
            check(bool(store.commit_message(request(store,alice,{app::MessageKind::public_echo,{2},{},{}},operation++))),"shared write seed");
        retention_policy(store,{2},{1,{}},operation++);
        const auto overlap=id(operation++);
        check(bool(store.begin_message_retention({true,{}},overlap)),"shared run begins");
        const auto left=request(store,alice,{app::MessageKind::public_echo,{2},{},{}},operation++);
        const auto right=request(store,alice,{app::MessageKind::public_echo,{2},{},{}},operation++);
        std::atomic<bool> parked{false},release{false};
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        auto pause=[&]{std::this_thread::sleep_for(std::chrono::milliseconds(1));};
        auto hold=std::async(std::launch::async,[&]{
            return store.message_retention_batch({true,{}},overlap,1,[&]{
                parked=true;
                while(!release && std::chrono::steady_clock::now()<until)pause();
                return !release.load();
            });
        });
        while(!parked && std::chrono::steady_clock::now()<until)pause();
        auto queued=[&](std::size_t n) {
            while(store.health().queued_operations<n && std::chrono::steady_clock::now()<until)pause();
            return store.health().queued_operations==n;
        };
        auto post1=std::async(std::launch::async,[&]{return store.commit_message(left);});
        const bool first_waiting=queued(1);
        app::RetentionAttempt report;
        auto miss=std::async(std::launch::async,[&]{
            return store.message_retention_batch({true,{}},overlap,2,[&]{
                retention_now+=std::chrono::milliseconds(app::kMessageRetentionSqlBudgetMillis);
                return false;
            },&report);
        });
        const bool second_waiting=queued(2);
        auto post2=std::async(std::launch::async,[&]{return store.commit_message(right);});
        const bool both_waiting=queued(3);
        release=true;
        const auto held_batch=hold.get();
        const auto left_saved=post1.get();
        const auto aborted=miss.get();
        const auto right_saved=post2.get();
        check(held_batch && first_waiting && second_waiting && both_waiting,"two posts straddle timed work in one writer drain");
        check(!aborted && aborted.status.operation=="message_maintenance_deadline" && report.limit()==32,"interrupted request alone fails");
        check(left_saved && right_saved && !(left_saved.value->id==right_saved.value->id) &&
              scalar(file,"SELECT count(*) FROM sfx_local_messages")==43,"both neighboring saves survive the interruption");
        const auto left_again=store.commit_message(left),right_again=store.commit_message(right);
        check(left_again && right_again && left_again.value->id==left_saved.value->id &&
            right_again.value->id==right_saved.value->id && scalar(file,"SELECT count(*) FROM sfx_local_messages")==43,
            "replaying both acknowledgements cannot duplicate posts");
        unsigned index=0;
        auto reduced=app::run_retention_slice([&]{
            app::RetentionAttempt info;
            info.retry=index++;
            auto part=store.message_retention_batch({true,{}},overlap,2,[&]{
                if(index<4)retention_now+=std::chrono::milliseconds(app::kMessageRetentionSqlBudgetMillis);
                return false;
            },&info);
            check(info.limit()==(32U>>(index-1)),"only the retry quantum shrinks");
            return part;
        },[]{return false;},[](unsigned){});
        check(reduced && index==4 && reduced.value->removed_public==4 &&
            scalar(file,"SELECT count(*) FROM sfx_local_messages")==39,"fourth attempt commits only four");
        const auto replay_small=store.message_retention_batch({true,{}},overlap,2,{});
        check(replay_small && replay_small.value->replayed && replay_small.value->removed_public==4,
            "larger replay cannot advance reduced sequence");
        check(bool(store.finish_message_retention({true,{}},overlap,app::MessageMaintenanceOutcome::interrupted,
            app::MessageMaintenanceReason::cancelled)),"finish overlap run");
        check(store.shutdown().succeeded(),"retention fault fixture stopped");
    }catch(...){sfx::test::inject_next_sqlite_write_fault(SQLITE_OK);sfx::test::uninstall_sqlite_write_fault_vfs();throw;}
    sfx::test::uninstall_sqlite_write_fault_vfs();
}
