// What a script hears in the Long Ebb of talks, trade, mining, the ship's parts and hold, the
// standings and the systems: each change told once, by what made it, in order, and nothing of
// what a saved game is loaded with.
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/combat/ship_model.h"
#include "games/common/ui/ui.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <filesystem>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace long_ebb_tests {
namespace {

/// Writes down, a line each, what it hears, and keeps the lines in its store.
constexpr const char* writes_the_changes_down = R"(
    local ss = starspeed
    local seen = {}
    local function put(line) seen[#seen + 1] = line end
    local function yes(b) return b and "yes" or "no" end
    ss.on("game_loaded", function() put("game_loaded") end)
    ss.on("talk_closed", function(e) put("talk_closed " .. e.species) end)
    ss.on("fight_started", function() put("fight_started") end)
    ss.on("fight_ended", function(e) put("fight_ended " .. e.outcome) end)
    ss.on("talk_left", function(e) put("talk_left " .. e.species .. " " .. e.state) end)
    ss.on("trade_opened", function(e) put("trade_opened " .. e.species) end)
    ss.on("trade_closed", function(e) put("trade_closed " .. e.species) end)
    ss.on("trade_completed", function(e) put("trade_completed " .. e.species) end)
    ss.on("trade_refused", function(e)
        put("trade_refused " .. e.species .. " [" .. e.item .. "] " .. e.why)
    end)
    ss.on("deposit_mined", function(e) put("deposit_mined " .. e.system) end)
    ss.on("mining_failed", function(e) put("mining_failed " .. e.system .. " " .. e.result) end)
    ss.on("hold_changed", function(e)
        put("hold_changed " .. e.item .. " " .. e.delta .. " " .. e.why)
    end)
    ss.on("part_fitted", function(e)
        put("part_fitted " .. e.bay .. " " .. e.socket .. " " .. e.part)
    end)
    ss.on("part_removed", function(e)
        put("part_removed " .. e.bay .. " " .. e.socket .. " " .. e.part)
    end)
    ss.on("standing_changed", function(e)
        put("standing_changed " .. e.species .. " " .. e.old .. " " .. e.new)
    end)
    ss.on("base_beaten", function(e)
        put("base_beaten " .. e.system .. " " .. e.species .. " " .. yes(e.spared))
    end)
    ss.on("system_changed", function(e)
        put("system_changed " .. e.system .. " " .. e.field .. " " .. yes(e.declared) .. " " ..
            e.old .. " " .. e.new)
    end)
    ss.on("before_save", function() ss.store.seen = seen end)
)";

/// What the listener has written down so far.
std::vector<std::string> heard(play& game) {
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

std::vector<std::string> since(const std::vector<std::string>& lines, std::size_t from) {
    return std::vector<std::string>(lines.begin() + static_cast<std::ptrdiff_t>(from), lines.end());
}

/// Those of the lines that start with one of `starts`.
std::vector<std::string> only(const std::vector<std::string>& lines,
                              const std::vector<std::string>& starts) {
    std::vector<std::string> out;
    for (const auto& line : lines)
        if (std::ranges::any_of(starts, [&](const std::string& s) { return line.starts_with(s); }))
            out.push_back(line);
    return out;
}

std::size_t count(const std::vector<std::string>& lines, const std::string& start) {
    return static_cast<std::size_t>(
        std::ranges::count_if(lines, [&](const std::string& l) { return l.starts_with(start); }));
}

void set_held(play& game, const char* id, int count) {
    auto& cargo = game.run.game->world().get<games::trade::ship_cargo>(game.player());
    cargo.goods.add(game.item(id), count - cargo.goods.count(game.item(id)));
}

/// The game begun with the listener, past the Warden's first talk.
struct listened {
    std::filesystem::path root;
    play game;
    explicit listened(const std::string& name)
        : root(test_files::temp_root() / ("starspeed_world_events_" + name)),
          game(("starspeed_world_events_saves_" + name).c_str()) {
        game.run.more_mods.push_back(script_mod(root, writes_the_changes_down));
    }
    ~listened() { std::filesystem::remove_all(root); }
};

/// The bay and the socket of the first socket of the tug that holds a part.
std::pair<int, int> first_fitted(const games::combat::declared_ship& ship) {
    for (std::size_t b = 0; b < ship.bays.size(); ++b)
        for (std::size_t s = 0; s < ship.bays[b].size(); ++s)
            if (ship.bays[b][s].part >= 0)
                return {static_cast<int>(b), static_cast<int>(s)};
    return {-1, -1};
}

} // namespace

TEST(long_ebb_world_events, a_talk_ended_tells_its_end_and_one_left_tells_where_it_was_left) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("talk_left");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    auto told = heard(game);
    EXPECT_EQ(count(told, "talk_closed 5"), 1u) << all(told);
    EXPECT_EQ(count(told, "talk_left"), 0u) << "the Warden's first talk was talked to its end";
    const auto before = told.size();
    ASSERT_NE(game.talk_with(3), nullptr);
    const auto state = game.state();
    ASSERT_FALSE(state.empty());
    // A page over the talk takes the ship away: the talk leaves the screens unended.
    auto& stack = game.run.session->screens();
    ASSERT_TRUE(stack.apply(games::ui::screen_action::restart(game.run.game->make_named("chart", {}))));
    game.walk->run_ticks(5);
    told = since(heard(game), before);
    EXPECT_EQ(only(told, {"talk_"}), (std::vector<std::string>{"talk_left 3 " + state}))
        << all(told);
}

TEST(long_ebb_world_events, a_deal_tells_the_page_the_deal_and_the_hold_once_each_in_order) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("trade");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    set_held(game, "scoop_pod", 1);
    game.take_off("cell_stack", 1);
    game.walk->run_ticks(2);
    auto before = heard(game).size();
    ASSERT_TRUE(game.deal(2, "", {"cell_stack"}, {"scoop_pod"}));
    auto told = since(heard(game), before);
    EXPECT_EQ(only(told, {"trade_", "hold_changed", "part_"}),
              (std::vector<std::string>{"trade_opened 2", "trade_completed 2",
                                        "hold_changed cell_stack -1 trade",
                                        "hold_changed scoop_pod 1 trade", "trade_closed 2"}))
        << all(told);
    // A deal asked for with nothing offered is turned down, and told so; the hold is as it was.
    before = heard(game).size();
    EXPECT_FALSE(game.deal(2, "", {}, {"scoop_pod"}));
    told = since(heard(game), before);
    EXPECT_EQ(only(told, {"trade_", "hold_changed"}),
              (std::vector<std::string>{"trade_opened 2", "trade_refused 2 [] deal",
                                        "trade_closed 2"}))
        << all(told);
}

TEST(long_ebb_world_events, mining_tells_the_deposit_then_the_hold_and_a_failure_its_reason) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("mining");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    auto& world = game.run.game->world();
    world.get<games::location>(game.player()).system = game.system(6); // (Lowwater: deposits)
    world.get<games::star_system_info>(game.system(6)).trailer[1] = 1;
    world.get<games::star_system_info>(game.system(6)).trailer[2] = 1; // (scanned)
    set_held(game, "scoop_pod", 1);
    game.walk->run_ticks(2);
    const auto before = heard(game).size();
    auto screen = game.run.game->make_page_here();
    auto* const page = dynamic_cast<games::screens::system_screen*>(screen.get());
    ASSERT_NE(page, nullptr);
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(2);
    const auto mine = [&] {
        for (int i = 0; i < 6 && page->chosen_action() != 2; ++i)
            press(*game.walk, "key:down");
        ASSERT_EQ(page->chosen_action(), 2);
        ASSERT_TRUE(press(*game.walk, "key:return"));
    };
    mine();
    mine(); // (no pod left)
    const auto told = since(heard(game), before);
    const auto mined = only(told, {"deposit_mined", "mining_failed", "hold_changed"});
    ASSERT_EQ(mined.size(), 4u) << all(told);
    EXPECT_EQ(mined[0], "deposit_mined 6");
    EXPECT_EQ((std::vector<std::string>{mined[1], mined[2]}),
              (std::vector<std::string>{"hold_changed scoop_pod -1 mined",
                                        "hold_changed ballast_ice 1 mined"}));
    EXPECT_EQ(mined[3], "mining_failed 6 no_pods");
}

TEST(long_ebb_world_events, the_engine_room_tells_a_part_as_it_comes_out_and_the_hold_as_it_closes) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("engine_room");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    auto& stack = game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(game.run.game->make_named("chart", {})); // (what the room goes back to)
    auto room = game.run.game->make_named("engine_room", {});
    ASSERT_NE(room, nullptr);
    stack.push(std::move(room));
    game.walk->run_ticks(3);
    const auto before = heard(game).size();
    auto* const ship = game.view().player_model().declared();
    ASSERT_NE(ship, nullptr);
    const auto [bay, socket] = first_fitted(*ship);
    ASSERT_GE(bay, 0);
    auto& place = ship->bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(socket)];
    const int part = place.part;
    const auto& id = ship->layout->item_ids[static_cast<std::size_t>(part)];
    const auto& bay_name = ship->layout->bays[static_cast<std::size_t>(bay)].name;
    // (Taken out into the spares, as the room's rack does.)
    ++ship->spares[static_cast<std::size_t>(game.item(id.c_str()))];
    place.part = -1;
    game.walk->run_ticks(3);
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(3);
    const auto told = since(heard(game), before);
    EXPECT_EQ(only(told, {"part_", "hold_changed"}),
              (std::vector<std::string>{
                  "part_removed " + bay_name + " " + std::to_string(socket + 1) + " " + id,
                  "hold_changed " + id + " 1 fitted"}))
        << all(told);
}

TEST(long_ebb_world_events, the_standings_and_the_systems_tell_each_change_once) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("world");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    game.walk->run_ticks(2);
    const auto before = heard(game).size();
    const auto old = game.var("species.3.standing");
    game.vars()["species.3.standing"] = old + 2;
    auto& world = game.run.game->world();
    world.get_or_emplace<games::system_fields>(game.system(2)).values["probed"] = 1;
    const auto visited = world.get<games::star_system_info>(game.system(4)).trailer[1];
    world.get<games::star_system_info>(game.system(4)).trailer[1] = visited ? 0 : 1;
    game.walk->run_ticks(10);
    const auto told = since(heard(game), before);
    EXPECT_EQ(only(told, {"standing_", "system_"}),
              (std::vector<std::string>{
                  "standing_changed 3 " + std::to_string(old) + " " + std::to_string(old + 2),
                  "system_changed 2 probed yes 0 1",
                  "system_changed 4 visited no " + std::to_string(visited) + " " +
                      std::to_string(visited ? 0 : 1)}))
        << all(told);
}

TEST(long_ebb_world_events, a_base_beaten_tells_the_system_the_species_and_whether_it_was_spared) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("base");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    const auto before = heard(game).size();
    const auto& info = game.info(1);
    const int species = info.species;
    game.run.game->win_fight(game.system(1), species, 0);
    const auto told = since(heard(game), before);
    ASSERT_EQ(count(told, "base_beaten"), 1u) << all(told);
    EXPECT_TRUE(only(told, {"base_beaten"})[0].starts_with("base_beaten 1 " +
                                                           std::to_string(species) + " "));
    game.run.game->win_fight(game.system(1), species, 2);
    EXPECT_EQ(count(since(heard(game), before), "base_beaten"), 1u)
        << "a fleet met away from a base is no base's";
}

TEST(long_ebb_world_events, a_base_won_in_a_fight_is_told_beaten_after_the_fights_end) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("base_fight");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(5)); // (Shepherd)
    const int species = 3;       // (the Orrow, who fight the tug at once)
    auto screen = game.run.game->make_combat(species, 0, false, game.system(5));
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    ASSERT_NE(cockpit, nullptr);
    auto& stack = game.run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(game.run.game->make_chart()); // (what the cockpit goes back to)
    stack.push(std::move(screen));
    const auto before = heard(game).size();
    for (int t = 0; t < 70 * 60 && count(since(heard(game), before), "fight_started") == 0; t += 5)
        ASSERT_TRUE(game.walk->run_ticks(5));
    ASSERT_EQ(count(since(heard(game), before), "fight_started"), 1u);
    // (Every ship of theirs gone: the fight is won.)
    auto& world = wide_world_of(*cockpit);
    for (int t = 0; t < 70 * 60 && count(since(heard(game), before), "fight_ended") == 0; t += 5) {
        for (int i = 2; i < world.count; ++i)
            if (const auto& o = world.bodies[static_cast<std::size_t>(i)];
                o.category == 5 && o.owner == species && o.state() != 0)
                world.remove(i);
        game.walk->run_ticks(5);
    }
    game.walk->run_ticks(10);
    const auto told = only(since(heard(game), before), {"fight_", "base_beaten"});
    ASSERT_EQ(told.size(), 3u) << all(told);
    EXPECT_EQ(told[1], "fight_ended won");
    EXPECT_TRUE(told[2].starts_with("base_beaten 5 3 ")) << told[2];
}

TEST(long_ebb_world_events, nothing_of_what_a_saved_game_is_loaded_with_is_told) {
    SKIP_WITHOUT_LARGE_FILES();
    listened l("load");
    auto& game = l.game;
    ASSERT_TRUE(game.begin());
    game.walk->run_ticks(2);
    const auto file = game.run.game->save_file_named("world_events");
    ASSERT_TRUE(game.run.game->save_to(file));
    // Changed after the save, and told.
    set_held(game, "scoop_pod", game.held("scoop_pod") + 3);
    game.vars()["species.3.standing"] = game.var("species.3.standing") + 1;
    auto& world = game.run.game->world();
    world.get_or_emplace<games::system_fields>(game.system(2)).values["probed"] = 1;
    auto* const ship = game.view().player_model().declared();
    ASSERT_NE(ship, nullptr);
    const auto [bay, socket] = first_fitted(*ship);
    ASSERT_GE(bay, 0);
    ship->bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(socket)].part = -1;
    game.walk->run_ticks(3);
    auto told = heard(game);
    EXPECT_EQ(count(told, "hold_changed scoop_pod 3 game"), 1u) << all(told);
    EXPECT_EQ(count(told, "standing_changed 3 "), 1u);
    EXPECT_EQ(count(told, "system_changed 2 probed"), 1u);
    EXPECT_EQ(count(told, "part_removed"), 1u);
    // The load puts each back as it was saved: nothing of it is told.
    const auto before = told.size();
    auto loaded = game.run.game->load_from(file);
    ASSERT_TRUE(loaded) << loaded.error().message;
    ASSERT_TRUE(game.run.session->screens().apply(
        games::ui::screen_action::restart(std::move(*loaded))));
    game.walk->run_ticks(10);
    told = since(heard(game), before);
    EXPECT_EQ(only(told, {"hold_", "part_", "standing_", "system_", "trade_", "talk_",
                          "base_", "mining_"}),
              std::vector<std::string>{})
        << all(told);
    EXPECT_EQ(count(told, "game_loaded"), 1u);
    std::filesystem::remove(file);
}

} // namespace long_ebb_tests
