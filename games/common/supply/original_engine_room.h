#pragma once
// The original games' engine room: their layout record, made from the program's tables and the
// places the original keeps in its code.

#include "core/bytes.h"
#include "games/common/screens/engine_room_layout.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games::supply {

/// The program's tables of the engine room, as its bytes hold them.
struct original_engine_room_tables {
    std::string backdrop, sheet_a, sheet_b; ///< the pictures' names
    core::byte_vector rects_a, rects_b;     ///< each picture's corners on its sheet
    core::byte_vector frames;               ///< the frame lists, back to back
    core::byte_vector cells;                ///< the place each cell of the spares is shown at
    core::byte_vector places;               ///< places of 16 bytes: corners and a picture
    std::array<core::byte_vector, 5> hits;  ///< each group's pick boxes, 16 bytes each
    core::byte_vector zones;                ///< the named parts of the board, 10 bytes each
    std::vector<std::string> zone_names;
    std::vector<std::string> words; ///< what the spares are called
};

/// The original's record of the engine room from its tables (nothing when a frame list does not
/// hold together).
std::optional<screens::engine_room_layout>
original_engine_room_layout(const original_engine_room_tables& tables);

} // namespace starspeed::games::supply
