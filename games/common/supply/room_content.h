#pragma once
// What the engine room is laid out from.

#include "core/bytes.h"
#include "games/common/screens/engine_room_layout.h"
#include "games/common/supply/talk_content.h"

#include <optional>
#include <string>

namespace starspeed::games::supply {

/// The engine room: its layout record, which names its pictures and font.
struct engine_room_content {
    screens::engine_room_layout layout;
};

} // namespace starspeed::games::supply
