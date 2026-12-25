// The game's moments a script hears in the Long Ebb as the launcher runs it: each told once, where
// it happens, in the order the documents give; what a script asks for while the drive runs opened
// once the ship is out of it; and a chart a script opened over a cockpit taking the cockpit's ship
// with it on a journey.
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/combat/ship_model.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/ui/ui.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <filesystem>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace long_ebb_tests {
namespace {

/// Writes down, a line each, every moment it hears (with the fields the tests look at), and keeps
/// the lines in its store. With the variable `mod.listener.quiet` at 1 it calls every meeting off,
/// and with `mod.listener.keep_going` at 1 the ending.
constexpr const char* writes_the_moments_down = R"(
    local ss = starspeed
    local seen = {}
    local function put(line) seen[#seen + 1] = line end
    local function yes(b) return b and "yes" or "no" end
    ss.on("game_loaded", function() put("game_loaded") end)
    ss.on("game_saved", function(e) put("game_saved " .. e.checkpoint) end)
    ss.on("before_ending", function(e)
        put("before_ending " .. e.outcome)
        if ss.vars.get("mod.listener.keep_going") == 1 then e.cancelled = true end
    end)
    ss.on("ending_reached", function(e) put("ending_reached " .. e.outcome) end)
    ss.on("chart_opened", function(e) put("chart_opened " .. e.system) end)
    ss.on("chart_closed", function(e) put("chart_closed " .. e.system) end)
    ss.on("journey_chosen", function(e)
        put("journey_chosen " .. e.from .. " " .. e.to .. " " .. e.legs)
    end)
    ss.on("departed", function(e) put("departed " .. e.from .. " " .. e.to) end)
    ss.on("leg_flown", function(e) put("leg_flown " .. e.time) end)
    ss.on("time_passed", function(e) put("time_passed " .. (e.to - e.from)) end)
    ss.on("before_encounter", function(e)
        put("before_encounter")
        if ss.vars.get("mod.listener.quiet") == 1 then e.cancelled = true end
    end)
    ss.on("meeting", function(e) put("meeting " .. e.species .. " " .. yes(e.attacks)) end)
    ss.on("system_reached", function(e) put("system_reached " .. e.system) end)
    ss.on("drive_exit", function(e) put("drive_exit " .. e.system) end)
    ss.on("arrived", function(e)
        put("arrived " .. e.system .. " " .. e.species .. " " .. yes(e.home))
    end)
    ss.on("dock_approach", function(e) put("dock_approach " .. e.system .. " " .. e.body) end)
    ss.on("docked", function(e) put("docked " .. e.system .. " " .. e.body) end)
    ss.on("undocked", function(e) put("undocked " .. e.system .. " " .. e.body) end)
    ss.on("craft_launched", function(e)
        put("craft_launched " .. e.launch_type .. " " .. e.index)
    end)
    ss.on("craft_recalled", function(e)
        put("craft_recalled " .. e.launch_type .. " " .. e.index)
    end)
    ss.on("cockpit_opened", function(e) put("cockpit_opened " .. e.system .. " " .. yes(e.quiet)) end)
    ss.on("ship_destroyed", function(e) put("ship_destroyed " .. e.species) end)
    ss.on("ship_lost", function() put("ship_lost") end)
    ss.on("fight_started", function() put("fight_started") end)
    ss.on("fight_ended", function(e) put("fight_ended " .. e.outcome) end)
    ss.on("before_save", function() ss.store.seen = seen end)
)";

/// What the listener has written down so far.
std::vector<std::string> moments(play& game) {
    game.run.host->events().publish(games::hooks::before_save{});
    std::vector<std::string> out;
    const auto kept = game.run.host->mod_states()->collect();
    if (kept.contains("listener") && kept["listener"].contains("store") &&
        kept["listener"]["store"].contains("seen"))
        for (const auto& line : kept["listener"]["store"]["seen"])
            out.push_back(line.get<std::string>());
    return out;
}

std::string all(const std::vector<std::string>& lines) {
    std::string out;
    for (const auto& line : lines)
        out += line + "; ";
    return out;
}

/// The lines from `from` on.
std::vector<std::string> since(const std::vector<std::string>& lines, std::size_t from) {
    return std::vector<std::string>(lines.begin() + static_cast<std::ptrdiff_t>(from), lines.end());
}

/// Where the first line starting with `start` is (the end if none).
std::size_t first(const std::vector<std::string>& lines, const std::string& start) {
    for (std::size_t i = 0; i < lines.size(); ++i)
        if (lines[i].starts_with(start))
            return i;
    return lines.size();
}

std::size_t count(const std::vector<std::string>& lines, const std::string& start) {
    return static_cast<std::size_t>(
        std::ranges::count_if(lines, [&](const std::string& l) { return l.starts_with(start); }));
}

/// The game begun with the listener, past the Warden's first talk.
struct listened {
    std::filesystem::path root;
    play game;
    explicit listened(const std::string& name)
        : root(test_files::temp_root() / ("starspeed_moments_" + name)),
          game(("starspeed_moments_saves_" + name).c_str()) {
        game.run.more_mods.push_back(script_mod(root, writes_the_moments_down));
    }
    ~listened() { std::filesystem::remove_all(root); }
};

} // namespace

TEST(long_ebb_moments, a_journey_tells_each_of_its_moments_once_and_in_order) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("journey");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    game.vars()["mod.listener.quiet"] = 1; // (no fleet is met on the way)
    const auto before = moments(game).size();
    ASSERT_TRUE(game.fly_to(1)); // (Margin, from Harbour)
    for (int i = 0; i < 400 && !game.at_rest(); ++i)
        game.walk->run_ticks(5);
    game.walk->run_ticks(60);
    const auto told = since(moments(game), before);
    SCOPED_TRACE(all(told));
    // Each once.
    for (const char* once : {"journey_chosen", "departed", "system_reached", "chart_closed",
                             "drive_exit", "arrived", "cockpit_opened"})
        EXPECT_EQ(count(told, once), 1u) << once;
    EXPECT_EQ(count(told, "meeting"), 0u);
    EXPECT_EQ(told.front(), "chart_opened 0") << "the chart the journey is chosen on";
    EXPECT_EQ(count(told, "journey_chosen 0 1 "), 1u);
    EXPECT_EQ(count(told, "departed 0 1"), 1u);
    EXPECT_EQ(count(told, "system_reached 1"), 1u);
    EXPECT_EQ(count(told, "chart_closed 0"), 1u) << "told as the ship sets out from Harbour";
    EXPECT_EQ(count(told, "drive_exit 1"), 1u);
    EXPECT_EQ(count(told, "arrived 1 "), 1u);
    EXPECT_EQ(count(told, "arrived 1 0 no") + count(told, "arrived 1 1 "), 0u)
        << "Margin is a species' own, not the player's";
    EXPECT_EQ(count(told, "cockpit_opened 1 yes"), 1u) << "the Vellid's ships keep the peace";
    // A leg flown tells the time it took, once a leg, as many as the journey has.
    ASSERT_LT(first(told, "journey_chosen"), told.size());
    const auto& chosen = told[first(told, "journey_chosen")];
    const auto legs = std::stoul(chosen.substr(chosen.rfind(' ') + 1));
    EXPECT_GE(legs, 1u);
    EXPECT_EQ(count(told, "leg_flown"), legs);
    EXPECT_EQ(count(told, "time_passed"), legs);
    for (std::size_t i = 0; i < told.size(); ++i)
        if (told[i].starts_with("leg_flown ")) {
            ASSERT_LT(i + 1, told.size());
            EXPECT_EQ(told[i + 1], "time_passed " + told[i].substr(10))
                << "the time of a leg follows it";
        }
    // In order.
    const std::vector<std::string> order{"chart_closed", "journey_chosen", "departed",
                                         "leg_flown",    "system_reached", "drive_exit",
                                         "arrived",      "cockpit_opened"};
    for (std::size_t k = 1; k < order.size(); ++k)
        EXPECT_LT(first(told, order[k - 1]), first(told, order[k]))
            << order[k - 1] << " before " << order[k];
}

TEST(long_ebb_moments, a_meeting_is_told_once_before_any_cockpit_of_it) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("meeting");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    const auto before = moments(game).size();
    // (The Orrow set out to find the tug, at peace with it for the flight: they let it go by.)
    games::common::campaign_view_adapter(*game.run.game).meet_by_force(3);
    ASSERT_TRUE(game.fly_to(5)); // (Shepherd: more than a leg away)
    for (int i = 0; i < 400 && !game.at_rest(); ++i)
        game.walk->run_ticks(5);
    const auto told = since(moments(game), before);
    SCOPED_TRACE(all(told));
    ASSERT_EQ(count(told, "meeting 3 "), 1u);
    EXPECT_EQ(count(told, "before_encounter"), count(told, "meeting"));
    EXPECT_LT(first(told, "before_encounter"), first(told, "meeting"));
    EXPECT_LT(first(told, "departed"), first(told, "meeting"));
    EXPECT_LT(first(told, "leg_flown"), first(told, "meeting"));
    EXPECT_LT(first(told, "meeting"), first(told, "cockpit_opened"))
        << "the meeting comes before the cockpit";
    EXPECT_LT(first(told, "meeting"), first(told, "drive_exit"));
    EXPECT_EQ(count(told, "arrived 5 "), 1u);
    EXPECT_EQ(count(told, "journey_chosen"), 1u);
    EXPECT_EQ(count(told, "departed"), 1u);
}

TEST(long_ebb_moments, what_is_asked_while_the_drive_runs_opens_once_the_ship_is_out_of_it) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto root = test_files::temp_root() / "starspeed_moments_asked_in_drive";
    play game("starspeed_moments_asked_in_drive_saves");
    game.run.more_mods.push_back(script_mod(root, R"(
        local ss = starspeed
        ss.on("departed", function() ss.screen.open("chart") end)
        ss.on("before_encounter", function(e) e.cancelled = true end)
    )"));
    ASSERT_TRUE(game.begin());
    auto chart = game.run.game->make_named("chart", {});
    auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
    ASSERT_NE(map, nullptr);
    game.run.session->screens().push(std::move(chart));
    game.walk->run_ticks(2);
    ASSERT_TRUE(map->select(game.system(1)));
    ASSERT_TRUE(press(*game.walk, "key:return"));
    // In the drive: it waits.
    int in_the_drive = 0;
    for (int t = 0; t < 4000 && !game.at_rest(); t += 5) {
        const auto* const cockpit =
            dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
        if (cockpit && (cockpit->driving() || cockpit->coming_in())) {
            ++in_the_drive;
            EXPECT_EQ(game.run.host->requests()->openings().size(), 1u);
        }
        game.walk->run_ticks(5);
    }
    EXPECT_GT(in_the_drive, 0);
    game.walk->run_ticks(10);
    EXPECT_TRUE(game.run.host->requests()->openings().empty()) << "opened, not dropped";
    const auto names = game.run.session->screens().names();
    ASSERT_GE(names.size(), 2u);
    EXPECT_EQ(std::vector<std::string>(names.end() - 2, names.end()),
              (std::vector<std::string>{"cockpit", "chart"}))
        << "over the cockpit the ship has arrived in, once it stands";
    std::filesystem::remove_all(root);
}

TEST(long_ebb_moments, a_chart_a_script_opens_over_a_cockpit_takes_the_cockpits_ship_on_a_journey) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto root = test_files::temp_root() / "starspeed_moments_chart_over_cockpit";
    play game("starspeed_moments_chart_over_cockpit_saves");
    game.run.more_mods.push_back(script_mod(root, R"(
        local ss = starspeed
        ss.on("before_encounter", function(e) e.cancelled = true end)
    )"));
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    for (int i = 0; i < 400 && !game.at_rest(); ++i)
        game.walk->run_ticks(5);
    auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    ASSERT_FALSE(cockpit->holds_a_fight());
    // The cockpit's ship is worn in it (the game's has not been told yet).
    auto* const flown = const_cast<games::combat::declared_ship*>(cockpit->ship_model().declared());
    ASSERT_NE(flown, nullptr);
    const int worn = flown->hull - 17;
    flown->hull = worn;
    ASSERT_NE(game.view().player_model().declared()->hull, worn);
    const auto cockpits = [&] {
        return std::ranges::count(game.run.session->screens().names(), "cockpit");
    };
    const auto cockpits_before = cockpits();
    game.run.host->requests()->ask(
        {games::hooks::script_request::kind::screen, "chart", 0, {}, {}, -1, "listener", 0});
    game.walk->run_ticks(2);
    auto* const map =
        dynamic_cast<games::screens::starmap_screen*>(game.run.session->screens().top());
    ASSERT_NE(map, nullptr) << "the chart over the cockpit";
    ASSERT_TRUE(map->select(game.system(0)));
    ASSERT_TRUE(press(*game.walk, "key:return"));
    game.walk->run_ticks(10);
    EXPECT_EQ(game.view().player_model().declared()->hull, worn)
        << "the ship the cockpit flew set out, as worn as it was";
    for (int t = 0;
         t < 6000 &&
         !(game.at_rest() &&
           game.run.game->world().get<games::location>(game.player()).system == game.system(0));
         t += 10)
        game.walk->run_ticks(10);
    EXPECT_EQ(cockpits(), cockpits_before) << "the cockpit left is not under the one come to: "
                                           << all(game.run.session->screens().names());
    std::filesystem::remove_all(root);
}

TEST(long_ebb_moments, a_craft_launched_and_recalled_in_a_quiet_cockpit_is_told_once_each) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("craft");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    auto& stack = game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(game.run.game->make_named("cockpit", {}));
    for (int i = 0; i < 400 && !game.at_rest(); ++i)
        game.walk->run_ticks(5);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(stack.top());
    ASSERT_NE(cockpit, nullptr);
    const auto before = moments(game).size();
    press(*game.walk, "key:h");
    game.walk->run_ticks(40);
    const int hornet = cockpit->sim().viewpoint();
    ASSERT_GT(hornet, 1) << "a hornet is out, and flown";
    ASSERT_TRUE(press_with(*game.walk, "key:left_ctrl", "key:r"));
    for (int k = 0; k < 6 && cockpit->sim().viewpoint() != 0; ++k)
        press(*game.walk, "key:space");
    for (int t = 0; t < 3000 && count(since(moments(game), before), "craft_recalled") == 0; t += 20)
        game.walk->run_ticks(20);
    const auto told = since(moments(game), before);
    SCOPED_TRACE(all(told));
    ASSERT_EQ(count(told, "craft_launched"), 1u);
    ASSERT_EQ(count(told, "craft_recalled"), 1u);
    const auto launched = told[first(told, "craft_launched")];
    const auto recalled = told[first(told, "craft_recalled")];
    EXPECT_EQ(launched.substr(15), recalled.substr(15)) << "the same kind and object";
    EXPECT_TRUE(launched.ends_with(" " + std::to_string(hornet)));
    EXPECT_LT(first(told, "craft_launched"), first(told, "craft_recalled"));
}

TEST(long_ebb_moments, docking_at_the_ark_tells_the_approach_the_docking_and_the_leaving) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    listened l("docking");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    games::hooks::screen_args args;
    args.system = game.system(0); // (Harbour, where the ark is)
    auto& stack = game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(game.run.game->make_named("cockpit", args));
    game.walk->run_ticks(5);
    for (int i = 0; i < 400 && !game.at_rest(); ++i)
        game.walk->run_ticks(5);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(stack.top());
    ASSERT_NE(cockpit, nullptr);
    auto& world = wide_world_of(*cockpit);
    int ark = -1;
    for (int i = 1; i < world.count && ark < 0; ++i)
        if (world.dock_place_of(i))
            ark = i;
    ASSERT_GE(ark, 0) << "the ark has a docking place";
    const auto before = moments(game).size();
    // The tug put on the mark, lined up and still: it is held there until it has docked.
    const auto place = *world.dock_place_of(ark);
    auto& tug = world.bodies[0];
    const auto set = [&](std::int64_t back) {
        const auto off = wide::rotate(place.facing, {0, -back * 256, 0});
        tug.at = tug.previous = {static_cast<std::int32_t>(place.at.x + off.x),
                                 static_cast<std::int32_t>(place.at.y + off.y),
                                 static_cast<std::int32_t>(place.at.z + off.z)};
        tug.set_facing(place.facing);
        tug.drift = {}, tug.speed = 0, tug.spin = {};
    };
    for (int t = 0; t < 200 && count(since(moments(game), before), "docked") == 0; ++t) {
        set(0);
        game.walk->run_ticks(1);
    }
    // Let go of the airlock's hold, then far off.
    EXPECT_TRUE(world.release_clamp());
    for (int t = 0; t < 10; ++t) {
        set(40000);
        game.walk->run_ticks(1);
    }
    const auto told = since(moments(game), before);
    SCOPED_TRACE(all(told));
    EXPECT_EQ(told, (std::vector<std::string>{"dock_approach 0 sys.second", "docked 0 sys.second",
                                              "undocked 0 sys.second"}));
}

TEST(long_ebb_moments, the_ending_is_told_before_it_is_made_and_may_be_called_off) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("ending");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    game.vars()["mod.listener.keep_going"] = 1;
    auto before = moments(game).size();
    EXPECT_EQ(game.run.game->make_ending(), nullptr) << "called off: no ending is made";
    auto told = since(moments(game), before);
    ASSERT_EQ(told.size(), 1u) << all(told);
    EXPECT_TRUE(told[0].starts_with("before_ending ")) << told[0];
    EXPECT_GT(told[0].size(), std::string("before_ending ").size()) << "the outcome is named";
    game.vars()["mod.listener.keep_going"] = 0;
    before = moments(game).size();
    EXPECT_NE(game.run.game->make_ending(), nullptr);
    told = since(moments(game), before);
    ASSERT_EQ(told.size(), 2u) << all(told);
    EXPECT_EQ(told[1], "ending_reached " + told[0].substr(std::string("before_ending ").size()));
}

TEST(long_ebb_moments, a_tug_broken_up_tells_it_once_before_the_page_that_follows) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("destroyed");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    auto& stack = game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(game.run.game->make_named("cockpit", {}));
    game.walk->run_ticks(30);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(stack.top());
    ASSERT_NE(cockpit, nullptr);
    const auto before = moments(game).size();
    const_cast<games::combat::declared_ship*>(cockpit->ship_model().declared())->hull = 0;
    for (int t = 0; t < 1000 && game.walk->screen_name() != "destroyed"; t += 10)
        game.walk->run_ticks(10);
    ASSERT_EQ(game.walk->screen_name(), "destroyed");
    game.walk->run_ticks(30);
    EXPECT_EQ(since(moments(game), before), std::vector<std::string>{"ship_destroyed 0"})
        << "no fleet was in the cockpit";
}

TEST(long_ebb_moments, a_tug_left_in_the_pod_tells_the_fights_end_then_the_pod_home) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("pod");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(5)); // (Shepherd)
    auto screen = game.run.game->make_combat(3, 2);
    ASSERT_NE(screen, nullptr);
    auto& stack = game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(screen));
    const auto before = moments(game).size();
    for (int t = 0; t < 70 * 60 && count(since(moments(game), before), "fight_started") == 0;
         t += 5)
        ASSERT_TRUE(game.walk->run_ticks(5));
    ASSERT_EQ(count(since(moments(game), before), "fight_started"), 1u);
    ASSERT_TRUE(press_with(*game.walk, "key:left_shift", "key:escape"));
    for (int t = 0; t < 70 * 150 && count(since(moments(game), before), "ship_lost") == 0; t += 5)
        game.walk->run_ticks(5);
    game.walk->run_ticks(30);
    const auto told = since(moments(game), before);
    SCOPED_TRACE(all(told));
    EXPECT_EQ(count(told, "ship_lost"), 1u);
    EXPECT_EQ(count(told, "fight_ended lost"), 1u);
    EXPECT_EQ(first(told, "fight_ended") + 1, first(told, "ship_lost"))
        << "the fight's end, then the pod home";
    EXPECT_EQ(count(told, "ship_destroyed"), 0u);
}

namespace {

/// Starts the journey from the chart to the system at `index`, with `species` set out to meet the
/// tug on the way.
::testing::AssertionResult depart_to_meet(play& game, int index, int species) {
    games::common::campaign_view_adapter(*game.run.game).meet_by_force(species);
    auto chart = game.run.game->make_named("chart", {});
    auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
    if (!map)
        return ::testing::AssertionFailure() << "no chart";
    game.run.session->screens().push(std::move(chart));
    game.walk->run_ticks(2);
    if (!map->select(game.system(index)) || !press(*game.walk, "key:return"))
        return ::testing::AssertionFailure() << "the drive does not start";
    return ::testing::AssertionSuccess();
}

/// The cockpit on top, if it is a meeting held in the drive.
games::screens::combat_screen* held_in_the_drive(play& game) {
    auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    return cockpit && cockpit->warp_meeting() && cockpit->driving() ? cockpit : nullptr;
}

/// A chart made as a script's request makes it, opened over `cockpit` as the session opens one.
std::unique_ptr<games::ui::screen> chart_opened_over(play& game,
                                                     games::screens::combat_screen& cockpit) {
    render::indexed_renderer renderer{cockpit.layout()};
    auto bindings = games::ui::default_bindings();
    input::input_state input{bindings};
    content::font font;
    games::ui::theme theme;
    games::ui::screen_context ctx{renderer, input, font, theme};
    auto made = game.run.game->make_named("chart", {});
    auto action = cockpit.open_page(ctx, std::move(made));
    return std::move(action.next);
}

bool has_file_dialog(const games::ui::screen* chart) {
    const auto* const map = dynamic_cast<const games::screens::starmap_screen*>(chart);
    return map && map->has_file_dialog();
}

} // namespace

TEST(long_ebb_moments,
     a_chart_a_script_opens_over_a_cockpit_saves_only_where_the_cockpits_own_does) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_moments_chart_dialog_saves");
    ASSERT_TRUE(game.begin());
    // Over a meeting held in the drive, the cockpit's own chart (its key) offers no save: one made
    // there would not keep the journey or the meeting. Neither does one a script opens.
    ASSERT_TRUE(depart_to_meet(game, 3, 2));
    games::screens::combat_screen* held = nullptr;
    for (int t = 0; t < 3000 && !(held = held_in_the_drive(game)); t += 5)
        game.walk->run_ticks(5);
    ASSERT_NE(held, nullptr);
    EXPECT_FALSE(has_file_dialog(chart_opened_over(game, *held).get()));
    // Over a quiet cockpit at rest it does, as the cockpit's own.
    auto& stack = game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(game.run.game->make_named("cockpit", {}));
    game.walk->run_ticks(10);
    auto* const quiet = dynamic_cast<games::screens::combat_screen*>(stack.top());
    ASSERT_NE(quiet, nullptr);
    EXPECT_TRUE(has_file_dialog(chart_opened_over(game, *quiet).get()));
}

TEST(long_ebb_moments, a_hail_that_takes_the_ship_out_of_the_drive_tells_it_out) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("hail_out");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    const auto before = moments(game).size();
    ASSERT_TRUE(depart_to_meet(game, 3, 2));
    for (int t = 0; t < 3000 && !held_in_the_drive(game); t += 5)
        game.walk->run_ticks(5);
    ASSERT_NE(held_in_the_drive(game), nullptr);
    ASSERT_TRUE(press(*game.walk, "key:o")); // (the hail)
    game.walk->run_ticks(10);
    ASSERT_EQ(game.walk->screen_name(), "talk");
    const auto told = since(moments(game), before);
    SCOPED_TRACE(all(told));
    EXPECT_EQ(count(told, "meeting 2 "), 1u);
    EXPECT_EQ(count(told, "drive_exit -1"), 1u) << "out of the drive into the talk";
    EXPECT_LT(first(told, "meeting"), first(told, "drive_exit"));
}

TEST(long_ebb_moments, a_cockpit_begun_at_a_dock_tells_nothing_of_it_until_the_ship_leaves) {
    SKIP_WITHOUT_LARGE_FILES();
    namespace wide = games::combat::wide;
    listened l("dock_start");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    games::hooks::screen_args args;
    args.system = game.system(0);
    auto& stack = game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    auto made = game.run.game->make_named("cockpit", args);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(made.get());
    ASSERT_NE(cockpit, nullptr);
    auto& world = wide_world_of(*cockpit);
    int ark = -1;
    for (int i = 1; i < world.count && ark < 0; ++i)
        if (world.dock_place_of(i))
            ark = i;
    ASSERT_GE(ark, 0);
    const auto place = *world.dock_place_of(ark);
    auto& tug = world.bodies[0];
    const auto set = [&](std::int64_t back) {
        const auto off = wide::rotate(place.facing, {0, -back * 256, 0});
        tug.at = tug.previous = {static_cast<std::int32_t>(place.at.x + off.x),
                                 static_cast<std::int32_t>(place.at.y + off.y),
                                 static_cast<std::int32_t>(place.at.z + off.z)};
        tug.set_facing(place.facing);
        tug.drift = {}, tug.speed = 0, tug.spin = {};
    };
    // (On the mark before the fight is first stepped, as a cockpit begun or loaded there has it.)
    set(0);
    stack.push(std::move(made));
    const auto before = moments(game).size();
    // (Held there through the cockpit's way in, as long as it lasts, and a second besides.)
    for (int t = 0; t < 3000 && !game.at_rest(); ++t) {
        set(0);
        game.walk->run_ticks(1);
    }
    for (int t = 0; t < 70; ++t) {
        set(0);
        game.walk->run_ticks(1);
    }
    EXPECT_TRUE(world.is_docked(ark)) << "it is docked there";
    auto told = since(moments(game), before);
    EXPECT_EQ(count(told, "dock_approach") + count(told, "docked"), 0u) << all(told);
    // It is let go, leaves, and comes in again: told as ever.
    EXPECT_TRUE(world.release_clamp());
    for (int t = 0; t < 10; ++t) {
        set(40000);
        game.walk->run_ticks(1);
    }
    for (int t = 0; t < 200 && count(since(moments(game), before), "docked") == 0; ++t) {
        set(0);
        game.walk->run_ticks(1);
    }
    told = since(moments(game), before);
    SCOPED_TRACE(all(told));
    EXPECT_EQ(count(told, "undocked 0 sys.second"), 1u);
    EXPECT_EQ(count(told, "dock_approach 0 sys.second"), 1u);
    EXPECT_EQ(count(told, "docked 0 sys.second"), 1u);
    EXPECT_LT(first(told, "undocked"), first(told, "dock_approach"));
}

} // namespace long_ebb_tests
