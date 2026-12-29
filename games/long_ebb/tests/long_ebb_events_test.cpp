// The events a script hears in the Long Ebb as the launcher runs it, and what it asks for: a fight
// goes the same whether a script hears it or not, what is asked for in a fight waits for a cockpit
// with no fight on, and the screens are told of.
#include "games/common/combat/ship_shape.h"
#include "games/common/screens/chart_overlay.h"
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_frames.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace long_ebb_tests {
namespace {

ext::found_mod listener(const std::filesystem::path& root, const std::string& source) {
    return script_mod(root, source);
}

/// Hears the fight start and does all a handler may there: it tries to draw (refused), writes its
/// own variables, emits, asks for a screen and a sound.
constexpr const char* hears_the_fight = R"(
    local ss = starspeed
    ss.on("fight_started", function(e)
        local drew = pcall(ss.random, 6)
        ss.vars.set("heard", e.species)
        ss.vars.set("drew", drew and 1 or 0)
        ss.emit("fight", {species = e.species})
        ss.screen.open("chart")
        ss.sound("effect.ui.confirm")
    end)
    ss.on("named:fight", function(e)
        ss.vars.set("emitted", e.species)
        ss.vars.set("drew_after", pcall(ss.random15) and 1 or 0)
    end)
    -- As the cockpit opens, before any shot: what it asks for waits for the fight's end. The pause
    -- menu opened over the fight is told while the fight is on: no number is drawn there either.
    local asked = false
    ss.on("screen_opened", function(e)
        if e.name == "cockpit" and not asked then
            asked = true
            ss.talk.open(2)
        end
        if e.name == "pause_menu" then
            ss.vars.set("paused", 1)
            ss.vars.set("drew_on_pause", pcall(ss.random, 10) and 1 or 0)
        end
    end)
)";

/// What a run of a fight shows: a hash of every fourth tick's picture, the stream at the end, what
/// the listener wrote, and what waits.
struct fight_seen {
    std::vector<std::uint64_t> pictures;
    std::uint64_t stream = 0;
    std::int64_t heard = 0, drew = -1, emitted = 0, drew_after = -1, paused = 0, drew_on_pause = -1;
    std::size_t waiting = 0;
    std::string top;
    bool takes_requests = true;
};

std::uint64_t fnv(const content::image& picture) {
    std::uint64_t h = 1469598103934665603ull;
    for (const auto byte : picture.pixels)
        h = (h ^ byte) * 1099511628211ull;
    return h;
}

fight_seen fly(const std::string& name, bool listening) {
    fight_seen seen;
    const auto root = test_files::temp_root() / ("starspeed_events_" + name);
    long_ebb_run run(root / "saves");
    run.request.species = 2;
    run.request.intro = false;
    if (listening)
        run.more_mods.push_back(listener(root, hears_the_fight));
    const auto started = run.start();
    EXPECT_TRUE(started);
    if (!started)
        return seen;
    const auto recording = input::parse_recording(practice_fight_keys(nullptr), "fight");
    EXPECT_TRUE(recording);
    if (!recording)
        return seen;
    games::headless_run walk(*run.session);
    std::size_t step = 0;
    for (std::uint64_t tick = 0; tick < 400; ++tick) {
        while (step < recording->steps.size() && recording->steps[step].tick == tick)
            walk.feed(recording->steps[step++].event);
        // (The pause menu over the fight, and back.)
        if (tick == 200 || tick == 230)
            walk.feed(key("key:escape", true));
        if (tick == 201 || tick == 231)
            walk.feed(key("key:escape", false));
        if (!walk.tick())
            break;
        if (tick % 4 == 3) // (a picture every fourth tick)
            seen.pictures.push_back(fnv(run.session->draw()));
    }
    seen.stream = run.host->random().state();
    if (const auto* vars = run.game->mod_variables()) {
        const auto read = [&](const char* n, std::int64_t otherwise) {
            const auto at = vars->find(std::string("mod.listener.") + n);
            return at == vars->end() ? otherwise : at->second;
        };
        seen.heard = read("heard", 0);
        seen.drew = read("drew", -1);
        seen.emitted = read("emitted", 0);
        seen.drew_after = read("drew_after", -1);
        seen.paused = read("paused", 0);
        seen.drew_on_pause = read("drew_on_pause", -1);
    }
    seen.waiting = run.host->requests()->openings().size();
    seen.top = std::string(run.session->screens().top()->name());
    seen.takes_requests = run.session->screens().top()->takes_requests();
    std::filesystem::remove_all(root);
    return seen;
}

} // namespace

TEST(long_ebb_events, a_fight_goes_the_same_whether_a_script_hears_it_or_not) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto plain = fly("plain", false);
    const auto heard = fly("heard", true);
    ASSERT_EQ(heard.heard, 2) << "the script heard the fight start";
    EXPECT_EQ(heard.drew, 0) << "and drew no number there";
    EXPECT_EQ(heard.emitted, 2) << "what it emitted was told";
    EXPECT_EQ(heard.drew_after, 0) << "and drew no number either";
    ASSERT_EQ(plain.pictures.size(), heard.pictures.size());
    ASSERT_EQ(plain.pictures.size(), 100u);
    for (std::size_t i = 0; i < plain.pictures.size(); ++i)
        ASSERT_EQ(plain.pictures[i], heard.pictures[i])
            << "the picture of tick " << 4 * i + 4 << " differs";
    EXPECT_EQ(plain.stream, heard.stream) << "the fight's stream is its ships' alone";
    EXPECT_EQ(heard.paused, 1) << "the pause menu was opened over the fight";
    EXPECT_EQ(heard.drew_on_pause, 0) << "and its handler drew no number";
    // What it asked for as the cockpit opened and as the fight started waits: the fight is on from
    // its set-up, and the cockpit takes no requests.
    EXPECT_EQ(heard.top, "cockpit");
    EXPECT_FALSE(heard.takes_requests);
    EXPECT_EQ(heard.waiting, 2u);
}

TEST(long_ebb_events, what_a_script_asks_for_opens_over_a_cockpit_with_no_fight_on) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto root = test_files::temp_root() / "starspeed_events_quiet";
    long_ebb_run run(root / "saves");
    run.request.intro = false;
    // (What is opened is the listener's alone: the game's own scenes, one asked for as a game
    // begins, are left out.)
    run.own_scenes = false;
    run.more_mods.push_back(listener(root, R"(
        local ss = starspeed
        local seen, asked = {}, false
        ss.on("screen_opened", function(e)
            seen[#seen + 1] = e.name .. (e.resumed and " resumed" or "")
            if e.name == "cockpit" and not asked then
                asked = true
                ss.screen.open("chart")
            end
        end)
        ss.on("screen_closed", function(e) seen[#seen + 1] = "closed " .. e.name end)
        ss.on("before_save", function() ss.store.seen = seen end)
    )"));
    ASSERT_TRUE(run.start());
    games::headless_run walk(*run.session);
    ASSERT_TRUE(walk.run_ticks(2));
    ASSERT_NE(run.game->start_new_game(1), nullptr);
    run.host->requests()->drop_openings(); // (the ark's bridge, asked for as a game begins)
    // A cockpit in open space, quiet: the chart asked for as it opened is put over it at the end of
    // that tick.
    auto& stack = run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(run.game->make_named("cockpit", {}));
    ASSERT_TRUE(walk.run_ticks(1));
    EXPECT_EQ(stack.names(), (std::vector<std::string>{"cockpit", "chart"}));
    EXPECT_FALSE(run.host->requests()->openings_waiting());
    ASSERT_NE(run.host->mod_states(), nullptr);
    run.host->events().publish(games::hooks::before_save{});
    const auto kept = run.host->mod_states()->collect();
    ASSERT_TRUE(kept.contains("listener")) << kept.dump();
    std::vector<std::string> told;
    for (const auto& line : kept["listener"]["store"]["seen"])
        told.push_back(line.get<std::string>());
    ASSERT_GE(told.size(), 3u) << kept.dump();
    // (The menus before the game are told too; then what the test put aside and opened.)
    EXPECT_EQ(told.front(), "main_menu") << kept.dump();
    EXPECT_EQ(std::vector<std::string>(told.end() - 2, told.end()),
              (std::vector<std::string>{"cockpit", "chart"}));
    std::filesystem::remove_all(root);
}

} // namespace long_ebb_tests

namespace long_ebb_tests {

TEST(long_ebb_events,
     what_a_script_asks_for_opens_over_a_station_cockpit_whose_ships_keep_the_peace) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(test_files::temp_root() / "starspeed_events_peace");
    run.request.intro = false;
    run.own_scenes = false; // (as above)
    ASSERT_TRUE(run.start());
    games::headless_run walk(*run.session);
    ASSERT_TRUE(walk.run_ticks(2));
    ASSERT_NE(run.game->start_new_game(1), nullptr);
    run.host->requests()->drop_openings(); // (the ark's bridge, asked for as a game begins)
    // The cockpit an arrival finds at a system with another species' ships in sight, at peace.
    games::hooks::screen_args args;
    for (const auto [entity, info] : run.game->world().view<games::star_system_info>().each())
        if (games::is_alien(info.species) && args.system == entt::null) {
            args.system = entity;
            args.numbers["species"] = info.species;
        }
    ASSERT_TRUE(args.system != entt::null);
    args.numbers["approach"] = 1;
    auto& stack = run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(run.game->make_named("cockpit", args));
    ASSERT_TRUE(walk.run_ticks(60));
    ASSERT_EQ(stack.names(), std::vector<std::string>{"cockpit"});
    EXPECT_FALSE(stack.top()->holds_a_fight()) << "ships that keep the peace are no fight";
    EXPECT_FALSE(run.host->requests()->fight_on());
    run.host->requests()->ask(
        {games::hooks::script_request::kind::screen, "chart", 0, {}, {}, -1, "m", 0});
    ASSERT_TRUE(walk.run_ticks(2));
    EXPECT_EQ(stack.names(), (std::vector<std::string>{"cockpit", "chart"}))
        << "the chart is opened over it, as a page is";
    EXPECT_FALSE(run.host->requests()->openings_waiting());
}

} // namespace long_ebb_tests

namespace long_ebb_tests {
namespace {

/// Hears how a fight ends, and draws there.
constexpr const char* hears_only_the_end = R"(
    local ss = starspeed
    ss.on("fight_started", function() ss.vars.set("started", 1) end)
    ss.on("fight_ended", function(e)
        ss.vars.set("ended", e.won and 2 or 1)
        ss.vars.set("ended_drew", pcall(ss.random, 6) and 1 or 0)
    end)
)";
/// The same, and it asks for a chart as the cockpit opens.
const std::string hears_the_end = std::string(hears_only_the_end) + R"(
    local asked = false
    ss.on("screen_opened", function(e)
        if e.name == "cockpit" and not asked then
            asked = true
            ss.screen.open("chart")
        end
    end)
)";

/// The Long Ebb's fight against the species 2, as the launcher's `--fight 2` opens it, with that
/// script, until the shooting has begun.
struct ending_fight {
    std::filesystem::path root;
    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    explicit ending_fight(const std::string& name)
        : root(test_files::temp_root() / ("starspeed_events_end_" + name)), run(root / "saves") {
        run.request.species = 2;
        run.request.intro = false;
        run.more_mods.push_back(script_mod(root, hears_the_end));
    }
    ~ending_fight() { std::filesystem::remove_all(root); }
    std::int64_t var(const char* name) const {
        const auto* vars = run.game->mod_variables();
        const auto at = vars ? vars->find(std::string("mod.listener.") + name) : vars->end();
        return vars && at != vars->end() ? at->second : 0;
    }
    ::testing::AssertionResult start() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        for (int tick = 0; tick < 2000 && var("started") == 0; ++tick)
            walk->tick();
        return var("started") == 1 ? ::testing::AssertionSuccess()
                                   : ::testing::AssertionFailure() << "no shot is fired";
    }
    games::screens::combat_screen* cockpit() const {
        for (std::size_t i = 0; i < run.session->screens().size(); ++i)
            if (auto* c =
                    dynamic_cast<games::screens::combat_screen*>(run.session->screens().at(i)))
                return c;
        return nullptr;
    }
    /// Runs until the end is told (at most `ticks`).
    bool until_ended(int ticks) {
        for (int tick = 0; tick < ticks && var("ended") == 0; ++tick)
            if (!walk->tick())
                break;
        return var("ended") != 0;
    }
};

} // namespace

TEST(long_ebb_events, a_scripts_timer_opens_its_page_and_moves_the_ship_and_counts_only_in_flight) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto root = test_files::temp_root() / "starspeed_events_timer";
    long_ebb_run run(root / "saves");
    run.request.intro = false;
    run.own_scenes = false;
    run.more_mods.push_back(listener(root, R"(
        local ss = starspeed
        ss.page("log", function(value) return {title = "Log " .. value.day, lines = {"A line"}} end)
        ss.on("cockpit_opened", function(e)
            if ss.vars.get("mod.listener.begun") ~= 1 then
                ss.vars.set("begun", 1)
                ss.timer.start("page", 20)
                ss.timer.start("stopped", 5)
                ss.timer.stop("stopped")
            end
        end)
        ss.on("flight_frame", function(e) ss.vars.set("frames", e.frame) end)
        ss.on("timer_ended", function(e)
            ss.vars.set("ended_" .. e.name, 1)
            if e.name == "page" then
                ss.page_open("log", {day = 4})
                ss.timer.start("move", 40)
            elseif e.name == "move" then
                ss.vars.set("marked", ss.chart_mark(2, {text = "HAUNTED", colour = 12, ring = 8}) and 1 or 0)
                ss.vars.set("no_such", ss.chart_mark(999, {text = "X"}) and 1 or 0)
                ss.ship_move(2)
            end
        end)
        ss.on("arrived", function(e) ss.vars.set("arrived", e.system) end)
    )"));
    ASSERT_TRUE(run.start());
    games::headless_run walk(*run.session);
    ASSERT_TRUE(walk.run_ticks(2));
    ASSERT_NE(run.game->start_new_game(1), nullptr);
    run.host->requests()->drop_openings(); // (the ark's bridge, asked for as a game begins)
    auto& stack = run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(run.game->make_named("cockpit", {}));
    const auto var = [&](const std::string& name) {
        const auto* const vars = run.game->mod_variables();
        const auto at = vars->find(name);
        return at == vars->end() ? std::int64_t{-1} : at->second;
    };
    (*run.game->mod_variables())["mod_timer.listener.damaged"] =
        std::numeric_limits<std::int64_t>::min();
    for (int tick = 0; tick < 200 && stack.top()->name() == "cockpit"; ++tick)
        walk.run_ticks(1);
    ASSERT_EQ(stack.top()->name(), "mod.listener.log");
    EXPECT_EQ(var("mod.listener.ended_page"), 1);
    EXPECT_EQ(var("mod.listener.ended_stopped"), -1);
    EXPECT_EQ(var("mod.listener.ended_damaged"), 1)
        << "a time no timer has is one that has run out";
    EXPECT_GT(var("mod.listener.frames"), 0);
    // Under the page the cockpit does not fly, and the timer the handler started stands.
    walk.run_ticks(1);
    const auto left = var("mod_timer.listener.move");
    walk.run_ticks(100);
    EXPECT_GT(left, 0);
    EXPECT_EQ(var("mod_timer.listener.move"), left);
    press(walk, "key:escape");
    for (int tick = 0; tick < 400 && var("mod.listener.arrived") < 0; ++tick)
        walk.run_ticks(1);
    EXPECT_EQ(var("mod.listener.marked"), 1);
    EXPECT_EQ(var("mod.listener.no_such"), 0);
    EXPECT_EQ(var("mod.listener.arrived"), 2);
    const auto& world = run.game->world();
    for (const auto player : world.view<const games::player_tag, const games::location>()) {
        EXPECT_EQ(
            world.get<games::star_system_info>(world.get<games::location>(player).system).index, 2);
    }
    EXPECT_EQ(stack.names().size(), 1u) << "the screens there were are gone";
    // The mark is over the chart, and in a saved game.
    games::screens::chart_overlay overlay;
    run.game->add_script_marks(overlay);
    ASSERT_EQ(overlay.marks.size(), 1u);
    EXPECT_EQ(overlay.marks[0].text, "HAUNTED");
    EXPECT_EQ(overlay.marks[0].ring, 8);
    const auto file = run.game->save_file_named("marked");
    ASSERT_TRUE(run.game->save_to(file));
    run.game->mark_on_chart("listener", 2, std::nullopt);
    ASSERT_TRUE(run.game->load_from(file));
    games::screens::chart_overlay loaded;
    run.game->add_script_marks(loaded);
    EXPECT_EQ(loaded.marks.size(), 1u);
    // (Words a damaged saved game holds are cut to what a mark may have.)
    (*run.game->mod_texts())["mod_mark.listener.2"] = "999 -5 x 1 A\nB" + std::string(5000, 'C');
    games::screens::chart_overlay damaged;
    run.game->add_script_marks(damaged);
    ASSERT_EQ(damaged.marks.size(), 1u);
    EXPECT_EQ(damaged.marks[0].colour, 255);
    EXPECT_EQ(damaged.marks[0].ring, 0);
    EXPECT_EQ(damaged.marks[0].text, "AB" + std::string(37, 'C'));
    std::filesystem::remove_all(root);
}

TEST(long_ebb_events, a_room_seeded_from_the_game_plays_other_numbers_in_another_game) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto root = test_files::temp_root() / "starspeed_events_room_seed";
    long_ebb_run run(root / "saves");
    run.request.intro = false;
    run.own_scenes = false;
    run.more_mods.push_back(listener(root, R"(
        for name, seed in starspeed.sorted_pairs{own = 7, dealt = "game"} do
            starspeed.room(name, {set = false, seed = seed}, function(r, args)
                r.set_var("got", r.random(30000))
                r.wait(1000)
            end)
        end
    )"));
    ASSERT_TRUE(run.start());
    games::headless_run walk(*run.session);
    ASSERT_TRUE(walk.run_ticks(2));
    // What the first entry of the room `name` deals in a game whose numbers stand at `seed`.
    const auto dealt = [&](const std::string& name, std::uint32_t seed) -> std::int64_t {
        if (!run.game->start_new_game(1))
            return -1;
        run.host->requests()->drop_openings();
        run.host->random().seed(seed);
        std::string why;
        auto room = run.game->make_room(name, "", why);
        EXPECT_TRUE(room) << why;
        if (!room)
            return -1;
        auto& stack = run.session->screens();
        while (!stack.empty())
            stack.pop();
        stack.push(std::move(room));
        walk.run_ticks(5);
        const auto* const vars = run.game->mod_variables();
        const auto at = vars->find("room." + name + ".got");
        return at == vars->end() ? -1 : at->second;
    };
    EXPECT_GE(dealt("dealt", 11), 0);
    EXPECT_EQ(dealt("dealt", 11), dealt("dealt", 11));
    EXPECT_NE(dealt("dealt", 11), dealt("dealt", 12));
    EXPECT_EQ(dealt("own", 11), dealt("own", 12));
    std::filesystem::remove_all(root);
}

TEST(long_ebb_events, a_line_said_at_once_shows_in_a_practice_fight_and_is_not_kept) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto root = test_files::temp_root() / "starspeed_events_practice_line";
    long_ebb_run run(root / "saves");
    run.request.species = 2;
    run.request.intro = false;
    run.more_mods.push_back(listener(root, R"(
        local ss = starspeed
        ss.on("fight_started", function() ss.notice("LEFT TO WAIT") end)
        ss.on("screen_opened", function(e)
            if e.name == "pause_menu" then
                ss.log("now " .. tostring(ss.notice("SAID AT ONCE", {now = true})))
            end
        end)
    )"));
    ASSERT_TRUE(run.start());
    games::headless_run walk(*run.session);
    const games::screens::combat_screen* cockpit = nullptr;
    bool waited = false;
    for (int tick = 0; tick < 2000 && !waited; ++tick) {
        ASSERT_TRUE(walk.tick());
        cockpit = dynamic_cast<const games::screens::combat_screen*>(run.session->screens().top());
        waited = cockpit && cockpit->banner() == "LEFT TO WAIT";
    }
    ASSERT_TRUE(waited);
    press(walk, "key:escape");
    EXPECT_EQ(cockpit->banner(), "SAID AT ONCE");
    const auto* const texts = run.game->mod_texts();
    EXPECT_FALSE(texts && texts->contains("call.notices"));
    std::filesystem::remove_all(root);
}

TEST(long_ebb_events, the_handler_of_a_fight_won_draws_as_the_fight_ends) {
    SKIP_WITHOUT_LARGE_FILES();
    ending_fight f("won");
    ASSERT_TRUE(f.start());
    f.walk->run_ticks(30);
    ASSERT_TRUE(f.cockpit()->holds_a_fight()) << "the shooting has begun";
    ASSERT_EQ(f.run.host->requests()->openings().size(), 1u) << "what was asked waits";
    auto* const cockpit = f.cockpit();
    ASSERT_NE(cockpit, nullptr);
    auto& world = wide_world_of(*cockpit);
    for (int i = 2; i < world.count; ++i)
        if (const auto& o = world.bodies[static_cast<std::size_t>(i)];
            o.category == 5 && o.owner == 2 && o.state() != 0)
            world.remove(i);
    ASSERT_TRUE(f.until_ended(3000));
    EXPECT_EQ(f.var("ended"), 2);
    EXPECT_EQ(f.var("ended_drew"), 1) << "the fight is over as its end is told";
}

TEST(long_ebb_events, the_handler_of_a_fight_left_in_the_pod_draws_as_the_fight_ends) {
    SKIP_WITHOUT_LARGE_FILES();
    // (In a game, where the pod has a home to go to: a fleet of the Orrow fights the tug at once,
    // and the pilot leaves it in the pod once they have opened fire.)
    const auto root = test_files::temp_root() / "starspeed_events_end_pod";
    play game("starspeed_events_end_pod_saves");
    game.run.more_mods.push_back(script_mod(root, hears_only_the_end));
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(5)); // (Shepherd)
    const auto var = [&](const char* name) {
        return game.var(std::string("mod.listener.") + name);
    };
    auto screen = game.run.game->make_combat(3, 2);
    ASSERT_NE(screen, nullptr);
    // (Alone: the cockpit at Shepherd, with the Sesh's ships in sight, would hold a fight of its
    // own under it.)
    auto& stack = game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(screen));
    for (int tick = 0; tick < 70 * 60 && var("started") == 0; tick += 5)
        ASSERT_TRUE(game.walk->run_ticks(5));
    std::string names;
    for (const auto& n : game.run.session->screens().names())
        names += n + " ";
    ASSERT_EQ(var("started"), 1) << "no shot is fired; on display: " << names;
    ASSERT_TRUE(press_with(*game.walk, "key:left_shift", "key:escape"));
    for (int tick = 0; tick < 70 * 150 && var("ended") == 0; tick += 5)
        game.walk->run_ticks(5);
    EXPECT_EQ(var("ended"), 1);
    EXPECT_EQ(var("ended_drew"), 1) << "the fight is over as its end is told";
    std::filesystem::remove_all(root);
}

TEST(long_ebb_events, nothing_asked_for_opens_over_the_chart_a_fights_cockpit_opens) {
    SKIP_WITHOUT_LARGE_FILES();
    ending_fight f("navigate");
    ASSERT_TRUE(f.start());
    ASSERT_EQ(f.run.host->requests()->openings().size(), 1u);
    ASSERT_TRUE(press(*f.walk, "key:n"));
    f.walk->run_ticks(10);
    ASSERT_EQ(f.walk->screen_name(), "chart") << "the chart over the fight";
    ASSERT_TRUE(f.cockpit()->holds_a_fight());
    f.walk->run_ticks(30);
    const auto names = f.run.session->screens().names();
    ASSERT_GE(names.size(), 2u);
    EXPECT_EQ(std::vector<std::string>(names.end() - 2, names.end()),
              (std::vector<std::string>{"cockpit", "chart"}));
    EXPECT_EQ(f.run.host->requests()->openings().size(), 1u) << "it waits for the fight's end";
}

} // namespace long_ebb_tests

namespace long_ebb_tests {
namespace {

/// Tries to draw as the pause menu opens, and asks for a chart there.
constexpr const char* pauses_in_the_countdown = R"(
    local ss = starspeed
    ss.on("screen_opened", function(e)
        if e.name == "pause_menu" then
            ss.vars.set("paused", 1)
            ss.vars.set("drew_on_pause", pcall(ss.random, 10) and 1 or 0)
            ss.screen.open("chart")
        end
    end)
)";

/// What the countdown at Anvil showed.
struct countdown_seen {
    std::vector<std::uint64_t> pictures;
    std::uint64_t stream = 0;
    bool fight_in_countdown = false, fight_after_stop = true;
    std::size_t waiting_in_countdown = 0;
    std::vector<std::string> on_display_in_countdown, on_display_after_stop;
    std::int64_t paused = 0, drew_on_pause = -1;
};

/// Flies to Anvil (the Orrow, who have no treaty), and moves off in the cockpit there, so that the
/// fleet warns the tug off and counts down; pauses and goes on in the countdown; then lets the
/// throttle go, so that the tug stops and the countdown is called off.
countdown_seen countdown_at_anvil(const std::string& name, bool listening) {
    countdown_seen seen;
    const auto root = test_files::temp_root() / ("starspeed_events_countdown_" + name);
    play game(("starspeed_events_countdown_saves_" + name).c_str());
    if (listening)
        game.run.more_mods.push_back(script_mod(root, pauses_in_the_countdown));
    EXPECT_TRUE(game.begin());
    EXPECT_TRUE(game.fly_to(3));
    for (int i = 0; i < 400 && !game.at_rest(); ++i)
        game.walk->run_ticks(5);
    auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    EXPECT_NE(cockpit, nullptr);
    if (!cockpit)
        return seen;
    const auto picture = [&] { seen.pictures.push_back(fnv(game.run.session->draw())); };
    game.walk->feed(key("key:w", true));
    for (int t = 0; t < 300 && cockpit->sim().status().phase != 1; ++t)
        game.walk->tick();
    EXPECT_EQ(cockpit->sim().status().phase, 1) << "the fleet warns the tug off";
    picture();
    // The pause menu, over the countdown, and back.
    game.walk->feed(key("key:escape", true));
    game.walk->tick();
    game.walk->feed(key("key:escape", false));
    game.walk->run_ticks(10);
    seen.fight_in_countdown = game.run.host->requests()->fight_on();
    seen.waiting_in_countdown = game.run.host->requests()->openings().size();
    seen.on_display_in_countdown = game.run.session->screens().names();
    picture();
    game.walk->feed(key("key:escape", true));
    game.walk->tick();
    game.walk->feed(key("key:escape", false));
    for (int t = 0; t < 12; ++t) {
        game.walk->run_ticks(1);
        picture();
    }
    seen.stream = game.run.host->random().state();
    // The throttle let go: the tug stops, and the fleet calls the countdown off.
    game.walk->feed(key("key:w", false));
    for (int t = 0; t < 400 && cockpit->sim().status().phase != 0; ++t)
        game.walk->tick();
    game.walk->run_ticks(2);
    seen.fight_after_stop = game.run.host->requests()->fight_on();
    seen.on_display_after_stop = game.run.session->screens().names();
    seen.paused = game.var("mod.listener.paused");
    seen.drew_on_pause = listening ? game.var("mod.listener.drew_on_pause") : -1;
    std::filesystem::remove_all(root);
    return seen;
}

} // namespace

TEST(long_ebb_events, the_countdown_after_a_fleets_warning_is_a_fight) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto plain = countdown_at_anvil("plain", false);
    const auto heard = countdown_at_anvil("heard", true);
    EXPECT_EQ(heard.paused, 1) << "the pause menu was opened in the countdown";
    EXPECT_TRUE(heard.fight_in_countdown) << "the countdown is a fight";
    EXPECT_EQ(heard.drew_on_pause, 0) << "the handler drew no number";
    EXPECT_EQ(heard.waiting_in_countdown, 1u) << "what it asked for waits";
    EXPECT_EQ(heard.on_display_in_countdown.back(), "pause_menu");
    EXPECT_EQ(std::ranges::count(heard.on_display_in_countdown, "chart"),
              std::ranges::count(plain.on_display_in_countdown, "chart"))
        << "no chart is opened over the countdown";
    EXPECT_EQ(plain.pictures, heard.pictures);
    EXPECT_EQ(plain.stream, heard.stream) << "the fight goes the same with the listener";
    // Stopped, the tug is at peace with the fleet again: what was asked is opened.
    EXPECT_FALSE(heard.fight_after_stop);
    EXPECT_EQ(heard.on_display_after_stop.back(), "chart");
    EXPECT_EQ(plain.on_display_after_stop.back(), "cockpit");
}

} // namespace long_ebb_tests

namespace long_ebb_tests {
namespace {

/// Draws as the fight ends, as much as it likes.
constexpr const char* draws_at_the_end = R"(
    local ss = starspeed
    ss.on("fight_ended", function()
        for i = 1, 20 do pcall(ss.random, 100) end
        ss.vars.set("ended", 1)
        ss.vars.set("escape_cost_seen", ss.vars.get("escape_cost"))
    end)
)";

/// Flies to Shepherd, where the Orrow's fleet opens fire, and escapes the fight by the emergency
/// spindrive (a system chosen on the chart over the fight, Return with an Alt held); the ship as
/// its ten hits of the escape leave it. With the listener, the escape's cost as its handler of the
/// fight's end saw it, against the cost before the escape, goes to `seen`.
std::string escape_by_the_emergency_drive(const std::string& name, bool listening,
                                          std::pair<std::int64_t, std::int64_t>* seen = nullptr) {
    const auto root = test_files::temp_root() / ("starspeed_events_emergency_" + name);
    play game(("starspeed_events_emergency_saves_" + name).c_str());
    if (listening)
        game.run.more_mods.push_back(script_mod(root, draws_at_the_end));
    EXPECT_TRUE(game.begin());
    EXPECT_TRUE(game.fly_to(5));
    auto screen = game.run.game->make_combat(3, 2);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    EXPECT_NE(cockpit, nullptr);
    if (!cockpit)
        return {};
    auto& stack = game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(screen));
    game.walk->run_ticks(60);
    EXPECT_TRUE(cockpit->holds_a_fight());
    EXPECT_TRUE(press(*game.walk, "key:n"));
    auto* const map = dynamic_cast<games::screens::starmap_screen*>(stack.top());
    EXPECT_NE(map, nullptr) << "the chart over the fight";
    if (!map)
        return {};
    EXPECT_TRUE(map->select(game.system(6)));
    const auto cost_before = game.var("escape_cost");
    game.walk->feed(key("key:left_alt", true));
    game.walk->run_ticks(1);
    press(*game.walk, "key:return");
    game.walk->feed(key("key:left_alt", false));
    game.walk->run_ticks(10);
    if (listening) {
        EXPECT_EQ(game.var("mod.listener.ended"), 1) << "the end was told";
        if (seen)
            *seen = {cost_before, game.var("mod.listener.escape_cost_seen")};
    }
    std::filesystem::remove_all(root);
    const auto* const ship = cockpit->ship_model().declared();
    EXPECT_NE(ship, nullptr);
    return ship ? games::combat::write_ship(*ship) : std::string();
}

} // namespace

TEST(long_ebb_events, the_emergency_drives_damage_is_the_same_whatever_the_fights_end_draws) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto plain = escape_by_the_emergency_drive("plain", false);
    std::pair<std::int64_t, std::int64_t> cost;
    const auto heard = escape_by_the_emergency_drive("heard", true, &cost);
    ASSERT_FALSE(plain.empty());
    EXPECT_EQ(plain, heard) << "the parts the escape breaks are the same with the listener";
    // (The tug's plating takes the Long Ebb's ten hits whatever is drawn: that the escape is done
    // before its end is told, whose handlers may draw, is seen by what the escape costs.)
    EXPECT_EQ(cost.second, cost.first + 6) << "the escape, its damage drawn, came before the end";
}

} // namespace long_ebb_tests
