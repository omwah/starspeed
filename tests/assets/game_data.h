// Where the tests find the user's own game copies: STARSPEED_DATA names one or more game
// directories, separated as the system's search paths are (':', or ';' on Windows). Tests that need
// a game are skipped without it, unless STARSPEED_REQUIRE_DATA=1, when going without one is a
// failure.
#pragma once

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace starspeed::test {

#ifdef _WIN32
inline constexpr char data_separator = ';';
#else
inline constexpr char data_separator = ':';
#endif

/// The directories of a list such as STARSPEED_DATA's.
inline std::vector<std::filesystem::path> split_data_list(std::string_view list) {
    std::vector<std::filesystem::path> dirs;
    for (std::size_t at = 0; at <= list.size();) {
        auto end = list.find(data_separator, at);
        if (end == std::string_view::npos)
            end = list.size();
        if (end > at)
            dirs.emplace_back(list.substr(at, end - at));
        at = end + 1;
    }
    return dirs;
}

inline std::vector<std::filesystem::path> data_dirs() {
    const char* env = std::getenv("STARSPEED_DATA");
    return split_data_list(env ? env : "");
}

inline bool data_required() {
    const char* env = std::getenv("STARSPEED_REQUIRE_DATA");
    return env && std::string_view(env) == "1";
}

/// To be called where a test finds no game it can use: a failure when one is required. (The test
/// then skips itself, and a failed test stays failed.)
inline void missing_data(std::string_view what) {
    if (data_required())
        ADD_FAILURE() << "STARSPEED_REQUIRE_DATA is set and STARSPEED_DATA has " << what;
}

/// The first of the directories that holds a file of this name (in any case), or an empty path.
inline std::filesystem::path find_game_dir(std::string_view marker) {
    const auto lower = [](std::string s) {
        for (auto& c : s)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    const auto wanted = lower(std::string(marker));
    for (const auto& dir : data_dirs()) {
        std::error_code error;
        for (std::filesystem::directory_iterator entry(dir, error), end; !error && entry != end;
             entry.increment(error)) {
            if (lower(entry->path().filename().string()) == wanted)
                return dir;
        }
    }
    missing_data("no directory with " + std::string(marker));
    return {};
}

} // namespace starspeed::test
