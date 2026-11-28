namespace ftn_work_detail {
namespace app=sfx::application;
bool owner(const app::MessageConfigurationActor& a){return a.installation_owner&&!a.caller;}
bool reason(std::string_view value){if(value.size()>64)return false;for(char c:value)if((c<'a'||c>'z')&&(c<'0'||c>'9')&&c!='_')return false;return true;}
template<std::size_t N>std::array<std::uint8_t,N> bytes(SqliteStatement& q,int column){const auto v=q.blob(column);if(v.size()!=N)file_detail::corrupt();std::array<std::uint8_t,N> out{};std::copy(v.begin(),v.end(),out.begin());return out;}
app::Identifier128 identifier(SqliteStatement& q,int column){app::Identifier128 id;if(!q.is_null(column))id.bytes=bytes<16>(q,column);return id;}
bool same(const app::FtnDigest& a,const app::FtnDigest& b){return sodium_memcmp(a.data(),b.data(),a.size())==0;}
app::FtnIngressReceipt ingress(SqliteStatement& q){
    app::FtnIngressReceipt r;r.id=identifier(q,0);r.identity=bytes<32>(q,1);r.network=q.text(2);r.link=q.text(3);r.proof=static_cast<app::FtnIngressProof>(q.int64(4));r.outbound=q.boolean(5);r.session=identifier(q,6);r.configuration_revision=q.int64(7);r.file.name=q.text(8);r.file.size=static_cast<std::uint64_t>(q.int64(9));r.file.timestamp=static_cast<std::uint64_t>(q.int64(10));r.received=static_cast<std::uint64_t>(q.int64(11));r.file.offset=r.received;if(!q.is_null(12))r.digest=bytes<32>(q,12);r.state=static_cast<app::FtnIngressState>(q.int64(13));r.reason=q.text(14);r.external_session_authenticated=q.boolean(15);return r;
}
constexpr const char* ingress_columns="receipt_id,identity_hash,network,link,proof,outbound,session_id,configuration_revision,wire_name,declared_size,wire_time,received_bytes,content_sha256,state,reason,external_session_authenticated";
app::FtnOutboundJob job(SqliteStatement& q){
    app::FtnOutboundJob j;j.id=identifier(q,0);j.operation=identifier(q,1);j.ordinal=static_cast<std::uint16_t>(q.int64(2));j.network=q.text(3);j.link=q.text(4);j.kind=static_cast<app::FtnOutboundKind>(q.int64(5));j.flavor=static_cast<app::FtnMailFlavor>(q.int64(6));j.file.name=q.text(7);j.file.size=static_cast<std::uint64_t>(q.int64(8));j.file.timestamp=static_cast<std::uint64_t>(q.int64(9));j.digest=bytes<32>(q,10);j.state=static_cast<app::FtnOutboundState>(q.int64(11));j.claim=identifier(q,12);j.generation=identifier(q,13);j.attempts=static_cast<std::uint32_t>(q.int64(14));j.reason=q.text(15);return j;
}
constexpr const char* job_columns="job_id,operation_id,ordinal,network,link,kind,flavor,wire_name,size,wire_time,content_sha256,state,claim_id,generation,attempts,reason";
const app::FtnLink& link(const app::FtnConfiguration& c,std::string_view network,std::string_view code,bool outbound,bool check_direction=true){
    const auto n=std::find_if(c.networks.begin(),c.networks.end(),[&](const auto& value){return ftn_detail::same(value.code,std::string(network));});
    const auto l=std::find_if(c.links.begin(),c.links.end(),[&](const auto& value){return ftn_detail::same(value.network,std::string(network))&&ftn_detail::same(value.code,std::string(code));});
    if(n==c.networks.end()||!n->enabled||l==c.links.end()||!l->enabled||(check_direction&&(outbound?!app::ftn_outbound(*l):!app::ftn_inbound(*l))))message_detail::unavailable();
    return *l;
}
const app::FtnNetwork& network(const app::FtnConfiguration& c,std::string_view code){const auto at=std::find_if(c.networks.begin(),c.networks.end(),[&](const auto& n){return ftn_detail::same(n.code,std::string(code));});if(at==c.networks.end())message_detail::unavailable();return *at;}
bool valid_job(const app::FtnOutboundJob& j){return (j.echo_tag.empty()||app::valid_ftn_echo_tag(j.echo_tag))&&j.id.valid()&&j.operation.valid()&&j.ordinal<4096&&app::valid_ftn_code(j.network)&&app::valid_ftn_code(j.link)&&static_cast<unsigned>(j.kind)<=2&&static_cast<unsigned>(j.flavor)<=2&&!app::format_binkp_file(j.file,false).empty()&&!j.file.offset&&!j.file.request_offset&&j.state==app::FtnOutboundState::queued&&!j.claim.valid()&&!j.generation.valid()&&!j.attempts&&j.reason.empty();}
void queue(sqlite3* db,const app::FtnConfiguration& c,const std::vector<app::FtnOutboundJob>& jobs,std::int64_t now){
    for(const auto& j:jobs){const auto& l=link(c,j.network,j.link,true);const auto& n=network(c,l.network);
        const auto query=std::string("SELECT ")+job_columns+" FROM sfx_ftn_outbound WHERE job_id=?1 OR (operation_id=?2 AND network=?3 AND link=?4 AND ordinal=?5)";SqliteStatement prior(db,query.c_str(),"reconcile exact FTN outbound intent");prior.bind(1,j.id);prior.bind(2,j.operation);prior.bind(3,n.code);prior.bind(4,l.code);prior.bind(5,j.ordinal);
        if(prior.row()){SqliteStatement tag(db,"SELECT echo_tag FROM sfx_ftn_job_echoes WHERE job_id=?1","reconcile immutable echo association");tag.bind(1,j.id);const auto saved_tag=tag.row()?tag.text(0):std::string{};if(saved_tag!=j.echo_tag)message_detail::conflict();const auto old=job(prior);if(old.id.bytes!=j.id.bytes||old.operation.bytes!=j.operation.bytes||old.ordinal!=j.ordinal||!ftn_detail::same(old.network,n.code)||!ftn_detail::same(old.link,l.code)||old.kind!=j.kind||old.flavor!=j.flavor||!app::same_binkp_file(old.file,j.file)||!same(old.digest,j.digest)||prior.row())message_detail::conflict();continue;}
        {SqliteStatement capacity(db,"SELECT count(*) FROM sfx_ftn_outbound WHERE state NOT IN(3,5)","bound durable pending FTN intents");if(!capacity.row()||capacity.int64(0)>=65536)throw StorageFailure(app::StorageErrorCode::backpressure,"FTN outbound queue full",SQLITE_BUSY);}
        SqliteStatement insert(db,"INSERT INTO sfx_ftn_outbound VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,0,NULL,NULL,0,'',?12,?12)","commit immutable owned outbound artifact intent");insert.bind(1,j.id);insert.bind(2,j.operation);insert.bind(3,j.ordinal);insert.bind(4,n.code);insert.bind(5,l.code);insert.bind(6,static_cast<std::int64_t>(j.kind));insert.bind(7,static_cast<std::int64_t>(j.flavor));insert.bind(8,j.file.name);insert.bind(9,static_cast<std::int64_t>(j.file.size));insert.bind(10,static_cast<std::int64_t>(j.file.timestamp));insert.bind(11,j.digest);insert.bind(12,now);insert.step();if(!j.echo_tag.empty()){SqliteStatement tag(db,"INSERT INTO sfx_ftn_job_echoes VALUES(?1,?2)","retain echo-only pause association");tag.bind(1,j.id);tag.bind(2,j.echo_tag);tag.step();}
    }
}
}
application::StorageResult<application::FtnIngressReceipt> SqliteAccountRepository::begin_ftn_ingress(const application::MessageConfigurationActor& a,const application::FtnIngressReceipt& r){
    namespace app=application;using Result=app::FtnIngressReceipt;
    if(!ftn_work_detail::owner(a)||!r.id.valid()||!r.session.valid()||r.configuration_revision<1||!app::valid_ftn_leaf_name(r.file.name)||r.file.size>app::kFtnTransferMaximumBytes||r.file.timestamp>UINT32_MAX||r.received||r.state!=app::FtnIngressState::partial||static_cast<unsigned>(r.proof)>6||(r.external_session_authenticated&&(r.proof!=app::FtnIngressProof::external_packet||r.outbound)))return read_failure<Result>(invalid("validate host FTN ingress context"));
    const auto now=impl_->message_utc_now_?impl_->message_utc_now_():0;
    return impl_->write_result<Result>("begin or resume durable FTN ingress",8192,[a,r,now](sqlite3* db,std::optional<Result>& out){
        message_detail::config_authority(db,a);const auto c=ftn_detail::config(db);if(c.settings.mode==app::FtnMailerMode::disabled||r.configuration_revision!=c.revision)message_detail::conflict();
        if(r.proof==app::FtnIngressProof::nonsecure){if(!c.settings.allow_direct_local_netmail||!r.link.empty()||!r.network.empty())message_detail::unavailable();}
        else{if(!app::valid_ftn_code(r.network)||!app::valid_ftn_code(r.link))message_detail::unavailable();const auto& link=ftn_work_detail::link(c,r.network,r.link,r.outbound,r.proof!=app::FtnIngressProof::external_packet);
            switch(r.proof){
                case app::FtnIngressProof::inbound_cram:if(r.outbound||link.credentials.session.empty())message_detail::unavailable();break;
                case app::FtnIngressProof::inbound_legacy:if(r.outbound||link.credentials.session.empty()||!link.allow_legacy_plain_auth)message_detail::unavailable();break;
                case app::FtnIngressProof::inbound_tcp:if(r.outbound||!link.credentials.session.empty())message_detail::unavailable();break;
                case app::FtnIngressProof::outbound_verified_tls:case app::FtnIngressProof::outbound_tcp:if(!r.outbound)message_detail::unavailable();break;
                case app::FtnIngressProof::external_packet:if(r.external_session_authenticated&&(c.settings.mode!=app::FtnMailerMode::external_binkd))message_detail::unavailable();break;
                default:message_detail::unavailable();
            }}
        const auto query=std::string("SELECT ")+ftn_work_detail::ingress_columns+" FROM sfx_ftn_ingress WHERE identity_hash=?1";SqliteStatement prior(db,query.c_str(),"find same scoped durable transfer");prior.bind(1,r.identity);Result result;
        if(prior.row()){result=ftn_work_detail::ingress(prior);if(!app::same_binkp_file(result.file,r.file)||result.network!=r.network||result.link!=r.link||result.proof!=r.proof||result.outbound!=r.outbound||result.external_session_authenticated!=r.external_session_authenticated)message_detail::conflict();}
        else{
            {SqliteStatement capacity(db,"SELECT count(*) FROM sfx_ftn_ingress WHERE state IN(0,1,2)","bound durable partial/received FTN custody");if(!capacity.row()||capacity.int64(0)>=4096)throw StorageFailure(app::StorageErrorCode::backpressure,"FTN inbound custody full",SQLITE_BUSY);}
            SqliteStatement insert(db,"INSERT INTO sfx_ftn_ingress VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,0,NULL,0,'',?12,?12,?13)","reserve private FTN ingress receipt");insert.bind(1,r.id);insert.bind(2,r.identity);insert.bind(3,r.network);insert.bind(4,r.link);insert.bind(5,static_cast<std::int64_t>(r.proof));insert.bind(6,r.outbound);insert.bind(7,r.session);insert.bind(8,r.configuration_revision);insert.bind(9,r.file.name);insert.bind(10,static_cast<std::int64_t>(r.file.size));insert.bind(11,static_cast<std::int64_t>(r.file.timestamp));insert.bind(12,now);insert.bind(13,r.external_session_authenticated);insert.step();result=r;
        }
        {SqliteStatement prior_proof(db,"SELECT proof,configuration_revision,external_session_authenticated FROM sfx_ftn_ingress_sessions WHERE receipt_id=?1 AND session_id=?2","reconcile immutable ingress-session proof");prior_proof.bind(1,result.id);prior_proof.bind(2,r.session);if(prior_proof.row()&&(prior_proof.int64(0)!=static_cast<std::int64_t>(r.proof)||prior_proof.int64(1)!=r.configuration_revision||prior_proof.boolean(2)!=r.external_session_authenticated))message_detail::conflict();}
        SqliteStatement proof(db,"INSERT INTO sfx_ftn_ingress_sessions VALUES(?1,?2,?3,?4,?5,?6,?7) ON CONFLICT(receipt_id,session_id) DO NOTHING","record exact direction/method session proof at resume");proof.bind(1,result.id);proof.bind(2,r.session);proof.bind(3,static_cast<std::int64_t>(r.proof));proof.bind(4,r.configuration_revision);proof.bind(5,static_cast<std::int64_t>(result.received));proof.bind(6,now);proof.bind(7,r.external_session_authenticated);proof.step();out=std::move(result);return SQLITE_OK;
    });
}
application::StorageResult<application::FtnIngressReceipt> SqliteAccountRepository::ftn_ingress_receipt(const application::MessageConfigurationActor& a,const application::Identifier128& id){
    using Result=application::FtnIngressReceipt;if(!ftn_work_detail::owner(a)||!id.valid())return read_failure<Result>(invalid("validate private ingress receipt lookup"));
    return impl_->readers_.read<Result>("read exact retained ingress identity",[a,id](sqlite3* db){message_detail::config_authority(db,a);const auto sql=std::string("SELECT ")+ftn_work_detail::ingress_columns+" FROM sfx_ftn_ingress WHERE receipt_id=?1";SqliteStatement q(db,sql.c_str(),"retrieve original custody rather than re-pairing a publication");q.bind(1,id);if(!q.row())message_detail::unavailable();return ftn_work_detail::ingress(q);});
}
application::StorageStatus SqliteAccountRepository::advance_ftn_ingress(const application::MessageConfigurationActor& a,const application::Identifier128& id,std::uint64_t expected,std::uint64_t received,std::optional<application::FtnDigest> digest,application::FtnIngressState state,std::string_view reason){
    namespace app=application;if(!ftn_work_detail::owner(a)||!id.valid()||received<expected||received>app::kFtnTransferMaximumBytes||static_cast<unsigned>(state)>4||!ftn_work_detail::reason(reason))return invalid("validate durable ingress transition");const auto now=impl_->message_utc_now_?impl_->message_utc_now_():0;
    const auto result=impl_->write_result<bool>("advance durable ingress custody",4096,[a,id,expected,received,digest,state,why=std::string(reason),now](sqlite3* db,std::optional<bool>& out){
        message_detail::config_authority(db,a);const auto query=std::string("SELECT ")+ftn_work_detail::ingress_columns+" FROM sfx_ftn_ingress WHERE receipt_id=?1";SqliteStatement prior(db,query.c_str(),"verify exact durable receipt transition");prior.bind(1,id);if(!prior.row())message_detail::unavailable();const auto old=ftn_work_detail::ingress(prior);const bool had_digest=!prior.is_null(12);
        const bool partial=state==app::FtnIngressState::partial,held=state==app::FtnIngressState::held;
        if(received>old.file.size||(partial&&digest)||(!partial&&!held&&(!digest||received!=old.file.size)))message_detail::conflict();
        if(old.received==received&&old.state==state&&old.reason==why&&had_digest==digest.has_value()&&(!digest||ftn_work_detail::same(old.digest,*digest))){out=true;return SQLITE_OK;}
        if(old.reason==app::kFtnMissingCollisionOriginalAcknowledged)message_detail::conflict();
        if(old.received!=expected||old.state==app::FtnIngressState::processed||(had_digest&&(!digest||!ftn_work_detail::same(old.digest,*digest)))||(old.state!=app::FtnIngressState::partial&&partial))message_detail::conflict();
        if(why==app::kFtnMissingCollisionOriginalAcknowledged){
            if(!held||old.state!=app::FtnIngressState::held||old.reason!=app::kFtnMessageIdCollision||
                !app::ftn_message_wire_name(old.file.name)||old.network.empty()||!had_digest||
                !digest||received!=old.received||received!=old.file.size)message_detail::conflict();
            SqliteStatement eligible(db,
                "SELECT EXISTS(SELECT 1 FROM sfx_ftn_processing_owners o JOIN sfx_ftn_ingress_native n USING(receipt_id) "
                "WHERE o.receipt_id=?1 AND o.kind=0 AND o.owner_id=?1 AND n.checkpoint_bytes=?2 AND n.prefix_sha256=?3) "
                "AND NOT EXISTS(SELECT 1 FROM sfx_ftn_reprocess_requests WHERE ingress_id=?1 AND finished=0) "
                "AND NOT EXISTS(SELECT 1 FROM sfx_ftn_tic_rejections WHERE ingress_id=?1) "
                "AND NOT EXISTS(SELECT 1 FROM sfx_ftn_tic_retries WHERE ingress_id=?1) "
                "AND EXISTS(SELECT 1 FROM sfx_ftn_held_messages WHERE ingress_id=?1 AND reason=?4), "
                "EXISTS(SELECT 1 FROM sfx_ftn_held_messages h WHERE h.ingress_id=?1 "
                "AND h.reason NOT IN (?4,'ftn_message_identity_or_controls_ambiguous') "
                "AND NOT EXISTS(SELECT 1 FROM sfx_ftn_toss_progress p "
                "WHERE p.ingress_id=h.ingress_id AND p.message_index=h.message_index))",
                "acknowledge only complete rejected message custody with no pending replay");
            eligible.bind(1,id);eligible.bind(2,static_cast<std::int64_t>(received));eligible.bind(3,*digest);
            eligible.bind(4,std::string(app::kFtnMessageIdCollision));
            if(!eligible.row()||!eligible.boolean(0))message_detail::conflict();
            if(eligible.boolean(1)){out=false;return SQLITE_OK;}
        }
        SqliteStatement native(db,"SELECT checkpoint_bytes,prefix_sha256 FROM sfx_ftn_ingress_native WHERE receipt_id=?1","bind native custody publication to its flushed verified checkpoint");native.bind(1,id);
        if(native.row()){
            if(partial||received!=static_cast<std::uint64_t>(native.int64(0))||(!held&&(!digest||!ftn_work_detail::same(ftn_work_detail::bytes<32>(native,1),*digest))))message_detail::conflict();
        }
        SqliteStatement update(db,"UPDATE sfx_ftn_ingress SET received_bytes=?2,content_sha256=?3,state=?4,reason=?5,updated_utc=max(updated_utc,?6) WHERE receipt_id=?1","publish flushed durable ingress or incomplete private HOLD");update.bind(1,id);update.bind(2,static_cast<std::int64_t>(received));if(digest)update.bind(3,*digest);else update.bind_null(3);update.bind(4,static_cast<std::int64_t>(state));update.bind(5,why);update.bind(6,now);update.step();if(state==app::FtnIngressState::processed)ftn_retention_detail::record_processed(db,id,now);out=true;return SQLITE_OK;
    });
    if(result&&!*result.value)return {app::StorageErrorCode::conflict,"ftn_missing_original_other_held_messages"};
    return result.status;
}
application::StorageResult<std::optional<application::FilePayloadIdentity>> SqliteAccountRepository::ftn_ingress_checkpoint(const application::MessageConfigurationActor& a,const application::Identifier128& id){
    using Result=std::optional<application::FilePayloadIdentity>;if(!ftn_work_detail::owner(a)||!id.valid())return read_failure<Result>(invalid("validate native FTN checkpoint read"));
    return impl_->readers_.read<Result>("read native FTN durable-prefix identity",[a,id](sqlite3* db)->Result{message_detail::ReadSnapshot snapshot(db);message_detail::config_authority(db,a);SqliteStatement q(db,"SELECT n.volume,n.file_id,n.checkpoint_bytes,n.prefix_sha256,r.received_bytes FROM sfx_ftn_ingress r LEFT JOIN sfx_ftn_ingress_native n USING(receipt_id) WHERE r.receipt_id=?1","read exact private native object and durable prefix");q.bind(1,id);if(!q.row())message_detail::unavailable();if(q.is_null(0))return {};if(q.int64(2)!=q.int64(4))file_detail::corrupt();application::FilePayloadIdentity out;out.volume=q.text(0);out.file_id=q.text(1);out.bytes=static_cast<std::uint64_t>(q.int64(2));out.sha256=ftn_work_detail::bytes<32>(q,3);return out;});
}
application::StorageStatus SqliteAccountRepository::checkpoint_ftn_ingress(const application::MessageConfigurationActor& a,const application::Identifier128& id,std::uint64_t expected,const application::FilePayloadIdentity& prefix){
    const auto decimal=[](const std::string& value){return !value.empty()&&value.size()<=20&&std::all_of(value.begin(),value.end(),[](char c){return c>='0'&&c<='9';});};
    if(!ftn_work_detail::owner(a)||!id.valid()||expected>prefix.bytes||prefix.bytes>application::kFtnTransferMaximumBytes||!decimal(prefix.volume)||!decimal(prefix.file_id)||(!prefix.bytes&&!ftn_work_detail::same(prefix.sha256,message_detail::source_digest(""))))return invalid("validate native FTN durable-prefix checkpoint");
    const auto now=impl_->message_utc_now_?impl_->message_utc_now_():0;
    return impl_->write_result<bool>("checkpoint exact flushed native FTN file",8192,[a,id,expected,prefix,now](sqlite3* db,std::optional<bool>& out){
        message_detail::config_authority(db,a);SqliteStatement receipt(db,"SELECT received_bytes,declared_size,state FROM sfx_ftn_ingress WHERE receipt_id=?1","verify active native partial receipt");receipt.bind(1,id);if(!receipt.row())message_detail::unavailable();if(receipt.int64(2)!=0||prefix.bytes>static_cast<std::uint64_t>(receipt.int64(1)))message_detail::conflict();
        SqliteStatement old(db,"SELECT volume,file_id,checkpoint_bytes,prefix_sha256 FROM sfx_ftn_ingress_native WHERE receipt_id=?1","reconcile exact native checkpoint without adopting a replacement");old.bind(1,id);
        if(old.row()){
            if(old.text(0)!=prefix.volume||old.text(1)!=prefix.file_id||old.int64(2)!=receipt.int64(0))message_detail::conflict();
            if(static_cast<std::uint64_t>(old.int64(2))==prefix.bytes&&ftn_work_detail::same(ftn_work_detail::bytes<32>(old,3),prefix.sha256)){out=true;return SQLITE_OK;}
            if(static_cast<std::uint64_t>(receipt.int64(0))!=expected||prefix.bytes==expected)message_detail::conflict();
            SqliteStatement update(db,"UPDATE sfx_ftn_ingress_native SET checkpoint_bytes=?2,prefix_sha256=?3 WHERE receipt_id=?1","advance only immutable-object durable prefix");update.bind(1,id);update.bind(2,static_cast<std::int64_t>(prefix.bytes));update.bind(3,prefix.sha256);update.step();
        }else{
            if(expected||prefix.bytes||receipt.int64(0))message_detail::conflict();
            SqliteStatement insert(db,"INSERT INTO sfx_ftn_ingress_native VALUES(?1,?2,?3,0,?4)","bind newly created empty object before receiving peer data");insert.bind(1,id);insert.bind(2,prefix.volume);insert.bind(3,prefix.file_id);insert.bind(4,prefix.sha256);insert.step();
        }
        SqliteStatement advance(db,"UPDATE sfx_ftn_ingress SET received_bytes=?2,updated_utc=max(updated_utc,?3) WHERE receipt_id=?1","publish prefix offset in the same writer transaction");advance.bind(1,id);advance.bind(2,static_cast<std::int64_t>(prefix.bytes));advance.bind(3,now);advance.step();out=true;return SQLITE_OK;
    }).status;
}
application::StorageResult<std::vector<application::FtnIngressReceipt>> SqliteAccountRepository::pending_ftn_ingress(const application::MessageConfigurationActor& a,std::size_t maximum){
    using Result=std::vector<application::FtnIngressReceipt>;if(!ftn_work_detail::owner(a)||!maximum||maximum>128)return read_failure<Result>(invalid("validate bounded FTN ingress page"));
    return impl_->readers_.read<Result>("read pending received FTN custody",[a,maximum](sqlite3* db){message_detail::ReadSnapshot snapshot(db);message_detail::config_authority(db,a);Result out;const auto sql=std::string("SELECT ")+ftn_work_detail::ingress_columns+" FROM sfx_ftn_ingress WHERE state IN(1,2) ORDER BY created_utc,receipt_id LIMIT ?1";SqliteStatement q(db,sql.c_str(),"page complete FTN receipts only");q.bind(1,static_cast<std::int64_t>(maximum));while(q.row())out.push_back(ftn_work_detail::ingress(q));return out;});
}
application::StorageResult<std::vector<application::FtnIngressReceipt>> SqliteAccountRepository::pending_ftn_ingress_after(const application::MessageConfigurationActor& a,std::size_t maximum,const application::Identifier128& after){
    using Result=std::vector<application::FtnIngressReceipt>;if(!ftn_work_detail::owner(a)||!maximum||maximum>128)return read_failure<Result>(invalid("validate bounded FTN ingress cursor"));
    return impl_->readers_.read<Result>("read next pending FTN custody page",[a,maximum,after](sqlite3* db){message_detail::ReadSnapshot snapshot(db);message_detail::config_authority(db,a);Result out;const auto sql=std::string("SELECT ")+ftn_work_detail::ingress_columns+" FROM sfx_ftn_ingress WHERE state IN(1,2) AND (lower(substr(wire_name,-4)) IN('.pkt','.tic') OR (substr(wire_name,-4,1)='.' AND lower(substr(wire_name,-3,2)) IN('su','mo','tu','we','th','fr','sa') AND lower(substr(wire_name,-1)) GLOB '[0-9a-z]')) AND receipt_id>?1 ORDER BY receipt_id LIMIT ?2";SqliteStatement q(db,sql.c_str(),"advance beyond deferred receipts without starvation");q.bind(1,after);q.bind(2,static_cast<std::int64_t>(maximum));while(q.row())out.push_back(ftn_work_detail::ingress(q));return out;});
}
application::StorageResult<std::vector<application::FtnIngressReceipt>> SqliteAccountRepository::ftn_payload_candidates(const application::MessageConfigurationActor& a,const application::Identifier128& id,std::string_view filename){
    using Result=std::vector<application::FtnIngressReceipt>;
    if(!ftn_work_detail::owner(a)||!id.valid()||!application::valid_ftn_leaf_name(filename))return read_failure<Result>(invalid("validate owner TIC payload lookup"));
    return impl_->readers_.read<Result>("find bounded same-custody TIC payload candidates",[a,id,name=std::string(filename)](sqlite3* db){
        message_detail::ReadSnapshot snapshot(db);message_detail::config_authority(db,a);
        SqliteStatement source(db,"SELECT network,link FROM sfx_ftn_ingress WHERE receipt_id=?1 AND state IN(1,2) AND lower(substr(wire_name,-4))='.tic'","require actual pending TIC receipt");source.bind(1,id);if(!source.row())message_detail::unavailable();
        const auto query=std::string("SELECT ")+ftn_work_detail::ingress_columns+" FROM sfx_ftn_ingress WHERE state IN(1,2) AND network=?1 COLLATE NOCASE AND link=?2 COLLATE NOCASE AND wire_name=?3 COLLATE NOCASE AND receipt_id<>?4 AND NOT EXISTS(SELECT 1 FROM sfx_ftn_file_receipts r WHERE r.payload_receipt=sfx_ftn_ingress.receipt_id) ORDER BY receipt_id LIMIT 17";
        SqliteStatement q(db,query.c_str(),"never pair across network/link custody or silently truncate ambiguity");q.bind(1,source.text(0));q.bind(2,source.text(1));q.bind(3,name);q.bind(4,id);Result out;while(q.row())out.push_back(ftn_work_detail::ingress(q));return out;
    });
}
application::StorageResult<std::vector<application::FtnTossProgress>> SqliteAccountRepository::ftn_toss_progress(const application::MessageConfigurationActor& a,const application::Identifier128& id){
    using Result=std::vector<application::FtnTossProgress>;if(!ftn_work_detail::owner(a)||!id.valid())return read_failure<Result>(invalid("validate owner FTN toss progress read"));
    return impl_->readers_.read<Result>("read immutable same-receipt toss progress",[a,id](sqlite3* db){message_detail::ReadSnapshot snapshot(db);message_detail::config_authority(db,a);SqliteStatement receipt(db,"SELECT 1 FROM sfx_ftn_ingress WHERE receipt_id=?1","verify exact existing native receipt");receipt.bind(1,id);if(!receipt.row())message_detail::unavailable();
        Result out;SqliteStatement progress(db,"SELECT p.message_index,r.identity_hash,r.content_sha256 FROM sfx_ftn_toss_progress p JOIN sfx_ftn_import_receipts r USING(import_id) WHERE p.ingress_id=?1 ORDER BY p.message_index LIMIT 4097","bound committed per-receipt identity/content checkpoints");progress.bind(1,id);while(progress.row()){if(out.size()==4096)file_detail::corrupt();out.push_back({static_cast<std::uint16_t>(progress.int64(0)),ftn_work_detail::bytes<32>(progress,1),ftn_work_detail::bytes<32>(progress,2)});}return out;
    });
}
application::StorageResult<bool> SqliteAccountRepository::known_ftn_message(const application::MessageConfigurationActor& a,std::string_view network,std::string_view tag,std::string_view origin,const application::FtnDigest& identity,const application::FtnDigest& content){
    if(!ftn_work_detail::owner(a)||!application::valid_ftn_code(network)||(!tag.empty()&&!application::valid_ftn_echo_tag(tag))||!application::parse_ftn_address(origin))return read_failure<bool>(invalid("validate owner duplicate preflight"));
    return impl_->readers_.read<bool>("inspect scoped immutable FTN duplicate before artifact staging",[a,n=std::string(network),t=std::string(tag),o=std::string(origin),identity,content](sqlite3* db){message_detail::ReadSnapshot snapshot(db);message_detail::config_authority(db,a);
        SqliteStatement q(db,"SELECT content_sha256 FROM sfx_ftn_import_receipts WHERE identity_hash=?4 AND network=?1 COLLATE NOCASE AND echo_tag=?2 COLLATE NOCASE AND origin=?3 COLLATE NOCASE","look up same network/tag/origin fingerprint");q.bind(1,n);q.bind(2,t);q.bind(3,o);q.bind(4,identity);if(!q.row())return false;if(!ftn_work_detail::same(ftn_work_detail::bytes<32>(q,0),content))message_detail::conflict();return true;});
}
application::StorageStatus SqliteAccountRepository::queue_ftn_jobs(const application::MessageConfigurationActor& a,std::int64_t revision,const std::vector<application::FtnOutboundJob>& jobs){
    if(!ftn_work_detail::owner(a)||revision<1||jobs.empty()||jobs.size()>4096||!std::all_of(jobs.begin(),jobs.end(),ftn_work_detail::valid_job))return invalid("validate owned FTN outbound intents");
    const auto now=impl_->message_utc_now_?impl_->message_utc_now_():0;
    return impl_->write_result<bool>("commit FTN outbound intents",65536+jobs.size()*1024,[a,revision,jobs,now](sqlite3* db,std::optional<bool>& out){message_detail::config_authority(db,a);const auto c=ftn_detail::config(db);if(c.revision!=revision)message_detail::conflict();ftn_work_detail::queue(db,c,jobs,now);out=true;return SQLITE_OK;}).status;
}
application::StorageResult<std::vector<application::FtnOutboundJob>> SqliteAccountRepository::claim_ftn_jobs(const application::MessageConfigurationActor& a,std::string_view network,std::string_view code,const application::Identifier128& generation,const application::Identifier128& claim,std::size_t maximum,bool include_hold){
    namespace app=application;using Result=std::vector<app::FtnOutboundJob>;if(!ftn_work_detail::owner(a)||!app::valid_ftn_code(network)||!app::valid_ftn_code(code)||!generation.valid()||!claim.valid()||!maximum||maximum>64)return read_failure<Result>(invalid("validate FTN session claim"));
    const auto now=impl_->message_utc_now_?impl_->message_utc_now_():0;
    return impl_->write_result<Result>("claim one link's immutable outbound batch",131072,[a,net=std::string(network),code=std::string(code),generation,claim,maximum,include_hold,now](sqlite3* db,std::optional<Result>& out){
        message_detail::config_authority(db,a);const auto c=ftn_detail::config(db);if(c.settings.mode==app::FtnMailerMode::disabled)message_detail::unavailable();const auto& l=ftn_work_detail::link(c,net,code,true);const auto& parent=ftn_work_detail::network(c,l.network);
        {SqliteStatement busy(db,"SELECT 1 FROM sfx_ftn_outbound WHERE network=?1 AND link=?2 AND state IN(1,2) AND (generation<>?3 OR claim_id<>?4) LIMIT 1","one active delivery claim per configured link");busy.bind(1,parent.code);busy.bind(2,l.code);busy.bind(3,generation);busy.bind(4,claim);if(busy.row())throw StorageFailure(app::StorageErrorCode::backpressure,"FTN link already claimed",SQLITE_BUSY);}
        auto sql=std::string("SELECT ")+ftn_work_detail::job_columns+" FROM sfx_ftn_outbound WHERE network=?1 AND link=?2 AND (?7=1 OR NOT EXISTS(SELECT 1 FROM sfx_ftn_file_job_echoes f JOIN sfx_ftn_outbound p ON p.job_id=f.payload_job WHERE f.job_id=sfx_ftn_outbound.job_id AND p.state<>3)) AND ((state IN(1,2) AND generation=?3 AND claim_id=?4) OR (state=0 AND (claim_id IS NULL OR claim_id<>?4) AND (?5=1 OR flavor<>1) AND NOT EXISTS(SELECT 1 FROM sfx_ftn_job_echoes e JOIN sfx_ftn_link_state p ON p.network=sfx_ftn_outbound.network AND p.link=sfx_ftn_outbound.link WHERE e.job_id=sfx_ftn_outbound.job_id AND p.paused=1))) ORDER BY flavor DESC,created_utc,ordinal,job_id LIMIT ?6";
#include "sqlite_ftn_external_select.inc"
        SqliteStatement q(db,sql.c_str(),"claim only same-link retry or eligible queued work");q.bind(1,parent.code);q.bind(2,l.code);q.bind(3,generation);q.bind(4,claim);q.bind(5,include_hold);q.bind(6,static_cast<std::int64_t>(maximum));q.bind(7,c.settings.mode==app::FtnMailerMode::external_binkd);Result result;while(q.row()){auto job=ftn_work_detail::job(q);SqliteStatement tag(db,"SELECT echo_tag FROM sfx_ftn_job_echoes WHERE job_id=?1","read immutable echo permission association");tag.bind(1,job.id);if(tag.row()){job.echo_tag=tag.text(0);if(job.state==app::FtnOutboundState::queued&&!app::ftn_echo_permission(c,parent.code,l.code,job.echo_tag,false,false)){SqliteStatement hold(db,"UPDATE sfx_ftn_outbound SET state=4,reason='echo_send_permission_removed',updated_utc=?2 WHERE job_id=?1 AND state=0","hold queued echo after owner or authorized unsubscribe");hold.bind(1,job.id);hold.bind(2,now);hold.step();continue;}}SqliteStatement file_tag(db,"SELECT echo_tag FROM sfx_ftn_file_job_echoes WHERE job_id=?1","recheck current file Send permission independently of message echoes");file_tag.bind(1,job.id);if(file_tag.row()&&job.state==app::FtnOutboundState::queued&&!app::ftn_echo_permission(c,parent.code,l.code,file_tag.text(0),true,false)){SqliteStatement hold(db,"UPDATE sfx_ftn_outbound SET state=4,reason='file_send_permission_removed',updated_utc=?2 WHERE job_id=?1 AND state=0","hold file pair after permission removal");hold.bind(1,job.id);hold.bind(2,now);hold.step();continue;}result.push_back(std::move(job));}
#include "sqlite_ftn_external_claim.inc"
        for(auto& j:result)if(j.state==app::FtnOutboundState::queued){SqliteStatement update(db,"UPDATE sfx_ftn_outbound SET state=1,claim_id=?2,generation=?3,attempts=attempts+1,updated_utc=?4 WHERE job_id=?1 AND attempts<1000000","lease immutable artifact to exact session");update.bind(1,j.id);update.bind(2,claim);update.bind(3,generation);update.bind(4,now);update.step();if(sqlite3_changes(db)!=1)message_detail::conflict();j.state=app::FtnOutboundState::claimed;j.claim=claim;j.generation=generation;++j.attempts;}
        out=std::move(result);return SQLITE_OK;
    });
}
application::StorageStatus SqliteAccountRepository::finish_ftn_job(const application::MessageConfigurationActor& a,const application::Identifier128& id,const application::Identifier128& claim,application::FtnOutboundState state,std::string_view reason){
    namespace app=application;if(!ftn_work_detail::owner(a)||!id.valid()||!claim.valid()||state==app::FtnOutboundState::claimed||state==app::FtnOutboundState::external_handoff||static_cast<unsigned>(state)>5||!ftn_work_detail::reason(reason))return invalid("validate exact FTN delivery transition");const auto now=impl_->message_utc_now_?impl_->message_utc_now_():0;
    return impl_->write_result<bool>("finish exact FTN delivery lease",4096,[a,id,claim,state,why=std::string(reason),now](sqlite3* db,std::optional<bool>& out){message_detail::config_authority(db,a);SqliteStatement q(db,"SELECT state,claim_id,reason FROM sfx_ftn_outbound WHERE job_id=?1","verify exact claimed outbound item");q.bind(1,id);if(!q.row())message_detail::unavailable();const auto old=static_cast<app::FtnOutboundState>(q.int64(0));if(ftn_work_detail::identifier(q,1).bytes!=claim.bytes)message_detail::unavailable();if(old==state&&q.text(2)==why){out=true;return SQLITE_OK;}if(old!=app::FtnOutboundState::claimed&&old!=app::FtnOutboundState::awaiting_ack)message_detail::conflict();SqliteStatement update(db,"UPDATE sfx_ftn_outbound SET state=?2,reason=?3,updated_utc=?4 WHERE job_id=?1","record acknowledged/retry/held state without deleting payload");update.bind(1,id);update.bind(2,static_cast<std::int64_t>(state));update.bind(3,why);update.bind(4,now);update.step();if(state==app::FtnOutboundState::delivered){SqliteStatement provider(db,"UPDATE sfx_ftn_provider_requests SET state=1,reason='transport_got_only' WHERE state=0 AND operation_id IN(SELECT operation_id FROM sfx_ftn_control_intents WHERE job_id=?1)","record transport acknowledgment without claiming subscription acceptance");provider.bind(1,id);provider.step();}out=true;return SQLITE_OK;}).status;
}
application::StorageStatus SqliteAccountRepository::recover_ftn_claims(const application::MessageConfigurationActor& a,const application::Identifier128& generation){
    if(!ftn_work_detail::owner(a)||!generation.valid())return invalid("validate FTN Runtime generation");
    const auto now=impl_->message_utc_now_?impl_->message_utc_now_():0;
    return impl_->write_result<bool>("recover previous-generation FTN claims",4096,[a,generation,now](sqlite3* db,std::optional<bool>& out){message_detail::config_authority(db,a);SqliteStatement q(db,"UPDATE sfx_ftn_outbound SET state=0,claim_id=NULL,generation=NULL,reason='interrupted_preserved',updated_utc=?2 WHERE state IN(1,2) AND generation<>?1 AND NOT EXISTS(SELECT 1 FROM sfx_ftn_external_publications e WHERE e.job_id=sfx_ftn_outbound.job_id)","recover interrupted leases; never infer peer delivery or external completion");q.bind(1,generation);q.bind(2,now);q.step();out=true;return SQLITE_OK;}).status;
}
application::StorageResult<std::vector<application::MessageNetworkChoice>> SqliteAccountRepository::ftn_message_networks(const application::MessageActor& actor){
    using Result=std::vector<application::MessageNetworkChoice>;
    return impl_->readers_.read<Result>("read caller-safe configured FTN network choices",[actor](sqlite3* db){message_detail::ReadSnapshot snapshot(db);message_detail::actor(db,actor);const auto c=ftn_detail::config(db);Result out;for(const auto& n:c.networks)if(n.enabled&&application::parse_ftn_address(n.address))out.push_back({n.code,n.name,n.address,c.settings.mode==application::FtnMailerMode::disabled});return out;});
}
#include "sqlite_ftn_scan_repository.inc"
application::StorageResult<application::FtnQueuePage> SqliteAccountRepository::ftn_queue_page(const application::MessageConfigurationActor& a,std::uint32_t offset){
    using Result=application::FtnQueuePage;if(!ftn_work_detail::owner(a)||offset>1000000)return read_failure<Result>(invalid("validate bounded owner FTN queue view"));
    return impl_->readers_.read<Result>("read actual FTN queue states without message contents",[a,offset](sqlite3* db){message_detail::ReadSnapshot snapshot(db);message_detail::config_authority(db,a);Result out;
        SqliteStatement in(db,"SELECT state,count(*) FROM sfx_ftn_ingress GROUP BY state","count actual inbound custody states");while(in.row()){const auto state=in.int64(0);if(state<0||state>=static_cast<std::int64_t>(out.ingress.size()))message_detail::conflict();out.ingress[static_cast<std::size_t>(state)]=in.int64(1);}
        SqliteStatement sent(db,"SELECT state,count(*) FROM sfx_ftn_outbound GROUP BY state","count actual outbound acknowledgement states");while(sent.row()){const auto state=sent.int64(0);if(state<0||state>=static_cast<std::int64_t>(out.outbound.size()))message_detail::conflict();out.outbound[static_cast<std::size_t>(state)]=sent.int64(1);}
        SqliteStatement scan(db,"SELECT count(*) FROM sfx_ftn_message_intents WHERE state=0","count committed unscanned messages");if(!scan.row())message_detail::conflict();out.unscanned=scan.int64(0);
        SqliteStatement rows(db,"SELECT receipt_id,0,network,link,wire_name,reason,state,declared_size FROM sfx_ftn_ingress WHERE state<>4 UNION ALL SELECT job_id,1,network,link,wire_name,reason,state,size FROM sfx_ftn_outbound WHERE state NOT IN(3,5) ORDER BY 2,1 LIMIT 65 OFFSET ?1","bounded pending and held metadata only");rows.bind(1,static_cast<std::int64_t>(offset));while(rows.row()){if(out.rows.size()==64){out.more=true;break;}application::FtnQueueRow row;row.id=ftn_work_detail::identifier(rows,0);row.outbound=rows.boolean(1);row.network=rows.text(2);row.link=rows.text(3);row.file=rows.text(4);row.reason=rows.text(5);row.state=static_cast<std::uint8_t>(rows.int64(6));row.bytes=rows.int64(7);out.rows.push_back(std::move(row));}return out;});
}

application::StorageResult<std::vector<application::FtnOutboundJob>> SqliteAccountRepository::ftn_jobs_for_operation(const application::MessageConfigurationActor& a,const application::Identifier128& id){
    using Result=std::vector<application::FtnOutboundJob>;
    if(!ftn_work_detail::owner(a)||!id.valid())return read_failure<Result>(invalid("validate stored-message operation"));
    return impl_->readers_.read<Result>("read exact stored-message delivery acknowledgments",[a,id](sqlite3* db){message_detail::ReadSnapshot snapshot(db);message_detail::config_authority(db,a);
        const auto sql=std::string("SELECT ")+ftn_work_detail::job_columns+" FROM sfx_ftn_outbound WHERE operation_id=?1 ORDER BY ordinal LIMIT 17";
        SqliteStatement q(db,sql.c_str(),"bounded stored-message attachment jobs including delivered receipts");q.bind(1,id);Result out;while(q.row()){if(out.size()==16)message_detail::conflict();out.push_back(ftn_work_detail::job(q));}return out;
    });
}

application::StorageResult<bool> SqliteAccountRepository::ftn_outbound_ready(const application::MessageConfigurationActor& a,std::string_view network,std::string_view link){
    if(!ftn_work_detail::owner(a)||!application::valid_ftn_code(network)||!application::valid_ftn_code(link))return read_failure<bool>(invalid("validate outbound readiness authority"));
    return impl_->readers_.read<bool>("inspect eligible same-link queued mail without claiming custody",[a,n=std::string(network),l=std::string(link)](sqlite3* db){message_detail::ReadSnapshot snapshot(db);message_detail::config_authority(db,a);SqliteStatement q(db,"SELECT 1 FROM sfx_ftn_outbound o WHERE network=?1 AND link=?2 AND state=0 AND flavor<>1 AND NOT EXISTS(SELECT 1 FROM sfx_ftn_job_echoes e JOIN sfx_ftn_link_state p ON p.network=o.network AND p.link=o.link WHERE e.job_id=o.job_id AND p.paused=1) LIMIT 1","bounded queued-mail readiness query");q.bind(1,n);q.bind(2,l);return q.row();});
}
