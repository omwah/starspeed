#pragma once
#include "core/error.h"
#include "games/common/combat/ship_stats.h"
#include "games/common/combat/species_makers.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/species_handlers.h"
#include "games/common/ui/colour_places.h"

#include <array>
#include <string>
#include <string_view>
#include <vector>

/// A game's data files: `species.json`, `clusters.json`, `encounters.json`, `game.json` and
/// `cues.json`.
namespace starspeed::games::common {

/// The data file of price rows, which no module of the program ships: a species without a row in it trades at the
/// program's prices.
inline constexpr std::string_view prices_file = "prices.json";

/// The data file of a talk's special offers (`{"tables": {name: {"sells": ..., "buys": ...}}}`,
/// each a whole price row as `prices.json` writes one), which no module of the program ships. A
/// conversation that opens the trade page by a table's name trades at that row instead of the
/// species' own.
inline constexpr std::string_view talk_prices_file = "talk_prices.json";

/// The data file of rule numbers (the tank, the craft store, the table's places and the starting
/// pods), which no module of the program ships: a game without one has the original games' numbers.
/// A pack's game gives it at this path.
inline constexpr std::string_view numbers_file = "rules/numbers.json";

/// The data file of a game's list of items (an id, a family, a name and a kind each), which no
/// module of the program ships: a game without one has the original games' 23 items. A pack's game
/// gives it at this path.
inline constexpr std::string_view items_file = "rules/items.json";
/// The data file that describes a game's own species and their fields (the aliens it has room for,
/// each field's name and range), which no module of the program ships: a game without one has the
/// original games' records. A pack's game gives it at this path.
inline constexpr std::string_view species_fields_file = "rules/species_fields.json";

/// The data file that describes a game's own systems (the places a system has for deposits, the
/// kinds of deposit and what each yields, the fields a system keeps), which no module of the
/// program ships: a game without one has the original games' systems. A pack's game gives it at
/// this path.
inline constexpr std::string_view systems_file = "rules/systems.json";

/// The data file that says where a game may be saved (the screens it may be saved at, the pages
/// inside them, and where a save made elsewhere resumes), which no module of the program ships: a
/// game without one saves as the original games do. A pack's game gives it at this path.
inline constexpr std::string_view saving_file = "rules/saving.json";
/// Where a new game starts.
inline constexpr std::string_view new_game_file = "rules/new_game.json";
/// The data file of the fight's numbers (how the player's craft and guns are made, the ranges and
/// timers of the fight's rules), which no module of the program ships: a game without one has the
/// original games' numbers. A pack's game gives it at this path.
inline constexpr std::string_view fight_file = "rules/fight.json";

/// The data file of a fight's shape (the places of the table of objects and the kinds of craft the
/// player launches), which no module of the program ships: a game without one has the original
/// games' shape. A pack's game gives it at this path.
inline constexpr std::string_view fight_shape_file = "rules/fight_shape.json";

/// The data file that says which world a game's fights are flown in (the original games' or the
/// wide one) and the numbers of the wide one, which no module of the program ships: a game without
/// one flies the original games' world. A pack's game gives it at this path.
inline constexpr std::string_view fight_world_file = "rules/fight_world.json";
/// What the wide fights show where a blow strikes, and on the cockpit's window.
inline constexpr std::string_view fight_effects_file = "rules/fight_effects.json";

/// The data file of the ships of the peoples a pack's game fights (their numbers and weapons, and
/// which ships a fleet has and where they start), which the pack's script reads. No module of the
/// program ships it. A pack's game gives it at this path.
inline constexpr std::string_view fleet_ships_file = "rules/fleet_ships.json";

/// The data file of the player's ship (its bays, the sockets of each and the parts they take, what
/// a new ship is fitted with and carries, the table of hits), which no module of the program
/// ships: a game without one has the original games' ship. A pack's game gives it at this path,
/// after its items.
inline constexpr std::string_view ship_file = "rules/ship.json";

/// The data files each game's module ships.
inline constexpr std::array<std::string_view, 5> shipped_game_data_files{
    "species.json", "clusters.json", "encounters.json", "game.json", "cues.json"};

/// Adds a data file of this name to `data`. A species or cluster entry changes the fields it gives
/// of the one with its number; a cluster's encounters and a species' prices are replaced whole;
/// `game.json` changes the rules it names; `rules/numbers.json` sets the numbers it gives;
/// `rules/species_fields.json` replaces the species' layout (and must come before the species);
/// `rules/systems.json` describes the systems' deposits and fields; `rules/items.json` gives the
/// list of items (before any prices); `cues.json` is the whole list of the game's sounds. Fails,
/// changing nothing, on a name that is no data file, text that is not of the file's form, or a
/// field that is not read.
/// `names` are the colours the pack names, for the files that give colours (null: any name is
/// taken, unseen).
core::result<void> add_game_data(hooks::game_data& data, std::string_view file,
                                 std::string_view json_text,
                                 const ui::colour_names* names = nullptr);

/// The parts of a mod's data file whose form is not settled yet, as words for the mod's maker
/// (none: a settled file, or text that cannot be read).
std::vector<std::string> experimental_parts(std::string_view file, std::string_view json_text);

/// The same for a file out of a player's mod, which may change only what the game reads from it so
/// far, for the species and clusters the game has. Its `cues.json` is a layer over the game's cues,
/// taken only by a game whose cues take layers (a pack's; a game of an original's refuses it); what
/// is wrong with it but does not stop it (a name the game has no cue of) is added to `warnings`.
core::result<void> add_mod_data(hooks::game_data& data, std::string_view file,
                                std::string_view json_text,
                                std::vector<std::string>* warnings = nullptr);

/// The text of a data file the program ships for a game's module (empty: it ships none).
std::string_view shipped_game_data_file(std::string_view module_id, std::string_view file);

/// The data the program ships for a game's module.
core::result<hooks::game_data> shipped_game_data(std::string_view module_id);

/// Whether every name the data gives is known: the makers of the species' fights, their ships' stats, and the
/// handlers (none can be registered yet).
core::result<void> check_game_data(const hooks::game_data& data,
                                   const combat::species_makers& makers,
                                   const combat::stats_book& stats,
                                   const hooks::species_handlers& handlers);

/// The compiled-in files, by "<module>/<file>".
std::string_view embedded_game_data(std::string_view key);

} // namespace starspeed::games::common
