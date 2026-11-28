#pragma once
// The game's world variables that hold the races' records, by name: `race.5.standing`, `tally.5.1`,
// `row.3.0`. The layout is `world_fields.json`. A record is 29 bytes (races 2 and up, one after the
// other); the rows of 23 counters follow the last record, and a position may run on from a record into
// the next ones, as the original's arithmetic does.
#include <string>

namespace starspeed::games::common {

inline constexpr unsigned record_size = 29, row_size = 23;
inline constexpr unsigned rows_start = 29 * record_size; ///< the position of the first row's first counter

/// The position of byte `offset` of race `race`'s record, counted from the first record's start.
inline constexpr unsigned record_position(int race, unsigned offset) {
    return static_cast<unsigned>(race - 2) * record_size + offset;
}
/// The variable at a position among the records and rows.
std::string state_field(unsigned position);
/// The variable of byte `offset` of race `race`'s record (race numbers 2 and up).
inline std::string race_field(int race, unsigned offset) { return state_field(record_position(race, offset)); }
/// The variable of counter `index` of race `race`'s tally.
std::string tally_field(int race, unsigned index);

} // namespace starspeed::games::common
