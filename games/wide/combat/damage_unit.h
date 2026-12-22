#pragma once
// The damage unit of the player's ship that a pack's default combat rules give (a pack with its own
// rules gives its own).

#include <cstdint>

namespace starspeed::games::combat::wide {

/// How much damage breaks one point of the player's ship in a pack's fight, by the cluster and the
/// expedition's time (`score`): the numbers the original games' rules have (192 in the first
/// cluster, down to 64 as the time goes by; 64 from the second cluster on), kept by the wide side
/// for its own.
inline std::int16_t pack_damage_unit(int cluster, std::int64_t score) {
    if (cluster >= 2)
        return 0x40;
    // (The time as the original games hold it: 32 bits, of which a negative one counts by its low
    // half as it stands.)
    const auto whole = static_cast<std::int32_t>(score);
    auto t = static_cast<std::uint16_t>(whole);
    if (whole >= 0 && whole > 0x1555)
        t = 0x1555;
    const auto three_quarters = static_cast<std::uint16_t>(t - (static_cast<std::int16_t>(t) >> 2));
    return static_cast<std::int16_t>(0xC0 - (static_cast<std::int16_t>(three_quarters) >> 5));
}

} // namespace starspeed::games::combat::wide
