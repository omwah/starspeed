#pragma once
// The original games' damage unit of the player's ship, which their default combat rules give.

#include <cstdint>

namespace starspeed::games::combat {

/// How much damage breaks one point of the player's ship (see `world::damage_unit`): in the first
/// cluster it starts at 192 and comes down to 64 as the expedition's time (`score`) goes by; from
/// the second cluster on it is 64.
inline std::int16_t player_damage_unit(int cluster, std::int64_t score) {
    if (cluster >= 2)
        return 0x40;
    // (The time as the original holds it: 32 bits, of which a negative one counts by its low half
    // as it stands.)
    const auto whole = static_cast<std::int32_t>(score);
    auto t = static_cast<std::uint16_t>(whole);
    if (whole >= 0 && whole > 0x1555)
        t = 0x1555;
    const auto three_quarters = static_cast<std::uint16_t>(t - (static_cast<std::int16_t>(t) >> 2));
    return static_cast<std::int16_t>(0xC0 - (static_cast<std::int16_t>(three_quarters) >> 5));
}

} // namespace starspeed::games::combat
