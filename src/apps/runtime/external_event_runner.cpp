#include "event_process.hpp"
#include "external_event_runner.hpp"
#include "alpha_durable_journal.hpp"
#include "alpha_operational_journal.hpp"
#include "sfx/application/external_event_files.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <map>
#include <sstream>
#include <thread>

#ifdef _WIN32
#include "sfx/platform/win32/bbs_time_zone_provider.hpp"
#include <windows.h>
#else
#include "sfx/platform/linux/bbs_time_zone_provider.hpp"
#include <cerrno>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace sfx::apps::runtime {
namespace {
namespace app = application;
using Event = app::ExternalEvent;
using Kind = app::OperationalKind;
#ifdef _WIN32
using Zone = platform::win32::WindowsRegistryBbsTimeZoneRuleProvider;
#else
using Zone = platform::linux_host::LinuxBbsTimeZoneRuleProvider;
#endif

std::string progress_document(const std::map<std::uint64_t, std::int64_t>& consumed) {
    std::string result = "SFX-EXTERNAL-EVENT-PROGRESS-1\n";
    for (const auto& [id, utc] : consumed) result += std::to_string(id) + " " + std::to_string(utc) + "\n";
    return result;
}
} // namespace

struct ExternalEventRunner::Impl {
    struct Schedule {
        Event event;
        std::optional<std::int64_t> next;
    };
    struct Work {
        Event event;
        std::uint64_t since{};
        bool cutoff_requested{}, warned{};
        std::unique_ptr<EventProcess> process;
    };
    std::filesystem::path root;
    std::wstring owner;
    std::string zone_name;
    const app::IClock& clock;
    ExternalEventCallerGate gate;
    std::shared_ptr<AlphaOperationalJournal> journal;
    std::shared_ptr<AlphaDurableJournal> durable;
    const bool desktop_console;
    std::map<std::uint64_t, std::int64_t> consumed;
    std::map<std::uint64_t, Schedule> schedules;
    std::map<std::uint64_t, Work> work;
    std::uint64_t revision{};
    bool reported_configuration_error{};
    std::atomic<bool> stopping{false}, active{false};
    // Serialize the due/claim/launch boundary with graceful drain. Keep polling
    // already launched helpers while admission is frozen.
    std::mutex dispatch_mutex;
    bool paused{};
    std::mutex wait_mutex;
    mutable std::mutex activity_mutex;
    std::string activity_text;
    std::condition_variable wake;
    std::thread worker;

    Impl(std::filesystem::path installation, std::wstring installation_owner, std::string zone,
        const app::IClock& event_clock, ExternalEventCallerGate caller_gate,
        std::shared_ptr<AlphaOperationalJournal> operational, std::shared_ptr<AlphaDurableJournal> attention,
        bool desktop)
        : root(std::move(installation)), owner(std::move(installation_owner)), zone_name(std::move(zone)),
          clock(event_clock), gate(std::move(caller_gate)), journal(std::move(operational)), durable(std::move(attention)),
          desktop_console(desktop) {}

    void report_problem(std::string name, std::string message, std::string diagnostic) {
        Event event;
        event.name = std::move(name);
        log(event, Kind::external_event_problem, std::move(message), std::move(diagnostic));
    }

    void log(const Event& event, Kind kind, std::string message, std::string diagnostic = {}) {
        app::OperationalContext context;
        context.resource_id = event.id;
        context.resource_name = event.name + ": " + std::move(message);
        context.diagnostic_code = diagnostic;
        journal->emit({kind, app::OperationalOutcome::none, std::move(context)});
        if (kind == Kind::external_event_problem) {
            app::AttentionRecord record;
            record.kind = app::AttentionKind::configured_event;
            record.utc_seconds = clock.unix_seconds();
            record.resource = event.name;
            record.diagnostic = std::move(diagnostic);
            durable->attention(std::move(record));
        }
    }
    bool load_progress() {
        const auto text = app::read_external_event_file(root, owner, app::ExternalEventFile::schedule_progress);
        if (!text) return false;
        if (text->empty()) return true;
        std::istringstream in(*text);
        std::string marker;
        if (!(in >> marker) || marker != "SFX-EXTERNAL-EVENT-PROGRESS-1") return false;
        std::uint64_t id{};
        std::int64_t utc{};
        while (in >> id >> utc) {
            if (!id || !app::valid_utc_seconds(utc) || utc <= 0 || !consumed.emplace(id, utc).second) return false;
        }
        return progress_document(consumed) == *text;
    }
    bool claim(const Event& event, std::int64_t utc) {
        if (!utc) return true;
        consumed[event.id] = utc;
        if (app::publish_external_event_file(root, owner, app::ExternalEventFile::schedule_progress, progress_document(consumed)))
            return true;
        log(event, Kind::external_event_problem, "skipped because schedule progress could not be recorded", "progress_not_saved");
        return false;
    }
    void enqueue(const Event& event, bool cutoff) {
        if (work.count(event.id)) {
            log(event, Kind::external_event_problem, "skipped because its previous run is active", "previous_run_active");
        } else {
            work.emplace(event.id, Work{event, clock.monotonic_millis(), !cutoff, false, {}});
        }
    }
    void refresh(const app::BbsLocalTimeAdapters& zone, std::int64_t now, bool initialize) {
        const auto bytes = app::read_external_event_file(root, owner, app::ExternalEventFile::catalog);
        const auto catalog = !bytes ? std::nullopt : bytes->empty() ?
            std::optional<app::ExternalEventCatalog>{app::ExternalEventCatalog{}} : app::parse_external_events(*bytes);
        if (!catalog) {
            schedules.clear();
            revision = 0;
            if (!reported_configuration_error) {
                report_problem("Configuration", "could not read the protected event list", "event_list_unavailable");
                reported_configuration_error = true;
            }
            return;
        }
        reported_configuration_error = false;
        if (catalog->revision == revision) return;
        std::map<std::uint64_t, Schedule> replacement;
        for (const auto& event : catalog->events) {
            if (!event.enabled) continue;
            const auto old = schedules.find(event.id);
            auto previous = consumed.find(event.id);
            const auto last = previous == consumed.end() ? 0 : previous->second;
            if (old != schedules.end() && app::same_event_schedule(old->second.event, event) &&
                old->second.event.effective_utc == event.effective_utc) {
                replacement.emplace(event.id, Schedule{event, old->second.next});
            } else {
                replacement.emplace(event.id, Schedule{event, app::external_event_slot(event, zone, std::max(now, last))});
            }
            if (!initialize) continue;
            const auto missed = event.run_missed ? app::external_event_slot(event, zone, now, true) : std::nullopt;
            if (missed && *missed > last) {
                if (claim(event, *missed)) enqueue(event, false);
            } else if (event.at_start) {
                enqueue(event, false);
            }
        }
        schedules = std::move(replacement);
        revision = catalog->revision;
    }
    void publish_gate() {
        std::int64_t cutoff{};
        if (!paused) for (const auto& [id, schedule] : schedules) {
            if (schedule.event.exclusive && schedule.event.end_calls && schedule.next &&
                (!cutoff || *schedule.next < cutoff)) cutoff = *schedule.next;
        }
        const auto held = std::any_of(work.begin(), work.end(),
            [](const auto& entry) { return entry.second.event.exclusive; });
        gate.update(held, cutoff);
        active.store(!work.empty());
        const auto now = clock.monotonic_millis();
        std::string activity;
        for (const auto& [id, run] : work) {
            const auto seconds = (now - run.since) / 1000;
            const auto line = run.event.name + (run.process ? "  Running  " : "  Waiting for callers and Doors  ") +
                std::to_string(seconds / 60) + " min " + std::to_string(seconds % 60) + " sec\r\n";
            if (activity.size() + line.size() > 2000) { activity += "More events are active.\r\n"; break; }
            activity += line;
        }
        std::lock_guard<std::mutex> lock(activity_mutex);
        activity_text = std::move(activity);
    }
    void tick(const app::BbsLocalTimeAdapters& zone, std::int64_t now) {
        if (!paused) for (auto& [id, schedule] : schedules) {
            if (!schedule.next || *schedule.next > now) continue;
            const auto due = app::external_event_slot(schedule.event, zone, now, true).value_or(*schedule.next);
            schedule.next = app::external_event_slot(schedule.event, zone, now);
            if (claim(schedule.event, due)) enqueue(schedule.event, schedule.event.end_calls);
        }
        publish_gate();
        const auto mono = clock.monotonic_millis();
        for (auto next = work.begin(); next != work.end();) {
            auto& run = next->second;
            const auto& event = run.event;
            bool done{};
            const auto elapsed = (mono - run.since) / 60000;
            if (run.process) {
                if (const auto code = run.process->poll()) {
                    log(event, *code ? Kind::external_event_problem : Kind::external_event_finished,
                        "finished with exit code " + std::to_string(*code)+" after "+std::to_string((mono-run.since)/1000)+"s", *code ? "command_failed" : "");
                    done = true;
                } else if (!run.warned && event.warn_minutes && elapsed >= event.warn_minutes) {
                    log(event, Kind::external_event_problem, "still running after " +
                        std::to_string(event.warn_minutes) + " minutes", "long_run");
                    run.warned = true;
                }
            } else if (paused || stopping.load()) {
                log(event, Kind::external_event_problem, "cancelled before launch during shutdown", "runtime_stopped");
                done = true;
            } else {
                if (!run.cutoff_requested) {
                    gate.disconnect();
                    run.cutoff_requested = true;
                }
                if (!event.exclusive || gate.empty()) {
                    auto process = std::make_unique<EventProcess>();
                    bool started{};
                    try { started = process->start(event, desktop_console); } catch (...) {}
                    if (started) {
                        run.process = std::move(process);
                        run.since = mono;
                        log(event, Kind::external_event_started, "started");
                    } else {
                        log(event, Kind::external_event_problem, "could not start the configured command", "command_start_failed");
                        done = true;
                    }
                } else if (elapsed >= event.wait_minutes) {
                    log(event, Kind::external_event_problem, "skipped because callers or Doors remained active", "caller_wait_expired");
                    done = true;
                }
            }
            if (done) next = work.erase(next); else ++next;
        }
        publish_gate();
    }
    void run(bool board_start) noexcept {
        try {
            auto rules = Zone::create(zone_name);
            if (!rules || !load_progress()) {
                report_problem("Scheduler", "schedule state is unavailable", "schedule_state_unavailable");
            } else {
                app::BbsLocalTimeAdapters zone(rules->configuration(), *rules, clock);
                bool initialize = true;
                auto refreshed = clock.monotonic_millis();
                while (!stopping.load()) {
                    const auto now = clock.unix_seconds();
                    {
                        std::lock_guard<std::mutex> dispatch(dispatch_mutex);
                        if (stopping.load()) break;
                        if (!paused && (initialize || clock.monotonic_millis() - refreshed >= 1000)) {
                            refresh(zone, now, initialize && board_start);
                            initialize = false;
                            refreshed = clock.monotonic_millis();
                        }
                        tick(zone, now);
                    }
                    std::unique_lock<std::mutex> lock(wait_mutex);
                    wake.wait_for(lock, std::chrono::milliseconds(200), [&] { return stopping.load(); });
                }
            }
        } catch (...) {
            try { report_problem("Scheduler", "scheduler stopped", "scheduler_failed"); }
            catch (...) {}
        }
        for (const auto& [id, run] : work) {
            try { log(run.event, Kind::external_event_problem, "interrupted by Runtime shutdown", "runtime_stopped"); }
            catch (...) {}
        }
        work.clear();
        gate.update(false, 0);
        active.store(false);
        std::lock_guard<std::mutex> lock(activity_mutex);
        activity_text.clear();
    }
};

ExternalEventRunner::ExternalEventRunner(std::filesystem::path root, std::wstring owner, std::string zone,
    const app::IClock& clock, ExternalEventCallerGate gate, std::shared_ptr<AlphaOperationalJournal> journal,
    std::shared_ptr<AlphaDurableJournal> durable, bool desktop_console)
    : impl_(std::make_unique<Impl>(std::move(root), std::move(owner), std::move(zone), clock, std::move(gate),
        std::move(journal), std::move(durable), desktop_console)) {}
ExternalEventRunner::~ExternalEventRunner() { stop(); }
bool ExternalEventRunner::start(bool board_start) {
    try {
        impl_->worker = std::thread([this, board_start] { impl_->run(board_start); });
        return true;
    } catch (...) {
        impl_->gate.update(false, 0);
        return false;
    }
}
void ExternalEventRunner::pause(bool paused) {
    std::lock_guard<std::mutex> dispatch(impl_->dispatch_mutex);
    impl_->paused = paused;
}
void ExternalEventRunner::stop() noexcept {
    impl_->stopping.store(true);
    impl_->wake.notify_all();
    if (impl_->worker.joinable()) impl_->worker.join();
}
bool ExternalEventRunner::busy() const noexcept { return impl_->active.load(); }
std::string ExternalEventRunner::activity() const {
    std::lock_guard<std::mutex> lock(impl_->activity_mutex);
    return impl_->activity_text;
}
} // namespace sfx::apps::runtime
