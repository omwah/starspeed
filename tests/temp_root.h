#pragma once
// Where a test process keeps the files it makes: a folder of its own, named for the process,
// removed when the process ends. Tests that ran at the same time (several suites at once, or the
// same test in two checkouts) would otherwise write to the same fixed folder and break one another.

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <system_error>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace starspeed::test_files {

/// The folder this process keeps its test files in (made empty on first use, removed at exit).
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
            // (A process of the same number before this one may have left its files: they go.)
            std::error_code ignored;
            std::filesystem::remove_all(dir, ignored);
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

/// All the file at `path` holds (nothing, where it cannot be read), read in one piece: tests read
/// whole packs, of hundreds of megabytes, and a byte at a time that is most of what they do.
inline std::string read_whole(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in)
        return {};
    std::string text(static_cast<std::size_t>(std::max<std::streamoff>(in.tellg(), 0)), '\0');
    in.seekg(0);
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<std::size_t>(in.gcount()));
    return text;
}

} // namespace starspeed::test_files
