// What an encounter changes while it is on: the ship's parts, speed, thrust, turning and hull and
// how hard a body pulls, in the fight it makes, and what is left of them once it is over.
#include "games/common/screens/screens.h"
#include "games/common/supply/place_encounter.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/wide/supply/body_layout_json.h"
#include "games/wide/supply/place_encounter_json.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

constexpr int margin = 1;

/// What a fight's ship and bodies go by.
struct measured {
    int top_speed = 0;
    std::int64_t speed_percent = 0, thrust = 0, turn = 0;
    double mass = 0; ///< of the world and the sun together
};

/// A game with one encounter at Margin in place of the pack's own: a fight of the Sesh that
/// changes what `numbers` says.
struct changed : play {
    using play::play;

    void start(const games::supply::encounter_numbers& numbers,
               games::supply::encounter_keeps keeps = {}) {
        ASSERT_TRUE(begin());
        auto& all = const_cast<std::vector<games::supply::place_encounter>&>(
            run.game->content_of_game().place_encounters());
        games::supply::place_encounter fight;
        fight.name = "ambush";
        fight.at = {"Margin"};
        fight.ships = {{"sesh", {.kind = "skiff", .at = {-3000, 9000, 0}, .heading = 32768}},
                       {"sesh", {.kind = "skiff", .at = {3000, 9000, 0}, .heading = 32768}}};
        fight.speaks = "sesh";
        fight.fight = true;
        fight.keeps = keeps;
        fight.numbers = numbers;
        all = {fight};
    }
    games::screens::combat_screen* cockpit() {
        return dynamic_cast<games::screens::combat_screen*>(run.session->screens().top());
    }
    games::combat::declared_ship& kept() { return *view().player_model().declared(); }
    void arrive() {
        run.game->world().get<games::trade::ship_cargo>(player()).fuel = 2000;
        vars()["mod.long-ebb.day"] = 4;
        ASSERT_TRUE(fly_to(margin));
        ASSERT_NE(cockpit(), nullptr);
        walk->run_ticks(20);
    }
    static measured measure(games::screens::combat_screen& screen) {
        auto& world = wide_world_of(screen);
        measured m;
        m.top_speed = world.bodies[0].top_speed;
        m.speed_percent = world.numbers().player_speed_percent;
        m.thrust = world.numbers().thrust_accel;
        m.turn = world.bodies[0].turn_rate;
        for (int i = 0; i < world.count; ++i)
            if (const auto& o = world.bodies[static_cast<std::size_t>(i)]; o.category == 8)
                m.mass += static_cast<double>(o.mass);
        for (int i = 0; i < world.sky_count(); ++i)
            m.mass += std::ldexp(static_cast<double>(world.sky_body(i).mass),
                                 world.sky_body(i).mass_shift);
        return m;
    }
    /// Whether the Vellid's trade page would buy a cell stack now.
    bool vellid_buy_a_cell() {
        games::hooks::screen_args args;
        args.numbers["species"] = 2;
        const auto screen = run.game->make_named("trade", args);
        const auto* const page =
            dynamic_cast<games::screens::original_trade_screen*>(screen.get());
        if (!page) {
            ADD_FAILURE() << "the trade page does not open";
            return false;
        }
        return page->session().species_buys(item("cell_stack"));
    }
    void win() {
        auto& world = wide_world_of(*cockpit());
        for (int i = 2; i < world.count; ++i)
            if (const auto& o = world.bodies[static_cast<std::size_t>(i)];
                o.category == 5 && o.owner == 4 && o.state() != 0)
                world.remove(i);
        walk->run_ticks(240);
        ASSERT_EQ(var("encounter.ambush.on"), 0);
    }
};

games::combat::declared_ship& flown(games::screens::combat_screen& screen) {
    return *const_cast<games::combat::ship_model&>(screen.ship_model()).declared();
}

/// The number of the bay called `name`.
std::size_t bay(const games::combat::declared_ship& ship, const std::string& name) {
    for (std::size_t i = 0; i < ship.layout->bays.size(); ++i)
        if (ship.layout->bays[i].name == name)
            return i;
    ADD_FAILURE() << "no bay " << name;
    return 0;
}

std::vector<int> parts(const games::combat::declared_ship& ship, const std::string& name) {
    std::vector<int> out;
    for (const auto& socket : ship.bays[bay(ship, name)])
        out.push_back(socket.part);
    return out;
}

/// How many of the item the ship has, fitted and spare.
int owned(const games::combat::declared_ship& ship, int item) {
    int count = ship.spares[static_cast<std::size_t>(item)];
    for (const auto& list : ship.bays)
        for (const auto& socket : list)
            count += socket.part == item ? 1 : 0;
    return count;
}

games::supply::encounter_numbers a_faster_tug_beside_a_heavier_world() {
    games::supply::encounter_numbers numbers;
    numbers.fitted["power"] = {"cell_stack", "cell_stack", "cell_stack", "cell_stack"};
    numbers.top_speed_percent = 160;
    numbers.thrust_percent = 200;
    numbers.turning_percent = 150;
    numbers.hull = 60;
    numbers.hull_strength_percent = 200;
    numbers.body_mass_percent["sys.world"] = 1000;
    numbers.body_mass_percent["sys.sun"] = 1000;
    return numbers;
}

TEST(long_ebb_encounter_numbers, they_hold_in_its_fight_and_the_ship_is_its_own_again_after) {
    SKIP_WITHOUT_LARGE_FILES();
    // (The same fight with nothing changed, to compare with.)
    changed plain("starspeed_encounter_numbers_plain");
    plain.start({});
    plain.arrive();
    const auto before = changed::measure(*plain.cockpit());
    ASSERT_GT(before.thrust, 0);
    ASSERT_GT(before.mass, 0.0);

    changed game("starspeed_encounter_numbers");
    game.start(a_faster_tug_beside_a_heavier_world());
    const auto own = game.kept();
    const int cell = game.item("cell_stack");
    game.arrive();
    auto* const screen = game.cockpit();
    const auto now = changed::measure(*screen);
    // (The pace doubles what the pack gives, so the percents are within a unit of the plain's.)
    EXPECT_NEAR(now.speed_percent, before.speed_percent * 160 / 100, 2);
    EXPECT_EQ(now.thrust, before.thrust * 2);
    EXPECT_EQ(now.turn, before.turn * 150 / 100);
    EXPECT_GT(now.top_speed, before.top_speed * 160 / 100 - 2) << "more cells, and faster";
    EXPECT_NEAR(now.mass, before.mass * 10, before.mass / 1000);
    auto& on = flown(*screen);
    EXPECT_EQ(parts(on, "power"), (std::vector<int>{cell, cell, cell, cell}));
    EXPECT_EQ(parts(on, "drive"), parts(own, "drive"));
    EXPECT_EQ(on.hull, 60);
    EXPECT_EQ(on.layout->hull->points_per_percent, own.layout->hull->points_per_percent * 2);
    EXPECT_FALSE(game.run.game->may_save_on("cockpit"));

    EXPECT_FALSE(game.vellid_buy_a_cell()) << "a lent part is not the player's to sell";

    on.hull = 45; // (15 percent lost in it)
    game.win();
    for (const auto* ship : {&game.kept(), &flown(*screen)}) {
        EXPECT_EQ(parts(*ship, "power"), parts(own, "power"));
        EXPECT_EQ(owned(*ship, cell), owned(own, cell)) << "none is made or lost";
        EXPECT_EQ(ship->hull, own.hull - 15) << "the damage stays";
        EXPECT_EQ(ship->layout->hull->points_per_percent, own.layout->hull->points_per_percent);
    }
    EXPECT_TRUE(game.vellid_buy_a_cell());
    // (The speed holds until the cockpit is left, so that nothing jumps.)
    EXPECT_EQ(changed::measure(*screen).thrust, now.thrust);
    EXPECT_TRUE(game.run.game->may_save_on("cockpit"));
    // (And the next cockpit goes by the pack's own.)
    ASSERT_TRUE(game.fly_to(0));
    ASSERT_NE(game.cockpit(), nullptr);
    EXPECT_EQ(changed::measure(*game.cockpit()).thrust, before.thrust);
    EXPECT_EQ(changed::measure(*game.cockpit()).turn, before.turn);
}

TEST(long_ebb_encounter_numbers, a_lent_part_put_by_goes_back_and_a_broken_one_costs_nothing) {
    SKIP_WITHOUT_LARGE_FILES();
    changed game("starspeed_encounter_numbers_spares");
    game.start(a_faster_tug_beside_a_heavier_world(), {false, true, true});
    const auto own = game.kept();
    const int cell = game.item("cell_stack");
    game.arrive();
    auto& on = flown(*game.cockpit());
    auto& power = on.bays[bay(on, "power")];
    // (One lent cell is put into the spares, another knocked out.)
    ++on.spares[static_cast<std::size_t>(cell)];
    power[3] = {.part = -1, .working = false, .hit = false, .lost = -1};
    power[2] = {.part = -1, .working = false, .hit = true, .lost = cell};
    game.win();
    const auto& after = game.kept();
    EXPECT_EQ(parts(after, "power"), parts(own, "power"));
    EXPECT_EQ(owned(after, cell), owned(own, cell));
    EXPECT_EQ(after.hull, own.hull) << "no damage stays";
}

TEST(long_ebb_encounter_numbers, a_file_that_changes_them_is_read_and_a_wrong_one_refused) {
    const auto read = [](const std::string& more) {
        return games::supply::read_place_encounter(
            R"({"at": "Margin", )" + more + "}", "x", "encounters/x.json");
    };
    const auto good = read(R"("player": {"fitted": {"power": ["cell_stack", null]},
        "top_speed_percent": 150, "hull": 40, "place": [0, -9000, 0]}, "bodies": {"sys.sun": {"mass_percent": 0}})");
    ASSERT_TRUE(good) << good.error().message;
    EXPECT_EQ(good->numbers.fitted.at("power"), (std::vector<std::string>{"cell_stack", ""}));
    EXPECT_EQ(good->numbers.top_speed_percent, 150);
    EXPECT_EQ(good->numbers.thrust_percent, 100);
    EXPECT_EQ(good->numbers.hull, 40);
    ASSERT_TRUE(good->player);
    EXPECT_EQ(good->player->at, (std::array<int, 3>{0, -9000, 0}));
    EXPECT_EQ(good->numbers.body_mass_percent.at("sys.sun"), 0);
    for (const char* bad :
         {R"("player": [])", R"("player": {"speed": 2})", R"("player": {"top_speed_percent": 5})",
          R"("player": {"hull": 0})", R"("player": {"fitted": {"power": "cell_stack"}})",
          R"("player": {"fitted": {"power": [1]}})", R"("player": {"heading": 0})",
          R"("bodies": {"sys.world_still": {"mass_percent": 100}})",
          R"("bodies": {"sys.world": {}})", R"("bodies": {"sys.world": {"mass_percent": -1}})"})
        EXPECT_FALSE(read(bad)) << bad;
}

} // namespace

namespace {

/// Where the world and the sun of a fight's sky are, in whole units.
std::vector<std::array<std::int64_t, 3>> sky_of(games::screens::combat_screen& screen) {
    std::vector<std::array<std::int64_t, 3>> out;
    const auto& world = wide_world_of(screen);
    for (int i = 0; i < world.sky_count(); ++i) {
        const auto& at = world.sky_body(i).at;
        out.push_back({at[0], at[1], at[2]});
    }
    return out;
}

std::vector<games::supply::system_body_layout>& layouts_of(changed& game) {
    return const_cast<std::vector<games::supply::system_body_layout>&>(
        game.run.game->content_of_game().body_layouts());
}

/// How far off a sky body stands.
double far_off(const std::array<std::int64_t, 3>& at) {
    return std::hypot(static_cast<double>(at[0]), static_cast<double>(at[1]),
                      static_cast<double>(at[2]));
}

} // namespace

TEST(long_ebb_body_places, a_pack_and_an_encounter_put_bodies_where_they_say) {
    SKIP_WITHOUT_LARGE_FILES();
    std::vector<std::array<std::int64_t, 3>> usual, packed, met;
    {
        changed game("starspeed_long_ebb_places_usual");
        game.start({});
        game.arrive();
        usual = sky_of(*game.cockpit());
    }
    ASSERT_EQ(usual.size(), 2u) << "(Margin's world and its sun)";
    {
        changed game("starspeed_long_ebb_places_pack");
        game.start({});
        layouts_of(game) = {{"margin", {{"sys.world", {0, 10000, 0}}}}};
        game.arrive();
        packed = sky_of(*game.cockpit());
    }
    ASSERT_EQ(packed.size(), 2u);
    // (The world's size over the scenery's, 45900000 / 5000, times its place.)
    EXPECT_EQ(packed[0], (std::array<std::int64_t, 3>{0, 91800000, 0}));
    EXPECT_EQ(packed[1], usual[1]) << "the sun is not moved with the world";
    {
        changed game("starspeed_long_ebb_places_met");
        games::supply::encounter_numbers numbers;
        numbers.body_place["sys.world"] = {0, 20000, 0};
        game.start(numbers);
        layouts_of(game) = {{"Margin", {{"sys.world", {0, 10000, 0}}}}};
        game.arrive();
        met = sky_of(*game.cockpit());
    }
    ASSERT_EQ(met.size(), 2u);
    EXPECT_EQ(met[0], (std::array<std::int64_t, 3>{0, 183600000, 0}))
        << "the encounter's place is over the pack's";
    EXPECT_LT(far_off(packed[0]), far_off(met[0]));
}

TEST(long_ebb_body_places, a_layout_is_read_and_a_wrong_one_refused) {
    using games::supply::read_body_layout;
    const auto good = read_body_layout(
        R"({"_note": "x", "system": "Margin", "bodies": {"sys.sun": {"place": [-5, 0, 7]}}})",
        "bodies/margin.json");
    ASSERT_TRUE(good) << good.error().message;
    EXPECT_EQ(good->places.at("sys.sun"), (std::array<int, 3>{-5, 0, 7}));
    for (const char* bad :
         {R"([])", R"({"bodies": {}})", R"({"system": "Margin"})",
          R"({"system": "Margin", "bodies": {"sys.moon": {"place": [1, 2, 3]}}})",
          R"({"system": "Margin", "bodies": {"sys.sun": {}}})",
          R"({"system": "Margin", "bodies": {"sys.sun": {"place": [0, 0, 0]}}})",
          R"({"system": "Margin", "bodies": {"sys.sun": {"place": [4000000, 4000000, 0]}}})",
          R"({"system": "Margin", "bodies": {"sys.sun": {"place": [1, 2]}}})",
          R"({"system": "Margin", "bodies": {}, "more": 1})"})
        EXPECT_FALSE(read_body_layout(bad, "bodies/margin.json")) << bad;
}
