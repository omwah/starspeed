#include "games/common/combat/fight_pace.h"

#include <array>

namespace starspeed::games::combat {

void apply_pace(fight_numbers& numbers, fight_world& world, fight_shape& shape) {
    const int pace = world.pace_percent;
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
    for (auto& craft : shape.launch_types) {
        craft.speed = at_pace(craft.speed, pace);
        craft.top_speed = at_pace(craft.top_speed, pace);
        craft.accel = at_pace(craft.accel, pace);
    }
}

} // namespace starspeed::games::combat
