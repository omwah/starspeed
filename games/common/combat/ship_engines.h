#pragma once
// What the power and the drive of the player's ship come to in a fight that flies by thrust: the
// one place of that arithmetic, for the fight and for whoever tells of it.

#include "games/common/combat/fight_world.h"

#include <algorithm>
#include <cstdint>

namespace starspeed::games::combat {

/// The top speed that `power` gives at `speed_percent` (`player_speed_percent`), with the drive at
/// `drive_percent` (`ship_model::drive_percent`).
constexpr int engines_top_speed(int power, int speed_percent, int drive_percent) {
    return static_cast<int>(std::min<long long>(
        static_cast<long long>(power) * speed_percent * drive_percent / 10000, 32767));
}

/// The part of the top speed `top` that the power gives, without what the drive adds. (The top
/// speed was made as the powered one times the percent, rounded down, so that dividing rounded up
/// gives the powered one back exactly, for a percent of 100 or more.)
constexpr std::int64_t powered_top_speed(std::int64_t top, int drive_percent) {
    if (drive_percent <= 100 || top <= 0)
        return top;
    return (top * 100 + drive_percent - 1) / drive_percent;
}

/// A reference given in the ship's power (`thrust_power_ref`, `hold_power_ref`) as the top speed
/// that power makes. The top speed is cut at 32767, so the reference is cut where
/// `powered_top_speed` gives that back, or one above it would never be reached.
constexpr std::int64_t power_as_top_speed(std::int64_t power, int speed_percent,
                                          int drive_percent) {
    const std::int64_t most = drive_percent > 100
                                  ? (std::int64_t{32767} * 100 + drive_percent - 1) / drive_percent
                                  : std::int64_t{32767};
    return std::clamp<std::int64_t>(power * speed_percent / 100, 1, most);
}

/// The most the main drive changes the velocity in a frame (fine units), for a ship of the top
/// speed `top`: `thrust_accel`, scaled by the working power against `thrust_power_ref`.
constexpr std::int64_t engines_thrust(const fight_world& numbers, std::int64_t top,
                                      int drive_percent) {
    std::int64_t thrust = numbers.thrust_accel;
    if (thrust <= 0)
        return 0;
    if (numbers.thrust_power_ref <= 0)
        return thrust * drive_percent / 100;
    const std::int64_t full =
        power_as_top_speed(numbers.thrust_power_ref, numbers.player_speed_percent, drive_percent);
    return thrust * std::clamp<std::int64_t>(powered_top_speed(top, drive_percent), 0, full) *
           drive_percent / (full * 100);
}

} // namespace starspeed::games::combat
