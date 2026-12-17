#pragma once
#include "sfx/application/external_events.hpp"
#include <algorithm>
#include <filesystem>
#include <optional>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace sfx::apps::runtime {
#ifndef _WIN32
inline std::optional<std::vector<std::string>> event_arguments(std::string_view text) {
    std::vector<std::string> values;
    std::string item;
    char quote{};
    bool started{};
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\\' && quote != '\'') {
            if (++i == text.size()) return {};
            item += text[i];
        } else if ((c == '"' || c == '\'') && (!quote || quote == c)) {
            quote = quote ? 0 : c;
        } else if (c == ' ' && !quote) {
            if (started) values.push_back(std::move(item));
            item.clear();
            started = false;
            continue;
        } else {
            item += c;
        }
        started = true;
    }
    if (quote) return {};
    if (started) values.push_back(std::move(item));
    return values;
}
#endif

class EventProcess final {
public:
    EventProcess() = default;
    EventProcess(const EventProcess&) = delete;
    EventProcess& operator=(const EventProcess&) = delete;
    ~EventProcess() { cancel(); }
    bool start(const application::ExternalEvent& event, [[maybe_unused]] bool desktop_console) {
        const auto program = std::filesystem::u8path(event.program);
        const auto directory = std::filesystem::u8path(event.directory);
        if (!program.is_absolute() || !directory.is_absolute() || !std::filesystem::is_regular_file(program) ||
            !std::filesystem::is_directory(directory)) return false;
#ifdef _WIN32
        auto image = program.native();
        if (image.find(L'"') != image.npos) return false;
        auto extension = program.extension().wstring();
        std::transform(extension.begin(), extension.end(), extension.begin(),
            [](wchar_t ch) { return ch >= L'A' && ch <= L'Z' ? ch + L'a' - L'A' : ch; });
        auto command = L"\"" + image + L"\"";
        if (!event.arguments.empty()) command += L" " + std::filesystem::u8path(event.arguments).wstring();
        if (extension == L".bat" || extension == L".cmd") {
            wchar_t system[MAX_PATH]{};
            const auto length = GetSystemDirectoryW(system, MAX_PATH);
            if (!length || length >= MAX_PATH || image.find(L'%') != image.npos) return false;
            image = std::wstring(system, length) + L"\\cmd.exe";
            command = L"\"" + image + L"\" /d /v:off /s /c \"" + command + L"\"";
        }
        job_ = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION policy{};
        policy.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!job_ || !SetInformationJobObject(job_, JobObjectExtendedLimitInformation, &policy, sizeof(policy)))
            return false;
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        std::wstring title;
        if (desktop_console) {
            title = L"SFX Event - " + std::filesystem::u8path(event.name).wstring();
            startup.lpTitle = title.data();
            startup.dwFlags = STARTF_USESHOWWINDOW;
            startup.wShowWindow = SW_SHOWMINNOACTIVE;
        }
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(image.c_str(), command.data(), nullptr, nullptr, FALSE,
                CREATE_SUSPENDED | (desktop_console ? CREATE_NEW_CONSOLE : CREATE_NO_WINDOW),
                nullptr, directory.c_str(), &startup, &process)) return false;
        process_ = process.hProcess;
        const bool started = AssignProcessToJobObject(job_, process_) && ResumeThread(process.hThread) != DWORD(-1);
        CloseHandle(process.hThread);
        if (!started) cancel();
        return started;
#else
        auto parsed = event_arguments(event.arguments);
        if (!parsed) return false;
        parsed->insert(parsed->begin(), event.program);
        std::vector<char*> argv;
        for (auto& arg : *parsed) argv.push_back(arg.data());
        argv.push_back(nullptr);
        posix_spawn_file_actions_t actions;
        if (posix_spawn_file_actions_init(&actions) != 0) return false;
        posix_spawnattr_t attr;
        const bool attributes = posix_spawnattr_init(&attr) == 0;
        const bool prepared = attributes && !posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP) &&
            !posix_spawnattr_setpgroup(&attr, 0) && !posix_spawn_file_actions_addchdir_np(&actions, directory.c_str()) &&
            !posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0) &&
            !posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0) &&
            !posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO);
        pid_t pid{};
        const bool started = prepared && !posix_spawn(&pid, program.c_str(), &actions, &attr, argv.data(), environ);
        if (attributes) posix_spawnattr_destroy(&attr);
        posix_spawn_file_actions_destroy(&actions);
        if (started) pid_ = pid;
        return started;
#endif
    }
    std::optional<std::int64_t> poll() {
#ifdef _WIN32
        const auto result = WaitForSingleObject(process_, 0);
        if (result == WAIT_TIMEOUT) return {};
        DWORD code{};
        if (result != WAIT_OBJECT_0 || !GetExitCodeProcess(process_, &code)) return -1;
        CloseHandle(process_);
        process_ = nullptr;
        return code;
#else
        int status{};
        const auto result = waitpid(pid_, &status, WNOHANG);
        if (!result || (result < 0 && errno == EINTR)) return {};
        pid_ = 0;
        if (result < 0) return -1;
        return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
#endif
    }
private:
    void cancel() noexcept {
#ifdef _WIN32
        if (job_) {
            CloseHandle(job_);
            job_ = nullptr;
        }
        if (process_) {
            TerminateProcess(process_, ERROR_CANCELLED);
            WaitForSingleObject(process_, INFINITE);
            CloseHandle(process_);
            process_ = nullptr;
        }
#else
        if (pid_ > 0) {
            kill(-pid_, SIGKILL);
            while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {}
            pid_ = 0;
        }
#endif
    }
#ifdef _WIN32
    HANDLE process_{}, job_{};
#else
    pid_t pid_{};
#endif
};

} // namespace sfx::apps::runtime
