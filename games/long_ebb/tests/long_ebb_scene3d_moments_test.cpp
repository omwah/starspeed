// 3D scenes placed at the game's moments in the Long Ebb as the launcher runs it: `before` holds
// back the screen the moment leads to until the scene has ended, `after` makes the scene that
// screen's first page, and `instead` puts the scene in place of the moment's own part (the tug
// coming out of the drive), and is refused at a moment with none; a scene placed once a game is
// played once; a talk plays a scene over itself, or after its end. The scene is the one of
// tests/fixtures/scene3d/moments (a mod, not the Long Ebb's own content). The program's own arrival
// at home (`starspeed.arrival`, taken by the mod of tests/fixtures/scene3d_arrival), played for
// Harbour, docks the ship at the ark and slides the doors apart over its cockpit, the same each
// time.
#include "games/common/campaign/game_internal.h"
#include "games/common/script/lua_mod_loader.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/scene3d/scene3d_screen.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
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

/// The mod that takes the program's arrival at home, as the launcher finds it in
/// tests/fixtures/scene3d_arrival.
ext::found_mod arrival_mod() {
    ext::found_mod mod;
    mod.manifest.id = "scene3d-arrival";
    mod.manifest.kind = ext::mod_kind::lua;
    mod.manifest.api = 1;
    mod.manifest.experimental = true;
    mod.dir =
        std::filesystem::path(STARSPEED_SOURCE_DIR) / "tests/fixtures/scene3d_arrival/arrival";
    return mod;
}

/// No fleet is met on a journey.
constexpr const char* no_meetings = R"(
    starspeed.on("before_encounter", function(e) e.cancelled = true end)
)";

/// No fleet is met on a journey, and the drive's exit says whether it can be replaced.
constexpr const char* replaceable_noted = R"(
    local ss = starspeed
    ss.on("before_encounter", function(e) e.cancelled = true end)
    ss.on("drive_exit", function(e) ss.vars.set("replaceable", e.replaceable and 1 or 0) end)
)";

/// Lowwater, no one's system.
constexpr int lowwater = 6;

enum class place { before = 1, after = 2, instead = 3 };

struct moments_game {
    std::filesystem::path root;
    play game;
    explicit moments_game(const char* name, const char* more = no_meetings)
        : root(test_files::temp_root() / (std::string("starspeed_scene3d_moments_") + name)),
          game((std::string("starspeed_scene3d_moments_saves_") + name).c_str()) {
        game.run.more_mods.push_back(moments_mod());
        game.run.more_mods.push_back(script_mod(root, more));
        // (The moments are the mod's alone: the game's own scenes are left out.)
        game.run.own_scenes = false;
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
    moments_game s("exit_instead", replaceable_noted);
    ASSERT_TRUE(s.game.begin());
    s.place_at("drive_exit", place::instead);
    ASSERT_TRUE(s.set_out(lowwater)); // (no one's: a cockpit with no ships, where no fight comes)
    ASSERT_TRUE(s.until(40000, [&] { return s.top() == "scene3d.moment"; }));
    EXPECT_EQ(s.game.var("mod.listener.replaceable"), 1);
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

TEST(long_ebb_scene3d_moments, a_drop_out_where_a_fight_may_come_is_not_replaceable) {
    SKIP_WITHOUT_LARGE_FILES();
    moments_game s("exit_fight_may_come", replaceable_noted);
    ASSERT_TRUE(s.game.begin());
    s.game.vars()["mod.listener.replaceable"] = -1;
    ASSERT_TRUE(s.set_out(1)); // (Margin: the Vellid's ships are there)
    ASSERT_TRUE(s.until(20000, [&] { return s.game.var("mod.listener.replaceable") >= 0; }));
    EXPECT_EQ(s.game.var("mod.listener.replaceable"), 0);
    auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(s.game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    EXPECT_TRUE(cockpit->may_fight());
}

TEST(long_ebb_scene3d_moments, instead_with_a_scene_that_cannot_be_made_leaves_the_drop_out_shown) {
    SKIP_WITHOUT_LARGE_FILES();
    // (A scene with no set file, which does not say it has none: it cannot be made.)
    moments_game s("exit_unmade", R"(
        local ss = starspeed
        ss.on("before_encounter", function(e) e.cancelled = true end)
        ss.scene3d("unmade", function(s) s.wait(10) end)
        ss.on("drive_exit", function(e)
            if e.replaceable then ss.vars.set("asked", ss.play_scene3d("unmade", nil, { place = "instead" }) and 1 or 0) end
        end))");
    ASSERT_TRUE(s.game.begin());
    ASSERT_TRUE(s.set_out(lowwater));
    ASSERT_TRUE(s.until(40000, [&] { return s.game.var("mod.listener.asked") == 1; }));
    s.game.walk->run_ticks(1);
    EXPECT_FALSE(s.on_stack("scene3d.unmade"));
    auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(s.game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    EXPECT_TRUE(cockpit->coming_in()) << "the tug is still seen coming out";
}

TEST(long_ebb_scene3d_moments, a_scene_asked_once_a_game_is_not_asked_again_while_it_waits) {
    SKIP_WITHOUT_LARGE_FILES();
    moments_game s("once_waiting");
    ASSERT_TRUE(s.game.begin());
    s.place_at("drive_exit", place::after);
    s.place_at("arrived", place::after);
    s.game.vars()["mod.scene3d-moments.once"] = 1;
    ASSERT_TRUE(s.game.fly_to(1));
    ASSERT_TRUE(s.until(2000, [&] { return s.game.at_rest(); }));
    EXPECT_EQ(s.var("asked"), 1) << "drive_exit and arrived are told on one tick";
    EXPECT_EQ(s.var("played"), 1);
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

TEST(long_ebb_scene3d_moments, before_the_game_starts_the_cockpit_and_the_bridge_are_held_back) {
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
        ASSERT_TRUE(past_the_menu(*s.game.walk));
        ASSERT_EQ(s.top(), "scene3d.moment");
        EXPECT_EQ(s.on_stack("cockpit"), std::string(where) == "after");
        EXPECT_FALSE(s.on_stack("room.bridge")) << "the bridge waits for the scene";
        ASSERT_TRUE(s.until(200, [&] { return s.top() == "room.bridge"; }))
            << "the ark's bridge comes as the scene ends";
    }
}

TEST(long_ebb_scene3d_moments, a_talk_plays_its_scenes_as_it_opens_as_it_ends_and_after_it) {
    SKIP_WITHOUT_LARGE_FILES();
    moments_game s("talk");
    // The Warden's talk with actions of a test's: a scene over it from its opening, one kept for
    // after it from its opening too, and one over it as it ends.
    {
        const auto bytes = s.game.run.files.read("dialog/warden.json");
        ASSERT_TRUE(bytes);
        auto graph = nlohmann::json::parse(bytes->begin(), bytes->end());
        graph["on_start"].push_back("scene3d:moment");
        graph["on_start"].push_back("scene3d_after:moment");
        graph["on_end"].push_back({{"actions", {"scene3d:moment"}}});
        auto source = std::make_unique<vfs::memory_source>();
        source->add("dialog/warden.json", graph.dump());
        s.game.run.files.mount("scene_actions", std::move(source));
    }
    ASSERT_TRUE(s.game.run.start());
    s.game.walk = std::make_unique<games::headless_run>(*s.game.run.session);
    ASSERT_TRUE(through_the_title(*s.game.walk));
    ASSERT_TRUE(past_the_menu(*s.game.walk));
    ASSERT_TRUE(s.until(5, [&] { return s.top() == "room.bridge"; }));
    // (The talk is had on its own page, as a call would have it.)
    s.game.run.session->screens().pop();
    games::hooks::screen_args args;
    args.numbers["species"] = 5;
    auto page = s.game.run.game->make_named("talk", args);
    ASSERT_NE(page, nullptr);
    s.game.run.session->screens().push(std::move(page));
    ASSERT_TRUE(s.until(5, [&] { return s.top() == "scene3d.moment"; }))
        << "the opening's scene plays as the talk opens";
    EXPECT_TRUE(s.on_stack("talk"));
    ASSERT_TRUE(s.until(200, [&] { return s.top() == "talk"; }));
    EXPECT_EQ(s.var("played"), 1);
    // Talked to its end: the scene its end asked for over it, then the one kept for after it,
    // then what the game's flow opens.
    ASSERT_TRUE(leave_the_talk(*s.game.walk, *s.game.run.session));
    EXPECT_EQ(s.top(), "scene3d.moment");
    EXPECT_TRUE(s.on_stack("talk")) << "the talk ends as the scene does";
    ASSERT_TRUE(s.until(200, [&] { return s.var("played") == 3; }));
    EXPECT_EQ(s.top(), "scene3d.moment");
    EXPECT_FALSE(s.on_stack("talk"));
    ASSERT_TRUE(s.until(200, [&] { return s.top() != "scene3d.moment"; }));
    EXPECT_EQ(s.top(), "cockpit");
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

// ---- the program's arrival at home ------------------------------------------------------------

namespace {

struct arrival_game {
    play game;
    explicit arrival_game(const char* name)
        : game((std::string("starspeed_scene3d_arrival_saves_") + name).c_str()) {
        game.run.more_mods.push_back(arrival_mod());
        game.run.own_scenes = false;
    }
};

/// The place of Harbour in the cluster's file, as the events give a system.
int harbour_of(play& game) {
    auto& world = game.run.game->world();
    const auto systems = games::systems_in_file_order(world);
    for (std::size_t i = 0; i < systems.size(); ++i)
        if (world.get<games::star_system_info>(systems[i]).name == "Harbour")
            return static_cast<int>(i);
    return -1;
}

/// The program's arrival played alone for Harbour: the screen's pictures at `ticks`, whether the
/// ship was at the ark's docking place as its cockpit was cut to, and the tick the scene ended at.
struct arrival_played {
    std::vector<std::uint64_t> pictures;
    bool docked = false;
    int ended = -1;
};
arrival_played play_arrival(const char* name, const std::vector<int>& ticks) {
    arrival_played out;
    arrival_game s(name);
    EXPECT_TRUE(s.game.begin());
    const int harbour = harbour_of(s.game);
    EXPECT_GE(harbour, 0);
    std::string why;
    auto made = s.game.run.game->make_scene3d("home_arrival",
                                              "{\"system\": " + std::to_string(harbour) + "}", why);
    EXPECT_NE(made, nullptr) << why;
    auto* const scene = dynamic_cast<games::scene3d::screen*>(made.get());
    if (!scene)
        return out;
    auto& stack = s.game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(made));
    for (int tick = 0; tick < 2000; ++tick) {
        if (!s.game.run.session->tick() || stack.empty()) {
            out.ended = tick;
            break;
        }
        if (std::ranges::find(ticks, tick) != ticks.end()) {
            const auto& picture = s.game.run.session->draw();
            std::uint64_t h = 1469598103934665603ull;
            for (const auto byte : picture.pixels)
                h = (h ^ byte) * 1099511628211ull;
            out.pictures.push_back(h);
        }
        // (The cockpit is cut to as the ship has come to the mark.)
        const auto& d = scene->scene();
        if (!out.docked && d.viewing_cockpit() >= 0) {
            const int ship = d.bodies().slot_of("ship");
            const int ark = d.bodies().slot_of("sys.second");
            const auto mark = ark >= 0 ? d.bodies().dock_of(ark) : std::nullopt;
            out.docked = ship >= 0 && mark && d.bodies().at(ship) == mark->at;
        }
    }
    return out;
}

/// A copy of the example flight pack, as the launcher runs it (its script flies the raiders), with
/// the subsystems given, and with the models of a docking movie (`models/title.json`, its ships')
/// where `movie`: what an arrival at Haven (its player's people's) and at Gaunt (no one's) show.
std::vector<std::pair<std::string, bool>>
flight_arrivals(const char* name, const std::string& subsystems, bool movie) {
    namespace fs = std::filesystem;
    const auto dir = test_files::temp_root() / (std::string("starspeed_arrival_flight_") + name);
    fs::remove_all(dir);
    fs::create_directories(dir);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", dir / "pack",
             fs::copy_options::recursive);
    if (movie)
        fs::copy_file(dir / "pack/models/ships.json", dir / "pack/models/title.json");
    std::string manifest;
    {
        std::ifstream in(dir / "pack/game.toml");
        manifest.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const auto at = manifest.find("\nsubsystems = ");
    EXPECT_NE(at, std::string::npos);
    if (at != std::string::npos)
        manifest.replace(at + 1, manifest.find('\n', at + 1) - at - 1,
                         "subsystems = " + subsystems);
    std::ofstream(dir / "pack/game.toml", std::ios::trunc) << manifest;
    std::vector<std::pair<std::string, bool>> out;
    {
        long_ebb_run run(dir / "saves", (dir / "pack").string());
        const auto started = run.start();
        EXPECT_TRUE(started) << started.message();
        if (!started || !run.game->begin_new_game(1))
            return out;
        const auto systems = games::systems_in_file_order(run.game->world());
        for (const std::size_t index : {std::size_t{0}, std::size_t{1}}) {
            bool shown_movie = false;
            auto shown = run.game->arrival_screen_of(systems.at(index), shown_movie);
            out.emplace_back(shown ? std::string(shown->name()) : "none", shown_movie);
        }
    }
    fs::remove_all(dir);
    return out;
}
} // namespace

TEST(long_ebb_scene3d_moments, the_programs_arrival_docks_at_the_ark_and_draws_the_same_each_time) {
    SKIP_WITHOUT_LARGE_FILES();
    // (Out of the drive, in to the ark, docked from the side, the cockpit behind the closed doors,
    // the doors half open, open.)
    const std::vector<int> ticks{30, 300, 600, 660, 750, 800};
    const auto first = play_arrival("pictures_a", ticks),
               second = play_arrival("pictures_b", ticks);
    EXPECT_TRUE(first.docked) << "the ship is at the ark's docking place as its cockpit is cut to";
    EXPECT_GT(first.ended, 800);
    EXPECT_LT(first.ended, 900);
    ASSERT_EQ(first.pictures.size(), ticks.size());
    EXPECT_EQ(first.pictures, second.pictures);
    EXPECT_EQ(first.ended, second.ended);
    for (std::size_t i = 1; i < first.pictures.size(); ++i)
        EXPECT_NE(first.pictures[i], first.pictures[i - 1]) << i;
}

TEST(long_ebb_scene3d_moments, an_arrival_at_home_without_fights_is_as_one_elsewhere) {
    using shown = std::vector<std::pair<std::string, bool>>;
    const std::string all = R"(["chart", "travel", "ship", "fights", "trade", "talks"])";
    // With fights and the movie's files: the docking at home, the cockpit elsewhere.
    EXPECT_EQ(flight_arrivals("movie", all, true), (shown{{"docking", true}, {"cockpit", false}}));
    // With fights and no movie: the home's page (as the example pack's journeys end).
    EXPECT_EQ(flight_arrivals("no_movie", all, false),
              (shown{{"system_view", false}, {"cockpit", false}}));
    // Without fights, whatever files the movie would take: home as elsewhere, the cockpit.
    EXPECT_EQ(
        flight_arrivals("no_fights", R"(["chart", "travel", "ship", "trade", "talks"])", true),
        (shown{{"cockpit", false}, {"cockpit", false}}));
}

} // namespace long_ebb_tests
