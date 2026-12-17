// The Long Ebb's own 3D scenes (scripts/scenes.lua, scenes/3d) in a game played through its real
// screens: the ark at Harbour before the Warden's first talk; the first departure from Harbour
// before the drive's rush; the first sight of a system as the tug comes out of the drive there,
// once a system; home to Harbour with a loan aboard, once a loan. (The ark leaving the Shoal before
// the Fair wind and the Cast off endings is seen in long_ebb_story_test.cpp and
// long_ebb_timing_test.cpp.) Each ends by itself, and what it came before comes then.
#include "formats/modern/png.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/screens.h"
#include "games/common/trade/trade_components.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

constexpr int harbour = 0, lectern = 2, anvil = 3;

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
/// and lets no fleet be met on a journey (a first sight waits for an arrival with no meeting).
struct scenes_game {
    std::filesystem::path root;
    play game;
    explicit scenes_game(const char* name)
        : root(test_files::temp_root() / (std::string("starspeed_long_ebb_scenes_") + name)),
          game((std::string("starspeed_long_ebb_scenes_saves_") + name).c_str()) {
        game.run.more_mods.push_back(script_mod(root, R"(
            local ss = starspeed
            ss.on("before_encounter", function(e) e.cancelled = true end)
            ss.on("scene3d_started", function(e) ss.vars.add("started_" .. e.name, 1) end)
        )"));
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
    /// Runs until `done` (at most `ticks`): whether it came.
    template <class Done> bool until(int ticks, Done done) {
        for (int tick = 0; tick < ticks && !done(); ++tick)
            if (!game.walk->run_ticks(1))
                return false;
        return done();
    }
};

} // namespace

TEST(long_ebb_scenes, a_new_game_shows_the_ark_at_harbour_and_then_the_wardens_talk) {
    SKIP_WITHOUT_LARGE_FILES();
    scenes_game s("new_game");
    ASSERT_TRUE(s.game.run.start());
    s.game.walk = std::make_unique<games::headless_run>(*s.game.run.session);
    ASSERT_TRUE(through_the_title(*s.game.walk));
    ASSERT_TRUE(press(*s.game.walk, "key:return"));
    ASSERT_EQ(s.top(), "scene3d.ark_at_harbour");
    EXPECT_FALSE(s.on_stack("talk")) << "the Warden's talk waits for the scene";
    ASSERT_TRUE(s.game.walk->run_ticks(250));
    keep(s.game, "scenes_new_game_ark_at_harbour");
    const long watched = 250 + watch_scenes(*s.game.walk);
    EXPECT_GT(watched, 70 * 15) << "about seventeen seconds";
    EXPECT_LT(watched, 70 * 20);
    EXPECT_EQ(s.top(), "talk");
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
