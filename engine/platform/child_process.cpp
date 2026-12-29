#include "platform/child_process.h"

#include "core/words.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
// (After windows.h, which it needs.)
#include <shellapi.h>
#else
#include <csignal>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <memory>

namespace starspeed::platform {
namespace {

#ifdef _WIN32
std::string utf8_of(const wchar_t* wide, int length) {
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide, length, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(bytes > 0 ? bytes : 0), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, length, out.data(), bytes, nullptr, nullptr);
    return out;
}
#endif

/// Whether the variable `name` starts with `prefix`, as the system reads names.
bool starts_as(const std::string& name, const std::string& prefix) {
#ifdef _WIN32
    return name.size() >= prefix.size() &&
           std::equal(prefix.begin(), prefix.end(), name.begin(), [](char a, char b) {
               return std::toupper(static_cast<unsigned char>(a)) ==
                      std::toupper(static_cast<unsigned char>(b));
           });
#else
    return name.starts_with(prefix);
#endif
}

} // namespace

long long process_id() {
#ifdef _WIN32
    return static_cast<long long>(GetCurrentProcessId());
#else
    return static_cast<long long>(getpid());
#endif
}

bool process_runs(long long id) {
#ifdef _WIN32
    const HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(id));
    if (!process)
        return GetLastError() != ERROR_INVALID_PARAMETER;
    const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return running;
#else
    return kill(static_cast<pid_t>(id), 0) == 0 || errno != ESRCH;
#endif
}

bool parent_still_runs(long long parent) {
#ifdef _WIN32
    const HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(parent));
    if (!process)
        return false;
    const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return running;
#else
    // (A process whose parent ends is given to another.)
    return static_cast<long long>(getppid()) == parent;
#endif
}

std::string argument_utf8(int index, const char* given) {
#ifdef _WIN32
    int count = 0;
    if (wchar_t** const wide = CommandLineToArgvW(GetCommandLineW(), &count)) {
        std::string out = index < count
                              ? utf8_of(wide[index], static_cast<int>(wcslen(wide[index])))
                              : std::string(given);
        LocalFree(wide);
        return out;
    }
#else
    (void)index;
#endif
    return given;
}

std::string own_program() {
#ifdef _WIN32
    std::array<wchar_t, 32768> wide{};
    const DWORD n = GetModuleFileNameW(nullptr, wide.data(), static_cast<DWORD>(wide.size()));
    if (n == 0 || n >= wide.size())
        return {};
    return utf8_of(wide.data(), static_cast<int>(n));
#else
    std::array<char, 4096> path{};
    const auto n = readlink("/proc/self/exe", path.data(), path.size());
    if (n <= 0 || static_cast<std::size_t>(n) >= path.size())
        return {};
    return std::string(path.data(), static_cast<std::size_t>(n));
#endif
}

core::result<int> run_child(const std::vector<std::string>& args,
                            const child_environment& environment, std::chrono::milliseconds limit,
                            const child_watch& watch) {
    const auto failed = [] {
        return core::fail(core::errc::io,
                          core::tr("child_process.cannot_start_process", {SDL_GetError()}));
    };
    if (args.empty())
        return core::fail(core::errc::invalid,
                          core::tr("child_process.cannot_start_process_no_program"));
    const std::unique_ptr<SDL_Environment, decltype(&SDL_DestroyEnvironment)> env(
        SDL_CreateEnvironment(true), &SDL_DestroyEnvironment);
    if (!env)
        return failed();
    if (!environment.drop_prefix.empty()) {
        const std::unique_ptr<char*, decltype(&SDL_free)> all(
            SDL_GetEnvironmentVariables(env.get()), &SDL_free);
        for (char** at = all.get(); at && *at; ++at) {
            const std::string one(*at);
            const std::string name = one.substr(0, one.find('='));
            if (starts_as(name, environment.drop_prefix))
                SDL_UnsetEnvironmentVariable(env.get(), name.c_str());
        }
    }
    for (const auto& name : environment.drop)
        SDL_UnsetEnvironmentVariable(env.get(), name.c_str());
    for (const auto& [name, value] : environment.set)
        SDL_SetEnvironmentVariable(env.get(), name.c_str(), value.c_str(), true);

    std::vector<const char*> argv;
    for (const auto& a : args)
        argv.push_back(a.c_str());
    argv.push_back(nullptr);
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER,
                           static_cast<void*>(argv.data()));
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env.get());
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER,
                          SDL_PROCESS_STDIO_NULL);
    SDL_Process* const process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    if (!process)
        return failed();
    int status = -1;
    const auto started = std::chrono::steady_clock::now();
    const auto deadline = started + limit;
    auto heard = started, asked = started;
    std::uint64_t progress = 0;
    bool silent = false;
    bool ended = SDL_WaitProcess(process, false, &status);
    while (!ended && !silent && std::chrono::steady_clock::now() < deadline) {
        SDL_Delay(10);
        ended = SDL_WaitProcess(process, false, &status);
        const auto now = std::chrono::steady_clock::now();
        if (ended || !watch.progress || now - asked < std::chrono::milliseconds(100))
            continue;
        asked = now;
        if (const auto told = watch.progress(); told != progress) {
            progress = told;
            heard = now;
        }
        silent = now - heard >= watch.silence;
    }
    if (!ended) {
        SDL_KillProcess(process, true);
        SDL_WaitProcess(process, true, &status);
    }
    SDL_DestroyProcess(process);
    if (silent)
        return core::fail(core::errc::io, core::tr("child_process.process_gave_no_sign_life",
                                                   {std::to_string(watch.silence.count() / 1000)}));
    if (!ended)
        return core::fail(core::errc::io, core::tr("child_process.process_still_running_after_s",
                                                   {std::to_string(limit.count() / 1000)}));
    return status;
}

struct fed_child::state {
    SDL_Process* process = nullptr;
    SDL_IOStream* input = nullptr;
};

fed_child::fed_child(std::unique_ptr<state> held) : state_(std::move(held)) {}

fed_child::~fed_child() {
    if (!state_->process)
        return;
    SDL_KillProcess(state_->process, true);
    SDL_WaitProcess(state_->process, true, nullptr);
    SDL_DestroyProcess(state_->process);
}

core::result<std::unique_ptr<fed_child>> fed_child::start(const std::vector<std::string>& args) {
    if (args.empty())
        return core::fail(core::errc::invalid,
                          core::tr("child_process.cannot_start_process_no_program"));
#ifndef _WIN32
    // (A program that ends early must be told as a write that failed, not end this one.)
    std::signal(SIGPIPE, SIG_IGN);
#endif
    std::vector<const char*> argv;
    for (const auto& a : args)
        argv.push_back(a.c_str());
    argv.push_back(nullptr);
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER,
                           static_cast<void*>(argv.data()));
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER,
                          SDL_PROCESS_STDIO_NULL);
    auto held = std::make_unique<state>();
    held->process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    if (!held->process)
        return core::fail(core::errc::io,
                          core::tr("child_process.cannot_start_process", {SDL_GetError()}));
    held->input = SDL_GetProcessInput(held->process);
    std::unique_ptr<fed_child> out(new fed_child(std::move(held)));
    if (!out->state_->input)
        return core::fail(core::errc::io,
                          core::tr("child_process.cannot_start_process", {SDL_GetError()}));
    return out;
}

core::result<void> fed_child::write(std::span<const std::uint8_t> bytes,
                                    const std::function<bool()>& give_up) {
    while (state_->input && !bytes.empty() && !(give_up && give_up())) {
        const std::size_t taken = SDL_WriteIO(state_->input, bytes.data(), bytes.size());
        bytes = bytes.subspan(taken);
        if (bytes.empty())
            return {};
        // (The pipe is full while the program works on what it has.)
        const auto status = SDL_GetIOStatus(state_->input);
        if (status != SDL_IO_STATUS_NOT_READY && status != SDL_IO_STATUS_READY)
            break;
        if (taken == 0) {
            if (SDL_WaitProcess(state_->process, false, nullptr))
                break;
            SDL_Delay(1);
        }
    }
    if (bytes.empty())
        return {};
    return core::fail(core::errc::io, core::tr("child_process.program_stopped_taking_input"));
}

core::result<int> fed_child::finish(const std::function<bool()>& give_up) {
    if (!state_->process)
        return core::fail(core::errc::invalid, core::tr("child_process.process_finished_already"));
    if (state_->input)
        SDL_CloseIO(state_->input);
    state_->input = nullptr;
    int status = -1;
    bool ended = SDL_WaitProcess(state_->process, false, &status);
    while (!ended && !(give_up && give_up())) {
        SDL_Delay(5);
        ended = SDL_WaitProcess(state_->process, false, &status);
    }
    if (!ended) {
        SDL_KillProcess(state_->process, true);
        SDL_WaitProcess(state_->process, true, &status);
    }
    SDL_DestroyProcess(state_->process);
    state_->process = nullptr;
    if (!ended)
        return core::fail(core::errc::io, core::tr("child_process.program_could_not_waited"));
    return status;
}

} // namespace starspeed::platform
