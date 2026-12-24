#include "platform/child_process.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#endif

#include <array>
#include <memory>

namespace starspeed::platform {

std::string own_program() {
#ifdef _WIN32
    std::array<wchar_t, 32768> wide{};
    const DWORD n = GetModuleFileNameW(nullptr, wide.data(), static_cast<DWORD>(wide.size()));
    if (n == 0 || n >= wide.size())
        return {};
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(n), nullptr, 0,
                                          nullptr, nullptr);
    std::string out(static_cast<std::size_t>(bytes > 0 ? bytes : 0), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(n), out.data(), bytes, nullptr,
                        nullptr);
    return out;
#else
    std::array<char, 4096> path{};
    const auto n = readlink("/proc/self/exe", path.data(), path.size());
    if (n <= 0 || static_cast<std::size_t>(n) >= path.size())
        return {};
    return std::string(path.data(), static_cast<std::size_t>(n));
#endif
}

core::result<int> run_child(const std::vector<std::string>& args,
                            const child_environment& environment) {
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
            if (name.starts_with(environment.drop_prefix))
                SDL_UnsetEnvironmentVariable(env.get(), name.c_str());
        }
    }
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
    const bool waited = SDL_WaitProcess(process, true, &status);
    SDL_DestroyProcess(process);
    if (!waited)
        return failed();
    return status;
}

} // namespace starspeed::platform
