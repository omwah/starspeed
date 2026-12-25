// A star system's bodies put into a wide world (see the header).
#include "games/wide/screens/system_look.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace starspeed::games::screens {

placed_system place_system(combat::wide::wide_world& world, const wide_scenery_bodies& set,
                           const wide_sky_bodies& sky, int frames_a_second) {
    placed_system out;
    const auto turn_of = [frames_a_second](int seconds) {
        return seconds > 0 ? static_cast<combat::wide::angle>(
                                 (std::int64_t{1} << 32) /
                                 (std::int64_t{seconds} * std::max<int>(1, frames_a_second)))
                           : combat::wide::angle{0};
    };
    for (const auto& item : set.items) {
        combat::wide::scenery_spec spec;
        spec.at = {item.at[0], item.at[1], item.at[2]};
        spec.radius = item.radius;
        spec.model = static_cast<std::uint16_t>(item.mesh);
        for (std::size_t i = 0; i < 9; ++i)
            spec.facing[i] = item.facing[i];
        spec.turn = turn_of(item.turn_seconds);
        spec.solid = item.solid;
        spec.mass = item.mass;
        spec.hull = item.hull;
        spec.hull_unit = item.hull_unit;
        spec.bump_speed = item.bump_speed;
        spec.bump_percent = item.bump_percent;
        for (const auto& port : item.ports) {
            combat::wide::dock_spec dock;
            for (std::size_t k = 0; k < 3; ++k) {
                dock.at[k] = port.at[k];
                dock.turn[k] = static_cast<std::int16_t>(port.turn[k]);
            }
            dock.tolerance = port.tolerance, dock.approach = port.approach;
            dock.speed = port.speed, dock.lined = port.lined;
            dock.hold = port.hold;
            dock.guide = port.guide;
            dock.clamp = port.clamp, dock.settle = port.settle_frames;
            dock.release_speed = port.release_speed, dock.release_frames = port.release_frames;
            for (std::size_t k = 0; k < 3; ++k)
                dock.out[k] = port.out[k];
            spec.ports.push_back(dock);
        }
        out.scenery.push_back(world.add_scenery(spec));
    }
    for (const auto& item : sky.items) {
        combat::wide::sky_spec spec;
        spec.at = item.at;
        spec.radius = item.radius;
        spec.mass = item.mass;
        spec.mass_shift = item.mass_shift;
        spec.model = static_cast<std::uint16_t>(item.mesh);
        for (std::size_t i = 0; i < 9; ++i)
            spec.facing[i] = item.facing[i];
        spec.turn = turn_of(item.turn_seconds);
        out.sky.push_back(world.add_sky(spec));
    }
    // (All or none: a system shows its bodies whole or not at all.)
    if (!std::ranges::none_of(out.scenery, [](int n) { return n < 0; }) ||
        !std::ranges::none_of(out.sky, [](int n) { return n < 0; })) {
        world.clear_scenery();
        world.clear_sky();
        out = {};
    }
    return out;
}

} // namespace starspeed::games::screens
