#include "studio/core/feel_facts.h"

#include "games/common/combat/fight_pace.h"
#include "games/common/combat/ship_engines.h"
#include "studio/core/fight_units.h"
#include "studio/core/strings.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string_view>
#include <tuple>
#include <utility>

namespace starspeed::studio {

namespace {

/// The groups that the ship's own form has not, or has only some of.
struct more_values {
    const char* group;
    const char* file;
    std::vector<const char*> names;
};

const std::vector<more_values>& more() {
    static const std::vector<more_values> all{
        {"pace", fight_world_file, {"pace_percent", "ship_speed_percent"}},
        {"flown craft",
         fight_numbers_file,
         {"launch_drop_per_tick", "armed_missile_hull", "launch_grace_frames",
          "turret_guided_launch"}},
        {"flown craft", fight_world_file, {"leash_banner"}},
        {"shots",
         fight_world_file,
         {"shots_inherit_velocity", "bolt_mass", "blaster_bolt_mass", "recoil_fraction",
          "craft_recoil_centre"}},
        {"hits",
         fight_numbers_file,
         {"damage_per_hull", "heavy_hit", "armour_hull", "spark_life", "spark_speed"}},
        {"hits", fight_world_file, {"hit_effects", "hit_shake", "hit_nudge", "turret_damage"}},
        {"bumps",
         fight_world_file,
         {"ship_ship", "restitution", "friction", "scrape_speed", "bump_rest_frames",
          "rigid_contacts", "contact_points", "part_mass", "spin_scale", "spin_cap",
          "rigid_spin_cap", "spin_decay_frames", "spin_about_centre", "gyro_terms", "substeps_most",
          "pair_steps_most"}},
        {"ram damage",
         fight_world_file,
         {"damage_ref", "damage_ref_speed", "damage_ref_mass", "damage_floor_speed", "damage_cap",
          "damage_by_energy"}},
        {"shake and sparks",
         fight_world_file,
         {"shake_least", "shake_most", "shake_frames", "debris_most", "debris_life", "debris_speed",
          "debris_model", "bump_sound", "heavy_sound", "heavy_impulse", "scrape_sound"}},
        {"explosions", fight_numbers_file, {"explosion_life"}},
        {"explosions",
         fight_world_file,
         {"explosion_keeps_velocity", "blast_impulse", "blast_radius", "blast_by_size"}},
        {"gravity and scenery",
         fight_world_file,
         {"gravity_constant", "gravity_feel", "gravity_reach", "gravity_between",
          "gravity_through_thrust", "scenery_bodies", "sky_bodies"}},
        {"meetings",
         fight_numbers_file,
         {"meeting_still_frames", "meeting_still_speed", "meeting_approach_gain",
          "meeting_approach_frames", "meeting_max_frames", "meeting_warn_frames",
          "meeting_engage_frames", "fighter_launch_in_hail", "warning_ticks", "demand_least",
          "demand_spread_mask", "demand_first_ticks", "demand_next_ticks"}},
        {"end of a fight",
         fight_numbers_file,
         {"flee_distance", "score_per_hull", "salvage_divisor", "salvage_absorbed_shift",
          "pod_rush_speed"}},
        {"clocks", fight_numbers_file, {"beat_length", "spin_rate"}}};
    return all;
}

/// The numbers of rules/fight.json that only the original games' world reads, but for the speed the
/// cockpit sets.
constexpr std::string_view of_the_narrow_world[]{
    "player_struck_radius", "craft_check_radius", "halt_hull",         "halt_damage",
    "player_box_bumps",     "bump_full_speed",    "bump_keep_percent", "bump_rebound",
    "bump_rest_frames",     "bump_push_other",    "bounce_ticks",      "bump_damage_shift",
    "sight_range"};
constexpr const char* set_by_the_cockpit = "player_top_speed";

bool is_idle(const named_value& value) {
    return value.file == fight_numbers_file &&
           (value.at == set_by_the_cockpit ||
            std::ranges::find(of_the_narrow_world, value.at) != std::end(of_the_narrow_world));
}

/// The amount of `unit` as a person knows it.
known_amount known(const char* unit, double value) {
    return in_known_units(unit, value).value_or(known_amount{});
}

/// How far a shot of the main gun gets from the middle of the ship, in units.
double gun_reach(const games::combat::fight_numbers& numbers) {
    return numbers.gun_ahead +
           numbers.gun_speed / speeds_to_a_unit * fight_ticks_a_frame * numbers.gun_life_ticks;
}

std::string metres_words(double units) {
    return known_words(known("units", units));
}
std::string speed_words(double speed) {
    return known_words(known("speed", speed));
}

/// What the engines of a new game's ship give.
struct engines {
    long long top = 0, thrust = 0, turn = 0;
    int drive = 100;
};
std::optional<engines> engines_of(const held_game& game, const flown_numbers& fight) {
    const auto ship = new_ship(game);
    if (!ship)
        return std::nullopt;
    engines out;
    out.drive = ship->drive_percent();
    out.top = games::combat::engines_top_speed(ship->power_capacity(),
                                               fight.world.player_speed_percent, out.drive);
    out.thrust = games::combat::engines_thrust(fight.world, out.top, out.drive);
    out.turn = static_cast<long long>(fight.numbers.player_turn_rate) * ship->turn_percent() / 100;
    return out;
}

/// Looks through the numbers for what is wrong with them.
class doctor {
public:
    explicit doctor(const held_game& game)
        : game_(game), fight_(flown(game)), n_(fight_.numbers), w_(fight_.world) {}

    std::vector<fight_trouble> look() {
        engines_trouble();
        shot_trouble();
        end_trouble();
        craft_trouble();
        bump_trouble();
        fleet_trouble();
        return std::move(out_);
    }

private:
    const held_game& game_;
    flown_numbers fight_;
    const games::combat::fight_numbers& n_;
    const games::combat::fight_world& w_;
    std::vector<fight_trouble> out_;

    void broken(const char* what, std::string words) {
        out_.push_back({what, std::move(words), true});
    }
    void strange(std::string what, std::string words) {
        out_.push_back({std::move(what), std::move(words), false});
    }

    void engines_trouble() {
        // (A frame turns the ship a fifteenth of its turn rate, in whole angles.)
        const auto ship = engines_of(game_, fight_);
        if ((ship ? ship->turn : n_.player_turn_rate) < 15)
            broken("no turn", tr("feel_facts.players_ship_could_not_turn"));
        if (!ship)
            return;
        if (ship->top <= 0) {
            broken("no top speed", tr("feel_facts.players_ship_would_have_no"));
            return;
        }
        if (w_.thrust_accel > 0 && ship->thrust <= 0)
            broken("no thrust", tr("feel_facts.engines_players_ship_would_too"));
        else if (w_.thrust_accel > 0) {
            const double seconds =
                seconds_of_frames(static_cast<double>(ship->top) * fine_units_to_a_speed /
                                  static_cast<double>(ship->thrust));
            if (seconds > 60)
                strange("slow thrust", tr("feel_facts.players_ship_needs_reach_top",
                                          {known_words(known("frames", seconds * 15))}));
        }
        if (metres_a_second(static_cast<double>(ship->top)) < 1)
            strange("slow ship", tr("feel_facts.players_ship_flies_most_hardly",
                                    {speed_words(static_cast<double>(ship->top))}));
        // (Where the program cuts it.)
        if (ship->top >= 32767)
            strange("cut speed", tr("feel_facts.players_ship_fast_game_can"));
        if (w_.shots_inherit_velocity == 0 && n_.gun_speed > 0 && ship->top >= n_.gun_speed)
            strange("passes its shots", tr("feel_facts.players_ship_top_speed_fast"));
    }

    void shot_trouble() {
        if (n_.gun_speed <= 0)
            broken("gun without speed", tr("feel_facts.shots_main_gun_would_stand"));
        else if (gun_reach(n_) <= n_.player_radius)
            broken("gun without reach",
                   tr("feel_facts.shot_main_gun_would_gone",
                      {metres_words(gun_reach(n_)), metres_words(n_.player_radius)}));
        if (n_.bolt_speed <= 0)
            broken("bolts without speed", tr("feel_facts.shots_turret_flown_fighter_would"));
        for (const auto& [name, damage, whose] :
             {std::tuple{"cannon_damage", n_.cannon_damage, tr("feel_facts.turrets_lighter_gun")},
              std::tuple{"heavy_cannon_damage", n_.heavy_cannon_damage,
                         tr("feel_facts.turrets_heavier_gun")},
              std::tuple{"blaster_damage", n_.blaster_damage, tr("feel_facts.flown_fighter")}})
            if (damage <= 0)
                strange(std::string(name) + " none",
                        tr("feel_facts.shots_do_no_damage_because", {whose, name}));
        if (n_.bolt_radius > n_.player_radius)
            strange("vast bolts", tr("feel_facts.shots_turret_flown_fighter_larger",
                                     {metres_words(n_.bolt_radius)}));
    }

    void end_trouble() {
        if (n_.damage_per_hull > 10)
            strange("ships hardly break", tr("feel_facts.ship_gone_only_after_damage",
                                             {std::to_string(n_.damage_per_hull)}));
        if (n_.flee_distance > 20000)
            strange("no getting away",
                    tr("feel_facts.ship_runs_from_fight_gone", {metres_words(n_.flee_distance)}));
    }

    void craft_trouble() {
        const auto& craft = fight_.shape.launch_types;
        if (craft.empty() ||
            std::ranges::any_of(craft, [](const auto& c) { return c.parts > 0; })) {
            if (n_.blaster_full <= n_.blaster_least)
                broken("blasters never fire",
                       tr("feel_facts.blasters_flown_fighter_would_never",
                          {std::to_string(n_.blaster_least), std::to_string(n_.blaster_full)}));
            if (n_.blaster_rise <= 0)
                strange("blasters run dry", tr("feel_facts.blasters_flown_fighter_never_charged"));
        }
        if (n_.unguided_limit <= 0 &&
            (craft.empty() ||
             std::ranges::any_of(craft, [](const auto& c) { return c.guidance == 0; })))
            strange("nothing unguided", tr("feel_facts.no_craft_without_guidance_can"));
        if (w_.craft_station > 0 && n_.come_home_distance <= w_.craft_station)
            strange("short leash",
                    tr("feel_facts.launched_craft_turns_back_from",
                       {metres_words(n_.come_home_distance), metres_words(w_.craft_station)}));
        if (w_.wingman_range > 0 && w_.wingman_clear >= w_.wingman_fire_range)
            strange("wingman never fires", tr("feel_facts.craft_flies_itself_breaks_off"));
    }

    void bump_trouble() {
        if (w_.spin_decay_frames <= 0 && w_.hold_torque <= 0)
            strange("endless spin", tr("feel_facts.ship_bump_sets_spinning_never"));
        if (w_.pair_steps_most < 64 && w_.substeps_most < 64)
            strange("passes through", tr("feel_facts.things_fly_fast_can_pass"));
    }

    void fleet_trouble() {
        // (A shot fired at the top speed, where it takes the ship's speed along.)
        const auto own = engines_of(game_, fight_);
        const long long shot =
            n_.gun_speed + (own && w_.shots_inherit_velocity != 0 ? own->top : 0);
        for (const auto& [name, people] : game_.data().fleet_ships.peoples) {
            const int ships = people.paced ? w_.ship_speed_percent : 100,
                      pace = people.paced ? w_.pace_percent : 100;
            const auto called = people_words(game_, game_.data().species_of(name));
            for (const auto& [kind, ship] : people.ships)
                if (const int top = games::combat::engines_at(ship, ships, pace).top_speed;
                    n_.gun_speed > 0 && top >= shot)
                    strange("outflies " + name + "/" + kind,
                            tr("feel_facts.flies_which_fast_fastest_shot",
                               {with_article(kind), called, speed_words(top),
                                speed_words(static_cast<double>(shot))}));
            for (std::size_t f = 0; f < people.fleets.size(); ++f)
                for (std::size_t s = 0; s < people.fleets[f].size(); ++s) {
                    const auto& one = people.fleets[f][s];
                    const auto its = people.ships.find(one.kind);
                    if (its == people.ships.end())
                        continue;
                    double far = 0;
                    for (const int along : one.place) {
                        const double at = games::combat::at_pace(along, pace);
                        far += at * at;
                    }
                    if (std::sqrt(far) < n_.player_radius + its->second.radius)
                        strange("starts inside " + name + "/" + std::to_string(f) + "/" +
                                    std::to_string(s),
                                tr("feel_facts.ship_fleet_starts_fight_touching",
                                   {std::to_string(s + 1), std::to_string(f + 1), called}));
                }
        }
    }
};

} // namespace

const char* const no_fights_words = "feel_facts.no_fights_words";

bool flies_fights(const held_game& game) {
    return game.data().fight_world.world == games::combat::fight_world::kind::wide;
}

const std::vector<grouped_value>& feel_values() {
    static const std::vector<grouped_value> all = [] {
        std::vector<grouped_value> found, idle;
        const auto add = [&](std::string group, named_value value) {
            if (is_idle(value))
                idle.push_back({idle_group, std::move(value)});
            else
                found.push_back({std::move(group), std::move(value)});
        };
        for (auto& one : player_fight_values())
            add(one.group, std::move(one.value));
        for (const auto& group : more())
            for (const char* const name : group.names)
                add(group.group, {name, group.file, name});
        for (const auto name : of_the_narrow_world) {
            const std::string at(name);
            const named_value value{at == "bump_rest_frames" ? "narrow." + at : at,
                                    fight_numbers_file, at};
            if (std::ranges::none_of(idle, [&](const auto& one) { return one.value.at == at; }))
                idle.push_back({idle_group, value});
        }
        idle.push_back({idle_group, {set_by_the_cockpit, fight_numbers_file, set_by_the_cockpit}});
        // (Each group in one piece, in the order a person looks for them.)
        static constexpr std::string_view order[]{"pace",
                                                  "body",
                                                  "flight",
                                                  "turning",
                                                  "thrusters",
                                                  "gun",
                                                  "turret",
                                                  "gunner",
                                                  "shots",
                                                  "hits",
                                                  "bumps",
                                                  "ram damage",
                                                  "shake and sparks",
                                                  "explosions",
                                                  "flown craft",
                                                  "wingman",
                                                  "wingman holds ship",
                                                  "probe",
                                                  "pod",
                                                  "sight",
                                                  "meetings",
                                                  "end of a fight",
                                                  "gravity and scenery",
                                                  "clocks"};
        std::ranges::stable_sort(found, {}, [](const grouped_value& one) {
            return std::ranges::find(order, one.group) - std::begin(order);
        });
        found.insert(found.end(), idle.begin(), idle.end());
        return found;
    }();
    return all;
}

std::string why_idle(const held_game& game, const named_value& value) {
    if (!is_idle(value) || !flies_fights(game))
        return {};
    if (value.at == set_by_the_cockpit)
        return no_top_speed_words(game);
    return tr(
        "feel_facts.rules_fight_json_does_nothing",
        {value.at,
         (value.at == "bump_rest_frames" ? tr("feel_facts.one_these_fights_read_bump") : ".")});
}

std::vector<felt> feel_comes_to(const held_game& game) {
    std::vector<felt> out;
    if (!flies_fights(game))
        return out;
    const auto fight = flown(game);
    if (const auto ship = engines_of(game, fight)) {
        out.push_back({"top_speed", known("speed", static_cast<double>(ship->top))});
        if (ship->thrust > 0)
            out.push_back({"time_to_top_speed",
                           known("frames", static_cast<double>(ship->top) * fine_units_to_a_speed /
                                               static_cast<double>(ship->thrust))});
        out.push_back({"turning", known("turn_rate", static_cast<double>(ship->turn))});
    }
    const auto& n = fight.numbers;
    out.push_back({"gun_shot_speed", known("speed", n.gun_speed)});
    out.push_back({"gun_reach", known("units", gun_reach(n))});
    out.push_back({"bolt_speed", known("speed", n.bolt_speed)});
    out.push_back({"leash", known("units", n.come_home_distance)});
    out.push_back({"ram_harmless", known("speed", fight.world.damage_floor_speed)});
    return out;
}

std::string felt_words(const std::string& name) {
    static const std::vector<std::pair<std::string_view, std::string_view>> words{
        {"top_speed", tr("feel_facts.top_speed_new_games_ship")},
        {"time_to_top_speed", tr("feel_facts.time_new_games_ship_takes")},
        {"turning", tr("feel_facts.turning_new_games_ship")},
        {"gun_shot_speed", tr("feel_facts.speed_shot_main_gun")},
        {"gun_reach", tr("feel_facts.reach_main_gun")},
        {"bolt_speed", tr("feel_facts.speed_shot_turret")},
        {"leash", tr("feel_facts.distance_which_launched_craft_turns")},
        {"ram_harmless", tr("feel_facts.speed_below_which_ram_does")}};
    const auto found =
        std::ranges::find(words, name, &std::pair<std::string_view, std::string_view>::first);
    return std::string(found == words.end() ? std::string_view(name) : found->second);
}

std::vector<fight_trouble> fight_troubles(const held_game& game) {
    return flies_fights(game) ? doctor(game).look() : std::vector<fight_trouble>();
}

std::vector<fight_trouble> new_fight_troubles(const held_game& before, const held_game& after) {
    auto out = fight_troubles(after);
    if (out.empty())
        return out;
    const auto had = fight_troubles(before);
    std::erase_if(out, [&](const fight_trouble& one) {
        return std::ranges::any_of(had,
                                   [&](const fight_trouble& was) { return was.what == one.what; });
    });
    return out;
}

} // namespace starspeed::studio
