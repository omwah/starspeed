#pragma once
#include "core/error.h"
#include "ext/mod_manifest.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::ext {

/// A player's mod found on disk.
struct found_mod {
    mod_manifest manifest;     ///< its `mod.toml`
    std::filesystem::path dir; ///< its directory
    /// The game brings it (a mod the game bundles, or the game's own script) and it is always on.
    bool by_game = false;
    /// The game's own script: `dir` is the game's own directory, whose files are already the
    /// game's, so they are neither mounted over it nor read again as a mod's data.
    bool own_script = false;
};

/// The program's own modules, as a mod may name them.
struct builtin_names {
    std::vector<std::string> known;   ///< every one the program has
    std::vector<std::string> running; ///< those that load for the game at hand
};

/// A mod left out because it is not for the game at hand.
struct left_out_mod {
    std::string id;
    std::string reason; ///< the module or mod that decides it, said as words that follow the id
};

/// The player's mods.
struct player_mods {
    std::vector<found_mod> mods;          ///< those to load, in load order
    std::vector<std::string> not_enabled; ///< ids of those found but left out by `enabled`
    std::vector<left_out_mod> left_out;   ///< ids of those not for this game, with why
};

/// Finds the mods in `mods_dir`, each `<name>/mod.toml` of any kind, and puts them in load order
/// (dependencies first, otherwise by id). A missing directory is no mods. A malformed manifest, a
/// missing dependency or a conflict is an error naming it. So is a mod to be loaded whose `api` is
/// not `api_version`. With `enabled`, only the mods it names are loaded, and a name that is not
/// there is an error. A mod holding a file of `renamed` (the old path, then the new one) is an
/// error that names both.
///
/// A mod that depends on a built-in module that is not running, or conflicts with one that is, is
/// left out, and so is every mod that depends on a mod left out. Naming a built-in module the
/// program does not have is an error.
///
/// `bundled` are directories of mods the game brings, each with a `mod.toml`: they are found as
/// the others are but are always enabled whatever `enabled` says, are marked `by_game`, and load
/// before the others. A missing `mod.toml` or one that is malformed is an error naming it.
core::result<player_mods>
find_player_mods(const std::filesystem::path& mods_dir,
                 const std::optional<std::vector<std::string>>& enabled = std::nullopt,
                 std::span<const std::pair<std::string_view, std::string_view>> renamed = {},
                 const builtin_names& builtins = {},
                 std::span<const std::filesystem::path> bundled = {});

/// Layers each mod's directory onto `files` as `mod:<id>`, in load order, so that a mod's files shadow the game's
/// and a later mod's an earlier one's: a mod replaces a file by giving the same path. Whatever its kind, a mod's
/// files are layered.
core::result<void> mount_player_mods(vfs::vfs& files, const player_mods& mods);

} // namespace starspeed::ext
