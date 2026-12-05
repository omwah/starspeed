#pragma once

#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_systems.h"

namespace starspeed::games::screens {

/// What the instruments in the cockpit's frame read. The pages shown in the frame (the chart, the status page,
/// the menus) read what the cockpit under them does.
struct instrument_readings {
    const combat::ship_systems* ship =
        nullptr; ///< what the panels' lights show (null: a ship of another shape)
    const combat::ship_model* model =
        nullptr; ///< the ship, whatever its shape (null: none is asked)
    int fuel = 500;                             ///< 500 is a full tank
    int missiles = 10;                          ///< in the ship's store
    int speed = 0;                              ///< as the speed slider shows it
    int gun_wait = 0;                           ///< what the gun has still to wait (its meter)
    int gun_delay = 0; ///< the delay of the shot it is the rest of (0: not told)
};

} // namespace starspeed::games::screens
