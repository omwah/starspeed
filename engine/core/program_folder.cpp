#include "core/program_folder.h"

#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace starspeed::core {

std::filesystem::path program_folder() {
#ifdef _WIN32
    wchar_t own[32768];
    const DWORD length = GetModuleFileNameW(nullptr, own, 32768);
    return length > 0 && length < 32768 ? std::filesystem::path(own).parent_path()
                                        : std::filesystem::path();
#else
    std::error_code error;
    const auto self = std::filesystem::read_symlink("/proc/self/exe", error);
    return error ? std::filesystem::path() : self.parent_path();
#endif
}

} // namespace starspeed::core
