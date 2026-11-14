#pragma once

#include "games/common/trade/trade.h"
#include "save/save.h"

namespace starspeed::games::trade {

/// What the player's ship carries. Attached to the player entity.
struct ship_cargo {
    holdings goods;
    std::int32_t fuel = full_fuel;
    std::int32_t missiles = full_missiles; ///< left in the ship's one store of missiles
};

/// Saves and loads `ship_cargo` (register these with the other component serializers).
void add_cargo_serializer(save::component_serializers& serializers);

} // namespace starspeed::games::trade
