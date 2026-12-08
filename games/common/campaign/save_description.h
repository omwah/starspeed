#pragma once
// What a game's own saved game says it was made for. A game that describes its own items, systems,
// speakers or ship, or that leaves a subsystem out, writes that description into its saved game
// (by names and ids: nothing positional), and reads a saved game only when the description it finds
// is the one it has itself. The original games write none, and their saved games stay as they were.
#include "core/error.h"
#include "games/common/hooks/game_data.h"
#include "games/common/trade/item_table.h"
#include "games/common/trade/trade.h"

#include <cstddef>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::common {

/// The names of the subsystems a description lists, in the program's order (all eight when it lists
/// none: a game with all of them does not say so).
std::vector<std::string> subsystems_in(const nlohmann::json& description);

/// The description without its list of subsystems (which is compared by its own rule).
nlohmann::json without_subsystems(nlohmann::json description);

/// The key of the description in a saved game.
inline constexpr const char* description_key = "description";

/// Whether the game has a description of its own to save: it gave its own items, systems, speakers
/// or ship, or has fewer subsystems than the program's eight.
bool has_own_description(const hooks::game_data& data, std::size_t subsystem_count);

/// The game's description: its items (kind, family and currency by id), the deposits' places, kinds
/// and the fields of a system, the fields of a speaker, the ship's bays and what each socket takes,
/// and the subsystems it has. A part the game did not give is left out.
nlohmann::json describe_game(const hooks::game_data& data,
                             std::span<const std::string_view> subsystems);

/// How a saved game's description differs from the game's, one line for each difference and each
/// naming the place ("items: the game has 'ice', the saved game does not"); empty when they are the
/// same. A missing description is a difference when the other has one. At most `most_lines` lines.
std::vector<std::string> description_differences(const nlohmann::json& saved,
                                                 const nlohmann::json& game);
inline constexpr std::size_t most_difference_lines = 8;

/// A price row saved by the ids of the game's items (`{"sells": {id: price}, "buys": {...}}`).
nlohmann::json price_row_by_id(const trade::price_row& row, const trade::item_table& items);

/// The row of a saved object of that form: an id the list does not have, or one it has and the
/// object lacks, or a price that is not a whole number from 0 to 255, is refused naming it. An item
/// `added_later` that the object lacks is not refused: it has the price `own` gives it (nothing
/// without `own`).
core::result<trade::price_row> price_row_from_ids(const nlohmann::json& saved,
                                                  const trade::item_table& items,
                                                  const trade::price_row* own = nullptr);

/// Brings a description saved before the game's last changes up to what the game says, where the
/// game allows it, so that the two compare as the same: an item the game marks as added later and
/// the saved description lacks is put in it; and where the game refits a saved ship as it reads it
/// (`ship_shape::refit_saved`), a saved ship of the same bays with as many sockets in each is given
/// the game's lists of what the sockets take. Anything else still differs.
void accept_earlier(nlohmann::json& saved, const nlohmann::json& game,
                    const hooks::game_data& data);

} // namespace starspeed::games::common
