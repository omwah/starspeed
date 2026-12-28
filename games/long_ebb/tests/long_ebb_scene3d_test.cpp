// 3D scenes in the Long Ebb as the launcher runs it, made of its own models: a scene asked for
// opens at the next safe point over the chart, tells its beginning and its end, is seen once a game
// and changes nothing of the game but what its script writes; Escape skips it at that tick and runs
// its `on_skip`; it waits for a fight's end; a request made in it waits for it to end; going back
// to the title ends it and its thread; and it draws the same pictures each time it is played, out
// of the cockpits too. The scene is the flyby of tests/fixtures/scene3d (a mod, not the Long Ebb's
// own content). Its scene "hail" says words that wait for a key and puts up choices: the keys go on
// and answer, the answers are told to the scripts, Escape takes a choice's default and skips the
// scene elsewhere, no save is made over it, what an answer asks for opens after it, and the same
// keys play it the same way each time. Its scene "drive_out" draws the same pictures each time, the
// stars rushing and the tug over them.
#include "games/common/script/lua_mod_loader.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/present/mesh_painter.h"
#include "games/wide/scene3d/scene3d_screen.h"
#include "games/wide/screens/drive_burn.h"
#include "games/wide/supply/cinematic_layout_json.h"
#include "games/wide/supply/lighting_json.h"
#include "games/wide/supply/mesh_content.h"
#include "wide/formats/gltf_read.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <string>
#include <utility>
#include <vector>

#ifndef STARSPEED_SOURCE_DIR
#define STARSPEED_SOURCE_DIR "."
#endif

namespace long_ebb_tests {
namespace {

/// Hears the scenes begin and end, and has a scene of its own that counts its ticks until it is
/// skipped (and asks for a screen as it plays, and for the flyby as it is skipped).
constexpr const char* listener_source = R"(
    local ss = starspeed
    ss.on("scene3d_started", function(e) if e.name == "flyby" then ss.vars.add("started", 1) end end)
    ss.on("scene3d_choice", function(e)
        if e.scene == "hail" then
            ss.vars.add("chose", 1)
            ss.vars.set("chose_" .. e.choice, e.answer)
        end
    end)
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
    void ask(const char* name, bool once = true, const char* arguments = nullptr) {
        games::hooks::script_request asked;
        asked.what = games::hooks::script_request::kind::scene3d;
        asked.name = name;
        asked.numbers["once"] = once ? 1 : 0;
        if (arguments)
            asked.texts["arguments"] = arguments;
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

/// The pictures of a scene at some of its ticks (by default the flyby's, at those that show each
/// of its shots), played alone as `--scene3d` plays it.
std::vector<std::uint64_t> flyby_pictures(const char* name, const char* scene_name = "flyby",
                                          const char* arguments = R"({"title": "AGAIN"})",
                                          std::vector<int> ticks = {1, 100, 300, 440, 452, 464, 500,
                                                                    610}) {
    scene_game s(name, false);
    EXPECT_TRUE(s.game.run.start());
    std::string why;
    auto scene = s.game.run.game->make_scene3d(scene_name, arguments, why);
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
        // (The flyby's 440 is out of the tug's cockpit, 452 out of the hornet, 464 out of the
        // hammer.)
        if (std::ranges::find(ticks, tick) != ticks.end()) {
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

TEST(long_ebb_scene3d, anti_aliasing_smooths_the_ark_and_off_leaves_every_picture_as_it_is) {
    SKIP_WITHOUT_LARGE_FILES();
    // The first scene, some ticks of the camera coming in and of the shot of her flank, each drawn
    // off, at 4 and 8 samples a pixel, and off again. Against a picture of 64 samples a pixel the
    // square of the error falls with the samples, and so does what of it changes from a tick to the
    // next (what is seen to crawl along her bands).
    scene_game s("antialias", false);
    std::string why;
    ASSERT_TRUE(s.game.begin());
    auto scene = s.game.run.game->make_scene3d("ark_at_harbour", "{}", why);
    ASSERT_NE(scene, nullptr) << why;
    auto& session = *s.game.run.session;
    session.screens().push(std::move(scene));
    const auto picture = [&](int samples) {
        s.game.run.preferences->change(
            [samples](settings::settings& to) { to.video.antialias = samples; });
        return session.draw().pixels;
    };
    std::map<int, double> error, crawl;
    std::map<int, std::vector<int>> before;
    for (int tick = 0; tick <= 602 && session.tick(); ++tick) {
        if (!(tick >= 300 && tick <= 302) && !(tick >= 600 && tick <= 602))
            continue;
        const auto off = picture(0), finely = picture(64);
        for (const int samples : {0, 4, 8}) {
            const auto made = samples == 0 ? off : picture(samples);
            std::vector<int> wrong(made.size());
            for (std::size_t i = 0; i < made.size(); ++i) {
                wrong[i] = int{made[i]} - int{finely[i]};
                error[samples] += wrong[i] * wrong[i];
            }
            const auto& last = before[samples];
            if (tick != 300 && tick != 600)
                for (std::size_t i = 0; i < wrong.size(); ++i)
                    crawl[samples] += (wrong[i] - last[i]) * (wrong[i] - last[i]);
            before[samples] = std::move(wrong);
        }
        EXPECT_EQ(picture(0), off) << "off again at tick " << tick;
    }
    ASSERT_GT(error[0], 0);
    for (auto* of : {&error, &crawl}) {
        EXPECT_LT((*of)[4], (*of)[0] / 4);
        EXPECT_LT((*of)[8], (*of)[4]);
    }
}

TEST(long_ebb_scene3d, the_tug_passes_in_front_of_the_ark_and_her_far_windows_stay_behind_her) {
    SKIP_WITHOUT_LARGE_FILES();
    // The first scene, the ark some 50,000 units off in its first shot. At tick 104 the windows on
    // the far side of her ring do not show through the edge of its near side; at tick 1000, the
    // airlock's shot, the tug, on her near side, is whole over her flank.
    scene_game s("ark_order", false);
    std::string why;
    ASSERT_TRUE(s.game.begin());
    auto scene = s.game.run.game->make_scene3d("ark_at_harbour", "{}", why);
    ASSERT_NE(scene, nullptr) << why;
    auto& session = *s.game.run.session;
    session.screens().push(std::move(scene));
    for (int tick = 0; tick <= 1000 && session.tick(); ++tick) {
        if (tick != 104 && tick != 1000)
            continue;
        const auto seen = ark_order_seen(session.draw());
        if (tick == 104) {
            EXPECT_EQ(seen.far_windows, 0);
        } else {
            EXPECT_GE(seen.tugs_side, 500);
        }
    }
}

/// The place of Harbour in the cluster's file, as the events give a system.
int harbour_index(scene_game& s) {
    auto& world = s.game.run.game->world();
    const auto systems = games::systems_in_file_order(world);
    for (std::size_t i = 0; i < systems.size(); ++i)
        if (world.get<games::star_system_info>(systems[i]).name == "Harbour")
            return static_cast<int>(i);
    return -1;
}

TEST(long_ebb_scene3d, a_scene_at_harbour_has_its_bodies_where_the_cockpits_fight_there_has_them) {
    SKIP_WITHOUT_LARGE_FILES();
    scene_game s("harbour");
    ASSERT_TRUE(s.game.begin());
    const int harbour = harbour_index(s);
    ASSERT_GE(harbour, 0);
    // The cockpit at Harbour, as the game makes it.
    auto& world = s.game.run.game->world();
    auto cockpit = s.game.run.game->make_cockpit(
        games::systems_in_file_order(world)[static_cast<std::size_t>(harbour)]);
    auto* const screen = dynamic_cast<games::screens::combat_screen*>(cockpit.get());
    ASSERT_NE(screen, nullptr);
    const auto& theirs = wide_world_of(*screen);
    // The scene played for Harbour (its set's "at": "trigger").
    std::string why;
    auto made = s.game.run.game->make_scene3d("harbour",
                                              "{\"system\": " + std::to_string(harbour) + "}", why);
    ASSERT_NE(made, nullptr) << why;
    auto* const scene = dynamic_cast<games::scene3d::screen*>(made.get());
    ASSERT_NE(scene, nullptr);
    const auto& d = scene->scene();
    ASSERT_TRUE(d.in_system());
    const auto& ours = d.bodies().fight().world_ref();
    // The ark, a body of the space in both; the world and the sun, of the sky in both.
    std::vector<int> scenery;
    for (int i = 0; i < theirs.count; ++i)
        if (theirs.bodies[static_cast<std::size_t>(i)].category == 8)
            scenery.push_back(i);
    ASSERT_EQ(scenery.size(), 1u);
    const int ark = d.bodies().slot_of("sys.second");
    ASSERT_GE(ark, 0);
    const auto& a = theirs.bodies[static_cast<std::size_t>(scenery[0])];
    const auto& b = ours.bodies[static_cast<std::size_t>(ark)];
    EXPECT_EQ(b.at, a.at);
    EXPECT_EQ(b.facing, a.facing);
    EXPECT_EQ(b.radius, a.radius);
    EXPECT_EQ(b.model, a.model);
    EXPECT_EQ(b.spin, a.spin);
    ASSERT_TRUE(theirs.dock_place_of(scenery[0]));
    EXPECT_EQ(d.bodies().dock_of(ark)->at, theirs.dock_place_of(scenery[0])->at);
    ASSERT_EQ(ours.sky_count(), theirs.sky_count());
    ASSERT_EQ(ours.sky_count(), 2);
    for (int i = 0; i < ours.sky_count(); ++i) {
        EXPECT_EQ(ours.sky_body(i).at, theirs.sky_body(i).at) << i;
        EXPECT_EQ(ours.sky_body(i).facing, theirs.sky_body(i).facing) << i;
        EXPECT_EQ(ours.sky_body(i).radius, theirs.sky_body(i).radius) << i;
        EXPECT_EQ(ours.sky_body(i).model, theirs.sky_body(i).model) << i;
    }
    // (Each turns at the data's pace, a turn in so many seconds: the scene a little each of its
    // ticks, the fight more each of its fewer frames; the same share of a turn a second for both.)
    const auto o0 = std::int64_t{ours.sky_body(0).turn}, o1 = std::int64_t{ours.sky_body(1).turn};
    const auto t0 = std::int64_t{theirs.sky_body(0).turn},
               t1 = std::int64_t{theirs.sky_body(1).turn};
    ASSERT_GT(o0, 0);
    ASSERT_GT(o1, 0);
    EXPECT_LT(o0, t0);
    EXPECT_LE(std::abs(o0 * t1 - o1 * t0) * 10000, o0 * t1);
    EXPECT_GE(d.bodies().sky_of("sys.world"), 0);
    EXPECT_GE(d.bodies().sky_of("sys.sun"), 0);
    // (Harbour's world has no still mesh: the camera of it is kept, and never cut to.)
    EXPECT_EQ(d.bodies().slot_of("sys.world_still"), -1);
    EXPECT_TRUE(d.camera_absent(d.camera_of("still")));
    // The tug was put behind the ark's docking place, with its attitude.
    const auto mark = d.bodies().dock_of(ark);
    EXPECT_EQ(d.bodies().at(d.bodies().slot_of("tug")),
              games::scene3d::in_axes_of(mark->at, mark->facing,
                                         games::scene3d::fine_place({0, -9000, 0})));
    // Played for no system, or for one the cluster has not, it is not made, and says why.
    EXPECT_EQ(s.game.run.game->make_scene3d("harbour", "", why), nullptr);
    EXPECT_NE(why.find("'trigger' is the system the scene was played for"), std::string::npos)
        << why;
    EXPECT_EQ(s.game.run.game->make_scene3d("harbour", R"({"system": 400})", why), nullptr);
    EXPECT_NE(why.find("the cluster has no system at that place"), std::string::npos) << why;
}

TEST(long_ebb_scene3d, a_scene_in_a_system_changes_nothing_of_it_or_of_the_game) {
    SKIP_WITHOUT_LARGE_FILES();
    scene_game s("harbour_plays");
    ASSERT_TRUE(s.game.begin());
    ASSERT_EQ(s.top(), "chart");
    const auto before = s.game.run.game->state_hash();
    const auto stream = s.game.run.host->random().state();
    const std::string arguments = "{\"system\": " + std::to_string(harbour_index(s)) + "}";
    s.ask("harbour", true, arguments.c_str());
    ASSERT_TRUE(s.game.walk->run_ticks(1));
    ASSERT_EQ(s.top(), "scene3d.harbour");
    // (It ends at its tick 490: its ticks 0 to 490 are run.)
    EXPECT_EQ(s.until_top("chart", 1000), 491);
    EXPECT_EQ(s.game.run.host->random().state(), stream) << "no number of the game's was drawn";
    auto& vars = s.game.vars();
    EXPECT_EQ(vars.erase("scene3d.harbour.seen"), 1u);
    EXPECT_EQ(s.game.run.game->state_hash(), before)
        << "the system's fields, its owner and what was beaten there as they were";
}

TEST(long_ebb_scene3d, a_scene_in_a_system_draws_the_same_pictures_each_time_it_is_played) {
    SKIP_WITHOUT_LARGE_FILES();
    // (The ark circled, from behind the tug, the world in the sky, and as it fades.)
    const std::vector<int> ticks{1, 150, 260, 330, 450};
    const auto first = flyby_pictures("harbour_a", "harbour", R"({"system": 0})", ticks);
    const auto second = flyby_pictures("harbour_b", "harbour", R"({"system": 0})", ticks);
    ASSERT_EQ(first.size(), ticks.size());
    EXPECT_EQ(first, second);
    for (std::size_t i = 1; i < first.size(); ++i)
        EXPECT_NE(first[i], first[i - 1]) << i;
}

// ---- the drive
// -----------------------------------------------------------------------------------

TEST(long_ebb_scene3d, the_drive_draws_the_same_pictures_each_time_and_the_tug_over_its_rush) {
    SKIP_WITHOUT_LARGE_FILES();
    // (The tug circled in the full rush, out of its cockpit at Harbour, from behind it as the rush
    // falls away and the tug slows, nearly at rest with the ark ahead.)
    const std::vector<int> ticks{1, 200, 300, 430, 460, 520, 610};
    const auto first = flyby_pictures("drive_a", "drive_out", R"({"system": 0})", ticks);
    const auto second = flyby_pictures("drive_b", "drive_out", R"({"system": 0})", ticks);
    ASSERT_EQ(first.size(), ticks.size());
    EXPECT_EQ(first, second);
    for (std::size_t i = 1; i < first.size(); ++i)
        EXPECT_NE(first[i], first[i - 1]) << i;
    // The rush is drawn (not the still stars), and the tug over it.
    const std::vector<int> one{1};
    const auto still =
        flyby_pictures("drive_c", "drive_out", R"({"system": 0, "still": true})", one);
    const auto alone =
        flyby_pictures("drive_d", "drive_out", R"({"system": 0, "no_tug": true})", one);
    ASSERT_EQ(still.size(), 1u);
    ASSERT_EQ(alone.size(), 1u);
    EXPECT_NE(first[0], still[0]) << "the stars rush";
    EXPECT_NE(first[0], alone[0]) << "the tug is drawn over the rush";
    EXPECT_NE(alone[0], still[0]) << "and the rush is there without it";
}

// ---- effects ------------------------------------------------------------------------------------

TEST(long_ebb_scene3d, blows_shots_and_blasts_draw_the_same_pictures_each_time_they_are_played) {
    SKIP_WITHOUT_LARGE_FILES();
    // (The hammer's bolt on its way and as it strikes the tug's shield, the beam, the tug's glass
    // marked and shaken, the lance bolt on its way, the hammer blown up, the blast at a place.)
    const std::vector<int> ticks{1, 60, 113, 125, 134, 150, 180, 220, 245, 280};
    const auto first = flyby_pictures("strike_a", "strike", "{}", ticks);
    const auto second = flyby_pictures("strike_b", "strike", "{}", ticks);
    ASSERT_EQ(first.size(), ticks.size());
    EXPECT_EQ(first, second);
    for (std::size_t i = 1; i < first.size(); ++i)
        EXPECT_NE(first[i], first[i - 1]) << i;
}

TEST(long_ebb_scene3d,
     a_blow_flashes_the_glass_of_the_tugs_cockpit_and_a_shot_blows_the_hammer_up) {
    SKIP_WITHOUT_LARGE_FILES();
    scene_game s("strike", false);
    ASSERT_TRUE(s.game.run.start());
    std::string why;
    auto made = s.game.run.game->make_scene3d("strike", "{}", why);
    ASSERT_NE(made, nullptr) << why;
    auto* scene = dynamic_cast<games::scene3d::screen*>(made.get());
    ASSERT_NE(scene, nullptr);
    auto& stack = s.game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(made));
    const auto stream = s.game.run.host->random().state();
    bool marked = false, shook = false, blown = false, burst = false;
    for (int tick = 0; tick < 400 && !stack.empty() && stack.top() == scene; ++tick) {
        // (The session's tick says false as the scene, the only screen, has gone.)
        if (!s.game.run.session->tick() || stack.empty() || stack.top() != scene)
            break;
        auto& d = scene->scene();
        // (The Long Ebb's glass flashes at a blow, and holds no marks.)
        marked = marked ||
                 (scene->marked() == d.bodies().slot_of("tug") && scene->blows().flash_left() > 0);
        shook = shook || scene->cockpit_shake() != std::pair<int, int>{0, 0};
        blown = blown || (d.bodies().slot_of("hammer") < 0 && d.bodies().blasts() > 0);
        burst = burst || !scene->bursts().items().empty();
    }
    EXPECT_TRUE(marked) << "the missile's blow flashed the tug's glass";
    EXPECT_TRUE(shook) << "the view out of the cockpit shook";
    EXPECT_TRUE(blown) << "the hammer was blown up";
    EXPECT_TRUE(burst) << "the Long Ebb's effects show a blast as a burst";
    EXPECT_EQ(s.game.run.host->random().state(), stream) << "no number of the game's was drawn";
}

// ---- the drive's burn ---------------------------------------------------------------------------

TEST(long_ebb_scene3d, the_drives_burn_is_hidden_by_the_hull_ahead_of_it_and_seen_from_behind) {
    SKIP_WITHOUT_LARGE_FILES();
    // The burn is drawn with the tug, in its pass, so the hull hides it as it hides itself: from
    // ahead the picture with the drive full is the picture with it off, to the pixel (it was once a
    // disc over everything); from behind, the flames are there.
    scene_game s("burn", false);
    s.game.run.more_mods.push_back(script_mod(s.root, burn_check_source, "burn"));
    ASSERT_TRUE(s.game.run.start());
    std::string why;
    auto made = s.game.run.game->make_scene3d("burn_check", "{}", why);
    ASSERT_NE(made, nullptr) << why;
    auto& stack = s.game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(made));
    std::vector<content::image> pictures;
    for (int tick = 0; tick < 40 && !stack.empty(); ++tick) {
        if (!s.game.run.session->tick() || stack.empty())
            break;
        if (tick % 10 == 5) {
            pictures.push_back(s.game.run.session->draw());
        }
    }
    ASSERT_EQ(pictures.size(), 4u);
    EXPECT_EQ(pixels_differing(pictures[0], pictures[1]), 0u) << "the hull hides the burn";
    EXPECT_GT(pixels_differing(pictures[2], pictures[3]), 2000u) << "the burn is seen from behind";
}

TEST(long_ebb_scene3d, the_drives_burn_glows_once_a_nozzle_about_its_middle) {
    // The burn's lamps glow one to a lamp (layouts/cinematic.json's burn_glow): its white-hot
    // throat is one lamp for each glow, whose middle is the glow's point on the nozzle's axis, so
    // its glow is about the middle of the nozzle from whichever side it is seen (a glow to each of
    // its triangles in sight gathered toward the side that faced the eye, off the nozzle).
    const auto layout = games::supply::read_cinematic_layout(text_of("layouts/cinematic.json"),
                                                             "layouts/cinematic.json");
    ASSERT_TRUE(layout) << layout.error().message;
    ASSERT_EQ(layout->glows.size(), 3u);
    EXPECT_TRUE(layout->burn_glow.each_lamp);
    for (const int level : {20, 100})
        for (int phase = 0; phase < games::screens::drive_burn_phases; ++phase) {
            auto burn = games::screens::drive_burn(layout->glows, level, phase, {});
            games::present::glow_each_lamp(burn);
            // (Six parts to a flame, the throat first.)
            ASSERT_EQ(burn.parts.size(), layout->glows.size() * 6);
            for (std::size_t g = 0; g < layout->glows.size(); ++g) {
                const auto& throat = burn.parts[g * 6];
                ASSERT_TRUE(throat.lamp);
                ASSERT_EQ(throat.lamps.size(), 1u) << "one lamp a throat";
                EXPECT_EQ(throat.lamps[0].triangles.size(), throat.indices.size() / 3);
                float lo_x = 1e9f, hi_x = -1e9f, lo_y = 1e9f, hi_y = -1e9f;
                for (const auto& p : throat.points) {
                    lo_x = std::min(lo_x, p.x), hi_x = std::max(hi_x, p.x);
                    lo_y = std::min(lo_y, p.y), hi_y = std::max(hi_y, p.y);
                }
                // (The ship's x across and z up are the model's x and y.)
                const auto& at = layout->glows[g].at;
                EXPECT_NEAR((lo_x + hi_x) / 2, at.x, 0.5) << "glow " << g;
                EXPECT_NEAR((lo_y + hi_y) / 2, at.z, 0.5) << "glow " << g;
            }
        }
}

TEST(long_ebb_scene3d, the_lamps_glow_softly_and_the_same_in_every_list_of_meshes) {
    // One look for every lamp of the game: tools/lamp_glow.json, which the tools write into every
    // list of meshes, and the burn's in layouts/cinematic.json; softer than the full glow, one to a
    // lamp, and held near the lamp.
    const auto look = json_of("tools/lamp_glow.json");
    const render::glow_look expected{look.at("strength").get<int>(), look.at("reach").get<int>(),
                                     look.at("most").get<int>()};
    EXPECT_LT(expected.strength, 100);
    EXPECT_GT(expected.strength, 0);
    EXPECT_LT(expected.reach, 100);
    EXPECT_GT(expected.most, 0);
    EXPECT_EQ(look.at("each"), "lamp");
    for (const char* file : {"models/ships.json", "models/bodies.json", "models/fleet.kites.json",
                             "models/fleet.hammers.json", "models/fleet.skiffs.json"}) {
        const auto list = games::supply::read_mesh_list_json(text_of(file), file);
        ASSERT_TRUE(list) << list.error().message;
        EXPECT_EQ(list->lamp_glow.look, expected) << file;
        EXPECT_TRUE(list->lamp_glow.each_lamp) << file;
    }
    const auto layout = games::supply::read_cinematic_layout(text_of("layouts/cinematic.json"),
                                                             "layouts/cinematic.json");
    ASSERT_TRUE(layout) << layout.error().message;
    EXPECT_EQ(layout->burn_glow.look, expected);
    EXPECT_TRUE(layout->burn_glow.each_lamp);
}

TEST(long_ebb_scene3d, each_lamp_of_the_tug_has_its_glass_and_no_window_of_the_ark_is_one) {
    // Near and far: a glass each, of the lamp's own colour. The ark's lamps shine from beside her
    // and off her hull: none of her windows goes dark with them.
    SKIP_WITHOUT_LARGE_FILES();
    const auto looks = games::supply::read_model_looks_json(text_of("content/model_looks.json"),
                                                            "content/model_looks.json");
    ASSERT_TRUE(looks) << looks.error().message;
    const auto list =
        games::supply::read_mesh_list_json(text_of("models/ships.json"), "models/ships.json");
    ASSERT_TRUE(list) << list.error().message;
    for (const auto& entry : list->entries) {
        const auto* const lamps = games::supply::look_of(looks->lamps, "ships:" + entry.name);
        if (!lamps)
            continue;
        std::vector<std::string> files{entry.file};
        for (const auto& level : entry.levels)
            files.push_back(level.file);
        for (const auto& file : files) {
            SCOPED_TRACE(entry.name + " " + file);
            const auto bytes = text_of("models/" + file);
            const auto model = formats::decode_gltf(
                {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
            ASSERT_TRUE(model);
            auto mesh = games::present::make_mesh_model(*model, entry.scale);
            std::vector<games::present::lamp_place> places;
            for (const auto& l : *lamps)
                places.push_back({{l.at[0], l.at[2], -l.at[1]}, static_cast<int>(places.size())});
            games::present::find_glass(mesh, places);
            const bool tug = entry.name.starts_with("tug");
            for (std::size_t k = 0; k < lamps->size(); ++k) {
                SCOPED_TRACE((*lamps)[k].id);
                const auto is_its = [k](const auto& part) {
                    return part.lit_by == std::uint32_t{1} << k;
                };
                ASSERT_EQ(std::ranges::count_if(mesh.parts, is_its), tug ? 1 : 0);
                if (!tug)
                    continue;
                const auto& glass = *std::ranges::find_if(mesh.parts, is_its);
                const auto& c = (*lamps)[k].colour;
                EXPECT_EQ(std::ranges::max_element(c) - c.begin(),
                          std::ranges::max_element(glass.colour.begin(), glass.colour.begin() + 3) -
                              glass.colour.begin())
                    << "its strongest colour";
            }
        }
    }
}

TEST(long_ebb_scene3d, the_arks_windows_lie_over_her_hull_and_are_raised_over_it) {
    SKIP_WITHOUT_LARGE_FILES();
    // Her windows and lamps stand thousandths of a unit out of her hull, which the depth of a view
    // from tens of thousands of units cannot tell apart: each of her meshes gives a decal_gap past
    // the largest of those, and the faces that lie so are raised over the hull, as the game reads
    // her. The lit windows (emissive) and the dark ones (the darkest grey) are among them.
    for (const auto& [file, name] :
         {std::pair{"models/bodies.json", "ark"},
          std::pair{"models/bodies.json", "ark_chart_weld_line"},
          std::pair{"models/ships.json", "ark"}, std::pair{"models/ships.json", "ark_unfurled"}}) {
        SCOPED_TRACE(std::string(file) + " " + name);
        const auto list = games::supply::read_mesh_list_json(text_of(file), file);
        ASSERT_TRUE(list) << list.error().message;
        const auto entry =
            std::ranges::find_if(list->entries, [&](const auto& e) { return e.name == name; });
        ASSERT_NE(entry, list->entries.end());
        EXPECT_GE(entry->decal_gap, 0.003);
        EXPECT_LE(entry->decal_gap, 0.005);
        const auto bytes = text_of("models/" + entry->file);
        const auto model = formats::decode_gltf(
            {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
        ASSERT_TRUE(model);
        auto mesh = games::present::make_mesh_model(*model, entry->scale);
        games::present::glow_each_lamp(mesh);
        const auto parts = mesh.parts.size();
        games::present::raise_decals(mesh, entry->decal_gap * entry->scale);
        EXPECT_GT(mesh.parts.size(), parts) << "parts split by their layers";
        std::size_t raised_faces = 0, raised_lamps = 0, raised_dark = 0;
        int highest = 0;
        for (const auto& part : mesh.parts) {
            if (part.raised == 0)
                continue;
            highest = std::max(highest, part.raised);
            raised_faces += part.indices.size() / 3;
            raised_lamps += part.lamp ? 1 : 0;
            raised_dark += part.colour[0] < 0.12f && part.colour[0] > 0.1f ? 1 : 0;
        }
        EXPECT_GT(raised_faces, 300u);
        EXPECT_GT(raised_lamps, 0u);
        EXPECT_GT(raised_dark, 0u);
        EXPECT_LE(highest, games::present::most_raised);
        // (Each lamp is raised whole: no lamp has triangles in two parts.)
        std::size_t lamps = 0;
        for (const auto& part : mesh.parts)
            if (part.lamp) {
                lamps += part.lamps.size();
                std::size_t own = 0;
                for (const auto& lamp : part.lamps)
                    own += lamp.triangles.size();
                EXPECT_EQ(own, part.indices.size() / 3);
            }
        EXPECT_GT(lamps, 0u);
    }
}

// ---- words and choices ------------------------------------------------------------------------------

/// A variable the fixture's mod writes.
std::int64_t fixture_var(scene_game& s, const char* name) {
    return s.game.var(std::string("mod.scene3d-flyby.") + name);
}

/// Presses a key as a hand does (down for a tick, then up), with one tick more.
void tap(scene_game& s, const char* code) {
    ASSERT_TRUE(press(*s.game.walk, code));
}

/// The scene "hail" of the fixture, asked for and up.
::testing::AssertionResult hail_up(scene_game& s, const char* arguments = nullptr) {
    s.ask("hail", false, arguments);
    if (!s.game.walk->run_ticks(3) || s.top() != "scene3d.hail")
        return ::testing::AssertionFailure() << "on top: " << s.top();
    return ::testing::AssertionSuccess();
}

games::scene3d::screen* scene_on_top(scene_game& s) {
    return dynamic_cast<games::scene3d::screen*>(s.game.run.session->screens().top());
}

TEST(long_ebb_scene3d, words_and_choices_go_by_the_players_keys_and_tell_their_answers) {
    SKIP_WITHOUT_LARGE_FILES();
    scene_game s("hail_keys");
    ASSERT_TRUE(s.game.begin());
    ASSERT_TRUE(hail_up(s));
    auto* scene = scene_on_top(s);
    ASSERT_NE(scene, nullptr);
    // Its words wait for a key as long as it takes.
    s.game.walk->run_ticks(500);
    EXPECT_EQ(scene->scene().waiting().what, games::scene3d::wait::kind::key);
    ASSERT_EQ(scene->scene().sayings(scene->scene().tick()).size(), 1u);
    tap(s, "key:return");
    EXPECT_EQ(fixture_var(s, "heard"), 1);
    // The choice: its third answer is not shown (the arguments do not say so); Down and Return
    // take the second.
    ASSERT_TRUE(scene->scene().choice());
    EXPECT_EQ(scene->scene().choice()->answers.size(), 2u);
    tap(s, "key:down");
    EXPECT_EQ(fixture_var(s, "hail"), 0);
    tap(s, "key:return");
    EXPECT_EQ(fixture_var(s, "hail"), 2);
    EXPECT_EQ(s.var("chose_hail"), 2) << "told to the scripts";
    // The menu's lines: its default is chosen as it comes up, and Return takes it.
    ASSERT_TRUE(scene->scene().choice());
    EXPECT_EQ(scene->scene().choice()->look.kind, games::ui::box_kind::menu);
    tap(s, "key:return");
    EXPECT_EQ(fixture_var(s, "speed"), 2);
    EXPECT_EQ(s.var("chose_2"), 2);
    EXPECT_EQ(s.var("chose"), 2);
    // The last wait for a key gives up after its two seconds; then the fade, and the chart. (The
    // tick after the answer, of the key let go, was one of them.)
    EXPECT_EQ(s.until_top("chart", 400), 140 + 35 - 1);
    EXPECT_EQ(fixture_var(s, "pressed"), 0);
    EXPECT_EQ(fixture_var(s, "hail_skipped"), 0);
}

TEST(long_ebb_scene3d, escape_takes_a_choices_default_and_skips_the_scene_anywhere_else) {
    SKIP_WITHOUT_LARGE_FILES();
    scene_game s("hail_escape");
    ASSERT_TRUE(s.game.begin());
    // At the words, Escape skips the scene: its on_skip runs, at the tick it was pressed in.
    ASSERT_TRUE(hail_up(s));
    s.game.walk->run_ticks(20);
    tap(s, "key:escape");
    EXPECT_EQ(s.top(), "chart");
    EXPECT_GT(fixture_var(s, "hail_skipped"), 0);
    EXPECT_EQ(fixture_var(s, "heard"), 0);
    // At the choice, Escape takes its default, and the scene goes on.
    ASSERT_TRUE(hail_up(s));
    tap(s, "key:return");
    ASSERT_TRUE(scene_on_top(s) && scene_on_top(s)->scene().choice());
    tap(s, "key:escape");
    EXPECT_EQ(fixture_var(s, "hail"), 1);
    EXPECT_EQ(s.top(), "scene3d.hail");
    EXPECT_FALSE(scene_on_top(s)->scene().choice());
    // (The words in the set's own box for their 70 ticks, then a key goes on.)
    s.game.walk->run_ticks(80);
    tap(s, "key:space");
    EXPECT_EQ(fixture_var(s, "pressed"), 1);
    EXPECT_EQ(s.until_top("chart", 100), 35 - 1) << "the fade's ticks (one run as the key went up)";
}

TEST(long_ebb_scene3d, no_save_is_made_in_a_scene_and_what_an_answer_asks_for_opens_after_it) {
    SKIP_WITHOUT_LARGE_FILES();
    scene_game s("hail_saves");
    ASSERT_TRUE(s.game.begin());
    ASSERT_TRUE(hail_up(s, R"({"hold": true})"));
    tap(s, "key:return");
    ASSERT_TRUE(scene_on_top(s) && scene_on_top(s)->scene().choice());
    EXPECT_EQ(scene_on_top(s)->scene().choice()->answers.size(), 3u) << "the third shown";
    // The keys that save and load from the chart under it do nothing over it.
    ASSERT_TRUE(press_with(*s.game.walk, "key:left_alt", "key:g"));
    ASSERT_TRUE(press_with(*s.game.walk, "key:left_alt", "key:l"));
    EXPECT_EQ(s.top(), "scene3d.hail");
    ASSERT_TRUE(scene_on_top(s)->scene().choice());
    EXPECT_FALSE(s.game.run.game->has_save());
    // The third answer asks for the engine room: it waits until the scene has gone.
    tap(s, "key:down");
    tap(s, "key:down");
    tap(s, "key:return");
    EXPECT_EQ(fixture_var(s, "hail"), 3);
    EXPECT_EQ(s.top(), "scene3d.hail");
    s.game.walk->run_ticks(10);
    EXPECT_EQ(s.top(), "scene3d.hail");
    tap(s, "key:space");
    EXPECT_EQ(s.until_top("engine_room", 100), 35 - 1);
    // Back on the chart, the same keys open the save dialog.
    s.game.run.session->screens().pop();
    s.game.walk->run_ticks(2);
    ASSERT_EQ(s.top(), "chart");
    ASSERT_TRUE(press_with(*s.game.walk, "key:left_alt", "key:g"));
    EXPECT_NE(s.top(), "chart") << "the chart's save keys work where no scene is";
}

/// The pictures of "hail" played over the chart with the same keys at the same ticks, its log, and
/// what it wrote.
struct hail_playing {
    std::vector<std::uint64_t> pictures;
    std::vector<std::string> log;
    std::int64_t hail = 0, speed = 0;
};

hail_playing play_hail(const char* name) {
    hail_playing out;
    scene_game s(name, false);
    if (!s.game.begin())
        return out;
    s.game.run.game->set_scene3d_log([&out](const std::string& line) { out.log.push_back(line); });
    if (!hail_up(s))
        return out;
    const auto picture = [&] {
        const auto& shown = s.game.run.session->draw();
        std::uint64_t h = 1469598103934665603ull;
        for (const auto byte : shown.pixels)
            h = (h ^ byte) * 1099511628211ull;
        out.pictures.push_back(h);
    };
    s.game.walk->run_ticks(30);
    picture();
    press(*s.game.walk, "key:return");
    picture();
    press(*s.game.walk, "key:down");
    picture();
    press(*s.game.walk, "key:return");
    picture();
    press(*s.game.walk, "key:up");
    picture();
    press(*s.game.walk, "key:return");
    s.game.walk->run_ticks(60);
    picture();
    s.until_top("chart", 400);
    out.hail = fixture_var(s, "hail");
    out.speed = fixture_var(s, "speed");
    return out;
}

TEST(long_ebb_scene3d, words_and_choices_play_the_same_each_time_with_the_same_keys) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto first = play_hail("hail_same_a"), second = play_hail("hail_same_b");
    ASSERT_EQ(first.pictures.size(), 6u);
    EXPECT_EQ(first.pictures, second.pictures);
    EXPECT_EQ(first.log, second.log);
    EXPECT_FALSE(first.log.empty());
    EXPECT_EQ(first.hail, 2);
    EXPECT_EQ(first.speed, 1);
    // (Each key changed the picture: the words went, the choice came, its cursor moved...)
    for (std::size_t i = 1; i < first.pictures.size(); ++i)
        EXPECT_NE(first.pictures[i], first.pictures[i - 1]) << i;
}


TEST(long_ebb_scene3d, photo_mode_stands_the_scene_still_and_goes_back_to_where_it_was) {
    SKIP_WITHOUT_LARGE_FILES();
    scene_game s("photo");
    ASSERT_TRUE(s.game.begin());
    s.ask("flyby");
    ASSERT_TRUE(s.game.walk->run_ticks(100));
    auto* const screen =
        dynamic_cast<games::scene3d::screen*>(s.game.run.session->screens().top());
    ASSERT_NE(screen, nullptr);
    const auto tick = screen->scene().tick();
    const auto game_hash = s.game.run.game->state_hash();
    const auto where = screen->scene().bodies().at(0);
    const auto moved = screen->scene().bodies().stepped();

    tap(s, "key:f2");
    ASSERT_TRUE(screen->photo_mode());
    const auto start = screen->photo_camera()->now();
    s.game.walk->feed(long_ebb_tests::key("key:r", true));
    s.game.walk->feed(long_ebb_tests::key("key:left", true));
    s.game.walk->run_ticks(60);
    s.game.walk->feed(long_ebb_tests::key("key:r", false));
    s.game.walk->feed(long_ebb_tests::key("key:left", false));
    s.game.walk->run_ticks(1);
    EXPECT_NE(screen->photo_camera()->now(), start);
    EXPECT_EQ(screen->scene().tick(), tick) << "the script and its clock stand";
    EXPECT_EQ(screen->scene().bodies().stepped(), moved);
    for (int i = 0; i < 5; ++i)
        tap(s, "key:.");
    EXPECT_EQ(screen->scene().bodies().stepped(), moved + 5);
    // (One tick, the key down: the scene goes on from the tick after it.)
    s.game.walk->feed(long_ebb_tests::key("key:escape", true));
    ASSERT_TRUE(s.game.walk->run_ticks(1));
    ASSERT_FALSE(screen->photo_mode()) << "Escape leaves photo mode, and skips nothing";
    EXPECT_EQ(s.top(), "scene3d.flyby");
    EXPECT_EQ(screen->scene().tick(), tick);
    EXPECT_EQ(screen->scene().bodies().stepped(), moved);
    EXPECT_EQ(screen->scene().bodies().at(0).x, where.x);
    EXPECT_EQ(screen->scene().bodies().at(0).y, where.y);
    EXPECT_EQ(s.game.run.game->state_hash(), game_hash);
    // (And the scene ends at its own tick.)
    s.game.walk->feed(long_ebb_tests::key("key:escape", false));
    EXPECT_EQ(s.until_top("chart", 1000), 631 - static_cast<int>(tick));
}

} // namespace
} // namespace long_ebb_tests
