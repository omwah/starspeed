// The ships of the peoples a pack's game fights (`rules/fleet_ships.json`): what the file may hold,
// what of it is refused, and what the power of the player's ship comes to.
#include "games/common/campaign/game_data_files.h"
#include "games/common/combat/fleet_ships.h"
#include "games/common/combat/placed_ship.h"
#include "games/common/combat/ship_engines.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <string>
#include <variant>

namespace {

namespace fs = std::filesystem;
namespace common = starspeed::games::common;
namespace combat = starspeed::games::combat;
using starspeed::games::hooks::game_data;
using json = nlohmann::json;

json smallest() {
    return json::parse(R"({"peoples": {"raiders": {
        "ships": {"raider": {"hull": 120, "radius": 160, "top_speed": 160, "turn_rate": 1400, "model": 256,
                             "weapons": {"bolt": {"damage": 20, "reach": 2400, "cooldown": 30, "life": 40,
                                                  "model": 3}}}},
        "fleets": [[{"kind": "raider", "place": [-60, 2800, 20]}]]}}})");
}

std::string refusal(const json& file) {
    game_data data;
    const auto added = common::add_game_data(data, common::fleet_ships_file, file.dump());
    EXPECT_TRUE(data.fleet_ships.peoples.empty() || added) << "changed by a file that is refused";
    return added ? std::string() : added.error().message;
}

} // namespace

TEST(fleet_ships, what_is_left_out_has_its_usual_value) {
    game_data data;
    EXPECT_TRUE(data.fleet_ships.peoples.empty());
    const auto added = common::add_game_data(data, common::fleet_ships_file, smallest().dump());
    ASSERT_TRUE(added) << added.error().message;
    const auto& raiders = data.fleet_ships.peoples.at("raiders");
    EXPECT_TRUE(raiders.paced);
    const auto& raider = raiders.ships.at("raider");
    EXPECT_EQ(raider.hull, 120);
    EXPECT_EQ(raider.accel, 0);
    EXPECT_EQ(raider.mass, 0);
    EXPECT_EQ(raider.hold_mass, 0);
    EXPECT_EQ(raider.weapons.at("bolt"), (combat::fleet_weapon{20, 2400, 30, 0, 40, 3}));
    ASSERT_EQ(raiders.fleets.size(), 1u);
    EXPECT_EQ(raiders.fleets[0][0], (combat::fleet_start{"raider", {-60, 2800, 20}, 0x8000, 0}));
}

TEST(fleet_ships, a_file_that_is_wrong_is_refused_and_says_where) {
    const struct {
        const char* at;
        json value;
        const char* says;
    } wrong[] = {
        {"/ships/raider/hull", 0,
         "\"hull\" of the ship \"raider\" of \"raiders\" must be a whole number from 1 to 32767"},
        {"/ships/raider/model", 3, "from 256 to 511"},
        {"/ships/raider/top_speed", 1.5, "must be a whole number"},
        {"/ships/raider/colour", 3, "the field \"colour\" of the ship \"raider\""},
        {"/ships/raider/weapons/bolt/life", 0, "\"life\" of the weapon \"bolt\" of the ship"},
        {"/ships/raider/weapons/Big Gun", json::object(), "a name is 1 to 32 characters"},
        {"/ships/raider/weapons/ray", json::object(), "needs \"damage\""},
        {"/fleets", json::array(), "a list of 1 to 4 fleets"},
        {"/fleets/0", json::array(), "fleet 1 of \"raiders\" must be a list of 1 to 16 ships"},
        {"/fleets/0/0/kind", "hammer",
         "\"kind\" of ship 1 of fleet 1 of \"raiders\" must be one of that people's ships: raider"},
        {"/fleets/0/0/place", json::array({1, 2}), "must be three whole numbers"},
        {"/fleets/0/0/heading", 70000, "from -32768 to 65535"},
        {"/paced", 1, "\"paced\" of \"raiders\" must be true or false"}};
    for (const auto& one : wrong) {
        auto file = smallest();
        file[json::json_pointer("/peoples/raiders" + std::string(one.at))] = one.value;
        const auto why = refusal(file);
        EXPECT_NE(why.find(one.says), std::string::npos) << one.at << ": " << why;
        EXPECT_EQ(why.find("rules/fleet_ships.json: "), 0u) << why;
    }
    EXPECT_NE(refusal(json::object()), "");
    EXPECT_NE(refusal({{"peoples", json::object()}}), "");
}

TEST(fleet_ships, a_ships_behaviour_is_read_with_its_version_and_values) {
    auto file = smallest();
    {
        game_data data;
        ASSERT_TRUE(common::add_game_data(data, common::fleet_ships_file, file.dump()));
        EXPECT_FALSE(data.fleet_ships.peoples.at("raiders").ships.at("raider").behaviour);
    }
    auto& behaviour = file["peoples"]["raiders"]["ships"]["raider"]["behaviour"];
    behaviour = {{"name", "my_pack.close_in"},
                 {"version", 2},
                 {"values", {{"hold_gap", 900}, {"turns", false}, {"weapon", "bolt"}}}};
    game_data data;
    const auto added = common::add_game_data(data, common::fleet_ships_file, file.dump());
    ASSERT_TRUE(added) << added.error().message;
    const auto& read = data.fleet_ships.peoples.at("raiders").ships.at("raider").behaviour;
    ASSERT_TRUE(read);
    EXPECT_EQ(read->name, "my_pack.close_in");
    EXPECT_EQ(read->version, 2);
    ASSERT_EQ(read->values.size(), 3u);
    EXPECT_EQ(std::get<std::int32_t>(read->values.at("hold_gap")), 900);
    EXPECT_FALSE(std::get<bool>(read->values.at("turns")));
    EXPECT_EQ(std::get<std::string>(read->values.at("weapon")), "bolt");

    const struct {
        json value;
        const char* says;
    } wrong[] = {
        {json::object(), "needs \"name\""},
        {{{"name", ""}}, "must be the name a script registers a behaviour by, for example"},
        {{{"name", 3}}, "must be the name a script registers a behaviour by, for example"},
        {{{"name", "a.b"}, {"version", 0}}, "\"version\" of the behaviour of the ship \"raider\""},
        {{{"name", "a.b"}, {"speed", 1}}, "the field \"speed\" of the behaviour of the ship"},
        {{{"name", "a.b"}, {"values", 3}}, "must be an object of at most 64 values by name"},
        {{{"name", "a.b"}, {"values", {{"gap", 1.5}}}},
         "The value \"gap\" of the behaviour of the ship \"raider\" of \"raiders\" must be a whole "
         "number, true, false or a name"},
    };
    for (const auto& each : wrong) {
        behaviour = each.value;
        const auto why = refusal(file);
        EXPECT_NE(why.find(each.says), std::string::npos) << each.value << ": " << why;
    }
}

TEST(fleet_ships, a_mod_cannot_change_it) {
    game_data data;
    EXPECT_FALSE(common::add_mod_data(data, common::fleet_ships_file, smallest().dump()));
}

TEST(fleet_ships, a_fleet_is_held_to_what_the_script_can_set_up) {
    combat::fleet_people people;
    people.fleets = {{{"spark", {}, 0, 0}},
                     {{"hammer", {}, 0, 0}, {"hammer", {}, 0, 0}, {"ram", {}, 0, 0}}};
    const std::vector<combat::fleet_kind> kinds{{"hammer", 1, 1812}, {"spark", 0, 338}};
    const auto wrong = combat::fleets_beyond(people, kinds);
    ASSERT_EQ(wrong.size(), 2u);
    EXPECT_EQ(wrong[0], "Fleet 2 has 2 ships of the kind hammer, and the script of this people "
                        "takes at most 1 of it.");
    EXPECT_EQ(wrong[1], "Fleet 2 has the ship ram, which the script of this people cannot set up. "
                        "It can set up: hammer, spark.");
}

// (What the power comes to, which the fight and the studio both ask: the tug's two cell stacks at
// the files' own pace, and at the pace its fights are flown at.)
TEST(ship_engines, the_power_makes_the_top_speed_and_the_thrust) {
    combat::fight_world world;
    world.player_speed_percent = 125;
    world.thrust_accel = 64;
    world.thrust_power_ref = 72;
    EXPECT_EQ(combat::engines_top_speed(72, 125, 100), 90);
    EXPECT_EQ(combat::engines_thrust(world, 90, 100), 64);
    EXPECT_EQ(combat::engines_thrust(world, 45, 100), 32);
    EXPECT_EQ(combat::engines_thrust(world, 180, 100), 64) << "more power adds no thrust";
    // (A drive with one bell more adds to both.)
    const int faster = combat::engines_top_speed(72, 125, 115);
    EXPECT_EQ(faster, 103);
    EXPECT_EQ(combat::powered_top_speed(faster, 115), 90);
    EXPECT_EQ(combat::engines_thrust(world, faster, 115), 73);
    EXPECT_EQ(combat::engines_top_speed(32767, 1000, 200), 32767);
    world.thrust_accel = 0;
    EXPECT_EQ(combat::engines_thrust(world, 90, 100), 0);
}

// (The two steps the scripts take: a top speed past the most takes the engines down with it, and
// engines that push at all push by 1.)
TEST(fleet_ships, the_engines_as_flown_keep_within_their_limits) {
    combat::fleet_ship_kind ship;
    ship.top_speed = 120, ship.accel = 1;
    EXPECT_EQ(combat::engines_at(ship, 100, 200), (combat::flown_engines{240, 2}));
    EXPECT_EQ(combat::engines_at(ship, 100, 50), (combat::flown_engines{60, 1}));
    EXPECT_EQ(combat::engines_at(ship, 1, 100), (combat::flown_engines{1, 1}));
    ship.top_speed = 20000, ship.accel = 1000;
    EXPECT_EQ(combat::engines_at(ship, 100, 200), (combat::flown_engines{32767, 1638}));
    ship.top_speed = 0, ship.accel = 2000;
    EXPECT_EQ(combat::engines_at(ship, 5000, 400), (combat::flown_engines{0, 32767}));
    ship.accel = 0;
    EXPECT_EQ(combat::engines_at(ship, 5000, 400), (combat::flown_engines{0, 0}));
}

TEST(fleet_ships, the_long_ebbs_and_small_flights_files_read) {
    for (const char* const pack : {"games/long_ebb", "packs/examples/small-flight"}) {
        std::ifstream in(fs::path(STARSPEED_SOURCE_DIR) / pack / common::fleet_ships_file,
                         std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in),
                               std::istreambuf_iterator<char>()};
        game_data data;
        const auto added = common::add_game_data(data, common::fleet_ships_file, text);
        ASSERT_TRUE(added) << pack << ": " << added.error().message;
        EXPECT_FALSE(data.fleet_ships.peoples.empty()) << pack;
    }
}

// ---- behaviours made of phases -----------------------------------------------------------------

namespace {

json with_built(const json& behaviours) {
    auto file = smallest();
    file["behaviours"] = behaviours;
    return file;
}
json two_phases() {
    return json::parse(R"({"jab": {"title": "Jab", "phases": [
        {"name": "close_in", "do": "approach", "ends": [{"when": "nearer_than", "value": 1400}]},
        {"name": "beside", "do": "keep_formation", "ends": [{"when": "leader_gone", "go": "close_in"}]},
        {"name": "off", "do": "run"}],
        "always": [{"when": "hull_under", "value": 30, "go": "off"}]}})");
}

} // namespace

TEST(built_behaviours, phases_are_read_with_their_usual_values) {
    game_data none;
    ASSERT_TRUE(common::add_game_data(none, common::fleet_ships_file, smallest().dump()));
    EXPECT_TRUE(none.fleet_ships.behaviours.empty());

    game_data data;
    const auto added =
        common::add_game_data(data, common::fleet_ships_file, with_built(two_phases()).dump());
    ASSERT_TRUE(added) << added.error().message;
    const auto& jab = data.fleet_ships.behaviours.at("jab");
    ASSERT_EQ(jab.phases.size(), 3u);
    EXPECT_TRUE(jab.fires());
    EXPECT_TRUE(jab.follows());
    EXPECT_EQ(std::get<std::int32_t>(jab.phases[0].values.at("speed")), 100);
    EXPECT_EQ(jab.phases[0].ends.at(0).value, 1400);
    EXPECT_EQ(jab.phases[0].ends.at(0).go, "");
    EXPECT_EQ(jab.always.at(0).go, "off");
    // Every kind of phase, with nothing said of it, is one the game takes.
    for (const auto& kind : combat::phase_kinds()) {
        json one = two_phases();
        one["jab"]["phases"][0] = {{"name", "close_in"}, {"do", kind.name}};
        EXPECT_EQ(refusal(with_built(one)), "") << kind.name;
    }
}

TEST(built_behaviours, what_is_wrong_with_a_phase_is_said_in_a_sentence) {
    const struct {
        const char* at;
        json value;
        const char* says;
    } wrong[] = {
        {"/Jab", json::object(), "a name is 1 to 32 characters"},
        {"/jab/title", "", "must be a text of 1 to 64 letters, for example"},
        {"/jab/speed", 3, "the field \"speed\" of the behaviour \"jab\" is not one it has"},
        {"/jab/phases", json::array(), "must be a list of 1 to 12 phases"},
        {"/jab/phases/0/do", "wait", "must be one of: approach, circle, dart, break_away"},
        {"/jab/phases/0/name", "beside", "two phases of the behaviour \"jab\" are named"},
        {"/jab/phases/0/values",
         {{"gap", 3}},
         "has no value named \"gap\". The values of approach"},
        {"/jab/phases/0/values", {{"speed", 0}}, "must be a whole number from 1 to 100"},
        {"/jab/phases/0/values", {{"speed", 1e30}}, "must be a whole number from 1 to 100"},
        {"/jab/phases/0/values", {{"fires", 1}}, "must be true or false"},
        {"/jab/phases/0/ends/0/value", -1, "must be a whole number from 1 to 40000"},
        {"/jab/phases/0/ends/0/when", "bored", "must be one of: nearer_than, farther_than"},
        {"/jab/phases/0/ends/0/go", "nowhere", "there is no phase of that name. The phases are: "},
        {"/jab/phases/0/ends/0", {{"when", "leader_gone"}}, "only a phase of the kind"},
        {"/jab/phases/1/ends/0/value", 3, "takes none"},
        {"/jab/phases/2/ends", json::array({{{"when", "rammed"}}}), "nothing comes after it"},
        {"/jab/always/0", {{"when", "rammed"}}, "needs \"go\""},
        {"/jab/always/0",
         {{"when", "has_fired"}, {"value", 1}, {"go", "off"}},
         "counts the shots of one phase"}};
    for (const auto& one : wrong) {
        auto all = two_phases();
        all[json::json_pointer(one.at)] = one.value;
        const auto why = refusal(with_built(all));
        EXPECT_NE(why.find(one.says), std::string::npos) << one.at << ": " << why;
        EXPECT_EQ(why.find("rules/fleet_ships.json: "), 0u) << why;
    }
    json many = json::object();
    for (int i = 0; i < 33; ++i)
        many["b" + std::to_string(i)] = two_phases()["jab"];
    EXPECT_NE(refusal(with_built(many)).find("at most 32"), std::string::npos);
    EXPECT_NE(refusal(with_built(json::array())), "");
}
