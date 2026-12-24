#include "core/process_stats.h"

#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
// clang-format off
#include <windows.h>
#include <psapi.h>
// clang-format on
#else
#include <fstream>
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace starspeed::core {

std::string os_name() {
#ifdef _WIN32
    return "Windows";
#elif defined(__APPLE__)
    return "macOS";
#else
    return "Linux";
#endif
}

std::string cpu_name() {
#ifdef _WIN32
    char name[256] = {};
    DWORD size = sizeof(name) - 1;
    if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                     "ProcessorNameString", RRF_RT_REG_SZ, nullptr, name, &size) != ERROR_SUCCESS)
        return {};
    return name;
#else
    std::ifstream in("/proc/cpuinfo");
    for (std::string line; std::getline(in, line);)
        if (line.starts_with("model name")) {
            const auto colon = line.find(':');
            const auto from = line.find_first_not_of(" \t", colon + 1);
            if (colon != std::string::npos && from != std::string::npos)
                return line.substr(from);
        }
    return {};
#endif
}

unsigned cpu_threads() {
    return std::thread::hardware_concurrency();
}

std::uint64_t ram_mib() {
#ifdef _WIN32
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    return GlobalMemoryStatusEx(&status) ? status.ullTotalPhys / (1024 * 1024) : 0;
#else
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long page = sysconf(_SC_PAGESIZE);
    if (pages <= 0 || page <= 0)
        return 0;
    return static_cast<std::uint64_t>(pages) * static_cast<std::uint64_t>(page) / (1024 * 1024);
#endif
}

std::uint64_t peak_memory_mib() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
        return 0;
    return counters.PeakWorkingSetSize / (1024 * 1024);
#else
    rusage used{};
    if (getrusage(RUSAGE_SELF, &used) != 0)
        return 0;
#ifdef __APPLE__
    return static_cast<std::uint64_t>(used.ru_maxrss) / (1024 * 1024); // (bytes)
#else
    return static_cast<std::uint64_t>(used.ru_maxrss) / 1024; // (KiB)
#endif
#endif
}

} // namespace starspeed::core
