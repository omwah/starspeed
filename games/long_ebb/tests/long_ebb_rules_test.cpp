// The Long Ebb's own rules and files, read as the game reads them: the items, numbers, ship,
// species and prices of its files, the rules of its script and module that replace the original
// games', the trade page and the engine room opened with the new ship, and what the game still
// inherits.
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/screen_parts.h"
#include "games/common/campaign/travel_subsystem.h"
#include "games/common/combat/ship_model.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/hooks/trade_rules.h"
#include "games/common/hooks/travel_rules.h"
#include "games/common/hooks/world_events.h"
#include "games/common/host/game_host.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/engine_room.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/trade_page.h"
#include "games/common/session.h"
#include "games/common/survey/survey.h"
#include "games/common/trade/trade.h"
#include "games/common/trade/trade_components.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_rules.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/pack/pack_game.h"
#include "vfs/vfs.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <random>
#include <regex>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// A file of the game, as text.
std::string text_of(const std::string& path) {
    std::ifstream in(game_dir + "/" + path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

/// The numbers of `numbers.lua`: each line `name = whole number`.
std::map<std::string, int> script_numbers() {
    std::map<std::string, int> out;
    const std::string text = text_of("numbers.lua");
    static const std::regex line(R"(^\s*([a-z_]+)\s*=\s*(-?[0-9]+),?\s*$)");
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);)
        if (std::smatch found; std::regex_match(l, found, line))
            out[found[1]] = std::stoi(found[2]);
    return out;
}

/// The game started to a new game on its chart, with what the rules' tests ask of it.
struct started_game {
    explicit started_game(const char* saves) : run(fresh_dir(saves)) {}
    started_game(const char* saves, const std::filesystem::path& pack)
        : run(fresh_dir(saves), pack.string()) {}
    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk))
            return ::testing::AssertionFailure() << "the title does not end";
        if (!new_game(*walk) || walk->screen_name() != "room.bridge" ||
            !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "a new game does not open the chart";
        return ::testing::AssertionSuccess();
    }
    /// The campaign as a rule sees it.
    games::common::campaign_view_adapter view() {
        return games::common::campaign_view_adapter(*run.game);
    }
    template <class Service> Service& service() const {
        return *ext::service_ref<Service>(run.host->services());
    }
    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
};

/// The distance between two systems of the cluster, as a whole number of units.
int distance(const std::array<int, 3>& a, const std::array<int, 3>& b) {
    int sum = 0;
    for (int i = 0; i < 3; ++i)
        sum += (a[i] - b[i]) * (a[i] - b[i]);
    return static_cast<int>(std::sqrt(static_cast<double>(sum)));
}

} // namespace

TEST(long_ebb_rules, the_items_numbers_and_ship_are_the_games_own) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_items");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    EXPECT_TRUE(data.program.own_rules);
    // Twenty-three items: nine parts, seven stores, the fuel and four goods, in the order of the
    // pictures' sheet, and the two minds after them; one table, one family, no money. (Parts added
    // since come after these, whose numbers saved games and scripts hold.)
    const std::vector<std::string> ids{
        "spin_coil",  "thrust_bell",  "lance_emitter", "lance_lens", "fore_screen", "aft_screen",
        "cell_stack", "star_compass", "range_eye",     "gnat",       "hornet",      "maul",
        "scoop_pod",  "hail_buoy",    "plating",       "seed_case",  "fuel",        "tide_chart",
        "keel_weld",  "wake_line",    "ballast_ice",   "gun_mind",   "wing_mind"};
    ASSERT_GE(data.items->size(), ids.size());
    for (std::size_t i = 0; i < ids.size(); ++i)
        EXPECT_EQ(data.items->at(static_cast<int>(i)).id, ids[i]) << i;
    EXPECT_TRUE(data.items->is_tank(data.items->find("fuel")));
    for (std::size_t i = 0; i < data.items->size(); ++i)
        EXPECT_FALSE(data.items->at(i).currency) << data.items->at(i).id;
    // Its ship: five bays of 8, 6, 6, 4 and 4 sockets, eighteen of them fitted.
    ASSERT_NE(data.ship_layout, nullptr);
    ASSERT_EQ(data.ship_layout->bays.size(), 5u);
    const std::array<int, 5> sockets{8, 6, 6, 4, 4};
    for (std::size_t b = 0; b < sockets.size(); ++b)
        EXPECT_EQ(data.ship_layout->socket_count(static_cast<int>(b)), sockets[b]) << b;
    EXPECT_EQ(data.ship_layout->total_sockets(), 28);
    auto view = game.view();
    auto& ship = view.player_model();
    EXPECT_EQ(ship.fitted_count(), 18);
    EXPECT_EQ(ship.bay_count(), 5);
}

TEST(long_ebb_rules, its_prices_are_those_of_its_file_and_keep_the_games_rules) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_prices");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    const auto file = nlohmann::json::parse(text_of("prices.json")).at("species");
    ASSERT_EQ(data.prices.size(), file.size());
    for (const auto& [people, row] : data.prices)
        for (std::size_t i = 0; i < data.items->size(); ++i) {
            const auto& id = data.items->at(static_cast<int>(i)).id;
            EXPECT_EQ(row.sells.at(i), file.at(people).at("sells").value(id, 0)) << people << id;
            EXPECT_EQ(row.buys.at(i), file.at(people).at("buys").value(id, 0)) << people << id;
        }
    const auto& vellid = data.prices.at("vellid");
    const auto& orrow = data.prices.at("orrow");
    const auto& sesh = data.prices.at("sesh");
    // Nothing is sold that the page has no picture for, and no row is longer than the list.
    for (const auto* row : {&vellid, &orrow, &sesh}) {
        EXPECT_EQ(row->sells.size(), data.items->size());
        EXPECT_EQ(row->buys.size(), data.items->size());
        for (const auto price : row->sells)
            EXPECT_LE(price, 127);
    }
}

TEST(long_ebb_rules,
     a_journey_is_a_leg_for_each_sixty_units_and_the_fuel_follows_the_working_pairs) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_legs");
    ASSERT_TRUE(game.begin());
    auto& travel = game.service<games::hooks::travel_rules>();
    // The legs are the cluster's number (`leg_length` of `encounters.json`), cut equally by the
    // program.
    const auto& data = game.run.host->data();
    ASSERT_NE(data.encounters_of(1), nullptr);
    EXPECT_EQ(data.encounters_of(1)->leg_length, 60);
    const auto legs_of = [&](int length) {
        return games::common::even_journey_legs(length, data.encounters_of(1)->leg_length);
    };
    const auto sum = [](const std::vector<int>& legs) {
        int total = 0;
        for (const int leg : legs)
            total += leg;
        return total;
    };
    for (const int length : {1, 59, 60, 61, 119, 120, 121, 200}) {
        const auto legs = legs_of(length);
        EXPECT_EQ(static_cast<int>(legs.size()), std::max(1, (length + 59) / 60)) << length;
        EXPECT_EQ(sum(legs), length) << length;
        for (const int leg : legs)
            EXPECT_LE(leg, 60) << length;
    }
    // The journeys between the systems of `clusters/1.json`.
    std::map<std::string, std::array<int, 3>> place;
    const auto cluster = nlohmann::json::parse(text_of("clusters/1.json"));
    for (const auto& system : cluster.at("systems"))
        place[system.at("name").get<std::string>()] =
            system.at("position").get<std::array<int, 3>>();
    // Every journey between two systems of the cluster is one to three legs.
    for (const auto& [from, a] : place)
        for (const auto& [to, b] : place)
            if (from != to) {
                const auto count = static_cast<int>(legs_of(distance(a, b)).size());
                EXPECT_GE(count, 1) << from << " to " << to;
                EXPECT_LE(count, 3) << from << " to " << to;
            }
    // Forty with three pairs, fifty-five with two, eighty with one, and none: the tug cannot go.
    EXPECT_EQ(travel.fuel_for(60, 3), 40);
    EXPECT_EQ(travel.fuel_for(60, 8), 40);
    EXPECT_EQ(travel.fuel_for(60, 2), 55);
    EXPECT_EQ(travel.fuel_for(60, 1), 80);
    EXPECT_GT(travel.fuel_for(60, 0), 360);
}

TEST(long_ebb_rules, nobody_gives_anything_away_and_prices_are_the_species_rows) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_deals");
    ASSERT_TRUE(game.begin());
    auto& trade = game.service<games::hooks::trade_rules>();
    EXPECT_TRUE(trade.acceptable(14, 14));
    EXPECT_TRUE(trade.acceptable(17, 14));
    EXPECT_FALSE(trade.acceptable(18, 14)) << "a gift of more than three is refused";
    EXPECT_FALSE(trade.acceptable(13, 14));
    EXPECT_FALSE(trade.acceptable(0, 0));
    EXPECT_FALSE(trade.acceptable(5, 0));
    // A species' prices come back as the game has them.
    const auto& data = game.run.host->data();
    const auto row = trade.prices(3, data.prices.at("orrow"));
    EXPECT_EQ(row.sells, data.prices.at("orrow").sells);
    EXPECT_EQ(row.buys, data.prices.at("orrow").buys);
}

TEST(long_ebb_rules,
     a_fleet_met_attacks_by_the_rule_its_entry_gives_and_the_peoples_who_forbid_do_not) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_attacks");
    ASSERT_TRUE(game.begin());
    auto& travel = game.service<games::hooks::travel_rules>();
    auto view = game.view();
    auto& vars = view.vars();
    // The rule is the entry's in `species.json`, read by the program; the standing is the species'
    // record.
    const auto& data = game.run.host->data();
    const games::hooks::standing_fn standing = [&](int species, unsigned offset) {
        return static_cast<int>(vars[data.layout.variable(species, offset)]);
    };
    const games::hooks::random15_fn zero = [] { return 0; };
    const auto attacks = [&](int species) {
        return travel.attacks(1, species, data.attack_rule_of(1, species), standing, zero);
    };
    // The Vellid and the Warden never attack, whatever the standing; the Orrow attack from a
    // standing of 14.
    vars["species.2.standing"] = 24;
    vars["species.3.standing"] = 14;
    vars["species.5.standing"] = 24;
    EXPECT_FALSE(attacks(2));
    EXPECT_TRUE(attacks(3));
    EXPECT_FALSE(attacks(5));
    vars["species.3.standing"] = 13;
    EXPECT_FALSE(attacks(3));
    vars["species.3.standing"] = 16; // (where a new game starts them)
    EXPECT_TRUE(attacks(3));
    // The Sesh need a standing of 6 and then a coin (the low bit of the number drawn is 0).
    vars["species.4.standing"] = 6;
    EXPECT_TRUE(attacks(4));
    vars["species.4.standing"] = 5;
    EXPECT_FALSE(attacks(4));
    vars["species.4.standing"] = 10;
    EXPECT_FALSE(travel.attacks(1, 4, data.attack_rule_of(1, 4), standing, [] { return 1; }));
}

TEST(long_ebb_rules, each_leg_flown_takes_two_days) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_days");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    auto& vars = view.vars();
    EXPECT_EQ(vars["mod.long-ebb.day"], 0);
    game.run.host->events().publish(games::hooks::leg_flown{60});
    EXPECT_EQ(vars["mod.long-ebb.day"], 2);
    game.run.host->events().publish(games::hooks::leg_flown{60});
    game.run.host->events().publish(games::hooks::leg_flown{60});
    EXPECT_EQ(vars["mod.long-ebb.day"], 6);
}

TEST(long_ebb_rules, the_numbers_the_scripts_share_agree_with_the_files_and_the_module) {
    const auto numbers = script_numbers();
    namespace ship = games::long_ebb::ship_numbers;
    EXPECT_EQ(numbers.at("fuel_three_pairs"), ship::fuel_three_pairs);
    EXPECT_EQ(numbers.at("fuel_two_pairs"), ship::fuel_two_pairs);
    EXPECT_EQ(numbers.at("fuel_one_pair"), ship::fuel_one_pair);
    EXPECT_EQ(numbers.at("leg_length"), 60);
    EXPECT_EQ(numbers.at("days_a_leg"), 2);
    EXPECT_EQ(numbers.at("deadline"), 40);
    EXPECT_EQ(numbers.at("deadline"), ship::deadline);
    // The meeting roll is the one `encounters.json` gives the program (the script keeps no copy of
    // it): the legs are the script's `leg_length` too, which the economy solver reads.
    const auto encounters = nlohmann::json::parse(text_of("encounters.json"));
    const auto& one = encounters.at("clusters").at("1");
    EXPECT_EQ(one.at("leg_length").get<int>(), numbers.at("leg_length"));
    EXPECT_EQ(one.at("meet_one_in").get<int>(), 3);
    EXPECT_EQ(one.at("pick_modulus").get<int>(), 8);
    EXPECT_EQ(one.at("near_from").get<int>(), 7);
    EXPECT_EQ(one.at("near_radius").get<int>(), 60);
    EXPECT_EQ(one.at("meeting_seconds").get<int>(), 10);
    const auto& ranges = one.at("ranges");
    ASSERT_EQ(ranges.size(), 3u);
    EXPECT_EQ(ranges[0].at("high").get<int>(), 4);
    EXPECT_EQ(ranges[1].at("high").get<int>(), 6);
    EXPECT_EQ(ranges[2].at("high").get<int>(), 7);
}

TEST(long_ebb_rules, the_game_inherits_no_rule_of_the_original_games) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_inherited");
    ASSERT_TRUE(game.begin());
    // Every rule of the original games that the game has an answer for is replaced: the ship's
    // arithmetic, travel, trade, mining, damage, the species' records, the world's events, the
    // ending's test, the flow, the fights and the program's pages (the ending is written by its
    // rules and drawn from its layout, so the program's pages for it are not asked).
    EXPECT_TRUE(game.run.game->inherited_rules().empty());
}

namespace {

/// Where a pointer goes to press the middle of a box of the page's layout (x0, y0, x1, y1).
std::pair<int, int> middle_of(const nlohmann::json& box) {
    return {(box[0].get<int>() + box[2].get<int>()) / 2,
            (box[1].get<int>() + box[3].get<int>()) / 2};
}

/// A press of the left button at a place of the 1920 by 1080 picture (one pixel to a unit).
void click(games::headless_run& walk, std::pair<int, int> at) {
    walk.feed({input::input_event::kind::pointer, {}, false, at.first, at.second});
    walk.run_ticks(1);
    walk.feed(key("mouse:left", true));
    walk.run_ticks(1);
    walk.feed(key("mouse:left", false));
    walk.run_ticks(2);
}

/// The trade page of a species with the new ship, put on top of the session (null: it does not
/// open).
games::screens::original_trade_screen* open_trade(started_game& game, int species,
                                                  const std::string& table = {}) {
    games::hooks::screen_args args;
    args.numbers["species"] = species;
    if (!table.empty())
        args.texts["table"] = table;
    auto screen = game.run.game->make_named("trade", args);
    auto* const page = dynamic_cast<games::screens::original_trade_screen*>(screen.get());
    if (page)
        game.run.session->screens().push(std::move(screen));
    return page;
}

} // namespace

TEST(long_ebb_rules, the_prices_of_the_packs_file_are_charged_and_a_system_may_change_them) {
    SKIP_WITHOUT_LARGE_FILES();
    // (The game in another folder, with prices of its own: nothing of the program is built for it.)
    const auto pack = fresh_dir("starspeed_long_ebb_rules_own_prices_pack");
    std::filesystem::remove_all(pack);
    std::filesystem::copy(game_dir, pack, std::filesystem::copy_options::recursive);
    auto prices = nlohmann::json::parse(text_of("prices.json"));
    prices["species"]["vellid"]["sells"]["hail_buoy"] = 9;
    prices["systems"]["Harbour"] = {{"change", {{"sells", {{"scoop_pod", 2}}}}},
                                    {"price", {{"buys", {{"seed_case", 0}, {"gnat", 7}}}}}};
    std::ofstream(pack / "prices.json", std::ios::binary) << prices.dump(1);
    started_game game("starspeed_long_ebb_rules_own_prices", pack);
    ASSERT_TRUE(game.begin());
    const auto& items = *game.run.host->data().items;
    const auto item = [&](const char* id) { return items.find(id); };
    {
        const auto* const page = open_trade(game, 2);
        ASSERT_NE(page, nullptr);
        const auto& row = page->session().prices();
        const auto pods = static_cast<std::size_t>(item("scoop_pod"));
        EXPECT_EQ(row.sells.at(static_cast<std::size_t>(item("hail_buoy"))), 9);
        EXPECT_EQ(row.sells.at(pods),
                  prices["species"]["vellid"]["sells"]["scoop_pod"].get<int>() + 2);
        EXPECT_FALSE(page->session().species_buys(item("seed_case")));
        EXPECT_EQ(row.buys.at(static_cast<std::size_t>(item("gnat"))), 7);
    }
    // (A fleet met on a journey trades at its people's own prices.)
    game.run.game->subsystems().get<games::common::travel_subsystem>().journey().active = true;
    {
        const auto* const page = open_trade(game, 2);
        ASSERT_NE(page, nullptr);
        EXPECT_TRUE(page->session().species_buys(item("seed_case")));
        EXPECT_FALSE(page->session().species_buys(item("gnat")));
    }
}

TEST(long_ebb_rules, the_trade_page_opens_in_the_games_words_and_a_deal_changes_the_hold) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_trade");
    ASSERT_TRUE(game.begin());
    auto* const page = open_trade(game, 2);
    ASSERT_NE(page, nullptr) << "the trade page does not open";
    game.walk->run_ticks(2);
    EXPECT_EQ(game.walk->screen_name(), "trade");
    EXPECT_EQ(game.run.session->screens().top()->layout().width, 1920);
    const auto layout = nlohmann::json::parse(text_of("layouts/trade.json"));
    // The Vellid sell the scoop pod and buy the seed cases; the page lists what each side has, a
    // row to each item, under a heading for its family (the heading takes a row of its own).
    const auto& data = game.run.host->data();
    const int seeds = data.items->find("seed_case"), chart = data.items->find("scoop_pod");
    EXPECT_TRUE(page->session().species_sells(chart));
    EXPECT_TRUE(page->session().species_buys(seeds));
    const auto left = page->player_lines();
    const auto right = page->species_lines();
    ASSERT_FALSE(left.empty());
    ASSERT_FALSE(right.empty());
    EXPECT_LT(left[0].item, 0) << "the first row of each list is a heading";
    EXPECT_LT(right[0].item, 0);
    const auto row_of = [](const std::vector<games::screens::trade_line>& list, int item) {
        const auto at = std::ranges::find(list, item, &games::screens::trade_line::item);
        return at == list.end() ? -1 : static_cast<int>(at - list.begin());
    };
    const int case_row = row_of(left, seeds), chart_row = row_of(right, chart);
    ASSERT_GE(case_row, 0);
    ASSERT_GE(chart_row, 0);
    ASSERT_LT(case_row, 6);
    ASSERT_LT(chart_row, 6);
    ASSERT_EQ(game.run.game->hold_count_of("seed_case"), std::optional<long long>(6));
    ASSERT_EQ(game.run.game->hold_count_of("scoop_pod"), std::optional<long long>(2));
    // A seed case (five) for a pod (three): within the three the game gives away.
    click(*game.walk, middle_of(layout.at("page").at("left_rows")[case_row]));
    click(*game.walk, middle_of(layout.at("page").at("right_rows")[chart_row]));
    click(*game.walk, middle_of(layout.at("page").at("buttons")[0].at("area")));
    EXPECT_EQ(game.run.game->hold_count_of("seed_case"), std::optional<long long>(5));
    EXPECT_EQ(game.run.game->hold_count_of("scoop_pod"), std::optional<long long>(3));
}

TEST(long_ebb_rules, a_list_of_the_trade_page_with_more_than_six_scrolls_by_wheel_and_arrows) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_trade_scroll");
    ASSERT_TRUE(game.begin());
    auto* const page = open_trade(game, 2);
    ASSERT_NE(page, nullptr) << "the trade page does not open";
    game.walk->run_ticks(2);
    const auto layout = nlohmann::json::parse(text_of("layouts/trade.json"));
    const auto& rows = layout.at("page").at("left_rows");
    const auto& buttons = layout.at("page").at("buttons");
    // (The page's four buttons come first, then the arrows over and under each list.)
    const auto up = middle_of(buttons[4].at("area")), down = middle_of(buttons[5].at("area"));
    // The new tug carries more kinds of loose thing than the list has rows: its lines are those
    // of each family, a heading before them (the first line is the heading of the parts).
    const auto lines = page->player_lines();
    ASSERT_GT(lines.size(), rows.size());
    ASSERT_LT(lines[0].item, 0);
    ASSERT_GE(lines[1].item, 0);
    ASSERT_GE(lines[2].item, 0);
    ASSERT_GE(lines.back().item, 0);
    const auto notch = [&](const char* code) {
        game.walk->feed(key(code, true));
        game.walk->feed(key(code, false));
        game.walk->run_ticks(2);
    };
    const auto point_at = [&](std::pair<int, int> at) {
        game.walk->feed({input::input_event::kind::pointer, {}, false, at.first, at.second});
        game.walk->run_ticks(2);
    };
    // The page names the item the pointer is on, by the line the record gives each.
    const auto named = [&](std::size_t row) {
        point_at(middle_of(rows[row]));
        return page->caption();
    };
    const auto line_of = [&](int item) {
        return layout.at("words").at("about").at(static_cast<std::size_t>(item)).get<std::string>();
    };
    EXPECT_EQ(named(1), line_of(lines[1].item));
    // A notch of the wheel moves it a line, and back; the pointer on the heading's row names
    // nothing new (a heading is not an item).
    notch("mouse:wheel_down");
    EXPECT_EQ(page->caption(), line_of(lines[2].item));
    notch("mouse:wheel_up");
    EXPECT_EQ(page->caption(), line_of(lines[1].item));
    EXPECT_EQ(named(0), line_of(lines[1].item)) << "a heading's row names no item";
    // The arrow under the list brings the lines past its sixth row into view, and the arrow over
    // it brings the first back.
    const auto beyond = static_cast<int>(lines.size() - rows.size());
    for (int i = 0; i < beyond; ++i)
        click(*game.walk, down);
    EXPECT_EQ(named(rows.size() - 1), line_of(lines.back().item));
    for (int i = 0; i < beyond; ++i)
        click(*game.walk, up);
    EXPECT_EQ(named(1), line_of(lines[1].item));
    EXPECT_TRUE(page->session().offered(games::trade::category::components).empty())
        << "scrolling puts nothing on the table";
}

TEST(long_ebb_rules, a_refused_deal_at_the_sesh_says_why_and_spends_nothing) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_refusals");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    const auto item = [&](const char* id) { return data.items->find(id); };
    auto view = game.view();
    view.cargo().add(item("spin_coil"), 4);
    view.cargo().add(item("star_compass"), 2);
    auto* const page = open_trade(game, 4);
    ASSERT_NE(page, nullptr);
    game.walk->run_ticks(2);
    const auto layout = nlohmann::json::parse(text_of("layouts/trade.json"));
    const auto words = layout.at("words").at("refusals");
    auto& session = const_cast<games::trade::session&>(page->session());
    const auto deal = [&] {
        click(*game.walk, middle_of(layout.at("page").at("buttons")[0].at("area")));
    };
    const auto coils = game.run.game->hold_count_of("spin_coil");
    const auto clocks = game.run.game->hold_count_of("star_compass");
    const auto gnats = game.run.game->hold_count_of("gnat");
    const auto spent = [&] {
        return game.run.game->hold_count_of("spin_coil") != coils ||
               game.run.game->hold_count_of("star_compass") != clocks ||
               game.run.game->hold_count_of("gnat") != gnats;
    };
    EXPECT_EQ(page->said(), "") << "nothing is said before a deal is tried";
    // Nothing on the table.
    deal();
    EXPECT_EQ(page->said(), words.at("nothing").get<std::string>());
    // Something asked, nothing offered.
    ASSERT_EQ(session.request(item("gnat")), games::trade::status::ok);
    deal();
    EXPECT_EQ(page->said(), words.at("nothing_offered").get<std::string>());
    // Something offered, nothing asked.
    session.cancel(games::trade::category::components);
    ASSERT_EQ(session.offer(item("star_compass")), games::trade::status::ok);
    deal();
    EXPECT_EQ(page->said(), words.at("nothing_asked").get<std::string>());
    // Two Ebb clocks (four) for a lance emitter (nine): not enough.
    ASSERT_EQ(session.offer(item("star_compass")), games::trade::status::ok);
    ASSERT_EQ(session.request(item("lance_emitter")), games::trade::status::ok);
    deal();
    EXPECT_EQ(page->said(), words.at("not_enough").get<std::string>());
    // Two spin coils (twelve) for a gnat (two): more than the Shoal gives away.
    session.cancel(games::trade::category::components);
    ASSERT_EQ(session.offer(item("spin_coil")), games::trade::status::ok);
    ASSERT_EQ(session.offer(item("spin_coil")), games::trade::status::ok);
    ASSERT_EQ(session.request(item("gnat")), games::trade::status::ok);
    deal();
    EXPECT_EQ(page->said(), words.at("too_much").get<std::string>());
    EXPECT_FALSE(spent()) << "a refused deal takes nothing";
    EXPECT_EQ(session.offered(games::trade::category::components).size(), 2u)
        << "and leaves the table as it was";
    // A fair deal says nothing, and settles.
    session.cancel(games::trade::category::components);
    ASSERT_EQ(session.offer(item("spin_coil")), games::trade::status::ok);
    ASSERT_EQ(session.request(item("gnat")), games::trade::status::ok);
    ASSERT_EQ(session.request(item("gnat")), games::trade::status::ok);
    deal();
    EXPECT_EQ(page->said(), "");
    EXPECT_EQ(game.run.game->hold_count_of("spin_coil"), coils.value() - 1);
}

TEST(long_ebb_rules, the_sesh_have_no_use_for_a_hold_with_nothing_they_buy) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_no_use");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    auto view = game.view();
    for (const char* id : {"spin_coil", "thrust_bell", "lance_lens", "fore_screen", "aft_screen",
                           "cell_stack", "star_compass", "range_eye", "hornet", "scoop_pod",
                           "plating", "seed_case", "tide_chart", "ballast_ice"}) {
        const auto held = game.run.game->hold_count_of(id).value_or(0);
        view.cargo().add(data.items->find(id), -static_cast<int>(held));
    }
    auto* const page = open_trade(game, 4);
    ASSERT_NE(page, nullptr);
    game.walk->run_ticks(2);
    const auto layout = nlohmann::json::parse(text_of("layouts/trade.json"));
    auto& session = const_cast<games::trade::session&>(page->session());
    ASSERT_EQ(session.request(data.items->find("gnat")), games::trade::status::ok);
    click(*game.walk, middle_of(layout.at("page").at("buttons")[0].at("area")));
    EXPECT_EQ(page->said(), layout.at("words").at("refusals").at("no_use").get<std::string>());
}

TEST(long_ebb_rules, a_loan_is_paid_with_ice_or_with_parts_on_the_one_table_and_through_an_offer) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_loans");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    const auto item = [&](const char* id) { return data.items->find(id); };
    // The loans and the ice are resources: their own table, four places more than the other's.
    EXPECT_EQ(data.numbers.resource_places, 8);
    for (const char* id : {"tide_chart", "keel_weld", "wake_line", "ballast_ice"})
        EXPECT_EQ(data.items->category_of(item(id)), games::trade::category::resources) << id;
    EXPECT_EQ(data.items->category_of(item("seed_case")), games::trade::category::components);
    // The page is one page with one table (parts and goods settle in one deal): a seed case (five)
    // does not pay for a loan (fourteen), seven ice (fourteen) does, and so do two Ebb clocks
    // (sixteen). Everything is put on the table by clicks, as a player does it, so the table must
    // have the places: seven ice are seven places.
    auto view = game.view();
    view.cargo().add(item("star_compass"), 2);
    view.cargo().add(item("ballast_ice"), 7);
    view.cargo().add(item("seed_case"), 1);
    auto* page = open_trade(game, 2);
    ASSERT_NE(page, nullptr);
    game.walk->run_ticks(2);
    const auto layout = nlohmann::json::parse(text_of("layouts/trade.json"));
    const auto accept = middle_of(layout.at("page").at("buttons")[0].at("area"));
    const auto& session = page->session();
    using games::trade::category;
    EXPECT_TRUE(session.one_table());
    EXPECT_TRUE(put_by_click(*game.walk, *page, layout, false, item("seed_case")));
    EXPECT_TRUE(put_by_click(*game.walk, *page, layout, true, item("tide_chart")));
    EXPECT_FALSE(session.acceptable(category::resources));
    EXPECT_FALSE(session.acceptable(category::components));
    click(*game.walk, accept);
    EXPECT_EQ(game.run.game->hold_count_of("tide_chart").value_or(0), 0) << "five does not pay";
    game.run.session->screens().pop();
    page = open_trade(game, 2);
    ASSERT_NE(page, nullptr);
    game.walk->run_ticks(2);
    for (int i = 0; i < 7; ++i)
        EXPECT_TRUE(put_by_click(*game.walk, *page, layout, false, item("ballast_ice"))) << i;
    EXPECT_TRUE(put_by_click(*game.walk, *page, layout, true, item("tide_chart")));
    EXPECT_EQ(page->session().offered(category::resources).size(), 7u);
    EXPECT_TRUE(page->session().acceptable(category::resources)) << "seven ice, fourteen";
    click(*game.walk, accept);
    EXPECT_EQ(game.run.game->hold_count_of("tide_chart"), std::optional<long long>(1));
    EXPECT_EQ(game.run.game->hold_count_of("ballast_ice").value_or(0), 0);
    game.run.session->screens().pop();
    // Parts pay as well: two Ebb clocks, sixteen, on the one table too.
    page = open_trade(game, 2);
    ASSERT_NE(page, nullptr);
    game.walk->run_ticks(2);
    EXPECT_TRUE(put_by_click(*game.walk, *page, layout, false, item("star_compass")));
    EXPECT_TRUE(put_by_click(*game.walk, *page, layout, false, item("star_compass")));
    EXPECT_TRUE(put_by_click(*game.walk, *page, layout, true, item("tide_chart")));
    EXPECT_TRUE(page->session().acceptable(category::components));
    game.run.session->screens().pop();
    // Through the offer the same loan is paid with parts, two Ebb clocks (ten) for the chart
    // (nine), and settles whole: the hold shows the loan and, of the three Ebb clocks it had, the
    // one over.
    auto* const offer = open_trade(game, 2, "vellid_chart");
    ASSERT_NE(offer, nullptr);
    auto& joined = const_cast<games::trade::session&>(offer->session());
    EXPECT_TRUE(joined.one_table());
    EXPECT_EQ(joined.offer(item("star_compass")), games::trade::status::ok);
    EXPECT_EQ(joined.offer(item("star_compass")), games::trade::status::ok);
    EXPECT_EQ(joined.request(item("tide_chart")), games::trade::status::ok);
    EXPECT_TRUE(joined.acceptable(games::trade::category::components));
    game.walk->run_ticks(2);
    click(*game.walk, middle_of(layout.at("page").at("buttons")[0].at("area")));
    EXPECT_EQ(game.run.game->hold_count_of("star_compass"), std::optional<long long>(1));
    EXPECT_EQ(game.run.game->hold_count_of("tide_chart"), std::optional<long long>(2));
}

TEST(long_ebb_rules, a_conversations_offer_trades_at_its_own_row_of_the_species) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_offer");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    ASSERT_EQ(data.talk_prices.size(), 4u);
    EXPECT_EQ(data.one_table_offers.size(), 4u);
    const auto chart = data.items->find("tide_chart"), compass = data.items->find("star_compass"),
               seeds = data.items->find("seed_case");
    // The offer is a whole row: the Vellid's chart at nine, and nothing else of theirs.
    auto* const page = open_trade(game, 2, "vellid_chart");
    ASSERT_NE(page, nullptr) << "the offer's trade page does not open";
    EXPECT_TRUE(page->session().species_sells(chart));
    EXPECT_TRUE(page->session().species_buys(compass));
    EXPECT_FALSE(page->session().species_buys(seeds)) << "the offer replaces the whole row";
    game.run.session->screens().pop();
    // An offer that does not exist opens no page.
    EXPECT_EQ(open_trade(game, 2, "no_such_offer"), nullptr);
}

TEST(long_ebb_rules, the_conversations_see_the_day_the_place_and_what_the_tug_holds) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_where");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    auto& vars = view.vars();
    auto& actions = game.service<games::hooks::talk_actions>();
    // The day is the game's own variable; as a conversation opens, the graphs' copy follows it.
    vars["mod.long-ebb.day"] = 14;
    actions.refresh(view, vars);
    EXPECT_EQ(vars["ebb.day"], 14);
    EXPECT_EQ(vars["ebb.place"], 1) << "a new game starts at Harbour, the system numbered 0";
    EXPECT_EQ(vars["ebb.drowned"], 0);
    EXPECT_EQ(vars["have.seed_case"], 6);
    EXPECT_EQ(vars["have.tide_chart"], 0);
    // And the action the graphs start with answers the same, from the day it is then.
    vars["mod.long-ebb.day"] = 16;
    std::map<std::string, std::int64_t> talk_vars = vars;
    games::hooks::talk_call call{5, "ebb", "where", &talk_vars, [](bool) {}};
    const auto result = actions.run(view, call);
    EXPECT_TRUE(result.handled);
    EXPECT_EQ(talk_vars["ebb.day"], 16);
    // The pod's trip ends the game on the deadline, for the graphs too.
    game.service<games::hooks::world_events>().ship_lost(view);
    EXPECT_EQ(vars["ebb.day"], 40);
    EXPECT_EQ(vars["mod.long-ebb.day"], 40);
}

TEST(long_ebb_rules, a_talk_table_the_dialogs_name_must_be_one_the_game_gives) {
    SKIP_WITHOUT_LARGE_FILES();
    // Every table the game's own dialogs name is there (the game starts); a dialog that names
    // another stops the load, naming the file and the table.
    const auto dir = fresh_dir("starspeed_long_ebb_rules_tables");
    long_ebb_run run(dir);
    auto extra = std::make_unique<vfs::memory_source>();
    extra->add("dialog/more.json", R"({"actions": ["trade_special:no_such_table"]})");
    run.files.mount("extra", std::move(extra));
    const auto started = run.start();
    ASSERT_FALSE(started);
    EXPECT_NE(std::string(started.message()).find("dialog/more.json"), std::string::npos)
        << started.message();
    EXPECT_NE(std::string(started.message()).find("no_such_table"), std::string::npos);
}

TEST(long_ebb_rules, a_page_that_a_talk_opens_at_a_table_without_prices_does_not_open) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_empty_table");
    ASSERT_TRUE(game.begin());
    // A table of the game that trades nothing opens no page (and a name it does not have none).
    auto data = game.run.host->data();
    data.talk_prices["empty_table"] = games::trade::price_row(data.items->size());
    game.run.game->use_game_data(data);
    EXPECT_EQ(open_trade(game, 2, "empty_table"), nullptr);
    EXPECT_EQ(open_trade(game, 2, "no_such_table"), nullptr);
    EXPECT_NE(open_trade(game, 2, "vellid_second"), nullptr);
}

TEST(long_ebb_rules, the_engine_room_opens_with_the_new_ship_and_draws) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_engine_room");
    ASSERT_TRUE(game.begin());
    auto room = game.run.game->make_named("engine_room", {});
    ASSERT_NE(room, nullptr) << "the engine room does not open";
    game.run.session->screens().push(std::move(room));
    game.walk->run_ticks(2);
    EXPECT_EQ(game.walk->screen_name(), "engine_room");
    EXPECT_EQ(game.run.session->screens().top()->layout().width, 1920);
    // The room shows the parts of the ship: it is not the same picture as the chart's.
    const auto room_picture = game.walk->picture_hash();
    game.run.session->screens().pop();
    game.walk->run_ticks(2);
    EXPECT_NE(game.walk->picture_hash(), room_picture);
}

TEST(long_ebb_rules,
     a_hit_knocks_out_one_working_part_for_each_forty_points_and_the_rest_wears_the_hull) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_hits");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    auto& ship = view.player_model();
    auto& rng = view.random();
    ASSERT_EQ(ship.fitted_count(), 18);
    const auto effect = games::hooks::hit_effect::breaks;
    auto* const declared = ship.declared();
    // Under forty points nothing breaks, and all of it is left over (the fight counts a hit's
    // points less what is left over as what the ship took): it wears the hull, to the nearest of
    // eight points a percent.
    EXPECT_EQ(ship.hit(effect, 39, rng), 39);
    EXPECT_EQ(ship.hit(effect, 0, rng), 0);
    EXPECT_EQ(ship.fitted_count(), 18);
    EXPECT_EQ(declared->hull, 95);
    // Forty breaks one part where it lands, or, on the bare hull, wears five percent. No plating
    // and no spare goes either way.
    const auto spares = declared->spares;
    for (int i = 0; i < 6; ++i) {
        const int fitted = ship.fitted_count(), hull = declared->hull;
        const int left = ship.hit(effect, 40, rng);
        EXPECT_EQ(ship.fitted_count(), left == 0 ? fitted - 1 : fitted);
        EXPECT_EQ(declared->hull, left == 0 ? hull : hull - 5);
    }
    // A hit of thirty parts takes every working part of the bay it fell on and says in points how
    // much it could not find, which the hull takes: here more than there is of it.
    const int fitted = ship.fitted_count();
    const int left = ship.hit(effect, 40 * 30, rng);
    EXPECT_EQ(left, 40 * (30 - (fitted - ship.fitted_count())));
    EXPECT_GT(left, 800);
    EXPECT_EQ(declared->hull, 0);
    EXPECT_EQ(declared->spares, spares);
}

TEST(long_ebb_rules, the_hit_is_dealt_to_the_five_bays_and_the_bare_hull_as_the_ship_file_says) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_bays");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    auto& rng = view.random();
    std::map<int, int> seen;
    for (int i = 0; i < 500; ++i) {
        auto ship = view.player_model().clone();
        ship->hit(games::hooks::hit_effect::breaks, 40, rng);
        ++seen[ship->last_hit()];
    }
    // The drive, lance, screens, power and eyes, then the bare hull: of 500 hits 50, 75, 100, 50,
    // 75 and 150 are to be looked for (the generator is the game's own).
    ASSERT_EQ(seen.size(), 6u);
    const int expected[] = {50, 75, 100, 50, 75, 150};
    for (const auto& [bay, count] : seen) {
        ASSERT_LT(bay, 6);
        EXPECT_GT(count, expected[bay] / 2) << bay;
        EXPECT_LT(count, expected[bay] * 3 / 2) << bay;
    }
}

TEST(long_ebb_rules, a_lost_tug_reaches_harbour_on_the_deadline_day_with_the_ship_it_has) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_pod");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    auto& events = game.service<games::hooks::world_events>();
    const auto trip = events.pod(view);
    EXPECT_FALSE(trip.replaces_ship);
    EXPECT_FALSE(trip.restocks);
    EXPECT_EQ(trip.days, 0);
    EXPECT_EQ(trip.home_species, view.species_of("warden")) << "the pod goes home to Harbour";
    view.vars()["mod.long-ebb.day"] = 12;
    events.ship_lost(view);
    EXPECT_EQ(view.vars()["mod.long-ebb.day"], 40);
}

TEST(long_ebb_rules, a_conversation_opens_the_trade_page_by_its_action_and_the_offers_name) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_talk_actions");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    auto& actions = game.service<games::hooks::talk_actions>();
    games::hooks::talk_call call;
    call.species = 2;
    call.name = "trade";
    auto result = actions.run(view, call);
    EXPECT_TRUE(result.handled);
    EXPECT_EQ(result.follow_up, "trade");
    call.name = "trade_special";
    call.arg = "vellid_chart";
    result = actions.run(view, call);
    EXPECT_TRUE(result.handled);
    EXPECT_EQ(result.follow_up, "trade_special:vellid_chart");
    call.name = "no_such_action";
    EXPECT_FALSE(actions.run(view, call).handled);
}

namespace {

/// A file, as text.
std::string file_text(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

/// The system of the cluster at a place of its file.
entt::entity system_at(started_game& game, int index) {
    for (const auto e : game.run.game->world().view<games::star_system_info>())
        if (game.run.game->world().get<games::star_system_info>(e).index == index)
            return e;
    return entt::null;
}

/// The player's ship.
entt::entity player_of(started_game& game) {
    for (const auto e : game.run.game->world().view<games::player_tag, games::location>())
        return e;
    return entt::null;
}

/// The ship brought to a system of the cluster, and its page put on top of the session: the page
/// (null if the game shows none).
games::screens::system_screen* page_at(started_game& game, int index) {
    auto& world = game.run.game->world();
    world.get<games::location>(player_of(game)).system = system_at(game, index);
    // (The tug is there, as a journey leaves it: the place is known.)
    world.get<games::star_system_info>(system_at(game, index)).trailer[1] = 1;
    // (And its deposits are read: a probe has scanned it.)
    world.get<games::star_system_info>(system_at(game, index)).trailer[2] = 1;
    auto screen = game.run.game->make_page_here();
    auto* const page = dynamic_cast<games::screens::system_screen*>(screen.get());
    if (page) {
        game.run.session->screens().push(std::move(screen));
        game.walk->run_ticks(2);
    }
    return page;
}

/// The page's cursor brought to mining, and mining pressed once. The page says what came of it.
void mine_once(started_game& game, games::screens::system_screen& page) {
    for (int i = 0; i < 6 && page.chosen_action() != 2; ++i)
        press(*game.walk, "key:down");
    ASSERT_EQ(page.chosen_action(), 2);
    ASSERT_TRUE(press(*game.walk, "key:return"));
}

/// How many pods the ship has, as the page keeps them (the hold is made at the first mining).
games::survey::mining_hold& hold_of(started_game& game) {
    auto& world = game.run.game->world();
    const auto player = player_of(game);
    return world.get_or_emplace<games::survey::mining_hold>(
        player, games::survey::mining_hold{0, std::vector<int>(1)});
}

/// The ship given scoop pods, so many in all: the pods are the items of the hold, which mining
/// spends.
void set_pods(started_game& game, int count) {
    auto& cargo = game.run.game->world().get<games::trade::ship_cargo>(player_of(game));
    const auto item = game.run.host->data().items->find("scoop_pod");
    cargo.goods.add(item, count - cargo.goods.count(item));
}

/// How many ballast ice the ship carries.
int ice_aboard(started_game& game) {
    const auto item = game.run.host->data().items->find("ballast_ice");
    return game.run.game->world().get<games::trade::ship_cargo>(player_of(game)).goods.count(item);
}

/// How many deposits of a system are still to be mined.
int deposits_left(started_game& game, int index) {
    int left = 0;
    for (const auto slot :
         game.run.game->world().get<games::system_deposits>(system_at(game, index)).slots)
        left += slot != games::survey::no_deposit && !games::survey::is_mined(slot);
    return left;
}

} // namespace

TEST(long_ebb_rules, a_journeys_end_shows_the_system_page_laid_out_in_the_games_own_frame) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_arrival");
    ASSERT_TRUE(game.begin());
    // (Nobody that is met is in a mood to fight: the journey ends where it is flown to.)
    for (const int species : {2, 3, 4, 5})
        game.view().vars()["species." + std::to_string(species) + ".standing"] = 0;
    ASSERT_TRUE(press(*game.walk, "key:."));      // (the next system out: Margin)
    ASSERT_TRUE(press(*game.walk, "key:return")); // (the drive)
    // (The journey ends in the cockpit at the system; the page comes with the probe.)
    for (int tick = 0; tick < 4000 && game.walk->screen_name() != "cockpit"; tick += 10)
        ASSERT_TRUE(game.walk->run_ticks(10));
    for (int tick = 0; tick < 2000; tick += 10) {
        const auto* const cockpit =
            dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
        if (cockpit && !cockpit->driving() && !cockpit->coming_in())
            break;
        ASSERT_TRUE(game.walk->run_ticks(10));
    }
    ASSERT_TRUE(press(*game.walk, "key:p"));
    for (int tick = 0; tick < 4000 && game.walk->screen_name() != "system_view"; tick += 10)
        ASSERT_TRUE(game.walk->run_ticks(10));
    ASSERT_EQ(game.walk->screen_name(), "system_view")
        << "the probe brings the page of the system the journey reached";
    const auto* const page =
        dynamic_cast<games::screens::system_screen*>(game.run.session->screens().top());
    ASSERT_NE(page, nullptr);
    EXPECT_EQ(page->layout().width, 1920);
    EXPECT_EQ(page->layout().height, 1080);
    // The page is the game's file, not the original games' layout.
    const auto file = nlohmann::json::parse(text_of("layouts/system_view.json"));
    EXPECT_EQ(page->layout_record().frame.x, file.at("frame").at("x").get<int>());
    EXPECT_EQ(page->layout_record().menu.at.y, file.at("menu").at("y").get<int>());
    const auto& picture = game.run.session->draw();
    EXPECT_EQ(picture.width, 1920);
    EXPECT_EQ(picture.height, 1080);
    // The page names the species by the game's own words, not by their numbers.
    const auto& strings = game.run.game->content_of_game().strings();
    ASSERT_NE(strings.find("species.name.0"), nullptr);
    EXPECT_EQ(*strings.find("species.name.0"), "Vellid");
    EXPECT_EQ(*strings.find("species.name.3"), "Warden");
}

TEST(long_ebb_rules, mining_at_lowwater_gives_one_ballast_ice_for_a_pod_and_a_deposit) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_mining");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(deposits_left(game, 6), 5) << "Lowwater has five deposits";
    auto* const page = page_at(game, 6);
    ASSERT_NE(page, nullptr);
    // The ship starts with one pod; with it spent (set to none here) nothing is mined, and the
    // page says why.
    EXPECT_EQ(ice_aboard(game), 0);
    set_pods(game, 0);
    mine_once(game, *page);
    EXPECT_EQ(page->message(), "No scoop pod to mine with.");
    EXPECT_EQ(deposits_left(game, 6), 5);
    // Three pods mine three deposits, one ice each, and are used up.
    auto& hold = hold_of(game);
    set_pods(game, 3);
    for (int mined = 1; mined <= 3; ++mined) {
        mine_once(game, *page);
        EXPECT_EQ(page->message(), "One ballast ice aboard.");
        EXPECT_EQ(ice_aboard(game), mined);
        EXPECT_EQ(hold.pods, 3 - mined);
        EXPECT_EQ(deposits_left(game, 6), 5 - mined);
    }
    mine_once(game, *page);
    EXPECT_EQ(page->message(), "No scoop pod to mine with.");
    EXPECT_EQ(ice_aboard(game), 3);
    // Two more pods mine the last two, and then there is nothing left to mine, pod or none.
    set_pods(game, 3);
    mine_once(game, *page);
    mine_once(game, *page);
    EXPECT_EQ(ice_aboard(game), 5);
    EXPECT_EQ(hold.pods, 1);
    mine_once(game, *page);
    EXPECT_EQ(page->message(), "Nothing here to mine.");
    EXPECT_EQ(ice_aboard(game), 5);
    EXPECT_EQ(hold.pods, 1);
    // The page shows the deposits as mined.
    game.walk->run_ticks(1);
    EXPECT_EQ(deposits_left(game, 6), 0);
}

TEST(long_ebb_rules, what_was_mined_is_kept_by_a_saved_game_and_a_loaded_one) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_mining_save");
    ASSERT_TRUE(game.begin());
    auto* const page = page_at(game, 6);
    ASSERT_NE(page, nullptr);
    set_pods(game, 4);
    mine_once(game, *page);
    mine_once(game, *page);
    ASSERT_EQ(ice_aboard(game), 2);
    ASSERT_TRUE(game.run.game->save_to(game.run.game->save_file_named("mined")));
    // More is mined after the save; the loaded game has what the save held.
    mine_once(game, *page);
    ASSERT_EQ(ice_aboard(game), 3);
    auto loaded = game.run.game->load_from(game.run.game->save_file_named("mined"));
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(ice_aboard(game), 2);
    EXPECT_EQ(hold_of(game).pods, 2);
    EXPECT_EQ(hold_of(game).stock, (std::vector<int>{2}));
    EXPECT_EQ(deposits_left(game, 6), 3);
    // (And it saves again as it was saved.)
    ASSERT_TRUE(game.run.game->save_to(game.run.game->save_file_named("mined_again")));
    EXPECT_EQ(file_text(game.run.game->save_file_named("mined")),
              file_text(game.run.game->save_file_named("mined_again")));
}

TEST(long_ebb_rules, each_deposit_mined_at_the_guarded_system_is_counted_and_none_elsewhere) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_guarded");
    ASSERT_TRUE(game.begin());
    // (The script finds it by its name.)
    const auto cluster = nlohmann::json::parse(text_of("clusters/1.json"));
    const auto& systems = cluster.at("systems");
    const int guarded =
        static_cast<int>(std::ranges::find(systems, "Slag",
                                           [](const auto& system) {
                                               return system.at("name").template get<std::string>();
                                           }) -
                         systems.begin());
    auto view = game.view();
    set_pods(game, 20);
    auto* const lowwater = page_at(game, 6);
    ASSERT_NE(lowwater, nullptr);
    mine_once(game, *lowwater);
    mine_once(game, *lowwater);
    EXPECT_EQ(view.vars()["mod.long-ebb.slag_mined"], 0) << "ice from a free system is nobody's";
    game.run.session->screens().pop();
    auto* const slag = page_at(game, guarded);
    ASSERT_NE(slag, nullptr);
    for (int mined = 1; mined <= 4; ++mined) {
        mine_once(game, *slag);
        EXPECT_EQ(view.vars()["mod.long-ebb.slag_mined"], mined);
    }
    mine_once(game, *slag);
    EXPECT_EQ(view.vars()["mod.long-ebb.slag_mined"], 4) << "a fifth mining finds nothing";
    EXPECT_EQ(ice_aboard(game), 6);
}

#ifndef _WIN32
TEST(long_ebb_rules, the_economy_solvers_mining_is_what_the_game_really_does) {
    SKIP_WITHOUT_LARGE_FILES();
    // The solver (tools/solve_economy.py) is asked what its search assumes mining does, at each
    // system and for each number of pods the ship may have: the pods and the ice left after
    // mining until nothing more can be mined.
    const auto out = test_files::temp_root() / "starspeed_long_ebb_mining_model.json";
    const std::string command = "python3 -I \"" + game_dir + "/tools/solve_economy.py\" --game \"" +
                                game_dir + "\" --mining-model > \"" + out.string() + "\"";
    if (std::system(command.c_str()) != 0)
        GTEST_SKIP() << "python3 is not available to ask the solver";
    const auto model = nlohmann::json::parse(file_text(out));
    started_game game("starspeed_long_ebb_rules_mining_model");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(model.size(), 7u);
    for (const auto& system : model) {
        const int index = system.at("index").get<int>();
        auto* const page = page_at(game, index);
        ASSERT_NE(page, nullptr);
        auto& world = game.run.game->world();
        const auto here = system_at(game, index);
        const auto item = game.run.host->data().items->find("ballast_ice");
        // (What the page offers: the cursor is on mining only where there is somebody else to
        // talk to, so it is put there.)
        for (const auto& row : system.at("results")) {
            // The system as it was found: every deposit unmined, no ice, the pods the row gives.
            for (auto& slot : world.get<games::system_deposits>(here).slots)
                if (slot != games::survey::no_deposit)
                    slot = static_cast<std::uint8_t>(slot & 0x0F);
            auto& goods = world.get<games::trade::ship_cargo>(player_of(game)).goods;
            goods.add(item, -goods.count(item));
            set_pods(game, row.at("pods").get<int>());
            for (int tries = 0; tries < 12; ++tries)
                mine_once(game, *page);
            const std::string where = system.at("name").get<std::string>() + " with " +
                                      std::to_string(row.at("pods").get<int>()) + " pods";
            EXPECT_EQ(hold_of(game).pods, row.at("pods_left").get<int>()) << where;
            EXPECT_EQ(ice_aboard(game), row.at("ice").get<int>()) << where;
            EXPECT_EQ(deposits_left(game, index), row.at("deposits_left").get<int>()) << where;
        }
        // The solver's count of deposits is the system's own.
        EXPECT_EQ(system.at("deposits").get<int>(),
                  static_cast<int>(std::ranges::count_if(
                      world.get<games::system_deposits>(here).slots,
                      [](std::uint8_t slot) { return slot != games::survey::no_deposit; })));
        game.run.session->screens().pop();
    }
}
#endif

TEST(long_ebb_rules,
     a_part_taken_out_in_the_engine_room_is_offered_in_a_trade_and_put_back_it_is_not) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_loose_parts");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    const int coil = data.items->find("spin_coil");
    const auto layout = nlohmann::json::parse(text_of("layouts/engine_room.json"));
    // The drive's first socket holds a spin coil; the open slots on the right are the ship's
    // spares.
    const auto socket = middle_of(layout.at("picks")[0][0].at("area"));
    const auto offered = [&] {
        auto* const page = open_trade(game, 4); // (the Sesh buy coils)
        EXPECT_NE(page, nullptr);
        const auto left = games::screens::trade_page::left_items(page->session());
        const bool listed = std::ranges::find(left, coil) != left.end();
        game.run.session->screens().pop();
        return listed;
    };
    // A click on the socket: the pointer comes to it (the first place is not a movement), then
    // presses.
    const auto in_room = [&] {
        auto room = game.run.game->make_named("engine_room", {});
        ASSERT_NE(room, nullptr);
        game.run.session->screens().push(std::move(room));
        game.walk->run_ticks(3);
        game.walk->feed(
            {input::input_event::kind::pointer, {}, false, socket.first + 3, socket.second});
        game.walk->run_ticks(2);
        click(*game.walk, socket);
        ASSERT_TRUE(press(*game.walk, "key:escape"));
        game.walk->run_ticks(3);
    };
    EXPECT_EQ(game.run.game->hold_count_of("spin_coil"), std::optional<long long>(0));
    EXPECT_FALSE(offered()) << "none is loose at the start";
    in_room();
    EXPECT_NE(game.walk->screen_name(), "engine_room") << "the room is left";
    EXPECT_EQ(game.run.game->hold_count_of("spin_coil"), std::optional<long long>(1));
    EXPECT_TRUE(offered()) << "the loose coil is in the offer list";
    in_room();
    EXPECT_EQ(game.run.game->hold_count_of("spin_coil"), std::optional<long long>(0));
    EXPECT_FALSE(offered()) << "put back in its socket, it is not offered";
}

TEST(long_ebb_rules,
     a_part_taken_out_in_the_engine_room_from_a_trade_page_is_offered_on_that_page) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_loose_parts_page");
    ASSERT_TRUE(game.begin());
    const int coil = game.run.host->data().items->find("spin_coil");
    const auto room = nlohmann::json::parse(text_of("layouts/engine_room.json"));
    const auto page_layout = nlohmann::json::parse(text_of("layouts/trade.json"));
    const auto socket = middle_of(room.at("picks")[0][0].at("area"));
    auto* const page = open_trade(game, 4); // (the Sesh buy coils)
    ASSERT_NE(page, nullptr);
    game.walk->run_ticks(3);
    const auto listed = [&] {
        const auto left = games::screens::trade_page::left_items(page->session());
        return std::ranges::find(left, coil) != left.end();
    };
    EXPECT_FALSE(listed());
    // The Engine button is the third (the page has no Other button); in the room the coil is taken
    // out, and Escape leaves.
    click(*game.walk, middle_of(page_layout.at("page").at("buttons")[2].at("area")));
    ASSERT_EQ(game.walk->screen_name(), "engine_room");
    game.walk->run_ticks(3);
    game.walk->feed(
        {input::input_event::kind::pointer, {}, false, socket.first + 3, socket.second});
    game.walk->run_ticks(2);
    click(*game.walk, socket);
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(3);
    ASSERT_EQ(game.walk->screen_name(), "trade");
    EXPECT_EQ(game.run.game->hold_count_of("spin_coil"), std::optional<long long>(1));
    EXPECT_TRUE(listed()) << "the loose coil is offered on the page it came back to";
}

TEST(long_ebb_rules, a_part_moved_from_a_trade_page_over_the_cockpit_is_moved_in_the_ship_flown) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_loose_parts_page_over_cockpit");
    ASSERT_TRUE(game.begin());
    const auto coil = static_cast<std::size_t>(game.run.host->data().items->find("spin_coil"));
    const auto room = nlohmann::json::parse(text_of("layouts/engine_room.json"));
    const auto page_layout = nlohmann::json::parse(text_of("layouts/trade.json"));
    const auto socket = middle_of(room.at("picks")[0][0].at("area"));
    auto screen = game.run.game->make_combat(2, 0, false);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    ASSERT_NE(cockpit, nullptr);
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(4);
    ASSERT_NE(open_trade(game, 4), nullptr);
    game.walk->run_ticks(3);
    click(*game.walk, middle_of(page_layout.at("page").at("buttons")[2].at("area")));
    ASSERT_EQ(game.walk->screen_name(), "engine_room");
    game.walk->run_ticks(3);
    game.walk->feed(
        {input::input_event::kind::pointer, {}, false, socket.first + 3, socket.second});
    game.walk->run_ticks(2);
    click(*game.walk, socket);
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(3);
    ASSERT_EQ(game.walk->screen_name(), "trade");
    EXPECT_EQ(game.run.game->hold_count_of("spin_coil"), std::optional<long long>(1));
    EXPECT_EQ(cockpit->ship_model().declared()->spares[coil], 1);
    // The cockpit gives its ship back, and the part is still where it was put.
    cockpit->give_way();
    EXPECT_EQ(game.run.game->hold_count_of("spin_coil"), std::optional<long long>(1));
}

TEST(long_ebb_rules, a_part_taken_out_in_the_engine_room_of_the_cockpit_is_offered_in_a_trade) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_loose_parts_cockpit");
    ASSERT_TRUE(game.begin());
    const int coil = game.run.host->data().items->find("spin_coil");
    const auto room = nlohmann::json::parse(text_of("layouts/engine_room.json"));
    const auto socket = middle_of(room.at("picks")[0][0].at("area"));
    auto screen = game.run.game->make_combat(2, 0, false);
    ASSERT_NE(screen, nullptr);
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(4);
    ASSERT_TRUE(press(*game.walk, "key:tab"));
    game.walk->run_ticks(3);
    ASSERT_EQ(game.walk->screen_name(), "engine_room");
    game.walk->feed(
        {input::input_event::kind::pointer, {}, false, socket.first + 3, socket.second});
    game.walk->run_ticks(2);
    click(*game.walk, socket);
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(3);
    EXPECT_EQ(game.run.game->hold_count_of("spin_coil"), std::optional<long long>(1))
        << "what the room loosed is in the hold";
    // The fight is left, and a trade opens.
    game.run.session->screens().pop();
    game.walk->run_ticks(3);
    EXPECT_EQ(game.run.game->hold_count_of("spin_coil"), std::optional<long long>(1));
    auto* const page = open_trade(game, 4);
    ASSERT_NE(page, nullptr);
    const auto left = games::screens::trade_page::left_items(page->session());
    EXPECT_NE(std::ranges::find(left, coil), left.end());
}
