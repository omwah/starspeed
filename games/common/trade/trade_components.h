#pragma once

#include "games/common/trade/trade.h"
#include "save/save.h"

#include <functional>
#include <memory>

namespace starspeed::games::trade {

/// What the player's ship carries. Attached to the player entity.
struct ship_cargo {
    holdings goods;
    std::int32_t fuel = full_fuel;
    std::int32_t missiles = full_missiles; ///< left in the ship's one store of missiles
};

/// Saves and loads `ship_cargo` (register these with the other component serializers). The counts
/// are of the list `items` gives when a game is loaded (the original games' when it is empty): a
/// saved game whose arrays do not fit that list is refused.
void add_cargo_serializer(save::component_serializers& serializers,
                          std::function<std::shared_ptr<const item_table>()> items = {});

} // namespace starspeed::games::trade
