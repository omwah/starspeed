// What Harbour does for the tug (the hull mended, the hail buoys made up, a Gunner sent) is done,
// and said, only once the tug has arrived there: not while it is in the drive, not on a journey a
// fleet interrupts or a dry tank ends, and not by a save and a load on the way.
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/screens/screens.h"
#include "games/common/trade/trade_components.h"
#include "games/long_ebb/long_ebb_story.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <gtest/gtest.h>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using games::combat::declared_ship;

constexpr int harbour = 0, away = 3;
constexpr const char* mended = "Harbour has mended your hull to 100 percent.";
constexpr const char* filled = "Harbour has made up your hail buoys to six.";

games::screens::combat_screen* cockpit_of(play& game) {
    return dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
}

declared_ship& tug(play& game) {
    return *game.view().player_model().declared();
}

int& tank(play& game) {
    return game.run.game->world().get<games::trade::ship_cargo>(game.player()).fuel;
}

bool at_harbour(play& game) {
    return game.run.game->world().get<games::location>(game.player()).system ==
           game.system(harbour);
}

/// Whether the line is one Harbour gives.
bool of_harbour(const std::string& line) {
    return line.find("Harbour has") != std::string::npos ||
           line.find("The Warden sent") != std::string::npos;
}

/// The tug away from Harbour in need of all it does: the hull at 40, one hail buoy left and no
/// Gunner aboard.
::testing::AssertionResult in_need(play& game) {
    if (auto ok = game.begin(); !ok)
        return ok;
    if (auto ok = game.fly_to(away); !ok)
        return ok;
    tank(game) = 200;
    game.walk->run_ticks(600); // (what the flight out had to say is said)
    tug(game).hull = 40;
    const int buoy = game.item("hail_buoy"), mind = game.item("gun_mind");
    auto view = game.view();
    view.cargo().add(buoy, static_cast<int>(1 - view.cargo().count(buoy)));
    for (std::size_t bay = 0; bay < tug(game).bays.size(); ++bay)
        for (std::size_t socket = 0; socket < tug(game).bays[bay].size(); ++socket)
            if (tug(game).bays[bay][socket].part == mind)
                view.player_model().take(static_cast<int>(bay), static_cast<int>(socket));
    view.cargo().add(mind, static_cast<int>(-view.cargo().count(mind)));
    tug(game).spares[static_cast<std::size_t>(mind)] = 0;
    tug(game).spares[static_cast<std::size_t>(buoy)] = 1;
    return ::testing::AssertionSuccess();
}

/// Nothing of Harbour has happened yet: the hull, the buoys and the Gunner are as `in_need` left
/// them, in the game and in the cockpit on top, and the console says nothing of Harbour.
::testing::AssertionResult nothing_yet(play& game) {
    if (tug(game).hull != 40)
        return ::testing::AssertionFailure() << "the hull is at " << tug(game).hull;
    if (game.held("hail_buoy") != 1)
        return ::testing::AssertionFailure() << game.held("hail_buoy") << " buoys are held";
    if (game.held("gun_mind") != 0)
        return ::testing::AssertionFailure() << "a Gunner is aboard";
    if (const auto* const cockpit = cockpit_of(game)) {
        const auto* const flown = cockpit->ship_model().declared();
        if (flown && flown->hull != 40)
            return ::testing::AssertionFailure()
                   << "the cockpit's gauge reads a hull of " << flown->hull;
        if (of_harbour(cockpit->banner()))
            return ::testing::AssertionFailure() << "the console says: " << cockpit->banner();
    }
    return ::testing::AssertionSuccess();
}

/// Sets the tug off for the system at `index` by the chart (with `species` set out to find it).
::testing::AssertionResult set_off(play& game, int index, int species = 0) {
    if (species != 0)
        game.view().meet_by_force(species);
    auto chart = game.run.game->make_named("chart", {});
    auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
    if (!map)
        return ::testing::AssertionFailure() << "there is no chart";
    game.run.session->screens().push(std::move(chart));
    game.walk->run_ticks(2);
    if (!map->select(game.system(index)))
        return ::testing::AssertionFailure() << "the chart does not have system " << index;
    if (!press(*game.walk, "key:return"))
        return ::testing::AssertionFailure() << "the drive does not start";
    return ::testing::AssertionSuccess();
}

/// Runs, a tick at a time, as long as the tug is in the drive (the rush, or a warning in it),
/// looking at each tick that Harbour has done nothing. Ends at the first screen out of the drive.
::testing::AssertionResult nothing_in_the_drive(play& game) {
    for (int tick = 0; tick < 6000; ++tick) {
        const auto* const cockpit = cockpit_of(game);
        if (!cockpit || !cockpit->driving())
            return tick > 0 ? ::testing::AssertionSuccess()
                            : ::testing::AssertionFailure() << "the tug is not in the drive";
        if (auto ok = nothing_yet(game); !ok)
            return ok << " (after " << tick << " ticks in the drive)";
        game.walk->run_ticks(1);
    }
    return ::testing::AssertionFailure() << "the drive does not end";
}

/// Runs, a tick at a time, as long as the tug is in the meeting with a fleet on the way (its own
/// cockpit, flown), looking at each tick that Harbour has done nothing. Ends at the first screen
/// that is not the meeting.
::testing::AssertionResult nothing_in_the_meeting(play& game) {
    for (int tick = 0; tick < 6000; ++tick) {
        const auto* const cockpit = cockpit_of(game);
        if (!cockpit || !cockpit->journey_meeting())
            return tick > 0 ? ::testing::AssertionSuccess()
                            : ::testing::AssertionFailure() << "the tug is not in a meeting";
        if (auto ok = nothing_yet(game); !ok)
            return ok << " (after " << tick << " ticks in the meeting)";
        game.walk->run_ticks(1);
    }
    return ::testing::AssertionFailure() << "the meeting does not end";
}

/// The lines Harbour gives that the cockpit on top says over the next `ticks`.
std::set<std::string> said_over(play& game, int ticks = 1600) {
    std::set<std::string> lines;
    for (int tick = 0; tick < ticks; tick += 2) {
        if (const auto* const cockpit = cockpit_of(game); cockpit && of_harbour(cockpit->banner()))
            lines.insert(cockpit->banner());
        game.walk->run_ticks(2);
    }
    return lines;
}


/// One line of Harbour's the cockpit put up, as it came: the ticks it was first and last seen.
struct shown_line {
    std::string text;
    int first = 0, last = 0;
};

/// The lines of Harbour's the cockpit on top shows over the next `ticks`, in the order they come.
std::vector<shown_line> shown_in_order(play& game, int ticks = 1600) {
    std::vector<shown_line> lines;
    for (int tick = 0; tick < ticks; ++tick) {
        if (const auto* const cockpit = cockpit_of(game); cockpit && of_harbour(cockpit->banner())) {
            if (lines.empty() || lines.back().text != cockpit->banner())
                lines.push_back({cockpit->banner(), tick, tick});
            lines.back().last = tick;
        }
        game.walk->run_ticks(1);
    }
    return lines;
}

/// The tug has arrived at Harbour: it is whole, its buoys are six, a Gunner is aboard and the
/// cockpit there says all three.
::testing::AssertionResult harbour_did_all(play& game) {
    if (!at_harbour(game))
        return ::testing::AssertionFailure() << "the tug is not at Harbour";
    const auto lines = said_over(game);
    if (tug(game).hull != 100 || game.held("hail_buoy") != 6 || game.held("gun_mind") != 1)
        return ::testing::AssertionFailure()
               << "hull " << tug(game).hull << ", buoys " << game.held("hail_buoy") << ", Gunners "
               << game.held("gun_mind");
    const auto* const cockpit = cockpit_of(game);
    if (!cockpit || cockpit->ship_model().declared()->hull != 100)
        return ::testing::AssertionFailure() << "the cockpit's ship is not mended";
    std::string all;
    for (const auto& line : lines)
        all += "\n  " + line;
    if (lines.size() != 3 || !lines.contains(mended) || !lines.contains(filled))
        return ::testing::AssertionFailure() << "the cockpit says of Harbour:" << all;
    return ::testing::AssertionSuccess();
}

bool until_arrived(play& game) {
    for (int tick = 0; tick < 8000; ++tick) {
        const auto* const cockpit = cockpit_of(game);
        if (at_harbour(game) && cockpit && !cockpit->driving())
            return true;
        game.walk->run_ticks(1);
    }
    return false;
}

void with_alt(play& game, const char* name) {
    game.walk->feed(key("key:left_alt", true));
    game.walk->run_ticks(1);
    press(*game.walk, name);
    game.walk->feed(key("key:left_alt", false));
    game.walk->run_ticks(6);
}

::testing::AssertionResult name_it(play& game, const std::string& name) {
    if (game.walk->screen_name() != "file_dialog")
        return ::testing::AssertionFailure() << "no dialog; on top: " << game.walk->screen_name();
    for (const char c : name)
        press(*game.walk, ("key:" + std::string(1, c)).c_str());
    press(*game.walk, "key:return");
    game.walk->run_ticks(8);
    return ::testing::AssertionSuccess();
}

} // namespace

TEST(long_ebb_arrival, harbour_does_nothing_while_the_tug_is_in_the_drive) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_arrival_drive");
    ASSERT_TRUE(in_need(game));
    ASSERT_TRUE(set_off(game, harbour));
    game.walk->run_ticks(2);
    ASSERT_TRUE(nothing_in_the_drive(game));
    ASSERT_TRUE(until_arrived(game));
    EXPECT_TRUE(harbour_did_all(game));
}

TEST(long_ebb_arrival, a_hull_mended_at_harbour_is_said_first_and_then_the_buoys_each_for_a_while) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_arrival_in_turn");
    ASSERT_TRUE(in_need(game));
    ASSERT_TRUE(set_off(game, harbour));
    game.walk->run_ticks(2);
    ASSERT_TRUE(nothing_in_the_drive(game)); // (not a word of Harbour's while the tug is in it)
    ASSERT_TRUE(until_arrived(game));
    ASSERT_EQ(tug(game).hull, 100);
    const auto lines = shown_in_order(game);
    ASSERT_GE(lines.size(), 2u);
    EXPECT_EQ(lines[0].text, mended);
    EXPECT_EQ(lines[1].text, filled);
    // (A tick is a seventieth of a second: each line stays up for two seconds at the least.)
    for (std::size_t i = 0; i < 2; ++i)
        EXPECT_GE(lines[i].last - lines[i].first + 1, 140) << lines[i].text;
}

TEST(long_ebb_arrival, harbours_lines_are_not_kept_for_another_place) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_arrival_kept");
    ASSERT_TRUE(in_need(game));
    ASSERT_TRUE(set_off(game, harbour));
    ASSERT_TRUE(until_arrived(game));
    // The tug leaves again at once, before the console has said all it had to.
    tank(game) = 200;
    ASSERT_TRUE(game.fly_to(away));
    const auto later = said_over(game);
    EXPECT_FALSE(later.contains(mended));
    EXPECT_FALSE(later.contains(filled));
}

TEST(long_ebb_arrival, a_fleet_passed_on_the_way_leaves_the_mend_for_the_arrival) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_arrival_warned");
    ASSERT_TRUE(in_need(game));
    ASSERT_TRUE(set_off(game, harbour, 2)); // (the Vellid never engage)
    bool warned = false;
    for (int tick = 0; tick < 6000 && !warned; ++tick) {
        const auto* const cockpit = cockpit_of(game);
        ASSERT_NE(cockpit, nullptr) << game.walk->screen_name();
        warned = cockpit->journey_meeting();
        ASSERT_TRUE(nothing_yet(game));
        game.walk->run_ticks(1);
    }
    ASSERT_TRUE(warned) << "the klaxon sounds on the way";
    ASSERT_TRUE(nothing_in_the_meeting(game));
    ASSERT_TRUE(until_arrived(game));
    EXPECT_TRUE(harbour_did_all(game));
}

TEST(long_ebb_arrival, a_fight_on_the_way_leaves_the_tug_unmended_until_it_flies_on_and_arrives) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_arrival_fight");
    ASSERT_TRUE(in_need(game));
    game.vars()["species.3.standing"] = 20;
    ASSERT_TRUE(set_off(game, harbour, 3)); // (the Orrow, with a grievance, attack)
    games::screens::combat_screen* fight = nullptr;
    for (int tick = 0; tick < 8000 && !fight; ++tick) {
        auto* const cockpit = cockpit_of(game);
        ASSERT_NE(cockpit, nullptr) << game.walk->screen_name();
        if (!cockpit->passing() && cockpit->sim().status().phase == 2)
            fight = cockpit;
        else
            game.walk->run_ticks(1);
    }
    ASSERT_NE(fight, nullptr) << "the patrol attacks";
    auto& world = wide_world_of(*fight);
    for (int i = 2; i < world.count; ++i)
        if (world.bodies[static_cast<std::size_t>(i)].category == 5)
            world.remove(i);
    game.walk->run_ticks(240);
    ASSERT_TRUE(fight->won());
    EXPECT_FALSE(at_harbour(game));
    EXPECT_TRUE(said_over(game, 800).empty());
    EXPECT_EQ(game.held("gun_mind"), 0);
    EXPECT_LT(tug(game).hull, 100);

    // The drive is started again for Harbour, from where the fight left the tug.
    game.vars()["species.3.standing"] = 0;
    tug(game).hull = 40;
    auto view = game.view();
    const int buoy = game.item("hail_buoy");
    view.cargo().add(buoy, static_cast<int>(1 - view.cargo().count(buoy)));
    tank(game) = 200;
    ASSERT_TRUE(set_off(game, harbour));
    game.walk->run_ticks(2);
    ASSERT_TRUE(nothing_in_the_drive(game));
    ASSERT_TRUE(until_arrived(game));
    EXPECT_TRUE(harbour_did_all(game));
}

TEST(long_ebb_arrival, a_tank_that_runs_dry_on_the_way_gets_the_tug_nothing_of_harbour) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_arrival_dry");
    ASSERT_TRUE(in_need(game));
    ASSERT_TRUE(set_off(game, harbour, 2));
    for (int tick = 0; tick < 6000 && !(cockpit_of(game) && cockpit_of(game)->journey_meeting()); ++tick)
        game.walk->run_ticks(1);
    ASSERT_TRUE(cockpit_of(game) && cockpit_of(game)->journey_meeting());
    tank(game) = 0; // (the rest of the way cannot be paid)
    ASSERT_TRUE(nothing_in_the_meeting(game));
    EXPECT_FALSE(at_harbour(game));
    EXPECT_TRUE(said_over(game).empty());
    EXPECT_TRUE(nothing_yet(game));
}

TEST(long_ebb_arrival, a_save_and_a_load_on_the_way_neither_mend_the_tug_nor_lose_the_mend) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_arrival_saved_on_the_way");
    ASSERT_TRUE(in_need(game));
    ASSERT_TRUE(set_off(game, harbour, 2));
    for (int tick = 0; tick < 6000 && !(cockpit_of(game) && cockpit_of(game)->journey_meeting()); ++tick)
        game.walk->run_ticks(1);
    ASSERT_TRUE(cockpit_of(game) && cockpit_of(game)->journey_meeting());
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "homeward"));
    game.walk->run_ticks(30);
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "homeward"));
    game.walk->run_ticks(2);
    ASSERT_TRUE(cockpit_of(game) && cockpit_of(game)->journey_meeting()) << game.walk->screen_name();
    ASSERT_TRUE(nothing_yet(game));
    ASSERT_TRUE(nothing_in_the_meeting(game));
    ASSERT_TRUE(until_arrived(game));
    EXPECT_TRUE(harbour_did_all(game));
}

TEST(long_ebb_arrival, a_save_at_harbour_before_every_line_is_said_keeps_the_rest) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_arrival_saved_there");
    ASSERT_TRUE(in_need(game));
    ASSERT_TRUE(set_off(game, harbour));
    ASSERT_TRUE(until_arrived(game));
    for (int tick = 0; tick < 600 && !game.at_rest(); ++tick)
        game.walk->run_ticks(1);
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "home"));
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "home"));
    game.walk->run_ticks(2);
    EXPECT_EQ(tug(game).hull, 100);
    // (The hull line is the first of Harbour's, said as the tug came out of the drive: what is left
    // for the loaded game is the buoys line, and it is said.)
    const auto rest = said_over(game);
    EXPECT_TRUE(rest.contains(filled));
    EXPECT_FALSE(rest.contains(mended)) << "a line said is not said again";
}
