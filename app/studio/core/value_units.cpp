#include "studio/core/value_units.h"

#include "studio/core/data_fields.h"
#include "studio/core/fight_units.h"
#include "studio/core/strings.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string_view>
#include <utility>
#include <vector>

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
    if (file == "rules/fight_world.json" &&
        is({"reverse_fraction", "restitution", "friction", "spin_scale", "recoil_fraction",
            "gravity_constant"}))
        return "thousandths";
    if (is({"bolt_mass", "blaster_bolt_mass"}))
        return "mass_thousandths";
    if (is({"blast_impulse", "hit_nudge"}))
        return "speed_thousandths";
    if (is({"shake_least", "shake_most"}))
        return "pixels";
    if (name == "spin_rate")
        return "angle_a_tick";
    if (file == "rules/fight_world.json" &&
        (is({"thrust_accel", "throttle_catch_up", "thrust_cancel", "drift_decay",
             "unpowered_drift_decay", "craft_thruster_sway", "craft_thruster_heave",
             "craft_thruster_surge"})))
        return "fine";
    if (is({"throttle_spool", "thruster_ramp", "cooldown", "life", "steer_after",
            "wingman_tug_look", "wingman_tug_react", "spark_life", "explosion_life",
            "debris_life"}) ||
        ends({"_frames", "_life_extra"}))
        return "frames";
    // (The fights count these in a frame's 4 ticks and take one off each frame.)
    if (is({"pod_ticks", "probe_ticks", "gun_life_ticks", "gun_alarm_ticks", "warning_ticks",
            "demand_first_ticks", "demand_next_ticks", "bounce_ticks"}))
        return "four_frames";
    if (ends({"_ticks", "_delay"}) || is({"delay_per_emitter", "beat_length"}))
        return "ticks";
    if (is({"hull_points_per_percent", "heavy_hit", "damage_ref", "damage_cap", "hit_shake"}) ||
        ends({"_damage"}))
        return "points";
    if (ends({"_percent"}) || is({"hull_low", "gunner_lead", "wingman_lead",
                                  "radar_percent_per_eye", "bump_rebound", "bump_push_other"}))
        return "percent";
    if (ends({"turn_rate"}))
        return "turn_rate";
    if (is({"gunner_turn", "wingman_turn", "wingman_tug_turn", "spin_cap", "rigid_spin_cap"}))
        return "angle_a_frame";
    if (is({"gunner_error", "gunner_fire_within", "wingman_error", "wingman_fire_within",
            "wingman_tug_error", "sight_cone"}))
        return "angle";
    if (name == "accel")
        return "speed_a_frame";
    if (ends({"speed", "thruster_top"}) || name == "meeting_approach_gain")
        return "speed";
    if (is({"radius", "reach", "launch_at", "gun_ahead", "bolt_side", "probe_ahead",
            "craft_station", "recall_tolerance", "recall_standoff", "wingman_guard",
            "wingman_clear", "wingman_tug_room", "wingman_tug_home", "wingman_tug_near",
            "wingman_tug_loop", "launch_drop_per_tick", "gravity_reach"}) ||
        ends({"_radius", "_range", "_drop", "_distance", "gunner_reach"}))
        return "units";
    if (name == "damage")
        return "points";
    return {};
}

std::string unit_words(const std::string& unit) {
    static const std::vector<std::pair<std::string_view, std::string_view>> all{
        {"units", tr("value_units.units_24_metre")},
        {"speed", tr("value_units.speed_units_12_8_metre")},
        {"speed_a_frame", tr("value_units.speed_units_frame")},
        {"speed_thousandths", tr("value_units.thousandths_speed_unit")},
        {"fine", tr("value_units.32nds_speed_unit_each_frame")},
        {"frames", tr("value_units.frames_15_second")},
        {"four_frames", tr("value_units.steps_4_frames_15_frames")},
        {"ticks", tr("value_units.ticks_60_second")},
        {"percent", tr("value_units.percent")},
        {"thousandths", tr("value_units.thousandths")},
        {"mass_thousandths", tr("value_units.thousandths_unit_ships_masses")},
        {"angle", tr("value_units.65536_full_turn")},
        {"angle_a_frame", tr("value_units.65536_full_turn_each_frame")},
        {"angle_a_tick", tr("value_units.65536_full_turn_each_tick")},
        {"turn_rate", tr("value_units.65536_full_turn_second")},
        {"points", tr("value_units.points_damage")},
        {"pixels", tr("value_units.pixels")}};
    const auto found =
        std::ranges::find(all, unit, &std::pair<std::string_view, std::string_view>::first);
    return found == all.end() ? std::string() : std::string(found->second);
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
    if (unit == "angle_a_tick")
        return to("degrees_a_second",
                  value * 360 / 65536 * fight_ticks_a_frame * fight_frames_a_second);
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
