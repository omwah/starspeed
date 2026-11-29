#pragma once
#include "core/error.h"
#include "games/common/combat/ship_stats.h"
#include "games/common/combat/species_makers.h"
#include "games/common/hooks/game_data.h"

#include <string_view>

/// A game's data files: `species.json` and `clusters.json`.
namespace starspeed::games::common {

/// Adds a data file of this name to `data`; an entry replaces the one with the same number. Fails, changing
/// nothing, on a name that is no data file, text that is not of the file's form, or a field that is not read.
core::result<void> add_game_data(hooks::game_data& data, std::string_view file, std::string_view json_text);

/// The text of a data file the program ships for a game's module (empty: it ships none).
std::string_view shipped_game_data_file(std::string_view module_id, std::string_view file);

/// The data the program ships for a game's module.
core::result<hooks::game_data> shipped_game_data(std::string_view module_id);

/// Whether every name the data gives is known: the makers of the species' fights, their ships' stats, and the
/// handlers (none can be registered yet).
core::result<void> check_game_data(const hooks::game_data& data, const combat::species_makers& makers,
                                   const combat::stats_book& stats);

/// The compiled-in files, by "<module>/<file>".
std::string_view embedded_game_data(std::string_view key);

} // namespace starspeed::games::common
