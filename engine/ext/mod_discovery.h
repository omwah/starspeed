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
};

/// The player's mods.
struct player_mods {
    std::vector<found_mod> mods;          ///< those to load, in load order
    std::vector<std::string> not_enabled; ///< ids of those found but left out by `enabled`
};

/// Finds the mods in `mods_dir`, each `<name>/mod.toml` of any kind, and puts them in load order (dependencies
/// first, otherwise by id). A missing directory is no mods. A malformed manifest, a missing dependency or a conflict
/// is an error naming it. With `enabled`, only the mods it names are loaded, and a name that is not there is an
/// error. A mod holding a file of `renamed` (the old path, then the new one) is an error that names both.
core::result<player_mods> find_player_mods(
    const std::filesystem::path& mods_dir, const std::optional<std::vector<std::string>>& enabled = std::nullopt,
    std::span<const std::pair<std::string_view, std::string_view>> renamed = {});

/// Layers each mod's directory onto `files` as `mod:<id>`, in load order, so that a mod's files shadow the game's
/// and a later mod's an earlier one's: a mod replaces a file by giving the same path. Whatever its kind, a mod's
/// files are layered.
core::result<void> mount_player_mods(vfs::vfs& files, const player_mods& mods);

} // namespace starspeed::ext
