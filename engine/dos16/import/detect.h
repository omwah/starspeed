#pragma once

#include "core/error.h"
#include "vfs/vfs.h"

#include <span>
#include <string>
#include <vector>

namespace starspeed::import {

enum class game_id { lightspeed, hyperspeed };

const char* to_string(game_id g);

/// A build of the original game that this engine knows how to read. A build
/// is identified by the SHA-256 of its program files, not by file names.
struct known_build {
    game_id game;
    std::string id;                     ///< stable identifier, e.g. "lightspeed-1990"
    std::string description;            ///< shown to the user
    std::vector<std::string> exe_names; ///< file names the program is shipped under (lower case)
    std::string exe_sha256;
    std::string ovl_name; ///< overlay file (lower case)
    std::string ovl_sha256;
    std::string module_id{}; ///< the id of the game's built-in module
};

/// The builds this engine supports.
const std::vector<known_build>& known_builds();

/// What detection found in a game directory.
struct detection {
    const known_build* build = nullptr;
    std::string exe_name; ///< which of the build's names was found
};

/// Looks for a supported build in `files` (the user's game directory,
/// mounted in the virtual file system).
///
/// On failure the error message says what was found (file names and hashes)
/// and which builds are supported, so the user can tell whether their copy
/// is an unsupported release or the wrong folder.
core::result<detection> detect_game(const vfs::vfs& files);

/// The same, against an explicit list of builds (for tests).
core::result<detection> detect_game(const vfs::vfs& files, std::span<const known_build> builds);

} // namespace starspeed::import
