#pragma once
// Starting a game from a pack.

#include "ext/registry.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/game_data.h"
#include "games/common/pack/pack_manifest.h"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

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

/// Makes the game draw as its `[display]` says: with `truecolour`, in the truecolour presentation
/// whose picture is `width` x `height` pixels, each screen at the whole pixels to a unit that fill
/// it. Without `truecolour` (or without a `[display]`) the presentation is left as the game's
/// modules made it. Call once the modules have loaded.
void apply_display(ext::registry& services, const pack_manifest& manifest);

/// The file of a pack that names its sounds, at its top.
inline constexpr std::string_view cues_file = "cues.json";

/// Gives `data` the pack's own `cues.json` (the copy in the pack itself, not a mod's over it), as
/// the whole list of the game's sounds, and lets mods' `cues.json` go over it; a pack without one
/// has no sounds until a mod adds them. What is wrong with it but does not stop it (a looping MP3)
/// is added to `warnings`.
core::result<void> read_pack_cues(const vfs::vfs& files, hooks::game_data& data,
                                  std::vector<std::string>& warnings);

/// Reads the pack in `files` (which must outlive the result, and hold the pack, with any mods over
/// it) and starts its game, saving to `save_dir`.
core::result<loaded_pack> load_pack(const vfs::vfs& files, const std::filesystem::path& save_dir,
                                    core::shared_rng chance = {});
/// The same for a manifest already read (so that one place decides what the pack is).
core::result<loaded_pack> load_pack(const vfs::vfs& files, pack_manifest manifest,
                                    const std::filesystem::path& save_dir,
                                    core::shared_rng chance = {});

} // namespace starspeed::games::pack
