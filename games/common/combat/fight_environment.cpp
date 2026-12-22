#include "games/common/combat/fight_environment.h"

#include <algorithm>

namespace starspeed::games::combat {

namespace {
using i16 = std::int16_t;
} // namespace

weapon_stats::weapon_stats(core::byte_view data) {
    auto byte = [&](std::size_t at) -> std::uint8_t {
        return at < data.size() ? static_cast<std::uint8_t>(data[at]) : std::uint8_t{0};
    };
    for (int i = 0; i < types; ++i) {
        const auto n = static_cast<std::size_t>(i);
        damage[n] = static_cast<i16>(byte(n * 2) | byte(n * 2 + 1) << 8);
        parts[n] = byte(0x6 + n);
        guidance[n] = byte(0xa + n);
        speed[n] = byte(0xe + n);
    }
}

weapon_stats::weapon_stats(std::span<const launch_type> given) {
    count = std::min<int>(static_cast<int>(given.size()), types);
    for (int i = 0; i < count; ++i) {
        const auto n = static_cast<std::size_t>(i);
        damage[n] = static_cast<i16>(given[n].damage);
        parts[n] = static_cast<std::uint8_t>(given[n].parts);
        guidance[n] = static_cast<std::uint8_t>(given[n].guidance);
        speed[n] = given[n].speed;
        launch_at[n] = given[n].launch_at;
        eject_speed[n] = given[n].eject_speed;
        eject_frames[n] = given[n].eject_frames;
        eject_release_frames[n] = given[n].eject_release_frames;
        model[n] = given[n].model;
        top_speed[n] = given[n].top_speed;
        accel[n] = given[n].accel;
        turn_rate[n] = given[n].turn_rate;
        turn_gain[n] = given[n].turn_gain;
        steer_after[n] = given[n].steer_after;
        missile_mass[n] = given[n].missile_mass;
    }
}

std::int16_t player_damage_unit(int cluster, std::int64_t score) {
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
