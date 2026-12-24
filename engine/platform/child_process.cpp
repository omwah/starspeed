#include "platform/child_process.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
// (After windows.h, which it needs.)
#include <shellapi.h>
#else
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <cctype>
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
        return core::fail(core::errc::io, std::string("cannot start a process: ") + SDL_GetError());
    };
    if (args.empty())
        return core::fail(core::errc::invalid, "cannot start a process: no program");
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
        return core::fail(core::errc::io, "its process gave no sign of life for " +
                                              std::to_string(watch.silence.count() / 1000) +
                                              " s and was stopped");
    if (!ended)
        return core::fail(core::errc::io, "its process was still running after " +
                                              std::to_string(limit.count() / 1000) +
                                              " s and was stopped");
    return status;
}

} // namespace starspeed::platform
