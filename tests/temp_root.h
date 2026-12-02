#pragma once
// Where a test process keeps the files it makes: a folder of its own, named for the process,
// removed when the process ends. Tests that ran at the same time (several suites at once, or the
// same test in two checkouts) would otherwise write to the same fixed folder and break one another.

#include "temp_root.h"

#include <filesystem>
#include <string>
#include <system_error>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace starspeed::test_files {

/// The folder this process keeps its test files in (made on first use, removed at exit).
inline const std::filesystem::path& temp_root() {
    struct root {
        std::filesystem::path dir;
        root() {
#ifdef _WIN32
            const auto process = static_cast<long>(_getpid());
#else
            const auto process = static_cast<long>(getpid());
#endif
            dir = std::filesystem::temp_directory_path() /
                  ("starspeed_tests_" + std::to_string(process));
            std::error_code ignored;
            std::filesystem::create_directories(dir, ignored);
        }
        ~root() {
            std::error_code ignored;
            std::filesystem::remove_all(dir, ignored);
        }
    };
    static const root once;
    return once.dir;
}

} // namespace starspeed::test_files
