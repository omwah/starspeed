#pragma once

#include "games/common/world/components.h"
#include "games/common/world/system_layout.h"
#include "save/save.h"

#include <functional>

namespace starspeed::games {

/// Serializers for the world components defined in `components.h`.
/// Entity references (the player's location) are saved as positions in the entity list.
/// `layout` gives the game's layout of systems when a saved game is read (it is asked each time, as
/// the game's data may change): the places of a system's deposits and the fields it keeps are held
/// to it. Without one, a system may have up to the most places a game may declare, and any fields.
using layout_source = std::function<const system_layout&()>;
save::component_serializers world_serializers(layout_source layout = {});

/// Why the texts of the variables of every entity of `world` together are past the ceilings of the
/// game's variables of text (how many, and their names' and texts' bytes), or empty: a saved game
/// is read an entity at a time, and the game's texts are judged as one.
std::string world_texts_fault(const entt::registry& world);

} // namespace starspeed::games
