#pragma once
// What the engine room and the translator's panel are laid out from.

#include "core/bytes.h"
#include "games/common/screens/engine_room_layout.h"
#include "games/common/screens/engine_room_old.h"

#include <optional>
#include <string>

namespace starspeed::games::supply {

/// The engine room: its layout record, which names its pictures and font.
struct engine_room_content {
    screens::engine_room_layout layout;
    // TEMPORARY (removed with the old code): the old engine room's tables.
    std::string old_backdrop, old_sheet_a, old_sheet_b;
    screens::old_engine_room::assets old_room;
};

/// The translator panel's places and the moves of the keys between them. Empty where a game has
/// none.
struct translator_content {
    core::byte_vector regions, places, classes, navigation;
};

} // namespace starspeed::games::supply
