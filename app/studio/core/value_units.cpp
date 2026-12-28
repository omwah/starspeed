#include "studio/core/value_units.h"

#include "studio/core/data_fields.h"
#include "studio/core/fight_units.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string_view>

namespace starspeed::studio {

std::string unit_of(std::string name, const std::string& file) {
    // (A weapon's value has the weapon's name before it.)
    if (const auto dot = name.find('.'); dot != std::string::npos)
        name = name.substr(dot + 1);
    const auto ends = [&](std::initializer_list<std::string_view> all) {
        return std::ranges::any_of(all, [&](std::string_view one) { return name.ends_with(one); });
    };
    const auto is = [&](std::initializer_list<std::string_view> all) {
        return std::ranges::find(all, name) != all.end();
    };
    if (name == "missile_mass")
        return "mass_thousandths";
    if (file == "rules/fight_world.json" && name == "reverse_fraction")
        return "thousandths";
    if (file == "rules/fight_world.json" &&
        (is({"thrust_accel", "throttle_catch_up", "thrust_cancel", "drift_decay",
             "unpowered_drift_decay", "craft_thruster_sway", "craft_thruster_heave",
             "craft_thruster_surge"})))
        return "fine";
    if (is({"throttle_spool", "thruster_ramp", "cooldown", "life", "steer_after",
            "wingman_tug_look", "wingman_tug_react"}) ||
        ends({"_frames", "_life_extra"}))
        return "frames";
    // (The fights count these in a frame's 4 ticks and take one off each frame.)
    if (is({"pod_ticks", "probe_ticks", "gun_life_ticks", "gun_alarm_ticks"}))
        return "four_frames";
    if (ends({"_ticks", "_delay"}) || name == "delay_per_emitter")
        return "ticks";
    if (is({"hull_points_per_percent"}) || ends({"_damage"}))
        return "points";
    if (ends({"_percent"}) ||
        is({"hull_low", "gunner_lead", "wingman_lead", "radar_percent_per_eye"}))
        return "percent";
    if (ends({"turn_rate"}))
        return "turn_rate";
    if (is({"gunner_turn", "wingman_turn", "wingman_tug_turn"}))
        return "angle_a_frame";
    if (is({"gunner_error", "gunner_fire_within", "wingman_error", "wingman_fire_within",
            "wingman_tug_error", "sight_cone"}))
        return "angle";
    if (name == "accel")
        return "speed_a_frame";
    if (ends({"speed", "thruster_top"}))
        return "speed";
    if (is({"radius", "reach", "launch_at", "gun_ahead", "bolt_side", "probe_ahead",
            "craft_station", "recall_tolerance", "recall_standoff", "wingman_guard",
            "wingman_clear", "wingman_tug_room", "wingman_tug_home", "wingman_tug_near",
            "wingman_tug_loop"}) ||
        ends({"_radius", "_range", "_drop", "_distance", "gunner_reach"}))
        return "units";
    if (name == "damage")
        return "points";
    return {};
}

std::optional<known_amount> in_known_units(const std::string& unit, double value) {
    const auto to = [](const char* known, double amount) {
        // (Three figures that count tell a small amount from none.)
        const double size = std::abs(amount);
        const double step = size == 0   ? 1
                            : size < 10 ? std::pow(10, std::floor(std::log10(size)) - 1)
                                        : .1;
        const double by = std::round(1 / step);
        return known_amount{known, by >= 1 ? std::round(amount * by) / by : std::round(amount)};
    };
    if (unit == "units")
        return to("metres", metres(value));
    if (unit == "speed")
        return to("metres_a_second", metres_a_second(value));
    if (unit == "speed_a_frame")
        return to("metres_a_second_each_second", metres_a_second(value) * fight_frames_a_second);
    if (unit == "fine")
        return to("metres_a_second_each_second",
                  metres_a_second(value / fine_units_to_a_speed) * fight_frames_a_second);
    if (unit == "frames")
        return to("seconds", seconds_of_frames(value));
    if (unit == "four_frames")
        return to("seconds", seconds_of_frames(4 * value));
    if (unit == "ticks")
        return to("seconds", seconds_of_ticks(value));
    if (unit == "angle")
        return to("degrees", value * 360 / 65536);
    if (unit == "angle_a_frame")
        return to("degrees_a_second", value * 360 / 65536 * fight_frames_a_second);
    if (unit == "turn_rate")
        return to("degrees_a_second", degrees_a_second(value));
    return std::nullopt;
}

std::string known_words(const known_amount& amount) {
    std::string unit = amount.unit;
    // ("1 second", "1 metre a second")
    if (amount.amount == 1)
        for (const std::string_view many : {"seconds", "metres", "degrees"})
            if (unit.starts_with(many)) {
                unit.erase(many.size() - 1, 1);
                break;
            }
    std::ranges::replace(unit, '_', ' ');
    return whole_or_not(amount.amount).dump() + " " + unit;
}

} // namespace starspeed::studio
