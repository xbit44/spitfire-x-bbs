#pragma once

#include "sfx/application/durable_journal.hpp"
#include "sfx/application/new_caller_names.hpp"
#include <filesystem>
#include <memory>
#include <functional>

namespace sfx::platform::win32 {
class WindowsDurableJournalFiles final : public application::IDurableJournalFiles {
public:
    WindowsDurableJournalFiles(std::filesystem::path root, std::wstring owner_sid);
    ~WindowsDurableJournalFiles();
    std::optional<application::JournalFileState> inspect(application::DurableJournalKind) override;
    std::optional<std::string> read(application::DurableJournalKind, std::uint64_t, std::size_t) override;
    bool append(application::DurableJournalKind, const application::JournalFileState&, std::string_view) override;
    bool archive_and_reopen(application::DurableJournalKind) override;
    bool configure(const application::LoggingConfiguration&) noexcept;
    // Independent of SQLite. No text or paths supplied by a caller.
    static bool retain_stop_notice(const std::filesystem::path&,const std::wstring&,bool snapshot) noexcept;
    bool transfer_stop_notices(bool snapshot_first,const std::function<bool(bool,std::int64_t)>& accept) noexcept;
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

application::NewCallerNames load_new_caller_names(const std::filesystem::path& root,
    const std::wstring& owner_sid) noexcept;
} // namespace sfx::platform::win32
