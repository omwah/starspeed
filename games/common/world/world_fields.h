#pragma once
// The game's world variables that hold the species' records, by name: `species.5.standing`, `tally.5.1`,
// `row.3.0`. The layout is `world_fields.json`. A record is 29 bytes (species 2 and up, one after the
// other); the rows of 23 counters follow the last record, and a position may run on from a record into
// the next ones, as the original's arithmetic does.
#include "games/common/world/species_ids.h"

#include <string>

namespace starspeed::games::common {

inline constexpr unsigned record_size = 29, row_size = 23;
inline constexpr unsigned rows_start = 29 * record_size; ///< the position of the first row's first counter
inline constexpr int last_record_species =
    first_alien_species + static_cast<int>(second_game_aliens) -
    1; ///< the last species with a record (the rows begin where more would)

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
