#pragma once

#include "games/common/world/components.h"
#include "save/save.h"

namespace starspeed::games {

/// Serializers for the world components defined in `components.h`.
/// Entity references (the player's location) are saved as positions in the entity list.
save::component_serializers world_serializers();

}  // namespace starspeed::games
