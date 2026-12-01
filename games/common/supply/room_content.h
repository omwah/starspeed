#pragma once
// What the engine room and the translator's panel are laid out from.

#include "core/bytes.h"
#include "games/common/screens/engine_room.h"

#include <optional>
#include <string>

namespace starspeed::games::supply {

/// The engine room: its pictures' files, and what is placed and said in it (the pictures, colours
/// and font of `room` are for whoever loads the files to fill).
struct engine_room_content {
    std::string backdrop, sheet_a, sheet_b;
    screens::engine_room::assets room;
};

/// The translator panel's places and the moves of the keys between them. Empty where a game has
/// none.
struct translator_content {
    core::byte_vector regions, places, classes, navigation;
};

} // namespace starspeed::games::supply
