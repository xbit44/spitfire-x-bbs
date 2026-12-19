#pragma once
#include "sfx/application/operational_configuration.hpp"
#ifdef _WIN32
#include "sfx/platform/win32/durable_journal_files.hpp"
#else
#include "sfx/platform/linux/durable_journal_files.hpp"
#endif
#include <cstdio>
#include <ctime>
#include <mutex>

namespace sfx::apps::runtime::system_log {
// Low-frequency lifecycle events only. Callers supply fixed prose, validated
// listener addresses or internal reason codes. Never record request bodies.
inline void write(const std::filesystem::path& root, const std::wstring& owner,
                  std::string text, const char* severity="INFO") noexcept {
    try {
        static std::mutex guard;
        std::lock_guard<std::mutex> lock(guard);
        constexpr auto kind = application::DurableJournalKind::system;
        constexpr std::uint64_t limit = 10ULL*1024*1024;
        const auto now = std::time(nullptr);
        std::tm stamp{};
#ifdef _WIN32
        if (gmtime_s(&stamp, &now)) return;
        platform::win32::WindowsDurableJournalFiles files(root,owner);
#else
        if (!gmtime_r(&now,&stamp)) return;
        platform::linux_host::LinuxDurableJournalFiles files(root,owner);
#endif
        char formatted[32]{};
        if (!std::strftime(formatted,sizeof formatted,"%Y-%m-%d %H:%M:%S UTC",&stamp)) return;
        if (text.size()>800) text.resize(800);
        for (auto& c:text) if (static_cast<unsigned char>(c)<32 || c==127) c=' ';
        const std::string line = std::string(formatted)+" "+severity+"  "+text+"\r\n";
        auto state=files.inspect(kind);
        if (state && (state->bytes+line.size()>limit)) {
            if (!files.archive_and_reopen(kind)) state.reset();
            else state=files.inspect(kind);
        }
        if (state && files.append(kind,*state,line)) return;
    } catch (...) { /* Never turn a diagnostic write into a startup failure. */ }
    std::fputs("Cannot write system.log. Check log folder permissions and disk space.\n",stderr);
}
inline void online(const std::filesystem::path& root,const std::wstring& owner,
                   const application::OperationalConfiguration& config) {
    if (config.telnet.enabled) write(root,owner,"Telnet listening on "+config.telnet.bind_address+":"+std::to_string(config.telnet.port));
    if (config.ssh.enabled) write(root,owner,"SSH listening on "+config.ssh.bind_address+":"+std::to_string(config.ssh.port));
    write(root,owner,"BBS online. Configured nodes: "+std::to_string(config.logical_nodes));
}
}
