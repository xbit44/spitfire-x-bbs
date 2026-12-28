#include "alpha_durable_journal.hpp"
#include "sfx/application/durable_journal.hpp"
#include "runtime_journal_platform.hpp"
#include <algorithm>
#include <chrono>
#include <atomic>
#include <condition_variable>
#include <set>
#include <deque>
#include <fstream>
#include "event_process.hpp"
#ifndef _WIN32
#include <sys/stat.h>
#endif
#include <thread>

namespace sfx::apps::runtime {
namespace app = application;
class AlphaDurableJournal::Impl final {
public:
    class Clock final : public app::IClock {
        std::int64_t unix_seconds() const noexcept override {
            return std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
        }
        std::uint64_t monotonic_millis() const noexcept override {
            return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count());
        }
    } clock;
    Impl(adapters::storage::SqliteStorage& store, app::IIdentifierGenerator& ids,
        std::filesystem::path root, std::wstring owner, std::string zone,
        std::shared_ptr<AlphaOperationalJournal> diagnostics)
        : storage(store), identifiers(ids), operational(std::move(diagnostics)),
          names_root(root), names_owner(owner),
          files(std::move(root), std::move(owner)),
          rules(NativeBbsTimeZoneRuleProvider::create(zone)) {
        if (rules) local = std::make_unique<app::BbsLocalTimeAdapters>(rules->configuration(), *rules, clock);
        publisher = std::make_unique<app::DurableJournalPublisher>(storage, files,
            [this](std::int64_t utc) { return local ? local->format_utc_seconds(utc) : std::nullopt; });
    }
    void degraded() noexcept { operational->mark_durable_journal_failed(); }
    bool set_time_zone(std::string zone) noexcept {
        try {
            auto replacement_rules =
                NativeBbsTimeZoneRuleProvider::create(zone);
            if (!replacement_rules) return false;
            auto replacement_local = std::make_unique<app::BbsLocalTimeAdapters>(
                replacement_rules->configuration(), *replacement_rules, clock);
            std::lock_guard<std::mutex> lock(mutex);
            if (stopping) return false;
            rules = std::move(replacement_rules);
            local = std::move(replacement_local);
            return true;
        } catch (...) {
            return false;
        }
    }
    bool publish_other_board(const app::OtherBoardLogRecord& value) {
        std::lock_guard<std::mutex> lock(mutex);
        if(stopping)return false;
        return drain(false) && publisher->publish_other_board(value);
    }
#ifdef _WIN32
    bool stop_notice_check{true};
    // Only the single journal publisher enters here, under mutex, before
    // normal publication. A crash between SQL commit and file retirement
    // leaves our receipt at the head. Never add a second copy.
    bool transfer_stop_notices(bool& flush) {
        const auto first=storage.oldest_alert();
        if(!first || !first.value)return false;
        // Process a possibly committed transfer first, even if the last
        // shutdown left a second, different type of notice to deliver.
        const auto signature_of_head=*first.value?(**first.value).signature:std::string{};
        const bool runtime_first=signature_of_head.rfind("runtime-stop/",0)==0;
        bool committed=runtime_first || signature_of_head.rfind("snapshot-stop/",0)==0;
        const bool accepted=files.transfer_stop_notices(!runtime_first,[&](bool snapshot,std::int64_t utc) {
            flush=true;
            const std::string signature=(snapshot?"snapshot-stop/":"runtime-stop/")+std::to_string(utc);
            for(unsigned n=0;n<=256;++n) {
                const auto head=storage.oldest_alert();
                if(!head || !head.value)return false;
                if(!*head.value)break;
                if((**head.value).signature==signature)return true;
                // Respect any previously claimed HEYSYSOP.LOG offset.
                if(n==256 || publisher->drain_alert(utc,true)!=app::JournalPublishResult::published)return false;
            }
            app::AttentionRecord record;
            record.kind=app::AttentionKind::work_preserved;
            record.resource=snapshot?"Portable file identity snapshot":"Stopped Runtime work";
            record.diagnostic=snapshot?"stopped_file_snapshot_incomplete_preserved":"stopped_work_not_fully_confirmed_preserved";
            record.utc_seconds=utc;
            const auto block=app::render_attention_journal(record,[this](std::int64_t when) {
                return local ? local->format_utc_seconds(when) : std::nullopt;
            });
            if(!block)return false;
            app::PendingAlert pending;
            pending.block=*block;
            pending.signature=signature;
            pending.first_utc=utc;
            if(!storage.enqueue_alert(pending).succeeded())return false;
            committed=true;
            return true;
        });
        if(accepted)stop_notice_check=false;
        // Keep ordinary alerts flowing if an invalid marker was refused
        // before any handoff. A committed receipt must stay at the head
        // until the matching marker has been retired.
        if(!accepted)operational->mark_durable_journal_failed("stop_notice_handoff");
        return accepted || !committed;
    }
#endif
    bool drain(bool flush) {
#ifdef _WIN32
        if(stop_notice_check && !transfer_stop_notices(flush))return false;
#endif
        for(unsigned i=0;i<256;++i) {
            const auto outcome=publisher->drain_alert(static_cast<app::IClock&>(clock).unix_seconds(),flush);
            if(outcome!=app::JournalPublishResult::published)
                return outcome==app::JournalPublishResult::no_record;
        }
        return true;
    }
    enum class Hook { logon, logoff };
    static const char* script_name(Hook hook) noexcept {
#ifdef _WIN32
        return hook == Hook::logon ? "Config\\SFLOGON.BAT" : "Config\\SFLOGOFF.BAT";
#else
        return hook == Hook::logon ? "config/sflogon.sh" : "config/sflogoff.sh";
#endif
    }
    enum class Script { inactive, ready, unsafe };
    static bool comment(std::string_view line) {
        const auto first = line.find_first_not_of(" \t\r");
        if (first == line.npos) return true;
        line.remove_prefix(first);
#ifdef _WIN32
        if (line.front() == '@') line.remove_prefix(1);
        if (line.substr(0,2) == "::") return true;
        return line.size() >= 3 && (line[0]=='r'||line[0]=='R') &&
            (line[1]=='e'||line[1]=='E') && (line[2]=='m'||line[2]=='M') &&
            (line.size()==3 || line[3]==' ' || line[3]=='\t' || line[3]=='\r');
#else
        return line.front() == '#';
#endif
    }
    Script script_status(Hook hook) const {
        const auto path = names_root / script_name(hook);
#ifdef _WIN32
        const auto parent = GetFileAttributesW(path.parent_path().c_str());
        if (parent == INVALID_FILE_ATTRIBUTES || (parent & FILE_ATTRIBUTE_REPARSE_POINT))
            return Script::unsafe;
        const auto attr = GetFileAttributesW(path.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES)
            return GetLastError() == ERROR_FILE_NOT_FOUND ? Script::inactive : Script::unsafe;
        if (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE))
            return Script::unsafe;
#else
        struct stat info{};
        if (lstat(path.parent_path().c_str(), &info) || !S_ISDIR(info.st_mode) ||
            (info.st_uid != geteuid() && info.st_uid != 0) || (info.st_mode & (S_IWGRP | S_IWOTH)))
            return Script::unsafe;
        if (lstat(path.c_str(), &info)) return errno == ENOENT ? Script::inactive : Script::unsafe;
        if (!S_ISREG(info.st_mode) || (info.st_uid != geteuid() && info.st_uid != 0) ||
            (info.st_mode & (S_IWGRP | S_IWOTH))) return Script::unsafe;
#endif
        // Only the background worker reads scripts. Never interpret commands here.
        std::ifstream input(path, std::ios::binary);
        if (!input) return Script::unsafe;
        std::string line;
        while (std::getline(input, line))
            if (!comment(line)) return Script::ready;
        return input.eof() && !input.bad() ? Script::inactive : Script::unsafe;
    }
    void enqueue(Hook hook) noexcept {
        try {
            std::lock_guard<std::mutex> lock(hook_mutex);
            if (hook_stopping) return;
            if (!hook_worker.joinable()) hook_worker = std::thread([this]{ run_hooks(); });
            // Only the event kind is retained. No caller data crosses into the script.
            hooks.push_back(hook);
            hook_changed.notify_one();
        } catch (...) { degraded(); }
    }
    // Under the journal lock, including when backup completes a pending append.
    app::JournalPublishResult publish_locked() {
        const auto result = publisher->publish_one_caller();
        if (result == app::JournalPublishResult::published &&
            live_sessions.erase(publisher->published_session().bytes) && !stopping)
            enqueue(Hook::logoff);
        return result;
    }
    app::JournalPublishResult publish_one_caller() {
        std::lock_guard<std::mutex> lock(mutex);
        return publish_locked();
    }
    void report_hook(Hook hook, std::string text, std::string error = {}) {
        app::OperationalContext context;
        context.resource_name = std::string(script_name(hook)) + ": " + text;
        if (!error.empty()) error.insert(0, hook == Hook::logon ? "logon_" : "logoff_");
        context.diagnostic_code = error;
        const bool problem = !error.empty();
        if (!problem) context.diagnostic_code = hook == Hook::logon ? "logon_complete" : "logoff_complete";
        if (problem) {
            app::AttentionRecord notice;
            notice.kind = app::AttentionKind::configured_event;
            notice.utc_seconds = static_cast<app::IClock&>(clock).unix_seconds();
            notice.resource = context.resource_name;
            notice.diagnostic = std::move(error);
            std::lock_guard<std::mutex> lock(mutex);
            if (!publisher->queue_alert(notice) && (!drain(true) || !publisher->queue_alert(notice)))
                degraded();
        }
        operational->emit({problem ? app::OperationalKind::external_event_problem
                                   : app::OperationalKind::external_event_finished,
                           app::OperationalOutcome::none, std::move(context)});
    }
    void run_hook(Hook hook) {
        const auto status = script_status(hook);
        if (status == Script::inactive) return;
        if (status == Script::unsafe) {
            report_hook(hook, "unreadable or unsafe script", "script_unavailable");
            return;
        }
        app::ExternalEvent event;
        event.name = script_name(hook);
        event.directory = names_root.u8string();
#ifdef _WIN32
        event.program = (names_root / script_name(hook)).u8string();
#else
        event.program = "/bin/sh";
        event.arguments = script_name(hook);
#endif
        std::string text, error;
        {
            EventProcess process;
            if (!process.start(event, false)) {
                report_hook(hook, "could not start", "start_failed");
                return;
            }
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
            for (;;) {
                if (const auto code = process.poll()) {
                    text = "exit code " + std::to_string(*code);
                    if (*code) error = "exit_failed";
                    break;
                }
                std::unique_lock<std::mutex> lock(hook_mutex);
                if (hook_stopping) return;
                const auto now = std::chrono::steady_clock::now();
                if (now >= deadline) {
                    text = "timed out after 60 seconds";
                    error = "timeout";
                    break;
                }
                hook_changed.wait_until(lock, std::min(deadline,now+std::chrono::milliseconds(50)),
                                        [this]{ return hook_stopping; });
                if (hook_stopping) return;
            }
        } // Cancel the process group or close the job before the next invocation.
        report_hook(hook, std::move(text), std::move(error));
    }
    void run_hooks() noexcept {
        try {
            for (;;) {
                Hook hook;
                {
                    std::unique_lock<std::mutex> lock(hook_mutex);
                    hook_changed.wait(lock,[this]{ return hook_stopping || !hooks.empty(); });
                    if (hook_stopping) return;
                    hook = hooks.front();
                    hooks.pop_front();
                }
                try { run_hook(hook); }
                catch (...) { report_hook(hook, "could not run", "run_failed"); }
            }
        } catch (...) { degraded(); }
    }

    bool recover() {
        // Bounded pages, before any new admission. Old successful history never
        // gains invented journal rows. Only R1's retained unfinished rows recover.
        for (unsigned page_number = 0; page_number < 64; ++page_number) {
            const auto pending = storage.pending_caller_journals(true, 16);
            if (!pending || !pending.value) return false;
            if (pending.value->empty()) return true;
            for (const auto& record : *pending.value) {
                const auto& session = record.session;
                if (!storage.mark_caller_recovered(session.session_id) ||
                    !storage.finalize_session({session.session_id, session.persisted_seconds,
                        session.last_persisted_utc_seconds, app::SessionOutcomeCode::runtime_error,
                        identifiers.generate()})) return false;
            }
        }
        return false; // corrupt/excessive unfinished history never enables reuse
    }
    void run() noexcept {
        try {
            // Create the two fixed active files even before their first event.
#if defined(__linux__) || defined(__FreeBSD__)
            bool initialized{};
            {
                // Header creation and initial pruning are fenced writes too.
                std::lock_guard<std::mutex> lock(mutex);
                initialized=files.inspect(app::DurableJournalKind::callers).has_value() &&
                    files.inspect(app::DurableJournalKind::attention).has_value();
            }
            if (!initialized) degraded();
#else
            if (!files.inspect(app::DurableJournalKind::callers) ||
                !files.inspect(app::DurableJournalKind::attention)) degraded();
#endif
            // One startup pass drains a retained publication intent or caller
            // completed during recovery. After a no-record result, the worker
            // sleeps until caller cleanup or an attention record wakes it.
            bool caller_work = true;
            bool retry_wait = false;
            auto retry_delay = std::chrono::milliseconds(250);
            for (;;) {
                bool ending{};
                {
                    std::unique_lock<std::mutex> lock(mutex);
                    const auto ready = [this] { return stopping || notified; };
                    if (!caller_work) changed.wait_for(lock,std::chrono::seconds(1),ready);
                    else if (retry_wait) (void)changed.wait_for(lock, retry_delay, ready);
                    if (notified) {
                        caller_work = true;
                        retry_wait = false;
                        retry_delay = std::chrono::milliseconds(250);
                    }
                    notified = false;
                    ending = stopping;
                    if(!drain(ending)) operational->mark_durable_journal_failed("attention_publish");
                }
                if (ending) {
#ifdef _WIN32
                    // One full node pool, bounded both by work and elapsed
                    // time. Keep uncompleted rows for startup replay.
                    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(2);
                    for (unsigned i=0;i<128 && std::chrono::steady_clock::now()<until;++i) {
#else
                    for (unsigned i = 0; i < 4; ++i) {
#endif
                        const auto last = publish_one_caller();
                        if (last == app::JournalPublishResult::unavailable) operational->mark_durable_journal_failed("caller_shutdown_publish");
                        if (last != app::JournalPublishResult::published) break;
                    }
                    return;
                }
                if (caller_work) {
                    const auto result = publish_one_caller();
                    if (result == app::JournalPublishResult::published) {
                        retry_wait = false;
                        retry_delay = std::chrono::milliseconds(250);
                    } else if (result == app::JournalPublishResult::no_record) {
                        caller_work = false;
                        retry_wait = false;
                        retry_delay = std::chrono::milliseconds(250);
                    } else {
                        operational->mark_durable_journal_failed("caller_publish");
                        retry_wait = true;
                        retry_delay = std::chrono::milliseconds(
                            std::min<std::int64_t>(retry_delay.count() * 2, 5000));
                    }
                }
            }
        } catch (...) { degraded(); }
    }
    adapters::storage::SqliteStorage& storage;
    app::IIdentifierGenerator& identifiers;
    std::shared_ptr<AlphaOperationalJournal> operational;
    const std::filesystem::path names_root;
    const std::wstring names_owner;
    std::atomic<bool> names_invalid_reported{false};
    NativeDurableJournalFiles files;
    std::unique_ptr<NativeBbsTimeZoneRuleProvider> rules;
    std::unique_ptr<app::BbsLocalTimeAdapters> local;
    std::unique_ptr<app::DurableJournalPublisher> publisher;
    std::mutex mutex;
    std::condition_variable changed;
    // Only this runtime's live finalizations qualify. Neither interrupted
    // sessions nor pending writes inherited from a prior run enter this set.
    std::set<std::array<std::uint8_t,16>> live_sessions;
    std::condition_variable hook_changed;
    std::thread hook_worker;
    std::mutex hook_mutex;
    bool hook_stopping{};
    std::deque<Hook> hooks;
    std::thread worker;
    bool started{false}, stopping{false}, notified{false};
#if defined(__linux__) || defined(__FreeBSD__)
    bool joined{false}; // Set only after stop has joined (or proved no worker).
#endif
};
AlphaDurableJournal::AlphaDurableJournal(adapters::storage::SqliteStorage& storage,
    app::IIdentifierGenerator& ids, std::filesystem::path root, std::wstring owner,
    std::string zone, std::shared_ptr<AlphaOperationalJournal> operational)
    : impl_(std::make_unique<Impl>(storage, ids, std::move(root), std::move(owner), std::move(zone), std::move(operational))) {}
AlphaDurableJournal::~AlphaDurableJournal() { stop(); }
bool AlphaDurableJournal::start() {
    if (impl_->started) return false;
    if (!impl_->recover()) return false;
    impl_->started = true;
    (void)evaluate({}); // Inspect once for an early diagnostic; never retain this snapshot.
    try { impl_->worker = std::thread([this] { impl_->run(); }); }
    catch (...) { impl_->degraded(); } // file recording loss cannot close admission
    return true;
}
void AlphaDurableJournal::stop() noexcept {
    { std::lock_guard<std::mutex> lock(impl_->mutex); impl_->stopping = true; }
    { std::lock_guard<std::mutex> lock(impl_->hook_mutex); impl_->hook_stopping = true; }
    impl_->hook_changed.notify_all();
    impl_->changed.notify_all();
    if (impl_->hook_worker.joinable()) impl_->hook_worker.join();
    if (impl_->worker.joinable()) impl_->worker.join();
#if defined(__linux__) || defined(__FreeBSD__)
    { std::lock_guard<std::mutex> lock(impl_->mutex);impl_->joined=true; }
#endif
}
bool AlphaDurableJournal::reconfigure_time_zone(std::string zone) noexcept {
    return impl_->set_time_zone(std::move(zone));
}
bool AlphaDurableJournal::configure_logging(const app::LoggingConfiguration& value) noexcept {
    try {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        return impl_->files.configure(value) && impl_->publisher->configure(value);
    } catch (...) { return false; }
}
#if defined(__linux__) || defined(__FreeBSD__)
bool AlphaDurableJournal::publish_after_join() noexcept {
    try {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        if(!impl_->started || impl_->stopping) return false;
        const auto unfinished=impl_->storage.pending_caller_journals(true,1);
        if(!unfinished || !unfinished.value || !unfinished.value->empty()) return false;
        // Use the normal single publisher and its durable claim/ack protocol.
        for(unsigned count=0;count<=1024;++count) {
            const auto result=impl_->publish_locked();
            if(result==app::JournalPublishResult::no_record) return true;
            if(result!=app::JournalPublishResult::published) return false;
        }
    } catch(...) {}
    return false;
}
bool AlphaDurableJournal::capture_backup_files(const std::function<bool()>& capture,std::string& diagnostic) noexcept {
    try {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        if(!capture||!impl_->started||(impl_->stopping&&!impl_->joined)) {
            diagnostic="backup_durable_journal_not_running";return false;
        }
        if(!impl_->files.inspect(app::DurableJournalKind::callers)||
           !impl_->files.inspect(app::DurableJournalKind::attention)) {
            diagnostic="backup_durable_journal_initialization_unavailable";return false;
        }
        const auto pending=impl_->storage.caller_publication();
        if(!pending||!pending.value) {
            diagnostic="backup_caller_publication_state_unavailable";return false;
        }
        if(*pending.value&&impl_->publish_locked()!=app::JournalPublishResult::published) {
            diagnostic="backup_caller_publication_incomplete_work_preserved";return false;
        }
        const auto boundary=impl_->storage.caller_publication();
        if(!boundary||!boundary.value||*boundary.value) {
            diagnostic="backup_caller_publication_boundary_unavailable";return false;
        }
        if(!capture()) {diagnostic="backup_coordinated_journal_capture_refused";return false;}
        diagnostic.clear();return true;
    } catch(const std::exception& error) {diagnostic=error.what();return false;}
    catch(...) {diagnostic="backup_coordinated_journal_capture_failed";return false;}
}
#endif
app::NewCallerNameDecision AlphaDurableJournal::evaluate(std::string_view name) const {
    // Every check opens, verifies, reads and closes the fixed leaf. The bounded
    // read pins one complete version against concurrent writes/replacement; no
    // handle, contents or allowed decision survives this call.
    const auto names = native_new_caller_names(impl_->names_root, impl_->names_owner);
    if (!names.valid() && !impl_->names_invalid_reported.exchange(true)) {
        app::AttentionRecord notice;
        notice.utc_seconds = static_cast<app::IClock&>(impl_->clock).unix_seconds();
        attention(std::move(notice)); // At most one invalid-list notice per Runtime.
    }
    return names.evaluate(name);
}
bool AlphaDurableJournal::other_board(const app::OtherBoardLogRecord& record) const noexcept {
    try {if(impl_->publish_other_board(record))return true;}catch(...){}
    impl_->degraded();return false;
}
void AlphaDurableJournal::attention(app::AttentionRecord record) const noexcept {
    try {
        bool queued=false;
        {
            std::lock_guard<std::mutex> lock(impl_->mutex);
            if(!impl_->stopping) {
                queued=impl_->publisher->queue_alert(record);
                if(!queued && impl_->drain(true)) queued=impl_->publisher->queue_alert(record);
            }
        }
        if(!queued) impl_->degraded();
    } catch (...) { impl_->degraded(); }
}
void AlphaDurableJournal::activity(app::Identifier128 session, const app::CallerActivity& event,
    std::string_view hostname_hint) noexcept {
    try { if (!impl_->storage.append_caller_activity(session, event, hostname_hint)) impl_->degraded(); }
    catch (...) { impl_->degraded(); }
}
void AlphaDurableJournal::logon() noexcept { impl_->enqueue(Impl::Hook::logon); }
void AlphaDurableJournal::ending_call(app::Identifier128 session) noexcept {
    try {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        if (!impl_->stopping && session.valid()) impl_->live_sessions.insert(session.bytes);
    } catch (...) { impl_->degraded(); }
}
void AlphaDurableJournal::wake() noexcept {
    { std::lock_guard<std::mutex> lock(impl_->mutex); impl_->notified = true; }
    impl_->changed.notify_one();
}
} // namespace sfx::apps::runtime
