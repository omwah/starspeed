#include "studio/core/run_program.h"

#include "studio/core/strings.h"

#include <cstddef>
#include <fstream>
#include <iterator>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace starspeed::studio {

namespace fs = std::filesystem;

namespace {

std::string printed_in(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    std::erase(text, '\r');
    return text;
}

#ifdef _WIN32
std::wstring wide_of(const std::string& text) {
    return fs::path(std::u8string(text.begin(), text.end())).wstring();
}

/// One argument of a command line, quoted as the C runtime reads it back.
std::wstring quoted(const std::wstring& arg) {
    std::wstring out = L"\"";
    std::size_t slashes = 0;
    for (const wchar_t c : arg) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        out.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, L'\\');
    return out + L"\"";
}
#endif

} // namespace

long long own_process_id() {
#ifdef _WIN32
    return static_cast<long long>(GetCurrentProcessId());
#else
    return static_cast<long long>(getpid());
#endif
}

core::result<program_run> run_program(const fs::path& program, const std::vector<std::string>& args,
                                      const fs::path& capture, std::chrono::seconds limit,
                                      const std::atomic<bool>* stop) {
    const auto failed = [&](const std::string& why) {
        const auto name = program.u8string();
        return core::fail(core::errc::io,
                          tr("run_program.program", {std::string(name.begin(), name.end()), why}));
    };
    const auto until = std::chrono::steady_clock::now() + limit;
    program_run out;
#ifdef _WIN32
    std::wstring line = quoted(program.wstring());
    for (const auto& a : args)
        line += L" " + quoted(wide_of(a));
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE into = CreateFileW(capture.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (into == INVALID_HANDLE_VALUE)
        return failed(tr("run_program.ran_but_output_could_not"));
    STARTUPINFOW start{};
    start.cb = sizeof(start);
    start.dwFlags = STARTF_USESTDHANDLES;
    start.hStdOutput = start.hStdError = into;
    PROCESS_INFORMATION made{};
    // (A job holds the program and every program it starts, so that they end together: stopped,
    // or with this process.)
    const HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
    }
    const BOOL started =
        CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE,
                       CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &start, &made);
    CloseHandle(into);
    if (!started) {
        if (job)
            CloseHandle(job);
        return failed(tr("run_program.could_not_started"));
    }
    const bool held = job && AssignProcessToJobObject(job, made.hProcess);
    ResumeThread(made.hThread);
    bool ended = false;
    while (!ended && std::chrono::steady_clock::now() < until && !(stop && stop->load()))
        ended = WaitForSingleObject(made.hProcess, 50) == WAIT_OBJECT_0;
    DWORD status = 1;
    if (ended)
        GetExitCodeProcess(made.hProcess, &status);
    else if (held)
        TerminateJobObject(job, 1);
    else
        TerminateProcess(made.hProcess, 1);
    WaitForSingleObject(made.hProcess, INFINITE);
    if (job)
        CloseHandle(job);
    CloseHandle(made.hThread);
    CloseHandle(made.hProcess);
    if (!ended && stop && stop->load())
        return failed(tr("run_program.stopped_before_done"));
    if (!ended)
        return failed(tr("run_program.did_not_finish_time_stopped"));
    // (A crash's status is past any a program of ours gives.)
    out.status = status < 256 ? static_cast<int>(status) : -1;
#else
    std::string name = program.string();
    std::vector<std::string> kept = args;
    std::vector<char*> argv{name.data()};
    for (auto& a : kept)
        argv.push_back(a.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&actions, 1, capture.c_str(), O_WRONLY | O_CREAT | O_TRUNC,
                                     0600);
    posix_spawn_file_actions_adddup2(&actions, 1, 2);
    pid_t pid = 0;
    const int started = posix_spawn(&pid, name.c_str(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (started != 0)
        return failed(tr("run_program.could_not_started"));
    int status = 0;
    for (;;) {
        const pid_t done = waitpid(pid, &status, WNOHANG);
        if (done == pid)
            break;
        if (done < 0 && errno != EINTR)
            return failed(tr("run_program.lost_while_ran"));
        const bool asked = stop && stop->load();
        if (asked || std::chrono::steady_clock::now() > until) {
            // (Asked first, so that it takes away what it was making and stops what it
            // started.)
            kill(pid, SIGTERM);
            const auto patience = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            pid_t gone = 0;
            while ((gone = waitpid(pid, &status, WNOHANG)) == 0 &&
                   std::chrono::steady_clock::now() < patience)
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            if (gone == 0) {
                kill(pid, SIGKILL);
                waitpid(pid, &status, 0);
            }
            return failed(asked ? tr("run_program.stopped_before_done")
                                : tr("run_program.did_not_finish_time_stopped"));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    out.status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
    out.printed = printed_in(capture);
    return out;
}

} // namespace starspeed::studio
