#include "games/common/combat/fight_numbers.h"

#include <array>

namespace starspeed::games::combat {

namespace {

/// Every number, with the range a file may give it: what the member is stored in (a 16-bit field of
/// an object, a frame count) bounds it, and a count that something is divided by or waited for
/// starts at one.
constexpr std::array fields = std::to_array<fight_number_field>({
    {"player_radius", &fight_numbers::player_radius, 1, 32767},
    {"player_hull", &fight_numbers::player_hull, 1, 32767},
    {"player_turn_rate", &fight_numbers::player_turn_rate, 0, 65535},
    {"player_top_speed", &fight_numbers::player_top_speed, 0, 32767},
    {"cockpit_turn_rate", &fight_numbers::cockpit_turn_rate, 0, 65535},
    {"sight_range", &fight_numbers::sight_range, 0, 32767},
    {"launched_limit", &fight_numbers::launched_limit, 1, 255},
    {"unguided_limit", &fight_numbers::unguided_limit, 0, 255},
    {"homing_drop", &fight_numbers::homing_drop, 0, 2000},
    {"launch_drop", &fight_numbers::launch_drop, 0, 2000},
    {"launch_drop_per_tick", &fight_numbers::launch_drop_per_tick, 0, 100},
    {"missile_radius", &fight_numbers::missile_radius, 1, 32767},
    {"armed_missile_hull", &fight_numbers::armed_missile_hull, 1, 32767},
    {"missile_turn_rate", &fight_numbers::missile_turn_rate, 0, 65535},
    {"pod_speed", &fight_numbers::pod_speed, 0, 32767},
    {"pod_radius", &fight_numbers::pod_radius, 1, 32767},
    {"pod_ticks", &fight_numbers::pod_ticks, 1, 1000},
    {"probe_drop", &fight_numbers::probe_drop, 0, 2000},
    {"probe_ahead", &fight_numbers::probe_ahead, 0, 2000},
    {"probe_speed", &fight_numbers::probe_speed, 0, 32767},
    {"probe_radius", &fight_numbers::probe_radius, 1, 32767},
    {"probe_ticks", &fight_numbers::probe_ticks, 1, 1000},
    {"gun_ahead", &fight_numbers::gun_ahead, 0, 30000},
    {"gun_speed", &fight_numbers::gun_speed, 0, 32767},
    {"gun_radius", &fight_numbers::gun_radius, 1, 32767},
    {"gun_life_ticks", &fight_numbers::gun_life_ticks, 1, 1000},
    {"gun_alarm_ticks", &fight_numbers::gun_alarm_ticks, 0, 1000},
    {"cannon_damage", &fight_numbers::cannon_damage, 0, 32767},
    {"heavy_cannon_damage", &fight_numbers::heavy_cannon_damage, 0, 32767},
    {"cannon_life_extra", &fight_numbers::cannon_life_extra, 0, 1000},
    {"blaster_damage", &fight_numbers::blaster_damage, 0, 32767},
    {"bolt_speed", &fight_numbers::bolt_speed, 0, 32767},
    {"bolt_turn_rate", &fight_numbers::bolt_turn_rate, 0, 65535},
    {"bolt_radius", &fight_numbers::bolt_radius, 1, 32767},
    {"bolt_side", &fight_numbers::bolt_side, 0, 1000},
    {"bolt_range", &fight_numbers::bolt_range, 1, 32767},
    {"damage_per_hull", &fight_numbers::damage_per_hull, 1, 100},
    {"craft_check_radius", &fight_numbers::craft_check_radius, 1, 32767},
    {"halt_hull", &fight_numbers::halt_hull, 0, 32767},
    {"halt_damage", &fight_numbers::halt_damage, 0, 32767},
    {"bounce_ticks", &fight_numbers::bounce_ticks, 1, 6},
    {"bump_damage_shift", &fight_numbers::bump_damage_shift, 0, 15},
    {"player_box_bumps", &fight_numbers::player_box_bumps, 0, 1},
    {"bump_full_speed", &fight_numbers::bump_full_speed, 0, 32767},
    {"bump_keep_percent", &fight_numbers::bump_keep_percent, 0, 100},
    {"bump_rebound", &fight_numbers::bump_rebound, 0, 4000},
    {"bump_rest_frames", &fight_numbers::bump_rest_frames, 0, 127},
    {"bump_push_other", &fight_numbers::bump_push_other, 0, 10000},
    {"launch_grace_frames", &fight_numbers::launch_grace_frames, 0, 1000},
    {"player_struck_radius", &fight_numbers::player_struck_radius, 1, 32767},
    {"heavy_hit", &fight_numbers::heavy_hit, 0, 32767},
    {"armour_hull", &fight_numbers::armour_hull, 0, 32767},
    {"spark_life", &fight_numbers::spark_life, 1, 32767},
    {"spark_speed", &fight_numbers::spark_speed, 0, 32767},
    {"explosion_life", &fight_numbers::explosion_life, 1, 32767},
    {"come_home_distance", &fight_numbers::come_home_distance, 1, 32767},
    {"sight_cone", &fight_numbers::sight_cone, 1, 32767},
    {"flee_distance", &fight_numbers::flee_distance, 1, 32767},
    {"warning_ticks", &fight_numbers::warning_ticks, 1, 1000},
    {"demand_least", &fight_numbers::demand_least, 0, 100},
    {"demand_spread_mask", &fight_numbers::demand_spread_mask, 0, 255},
    {"demand_first_ticks", &fight_numbers::demand_first_ticks, 1, 1000},
    {"demand_next_ticks", &fight_numbers::demand_next_ticks, 1, 1000},
    {"score_per_hull", &fight_numbers::score_per_hull, 0, 1000},
    {"salvage_divisor", &fight_numbers::salvage_divisor, 1, 32767},
    {"salvage_absorbed_shift", &fight_numbers::salvage_absorbed_shift, 0, 15},
    {"beat_length", &fight_numbers::beat_length, 1, 1000},
    {"pod_rush_speed", &fight_numbers::pod_rush_speed, 0, 32767},
    {"hull_sight_range", &fight_numbers::hull_sight_range, 0, 32767},
    {"blaster_delay", &fight_numbers::blaster_delay, 1, 1000},
    {"blaster_least", &fight_numbers::blaster_least, 0, 32767},
    {"blaster_cost", &fight_numbers::blaster_cost, 0, 32767},
    {"blaster_full", &fight_numbers::blaster_full, 1, 32767},
    {"blaster_rise", &fight_numbers::blaster_rise, 0, 1000},
    {"spin_rate", &fight_numbers::spin_rate, 0, 4096},
    {"meeting_still_frames", &fight_numbers::meeting_still_frames, 0, 10000},
    {"meeting_still_speed", &fight_numbers::meeting_still_speed, 0, 32767},
    {"meeting_approach_gain", &fight_numbers::meeting_approach_gain, 0, 32767},
    {"meeting_approach_frames", &fight_numbers::meeting_approach_frames, 1, 1000},
    {"meeting_max_frames", &fight_numbers::meeting_max_frames, 0, 100000},
    {"meeting_warn_frames", &fight_numbers::meeting_warn_frames, 1, 10000},
    {"meeting_engage_frames", &fight_numbers::meeting_engage_frames, 0, 10000},
    {"fighter_launch_in_hail", &fight_numbers::fighter_launch_in_hail, 0, 1},
    {"turret_guided_launch", &fight_numbers::turret_guided_launch, 0, 1},
    {"turret_sight_range", &fight_numbers::turret_sight_range, 0, 32767},
    {"blaster_life_extra", &fight_numbers::blaster_life_extra, 0, 1000},
    {"blaster_sight_range", &fight_numbers::blaster_sight_range, 0, 32767},
});

} // namespace

/// The fields as the file lists them.
std::span<const fight_number_field> fight_number_fields() {
    return fields;
}

/// Whether every number was given: a bit is set for each field. The two numbers of a warning in the drive (the rule
/// `meetings_warn_first`) are read only by a game that has that rule, and a game that has not may leave them out.
bool fight_numbers::complete() const {
    for (std::size_t i = 0; i < fields.size(); ++i)
        if (!given.test(i) && fields[i].key != "meeting_warn_frames" && fields[i].key != "meeting_engage_frames")
            return false;
    return true;
}

} // namespace starspeed::games::combat
