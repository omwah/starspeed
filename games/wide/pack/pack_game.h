#pragma once
// Starting a game from a pack.

#include "ext/mod_discovery.h"
#include "ext/registry.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/game_data.h"
#include "games/wide/pack/pack_manifest.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::pack {

/// Whether `files` holds a pack (a `game.toml`).
bool holds_pack(const vfs::vfs& files);

/// Reads the manifest of the pack in `files`; `game_modules` are the built-in modules a game may
/// name besides the common one (see `read_pack_manifest`).
core::result<pack_manifest> read_manifest(const vfs::vfs& files,
                                          std::span<const std::string_view> game_modules = {});

/// The directories of the mods the pack bundles, in the pack at `pack_dir`: each is checked to be
/// a directory (that does not lead out of the pack by a link) with a `mod.toml`. A fault is
/// reported naming `game.toml` and the mod.
core::result<std::vector<std::filesystem::path>>
bundled_mod_dirs(const std::filesystem::path& pack_dir, const pack_manifest& manifest);

/// The pack's own scripts as a mod of the game's (empty: it has none): its id is the pack's, it
/// runs the script named in the manifest and then requires each script of `scripts/movements/` and then of `scripts/studio/`, in the
/// order of their names, and its directory is the pack's. Checks that the files are there.
core::result<std::optional<ext::found_mod>> own_script_mod(const std::filesystem::path& pack_dir,
                                                           const pack_manifest& manifest);

/// Puts the game's own script (if any) first in the load order of `mods`. Refused if a mod already
/// has its id.
core::result<void> add_own_script(ext::player_mods& mods, std::optional<ext::found_mod> script);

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

/// Gives the program's actions the default keys of the manifest's `[bindings]`, once the modules
/// have loaded: the player's settings go over them, and "restore defaults" comes back to them. What
/// cannot be given (an action that is none of the program's, a code that is no key, button or mouse
/// button) is left out, a sentence for each in what is returned. The codes the menus always have
/// (`ui::always_bound`) stay. What the manifest says the actions are meant to share
/// (`[shared_keys]`) is kept with them.
std::vector<std::string> apply_pack_bindings(ui::action_registry& actions,
                                             const pack_manifest& manifest);

/// Takes the actions of the weapons the game leaves out (`without` of `rules/fight_shape.json`)
/// from those that have keys and that the Keys page offers. The guided missile's stays, as it is
/// the save key too, with Alt held, and is called that alone.
void leave_out_weapon_actions(ui::action_registry& actions,
                              const combat::weapons_left_out& without);

/// Makes the game draw as its `[display]` says: with `truecolour`, in the truecolour presentation
/// whose picture is `width` x `height` pixels, each screen at the whole pixels to a unit that fill
/// it. Without `truecolour` (or without a `[display]`) the presentation is left as the game's
/// modules made it; but where a room of `files` is over a backdrop in full colour, or a sprite of
/// them is in full colour, what it draws with can show the picture's own colours, and everything
/// else is drawn as before. Call once the modules have loaded. With `files` (which must outlive the
/// game) the meshes the pack lists in `models/<set>.json` are drawn where its screens draw a model
/// of that set.
void apply_display(ext::registry& services, const pack_manifest& manifest,
                   const vfs::vfs* files = nullptr);

/// Whether a room's set file of `files` (`rooms/*.json`) names a backdrop, or a picture that may
/// stand in for it, that is in full colour (an RGB or RGBA PNG).
bool has_full_colour_room(const vfs::vfs& files);

/// Whether a sprite of `files` (`sprites/*.json` by its sheet, `sprites/*.ase`) is in full colour.
bool has_full_colour_sprite(const vfs::vfs& files);

/// The file of a pack that names its sounds, at its top.
inline constexpr std::string_view cues_file = "cues.json";

/// Gives `data` the pack's own `cues.json` (the copy in the pack itself, not a mod's over it), as
/// the whole list of the game's sounds, and lets mods' `cues.json` go over it; a pack without one
/// has no sounds until a mod adds them. What is wrong with it but does not stop it (a looping MP3)
/// is added to `warnings`.
core::result<void> read_pack_cues(const vfs::vfs& files, hooks::game_data& data,
                                  std::vector<std::string>& warnings);

/// Gives `data` the numbers of the pack's own `rules/numbers.json` (the copy in the pack itself,
/// not a mod's over it). A pack without one has the original games' numbers, unless it has
/// `own_rules` (set in `data` by `apply_pack_options`): then it must give every number, and is
/// refused naming the file if it does not. It also gives `data` the list of items of the pack's own
/// `rules/items.json`, which a game with `own_rules` must give too.
core::result<void> read_pack_numbers(const vfs::vfs& files, hooks::game_data& data);

/// Gives `data` the layout of the pack's own `rules/species_fields.json` (the copy in the pack
/// itself, not a mod's over it): the aliens its game has room for and the fields each keeps, by
/// name. A pack without one has the original games' records, unless it has `own_rules` (set in
/// `data` by `apply_pack_options`): then it must give one, and is refused naming the file if it
/// does not.
core::result<void> read_pack_species_fields(const vfs::vfs& files, hooks::game_data& data);

/// Gives `data` the layout of the pack's own `rules/systems.json` (the copy in the pack itself, not
/// a mod's over it): the places a system has for deposits, the kinds of deposit and the fields a
/// system keeps. A pack without one has the original games' systems, unless it has `own_rules`:
/// then it must give one, and is refused naming the file if it does not.
core::result<void> read_pack_systems(const vfs::vfs& files, hooks::game_data& data);

/// Gives `data` the game's own data files that sit in the pack itself (not a mod's over it),
/// whichever module it runs on, and notes which they are (`pack_files`): `species.json`,
/// `clusters.json`, `encounters.json`, `prices.json`, `talk_prices.json` and `game.json`, in that
/// order, each by `add_game_data`, so a fault names the file and the key. Call it after the
/// numbers, the items, the species' fields and the systems are read (the species and the prices
/// are read by them), and before the modules load. A file the pack leaves out changes nothing (a
/// module of the program that ships such a file then gives its own copy); one that cannot be read
/// is refused.
core::result<void> read_pack_game_data(const vfs::vfs& files, hooks::game_data& data);

/// For a pack with `own_rules`: checks that the descriptions it keeps in records are its own and
/// not the original games' by default: a `layouts/talk.json` gives `choices` and `buttons`, and
/// each outcome of a `layouts/ending.json` is an object with a `name`. A record the pack does not
/// have is not asked for (the screen it lays out is withheld). Refused naming the file and the
/// place.
core::result<void> read_pack_descriptions(const vfs::vfs& files, const hooks::game_data& data);

/// Refuses a pack (or a mod over it) that still has a JSON file directly in `scenes/`, where the
/// 2D scenes were read before they went to `scenes/2d/`: one line for each file, saying where it
/// (and the picture it names) goes and that `starspeed-pack folders --fix` moves it.
core::result<void> refuse_old_scenes(const vfs::vfs& files);

/// Leaves out of `mods` each of the player's mods (not the game's own script, nor a mod the game
/// bundles) that still has a JSON file directly in its `scenes/`: it is put among the mods left
/// out with the words that say where each file goes, and so is every mod that depends on one left
/// out. The game itself runs; a pack or a bundled mod with such a file is still refused
/// (`refuse_old_scenes`). Call it before the mods are mounted.
void leave_out_old_scene_mods(ext::player_mods& mods);

/// Reads the pack in `files` (which must outlive the result, and hold the pack, with any mods over
/// it) and starts its game, saving to `save_dir`.
core::result<loaded_pack> load_pack(const vfs::vfs& files, const std::filesystem::path& save_dir,
                                    core::shared_rng chance = {});
/// The same for a manifest already read (so that one place decides what the pack is).
core::result<loaded_pack> load_pack(const vfs::vfs& files, pack_manifest manifest,
                                    const std::filesystem::path& save_dir,
                                    core::shared_rng chance = {});

} // namespace starspeed::games::pack
