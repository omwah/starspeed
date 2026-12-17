// 3D scenes placed at the game's moments in the Long Ebb as the launcher runs it: `before` holds back
// the screen the moment leads to until the scene has ended, `after` makes the scene that screen's
// first page, and `instead` puts the scene in place of the moment's own part (the tug coming out of
// the drive), and is refused at a moment with none; a scene placed once a game is played once; a
// talk plays a scene over itself, or after its end. The scene is the one of
// tests/fixtures/scene3d/moments (a mod, not the Long Ebb's own content).
#include "games/common/campaign/game_internal.h"
#include "games/common/script/lua_mod_loader.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <filesystem>
#include <gtest/gtest.h>
#include <string>
#include <vector>

#ifndef STARSPEED_SOURCE_DIR
#define STARSPEED_SOURCE_DIR "."
#endif

namespace long_ebb_tests {
namespace {

/// The moments' mod, as the launcher finds it in tests/fixtures/scene3d.
ext::found_mod moments_mod() {
    ext::found_mod mod;
    mod.manifest.id = "scene3d-moments";
    mod.manifest.kind = ext::mod_kind::lua;
    mod.manifest.api = 1;
    mod.manifest.experimental = true;
    mod.dir = std::filesystem::path(STARSPEED_SOURCE_DIR) / "tests/fixtures/scene3d/moments";
    return mod;
}

/// No fleet is met on a journey.
constexpr const char* no_meetings = R"(
    starspeed.on("before_encounter", function(e) e.cancelled = true end)
)";

enum class place { before = 1, after = 2, instead = 3 };

struct moments_game {
    std::filesystem::path root;
    play game;
    explicit moments_game(const char* name, const char* more = no_meetings)
        : root(test_files::temp_root() / (std::string("starspeed_scene3d_moments_") + name)),
          game((std::string("starspeed_scene3d_moments_saves_") + name).c_str()) {
        game.run.more_mods.push_back(moments_mod());
        game.run.more_mods.push_back(script_mod(root, more));
    }
    ~moments_game() { std::filesystem::remove_all(root); }
    std::int64_t var(const std::string& name) {
        return game.var("mod.scene3d-moments." + name);
    }
    void place_at(const char* moment, place where) {
        game.vars()[std::string("mod.scene3d-moments.") + moment] = static_cast<int>(where);
    }
    std::string top() { return game.walk->screen_name(); }
    games::ui::screen* under_top() {
        const auto& screens = game.run.session->screens();
        return screens.size() < 2 ? nullptr : screens.at(screens.size() - 2);
    }
    games::screens::combat_screen* cockpit_under_top() {
        return dynamic_cast<games::screens::combat_screen*>(under_top());
    }
    starspeed::script::lua_mod* mod(const char* id) {
        auto* const loader =
            dynamic_cast<games::script::lua_mod_loader*>(game.run.host->mod_states().get());
        return loader ? loader->mod(id) : nullptr;
    }
    /// Sets out from the chart for the system at `index`: the drive is started.
    ::testing::AssertionResult set_out(int index) {
        auto* const map =
            dynamic_cast<games::screens::starmap_screen*>(game.run.session->screens().top());
        if (!map)
            return ::testing::AssertionFailure() << "the chart is not on top: " << top();
        if (!map->select(game.system(index)))
            return ::testing::AssertionFailure() << "the chart does not have system " << index;
        game.walk->feed(key("key:return", true));
        game.walk->feed(key("key:return", false));
        return game.walk->run_ticks(1) ? ::testing::AssertionSuccess()
                                       : ::testing::AssertionFailure() << "the run stopped";
    }
    /// Runs a tick at a time until `done` (at most `ticks`): whether it came.
    template <class Done> bool until(int ticks, Done done) {
        for (int run = 0; run < ticks; ++run) {
            if (done())
                return true;
            if (!game.walk->tick())
                return false;
        }
        return done();
    }
    bool any_driving() {
        const auto& screens = game.run.session->screens();
        for (std::size_t i = 0; i < screens.size(); ++i)
            if (const auto* c = dynamic_cast<const games::screens::combat_screen*>(screens.at(i));
                c && c->driving())
                return true;
        return false;
    }
    bool on_stack(const std::string& name) {
        const auto names = game.run.session->screens().names();
        return std::ranges::find(names, name) != names.end();
    }
};

} // namespace

TEST(long_ebb_scene3d_moments, before_the_drives_exit_the_scene_plays_then_the_tug_comes_out) {
    SKIP_WITHOUT_LARGE_FILES();
    moments_game s("exit_before");
    ASSERT_TRUE(s.game.begin());
    s.place_at("drive_exit", place::before);
    ASSERT_TRUE(s.set_out(1)); // (Margin, from Harbour)
    ASSERT_TRUE(s.until(20000, [&] { return s.top() == "scene3d.moment"; }));
    EXPECT_EQ(s.var("asked"), 1);
    // The cockpit it comes out into is under it, its coming out not yet begun.
    auto* const cockpit = s.cockpit_under_top();
    ASSERT_NE(cockpit, nullptr);
    EXPECT_TRUE(cockpit->coming_in());
    const int frames = cockpit->frames();
    s.game.walk->run_ticks(40);
    EXPECT_EQ(s.top(), "scene3d.moment");
    EXPECT_EQ(cockpit->frames(), frames) << "the cockpit waits under the scene";
    ASSERT_TRUE(s.until(200, [&] { return s.top() == "cockpit"; }));
    EXPECT_EQ(s.var("played"), 1);
    EXPECT_EQ(s.var("played_drive_exit"), 1);
    EXPECT_TRUE(cockpit->coming_in()) << "the tug comes out after the scene";
    EXPECT_TRUE(s.until(2000, [&] { return s.game.at_rest(); }));
}

TEST(long_ebb_scene3d_moments, instead_of_the_drives_exit_the_tug_stands_in_the_cockpit_at_once) {
    SKIP_WITHOUT_LARGE_FILES();
    moments_game s("exit_instead");
    ASSERT_TRUE(s.game.begin());
    s.place_at("drive_exit", place::instead);
    ASSERT_TRUE(s.set_out(1));
    ASSERT_TRUE(s.until(20000, [&] { return s.top() == "scene3d.moment"; }));
    auto* const cockpit = s.cockpit_under_top();
    ASSERT_NE(cockpit, nullptr);
    EXPECT_FALSE(cockpit->coming_in());
    ASSERT_TRUE(s.until(200, [&] { return s.top() == "cockpit"; }));
    EXPECT_EQ(s.var("played_drive_exit"), 1);
    // As at the end of its way in: the tug stands, the throttle at nothing.
    EXPECT_TRUE(s.game.at_rest());
    EXPECT_EQ(cockpit->sim().at(0).speed, 0);
    s.game.walk->run_ticks(30);
    EXPECT_EQ(cockpit->sim().at(0).speed, 0);
}

TEST(long_ebb_scene3d_moments, before_a_departure_the_rush_is_held_back_and_after_it_is_under) {
    SKIP_WITHOUT_LARGE_FILES();
    {
        moments_game s("departed_before");
        ASSERT_TRUE(s.game.begin());
        s.place_at("departed", place::before);
        ASSERT_TRUE(s.set_out(1));
        ASSERT_EQ(s.top(), "scene3d.moment") << "played at the end of the tick the tug set out in";
        EXPECT_FALSE(s.any_driving()) << "the rush is held back";
        ASSERT_TRUE(s.until(200, [&] { return s.top() != "scene3d.moment"; }));
        EXPECT_TRUE(s.any_driving()) << "the rush comes as the scene ends";
        EXPECT_EQ(s.var("played_departed"), 1);
    }
    {
        moments_game s("departed_after");
        ASSERT_TRUE(s.game.begin());
        s.place_at("departed", place::after);
        ASSERT_TRUE(s.set_out(1));
        ASSERT_EQ(s.top(), "scene3d.moment");
        ASSERT_NE(s.cockpit_under_top(), nullptr);
        EXPECT_TRUE(s.cockpit_under_top()->driving()) << "the scene is the rush's first page";
        ASSERT_TRUE(s.until(200, [&] { return s.top() != "scene3d.moment"; }));
        EXPECT_TRUE(s.any_driving());
    }
}

TEST(long_ebb_scene3d_moments, instead_at_a_moment_with_nothing_to_replace_is_an_error) {
    SKIP_WITHOUT_LARGE_FILES();
    moments_game s("instead_refused");
    ASSERT_TRUE(s.game.begin());
    s.place_at("departed", place::instead);
    ASSERT_TRUE(s.set_out(1));
    EXPECT_FALSE(s.on_stack("scene3d.moment"));
    EXPECT_EQ(s.var("asked"), 0);
    auto* const mod = s.mod("scene3d-moments");
    ASSERT_NE(mod, nullptr);
    EXPECT_FALSE(mod->active()) << "an error in a handler switches its mod off";
    // The journey goes on as it would.
    EXPECT_TRUE(s.until(20000, [&] { return s.game.at_rest(); }));
}

TEST(long_ebb_scene3d_moments, a_scene_placed_once_a_game_is_played_once) {
    SKIP_WITHOUT_LARGE_FILES();
    moments_game s("once");
    ASSERT_TRUE(s.game.begin());
    s.place_at("drive_exit", place::after);
    s.game.vars()["mod.scene3d-moments.once"] = 1;
    ASSERT_TRUE(s.game.fly_to(1));
    ASSERT_TRUE(s.until(2000, [&] { return s.game.at_rest(); }));
    EXPECT_EQ(s.var("played"), 1);
    EXPECT_EQ(s.game.var("scene3d.moment.seen"), 1);
    ASSERT_TRUE(s.game.fly_to(0));
    ASSERT_TRUE(s.until(2000, [&] { return s.game.at_rest(); }));
    EXPECT_EQ(s.var("asked"), 1) << "not asked for again";
    EXPECT_EQ(s.var("played"), 1);
}

TEST(long_ebb_scene3d_moments, before_the_game_starts_the_first_talk_is_held_back) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const char* where : {"before", "after"}) {
        SCOPED_TRACE(where);
        moments_game s((std::string("started_") + where).c_str(),
                       (std::string(R"(
            starspeed.on("game_started", function()
                starspeed.play_scene3d("moment", nil, { place = ")") +
                        where + R"(" })
            end))")
                           .c_str());
        ASSERT_TRUE(s.game.run.start());
        s.game.walk = std::make_unique<games::headless_run>(*s.game.run.session);
        ASSERT_TRUE(through_the_title(*s.game.walk));
        ASSERT_TRUE(press(*s.game.walk, "key:return"));
        ASSERT_EQ(s.top(), "scene3d.moment");
        EXPECT_EQ(s.on_stack("talk"), std::string(where) == "after");
        ASSERT_TRUE(s.until(200, [&] { return s.top() != "scene3d.moment"; }));
        EXPECT_EQ(s.top(), "talk") << "the Warden's talk comes as the scene ends";
    }
}

TEST(long_ebb_scene3d_moments, a_talk_plays_a_scene_over_itself_or_after_its_end) {
    SKIP_WITHOUT_LARGE_FILES();
    moments_game s("talk");
    ASSERT_TRUE(s.game.run.start());
    s.game.walk = std::make_unique<games::headless_run>(*s.game.run.session);
    ASSERT_TRUE(through_the_title(*s.game.walk));
    ASSERT_TRUE(press(*s.game.walk, "key:return"));
    ASSERT_EQ(s.top(), "talk");
    // What the talk's actions `scene3d:moment` and `scene3d_after:moment` hand over to.
    games::hooks::talk_result over{true, "scene3d", {}};
    over.follow_args.texts["name"] = "moment";
    auto after = over;
    after.follow_up = "scene3d_after";
    // Over the talk: the screen it hands over to is the scene's (the talk pushes it, and goes on at
    // the state it was at).
    auto scene = s.game.run.game->follow_up_screen(5, over);
    ASSERT_NE(scene, nullptr);
    EXPECT_EQ(scene->name(), "scene3d.moment");
    const auto state = s.game.state();
    s.game.run.session->screens().push(std::move(scene));
    ASSERT_TRUE(s.until(200, [&] { return s.top() == "talk"; }));
    EXPECT_EQ(s.game.state(), state);
    EXPECT_EQ(s.var("played"), 1);
    // After it: kept for the talk's end, which comes to the scene, then to what the flow opens.
    EXPECT_EQ(s.game.run.game->follow_up_screen(5, after), nullptr);
    ASSERT_TRUE(leave_the_talk(*s.game.walk, *s.game.run.session));
    EXPECT_EQ(s.top(), "scene3d.moment");
    ASSERT_TRUE(s.until(200, [&] { return s.top() != "scene3d.moment"; }));
    EXPECT_EQ(s.top(), "cockpit");
    EXPECT_EQ(s.var("played"), 2);
}

TEST(long_ebb_scene3d_moments, an_arrival_movie_skipped_gives_way_to_what_follows_it) {
    // (The Long Ebb has no arrival movie: a screen in its place, wrapped as the arrival wraps the
    // docking movie, with what follows it.)
    struct shown final : games::ui::screen {
        explicit shown(int& u, int& d) : updates(u), draws(d) {}
        std::string_view name() const override { return "movie"; }
        games::ui::screen_action update(games::ui::screen_context&) override {
            ++updates;
            return games::ui::screen_action::none();
        }
        void draw(games::ui::screen_context&) override { ++draws; }
        int& updates;
        int& draws;
    };
    int updates = 0, draws = 0, followed = 0;
    games::session session(content::font{}, games::ui::default_bindings());
    session.screens().push(std::make_unique<shown>(updates, draws));
    auto arrival = std::make_unique<games::common::then_screen>(
        std::make_unique<shown>(updates, draws), [&]() -> std::unique_ptr<games::ui::screen> {
            ++followed;
            return std::make_unique<shown>(updates, draws);
        });
    arrival->skip_first();
    session.screens().push(std::move(arrival));
    session.draw();
    EXPECT_EQ(draws, 0) << "nothing of the movie is drawn";
    session.tick();
    EXPECT_EQ(followed, 1);
    EXPECT_EQ(updates, 0) << "nor run";
    EXPECT_EQ(session.screens().size(), 2u) << "what follows it is in its place";
}

} // namespace long_ebb_tests
