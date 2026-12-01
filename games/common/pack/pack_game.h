#pragma once
// Starting a game from a pack.

#include "games/common/campaign/campaign.h"
#include "games/common/hooks/game_data.h"
#include "games/common/pack/pack_manifest.h"

#include <filesystem>
#include <memory>

namespace starspeed::games::pack {

/// Whether `files` holds a pack (a `game.toml`).
bool holds_pack(const vfs::vfs& files);

/// Reads the manifest of the pack in `files`.
core::result<pack_manifest> read_manifest(const vfs::vfs& files);

/// The module a pack's game runs on besides the common one: the one its manifest names, or the pack
/// module (which brings its front end) when it names the common one.
std::string module_of(const pack_manifest& manifest);

/// A pack's game, loaded: its manifest and its campaign, which a saved game names by the pack's id.
struct loaded_pack {
    pack_manifest manifest;
    std::unique_ptr<common::campaign> campaign;
};

/// Gives `data` what the manifest says of the game's options: no conversations of an original's, no
/// saved game of one, and the tables of `game.toml`.
core::result<void> apply_pack_options(hooks::game_data& data, const pack_manifest& manifest);

/// Reads the pack in `files` (which must outlive the result, and hold the pack, with any mods over
/// it) and starts its game, saving to `save_dir`.
core::result<loaded_pack> load_pack(const vfs::vfs& files, const std::filesystem::path& save_dir,
                                    core::shared_rng chance = {});
/// The same for a manifest already read (so that one place decides what the pack is).
core::result<loaded_pack> load_pack(const vfs::vfs& files, pack_manifest manifest,
                                    const std::filesystem::path& save_dir,
                                    core::shared_rng chance = {});

} // namespace starspeed::games::pack
