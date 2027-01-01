#pragma once
// The game of a pack as it would be with the changes held: read by the game's own readers, in the
// order the program reads it, so that what is refused here is what would stop the program.

#include "content/cluster.h"
#include "games/common/campaign/encounters.h"
#include "games/common/host/game_host.h"
#include "games/common/supply/content_source.h"
#include "studio/core/project.h"
#include "vfs/vfs.h"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::studio {

/// Whether `path` is one of a pack's data files, whose single values the studio changes: the data
/// files at its top (`prices.json`), its clusters, its rules, its words and tables (`content/`),
/// and those of its own (`data/`, own_data.h).
bool is_data_file(std::string_view path);

/// Whether `path` may hold a second copy of the systems' page lines (`words/screens.json`): a
/// list `systems` in a file that is no conversation's.
bool is_system_words_file(std::string_view path, std::string_view text);

struct held_game {
    std::unique_ptr<vfs::vfs> files;
    std::unique_ptr<games::host::game_host> host;
    std::unique_ptr<games::supply::content_source> content;
    std::map<int, content::cluster> clusters;
    /// The files the game asked for while it was read, as paths in small letters.
    std::set<std::string> asked;
    /// The text of each of the pack's files as it was read, by its path: of one read with another
    /// text in its place, that text.
    std::shared_ptr<std::map<std::string, std::string>> texts;
    /// The id the pack's own script runs by (empty: it has none).
    std::string script_id;

    const games::hooks::game_data& data() const { return host->data(); }
    /// What a species is called in the game's files; "nobody" and "the player's people" for 0
    /// and 1.
    std::string species_name(int number) const;
    /// The lengths of the legs of a journey as long as `distance` in the cluster `number`.
    std::vector<int> legs(int number, int distance) const;
    /// The same in short, for many long journeys: each length there is, and how many legs have it.
    std::vector<std::pair<int, int>> leg_lengths(int number, int distance) const;
};

/// Reads the game of `pack` with the changes held, and with `with` (files by path) in place of
/// those files. Refused with `errc::unsupported` where a file the game reads is a link: the program
/// follows it and the studio does not, so what is judged here would not be what is played.
core::result<held_game> read_held_game(const project& pack,
                                       const std::map<std::string, std::string>& with = {});

/// `read_held_game`, with an error a person is to read.
core::result<held_game> read_game(const project& pack);

/// The rooms that the scripts of `pack` and of its bundled mods register, by name, as the game
/// finds them: also one registered by a function that is given its name. The studio's own scripts
/// are left out. An error where the game or its scripts cannot be loaded, which then tell nothing.
core::result<std::vector<std::string>> rooms_registered(const project& pack);

/// A talk that the script which registers a room lets it show (`talks`): its name there, the object
/// that says it (empty: each call says which), and whose conversation it is (a name, or else a
/// species' number).
struct offered_talk {
    std::string name, by, talk;
    int species = 0;
};

/// What the scripts of a game offer the steps of a room.
struct script_offers {
    std::vector<offered_talk> talks;  ///< of the room asked about, by name
    std::vector<std::string> actions; ///< the pack's own script's (`starspeed.action`), by name
};

/// What the scripts of `pack` offer the room `name`, the studio's own scripts left out. An error
/// where the game or its scripts cannot be loaded.
core::result<script_offers> offers_to_room(const project& pack, const std::string& name);

/// Whether the game has its values of `file` (`prices.json`) from the program, as the pack has no
/// such file.
bool from_program(const held_game& game, const std::string& file);

/// Why the studio cannot change a file the pack has not (see `from_program`), and what to do.
std::string copy_it_first(const held_game& game, const std::string& file);

/// What would keep a game saved in `before` from being loaded in `after`, one line each: what the
/// two say of their items, systems, peoples and ship, where a saved game goes on, and what lets an
/// earlier game be read. Empty where such a game loads.
std::vector<std::string> what_saves_lack(const held_game& before, const held_game& after);

} // namespace starspeed::studio
