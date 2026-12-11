#include "games/common/combat/fight_pace.h"

#include <algorithm>
#include <array>

namespace starspeed::games::combat {

namespace {

/// The most speed a ship may have, in speed units: the top speed of the player's ship is cut there
/// (`combat_screen::apply_engines`), and a launched craft's is cut at the same place.
constexpr long long fastest_ship = 32767;

/// Every ship faster than the files have it, by `ship_speed_percent`: the player's ship's top
/// speed, thrust and retro catch-up, and the speeds the recall and the Wingman fly at.
/// (`thrust_power_ref` and `hold_power_ref` are read at the top speed's percent, so the thrust
/// keeps its share of the power and the torque is as it was.) The craft's own numbers are done
/// with the pace, in `speed_craft`.
void apply_ship_speed(fight_world& world) {
    const int ships = world.ship_speed_percent;
    if (ships == 100)
        return;
    for (const auto member :
         {&fight_world::player_speed_percent, &fight_world::thrust_accel,
          &fight_world::throttle_catch_up, &fight_world::recall_speed, &fight_world::wingman_speed,
          &fight_world::wingman_tug_speed})
        world.*member = at_pace(world.*member, ships);
}

/// The launched craft's speeds at the ships' percent and then the pace. A top speed cut at
/// `fastest_ship` takes the acceleration down with it, by as much, so that the craft still takes
/// the time to its top speed that the percent says.
void speed_craft(fight_shape& shape, int ships, int pace) {
    if (ships == 100 && pace == 100)
        return;
    for (auto& craft : shape.launch_types) {
        const auto faster = [&](int value) {
            return static_cast<long long>(at_pace(at_pace(value, ships), pace));
        };
        const long long top = faster(craft.top_speed);
        long long accel = faster(craft.accel);
        long long speed = faster(craft.speed);
        long long kept = top;
        if (ships != 100) {
            kept = std::min(top, fastest_ship);
            speed = std::min(speed, fastest_ship);
            if (top > kept)
                accel = accel * kept / top;
        }
        craft.speed = static_cast<int>(speed);
        craft.top_speed = static_cast<int>(kept);
        craft.accel = static_cast<int>(accel);
    }
}

} // namespace

void apply_pace(fight_numbers& numbers, fight_world& world, fight_shape& shape) {
    const int pace = world.pace_percent;
    apply_ship_speed(world);
    speed_craft(shape, world.ship_speed_percent, pace);
    if (pace == 100)
        return;
    constexpr std::array paced_numbers{
        &fight_numbers::player_top_speed,    &fight_numbers::probe_speed,
        &fight_numbers::gun_speed,           &fight_numbers::bolt_speed,
        &fight_numbers::meeting_still_speed, &fight_numbers::meeting_approach_gain,
        &fight_numbers::sight_range,         &fight_numbers::bolt_range,
        &fight_numbers::come_home_distance,  &fight_numbers::flee_distance,
        &fight_numbers::hull_sight_range,    &fight_numbers::turret_sight_range,
        &fight_numbers::blaster_sight_range,
    };
    for (const auto member : paced_numbers)
        numbers.*member = at_pace(numbers.*member, pace);
    constexpr std::array paced_world{
        // (The player's top speed is its power at this percent, and the references to power are
        // read at it too, so the thrust keeps its share.)
        &fight_world::player_speed_percent,  &fight_world::thrust_accel,
        &fight_world::thrust_cancel,         &fight_world::drift_decay,
        &fight_world::unpowered_drift_decay, &fight_world::throttle_catch_up,
        &fight_world::thruster_sway,         &fight_world::thruster_heave,
        &fight_world::thruster_surge,        &fight_world::thruster_top,
        &fight_world::craft_thruster_sway,   &fight_world::craft_thruster_heave,
        &fight_world::craft_thruster_surge,  &fight_world::craft_thruster_top,
        &fight_world::recall_speed,          &fight_world::recall_close_speed,
        &fight_world::gunner_reach,          &fight_world::wingman_range,
        &fight_world::wingman_guard,         &fight_world::wingman_fire_range,
        &fight_world::wingman_clear,         &fight_world::wingman_speed,
        &fight_world::wingman_tug_room,      &fight_world::wingman_tug_speed,
        &fight_world::wingman_tug_home,      &fight_world::wingman_tug_near,
        &fight_world::wingman_tug_loop,
    };
    for (const auto member : paced_world)
        world.*member = at_pace(world.*member, pace);
}

} // namespace starspeed::games::combat
