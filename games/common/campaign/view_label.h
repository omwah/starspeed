#pragma once
// Whether a game names the views of its fights.

#include "games/common/hooks/game_data.h"
#include "games/common/screens/cockpit_layout.h"

namespace starspeed::games::common {

/// Whether the game names the views of its fights (and the Settings have the choice): its rule
/// `view_label`, and a ship with windows (in `layout`) or a turret to look out of.
inline bool view_label_offered(const hooks::game_data& data, const screens::cockpit_layout& layout) {
    return data.rules.view_label &&
           (layout.window_count > 0 ||
            (data.ship.role.turret.has_value() && !data.fight_shape.without.turret));
}

} // namespace starspeed::games::common
