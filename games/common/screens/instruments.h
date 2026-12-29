#pragma once

#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_systems.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::screens {

/// What the compass dial reads: whether a place is chosen, and where it lies from the ship.
struct compass_reading {
    bool chosen = false; ///< a destination is chosen
    int bearing = 0;   ///< how far round it is to the right of the nose, in the ship's level plane
                       ///< (65536 to a turn)
    int elevation = 0; ///< how far above that plane (positive) or below it (-16384 to 16384)
    bool in_sight = false; ///< the nose is on it, to within a few degrees
    std::string name;      ///< its name, for the compass's plate
};

/// What a game's clock dial reads: the day of its run (see `bar_source::ebb_days`), and whether the
/// game has a warning to give with it (a gauge's lamp, its `pip`, is lit while it has).
struct clock_reading {
    int day = 0;
    bool warning = false;
    friend constexpr bool operator==(const clock_reading&, const clock_reading&) = default;
};

/// What a speed slider that shows the true speed reads of the ship, both in the slider's units.
struct true_speed_reading {
    int speed = 0; ///< the size of the whole velocity
    int ahead = 0; ///< the part of it along the nose (0 going backward), never more than `speed`
    friend constexpr bool operator==(const true_speed_reading&,
                                     const true_speed_reading&) = default;
};

/// What a speed slider with a throttle tick reads of the throttle.
struct throttle_reading {
    int at = 0;          ///< the setting, in the slider's units
    bool thrust = false; ///< it sets the engines' thrust, not a speed (the flight assist off)
    friend constexpr bool operator==(const throttle_reading&, const throttle_reading&) = default;
};

/// What a bar or a dial of the source `variable` reads: the game's variable of that name, kept
/// from 0 to 1000000 (0 for a name that holds no number, or with no game).
using variable_reading = std::function<int(std::string_view name)>;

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
    compass_reading compass; ///< what the compass dial shows
    clock_reading clock;     ///< what a dial of the source `ebb_days` shows
    variable_reading variable{}; ///< what a source `variable` shows (null: 0)
    int thrust_use = 0;      ///< what a dial of the source `thrusters` shows (0 to 1000)
    /// What a slider with `true_speed` shows (none: the slider shows `speed` and no mark).
    std::optional<true_speed_reading> true_speed;
    /// Where a slider with `throttle_tick` puts its tick (none: no tick).
    std::optional<throttle_reading> throttle;
};

} // namespace starspeed::games::screens
