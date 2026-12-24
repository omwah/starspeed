#pragma once
// Running a program from a test through the system's shell, and what it printed. On Windows the
// shell is cmd.exe, which strips the first and the last quote of a command that starts with one,
// and a program's stdout and stderr are in text mode: a line it prints ends "\r\n" in the file.

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#ifndef _WIN32
#include <sys/wait.h>
#endif

namespace starspeed::test_files {

/// Runs `command` (the program's quoted path and its options), its stdout and stderr together to
/// the file `out`; its exit status (-1 where it did not end of itself).
inline int run_program(const std::string& command, const std::filesystem::path& out) {
    std::string line = command + " > \"" + out.string() + "\" 2>&1";
#ifdef _WIN32
    line = "\"" + line + "\"";
    return std::system(line.c_str());
#else
    const int status = std::system(line.c_str());
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

/// What a program printed to `file`, each line ended by "\n" alone on every system.
inline std::string printed_text(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
#ifdef _WIN32
    for (auto at = text.find("\r\n"); at != std::string::npos; at = text.find("\r\n", at))
        text.erase(at, 1);
#endif
    return text;
}

} // namespace starspeed::test_files
