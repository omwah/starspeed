#pragma once
// What the engine room and the translator's panel are laid out from.

#include "core/bytes.h"
#include "games/common/screens/engine_room_layout.h"

namespace starspeed::games::supply {

/// The engine room: its layout record, which names its pictures and font.
struct engine_room_content {
    screens::engine_room_layout layout;
};

/// The translator panel's places and the moves of the keys between them. Empty where a game has
/// none.
struct translator_content {
    core::byte_vector regions, places, classes, navigation;
};

} // namespace starspeed::games::supply
