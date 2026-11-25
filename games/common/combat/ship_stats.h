#pragma once
// What a race's main ship is made of, as data: a race takes its stats when it is made, so a game (or a mod)
// registers the same race with other numbers instead of editing its code.
#include "games/common/combat/combat.h"

namespace starspeed::games::combat {

struct ship_stats {
    std::uint16_t state = 0;   ///< category in the low byte, the side in the high byte
    std::uint16_t model = 0x100;
    std::int16_t hull = 0;
    std::int16_t top_speed = 0;
    bool starts_at_top_speed = false; ///< the ship begins flying at its top speed
    std::uint16_t turn_rate = 0;
    std::int16_t radius = 0;
    std::uint8_t light = 0;
};

/// Gives a freshly allocated ship its stats.
inline void apply(object& s, const ship_stats& stats) {
    s.set_state(stats.state);
    s.model = stats.model;
    s.hull = stats.hull;
    s.top_speed = stats.top_speed;
    if (stats.starts_at_top_speed)
        s.speed = stats.top_speed;
    s.turn_rate = stats.turn_rate;
    s.radius = stats.radius;
    if (stats.light != 0)
        s.light = stats.light;
}

} // namespace starspeed::games::combat
