// What the items of The Long Ebb do in play: a scoop pod is what mining spends, a gnat, hornet or
// maul is what a launch spends, a hail buoy is what a probe spends, and a hit or a demand takes
// the plating before any other spare and never a seed case.
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/hooks/game_data.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/trade_page.h"
#include "games/common/session.h"
#include "games/common/survey/survey.h"
#include "games/common/trade/trade.h"
#include "games/common/trade/trade_components.h"
#include "games/common/world/components.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The ship's spares of an item, as the ship model of the hold has them.
int spares_of(play& game, const char* id) {
    auto view = game.view();
    return view.player_model().declared()->spares[static_cast<std::size_t>(game.item(id))];
}

/// Sets what the hold holds of an item.
void set_held(play& game, const char* id, int count) {
    auto& cargo = game.run.game->world().get<games::trade::ship_cargo>(game.player());
    cargo.goods.add(game.item(id), count - cargo.goods.count(game.item(id)));
}

/// A cockpit with the Vellid (whose kites never fire), opened and run a few frames.
games::screens::combat_screen* open_fight(play& game) {
    auto screen = game.run.game->make_combat(2, 0, false);
    auto* const combat = dynamic_cast<games::screens::combat_screen*>(screen.get());
    if (!combat)
        return nullptr;
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(4);
    return combat;
}

/// How many of the item the cockpit's ship holds.
int aboard(const games::screens::combat_screen& screen, play& game, const char* id) {
    return screen.ship_model().declared()->spares[static_cast<std::size_t>(game.item(id))];
}

/// How many probes are in flight in the fight.
int probes_flying(const games::screens::combat_screen& screen) {
    int found = 0;
    const auto& sim = screen.sim();
    for (int i = 0; i < sim.count(); ++i)
        found += sim.at(i).state() == 0x104 && sim.at(i).model == 13;
    return found;
}

} // namespace

TEST(long_ebb_items, a_new_game_starts_with_two_scoop_pods_in_the_hold_and_in_the_ships_spares) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_start_pod");
    ASSERT_TRUE(game.begin());
    EXPECT_EQ(game.held("scoop_pod"), 2);
    EXPECT_EQ(spares_of(game, "scoop_pod"), 2);
    auto& world = game.run.game->world();
    world.get<games::location>(game.player()).system = game.system(6);
    world.get<games::star_system_info>(game.system(6)).trailer[1] = 1;
    world.get<games::star_system_info>(game.system(6)).trailer[2] = 1;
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
    EXPECT_EQ(page->message(), "One ballast ice aboard.") << "mined without buying";
    EXPECT_EQ(game.held("ballast_ice"), 1);
    EXPECT_EQ(game.held("scoop_pod"), 1);
    EXPECT_EQ(spares_of(game, "scoop_pod"), 1);
    mine();
    EXPECT_EQ(game.held("ballast_ice"), 2) << "and again with the second pod";
    EXPECT_EQ(game.held("scoop_pod"), 0);
    EXPECT_EQ(spares_of(game, "scoop_pod"), 0);
    mine();
    EXPECT_EQ(page->message(), "No scoop pod to mine with.");
    EXPECT_EQ(game.held("ballast_ice"), 2);
}

TEST(long_ebb_items, a_scoop_pod_bought_from_the_vellid_mines_ice_which_is_sold_again) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_mining");
    ASSERT_TRUE(game.begin());
    auto& world = game.run.game->world();
    // The tug is at Lowwater, which has deposits.
    world.get<games::location>(game.player()).system = game.system(6);
    world.get<games::star_system_info>(game.system(6)).trailer[1] = 1;
    world.get<games::star_system_info>(game.system(6)).trailer[2] = 1; // (a probe has scanned it)
    EXPECT_EQ(game.held("scoop_pod"), 2) << "the tug starts with two pods";
    set_held(game, "scoop_pod", 1); // (one of them already spent)
    // A second pod is bought with a cell stack (three each way).
    ASSERT_TRUE(game.deal(2, "", {"cell_stack"}, {"scoop_pod"}));
    EXPECT_EQ(game.held("scoop_pod"), 2);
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
    EXPECT_EQ(page->message(), "One ballast ice aboard.");
    EXPECT_EQ(game.held("ballast_ice"), 1);
    EXPECT_EQ(game.held("scoop_pod"), 1) << "a pod is used up";
    EXPECT_EQ(spares_of(game, "scoop_pod"), 1) << "and the ship's own count follows";
    mine();
    EXPECT_EQ(game.held("ballast_ice"), 2);
    EXPECT_EQ(game.held("scoop_pod"), 0);
    EXPECT_EQ(spares_of(game, "scoop_pod"), 0);
    set_held(game, "ballast_ice", 1);
    // With no pod left nothing more is mined.
    mine();
    EXPECT_EQ(page->message(), "No scoop pod to mine with.");
    EXPECT_EQ(game.held("ballast_ice"), 1);
    // The ice is sold: seven lumps (six of them found elsewhere) pay the Vellid's tide chart.
    game.run.session->screens().pop();
    set_held(game, "ballast_ice", 7);
    ASSERT_TRUE(game.deal(2, "",
                          {"ballast_ice", "ballast_ice", "ballast_ice", "ballast_ice",
                           "ballast_ice", "ballast_ice", "ballast_ice"},
                          {"tide_chart"}, true));
    EXPECT_EQ(game.held("ballast_ice"), 0);
    EXPECT_EQ(game.held("tide_chart"), 1);
}

TEST(long_ebb_items, the_hornet_sells_for_more_than_a_keel_weld_and_buys_a_deals_worth) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_hornet_price");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    const auto at = static_cast<std::size_t>(game.item("hornet"));
    const auto weld = static_cast<std::size_t>(game.item("keel_weld"));
    // A whole ship: more than either people asks for a keel weld, and within the signed byte a
    // price is added up as.
    const int dearest_weld =
        std::max(data.prices.at("orrow").sells[weld], data.prices.at("sesh").sells[weld]);
    EXPECT_EQ(data.prices.at("vellid").buys[at], 32);
    EXPECT_EQ(data.prices.at("orrow").buys[at], 36);
    EXPECT_EQ(data.prices.at("sesh").buys[at], 34);
    for (const char* people : {"vellid", "orrow", "sesh"}) {
        EXPECT_GT(data.prices.at(people).buys[at], dearest_weld) << people;
        EXPECT_LE(data.prices.at(people).buys[at], 127) << people;
    }
    // Sold to each of the three for as much as the six places of the table hold.
    set_held(game, "hornet", 3);
    EXPECT_FALSE(game.deal(2, "", {"hornet"}, {"fore_screen"})) << "too much for one screen";
    EXPECT_TRUE(game.deal(
        2, "", {"hornet"},
        {"fore_screen", "fore_screen", "fore_screen", "aft_screen", "aft_screen", "hail_buoy"}));
    EXPECT_TRUE(game.deal(3, "", {"hornet"},
                          {"lance_lens", "lance_lens", "lance_lens", "lance_lens", "lance_lens"}));
    EXPECT_TRUE(
        game.deal(4, "", {"hornet"},
                  {"lance_emitter", "lance_emitter", "lance_emitter", "gnat", "gnat", "gnat"}));
    EXPECT_EQ(game.held("hornet"), 0);
}

TEST(long_ebb_items, a_launch_spends_the_craft_of_the_hold_and_needs_one) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_launch");
    ASSERT_TRUE(game.begin());
    auto* const fight = open_fight(game);
    ASSERT_NE(fight, nullptr);
    EXPECT_EQ(aboard(*fight, game, "hornet"), 1);
    EXPECT_EQ(fight->instruments().missiles, 6) << "the craft the hold holds, in all";
    // The hornet is launched and flown: it is spent from the hold's count.
    ASSERT_TRUE(press(*game.walk, "key:h"));
    game.walk->run_ticks(8);
    EXPECT_GE(fight->sim().viewpoint(), 2);
    EXPECT_EQ(aboard(*fight, game, "hornet"), 0);
    EXPECT_EQ(aboard(*fight, game, "gnat"), 4);
    EXPECT_EQ(fight->instruments().missiles, 5);
    // Recalled, it flies itself into its bay and comes back aboard there (not at once).
    ASSERT_TRUE(press_with(*game.walk, "key:left_ctrl", "key:r"));
    EXPECT_EQ(fight->banner(), "Craft recalled.");
    EXPECT_EQ(aboard(*fight, game, "hornet"), 0);
    for (int ticks = 0; ticks < 2000 && fight->sim().viewpoint() != 0; ticks += 4)
        game.walk->run_ticks(4);
    EXPECT_EQ(fight->sim().viewpoint(), 0);
    EXPECT_EQ(aboard(*fight, game, "hornet"), 1);
    EXPECT_EQ(fight->instruments().missiles, 6);
    game.run.session->screens().pop();
    // With no hornet in the hold the key launches nothing, whatever else is aboard.
    set_held(game, "hornet", 0);
    auto* const bare = open_fight(game);
    ASSERT_NE(bare, nullptr);
    EXPECT_EQ(aboard(*bare, game, "maul"), 1);
    ASSERT_TRUE(press(*game.walk, "key:h"));
    game.walk->run_ticks(8);
    EXPECT_EQ(bare->sim().viewpoint(), 0) << "no craft is flown";
    EXPECT_EQ(bare->instruments().missiles, 5);
    // The maul is another count: it still goes.
    ASSERT_TRUE(press(*game.walk, "key:m"));
    game.walk->run_ticks(8);
    EXPECT_GE(bare->sim().viewpoint(), 2);
    EXPECT_EQ(aboard(*bare, game, "maul"), 0);
    EXPECT_EQ(aboard(*bare, game, "gnat"), 4);
}

TEST(long_ebb_items, a_probe_spends_one_hail_buoy_and_needs_one) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_buoy");
    ASSERT_TRUE(game.begin());
    auto* const fight = open_fight(game);
    ASSERT_NE(fight, nullptr);
    EXPECT_EQ(aboard(*fight, game, "hail_buoy"), 6);
    ASSERT_TRUE(press(*game.walk, "key:p"));
    game.walk->run_ticks(4);
    EXPECT_EQ(aboard(*fight, game, "hail_buoy"), 5);
    EXPECT_EQ(probes_flying(*fight), 1);
    game.run.session->screens().pop();
    // None aboard: none is launched. (Away from Harbour, which would make the tug up again.)
    game.run.game->world().get<games::location>(game.player()).system = game.system(6);
    set_held(game, "hail_buoy", 0);
    auto* const bare = open_fight(game);
    ASSERT_NE(bare, nullptr);
    ASSERT_TRUE(press(*game.walk, "key:p"));
    game.walk->run_ticks(4);
    EXPECT_EQ(aboard(*bare, game, "hail_buoy"), 0);
    EXPECT_EQ(probes_flying(*bare), 0) << "no probe is launched";
    EXPECT_EQ(bare->banner(), "No hail buoy aboard.");
}

/// The cockpit on top, at Harbour in a new game.
games::screens::combat_screen* cockpit_on_top(play& game) {
    return dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
}

/// A new game, with the cockpit at its first system (Harbour) in the chart's place.
::testing::AssertionResult at_rest_in_a_system(play& game) {
    if (!game.begin())
        return ::testing::AssertionFailure() << "no new game";
    // (A system no one holds, where nothing forbids a launch and a probe brings up a page.)
    if (auto flown = game.fly_to(6); !flown)
        return flown;
    for (int wait = 0; wait < 400 && !game.at_rest(); ++wait)
        game.walk->run_ticks(5);
    game.walk->run_ticks(30);
    return game.at_rest() && cockpit_on_top(game) ? ::testing::AssertionSuccess()
                                                  : ::testing::AssertionFailure()
                                                        << "no cockpit at rest: "
                                                        << game.walk->screen_name();
}

/// The craft of an item the player has: what the ship holds of it and what flies in the cockpit's
/// world (flown or let go).
int craft_of(play& game, const char* id) {
    auto* const cockpit = cockpit_on_top(game);
    return aboard(*cockpit, game, id) + static_cast<int>(cockpit->sim().unguided().size());
}

/// Launches the craft by its key and goes back to the ship's own view (the craft flies on).
/// Returns how many the player had.
int launch_and_leave(play& game, const char* id) {
    const int before = craft_of(game, id);
    game.walk->run_ticks(30);
    press(*game.walk, (std::string("key:") + id[0]).c_str());
    game.walk->run_ticks(8);
    for (int i = 0; i < 8 && cockpit_on_top(game)->sim().viewpoint() != 0; ++i) {
        press(*game.walk, "key:space");
    }
    return before;
}

TEST(long_ebb_items, a_craft_let_go_is_not_lost_when_the_probe_brings_up_the_page) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const char* const craft : {"hornet", "maul"}) {
        SCOPED_TRACE(craft);
        play game((std::string("starspeed_long_ebb_items_craft_lost_") + craft).c_str());
        ASSERT_TRUE(at_rest_in_a_system(game));
        const int before = launch_and_leave(game, craft);
        ASSERT_GE(before, 1);
        ASSERT_EQ(cockpit_on_top(game)->sim().viewpoint(), 0) << "the ship's own view";
        ASSERT_EQ(cockpit_on_top(game)->sim().unguided().size(), 1u) << "the craft flies on";
        ASSERT_TRUE(game.probe());
        ASSERT_TRUE(press(*game.walk, "key:escape"));
        game.walk->run_ticks(10);
        ASSERT_EQ(game.walk->screen_name(), "cockpit");
        EXPECT_EQ(craft_of(game, craft), before) << "the craft is flying or home, never lost";
        EXPECT_EQ(game.held(craft), before) << "the hold has it again";
    }
}

TEST(long_ebb_items, a_craft_let_go_is_still_flying_when_a_page_opens_over_the_cockpit_and_closes) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const char* const page : {"key:n"}) {
        SCOPED_TRACE(page);
        play game("starspeed_long_ebb_items_craft_page");
        ASSERT_TRUE(at_rest_in_a_system(game));
        const int before = launch_and_leave(game, "hornet");
        ASSERT_EQ(before, 1);
        ASSERT_EQ(cockpit_on_top(game)->sim().unguided().size(), 1u);
        ASSERT_TRUE(press(*game.walk, page));
        game.walk->run_ticks(10);
        ASSERT_NE(game.walk->screen_name(), "cockpit") << "a page opens";
        ASSERT_TRUE(press(*game.walk, "key:escape"));
        game.walk->run_ticks(10);
        ASSERT_EQ(game.walk->screen_name(), "cockpit");
        EXPECT_EQ(craft_of(game, "hornet"), 1) << "flying or home, never lost";
    }
}

TEST(long_ebb_items, a_craft_let_go_is_home_in_the_hold_when_the_tug_sets_out_on_a_journey) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_craft_drive");
    ASSERT_TRUE(at_rest_in_a_system(game));
    ASSERT_EQ(launch_and_leave(game, "hornet"), 1);
    ASSERT_TRUE(game.fly_to(1));
    EXPECT_EQ(game.held("hornet"), 1) << "the craft is home, not lost with the cockpit it flew in";
}

TEST(long_ebb_items, a_hit_and_a_demand_take_the_plating_first_and_never_a_seed_case) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_plating");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    auto& rng = view.random();
    auto& ship = view.player_model();
    auto* const declared = ship.declared();
    ASSERT_NE(declared, nullptr);
    const auto plating = static_cast<std::size_t>(game.item("plating"));
    const auto cases = static_cast<std::size_t>(game.item("seed_case"));
    const auto gnats = static_cast<std::size_t>(game.item("gnat"));
    std::fill(declared->spares.begin(), declared->spares.end(), 0);
    declared->spares[plating] = 6;
    declared->spares[cases] = 6;
    declared->spares[gnats] = 4;
    // A demand of four takes four plating and nothing else.
    EXPECT_EQ(ship.jettison(4, rng), 0);
    EXPECT_EQ(declared->spares[plating], 2);
    EXPECT_EQ(declared->spares[gnats], 4);
    EXPECT_EQ(declared->spares[cases], 6);
    const int fitted = ship.fitted_count();
    // A demand for more takes the last plating, then the other spares, never the seed cases, and
    // then parts of the ship.
    EXPECT_EQ(ship.jettison(2 + 4 + 3, rng), 0);
    EXPECT_EQ(declared->spares[plating], 0);
    EXPECT_EQ(declared->spares[gnats], 0);
    EXPECT_EQ(declared->spares[cases], 6);
    EXPECT_EQ(ship.fitted_count(), fitted - 3);
    // A hit that finds the bay without a working part passes to the plating before the rest.
    for (int bay = 0; bay < declared->bay_count(); ++bay)
        for (auto& socket : declared->bays[static_cast<std::size_t>(bay)]) {
            socket.part = -1;
            socket.working = false;
        }
    declared->spares[plating] = 2;
    declared->spares[gnats] = 4;
    EXPECT_EQ(ship.hit(games::hooks::hit_effect::breaks, 40 * 2, rng), 0);
    EXPECT_EQ(declared->spares[plating], 0);
    EXPECT_EQ(declared->spares[gnats], 4);
    EXPECT_EQ(ship.hit(games::hooks::hit_effect::breaks, 40 * 20, rng), 40 * 16);
    EXPECT_EQ(declared->spares[gnats], 0);
    EXPECT_EQ(declared->spares[cases], 6) << "a seed case is never taken by a hit";
}

TEST(long_ebb_items, the_trade_page_lists_only_what_is_loose_in_the_hold_never_a_fitted_part) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_trade_loose");
    ASSERT_TRUE(game.begin());
    const auto& items = *game.run.host->data().items;
    // What the player's lists of a people's page hold, both tables.
    const auto offerable = [&](int species) {
        games::hooks::screen_args args;
        args.numbers["species"] = species;
        auto screen = game.run.game->make_named("trade", args);
        auto* const page = dynamic_cast<games::screens::original_trade_screen*>(screen.get());
        std::set<std::string> out;
        if (!page) {
            ADD_FAILURE() << "no trade page for the species " << species;
            return out;
        }
        for (const bool goods : {false, true})
            for (const int i : page->player_rows(goods))
                out.insert(items.at(i).id);
        return out;
    };
    // A new tug has parts of all nine kinds in its sockets, and of them only a second Ebb clock
    // and range eye loose: no page lists any other.
    const std::vector<std::string> parts{"spin_coil",  "thrust_bell", "lance_emitter",
                                         "lance_lens", "fore_screen", "aft_screen",
                                         "cell_stack"};
    for (const int species : {2, 3, 4})
        for (const auto& id : offerable(species)) {
            EXPECT_EQ(std::ranges::count(parts, id), 0) << id << " is fitted, species " << species;
            EXPECT_GT(game.held(id.c_str()), 0) << id;
        }
    // Taken off the board it is loose, and listed with the one that is loose.
    ASSERT_EQ(game.held("cell_stack"), 0);
    game.take_off("cell_stack", 1);
    for (const int species : {2, 3, 4})
        EXPECT_EQ(offerable(species).count("cell_stack"), 1u) << species;
    games::hooks::screen_args args;
    args.numbers["species"] = 2;
    auto screen = game.run.game->make_named("trade", args);
    auto* const page = dynamic_cast<games::screens::original_trade_screen*>(screen.get());
    ASSERT_NE(page, nullptr);
    EXPECT_EQ(page->session().available(game.item("cell_stack")), 1)
        << "the other one stays fitted and is not counted";
}

TEST(long_ebb_items, the_trade_page_lists_every_loose_thing_and_the_ones_not_bought_last) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_trade_greyed");
    ASSERT_TRUE(game.begin());
    games::hooks::screen_args args;
    args.numbers["species"] =
        2; // the Vellid, who buy hornets and seed cases of the starting stores
    auto screen = game.run.game->make_named("trade", args);
    auto* const page = dynamic_cast<games::screens::original_trade_screen*>(screen.get());
    ASSERT_NE(page, nullptr);
    std::vector<std::string> rows;
    for (const int i : page->player_rows(false))
        rows.push_back(game.run.host->data().items->at(i).id);
    EXPECT_EQ(rows,
              (std::vector<std::string>{"star_compass", "range_eye", "hornet", "seed_case", "gnat",
                                        "maul", "scoop_pod", "hail_buoy", "plating", "gun_mind"}));
    auto& session = const_cast<games::trade::session&>(page->session());
    EXPECT_EQ(session.offer(game.item("gnat")), games::trade::status::not_traded);
    const auto words = json_of("layouts/trade.json").at("words");
    EXPECT_EQ(words.at("not_bought"), "They do not buy that.");
    EXPECT_TRUE(json_of("layouts/trade.json").at("take_back").get<bool>());
}

TEST(long_ebb_items, every_item_has_a_line_on_the_trade_page_that_fits_the_message_area) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_trade_lines");
    ASSERT_TRUE(game.begin());
    games::hooks::screen_args args;
    args.numbers["species"] = 2;
    auto screen = game.run.game->make_named("trade", args);
    auto* const page = dynamic_cast<games::screens::original_trade_screen*>(screen.get());
    ASSERT_NE(page, nullptr);
    const auto& assets = page->page_assets();
    const auto& items = *game.run.host->data().items;
    ASSERT_EQ(assets.item_about.size(), items.size());
    render::indexed_renderer measure;
    const auto words = json_of("words/screens.json").at("trade").at("about");
    EXPECT_EQ(words.size(), items.size());
    int seed_cases = 0;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& item = items.at(static_cast<int>(i));
        const auto& line = assets.item_about[i];
        SCOPED_TRACE(item.id + ": " + line);
        ASSERT_FALSE(line.empty());
        EXPECT_EQ(line, words.at(item.id).get<std::string>());
        EXPECT_EQ(line.back(), '.');
        // (A margin of a letter's width at each end of the area.)
        EXPECT_LE(measure.text_width(assets.label_font, line), assets.layout.caption.width - 32);
        if (line == "Seed case: living seed from the ark's gardens.") {
            ++seed_cases;
            EXPECT_TRUE(item.id == "seed_case");
        } else {
            EXPECT_TRUE(line.starts_with(item.name + ": "));
        }
    }
    EXPECT_EQ(seed_cases, 1);
}

namespace {

/// A cockpit at the system at `index`, the tug put there with so much fuel and so many buoys.
games::screens::combat_screen* cockpit_at(play& game, int index, int fuel, int buoys) {
    auto& world = game.run.game->world();
    world.get<games::location>(game.player()).system = game.system(index);
    world.get<games::trade::ship_cargo>(game.player()).fuel =
        static_cast<std::int16_t>(fuel);
    set_held(game, "hail_buoy", buoys);
    auto screen = game.run.game->make_cockpit(game.system(index));
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    if (cockpit) {
        game.run.session->screens().push(std::move(screen));
        game.walk->run_ticks(2);
    }
    return cockpit;
}

constexpr const char* filled = "Harbour has made up your hail buoys to six.";
constexpr const char* found = "A last hail buoy turns up in the locker.";

} // namespace

TEST(long_ebb_items, a_probe_at_a_system_spends_a_buoy_and_with_none_brings_up_no_page) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_buoy_page");
    ASSERT_TRUE(at_rest_in_a_system(game));
    ASSERT_EQ(game.held("hail_buoy"), 6);
    ASSERT_TRUE(press(*game.walk, "key:p"));
    for (int wait = 0; wait < 200 && game.walk->screen_name() != "system_view"; ++wait)
        game.walk->run_ticks(5);
    ASSERT_EQ(game.walk->screen_name(), "system_view");
    EXPECT_EQ(game.held("hail_buoy"), 5);
    set_held(game, "hail_buoy", 0);
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(40);
    auto* const cockpit = cockpit_on_top(game);
    ASSERT_NE(cockpit, nullptr) << game.walk->screen_name();
    ASSERT_TRUE(press(*game.walk, "key:p"));
    game.walk->run_ticks(2);
    EXPECT_EQ(cockpit->banner(), "No hail buoy aboard.");
    EXPECT_EQ(probes_flying(*cockpit), 0);
    game.walk->run_ticks(600);
    EXPECT_NE(game.walk->screen_name(), "system_view");
}

TEST(long_ebb_items, harbour_makes_the_buoys_up_to_six_and_takes_none_away) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_buoy_harbour");
    ASSERT_TRUE(game.begin());
    auto* cockpit = cockpit_at(game, 0, 360, 2);
    ASSERT_NE(cockpit, nullptr);
    EXPECT_EQ(game.held("hail_buoy"), 6);
    EXPECT_EQ(aboard(*cockpit, game, "hail_buoy"), 6) << "the cockpit's ship has them";
    EXPECT_EQ(cockpit->banner(), filled);
    // Said once: a cockpit made there with nothing to do says nothing of it.
    cockpit = cockpit_at(game, 0, 360, 6);
    ASSERT_NE(cockpit, nullptr);
    EXPECT_NE(cockpit->banner(), filled);
    cockpit = cockpit_at(game, 0, 360, 9);
    ASSERT_NE(cockpit, nullptr);
    EXPECT_EQ(game.held("hail_buoy"), 9);
    EXPECT_NE(cockpit->banner(), filled);
    // Setting out from Harbour makes them up as well, and arriving there does.
    set_held(game, "hail_buoy", 4);
    ASSERT_TRUE(game.fly_to(1));
    EXPECT_EQ(game.held("hail_buoy"), 6);
    set_held(game, "hail_buoy", 1);
    ASSERT_TRUE(game.fly_to(0));
    for (int wait = 0; wait < 400 && !game.at_rest(); ++wait)
        game.walk->run_ticks(5);
    EXPECT_EQ(game.held("hail_buoy"), 6);
}

TEST(long_ebb_items, a_tug_that_cannot_pay_its_way_home_finds_a_buoy_to_call_with) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_buoy_stranded");
    ASSERT_TRUE(game.begin());
    // Margin is a leg from Harbour (40 of fuel with three pairs), Lectern two (80).
    for (const auto& [index, way_home] : {std::pair{1, 40}, std::pair{2, 80}}) {
        SCOPED_TRACE(index);
        ASSERT_NE(cockpit_at(game, index, way_home, 0), nullptr);
        EXPECT_EQ(game.held("hail_buoy"), 0) << "the tank pays the way";
        auto* const cockpit = cockpit_at(game, index, way_home - 1, 0);
        ASSERT_NE(cockpit, nullptr);
        EXPECT_EQ(game.held("hail_buoy"), 1);
        EXPECT_EQ(aboard(*cockpit, game, "hail_buoy"), 1);
        EXPECT_EQ(cockpit->banner(), found);
        ASSERT_NE(cockpit_at(game, index, way_home - 1, 2), nullptr);
        EXPECT_EQ(game.held("hail_buoy"), 2) << "and no more to a tug that has one";
    }
    // Where nobody is there is nobody to call.
    ASSERT_NE(cockpit_at(game, 6, 0, 0), nullptr);
    EXPECT_EQ(game.held("hail_buoy"), 0);
}

namespace {

using box = std::array<int, 4>;

/// Moves the pointer onto the middle of a box (the engine room takes it only once it moves).
void point_in(play& game, const box& at) {
    const int x = (at[0] + at[2]) / 2, y = (at[1] + at[3]) / 2;
    for (const int to : {x + 1, x}) {
        game.walk->feed({input::input_event::kind::pointer, {}, false, to, y});
        game.walk->run_ticks(2);
    }
}

void press_button(play& game, const char* code) {
    game.walk->feed(key(code, true));
    game.walk->run_ticks(1);
    game.walk->feed(key(code, false));
    game.walk->run_ticks(2);
}

/// Writes the picture as `name`.png into the folder EBB_SHOTS names, if it names one.
void keep_picture(const content::image& image, const std::string& name) {
    const char* const folder = std::getenv("EBB_SHOTS");
    if (!folder)
        return;
    if (const auto png = formats::encode_png(image)) {
        std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
        out.write(reinterpret_cast<const char*>(png->data()),
                  static_cast<std::streamsize>(png->size()));
    }
}

} // namespace

TEST(long_ebb_items, a_coil_and_a_bell_bought_from_the_orrow_fit_and_tell_in_a_fight) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_items_drive_parts");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(game.held("spin_coil"), 0);
    ASSERT_EQ(game.held("thrust_bell"), 0);
    // The hornet pays for five drive parts at seven.
    ASSERT_TRUE(game.deal(3, "", {"hornet"},
                          {"spin_coil", "spin_coil", "spin_coil", "thrust_bell", "thrust_bell"}));
    EXPECT_EQ(game.held("spin_coil"), 3);
    EXPECT_EQ(game.held("thrust_bell"), 2);
    // One of each goes into the two empty sockets of the drive, in the engine room.
    std::vector<std::size_t> empty;
    {
        auto view = game.view();
        const auto& drive = view.player_model().declared()->bays[0];
        for (std::size_t s = 0; s < drive.size(); ++s)
            if (drive[s].part < 0)
                empty.push_back(s);
    }
    ASSERT_EQ(empty.size(), 2u);
    auto room = game.run.game->make_named("engine_room", {});
    ASSERT_NE(room, nullptr);
    game.run.session->screens().push(std::move(room));
    game.walk->run_ticks(3);
    const auto record = json_of("layouts/engine_room.json");
    const auto socket = [&](std::size_t s) {
        return record.at("picks").at(0).at(s).at("area").get<box>();
    };
    const auto cell = [&](std::size_t number) {
        return record.at("rack").at("cells").at(number).get<box>();
    };
    // (The rack begins with the coils and then the bells.)
    point_in(game, cell(0));
    press_button(game, "mouse:left");
    point_in(game, socket(empty[0]));
    press_button(game, "mouse:left");
    point_in(game, cell(1));
    press_button(game, "mouse:left");
    point_in(game, socket(empty[1]));
    press_button(game, "mouse:left");
    keep_picture(game.walk->picture(), "room_drive_of_four_pairs");
    point_in(game, socket(empty[0]));
    keep_picture(game.walk->picture(), "room_coil_words");
    point_in(game, socket(empty[1]));
    keep_picture(game.walk->picture(), "room_bell_words");
    press_button(game, "key:escape");
    ASSERT_NE(game.walk->screen_name(), "engine_room");
    EXPECT_EQ(game.held("spin_coil"), 2);
    EXPECT_EQ(game.held("thrust_bell"), 1);
    // A fight flies her with four pairs: faster and quicker to turn than a new tug's 90 and 8192.
    auto* const fight = open_fight(game);
    ASSERT_NE(fight, nullptr);
    game.walk->run_ticks(12);
    EXPECT_EQ(fight->ship_model().drive_percent(), 115);
    EXPECT_EQ(fight->ship_model().turn_percent(), 115);
    const auto& tug = wide_world_of(*fight).bodies[0];
    EXPECT_EQ(tug.top_speed, 103);
    EXPECT_GT(tug.turn_rate, 8192);
    // A leg burns what it did with three pairs.
    EXPECT_EQ(fight->ship_model().fuel_for(60), fight->ship_model().fuel_for(1));
    EXPECT_EQ(fight->ship_model().fuel_for(60), 40);
}

TEST(long_ebb_items, every_part_the_orrow_sell_is_reached_by_keys_pad_and_mouse) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto layout = json_of("layouts/trade.json");
    const auto& rows = layout.at("page").at("right_rows");
    // (Six parts: as many as the list has rows, so that none is scrolled out of sight.)
    ASSERT_EQ(rows.size(), 6u);
    for (const char* const hands : {"key", "pad", "mouse"}) {
        play game("starspeed_long_ebb_items_orrow_rows");
        ASSERT_TRUE(game.begin());
        games::hooks::screen_args args;
        args.numbers["species"] = 3;
        auto screen = game.run.game->make_named("trade", args);
        auto* const page = dynamic_cast<games::screens::original_trade_screen*>(screen.get());
        ASSERT_NE(page, nullptr);
        game.run.session->screens().push(std::move(screen));
        game.walk->run_ticks(2);
        const auto line_of = [&](const char* id) {
            return layout.at("words")
                .at("about")
                .at(static_cast<std::size_t>(game.item(id)))
                .get<std::string>();
        };
        std::set<std::string> seen;
        const std::string how = hands;
        if (how == "mouse") {
            for (std::size_t row = 0; row < rows.size(); ++row) {
                point_in(game, rows[row].get<box>());
                seen.insert(page->caption());
            }
            keep_picture(game.walk->picture(), "orrow_trade_list");
            // The list is whole: the wheel over it moves nothing.
            press_button(game, "mouse:wheel_down");
            EXPECT_EQ(page->caption(), line_of("plating"));
        } else {
            const std::string right = how == "key" ? "key:right" : "pad:dpad_right";
            const std::string down = how == "key" ? "key:down" : "pad:dpad_down";
            press_button(game, right.c_str());
            for (int i = 0; i < 8; ++i) {
                seen.insert(page->caption());
                press_button(game, down.c_str());
            }
        }
        for (const char* id :
             {"spin_coil", "thrust_bell", "lance_lens", "cell_stack", "maul", "plating"})
            EXPECT_TRUE(seen.contains(line_of(id))) << hands << " does not reach " << id;
        EXPECT_TRUE(page->session().requested(games::trade::category::components).empty())
            << hands << " put something on the table";
    }
}

