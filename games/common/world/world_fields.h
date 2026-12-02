#pragma once
// The game's world variables that hold the species' records, by name: `species.5.standing`, `tally.5.1`,
// `row.3.0`. The layout is `world_fields.json`. A record is 29 bytes (species 2 and up, one after the
// other); the rows of 23 counters follow the last record, and a position may run on from a record into
// the next ones, as the original's arithmetic does.
#include "games/common/world/species_ids.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::common {

inline constexpr unsigned record_size = 29, row_size = 23;
inline constexpr unsigned rows_start = 29 * record_size; ///< the position of the first row's first counter
inline constexpr int last_record_species =
    first_alien_species + static_cast<int>(second_game_aliens) -
    1; ///< the last species with a record (the rows begin where more would)

/// Names places for a game: JSON with any of `by_species` (the fields a single species names for
/// itself, by species number and offset), `renamed` (places with a name of their own, by position)
/// and `renamed_tally` (counters with a name of their own, by "species.index"). What it names
/// replaces the name a place had. A game's module calls this as it loads. @return false if the text
/// is not a JSON object.
bool register_world_fields(std::string_view json_text);
/// Takes back every name `register_world_fields` gave, leaving the build's own layout of the
/// records and the rows.
void forget_registered_world_fields();

/// The names the build's own layout gives the bytes of a record, by byte, in the order of the
/// bytes.
std::vector<std::pair<unsigned, std::string>> record_field_names();

/// The position of byte `offset` of species `species`'s record, counted from the first record's start.
inline constexpr unsigned record_position(int species, unsigned offset) {
    return static_cast<unsigned>(species - 2) * record_size + offset;
}
/// The variable at a position among the records and rows.
std::string state_field(unsigned position);
/// The variable of byte `offset` of species `species`'s record (species numbers 2 and up).
inline std::string species_field(int species, unsigned offset) { return state_field(record_position(species, offset)); }
/// The variable of counter `index` of species `species`'s tally.
std::string tally_field(int species, unsigned index);

} // namespace starspeed::games::common
