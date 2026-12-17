// 3D scenes in the Long Ebb as the launcher runs it, made of its own models: a scene asked for
// opens at the next safe point over the chart, tells its beginning and its end, is seen once a game
// and changes nothing of the game but what its script writes; Escape skips it at that tick and runs
// its `on_skip`; it waits for a fight's end; a request made in it waits for it to end; going back
// to the title ends it and its thread; and it draws the same pictures each time it is played, out
// of the cockpits too. The scene is the flyby of tests/fixtures/scene3d (a mod, not the Long Ebb's
// own content).
#include "games/common/scene3d/scene3d_screen.h"
#include "games/common/script/lua_mod_loader.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <cstdint>
#include <filesystem>
#include <gtest/gtest.h>
#include <string>
#include <vector>

#ifndef STARSPEED_SOURCE_DIR
#define STARSPEED_SOURCE_DIR "."
#endif

namespace long_ebb_tests {
namespace {

/// The flyby's mod, as the launcher finds it in tests/fixtures/scene3d.
ext::found_mod flyby_mod() {
    ext::found_mod mod;
    mod.manifest.id = "scene3d-flyby";
    mod.manifest.kind = ext::mod_kind::lua;
    mod.manifest.api = 1;
    mod.manifest.experimental = true;
    mod.dir = std::filesystem::path(STARSPEED_SOURCE_DIR) / "tests/fixtures/scene3d/flyby";
    return mod;
}

/// Hears the scenes begin and end, and has a scene of its own that counts its ticks until it is
/// skipped (and asks for a screen as it plays, and for the flyby as it is skipped).
constexpr const char* listener_source = R"(
    local ss = starspeed
    ss.on("scene3d_started", function(e) if e.name == "flyby" then ss.vars.add("started", 1) end end)
    ss.on("scene3d_ended", function(e)
        if e.name == "flyby" then
            ss.vars.add("ended", 1)
            ss.vars.set("skipped", e.skipped and 1 or 0)
        end
        if e.name == "counter" then ss.vars.set("counter_skipped", e.skipped and 1 or 0) end
    end)
    ss.scene3d("counter", { set = false, on_skip = function(s)
        ss.vars.set("skipped_at", s.tick())
        ss.play_scene3d("flyby", nil, { once = false })
    end }, function(s)
        s.spawn({ id = "tug", model = "ships:tug", owner = "player", at = { 0, 2000, 0 } })
        ss.screen.open("engine_room")
        while true do
            ss.vars.set("at", s.tick())
            s.wait(1)
        end
    end)
)";

struct scene_game {
    std::filesystem::path root;
    play game;
    explicit scene_game(const char* name, bool listening = true)
        : root(test_files::temp_root() / (std::string("starspeed_scene3d_") + name)),
          game((std::string("starspeed_scene3d_saves_") + name).c_str()) {
        game.run.more_mods.push_back(flyby_mod());
        if (listening)
            game.run.more_mods.push_back(script_mod(root, listener_source));
    }
    ~scene_game() { std::filesystem::remove_all(root); }
    std::int64_t var(const char* name) { return game.var(std::string("mod.listener.") + name); }
    std::string top() { return game.walk->screen_name(); }
    void ask(const char* name, bool once = true) {
        games::hooks::script_request asked;
        asked.what = games::hooks::script_request::kind::scene3d;
        asked.name = name;
        asked.numbers["once"] = once ? 1 : 0;
        asked.mod = "test";
        game.run.host->requests()->ask(std::move(asked));
    }
    starspeed::script::lua_mod* listener() {
        auto* const loader =
            dynamic_cast<games::script::lua_mod_loader*>(game.run.host->mod_states().get());
        return loader ? loader->mod("listener") : nullptr;
    }
    /// Runs a tick at a time until the screen on top is `name` (at most `ticks`): the ticks run.
    int until_top(const std::string& name, int ticks) {
        int run = 0;
        while (run < ticks && top() != name && game.walk->tick())
            ++run;
        return run;
    }
};

TEST(long_ebb_scene3d, a_scene_opens_over_the_chart_tells_its_ends_and_changes_only_what_it_writes) {
    SKIP_WITHOUT_LARGE_FILES();
    scene_game s("plays");
    ASSERT_TRUE(s.game.begin());
    ASSERT_EQ(s.top(), "chart");
    const auto before = s.game.run.game->state_hash();
    const auto stream = s.game.run.host->random().state();
    s.ask("flyby");
    ASSERT_TRUE(s.game.walk->run_ticks(1));
    ASSERT_EQ(s.top(), "scene3d.flyby") << "opened at the end of the tick it was asked in";
    s.game.walk->run_ticks(1);
    EXPECT_EQ(s.var("started"), 1);
    EXPECT_EQ(s.game.var("scene3d.flyby.seen"), 1);
    ASSERT_NE(dynamic_cast<games::scene3d::screen*>(s.game.run.session->screens().top()), nullptr);
    // (The flyby ends at its tick 630, which it has run up to 0 of: 630 more.)
    EXPECT_EQ(s.until_top("chart", 1000), 630);
    EXPECT_EQ(s.var("ended"), 1);
    EXPECT_EQ(s.var("skipped"), 0);
    EXPECT_EQ(s.game.run.host->random().state(), stream) << "no number of the game's was drawn";
    // Seen once a game: asked for again, it is not played.
    s.ask("flyby");
    s.game.walk->run_ticks(3);
    EXPECT_EQ(s.top(), "chart");
    EXPECT_EQ(s.var("started"), 1);
    // What it changed of the game is what its script and the listener wrote, and its being seen.
    auto& vars = s.game.vars();
    for (const char* written : {"scene3d.flyby.seen", "mod.listener.started", "mod.listener.ended",
                                "mod.listener.skipped"})
        EXPECT_EQ(vars.erase(written), 1u) << written;
    EXPECT_EQ(s.game.run.game->state_hash(), before);
}

TEST(long_ebb_scene3d, escape_skips_a_scene_at_its_tick_and_what_it_asked_for_opens_after_it) {
    SKIP_WITHOUT_LARGE_FILES();
    scene_game s("skips");
    ASSERT_TRUE(s.game.begin());
    s.ask("counter");
    ASSERT_TRUE(s.game.walk->run_ticks(1));
    ASSERT_EQ(s.top(), "scene3d.counter");
    // (Opened at the end of a tick, it runs its tick 0 at the next: 50 ticks, and Escape is seen
    // at its tick 50.)
    s.game.walk->run_ticks(50);
    EXPECT_EQ(s.var("at"), 49);
    EXPECT_EQ(s.top(), "scene3d.counter") << "the screen it asked for waits for it";
    s.game.walk->feed(key("key:escape", true));
    s.game.walk->run_ticks(1);
    s.game.walk->feed(key("key:escape", false));
    EXPECT_EQ(s.var("at"), 49) << "nothing of it ran at the tick it was skipped";
    EXPECT_EQ(s.var("skipped_at"), 50);
    EXPECT_EQ(s.var("counter_skipped"), 1);
    // What it asked for, in the order asked: the engine room over the chart, then the flyby the
    // skip asked for (once the engine room, which takes no requests, has gone).
    EXPECT_EQ(s.top(), "engine_room");
    EXPECT_EQ(s.listener()->live_threads(), 0u);
    s.game.run.session->screens().pop();
    s.game.walk->run_ticks(2);
    EXPECT_EQ(s.top(), "scene3d.flyby");
    s.game.walk->feed(key("key:escape", true));
    s.game.walk->run_ticks(1);
    s.game.walk->feed(key("key:escape", false));
    s.game.walk->run_ticks(1);
    EXPECT_EQ(s.top(), "chart");
    EXPECT_EQ(s.var("skipped"), 1);
}

TEST(long_ebb_scene3d, a_scene_waits_for_a_fights_end_and_goes_with_a_game_left) {
    SKIP_WITHOUT_LARGE_FILES();
    scene_game s("waits");
    ASSERT_TRUE(s.game.begin());
    // A practice fight is one from its start: what is asked waits until it has gone.
    auto fight = s.game.run.game->make_practice(3, 2);
    ASSERT_NE(fight, nullptr);
    s.game.run.session->screens().push(std::move(fight));
    s.ask("counter");
    s.game.walk->run_ticks(20);
    EXPECT_EQ(s.top(), "practice_fight");
    EXPECT_EQ(s.game.run.host->requests()->openings().size(), 1u);
    s.game.run.session->screens().pop();
    s.game.walk->run_ticks(2);
    ASSERT_EQ(s.top(), "scene3d.counter");
    EXPECT_EQ(s.listener()->live_threads(), 1u);
    // The screens started afresh (as back to the title): the scene goes, and its thread with it.
    auto chart = s.game.run.game->make_named("chart", {});
    ASSERT_NE(chart, nullptr);
    s.game.run.session->screens().apply(games::ui::screen_action::restart(std::move(chart)));
    EXPECT_EQ(s.listener()->live_threads(), 0u);
    EXPECT_EQ(s.var("counter_skipped"), 0) << "it was not skipped, and tells no end";
    EXPECT_TRUE(s.listener()->active());
}

/// The pictures of the flyby at some of its ticks, played alone as `--scene3d` plays it.
std::vector<std::uint64_t> flyby_pictures(const char* name) {
    scene_game s(name, false);
    EXPECT_TRUE(s.game.run.start());
    std::string why;
    auto scene = s.game.run.game->make_scene3d("flyby", R"({"title": "AGAIN"})", why);
    EXPECT_NE(scene, nullptr) << why;
    if (!scene)
        return {};
    auto& stack = s.game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(scene));
    std::vector<std::uint64_t> pictures;
    for (int tick = 0; tick < 640 && !stack.empty(); ++tick) {
        if (!s.game.run.session->tick() || stack.empty())
            break;
        // (440 is out of the tug's cockpit, 452 out of the hornet, 464 out of the hammer.)
        if (tick == 1 || tick == 100 || tick == 300 || tick == 440 || tick == 452 || tick == 464 ||
            tick == 500 || tick == 610) {
            const auto& picture = s.game.run.session->draw();
            std::uint64_t h = 1469598103934665603ull;
            for (const auto byte : picture.pixels)
                h = (h ^ byte) * 1099511628211ull;
            pictures.push_back(h);
        }
    }
    return pictures;
}

TEST(long_ebb_scene3d, a_scene_draws_the_same_pictures_each_time_it_is_played) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto first = flyby_pictures("pictures_a"), second = flyby_pictures("pictures_b");
    ASSERT_EQ(first.size(), 8u);
    EXPECT_EQ(first, second);
    // (Each of them is a picture of its own: the camera cuts, to the cockpits too, the tug flies,
    // the fade comes.)
    for (std::size_t i = 1; i < first.size(); ++i)
        EXPECT_NE(first[i], first[i - 1]) << i;
}

} // namespace
} // namespace long_ebb_tests
