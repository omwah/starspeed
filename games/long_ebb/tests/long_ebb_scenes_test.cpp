// The Long Ebb's own 3D scenes (scripts/scenes.lua, scenes/3d) in a game played through its real
// screens: the ark at Harbour before a new game's
// bridge; the first departure from Harbour
// before the drive's rush; the first sight of a system as the tug comes out of the drive there,
// once a system; home to Harbour with a loan aboard, once a loan. (The ark leaving the Shoal before
// the Fair wind and the Cast off endings is seen in long_ebb_story_test.cpp and
// long_ebb_timing_test.cpp.) Each ends by itself, and what it came before comes then. A first sight
// shows the cockpit as the game will (in the rush, or standing where it takes the coming out's
// place); a fleet met on the way, kept with the game, holds it back; and a game saved before the
// scenes were made is marked, as it loads, with what it has done already.
#include "formats/modern/png.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/screens.h"
#include "games/common/trade/trade_components.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/scene3d/scene3d_screen.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

constexpr int harbour = 0, vellid = 2, lectern = 2, anvil = 3, lowwater = 6;

/// Writes the picture on top to the folder LONG_EBB_SHOTS names, as `<name>.png` (nothing without it).
void keep(play& game, const std::string& name) {
    const char* const folder = std::getenv("LONG_EBB_SHOTS");
    if (!folder)
        return;
    const auto png = formats::encode_png(game.walk->picture());
    if (!png)
        return;
    std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
    out.write(reinterpret_cast<const char*>(png->data()),
              static_cast<std::streamsize>(png->size()));
}

/// The game with a listener that counts each scene as it begins (`mod.listener.started_<name>`)
/// and, where `quiet`, lets no fleet be met on a journey (a first sight waits for an arrival with
/// no meeting).
struct scenes_game {
    std::filesystem::path root;
    play game;
    explicit scenes_game(const char* name, bool quiet = true)
        : root(test_files::temp_root() / (std::string("starspeed_long_ebb_scenes_") + name)),
          game((std::string("starspeed_long_ebb_scenes_saves_") + name).c_str()) {
        game.run.more_mods.push_back(script_mod(
            root, std::string(R"(
            local ss = starspeed
            ss.on("scene3d_started", function(e) ss.vars.add("started_" .. e.name, 1) end)
        )") + (quiet ? R"(ss.on("before_encounter", function(e) e.cancelled = true end))" : "")));
    }
    ~scenes_game() { std::filesystem::remove_all(root); }
    std::int64_t started(const std::string& scene) {
        return game.var("mod.listener.started_" + scene);
    }
    std::string top() { return game.walk->screen_name(); }
    bool on_stack(const std::string& name) {
        const auto names = game.run.session->screens().names();
        return std::ranges::find(names, name) != names.end();
    }
    games::screens::combat_screen* cockpit() {
        return dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    }
    /// Sets out from the chart on top for the system at `index`.
    ::testing::AssertionResult set_out(int index) {
        auto* const map =
            dynamic_cast<games::screens::starmap_screen*>(game.run.session->screens().top());
        if (!map)
            return ::testing::AssertionFailure() << "the chart is not on top: " << top();
        if (!map->select(game.system(index)))
            return ::testing::AssertionFailure() << "the chart has no system " << index;
        if (!press(*game.walk, "key:return"))
            return ::testing::AssertionFailure() << "the run stopped";
        return ::testing::AssertionSuccess();
    }
    /// The readings of the cockpit the scene on top shows, once it shows one (at most `ticks`):
    /// none if it shows none.
    std::optional<games::scene3d::cockpit_readings> cockpit_readings(int ticks) {
        for (int tick = 0; tick < ticks; ++tick) {
            auto* const scene =
                dynamic_cast<games::scene3d::screen*>(game.run.session->screens().top());
            if (!scene)
                return std::nullopt;
            const int seat = scene->scene().viewing_cockpit();
            if (seat >= 0 && scene->scene().readings(seat))
                return *scene->scene().readings(seat);
            if (!game.walk->run_ticks(1))
                return std::nullopt;
        }
        return std::nullopt;
    }
    /// Runs until `done` (at most `ticks`): whether it came.
    template <class Done> bool until(int ticks, Done done) {
        for (int tick = 0; tick < ticks && !done(); ++tick)
            if (!game.walk->run_ticks(1))
                return false;
        return done();
    }
};

} // namespace

TEST(long_ebb_scenes, a_new_game_shows_the_ark_at_harbour_and_then_her_bridge) {
    SKIP_WITHOUT_LARGE_FILES();
    scenes_game s("new_game");
    ASSERT_TRUE(s.game.run.start());
    s.game.walk = std::make_unique<games::headless_run>(*s.game.run.session);
    ASSERT_TRUE(through_the_title(*s.game.walk));
    ASSERT_TRUE(past_the_menu(*s.game.walk));
    ASSERT_EQ(s.top(), "scene3d.ark_at_harbour");
    EXPECT_FALSE(s.on_stack("room.bridge")) << "the bridge waits for the scene";
    ASSERT_TRUE(s.game.walk->run_ticks(250));
    keep(s.game, "scenes_new_game_ark_at_harbour");
    const long watched = 250 + watch_scenes(*s.game.walk);
    EXPECT_GT(watched, 70 * 15) << "about seventeen seconds";
    EXPECT_LT(watched, 70 * 20);
    EXPECT_EQ(s.top(), "room.bridge");
    EXPECT_TRUE(s.on_stack("cockpit")) << "the docked tug's cockpit is under the bridge";
    EXPECT_EQ(s.game.var("scene3d.ark_at_harbour.seen"), 1);
    EXPECT_EQ(s.started("ark_at_harbour"), 1);
}

TEST(long_ebb_scenes, the_first_departure_plays_once_and_each_systems_first_sight_once) {
    SKIP_WITHOUT_LARGE_FILES();
    scenes_game s("journeys");
    ASSERT_TRUE(s.game.begin());
    // Out from Harbour the first time: the scene, then the rush.
    ASSERT_TRUE(s.set_out(lectern));
    ASSERT_EQ(s.top(), "scene3d.first_departure");
    ASSERT_TRUE(s.game.walk->run_ticks(150));
    keep(s.game, "scenes_first_departure");
    const long departure = 150 + watch_scenes(*s.game.walk);
    EXPECT_GT(departure, 70 * 8);
    EXPECT_LT(departure, 70 * 11);
    ASSERT_NE(s.cockpit(), nullptr) << s.top();
    EXPECT_TRUE(s.cockpit()->driving()) << "the rush comes as the scene ends";
    // Out of the drive at Lectern: its first sight, then the cockpit, the tug coming out after it
    // (Vellid ships are there: it is no cockpit where no fight may come).
    ASSERT_TRUE(s.until(20000, [&] { return s.top().starts_with("scene3d."); }));
    EXPECT_EQ(s.top(), "scene3d.first_sight");
    EXPECT_EQ(s.game.var("mod.long-ebb.sighted_2"), 1);
    ASSERT_TRUE(s.game.walk->run_ticks(300));
    keep(s.game, "scenes_first_sight_lectern");
    // Its wheelhouse is still in the rush, as the drive's cockpit shows it: the slider at its top
    // and no throttle's tick.
    const auto rush = s.cockpit_readings(200);
    ASSERT_TRUE(rush.has_value());
    EXPECT_GE(rush->speed, 166);
    EXPECT_FALSE(rush->throttle.has_value());
    EXPECT_GT(300 + watch_scenes(*s.game.walk), 70 * 5);
    ASSERT_NE(s.cockpit(), nullptr) << s.top();
    EXPECT_TRUE(s.cockpit()->coming_in());
    ASSERT_TRUE(s.until(3000, [&] { return s.game.at_rest(); }));
    keep(s.game, "scenes_first_sight_lectern_then_the_cockpit");
    // Home and out again, and back to Lectern: neither is played again.
    ASSERT_TRUE(s.game.fly_to(harbour));
    ASSERT_TRUE(s.game.fly_to(lectern));
    EXPECT_EQ(s.started("first_departure"), 1);
    EXPECT_EQ(s.started("first_sight"), 1);
    EXPECT_EQ(s.started("home_with_loan"), 0) << "nothing lent was aboard";
    // A system not yet seen has its own.
    ASSERT_TRUE(s.game.fly_to(anvil));
    EXPECT_EQ(s.started("first_sight"), 2);
    EXPECT_EQ(s.game.var("mod.long-ebb.sighted_3"), 1);
}

TEST(long_ebb_scenes, home_with_a_loan_plays_once_for_each_loan_brought_home) {
    SKIP_WITHOUT_LARGE_FILES();
    scenes_game s("loans");
    ASSERT_TRUE(s.game.begin());
    ASSERT_TRUE(s.game.fly_to(lectern));
    const auto lend = [&](const char* id) { s.game.view().cargo().add(s.game.item(id), 1); };
    // (The tank is filled at each coming home, as the Warden fills it for the asking.)
    const auto fill = [&] {
        s.game.run.game->world().get<games::trade::ship_cargo>(s.game.player()).fuel = 360;
    };
    lend("tide_chart");
    // Home with the chart: the scene, then the arrival.
    ASSERT_TRUE(s.game.fly_to(harbour));
    EXPECT_EQ(s.started("home_with_loan"), 1);
    EXPECT_EQ(s.game.var("mod.long-ebb.home_with_tide_chart"), 1);
    EXPECT_FALSE(s.top().starts_with("scene3d.")) << s.top();
    // Out and home again with the same chart: not again.
    fill();
    ASSERT_TRUE(s.game.fly_to(lectern));
    ASSERT_TRUE(s.game.fly_to(harbour));
    EXPECT_EQ(s.started("home_with_loan"), 1);
    // A keel weld besides: once more.
    lend("keel_weld");
    fill();
    ASSERT_TRUE(s.game.fly_to(lectern));
    ASSERT_TRUE(s.game.fly_to(harbour));
    EXPECT_EQ(s.started("home_with_loan"), 2);
    EXPECT_EQ(s.game.var("mod.long-ebb.home_with_keel_weld"), 1);
    EXPECT_EQ(s.game.var("mod.long-ebb.home_with_wake_line"), 0);
}

TEST(long_ebb_scenes, the_ark_shows_each_loan_brought_home_and_no_loan_that_is_gone) {
    SKIP_WITHOUT_LARGE_FILES();
    scenes_game s("ark_look");
    ASSERT_TRUE(s.game.begin());
    const auto look = [&] { return s.game.var("mod.long-ebb.ark_look"); };
    const auto& content = s.game.run.game->content_of_game();
    const auto ark = [&] {
        return games::supply::stand_in_for(content.stood_in().models, "ark", &s.game.vars());
    };
    const auto bridge = [&] {
        return games::supply::stand_in_for(content.stood_in().terrains, "bridge", &s.game.vars());
    };
    const auto room = [&] {
        return games::supply::stand_in_for(content.stood_in().pictures, "bridge_room",
                                           &s.game.vars());
    };
    const auto lend = [&](const char* id) { s.game.view().cargo().add(s.game.item(id), 1); };
    const auto home = [&] {
        s.game.run.game->world().get<games::trade::ship_cargo>(s.game.player()).fuel = 360;
        return s.game.fly_to(lectern) && s.game.fly_to(harbour) && s.game.fly_to(lectern);
    };
    EXPECT_EQ(ark(), "ark");
    EXPECT_EQ(bridge(), "bridge");
    // The keel weld first: nothing of it shows until it has been brought home.
    ASSERT_TRUE(s.game.fly_to(lectern));
    lend("keel_weld");
    ASSERT_TRUE(s.game.walk->run_ticks(2));
    EXPECT_EQ(look(), 0);
    ASSERT_TRUE(home());
    EXPECT_EQ(look(), 2);
    EXPECT_EQ(ark(), "ark_weld");
    EXPECT_EQ(bridge(), "bridge");
    lend("tide_chart");
    ASSERT_TRUE(home());
    EXPECT_EQ(look(), 3);
    EXPECT_EQ(ark(), "ark_chart_weld");
    EXPECT_EQ(bridge(), "bridge_planet");
    EXPECT_EQ(room(), "bridge_room_planet");
    lend("wake_line");
    ASSERT_TRUE(home());
    EXPECT_EQ(look(), 7);
    EXPECT_EQ(ark(), "ark_chart_weld_line");
    ASSERT_TRUE(s.game.fly_to(harbour));
    keep(s.game, "scenes_all_loans_home_harbour");
    ASSERT_NE(s.game.talk_with(5), nullptr);
    keep(s.game, "scenes_all_loans_home_talk");
    // The tide chart gone (the Sesh buy it): the ark is as she was without it.
    s.game.view().cargo().add(s.game.item("tide_chart"), -1);
    ASSERT_TRUE(s.game.walk->run_ticks(2));
    EXPECT_EQ(look(), 6);
    EXPECT_EQ(bridge(), "bridge");
}

TEST(long_ebb_scenes, a_first_sight_in_place_of_the_tug_coming_out_ends_with_it_standing) {
    SKIP_WITHOUT_LARGE_FILES();
    scenes_game s("replaced");
    ASSERT_TRUE(s.game.begin());
    // Lowwater, no one's: no fight may come there, so the scene stands in for the coming out.
    ASSERT_TRUE(s.set_out(lowwater));
    ASSERT_TRUE(skip_scenes(*s.game.walk));
    ASSERT_TRUE(s.until(40000, [&] { return s.top().starts_with("scene3d."); }));
    EXPECT_EQ(s.top(), "scene3d.first_sight");
    const auto standing = s.cockpit_readings(1000);
    ASSERT_TRUE(standing.has_value());
    EXPECT_EQ(standing->speed, 0);
    EXPECT_EQ(standing->throttle, 0);
    ASSERT_GE(watch_scenes(*s.game.walk), 0);
    ASSERT_NE(s.cockpit(), nullptr) << s.top();
    EXPECT_FALSE(s.cockpit()->coming_in());
    EXPECT_TRUE(s.game.at_rest());
}

TEST(long_ebb_scenes, a_fleet_met_on_the_way_is_kept_with_the_game_and_holds_the_first_sight_back) {
    SKIP_WITHOUT_LARGE_FILES();
    {
        // A meeting on the way marks the journey, in a variable of the game.
        scenes_game s("met", false);
        ASSERT_TRUE(s.game.begin());
        games::common::campaign_view_adapter(*s.game.run.game).meet_by_force(vellid);
        ASSERT_TRUE(s.set_out(lectern));
        ASSERT_TRUE(skip_scenes(*s.game.walk));
        ASSERT_TRUE(s.until(20000, [&] { return s.game.var("mod.long-ebb.met_on_the_way") == 1; }));
    }
    scenes_game s("met_loaded");
    ASSERT_TRUE(s.game.begin());
    const auto at = [&](int index) {
        return s.game.run.game->world().get<games::location>(s.game.player()).system ==
               s.game.system(index);
    };
    // A mark left from an earlier journey is cleared as the next sets out.
    s.game.vars()["mod.long-ebb.met_on_the_way"] = 1;
    ASSERT_TRUE(s.set_out(lectern));
    ASSERT_TRUE(skip_scenes(*s.game.walk));
    ASSERT_TRUE(s.until(20000, [&] { return at(lectern); }));
    ASSERT_TRUE(s.until(3000, [&] { return s.game.at_rest(); }));
    EXPECT_EQ(s.started("first_sight"), 1);
    // As a game loaded in the middle of a meeting has it (the scripts keep nothing of their own
    // through a load): the arrival is no first sight.
    ASSERT_TRUE(s.game.fly_to(harbour));
    s.game.run.game->world().get<games::trade::ship_cargo>(s.game.player()).fuel = 360;
    auto chart = s.game.run.game->make_named("chart", {});
    s.game.run.session->screens().push(std::move(chart));
    ASSERT_TRUE(s.game.walk->run_ticks(2));
    ASSERT_TRUE(s.set_out(anvil));
    s.game.vars()["mod.long-ebb.met_on_the_way"] = 1;
    ASSERT_TRUE(s.until(20000, [&] { return at(anvil); }));
    ASSERT_TRUE(s.until(3000, [&] { return s.game.at_rest(); }));
    EXPECT_EQ(s.started("first_sight"), 1);
    EXPECT_EQ(s.game.var("mod.long-ebb.sighted_3"), 0);
}

TEST(long_ebb_scenes, a_game_saved_before_the_scenes_marks_what_it_has_done_as_it_loads) {
    SKIP_WITHOUT_LARGE_FILES();
    scenes_game s("older");
    ASSERT_TRUE(s.game.begin());
    EXPECT_EQ(s.game.var("mod.long-ebb.scenes_marked"), 1) << "a new game has its marks";
    ASSERT_TRUE(s.game.fly_to(lectern));
    s.game.view().cargo().add(s.game.item("tide_chart"), 1);
    s.game.view().cargo().add(s.game.item("keel_weld"), 1);
    ASSERT_TRUE(s.game.fly_to(harbour));
    // The game as one saved before the scenes were made: none of their marks.
    auto& vars = s.game.vars();
    for (auto it = vars.begin(); it != vars.end();)
        if (it->first.starts_with("scene3d.") || it->first.starts_with("mod.long-ebb.sighted_") ||
            it->first.starts_with("mod.long-ebb.home_with_") ||
            it->first == "mod.long-ebb.scenes_marked" || it->first.starts_with("mod.long-ebb.ark_"))
            it = vars.erase(it);
        else
            ++it;
    const auto file = s.game.run.game->save_file_named("before_scenes");
    ASSERT_TRUE(s.game.run.game->save_to(file));
    auto loaded = s.game.run.game->load_from(file);
    ASSERT_TRUE(loaded) << loaded.error().message;
    auto& stack = s.game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(*loaded));
    ASSERT_TRUE(s.game.walk->run_ticks(2));
    std::filesystem::remove(file);
    // What it had done is marked; what it had not, not.
    EXPECT_EQ(s.game.var("mod.long-ebb.scenes_marked"), 1);
    EXPECT_EQ(s.game.var("scene3d.ark_at_harbour.seen"), 1);
    EXPECT_EQ(s.game.var("scene3d.first_departure.seen"), 1);
    EXPECT_EQ(s.game.var("mod.long-ebb.sighted_2"), 1);
    EXPECT_EQ(s.game.var("mod.long-ebb.sighted_3"), 0);
    EXPECT_EQ(s.game.var("mod.long-ebb.home_with_tide_chart"), 1);
    EXPECT_EQ(s.game.var("mod.long-ebb.home_with_keel_weld"), 1);
    EXPECT_EQ(s.game.var("mod.long-ebb.home_with_wake_line"), 0);
    EXPECT_EQ(s.game.var("mod.long-ebb.ark_look"), 3) << "the two loans aboard are home";
    // So out to Lectern again plays nothing; a system not yet seen plays its first sight.
    const auto started = s.started("first_departure") + s.started("first_sight");
    s.game.run.game->world().get<games::trade::ship_cargo>(s.game.player()).fuel = 360;
    ASSERT_TRUE(s.game.fly_to(lectern));
    EXPECT_EQ(s.started("first_departure") + s.started("first_sight"), started);
    ASSERT_TRUE(s.game.fly_to(anvil));
    EXPECT_EQ(s.started("first_sight"), 2);
}
