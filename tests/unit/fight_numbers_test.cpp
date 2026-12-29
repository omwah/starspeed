// The numbers a fight is made of (how the player's craft and guns are made, the ranges and timers
// of the fight's rules), read from a game's own file and used where the program once fixed them.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/combat/fight_numbers.h"
#include "games/common/hooks/game_data.h"
#include "games/dos16/combat/world.h"
#include "games/wide/pack/pack_game.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using combat::fight_numbers;

/// A game's data with the fight numbers the text gives.
hooks::game_data data_with(std::string_view text) {
    hooks::game_data data;
    const auto added = common::add_game_data(data, common::fight_file, text);
    EXPECT_TRUE(added) << (added ? "" : added.error().message);
    return data;
}

/// A sine table of the layout the program's maths reads.
std::vector<std::uint8_t> sine_table() {
    std::vector<std::uint8_t> bytes;
    for (std::size_t i = 0; i < flight::flight_math::table_entries; ++i) {
        const auto v = static_cast<std::int16_t>(std::lround(
            32767.0 * std::sin(2.0 * std::numbers::pi * static_cast<double>(i) / 256.0)));
        bytes.push_back(static_cast<std::uint8_t>(v & 0xFF));
        bytes.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    }
    return bytes;
}

/// The three launchable weapons: damage words, then parts, guidance and speed bytes (all unguided
/// but the second).
std::vector<std::uint8_t> weapon_table() {
    return {0x90, 0x01, 100, 0, 0, 0, 0, 0, 2, 0, 0, 1, 0, 0, 100, 100, 200, 0};
}

/// A world with the player in it, made with the fight numbers given.
struct fight {
    combat::weapon_stats weapons{weapon_table()};
    flight::flight_math math{sine_table()};
    core::msc_lcg rng{1};
    combat::world w;
    explicit fight(const fight_numbers& numbers = {})
        : w(combat::environment{
              &math, nullptr, nullptr, &rng, 2, 4, 4, &weapons, false, {}, {}, numbers}) {
        combat::spawn_player(w);
    }
};

/// How far the object is from the player's ship, which stands at the origin (the craft leave along
/// one axis, whichever the matrix puts the drop on).
int away(const combat::object& o) {
    return std::abs(o.x) + std::abs(o.y) + std::abs(o.z);
}

std::filesystem::path fresh_dir(const char* name) {
    const auto dir = starspeed::test_files::temp_root() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

} // namespace

TEST(fight_numbers, are_the_original_games_unless_the_game_gives_others) {
    // (Each number as the program has always fixed it, written out here on its own.)
    const std::vector<std::pair<std::string_view, int>> original{{"player_radius", 0x200},
                                                                 {"player_hull", 0x200},
                                                                 {"player_turn_rate", 0x800},
                                                                 {"player_top_speed", 0x28},
                                                                 {"cockpit_turn_rate", 0x4000},
                                                                 {"sight_range", 250},
                                                                 {"launched_limit", 20},
                                                                 {"unguided_limit", 4},
                                                                 {"homing_drop", 0x32},
                                                                 {"launch_drop", 0x50},
                                                                 {"launch_drop_per_tick", 5},
                                                                 {"missile_radius", 0x19},
                                                                 {"armed_missile_hull", 1},
                                                                 {"missile_turn_rate", 0x3000},
                                                                 {"pod_speed", 200},
                                                                 {"pod_radius", 1},
                                                                 {"pod_ticks", 2},
                                                                 {"probe_drop", 0x32},
                                                                 {"probe_ahead", 0},
                                                                 {"probe_speed", 150},
                                                                 {"probe_radius", 1},
                                                                 {"probe_ticks", 3},
                                                                 {"gun_ahead", 100},
                                                                 {"gun_speed", 300},
                                                                 {"gun_radius", 10},
                                                                 {"gun_life_ticks", 4},
                                                                 {"gun_alarm_ticks", 3},
                                                                 {"cannon_damage", 0x14},
                                                                 {"heavy_cannon_damage", 0x50},
                                                                 {"cannon_life_extra", 1},
                                                                 {"blaster_damage", 10},
                                                                 {"bolt_speed", 400},
                                                                 {"bolt_turn_rate", 0x4000},
                                                                 {"bolt_radius", 4},
                                                                 {"bolt_side", 0x1e},
                                                                 {"bolt_range", 800},
                                                                 {"damage_per_hull", 2},
                                                                 {"craft_check_radius", 1},
                                                                 {"halt_hull", 0x5a},
                                                                 {"halt_damage", 0x40},
                                                                 {"bounce_ticks", 2},
                                                                 {"bump_damage_shift", 1},
                                                                 {"player_box_bumps", 0},
                                                                 {"bump_full_speed", 0},
                                                                 {"bump_keep_percent", 0},
                                                                 {"bump_rebound", 0},
                                                                 {"bump_rest_frames", 0},
                                                                 {"bump_push_other", 0},
                                                                 {"launch_grace_frames", 0},
                                                                 {"player_struck_radius", 0x80},
                                                                 {"heavy_hit", 100},
                                                                 {"armour_hull", 0xc9},
                                                                 {"spark_life", 0xb},
                                                                 {"spark_speed", 200},
                                                                 {"explosion_life", 8},
                                                                 {"come_home_distance", 0x4269},
                                                                 {"sight_cone", 0x1000},
                                                                 {"flee_distance", 4000},
                                                                 {"warning_ticks", 5},
                                                                 {"demand_least", 3},
                                                                 {"demand_spread_mask", 3},
                                                                 {"demand_first_ticks", 2},
                                                                 {"demand_next_ticks", 60},
                                                                 {"score_per_hull", 2},
                                                                 {"salvage_divisor", 100},
                                                                 {"salvage_absorbed_shift", 1},
                                                                 {"beat_length", 15},
                                                                 {"pod_rush_speed", 0xaa},
                                                                 {"hull_sight_range", 0x960},
                                                                 {"blaster_delay", 12},
                                                                 {"blaster_least", 0x40},
                                                                 {"blaster_cost", 0x155},
                                                                 {"blaster_full", 0x800},
                                                                 {"blaster_rise", 5},
                                                                 {"spin_rate", 0x80},
                                                                 {"meeting_still_frames", 0},
                                                                 {"meeting_still_speed", 0},
                                                                 {"meeting_approach_gain", 0},
                                                                 {"meeting_approach_frames", 30},
                                                                 {"meeting_max_frames", 0},
                                                                 {"meeting_warn_frames", 150},
                                                                 {"meeting_engage_frames", 45},
                                                                 {"fighter_launch_in_hail", 0},
                                                                 {"turret_guided_launch", 0},
                                                                 {"turret_sight_range", 0},
                                                                 {"blaster_life_extra", 0},
                                                                 {"blaster_sight_range", 0}};
    const fight_numbers numbers;
    const auto fields = combat::fight_number_fields();
    ASSERT_EQ(fields.size(), original.size());
    for (std::size_t i = 0; i < fields.size(); ++i) {
        EXPECT_EQ(fields[i].key, original[i].first) << i;
        EXPECT_EQ(numbers.*fields[i].member, original[i].second) << fields[i].key;
        // (The default is in its own range, and the range is not empty.)
        EXPECT_LE(fields[i].least, original[i].second) << fields[i].key;
        EXPECT_GE(fields[i].most, original[i].second) << fields[i].key;
    }
    EXPECT_FALSE(numbers.complete());
    EXPECT_EQ(numbers.given.count(), 0u);
    // The two original games give nothing of their own: they have the originals' numbers.
    for (const auto module : {"starspeed.lightspeed", "starspeed.hyperspeed"}) {
        const auto data = common::shipped_game_data(module);
        ASSERT_TRUE(data) << data.error().message;
        EXPECT_EQ(data->fight_numbers, numbers) << module;
        // (Nor do they warn of a fleet first: a fleet met on a journey is met at once.)
        EXPECT_FALSE(data->rules.meetings_warn_first) << module;
    }
    // Every member is a field: nothing is left out of the table, and none is listed twice.
    for (std::size_t i = 0; i < fields.size(); ++i)
        for (std::size_t j = i + 1; j < fields.size(); ++j)
            EXPECT_TRUE(fields[i].member != fields[j].member)
                << fields[i].key << " " << fields[j].key;
    // (Nothing but the numbers and the record of which were given: only padding is left over.)
    const auto spare = sizeof(fight_numbers) - sizeof(numbers.given) - fields.size() * sizeof(int);
    EXPECT_LT(spare, alignof(fight_numbers));
}

TEST(fight_numbers, a_file_sets_the_numbers_it_gives_and_notes_which) {
    const auto some = data_with(R"({"gun_speed": 320, "pod_ticks": 3})");
    EXPECT_EQ(some.fight_numbers.gun_speed, 320);
    EXPECT_EQ(some.fight_numbers.pod_ticks, 3);
    EXPECT_EQ(some.fight_numbers.bolt_speed, 400); // (left as the originals have it)
    EXPECT_EQ(some.fight_numbers.given.count(), 2u);
    EXPECT_FALSE(some.fight_numbers.complete());
    // Every key at once: complete, and each number is what the file said.
    nlohmann::json all = nlohmann::json::object();
    int next = 1;
    for (const auto& f : combat::fight_number_fields())
        all[std::string(f.key)] =
            f.key == "demand_spread_mask" ? 7 : std::clamp(next++ % 7 + 1, f.least, f.most);
    const auto full = data_with(all.dump());
    EXPECT_TRUE(full.fight_numbers.complete());
    for (const auto& f : combat::fight_number_fields())
        EXPECT_EQ(full.fight_numbers.*f.member, all.at(std::string(f.key)).get<int>()) << f.key;
}

TEST(fight_numbers, a_bad_file_is_refused_naming_the_file_and_the_place_and_changes_nothing) {
    hooks::game_data data;
    const std::vector<std::pair<std::string, std::string>> bad{
        {R"({"gun_speeds": 300})", "gun_speeds"}, // an unknown key
        {R"({"gun_speed": "300"})", "gun_speed"}, // text, not a number
        {R"({"gun_speed": 3.5})", "gun_speed"},   // not whole
        {R"({"gun_speed": -1})", "gun_speed"},    // below its range
        {R"({"gun_speed": 32768})", "gun_speed"}, // above its range
        {R"({"flee_distance": 0})", "flee_distance"},
        {R"({"demand_spread_mask": 4})", "demand_spread_mask"}, // not one less than a power of two
        {R"({})", "no number"},
        {R"([1])", "object"},
        {R"(300)", "object"}};
    for (const auto& [text, place] : bad) {
        const auto before = data.fight_numbers;
        const auto added = common::add_game_data(data, common::fight_file, text);
        ASSERT_FALSE(added) << text;
        EXPECT_NE(added.error().message.find("rules/fight.json"), std::string::npos) << text;
        EXPECT_NE(added.error().message.find(place), std::string::npos) << added.error().message;
        EXPECT_EQ(data.fight_numbers, before) << text;
    }
    // A file too long to be a list of numbers.
    EXPECT_FALSE(common::add_game_data(
        data, common::fight_file, "{\"gun_speed\": 3, \"x\": \"" + std::string(9000, 'a') + "\"}"));
}

TEST(fight_numbers, a_throw_back_is_no_longer_than_the_frames_it_is_counted_in_can_hold) {
    // (A throw lasts `frame_ticks * bounce_ticks` frames, held in a byte: the largest frame is 20
    // ticks.)
    hooks::game_data data;
    ASSERT_TRUE(common::add_game_data(data, common::fight_file, R"({"bounce_ticks": 6})"));
    EXPECT_LE(20 * data.fight_numbers.bounce_ticks, 127);
    const auto refused = common::add_game_data(data, common::fight_file, R"({"bounce_ticks": 7})");
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("bounce_ticks"), std::string::npos);
}

TEST(fight_numbers, a_file_that_is_too_long_is_refused_before_it_is_parsed) {
    // (Text that is not JSON at all: were it parsed first, the refusal would be the parser's.)
    for (const auto& [file, size] : std::vector<std::pair<std::string_view, std::size_t>>{
             {common::fight_file, 9000},
             {common::fight_shape_file, 5000},
             {common::numbers_file, 5000},
             {common::items_file, 70000},
             {common::species_fields_file, 70000}}) {
        hooks::game_data data;
        const auto added = common::add_game_data(data, file, std::string(size, '['));
        ASSERT_FALSE(added) << file;
        EXPECT_NE(added.error().message.find("too long"), std::string::npos)
            << file << ": " << added.error().message;
    }
}

TEST(fight_numbers, a_mod_cannot_change_the_numbers) {
    hooks::game_data data;
    const auto refused = common::add_mod_data(data, common::fight_file, R"({"gun_speed": 320})");
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("cannot change"), std::string::npos);
    EXPECT_EQ(data.fight_numbers, fight_numbers{});
}

TEST(fight_numbers, the_schema_names_the_keys_and_bounds_the_reader_has) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) +
                     "/docs/modding/schemas/fight_numbers.schema.json");
    const auto schema = nlohmann::json::parse(in);
    const auto& keys = schema.at("properties");
    EXPECT_FALSE(schema.at("additionalProperties").get<bool>());
    ASSERT_EQ(keys.size(), combat::fight_number_fields().size());
    for (const auto& f : combat::fight_number_fields()) {
        const auto& rule = keys.at(std::string(f.key));
        EXPECT_EQ(rule.at("minimum").get<int>(), f.least) << f.key;
        EXPECT_EQ(rule.at("maximum").get<int>(), f.most) << f.key;
        // The top and the bottom of each range is accepted, one beyond is not.
        const auto given = [&](int value) {
            hooks::game_data data;
            return common::add_game_data(data, common::fight_file,
                                         "{\"" + std::string(f.key) +
                                             "\": " + std::to_string(value) + "}")
                .has_value();
        };
        EXPECT_TRUE(given(f.most)) << f.key;
        EXPECT_TRUE(given(f.least)) << f.key;
        EXPECT_FALSE(given(f.most + 1)) << f.key;
        EXPECT_FALSE(given(f.least - 1)) << f.key;
    }
}

TEST(fight_numbers, the_originals_numbers_make_the_originals_craft_and_guns) {
    fight f;
    auto& w = f.w;
    // The player's own two records.
    EXPECT_EQ(w.objects[0].radius, 0x200);
    EXPECT_EQ(w.objects[0].hull, 0x200);
    EXPECT_EQ(w.objects[0].turn_rate, 0x800);
    EXPECT_EQ(w.objects[0].top_speed, 0x28);
    EXPECT_EQ(w.objects[1].turn_rate, 0x4000);
    EXPECT_EQ(w.sight, 250);
    // The pod and the probe.
    const int pod = w.launch_pod();
    ASSERT_GE(pod, 0);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(pod)].speed, 200);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(pod)].timer, 8);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(pod)].radius, 1);
    const int probe = w.launch_probe();
    ASSERT_GE(probe, 0);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(probe)].speed, 150);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(probe)].timer, 12);
    // The main gun.
    const int shot = w.fire_main_gun(30);
    ASSERT_GE(shot, 0);
    const auto& gun = w.objects[static_cast<std::size_t>(shot)];
    EXPECT_EQ(gun.speed, 300);
    EXPECT_EQ(gun.radius, 10);
    EXPECT_EQ(gun.timer, 16);
    EXPECT_NEAR(away(gun), 100, 2);
    EXPECT_EQ(w.alarm_frames, 12);
    // The cannon, the heavy barrel and the blasters.
    EXPECT_EQ(w.objects[static_cast<std::size_t>(w.fire_bolt(0, 0, 500, 7, 5))].speed, 400);
    w.fire_cannon(0, 0, 500, false);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(w.count - 1)].damage_dealt, 0x14);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(w.count - 1)].timer, 5);
    w.fire_cannon(0, 0, 500, true);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(w.count - 1)].damage_dealt, 0x50);
    w.fire_blasters(0, 1, 500);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(w.count - 1)].damage_dealt, 10);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(w.count - 1)].radius, 4);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(w.count - 1)].turn_rate, 0x4000);
    // A launched craft: a homing one close under the ship, the others further down.
    const int homing = w.launch_missile(1, -1);
    ASSERT_GE(homing, 0);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(homing)].radius, 0x19);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(homing)].turn_rate, 0x3000);
    EXPECT_NEAR(away(w.objects[static_cast<std::size_t>(homing)]), 0x32, 2);
    const int straight = w.launch_missile(0, -1);
    ASSERT_GE(straight, 0);
    EXPECT_NEAR(away(w.objects[static_cast<std::size_t>(straight)]), 4 * 5 + 0x50, 2);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(straight)].hull, 1);
    // A ship that flees is taken out beyond 4000.
    EXPECT_EQ(w.phase, 2);
    w.flee(straight, 4000);
    EXPECT_NE(w.objects[static_cast<std::size_t>(straight)].state(), 0);
    EXPECT_EQ(w.phase, 3);
    w.flee(straight, 4001);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(straight)].state(), 0);
}

TEST(fight_numbers, a_games_numbers_change_what_the_craft_and_guns_are) {
    fight_numbers n;
    n.player_radius = 0x300, n.player_hull = 0x180, n.player_turn_rate = 0x900,
    n.player_top_speed = 30;
    n.cockpit_turn_rate = 0x2000, n.sight_range = 400;
    n.pod_speed = 210, n.pod_ticks = 5, n.pod_radius = 2;
    n.probe_speed = 160, n.probe_ticks = 6, n.probe_drop = 0x40, n.probe_radius = 3;
    n.gun_speed = 350, n.gun_radius = 12, n.gun_life_ticks = 2, n.gun_ahead = 120,
    n.gun_alarm_ticks = 1;
    n.bolt_speed = 500, n.bolt_radius = 6, n.bolt_turn_rate = 0x2000, n.cannon_damage = 21;
    n.heavy_cannon_damage = 90, n.cannon_life_extra = 3, n.blaster_damage = 11;
    n.blaster_life_extra = 9;
    n.homing_drop = 0x20, n.launch_drop = 0x60, n.launch_drop_per_tick = 6, n.missile_radius = 0x20;
    n.armed_missile_hull = 3, n.missile_turn_rate = 0x1000, n.flee_distance = 1000,
    n.beat_length = 7;
    fight f(n);
    auto& w = f.w;
    EXPECT_EQ(w.objects[0].radius, 0x300);
    EXPECT_EQ(w.objects[0].hull, 0x180);
    EXPECT_EQ(w.objects[0].turn_rate, 0x900);
    EXPECT_EQ(w.objects[0].top_speed, 30);
    EXPECT_EQ(w.objects[1].turn_rate, 0x2000);
    EXPECT_EQ(w.sight, 400);
    const auto pod = static_cast<std::size_t>(w.launch_pod());
    EXPECT_EQ(w.objects[pod].speed, 210);
    EXPECT_EQ(w.objects[pod].timer, 20);
    EXPECT_EQ(w.objects[pod].radius, 2);
    EXPECT_NEAR(away(w.objects[pod]), 4 * 6 + 0x60, 2);
    const auto probe = static_cast<std::size_t>(w.launch_probe());
    EXPECT_EQ(w.objects[probe].speed, 160);
    EXPECT_EQ(w.objects[probe].timer, 24);
    EXPECT_NEAR(away(w.objects[probe]), 0x40, 2);
    EXPECT_EQ(w.objects[probe].hull, 3);
    const auto shot = static_cast<std::size_t>(w.fire_main_gun(30));
    EXPECT_EQ(w.objects[shot].speed, 350);
    EXPECT_EQ(w.objects[shot].radius, 12);
    EXPECT_EQ(w.objects[shot].timer, 8);
    EXPECT_NEAR(away(w.objects[shot]), 120, 2);
    EXPECT_EQ(w.alarm_frames, 4);
    w.fire_cannon(0, 0, 500, false);
    auto& bolt = w.objects[static_cast<std::size_t>(w.count - 1)];
    EXPECT_EQ(bolt.damage_dealt, 21);
    EXPECT_EQ(bolt.speed, 500);
    EXPECT_EQ(bolt.radius, 6);
    EXPECT_EQ(bolt.turn_rate, 0x2000);
    EXPECT_EQ(bolt.timer, 7);
    w.fire_cannon(0, 0, 500, true);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(w.count - 1)].damage_dealt, 90);
    w.fire_blasters(0, 1, 500);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(w.count - 1)].damage_dealt, 11);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(w.count - 1)].timer, 13);
    const auto homing = static_cast<std::size_t>(w.launch_missile(1, -1));
    EXPECT_NEAR(away(w.objects[homing]), 0x20, 2);
    EXPECT_EQ(w.objects[homing].radius, 0x20);
    EXPECT_EQ(w.objects[homing].turn_rate, 0x1000);
    const auto straight = static_cast<std::size_t>(w.launch_missile(0, -1));
    EXPECT_EQ(w.objects[straight].hull, 3);
    w.flee(static_cast<int>(straight), 1001);
    EXPECT_EQ(w.objects[straight].state(), 0);
    // The slow beat comes when more than 7 ticks are gathered.
    int beats = 0;
    for (int i = 0; i < 10; ++i) {
        w.advance_beat();
        beats += w.beat != 0xFFFF;
    }
    EXPECT_EQ(beats, 5); // (4 ticks a frame, a beat each time more than 7 are gathered)
}

TEST(fight_numbers, the_limits_on_craft_in_flight_are_the_games) {
    fight_numbers n;
    n.unguided_limit = 2;
    n.launched_limit = 3;
    fight f(n);
    EXPECT_GE(f.w.launch_missile(0, -1), 0);
    EXPECT_GE(f.w.launch_missile(0, -1), 0);
    EXPECT_EQ(f.w.launch_missile(0, -1), -1); // (a third unguided one is not made)
    EXPECT_EQ(f.w.unguided.size(), 2u);
    EXPECT_GE(f.w.launch_missile(1, -1), 0);
    EXPECT_GE(f.w.launch_missile(1, -1), 0);
    EXPECT_EQ(f.w.launched.size(), 3u); // (the cockpit's list keeps three)
    // With the originals' numbers four unguided ones fly and the list keeps twenty.
    fight original;
    for (int i = 0; i < 5; ++i)
        original.w.launch_missile(0, -1);
    EXPECT_EQ(original.w.unguided.size(), 4u);
}

TEST(fight_numbers, the_demand_and_the_warning_count_by_the_games_numbers) {
    fight_numbers n;
    n.demand_least = 10, n.demand_spread_mask = 0, n.demand_first_ticks = 3,
    n.demand_next_ticks = 9;
    n.warning_ticks = 2;
    fight f(n);
    f.w.begin_demand();
    EXPECT_EQ(f.w.demand_count, 10);
    EXPECT_EQ(f.w.demand_clock, 12);
    f.w.level = 2;
    for (int i = 0; i < 12; ++i)
        f.w.tick_demand();
    EXPECT_EQ(f.w.demand_count, 11);
    EXPECT_EQ(f.w.demand_clock, 36);
    // The warning before the enemy opens fire.
    f.w.phase = 0;
    f.w.approach.power = true;
    f.w.approach_step();
    EXPECT_EQ(f.w.phase, 1);
    EXPECT_EQ(f.w.warning_clock, 8);
    // The originals' demand: three to six components, a clock of 8 then 240.
    fight original;
    original.w.begin_demand();
    EXPECT_GE(original.w.demand_count, 3);
    EXPECT_LE(original.w.demand_count, 6);
    EXPECT_EQ(original.w.demand_clock, 8);
    original.w.level = 2;
    for (int i = 0; i < 8; ++i)
        original.w.tick_demand();
    EXPECT_EQ(original.w.demand_clock, 240);
}

TEST(fight_numbers, a_pack_with_own_rules_gives_every_number_of_a_fight_or_none) {
    const auto dir = fresh_dir("starspeed_fight_numbers_pack_test");
    std::filesystem::create_directories(dir / "rules");
    std::ofstream(dir / "rules" / "items.json")
        << R"({"items": [{"id": "a", "family": "f", "kind": "fitted"}]})";
    std::ofstream(dir / "game.toml") << "id = \"p\"\nname = \"P\"\napi = 1\nown_rules = true\n";
    const auto file = dir / "rules" / "fight.json";
    const auto read = [&]() {
        vfs::vfs files;
        auto source = vfs::directory_source::open(dir.string());
        EXPECT_TRUE(source);
        files.mount("pack", std::move(*source));
        hooks::game_data data;
        data.program.own_rules = true;
        // (The numbers file is its own matter: give it whole.)
        const auto added = common::add_game_data(
            data, common::numbers_file,
            R"({"tank": 360, "craft_store": 6, "component_places": 6, "resource_places": 4, "starting_pods": 0})");
        EXPECT_TRUE(added);
        auto result = games::pack::read_pack_numbers(files, data);
        return std::make_pair(std::move(result), data.fight_numbers);
    };
    // No file: read, and the game still has the originals' numbers.
    auto none = read();
    EXPECT_TRUE(none.first) << none.first.error().message;
    EXPECT_FALSE(none.second.complete());
    // Some of them: refused, naming the file.
    std::ofstream(file) << R"({"gun_speed": 320})";
    auto some = read();
    ASSERT_FALSE(some.first);
    EXPECT_NE(some.first.error().message.find("rules/fight.json"), std::string::npos);
    // All of them: read.
    nlohmann::json all = nlohmann::json::object();
    for (const auto& f : combat::fight_number_fields())
        all[std::string(f.key)] = f.least;
    std::ofstream(file) << all.dump();
    auto full = read();
    EXPECT_TRUE(full.first) << full.first.error().message;
    EXPECT_TRUE(full.second.complete());
    EXPECT_EQ(full.second.gun_speed, 0);
    // A game without the switch may give some.
    std::ofstream(file) << R"({"gun_speed": 320})";
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir.string());
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    hooks::game_data data;
    EXPECT_TRUE(games::pack::read_pack_numbers(files, data));
    EXPECT_EQ(data.fight_numbers.gun_speed, 320);
    EXPECT_EQ(data.fight_numbers.bolt_speed, 400);
}

TEST(fight_numbers,
     a_game_with_own_rules_is_listed_as_having_the_originals_until_it_gives_them_all) {
    vfs::vfs files;
    auto source =
        vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    auto loaded = games::pack::load_pack(files, fresh_dir("starspeed_fight_numbers_listed_test"));
    ASSERT_TRUE(loaded) << loaded.error().message;
    const auto listed = [&](const hooks::game_data& data) {
        loaded->campaign->use_game_data(data);
        const auto names = loaded->campaign->inherited_rules();
        return std::find(names.begin(), names.end(), "fight_numbers") != names.end();
    };
    hooks::game_data own;
    own.program.own_rules = true;
    EXPECT_TRUE(listed(own));
    // Some of them is not all.
    own = data_with(R"({"gun_speed": 320})");
    own.program.own_rules = true;
    EXPECT_TRUE(listed(own));
    // A game without its own rules has the originals' as ever, and is not told so.
    EXPECT_FALSE(listed(data_with(R"({"gun_speed": 320})")));
    // Every number: not listed.
    nlohmann::json all = nlohmann::json::object();
    for (const auto& f : combat::fight_number_fields())
        all[std::string(f.key)] = f.least;
    auto full = data_with(all.dump());
    full.program.own_rules = true;
    EXPECT_FALSE(listed(full));
    // The shape is listed on its own until the game gives it whole.
    const auto shape_listed = [&](const hooks::game_data& data) {
        loaded->campaign->use_game_data(data);
        const auto names = loaded->campaign->inherited_rules();
        return std::find(names.begin(), names.end(), "fight_shape") != names.end();
    };
    EXPECT_TRUE(shape_listed(full));
    ASSERT_TRUE(common::add_game_data(
        full, common::fight_shape_file,
        R"({"objects": 12, "launch_types": [{"damage": 1, "parts": 0, "guidance": 0, "speed": 5}]})"));
    EXPECT_FALSE(shape_listed(full));
}

TEST(fight_numbers, a_game_may_leave_out_the_two_numbers_of_a_warning_in_the_drive_it_does_not_have) {
    nlohmann::json all = nlohmann::json::object();
    for (const auto& f : combat::fight_number_fields())
        all[std::string(f.key)] = f.least;
    // Every number but those two is a whole file; with another missing it is not.
    all.erase("meeting_warn_frames");
    all.erase("meeting_engage_frames");
    hooks::game_data data;
    ASSERT_TRUE(common::add_game_data(data, common::fight_file, all.dump()));
    EXPECT_TRUE(data.fight_numbers.complete());
    EXPECT_EQ(data.fight_numbers.meeting_warn_frames, 150) << "the originals' number stays";
    EXPECT_EQ(data.fight_numbers.meeting_engage_frames, 45);
    all.erase("meeting_still_frames");
    hooks::game_data short_of_one;
    ASSERT_TRUE(common::add_game_data(short_of_one, common::fight_file, all.dump()));
    EXPECT_FALSE(short_of_one.fight_numbers.complete());
}

TEST(fight_shape, is_the_original_games_unless_the_game_gives_another) {
    const combat::fight_shape original;
    EXPECT_EQ(original.objects, 30);
    EXPECT_TRUE(original.launch_types.empty());
    EXPECT_EQ(original.given, 0u);
    EXPECT_FALSE(original.complete());
    EXPECT_EQ(combat::world{combat::environment{}}.capacity(), 30);
    for (const auto module : {"starspeed.lightspeed", "starspeed.hyperspeed"}) {
        const auto data = common::shipped_game_data(module);
        ASSERT_TRUE(data) << data.error().message;
        EXPECT_EQ(data->fight_shape, original) << module;
    }
}

TEST(fight_shape, the_craft_aboard_are_the_items_spares_and_the_store_for_the_kinds_it_serves) {
    const std::array<int, 4> spares{7, 4, 2, 9};
    // No kind is an item: the one store serves them all.
    EXPECT_EQ(combat::craft_aboard(spares, std::array<int, 3>{-1, -1, -1}, 3, 10), 10);
    // Only some are: the items' spares and the store for the others.
    EXPECT_EQ(combat::craft_aboard(spares, std::array<int, 3>{1, 3, -1}, 3, 10), 4 + 9 + 10);
    // All are: the store is not counted.
    EXPECT_EQ(combat::craft_aboard(spares, std::array<int, 3>{1, 3, 0}, 3, 10), 4 + 9 + 7);
    // A game of two kinds, both items, has no third to be served by the store.
    EXPECT_EQ(combat::craft_aboard(spares, std::array<int, 3>{1, 3, -1}, 2, 10), 4 + 9);
    // An item the spares do not have is the store's kind; no ship's spares leaves the store.
    EXPECT_EQ(combat::craft_aboard(spares, std::array<int, 3>{1, 8, 0}, 3, 10), 4 + 7 + 10);
    EXPECT_EQ(combat::craft_aboard({}, std::array<int, 3>{1, 3, 0}, 3, 10), 10);
}

TEST(fight_shape, a_file_gives_the_table_and_the_craft_and_notes_which) {
    hooks::game_data data;
    ASSERT_TRUE(common::add_game_data(data, common::fight_shape_file, R"({"objects": 12})"));
    EXPECT_EQ(data.fight_shape.objects, 12);
    EXPECT_TRUE(data.fight_shape.launch_types.empty());
    EXPECT_EQ(data.fight_shape.given, 1u);
    ASSERT_TRUE(common::add_game_data(
        data, common::fight_shape_file,
        R"({"launch_types": [{"damage": 300, "parts": 0, "guidance": 0, "speed": 90},
                              {"damage": 0, "parts": 2, "guidance": 1, "speed": 120}]})"));
    EXPECT_EQ(data.fight_shape.objects, 12);
    ASSERT_EQ(data.fight_shape.launch_types.size(), 2u);
    EXPECT_EQ(data.fight_shape.launch_types[1], (combat::launch_type{0, 2, 1, 120, {}, {}}));
    EXPECT_TRUE(data.fight_shape.complete());
}

TEST(fight_shape, a_game_may_leave_weapons_out_and_with_no_craft_need_not_give_any) {
    hooks::game_data data;
    ASSERT_TRUE(common::add_game_data(data, common::fight_shape_file, R"({"objects": 12,
        "without": ["turret", "kamikaze", "guided_missile", "fighter"]})"));
    EXPECT_EQ(data.fight_shape.without, (combat::weapons_left_out{false, true, true, true, true}));
    EXPECT_TRUE(data.fight_shape.complete());
    for (const char* wrong : {R"({"without": "gun"})", R"({"without": ["laser"]})"}) {
        const auto refused = common::add_game_data(data, common::fight_shape_file, wrong);
        ASSERT_FALSE(refused) << wrong;
        EXPECT_NE(refused.error().message.find("\"guided_missile\""), std::string::npos)
            << refused.error().message;
    }
}

TEST(fight_shape, a_kind_of_craft_and_the_probe_may_name_the_item_each_launch_spends) {
    hooks::game_data data;
    ASSERT_TRUE(common::add_game_data(
        data, common::fight_shape_file,
        R"({"launch_types": [{"damage": 300, "parts": 0, "guidance": 0, "speed": 90, "item": "ram"},
                              {"damage": 0, "parts": 2, "guidance": 1, "speed": 120}],
            "probe_item": "buoy"})"));
    ASSERT_EQ(data.fight_shape.launch_types.size(), 2u);
    EXPECT_EQ(data.fight_shape.launch_types[0].item, "ram");
    EXPECT_TRUE(data.fight_shape.launch_types[1].item.empty());
    EXPECT_EQ(data.fight_shape.probe_item, "buoy");
    // A file that names none has none (the ship's one store serves, as in the original games).
    hooks::game_data plain;
    ASSERT_TRUE(common::add_game_data(plain, common::fight_shape_file, R"({"objects": 12})"));
    EXPECT_TRUE(plain.fight_shape.probe_item.empty());
    EXPECT_FALSE(common::add_game_data(
        plain, common::fight_shape_file,
        R"({"launch_types": [{"damage": 1, "parts": 0, "guidance": 0, "speed": 1, "item": 4}]})"));
    EXPECT_FALSE(common::add_game_data(plain, common::fight_shape_file, R"({"probe_item": 4})"));
}

TEST(fight_shape, a_kind_of_craft_may_give_its_drive_and_steering) {
    hooks::game_data data;
    ASSERT_TRUE(common::add_game_data(
        data, common::fight_shape_file,
        R"({"launch_types": [{"damage": 3, "parts": 0, "guidance": 1, "speed": 90, "top_speed": 900,
                              "accel": 40, "turn_rate": 32768, "turn_gain": 15,
                              "steer_after": 8},
                             {"damage": 3, "parts": 0, "guidance": 1, "speed": 90}]})"));
    const combat::weapon_stats weapons(data.fight_shape.launch_types);
    EXPECT_EQ(weapons.speed[0], 90);
    EXPECT_EQ(weapons.top_speed[0], 900);
    EXPECT_EQ(weapons.accel[0], 40);
    EXPECT_EQ(weapons.turn_rate[0], 32768);
    EXPECT_EQ(weapons.turn_gain[0], 15);
    EXPECT_EQ(weapons.steer_after[0], 8);
    // A kind that gives none flies as it did.
    EXPECT_EQ(weapons.top_speed[1], 0);
    EXPECT_EQ(weapons.accel[1], 0);
    EXPECT_EQ(weapons.turn_rate[1], 0);
    EXPECT_EQ(weapons.turn_gain[1], 1);
    EXPECT_EQ(weapons.steer_after[1], 0);
    for (const char* const wrong :
         {R"("top_speed": 900)", R"("accel": 4)", R"("top_speed": 80, "accel": 4)",
          R"("top_speed": 2001, "accel": 4)", R"("turn_gain": 0)", R"("turn_rate": 65536)",
          R"("steer_after": 1001)", R"("top_speed": 900, "accel": 4, "eject_frames": 2)"}) {
        hooks::game_data refused;
        const std::string text =
            std::string(R"({"launch_types": [{"damage": 3, "parts": 0, "guidance": 1, )") +
            R"("speed": 90, )" + wrong + "}]}";
        EXPECT_FALSE(common::add_game_data(refused, common::fight_shape_file, text)) << wrong;
    }
}

TEST(fight_shape, a_kind_of_craft_may_give_its_own_mass) {
    hooks::game_data data;
    ASSERT_TRUE(common::add_game_data(
        data, common::fight_shape_file,
        R"({"launch_types": [{"damage": 3, "parts": 0, "guidance": 1, "speed": 90, "missile_mass": 4000},
                             {"damage": 3, "parts": 0, "guidance": 1, "speed": 90}]})"));
    const combat::weapon_stats weapons(data.fight_shape.launch_types);
    EXPECT_EQ(weapons.missile_mass[0], 4000);
    EXPECT_EQ(weapons.missile_mass[1], 0) << "the fight world's";
    for (const char* const wrong : {R"("missile_mass": 0)", R"("missile_mass": 1000001)"}) {
        hooks::game_data refused;
        const std::string text =
            std::string(R"({"launch_types": [{"damage": 3, "parts": 0, "guidance": 1, )") +
            R"("speed": 90, )" + wrong + "}]}";
        EXPECT_FALSE(common::add_game_data(refused, common::fight_shape_file, text)) << wrong;
    }
}

TEST(fight_shape, unguided_craft_taken_back_are_counted_by_their_kind) {
    const std::vector<combat::launch_type> kinds{
        {250, 0, 0, 90, {}, {}}, {0, 3, 1, 120, {}, {}}, {0, 2, 0, 60, {}, {}}};
    const combat::weapon_stats weapons(kinds);
    flight::flight_math math{sine_table()};
    core::msc_lcg rng{1};
    combat::world w{
        combat::environment{&math, nullptr, nullptr, &rng, 2, 4, 4, &weapons, false, {}, {}, {}}};
    combat::spawn_player(w);
    ASSERT_GE(w.launch_missile(2, -1), 0);
    ASSERT_GE(w.launch_missile(1, -1), 0);
    ASSERT_GE(w.launch_missile(0, -1), 0);
    std::array<int, combat::weapon_stats::types> back{};
    EXPECT_EQ(w.take_back_unguided(&back), 2) << "the homing one is not taken back";
    EXPECT_EQ(back, (std::array<int, 3>{1, 0, 1}));
}

TEST(fight_shape, a_bad_file_is_refused_naming_the_file_and_the_place_and_changes_nothing) {
    hooks::game_data data;
    const std::vector<std::pair<std::string, std::string>> bad{
        {R"({"object": 12})", "object"},
        {R"({"objects": 1})", "objects"},
        {R"({"objects": 2})", "objects"}, // (the species' fights read the third place)
        {R"({"objects": 65})", "objects"},
        {R"({"objects": "12"})", "objects"},
        {R"({"launch_types": []})", "launch_types"},
        {R"({"launch_types": 3})", "launch_types"},
        {R"({"launch_types": [{"damage": 1, "parts": 0, "guidance": 0, "speed": 1},
            {"damage": 1, "parts": 0, "guidance": 0, "speed": 1}, {"damage": 1, "parts": 0, "guidance": 0, "speed": 1},
            {"damage": 1, "parts": 0, "guidance": 0, "speed": 1}]})",
         "launch_types"},
        {R"({"launch_types": [{"damage": 1, "parts": 0, "guidance": 0}]})", "speed"},
        {R"({"launch_types": [{"damage": 1, "parts": 0, "guidance": 0, "speed": 256}]})", "speed"},
        {R"({"launch_types": [{"damage": 1, "parts": 0, "guidance": 0, "speed": 1, "range": 4}]})",
         "range"},
        {R"({})", "nothing"},
        {R"([12])", "object"}};
    for (const auto& [text, place] : bad) {
        const auto before = data.fight_shape;
        const auto added = common::add_game_data(data, common::fight_shape_file, text);
        ASSERT_FALSE(added) << text;
        EXPECT_NE(added.error().message.find("rules/fight_shape.json"), std::string::npos) << text;
        EXPECT_NE(added.error().message.find(place), std::string::npos) << added.error().message;
        EXPECT_EQ(data.fight_shape, before) << text;
    }
    // A mod cannot change it.
    EXPECT_FALSE(common::add_mod_data(data, common::fight_shape_file, R"({"objects": 12})"));
}

TEST(fight_shape, the_schema_names_the_keys_and_bounds_the_reader_has) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) +
                     "/docs/modding/schemas/fight_shape.schema.json");
    const auto schema = nlohmann::json::parse(in);
    const auto& keys = schema.at("properties");
    EXPECT_FALSE(schema.at("additionalProperties").get<bool>());
    EXPECT_EQ(keys.size(), 4u);
    EXPECT_EQ(keys.at("objects").at("minimum").get<int>(), combat::fight_shape::least_objects);
    EXPECT_EQ(keys.at("objects").at("maximum").get<int>(), combat::fight_shape::most_objects);
    EXPECT_EQ(keys.at("launch_types").at("maxItems").get<int>(),
              combat::fight_shape::most_launch_types);
    const auto accepts = [](int objects) {
        hooks::game_data data;
        return common::add_game_data(data, common::fight_shape_file,
                                     "{\"objects\": " + std::to_string(objects) + "}")
            .has_value();
    };
    EXPECT_TRUE(accepts(3));
    EXPECT_TRUE(accepts(64));
    EXPECT_FALSE(accepts(2));
    EXPECT_FALSE(accepts(65));
}

TEST(fight_shape, the_games_kinds_of_craft_are_the_ones_that_launch) {
    const std::vector<combat::launch_type> kinds{{250, 0, 0, 90, {}, {}}, {0, 3, 1, 120, {}, {}}};
    const combat::weapon_stats weapons(kinds);
    EXPECT_EQ(weapons.count, 2);
    EXPECT_EQ(weapons.damage[0], 250);
    EXPECT_EQ(weapons.parts[1], 3);
    EXPECT_EQ(weapons.guidance[1], 1);
    EXPECT_EQ(weapons.speed[1], 120);
    flight::flight_math math{sine_table()};
    core::msc_lcg rng{1};
    combat::world w{
        combat::environment{&math, nullptr, nullptr, &rng, 2, 4, 4, &weapons, false, {}, {}, {}}};
    combat::spawn_player(w);
    EXPECT_GE(w.launch_missile(1, -1), 0);
    const int before = w.count;
    EXPECT_EQ(w.launch_missile(2, -1), -1) << "the game has no third kind";
    EXPECT_EQ(w.count, before);
    const int n = w.launch_missile(0, -1);
    ASSERT_GE(n, 0);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(n)].damage_dealt, 250);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(n)].speed, 90);
}

TEST(fight_shape, a_pack_with_own_rules_gives_the_whole_shape_or_none) {
    const auto dir = fresh_dir("starspeed_fight_shape_pack_test");
    std::filesystem::create_directories(dir / "rules");
    std::ofstream(dir / "rules" / "items.json")
        << R"({"items": [{"id": "a", "family": "f", "kind": "fitted"}]})";
    std::ofstream(dir / "game.toml") << "id = \"p\"\nname = \"P\"\napi = 1\nown_rules = true\n";
    const auto file = dir / "rules" / "fight_shape.json";
    const auto read = [&](bool own) {
        vfs::vfs files;
        auto source = vfs::directory_source::open(dir.string());
        EXPECT_TRUE(source);
        files.mount("pack", std::move(*source));
        hooks::game_data data;
        data.program.own_rules = own;
        const auto added = common::add_game_data(
            data, common::numbers_file,
            R"({"tank": 360, "craft_store": 6, "component_places": 6, "resource_places": 4, "starting_pods": 0})");
        EXPECT_TRUE(added);
        auto result = games::pack::read_pack_numbers(files, data);
        return std::make_pair(std::move(result), data.fight_shape);
    };
    EXPECT_TRUE(read(true).first); // (none: it has the originals', and is listed so)
    std::ofstream(file) << R"({"objects": 12})";
    auto some = read(true);
    ASSERT_FALSE(some.first);
    EXPECT_NE(some.first.error().message.find("rules/fight_shape.json"), std::string::npos);
    auto free = read(false);
    EXPECT_TRUE(free.first);
    EXPECT_EQ(free.second.objects, 12);
    std::ofstream(file)
        << R"({"objects": 12, "launch_types": [{"damage": 1, "parts": 0, "guidance": 0, "speed": 5}]})";
    auto all = read(true);
    EXPECT_TRUE(all.first) << all.first.error().message;
    EXPECT_TRUE(all.second.complete());
}

TEST(fight_shape, a_kind_of_craft_may_give_the_place_it_leaves_from_and_the_reader_bounds_it) {
    hooks::game_data data;
    ASSERT_TRUE(common::add_game_data(
        data, common::fight_shape_file,
        R"({"launch_types": [{"damage": 300, "parts": 0, "guidance": 0, "speed": 90, "launch_at": [-156, 445, -102]},
                              {"damage": 0, "parts": 2, "guidance": 1, "speed": 120}]})"));
    ASSERT_EQ(data.fight_shape.launch_types.size(), 2u);
    ASSERT_TRUE(data.fight_shape.launch_types[0].launch_at);
    EXPECT_EQ(*data.fight_shape.launch_types[0].launch_at, (std::array<int, 3>{-156, 445, -102}));
    EXPECT_FALSE(data.fight_shape.launch_types[1].launch_at) << "a kind that gives none has none";
    const auto refused = [](const std::string& at) {
        hooks::game_data other;
        return !common::add_game_data(
            other, common::fight_shape_file,
            R"({"launch_types": [{"damage": 1, "parts": 0, "guidance": 0, "speed": 1, "launch_at": )" +
                at + "}]}");
    };
    EXPECT_TRUE(refused("[1, 2]"));
    EXPECT_TRUE(refused("[1, 2, 3, 4]"));
    EXPECT_TRUE(refused("[1, 2, 4001]"));
    EXPECT_TRUE(refused("[1, -4001, 3]"));
    EXPECT_TRUE(refused("[1, 2.5, 3]"));
    EXPECT_TRUE(refused("\"under\""));
    EXPECT_FALSE(refused("[4000, -4000, 0]"));
}

TEST(fight_shape, a_craft_starts_at_its_own_place_turned_with_the_ship_and_the_others_under_it) {
    std::vector<combat::launch_type> kinds{
        {250, 0, 0, 90, {}, {}}, {0, 3, 1, 120, {}, {}}, {0, 2, 0, 60, {}, {}}};
    kinds[0].launch_at = std::array<int, 3>{-156, 445, -102};
    kinds[2].launch_at = std::array<int, 3>{30, 0, -100};
    const combat::weapon_stats weapons(kinds);
    flight::flight_math math{sine_table()};
    core::msc_lcg rng{1};
    combat::world w{
        combat::environment{&math, nullptr, nullptr, &rng, 2, 4, 4, &weapons, false, {}, {}, {}}};
    combat::spawn_player(w);
    const auto at = [&](int kind) -> const combat::object& {
        const int n = w.launch_missile(kind, 5);
        EXPECT_GE(n, 2);
        return w.objects[static_cast<std::size_t>(n)];
    };
    const auto& first = at(0);
    EXPECT_EQ(first.x, w.objects[0].x - 156);
    EXPECT_EQ(first.y, w.objects[0].y + 445);
    EXPECT_EQ(first.z, w.objects[0].z - 102);
    EXPECT_EQ(first.previous_x, first.x) << "it starts there, not moving to there";
    const auto& second = at(1);
    EXPECT_EQ(second.x, w.objects[0].x) << "a kind without a place leaves from under the ship";
    EXPECT_EQ(second.y, w.objects[0].y);
    EXPECT_EQ(second.z, w.objects[0].z - 0x32);
    const auto& third = at(2);
    EXPECT_EQ(third.x, w.objects[0].x + 30);
    EXPECT_EQ(third.z, w.objects[0].z - 100);
    // Its place is turned with the ship: a quarter turn takes what was ahead to the side.
    w.objects[0].heading = 0x4000;
    const auto& turned = at(0);
    EXPECT_NEAR(std::abs(turned.x - w.objects[0].x), 445, 2);
    EXPECT_NEAR(std::abs(turned.y - w.objects[0].y), 156, 2);
    EXPECT_EQ(turned.z, w.objects[0].z - 102);
}

namespace {

/// A world whose ship rebounds, with a large hull put at the origin and the ship at `x`.
struct rebound_fight {
    fight_numbers numbers;
    std::optional<fight> f;
    int other = -1;
    explicit rebound_fight(int x) {
        numbers.halt_damage = 32767;
        numbers.bump_full_speed = 1;
        numbers.bump_rebound = 4000;
        numbers.bump_push_other = 10000;
        numbers.bump_keep_percent = 0;
        f.emplace(numbers);
        auto& w = f->w;
        w.objects[0].x = w.objects[0].previous_x = static_cast<std::int16_t>(x);
        other = w.allocate();
        auto& o = w.objects[static_cast<std::size_t>(other)];
        o.category = 5, o.owner = 2, o.hull = 500;
    }
};

bool has_event(const combat::world& w, combat::event::kind what) {
    return std::ranges::any_of(w.events, [&](const auto& e) { return e.what == what; });
}

} // namespace

TEST(rebound, a_closing_speed_at_the_extremes_is_held_to_what_a_coordinate_takes) {
    rebound_fight game(20000);
    auto& w = game.f->w;
    w.rebound_player(game.other, 100000);
    // The cost is held to what a damage word takes, and the throw and the push to what a
    // coordinate does, in the direction away from the other ship and not wrapped round.
    const auto struck = std::ranges::find_if(
        w.events, [](const auto& e) { return e.what == combat::event::kind::player_struck; });
    ASSERT_NE(struck, w.events.end());
    EXPECT_EQ(struck->value, 32767);
    EXPECT_EQ(w.bounce.step[0], 32767);
    EXPECT_EQ(w.bounce.step[1], 0);
    const auto& pushed = w.objects[static_cast<std::size_t>(game.other)];
    EXPECT_EQ(pushed.x, -32767);
    EXPECT_EQ(pushed.previous_x, pushed.x);
}

TEST(rebound, is_heard_and_felt_only_from_the_ship) {
    rebound_fight seen(20000);
    seen.f->w.rebound_player(seen.other, 64);
    EXPECT_TRUE(has_event(seen.f->w, combat::event::kind::bumped));
    EXPECT_TRUE(has_event(seen.f->w, combat::event::kind::sound));
    EXPECT_TRUE(has_event(seen.f->w, combat::event::kind::halted)) << "the ship is at rest";
    rebound_fight flown(20000);
    flown.f->w.viewpoint = 2; // (a craft is being flown)
    flown.f->w.rebound_player(flown.other, 64);
    EXPECT_FALSE(has_event(flown.f->w, combat::event::kind::bumped));
    EXPECT_FALSE(has_event(flown.f->w, combat::event::kind::sound));
    EXPECT_FALSE(has_event(flown.f->w, combat::event::kind::halted));
}

TEST(world_table, a_slot_handed_out_again_carries_no_grace_and_no_bump_of_the_last_object) {
    fight game;
    auto& w = game.w;
    // A free slot is cleared whole, and is no longer what bumped the ship.
    const int first = w.allocate();
    auto& slot = w.objects[static_cast<std::size_t>(first)];
    slot.grace = 40;
    w.bumped_by = first;
    EXPECT_EQ(w.allocate(), first);
    EXPECT_EQ(slot.grace, 0);
    EXPECT_EQ(w.bumped_by, -1);
    // With the table full the last slot is handed out again: what its object had of grace, and its
    // part in the last bump, are not given to the new one.
    for (auto& o : w.objects)
        o.category = 5;
    const int last = w.capacity() - 1;
    w.objects[static_cast<std::size_t>(last)].grace = 50;
    w.bumped_by = last;
    EXPECT_EQ(w.allocate(), last);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(last)].grace, 0);
    EXPECT_EQ(w.bumped_by, -1);
}

TEST(fight_shape, a_kind_of_craft_may_take_the_push_of_its_launch_back_and_the_reader_bounds_it) {
    const auto read = [](const std::string& frames) {
        hooks::game_data data;
        const bool ok = static_cast<bool>(common::add_game_data(
            data, common::fight_shape_file,
            R"({"launch_types": [{"damage": 1, "parts": 0, "guidance": 0, "speed": 1, "eject_speed": 80, "eject_frames": 20)" +
                frames + "}]}"));
        return std::pair{ok, ok ? data.fight_shape.launch_types[0].eject_release_frames : -1};
    };
    EXPECT_EQ(read(""), (std::pair{true, 0})) << "left out: off";
    EXPECT_EQ(read(R"(, "eject_release_frames": 15)"), (std::pair{true, 15}));
    EXPECT_EQ(read(R"(, "eject_release_frames": 1000)"), (std::pair{true, 1000}));
    EXPECT_FALSE(read(R"(, "eject_release_frames": 1001)").first);
    EXPECT_FALSE(read(R"(, "eject_release_frames": -1)").first);
    EXPECT_FALSE(read(R"(, "eject_release_frames": 2.5)").first);
}

TEST(fight_shape, a_kind_of_craft_may_name_its_model_and_the_reader_bounds_it) {
    const auto read = [](const std::string& model) {
        hooks::game_data data;
        const bool ok = static_cast<bool>(common::add_game_data(
            data, common::fight_shape_file,
            R"({"launch_types": [{"damage": 1, "parts": 0, "guidance": 0, "speed": 1)" + model +
                "}]}"));
        return std::pair{ok, ok ? data.fight_shape.launch_types[0].model : -2};
    };
    EXPECT_EQ(read(""), (std::pair{true, -1})) << "left out: the fight's own choice";
    EXPECT_EQ(read(R"(, "model": 14)"), (std::pair{true, 14}));
    EXPECT_EQ(read(R"(, "model": 0)"), (std::pair{true, 0}));
    EXPECT_EQ(read(R"(, "model": 127)"), (std::pair{true, 127}));
    EXPECT_FALSE(read(R"(, "model": 128)").first);
    EXPECT_FALSE(read(R"(, "model": -1)").first);
    EXPECT_FALSE(read(R"(, "model": 1.5)").first);
}
