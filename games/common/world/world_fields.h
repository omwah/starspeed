#pragma once
// The game's world variables by name. The original keeps them in its data segment; here a variable is named by
// what it is where that is known (`race.5.standing`, `tally.5.1`, `brood_stage`) and by its place otherwise
// (`video_mode`). The layout is `world_fields.json`; a save file keeps the original's offsets, not these names.
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::common {

/// The name of the variable at the original's address `address`.
std::string variable_name(unsigned address);
/// The address a name stands for (also a `raw.<hex>` name from an older save), if it names one.
std::optional<unsigned> variable_address(std::string_view name);

/// The address of byte `offset` of race `race`'s record, and of counter `index` of its tally (the layout's regions).
unsigned record_address(int race, unsigned offset);
unsigned tally_address(int race, unsigned index);

/// The variable of byte `offset` of race `race`'s record (race numbers 2 and up).
std::string race_field(int race, unsigned offset);

} // namespace starspeed::games::common
