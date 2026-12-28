// The Long Ebb's own rules and files, read as the game reads them: the items, numbers, ship,
// species and prices of its files, the rules of its script and module that replace the original
// games', the trade page and the engine room opened with the new ship, and what the game still
// inherits.
#include "formats/modern/png.h"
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
#include "render/indexed_renderer.h"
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
#include <set>
#include <sstream>
#include <string>
#include <string_view>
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
    // Its numbers: a tank of 360, a store of six craft, six places a side, no pods to start.
    EXPECT_EQ(data.numbers.tank, 360);
    EXPECT_EQ(data.numbers.craft_store, 6);
    EXPECT_EQ(data.numbers.component_places, 6);
    EXPECT_EQ(data.numbers.starting_pods, 0);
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

TEST(long_ebb_rules,
     a_new_game_starts_with_the_new_ship_its_hold_its_fuel_and_the_speakers_standings) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_new_game");
    ASSERT_TRUE(game.begin());
    auto view = game.view();
    // The tug: three coil and bell pairs, two emitters and two lenses, two screens a side, two
    // cell stacks, an Ebb clock and a range eye, with a second of each loose.
    auto& ship = view.player_model();
    EXPECT_EQ(ship.drive_working(), 3);
    EXPECT_EQ(ship.main_gun_delay(), 60 - 2 * 18);
    EXPECT_EQ(ship.main_gun_damage(), 90 + 2 * 30);
    EXPECT_EQ(ship.power_capacity(), 2 * 36);
    EXPECT_EQ(ship.shield_front(), 4);
    EXPECT_EQ(ship.shield_back(), 4);
    EXPECT_EQ(ship.fuel_for(60), std::optional<int>(40));
    // The hold: a full tank of 360, and the stores of `content/starting_goods.json`.
    const auto& cargo = view.cargo();
    (void)cargo;
    const std::map<std::string, long long> holds{
        {"gnat", 4},      {"hornet", 1},        {"maul", 1},        {"hail_buoy", 6},
        {"plating", 6},   {"seed_case", 6},     {"scoop_pod", 2},   {"tide_chart", 0},
        {"keel_weld", 0}, {"wake_line", 0},     {"ballast_ice", 0}, {"star_compass", 1},
        {"range_eye", 1}, {"lance_emitter", 0}, {"cell_stack", 0},  {"gun_mind", 1}};
    for (const auto& [item, count] : holds)
        EXPECT_EQ(game.run.game->hold_count_of(item), std::optional<long long>(count)) << item;
    // The speakers: the three peoples and the ark, each with its standing from its entry.
    auto& vars = view.vars();
    EXPECT_EQ(vars["species.2.standing"], 4);
    EXPECT_EQ(vars["species.3.standing"], 16);
    EXPECT_EQ(vars["species.4.standing"], 10);
    EXPECT_EQ(vars["species.5.standing"], 0)
        << "the Warden's standing is the game's own field, which may be 0 (not the original's 1)";
    const auto& data = game.run.host->data();
    for (const auto& [number, name] :
         std::map<int, std::string>{{2, "vellid"}, {3, "orrow"}, {4, "sesh"}, {5, "warden"}})
        EXPECT_EQ(data.species_of(name), number) << name;
    EXPECT_FALSE(data.layout.positional);
    EXPECT_EQ(data.layout.aliens, 4);
    // The days are counted from nothing.
    EXPECT_EQ(vars["mod.long-ebb.day"], 0);
}

TEST(long_ebb_rules, its_prices_are_those_of_its_file_and_keep_the_games_rules) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_prices");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    const auto at = [&](const char* id) { return static_cast<std::size_t>(data.items->find(id)); };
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
    // The drive's parts: only the Orrow sell them, for more than the Sesh give for one.
    for (const char* id : {"spin_coil", "thrust_bell"}) {
        EXPECT_GT(orrow.sells[at(id)], sesh.buys[at(id)]) << id;
        EXPECT_GT(orrow.sells[at(id)], orrow.buys[at(id)]) << id;
        EXPECT_EQ(vellid.sells[at(id)], 0) << id;
        EXPECT_EQ(sesh.sells[at(id)], 0) << id;
    }
    // Each loan is for sale, and no people charges less for one than it pays.
    for (const char* id : {"tide_chart", "keel_weld", "wake_line"}) {
        int sellers = 0;
        for (const auto* row : {&vellid, &orrow, &sesh})
            if (row->sells[at(id)] != 0) {
                ++sellers;
                EXPECT_GE(row->sells[at(id)], row->buys[at(id)]) << id;
            }
        EXPECT_GE(sellers, 1) << id;
    }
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

TEST(long_ebb_rules, one_leg_in_three_meets_a_fleet_of_the_species_the_table_names) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_meetings");
    ASSERT_TRUE(game.begin());
    auto& travel = game.service<games::hooks::travel_rules>();
    auto view = game.view();
    games::common::encounter_world world;
    world.cluster = 1;
    world.table = game.run.host->data().encounters_of(1);
    world.never_met = [&](int species) {
        const auto* const traits = game.run.host->data().traits(species);
        return traits != nullptr && traits->never_met_on_journeys;
    };
    std::mt19937 dice(7);
    world.random = [&dice] { return static_cast<int>(dice() & 0x7fff); };
    world.lives = [](int) { return true; };
    world.signed_treaty = [](int) { return false; };
    int forced = 0;
    world.forced = &forced;
    using site = games::common::encounter_site;
    const std::vector<std::pair<std::array<int, 3>, int>> systems{
        {{120, 110, 20}, 5}, {{95, 70, 10}, 2},   {{80, 30, 35}, 2},  {{210, 60, 25}, 3},
        {{235, 105, 5}, 3},  {{170, 170, 30}, 4}, {{110, 175, 15}, 0}};
    for (const auto& [at, species] : systems) {
        site s;
        s.x = static_cast<std::int16_t>(at[0]);
        s.y = static_cast<std::int16_t>(at[1]);
        s.z = static_cast<std::int16_t>(at[2]);
        s.species = species;
        world.systems.push_back(s);
    }
    // Out in the open, far from any home: about one leg in three meets someone, and only the Sesh,
    // the Orrow or the Vellid, in the proportions of the table (four, two and one in eight).
    world.position = {200, 200, 100};
    std::map<int, int> met;
    int first_level = -1;
    for (int i = 0; i < 600; ++i) {
        const auto found = travel.roll_encounter(world);
        ++met[found.species];
        if (found.species > 0 && first_level < 0)
            first_level = found.level;
    }
    for (const auto& [species, count] : met)
        EXPECT_TRUE(species == -1 || species == 2 || species == 3 || species == 4) << species;
    const int meetings = 600 - met[-1];
    EXPECT_GT(meetings, 100);
    EXPECT_LT(meetings, 300);
    EXPECT_GT(met[4], met[3]);
    EXPECT_GT(met[3], met[2]);
    EXPECT_EQ(first_level, 0) << "before day 20 the fleets are small";
    // Near Margin the nearest home is the Vellid's; near the ark it is the Warden's, who is never
    // met on a journey.
    world.position = {95, 70, 10};
    int near_vellid = 0;
    for (int i = 0; i < 600; ++i)
        near_vellid += travel.roll_encounter(world).species == 2 ? 1 : 0;
    EXPECT_GT(near_vellid, 40);
    world.position = {120, 110, 20};
    for (int i = 0; i < 300; ++i)
        EXPECT_NE(travel.roll_encounter(world).species, 5);
    // A species that has set out to find the ship is the next one met, once.
    world.position = {200, 200, 100};
    forced = 3;
    bool seen = false;
    for (int i = 0; i < 100 && !seen; ++i)
        seen = travel.roll_encounter(world).species == 3 && forced == 0;
    EXPECT_TRUE(seen);
    // A species with a treaty is not met.
    world.signed_treaty = [](int species) { return species == 4; };
    for (int i = 0; i < 300; ++i)
        EXPECT_NE(travel.roll_encounter(world).species, 4);
    // The Orrow under a treaty are not met either, though the roll would pick them.
    world.signed_treaty = [](int species) { return species == 3; };
    for (int i = 0; i < 300; ++i)
        EXPECT_NE(travel.roll_encounter(world).species, 3);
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

/// Writes the picture as `name`.png into the folder EBB_SHOTS names, if it names one.
void keep(const content::image& image, const std::string& name) {
    const char* const folder = std::getenv("EBB_SHOTS");
    if (!folder)
        return;
    if (const auto png = formats::encode_png(image)) {
        std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
        out.write(reinterpret_cast<const char*>(png->data()),
                  static_cast<std::streamsize>(png->size()));
    }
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
    EXPECT_EQ(layout.at("words").at("title"), "Trade with");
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
    keep(game.walk->picture(), "trade_list_at_its_top");
    // A notch of the wheel moves it a line, and back; the pointer on the heading's row names
    // nothing new (a heading is not an item).
    notch("mouse:wheel_down");
    EXPECT_EQ(page->caption(), line_of(lines[2].item));
    keep(game.walk->picture(), "trade_list_scrolled");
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
    keep(game.walk->picture(), "trade_refused_sesh");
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
TEST(long_ebb_rules, the_engine_rooms_places_lie_in_the_wells_of_its_backdrop) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_engine_room_wells");
    ASSERT_TRUE(game.begin());
    const auto backdrop = game.run.game->content_of_game().picture("room_back");
    ASSERT_TRUE(backdrop);
    ASSERT_EQ(backdrop->width, 1920);
    ASSERT_EQ(backdrop->height, 1080);
    // Whether every pixel of a box of the backdrop is the wells' black (entry 1).
    const auto black = [&](int x0, int y0, int x1, int y1) {
        if (x0 < 0 || y0 < 0 || x1 >= backdrop->width || y1 >= backdrop->height)
            return false;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                if (backdrop->pixels[static_cast<std::size_t>(y) * 1920 +
                                     static_cast<std::size_t>(x)] != 1)
                    return false;
        return true;
    };
    const auto layout = nlohmann::json::parse(text_of("layouts/engine_room.json"));
    // A socket's part (80 by 80) is drawn over a well: its middle is black, whatever the well's
    // shape.
    ASSERT_EQ(layout.at("board").size(), 28u);
    for (const auto& place : layout.at("board")) {
        const int x = place.at("at").at(0).get<int>(), y = place.at("at").at(1).get<int>();
        EXPECT_TRUE(black(x + 14, y + 14, x + 65, y + 65)) << "the socket at " << x << ", " << y;
    }
    // A spare's cell is black all over.
    ASSERT_EQ(layout.at("rack").at("cells").size(), 10u);
    for (const auto& cell : layout.at("rack").at("cells")) {
        // (A spare's picture, 80 by 64, is set in the middle of its cell.)
        const int x = (cell.at(0).get<int>() + cell.at(2).get<int>() + 1 - 80) / 2;
        const int y = (cell.at(1).get<int>() + cell.at(3).get<int>() + 1 - 64) / 2;
        EXPECT_TRUE(black(x, y, x + 79, y + 63)) << "the spare at " << x << ", " << y;
    }
    // The bay's name and the spares' line are written on the black bed under the room.
    const auto& name = layout.at("zone_name");
    const int name_x = name.at("x").get<int>(), name_y = name.at("y").get<int>();
    EXPECT_TRUE(black(name_x, name_y, name_x + name.at("width").get<int>() - 1, name_y + 34));
    const auto& listing = layout.at("listing").at("at");
    EXPECT_TRUE(black(listing.at(0).get<int>(), listing.at(1).get<int>(),
                      listing.at(0).get<int>() + 600, listing.at(1).get<int>() + 34));
    // The pointer names a bay wherever one of its sockets is.
    const auto& zones = layout.at("zones");
    const auto& picks = layout.at("picks");
    ASSERT_EQ(zones.size(), picks.size());
    for (std::size_t bay = 0; bay < picks.size(); ++bay) {
        const auto& zone = zones[bay].at("area");
        for (const auto& pick : picks[bay]) {
            const auto& area = pick.at("area");
            for (int corner = 0; corner < 2; ++corner) {
                EXPECT_LE(zone.at(corner).get<int>(), area.at(corner).get<int>())
                    << zones[bay].at("name");
                EXPECT_GE(zone.at(corner + 2).get<int>(), area.at(corner + 2).get<int>())
                    << zones[bay].at("name");
            }
        }
    }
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

TEST(long_ebb_rules,
     the_system_page_keeps_its_words_its_picture_and_its_menu_clear_of_one_another) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto file = nlohmann::json::parse(text_of("layouts/system_view.json"));
    ASSERT_EQ(file.at("space"), (nlohmann::json{1920, 1080}));
    struct box {
        int left, top, right, bottom; ///< right and bottom are one past the last pixel
        bool meets(const box& o) const {
            return left < o.right && o.left < right && top < o.bottom && o.top < bottom;
        }
        bool holds(int x, int y) const { return x >= left && x < right && y >= top && y < bottom; }
    };
    const auto box_of = [](const nlohmann::json& r) {
        const int x = r.at("x").get<int>(), y = r.at("y").get<int>();
        return box{x, y, x + r.at("width").get<int>(), y + r.at("height").get<int>()};
    };
    const auto& picture_record = file.at("picture");
    const box frame = box_of(file.at("frame")), picture = box_of(picture_record);
    EXPECT_LE(picture.right, 1920);
    EXPECT_LE(picture.bottom, 1080);
    EXPECT_EQ(picture_record.at("folder"), "systems");
    // The text is at the left (the frame ends by 900), the picture at the right of it.
    EXPECT_LE(frame.right, 900);
    EXPECT_FALSE(frame.meets(picture)) << "the frame lies clear of the picture";
    const auto& menu = file.at("menu");
    const int menu_left = menu.at("x").get<int>(), menu_top = menu.at("y").get<int>(),
              menu_step = menu.at("step").get<int>(), menu_width = menu.at("width").get<int>();
    const int line = [&] {
        started_game game("starspeed_long_ebb_rules_page_line");
        EXPECT_TRUE(game.begin());
        return game.run.game->font().height;
    }();
    // (The menu's bars: two units left of the words and one up, six lines of the step.)
    const box menu_box{menu_left - 2, menu_top - 1, menu_left + menu_width,
                       menu_top + 5 * menu_step + line + 4};
    EXPECT_FALSE(menu_box.meets(picture)) << "the menu lies clear of the picture";
    EXPECT_FALSE(menu_box.meets(frame)) << "and of the frame";
    EXPECT_LE(menu_box.right, 1920);
    EXPECT_LE(menu_box.bottom, 1080);
    // The rows of words are further apart than the font is high, so no line lies on another, and
    // the description's lines come under the message, inside the frame.
    std::vector<int> rows;
    for (const char* name :
         {"owner", "status", "position", "deposits_heading", "deposits", "message", "description"})
        rows.push_back(file.at(name).at("y").get<int>());
    for (std::size_t i = 1; i < rows.size(); ++i)
        EXPECT_GE(rows[i] - rows[i - 1], line) << "row " << i;
    const auto& deposits = file.at("deposits");
    EXPECT_EQ(deposits.at("columns"), 1) << "the deposits are in one column";
    EXPECT_GE(deposits.at("down").get<int>(), line);
    // (The five rows of Lowwater's deposits end before the message.)
    EXPECT_LE(deposits.at("y").get<int>() + 4 * deposits.at("down").get<int>() + line,
              file.at("message").at("y").get<int>());
    const auto& description = file.at("description");
    const int description_step = description.at("step").get<int>();
    EXPECT_GE(description_step, line);
    EXPECT_LE(description.at("y").get<int>() +
                  (description.at("lines").get<int>() - 1) * description_step + line,
              frame.bottom);
    EXPECT_LE(description.at("x").get<int>() + description.at("width").get<int>(), frame.right);
    EXPECT_GE(menu_step, line);

    for (const int index : {0, 3, 6}) {
        started_game game(("starspeed_long_ebb_rules_page_fit_" + std::to_string(index)).c_str());
        ASSERT_TRUE(game.begin());
        auto* const page = page_at(game, index);
        ASSERT_NE(page, nullptr);
        EXPECT_FALSE(page->description().empty()) << "the game says something of every system";
        // (One deposit mined, so that the page says what mining did and marks the deposit.)
        set_pods(game, 1);
        mine_once(game, *page);
        game.walk->run_ticks(1);
        // (The page is drawn once with its picture, which sets the colours the page is drawn in.)
        game.run.session->draw();
        // The words and the menu are drawn without a picture: nothing of them is in its place.
        page->set_picture(nullptr);
        const auto& picture_less = game.run.session->draw();
        ASSERT_EQ(picture_less.width, 1920);
        ASSERT_EQ(picture_less.format, content::pixel_format::rgba8);
        const auto ink_in = [](const content::image& shown, int x, int y) {
            const auto* at =
                &shown.pixels[(static_cast<std::size_t>(y) * 1920 + static_cast<std::size_t>(x)) *
                              4];
            const auto* corner = shown.pixels.data();
            return at[0] != corner[0] || at[1] != corner[1] || at[2] != corner[2];
        };
        const std::string where = " on the system at " + std::to_string(index);
        int in_frame_left = 1920, in_frame_right = 0, description_ink = 0;
        for (int y = 0; y < 1080; ++y)
            for (int x = 0; x < 1920; ++x) {
                if (!ink_in(picture_less, x, y))
                    continue;
                if (y < frame.top - 1)
                    continue; // (the name above the frame)
                if (picture.holds(x, y)) {
                    ADD_FAILURE() << "words over the picture at " << x << ", " << y << where;
                    return;
                }
                if (menu_box.holds(x, y))
                    continue;
                // (The frame's own lines are one unit wide, on its edge.)
                const box inner{frame.left + 2, frame.top + 2, frame.right - 2, frame.bottom - 2};
                const box outer{frame.left - 1, frame.top - 1, frame.right + 1, frame.bottom + 1};
                if (!outer.holds(x, y)) {
                    ADD_FAILURE() << "ink outside the frame, picture and menu at " << x << ", " << y
                                  << where;
                    return;
                }
                if (inner.holds(x, y)) {
                    in_frame_left = std::min(in_frame_left, x);
                    in_frame_right = std::max(in_frame_right, x);
                    if (y >= description.at("y").get<int>())
                        ++description_ink;
                }
            }
        // The words inside the frame start inside it, and end before its right edge.
        EXPECT_GT(in_frame_left, frame.left + 20) << where;
        EXPECT_LT(in_frame_right, frame.right - 20) << where;
        EXPECT_GT(description_ink, 100) << "the description is drawn" << where;

        // A picture of the size the game's pictures are shows in its rectangle and no further.
        auto grey = std::make_shared<content::image>();
        grey->width = 864, grey->height = 552;
        grey->pixels.assign(864u * 552u, 250);
        page->set_picture(grey);
        const auto& pictured = game.run.session->draw();
        EXPECT_TRUE(ink_in(pictured, picture.left, picture.top)) << where;
        EXPECT_TRUE(ink_in(pictured, picture.right - 1, picture.bottom - 1)) << where;
        EXPECT_FALSE(ink_in(pictured, picture.left - 1, picture.top)) << where;
        EXPECT_FALSE(ink_in(pictured, picture.right, picture.bottom - 1)) << where;
        EXPECT_FALSE(ink_in(pictured, picture.left, picture.bottom)) << where;
        EXPECT_FALSE(ink_in(pictured, picture.left, picture.top - 1)) << where;
    }
}

TEST(long_ebb_rules, the_chart_is_a_map_whose_words_lie_in_its_wells_and_clear_of_one_another) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto file = nlohmann::json::parse(text_of("layouts/chart.json"));
    ASSERT_EQ(file.at("space"), (nlohmann::json{1920, 1080}));
    ASSERT_TRUE(file.contains("map"));
    started_game game("starspeed_long_ebb_rules_chart_map");
    ASSERT_TRUE(game.begin());
    auto* const map =
        dynamic_cast<games::screens::starmap_screen*>(game.run.session->screens().top());
    ASSERT_NE(map, nullptr);
    ASSERT_TRUE(map->is_map()) << "the chart is drawn on the game's map";
    const auto& places = map->places();
    EXPECT_EQ(places.map->picture, file.at("map").at("picture").get<std::string>());
    const auto picture = game.run.game->content_of_game().picture(places.map->picture);
    ASSERT_TRUE(picture);
    ASSERT_EQ(picture->width, 1920);
    ASSERT_EQ(picture->height, 1080);
    ASSERT_EQ(picture->format, content::pixel_format::indexed8);
    ASSERT_TRUE(picture->pal);
    // The view keeps still, seen from straight above, so the picture's stars stay under the marks.
    EXPECT_EQ(places.spin, 0);
    EXPECT_EQ(places.key_turn, 0);
    EXPECT_EQ(places.pointer_turn, 0);
    EXPECT_EQ(places.key_zoom, 0);
    const auto eye = map->camera();
    ASSERT_TRUE(game.walk->run_ticks(40));
    EXPECT_EQ(map->camera().yaw, eye.yaw);
    EXPECT_EQ(map->camera().pitch, eye.pitch);
    EXPECT_EQ(map->camera().zoom, eye.zoom);

    struct box {
        int left, top, right, bottom; ///< right and bottom are one past the last pixel
        bool meets(const box& o) const {
            return left < o.right && o.left < right && top < o.bottom && o.top < bottom;
        }
        bool within(const box& o) const {
            return left >= o.left && top >= o.top && right <= o.right && bottom <= o.bottom;
        }
        bool holds(int x, int y) const { return x >= left && x < right && y >= top && y < bottom; }
    };
    const box view{places.view.x, places.view.y, places.view.x + places.view.width,
                   places.view.y + places.view.height};
    const auto& font = game.service<games::hooks::front_end>().font(*game.run.host);
    const int line = font.height + font.descender;
    render::indexed_renderer measure;
    const auto width = [&](std::string_view words) { return measure.text_width(font, words); };
    const auto& world = game.run.game->world();
    std::vector<entt::entity> systems;
    for (const auto e : world.view<games::star_system_info>())
        systems.push_back(e);
    ASSERT_EQ(systems.size(), 7u);

    // Each system's name is written inside the view, clear of every other name and of every
    // system's mark (the box round a chosen one), its own too.
    ASSERT_TRUE(places.map->names);
    std::vector<std::pair<std::string, box>> names, marks;
    const int half = places.box_half;
    EXPECT_GE(half, 28) << "the mark goes round the star's rings";
    for (const auto e : systems) {
        const auto& info = world.get<games::star_system_info>(e);
        const auto at = map->shown_at(e);
        ASSERT_TRUE(at);
        const int x = view.left + at->x, y = view.top + at->y;
        const int w = width(info.name);
        const int left = x + places.map->names->offset.x - w / 2;
        const int top = y + places.map->names->offset.y;
        names.push_back({info.name, box{left, top, left + w, top + line}});
        marks.push_back({info.name, box{x - half, y - half, x + half + 1, y + half + 1}});
    }
    for (std::size_t i = 0; i < names.size(); ++i) {
        EXPECT_TRUE(names[i].second.within(view)) << names[i].first;
        EXPECT_TRUE(marks[i].second.within(view)) << marks[i].first;
        for (std::size_t k = 0; k < names.size(); ++k) {
            EXPECT_FALSE(names[i].second.meets(marks[k].second))
                << names[i].first << " is written over the mark of " << marks[k].first;
            if (k != i) {
                EXPECT_FALSE(names[i].second.meets(names[k].second))
                    << names[i].first << " and " << names[k].first;
                EXPECT_FALSE(marks[i].second.meets(marks[k].second))
                    << marks[i].first << " and " << marks[k].first;
            }
        }
        // The name fits the bar too, where the chosen system's is centred.
        EXPECT_LE(width(names[i].first) + 16, places.bar_width) << names[i].first;
    }

    // The wells: whatever is drawn outside the view (and the dial's box) is drawn on the picture's
    // plain black (entry 1), with every system chosen in turn, so no word lies on the table's brass
    // or its legend.
    const auto entry_at = [&](int x, int y) {
        return picture->pixels[static_cast<std::size_t>(y) * 1920 + static_cast<std::size_t>(x)];
    };
    std::set<entt::entity> chosen;
    for (std::size_t turn = 0; turn < systems.size(); ++turn) {
        chosen.insert(map->selected());
        const auto& shown = game.run.session->draw();
        ASSERT_EQ(shown.width, 1920);
        ASSERT_EQ(shown.height, 1080);
        ASSERT_EQ(shown.format, content::pixel_format::rgba8);
        int outside = 0, inside = 0;
        for (int y = 0; y < 1080; ++y)
            for (int x = 0; x < 1920; ++x) {
                const auto* const drawn = &shown.pixels[(static_cast<std::size_t>(y) * 1920 +
                                                         static_cast<std::size_t>(x)) *
                                                        4];
                const auto& under = picture->pal->colors[entry_at(x, y)];
                if (drawn[0] == under.r && drawn[1] == under.g && drawn[2] == under.b)
                    continue;
                if (view.holds(x, y)) {
                    ++inside;
                    continue;
                }
                // (The dial's needle is laid over the face of the dial, inside its own box.)
                if (const auto& dial = places.map->dial;
                    dial && x >= dial->at.x && x < dial->at.x + dial->frame_w && y >= dial->at.y &&
                    y < dial->at.y + dial->frame_h)
                    continue;
                ++outside;
                if (entry_at(x, y) != 1) {
                    ADD_FAILURE() << "something is drawn over the table at " << x << ", " << y
                                  << " with system " << turn << " chosen";
                    return;
                }
            }
        EXPECT_GT(outside, 400) << "the heading, the bar, the fuel and the help are written";
        EXPECT_GT(inside, 400) << "the names and the marks are drawn";
        ASSERT_TRUE(press(*game.walk, "key:right")); // (the next system out)
    }
    EXPECT_EQ(chosen.size(), systems.size()) << "the arrow keys choose every system in turn";
    // The widest the lines beside the map can be end inside the picture.
    const auto& words = game.run.game->content_of_game().screens().chart.labels;
    ASSERT_GE(words.size(), 2u);
    EXPECT_LE(places.fuel_required.at.x + width(words[0] + "9999"), 1920 - 48);
    EXPECT_LE(places.fuel_onboard.at.x + width(words[1] + "9999"), 1920 - 48);
    for (const auto* at : {&places.fuel_required.at, &places.fuel_onboard.at}) {
        const int right = at->x + width(words[0].size() > words[1].size() ? words[0] + "9999"
                                                                          : words[1] + "9999");
        for (int x = at->x; x < right; ++x)
            ASSERT_EQ(entry_at(x, at->y + line / 2), 1) << "the fuel's well at " << x;
    }
}

TEST(long_ebb_rules,
     the_pictures_of_the_systems_are_the_size_the_page_has_for_them_where_they_exist) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto file = nlohmann::json::parse(text_of("layouts/system_view.json"));
    const auto& area = file.at("picture");
    const auto screens = nlohmann::json::parse(text_of("words/screens.json"));
    int found = 0;
    for (const auto& name : screens.at("names").at("systems")) {
        std::string lower = name.get<std::string>();
        std::ranges::transform(lower, lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const auto path = std::filesystem::path(game_dir) / "pictures" /
                          area.at("folder").get<std::string>() / (lower + ".png");
        if (!std::filesystem::exists(path))
            continue; // (the artist's pictures are not all in yet)
        ++found;
        const auto bytes = file_text(path);
        const auto image = formats::decode_png(
            {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
        ASSERT_TRUE(image) << path;
        EXPECT_EQ(image->format, content::pixel_format::indexed8) << path;
        EXPECT_EQ(image->width, area.at("width").get<int>()) << path;
        EXPECT_EQ(image->height, area.at("height").get<int>()) << path;
    }
    if (found == 0)
        GTEST_SKIP() << "no picture of a system is made yet";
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

namespace {

/// The words of the game's `names.about`, by item id, and the ids of its items in order.
struct item_words {
    std::map<std::string, std::string> about;
    std::map<std::string, std::string> singular;
    std::vector<std::string> ids;
    std::vector<std::string>
        fitted; ///< the ids of the fitted items, in the order of the room's columns
};

item_words read_item_words() {
    item_words out;
    const auto names = nlohmann::json::parse(text_of("words/screens.json")).at("names");
    for (const auto& [id, text] : names.at("about").items())
        out.about[id] = text.get<std::string>();
    for (const auto& [id, words] : names.at("items").items())
        out.singular[id] = words.at(0).get<std::string>();
    for (const auto& item : nlohmann::json::parse(text_of("rules/items.json")).at("items")) {
        out.ids.push_back(item.at("id").get<std::string>());
        if (item.at("kind") == "fitted")
            out.fitted.push_back(item.at("id").get<std::string>());
    }
    return out;
}

/// The count of pixels of a colour in a band of the (true colour) picture: `rows` rows from `y`,
/// across `width` from `x`.
int pixels_of(const content::image& picture, const content::rgb& colour, int x, int y, int width,
              int rows) {
    int found = 0;
    for (int row = y; row < y + rows; ++row)
        for (int column = x; column < x + width; ++column) {
            const auto at =
                (static_cast<std::size_t>(row) * static_cast<std::size_t>(picture.width) +
                 static_cast<std::size_t>(column)) *
                4;
            found += picture.pixels[at] == colour.r && picture.pixels[at + 1] == colour.g &&
                     picture.pixels[at + 2] == colour.b;
        }
    return found;
}

} // namespace

TEST(long_ebb_rules, every_item_has_words_that_say_what_it_is_and_what_it_does_beyond_its_name) {
    const auto words = read_item_words();
    const auto layout = nlohmann::json::parse(text_of("layouts/engine_room.json"));
    const auto& columns = layout.at("columns");
    // One description for each item, and no other. (Only a part that the engine room has no column
    // of spares for may be without one, as nothing would show it, and goods added since, which the
    // room tells of in the trade page's words.)
    const auto added_goods = [items =
                                  nlohmann::json::parse(text_of("rules/items.json")).at("items")](
                                 const std::string& id) {
        return std::ranges::any_of(items, [&](const auto& one) {
            return one.at("id") == id && one.at("kind") != "fitted" &&
                   one.value("added_later", false);
        });
    };
    for (const auto& [id, text] : words.about)
        EXPECT_NE(std::ranges::find(words.ids, id), words.ids.end()) << id << " is no item";
    for (const auto& id : words.ids) {
        const auto column =
            static_cast<std::size_t>(std::ranges::find(words.fitted, id) - words.fitted.begin());
        if (column < words.fitted.size() && (column >= columns.size() || columns[column].empty()) &&
            !words.about.contains(id))
            continue;
        if (added_goods(id) && !words.about.contains(id))
            continue;
        ASSERT_TRUE(words.about.contains(id)) << id << " has no description";
        const auto& text = words.about.at(id);
        EXPECT_GE(text.size(), 40u) << id << " says too little";
        EXPECT_LE(text.size(), 400u) << id;
        EXPECT_GE(std::ranges::count(text, ' '), 6) << id;
        EXPECT_EQ(text.back(), '.') << id;
        for (const char c : text)
            EXPECT_TRUE(c >= 32 && c < 127) << id << " is not plain ASCII";
        // (More than a name: the words are not the item's name with a full stop.)
        EXPECT_NE(text, words.singular.at(id) + ".") << id;
    }
}

TEST(long_ebb_rules, no_items_words_tell_who_trades_it_or_what_it_buys) {
    const auto words = read_item_words();
    // (Who deals in what is found out at the worlds. A loan may be named as its people's.)
    const std::regex trade(
        R"(\b(sell|sells|sold|buy|buys|bought|trade|traded|Vellid|Orrow|Sesh)\b)");
    const std::map<std::string, std::string> loans{{"tide_chart", "The Vellid's loan"},
                                                   {"keel_weld", "The Orrow's loan"},
                                                   {"wake_line", "The Sesh's loan"}};
    for (const auto& [id, said] : words.about) {
        std::string text = said;
        if (const auto loan = loans.find(id); loan != loans.end()) {
            EXPECT_TRUE(text.starts_with(loan->second)) << id;
            text.erase(0, loan->second.size());
        }
        EXPECT_FALSE(std::regex_search(text, trade)) << id << ": " << said;
    }
}

TEST(long_ebb_rules, the_engine_rooms_spare_columns_carry_the_words_of_their_items) {
    const auto words = read_item_words();
    const auto layout = nlohmann::json::parse(text_of("layouts/engine_room.json"));
    const auto& columns = layout.at("columns");
    // (The last parts, added without a picture of a spare, have no column.)
    ASSERT_LE(columns.size(), words.fitted.size());
    int shown = 0;
    for (std::size_t c = 0; c < columns.size(); ++c) {
        if (columns[c].empty())
            continue; // (an item the room has no place for: its words are only in the file)
        ++shown;
        EXPECT_EQ(columns[c].at("about").get<std::string>(), words.about.at(words.fitted[c]))
            << words.fitted[c];
        EXPECT_EQ(columns[c].at("tiers").at(0).at("one").get<std::string>(),
                  words.singular.at(words.fitted[c]));
    }
    EXPECT_EQ(shown, 12); // the nine parts, the plating and the two minds
}

TEST(long_ebb_rules, the_tip_box_holds_the_longest_words) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_tip_box");
    ASSERT_TRUE(game.begin());
    auto assets = games::common::engine_room_parts(game.run.game->content_of_game());
    ASSERT_TRUE(assets) << assets.error().message;
    const games::screens::engine_room room(*assets);
    const auto& tip = room.data().tip;
    ASSERT_TRUE(tip.present);
    render::indexed_renderer measure;
    // The longest of the words, wrapped as the room wraps them: no longer than the tip's lines, and
    // the tip has no line to spare. The empty socket's words are told as well.
    std::size_t longest = 0;
    for (const auto& column : room.data().columns)
        longest = std::max(longest, room.wrap(measure, column.about, tip.width).size());
    longest = std::max(longest, room.wrap(measure, tip.empty_about, tip.width).size());
    EXPECT_EQ(static_cast<std::size_t>(tip.lines), longest);
    // The bed the words are written on (black in the backdrop) is its name and its lines, with a
    // little to spare.
    const auto backdrop = game.run.game->content_of_game().picture("room_back");
    ASSERT_TRUE(backdrop);
    const auto black_at = [&](int y) {
        return backdrop->pixels[static_cast<std::size_t>(y) * 1920 +
                                static_cast<std::size_t>(tip.x + 20)] == 1;
    };
    ASSERT_TRUE(black_at(tip.y));
    int top = tip.y, bottom = tip.y;
    while (black_at(top - 1))
        --top;
    while (black_at(bottom + 1))
        ++bottom;
    const int height = bottom - top + 1;
    const int needed = (tip.lines + 1) * tip.step;
    EXPECT_GE(height, needed) << "the words do not fit the bed";
}

TEST(long_ebb_rules, pointing_at_a_part_a_spare_or_an_empty_socket_writes_its_name_and_its_words) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_tip");
    ASSERT_TRUE(game.begin());
    auto assets = games::common::engine_room_parts(game.run.game->content_of_game());
    ASSERT_TRUE(assets) << assets.error().message;
    const games::screens::engine_room room(*assets);
    const auto& l = room.data();
    ASSERT_TRUE(l.tip.present);
    // One of each part that has a cell is loose, for the spares looked at below.
    {
        const auto* const parts = game.run.game->player_model().declared();
        ASSERT_NE(parts, nullptr);
        auto& world = game.run.game->world();
        for (const auto p : world.view<games::player_tag>())
            for (std::size_t c = 0; c < l.columns.size(); ++c)
                if (l.columns[c].cells.front())
                    world.get<games::trade::ship_cargo>(p).goods.add(parts->layout->parts[c], 1);
    }
    auto screen = game.run.game->make_named("engine_room", {});
    ASSERT_NE(screen, nullptr);
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(2);
    // (The first pointer event only tells the page where the pointer is.)
    game.walk->feed({input::input_event::kind::pointer, {}, false, 1900, 1070});
    game.walk->run_ticks(3);
    render::indexed_renderer measure;
    ASSERT_EQ(game.walk->picture().format, content::pixel_format::rgba8);
    const auto name_colour = room.palette().colors[static_cast<std::size_t>(l.tip.name_colour)];
    const auto words_colour = room.palette().colors[static_cast<std::size_t>(l.tip.colour)];
    // What is written in the tip's rows with the pointer at a place: the name's row has pixels of
    // the name's colour, and each row of words has pixels of the words' colour as far as the words
    // wrapped to, and none past it.
    const auto check = [&](int x, int y, const std::string& about, const std::string& what) {
        game.walk->feed({input::input_event::kind::pointer, {}, false, x, y});
        game.walk->run_ticks(3);
        const auto& picture = game.walk->picture();
        EXPECT_GT(pixels_of(picture, name_colour, l.tip.x, l.tip.y, l.tip.width, 34), 0)
            << what << " is not named";
        const auto lines = room.wrap(measure, about, l.tip.width);
        ASSERT_GE(lines.size(), 1u) << what;
        ASSERT_LE(static_cast<int>(lines.size()), l.tip.lines) << what << " does not fit";
        for (int line = 1; line <= l.tip.lines; ++line) {
            const int found = pixels_of(picture, words_colour, l.tip.x, l.tip.y + line * l.tip.step,
                                        l.tip.width, 34);
            if (line <= static_cast<int>(lines.size()))
                EXPECT_GT(found, 0) << what << ": no words in row " << line;
            else
                EXPECT_EQ(found, 0) << what << ": words past its last row";
        }
    };
    // Every fitted part of the new ship, by its socket; the empty sockets say they are empty.
    const auto* ship = game.run.game->player_model().declared();
    ASSERT_NE(ship, nullptr);
    int fitted = 0, empty = 0;
    for (std::size_t g = 0; g < l.picks.size(); ++g)
        for (const auto& pick : l.picks[g]) {
            const int x = (pick.area.x0 + pick.area.x1) / 2, y = (pick.area.y0 + pick.area.y1) / 2;
            const auto& socket = ship->bays[g][static_cast<std::size_t>(pick.slot)];
            if (socket.part < 0) {
                // (An empty socket says what it takes.)
                const auto place = std::ranges::find_if(l.board, [&](const auto& p) {
                    return p.group == static_cast<int>(g) && p.slot == pick.slot;
                });
                ASSERT_NE(place, l.board.end());
                ASSERT_FALSE(place->empty_about.empty());
                check(x, y, place->empty_about, "an empty socket");
                ++empty;
            } else {
                const auto& column = l.columns[static_cast<std::size_t>(
                    std::ranges::find(ship->layout->parts, socket.part) -
                    ship->layout->parts.begin())];
                check(x, y, column.about, column.tiers.at(0).one);
                ++fitted;
            }
        }
    EXPECT_EQ(fitted, 18);
    EXPECT_EQ(empty, 10);
    // Every spare in the rack (and the plating) by its column: with one of each loose they stand
    // in its cells from the top, in the columns' order, the last of them a step down the rack for
    // each past its cells.
    std::size_t spares = 0;
    for (const auto& column : l.columns) {
        if (!column.cells.front())
            continue;
        if (spares >= l.rack.cells.size())
            click(*game.walk,
                  {(l.rack.down.x0 + l.rack.down.x1) / 2, (l.rack.down.y0 + l.rack.down.y1) / 2});
        const auto& cell = l.rack.cells[std::min(spares, l.rack.cells.size() - 1)];
        check((cell.x0 + cell.x1) / 2, (cell.y0 + cell.y1) / 2, column.about,
              column.tiers.at(0).one);
        ++spares;
    }
    EXPECT_EQ(spares, 12u);
    // With the pointer on nothing, nothing is written.
    game.walk->feed({input::input_event::kind::pointer, {}, false, 1900, 1070});
    game.walk->run_ticks(2);
    const auto& quiet = game.walk->picture();
    EXPECT_EQ(pixels_of(quiet, name_colour, l.tip.x, l.tip.y, l.tip.width, 34), 0);
    EXPECT_EQ(pixels_of(quiet, words_colour, l.tip.x, l.tip.y, l.tip.width, 140), 0);
}

TEST(long_ebb_rules, every_part_a_socket_takes_has_a_broken_picture_of_the_size_of_its_whole_one) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_broken_pictures");
    ASSERT_TRUE(game.begin());
    auto assets = games::common::engine_room_parts(game.run.game->content_of_game());
    ASSERT_TRUE(assets) << assets.error().message;
    const auto& l = *assets;
    const auto* const ship = game.run.game->player_model().declared();
    ASSERT_NE(ship, nullptr);
    std::map<int, int> broken_of; // the broken picture of each part, by the part's number
    int places = 0;
    for (const auto& place : l.board) {
        const auto& takes = ship->layout->bays.at(static_cast<std::size_t>(place.group))
                                .sockets.at(static_cast<std::size_t>(place.slot))
                                .takes;
        for (std::size_t k = 0; k < 3; ++k) {
            // (A part added since may have no picture in the room, whole or broken. The socket's
            // own part, the first it takes, has both.)
            if (k >= takes.size() || (k > 0 && place.lists[k] < 0)) {
                EXPECT_EQ(place.broken[k], -1);
                continue;
            }
            const int broken = place.broken[k];
            ASSERT_GE(broken, 0) << "a socket takes a part that has no broken picture";
            const auto [at, fresh] = broken_of.emplace(takes[k], broken);
            EXPECT_EQ(at->second, broken) << "a part has two broken pictures";
            const auto& whole = l.lists.at(static_cast<std::size_t>(place.lists[k]));
            const auto& cut = l.cuts_a.at(static_cast<std::size_t>(broken));
            const auto& whole_cut = l.cuts_a.at(static_cast<std::size_t>(whole.still));
            // (It is set in its well as the part whole is: the same size.)
            EXPECT_EQ(cut.w, whole_cut.w);
            EXPECT_EQ(cut.h, whole_cut.h);
            if (!fresh)
                continue;
            // It is none of the part's own frames.
            for (const int frame : whole.frames)
                EXPECT_NE(frame, broken);
        }
        ++places;
    }
    EXPECT_EQ(places, 28);
    // The eleven things that go in a socket, each with a broken picture.
    EXPECT_EQ(broken_of.size(), 11u);
}

TEST(long_ebb_rules,
     a_part_knocked_out_is_drawn_broken_in_its_socket_and_whole_again_once_refitted) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_broken_drawn");
    ASSERT_TRUE(game.begin());
    auto assets = games::common::engine_room_parts(game.run.game->content_of_game());
    ASSERT_TRUE(assets) << assets.error().message;
    const games::screens::engine_room room(*assets);
    const auto& l = room.data();
    auto screen = game.run.game->make_named("engine_room", {});
    ASSERT_NE(screen, nullptr);
    game.run.session->screens().push(std::move(screen));
    game.walk->feed({input::input_event::kind::pointer, {}, false, 1900, 1070});
    game.walk->run_ticks(3);
    ASSERT_EQ(game.walk->picture().format, content::pixel_format::rgba8);
    auto view = game.view();
    auto* const ship = view.player_model().declared();
    ASSERT_NE(ship, nullptr);
    // How many pixels of the place's well show a picture of the first sheet as it is (the drawn
    // pixels of the cut, each in its colour), of those the cut draws.
    const auto shows = [&](const games::screens::engine_room_layout::place& place, int picture) {
        const auto& c = l.cuts_a.at(static_cast<std::size_t>(picture));
        const auto& shown = game.walk->picture();
        int same = 0, drawn = 0;
        for (int y = 0; y < c.h; ++y)
            for (int x = 0; x < c.w; ++x) {
                const auto entry =
                    l.sheet_a->pixels[static_cast<std::size_t>(c.y + y) *
                                          static_cast<std::size_t>(l.sheet_a->width) +
                                      static_cast<std::size_t>(c.x + x)];
                if (entry == 0)
                    continue;
                ++drawn;
                const auto colour = room.palette().colors[entry];
                const auto at = (static_cast<std::size_t>(place.at.y + l.offset_a.y + y) *
                                     static_cast<std::size_t>(shown.width) +
                                 static_cast<std::size_t>(place.at.x + l.offset_a.x + x)) *
                                4;
                same += shown.pixels[at] == colour.r && shown.pixels[at + 1] == colour.g &&
                        shown.pixels[at + 2] == colour.b;
            }
        return drawn == 0 ? 0.0 : static_cast<double>(same) / drawn;
    };
    // The first socket of the drive holds a spin coil and the second a thrust bell, each the only
    // kind its socket takes.
    const auto place_of = [&](int group, int slot) {
        const auto at = std::ranges::find_if(
            l.board, [&](const auto& p) { return p.group == group && p.slot == slot; });
        EXPECT_NE(at, l.board.end());
        return *at;
    };
    for (const int slot : {0, 1}) {
        const auto place = place_of(0, slot);
        auto& socket = ship->bays[0][static_cast<std::size_t>(slot)];
        const auto& takes = ship->layout->bays[0].sockets[static_cast<std::size_t>(slot)].takes;
        const int part = socket.part;
        ASSERT_GE(part, 0);
        const auto kind = static_cast<std::size_t>(std::ranges::find(takes, part) - takes.begin());
        ASSERT_EQ(takes.size(), 1u);
        ASSERT_EQ(ship->layout->item_ids[static_cast<std::size_t>(part)],
                  slot == 0 ? "spin_coil" : "thrust_bell");
        const int broken = place.broken[kind];
        ASSERT_GE(broken, 0);
        game.walk->run_ticks(2);
        EXPECT_LT(shows(place, broken), 0.5) << "the part whole is drawn broken";
        // Knocked out by a hit, the socket shows that part broken: every pixel of it, so that
        // nothing (no outline) is drawn over it.
        socket.lost = part;
        socket.part = -1;
        socket.hit = true;
        ship->refresh();
        game.walk->run_ticks(2);
        EXPECT_EQ(shows(place, broken), 1.0) << "slot " << slot;
        // A part fitted again is drawn whole.
        socket.part = part;
        socket.hit = false;
        ship->refresh();
        game.walk->run_ticks(2);
        EXPECT_LT(shows(place, broken), 0.5) << "slot " << slot;
    }
}

namespace {

/// Writes the picture as `name`.png into the folder EBB_SHOTS names, if it names one.
void keep_shot(const content::image& image, const std::string& name) {
    const char* const folder = std::getenv("EBB_SHOTS");
    if (!folder)
        return;
    if (const auto png = formats::encode_png(image)) {
        std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
        out.write(reinterpret_cast<const char*>(png->data()),
                  static_cast<std::streamsize>(png->size()));
    }
}

/// Whether a pixel of the (true colour) picture is as light as the page's words.
bool is_light(const content::image& picture, int x, int y) {
    const auto at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) +
                     static_cast<std::size_t>(x)) *
                    4;
    return picture.pixels[at] > 200 && picture.pixels[at + 1] > 200 && picture.pixels[at + 2] > 200;
}

/// Whether two pictures are the same over a box (x0, y0, x1, y1), the end not included.
bool same_over(const content::image& a, const content::image& b, std::array<int, 4> box) {
    for (int y = box[1]; y < box[3]; ++y)
        for (int x = box[0]; x < box[2]; ++x) {
            const auto at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(a.width) +
                             static_cast<std::size_t>(x)) *
                            4;
            for (std::size_t k = 0; k < 4; ++k)
                if (a.pixels[at + k] != b.pixels[at + k])
                    return false;
        }
    return true;
}

/// The pages of the three peoples and of the offers a talk makes.
const std::vector<std::pair<int, std::string>> trade_pages{
    {2, {}}, {3, {}}, {4, {}}, {2, "vellid_chart"}, {3, "orrow_weld"}, {4, "sesh_wake"}};

} // namespace

namespace {

/// How many pixels of the (true colour) picture over a box (x0, y0, x1, y1), the end not
/// included, are the colour (r, g, b).
int pixels_of_rgb(const content::image& picture, std::array<int, 4> box, int r, int g, int b) {
    int found = 0;
    for (int y = box[1]; y < box[3]; ++y)
        for (int x = box[0]; x < box[2]; ++x) {
            const auto at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) +
                             static_cast<std::size_t>(x)) *
                            4;
            found += picture.pixels[at] == r && picture.pixels[at + 1] == g &&
                     picture.pixels[at + 2] == b;
        }
    return found;
}

} // namespace

TEST(long_ebb_rules,
     the_trade_page_is_one_page_with_a_heading_for_each_family_and_no_other_button) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_one_page");
    ASSERT_TRUE(game.begin());
    const auto layout = nlohmann::json::parse(text_of("layouts/trade.json"));
    // The marker's light is drawn on the marker, not at the top of the screen.
    const auto& bar = layout.at("value_bar");
    EXPECT_GE(bar.at("light")[1].get<int>(), bar.at("marker_y").get<int>());
    EXPECT_LE(bar.at("light")[1].get<int>() + bar.at("light")[3].get<int>(),
              bar.at("marker_y").get<int>() + 40);
    // The layout is of one page: four buttons (the deal, the clear, the engine room and the way
    // out) before the four arrows, one set of words, no second page and no tables of its own.
    EXPECT_TRUE(layout.at("one_page").get<bool>());
    EXPECT_EQ(layout.at("words").at("buttons"),
              (nlohmann::json::array({"Deal", "Clear", "Engine", "Leave"})));
    EXPECT_EQ(layout.at("page").at("buttons").size(), 8u);
    for (const char* gone : {"tables", "resources", "values", "values_view"})
        EXPECT_FALSE(layout.contains(gone)) << gone;
    for (const char* gone : {"resource_title", "resource_buttons", "resource_count"})
        EXPECT_FALSE(layout.at("words").contains(gone)) << gone;
    // The teal of the palette, (13, 140, 157): not the light cyan of the box that blinks round a
    // row (colours.mark_alternate), under which a heading would be lost.
    EXPECT_EQ(layout.at("colours").at("heading").get<int>(), 168);
    EXPECT_NE(layout.at("colours").at("heading"), layout.at("colours").at("mark_alternate"));
    const auto& rows = layout.at("page").at("left_rows");
    const auto& far_rows = layout.at("page").at("right_rows");
    const auto& data = game.run.host->data();
    EXPECT_EQ(data.items->families(), (std::vector<std::string>{"ship", "cargo"}));
    // The place the other table's button had, the third of the five sockets painted in the
    // backdrop, is left empty.
    const std::array<int, 4> socket{820, 912, 1012, 984};
    int number = 0;
    for (const auto& [species, offer] : trade_pages) {
        auto view = game.view();
        view.cargo().add(data.items->find("ballast_ice"), 2);
        auto* const page = open_trade(game, species, offer);
        ASSERT_NE(page, nullptr) << species << " " << offer;
        game.walk->run_ticks(3);
        const std::string name = "trade_" + std::to_string(species) + offer;
        const auto rest = game.walk->picture();
        keep_shot(rest, name + "_one_page");
        EXPECT_EQ(game.walk->screen_name(), "trade");
        EXPECT_TRUE(page->session().one_table()) << name << ": one deal for the whole table";
        // Each list holds a heading for each family that has rows, the first heading on its first
        // row: the player's list the parts, then the goods held.
        const auto mine = page->player_lines();
        const auto theirs = page->species_lines();
        std::vector<std::string> mine_headed;
        for (const auto& line : mine)
            if (line.item < 0)
                mine_headed.push_back(line.words);
        EXPECT_EQ(mine_headed, (std::vector<std::string>{"SHIP", "CARGO"})) << name;
        ASSERT_FALSE(theirs.empty());
        EXPECT_LT(theirs[0].item, 0) << name << ": the species' list begins with a heading too";
        EXPECT_LT(mine[0].item, 0);
        // The heading words are drawn in the heading colour at the first row of each list, where
        // the words of an item's row start, and not on the rows under them.
        const auto in_row = [&](const nlohmann::json& list, std::size_t row) {
            const auto& r = list[row];
            return std::array<int, 4>{r[0].get<int>() + 108, r[1].get<int>(), r[0].get<int>() + 400,
                                      r[3].get<int>()};
        };
        EXPECT_GT(pixels_of_rgb(rest, in_row(rows, 0), 13, 140, 157), 30) << name;
        EXPECT_GT(pixels_of_rgb(rest, in_row(far_rows, 0), 13, 140, 157), 30) << name;
        // (and not on the rows under them, through the whole blink of the box round a row)
        for (int tick = 0; tick < 14; ++tick) {
            EXPECT_EQ(pixels_of_rgb(game.walk->picture(), in_row(rows, 1), 13, 140, 157), 0)
                << name << " tick " << tick;
            game.walk->run_ticks(1);
        }
        const auto still = game.walk->picture(); // (the page after the blink)
        // The place of the old button is bare: nothing is drawn there, and a click there does
        // nothing.
        for (int y = socket[1] + 20; y < socket[3] - 20; ++y)
            for (int x = socket[0] + 20; x < socket[2] - 20; ++x)
                EXPECT_FALSE(is_light(still, x, y)) << name << " " << x << "," << y;
        click(*game.walk, {(socket[0] + socket[2]) / 2, (socket[1] + socket[3]) / 2});
        EXPECT_EQ(game.walk->screen_name(), "trade") << name;
        const auto after = game.walk->picture();
        EXPECT_TRUE(same_over(still, after, {0, 100, 1920, 1000})) << name << " a click there";
        game.run.session->screens().pop();
        if (!::testing::Test::HasFailure())
            ++number; // (a page is counted only when every check above held)
    }
    EXPECT_EQ(number, static_cast<int>(trade_pages.size()));
    EXPECT_EQ(number, 6);
    // A full table: seven ice (the loan's price) are seven places of the one table, put there by
    // clicks, and a side has the places of both of the rules' tables, six parts and eight goods.
    {
        auto view = game.view();
        view.cargo().add(data.items->find("ballast_ice"), 7);
        auto* const full = open_trade(game, 2);
        ASSERT_NE(full, nullptr);
        game.walk->run_ticks(3);
        const auto places =
            static_cast<std::size_t>(data.numbers.component_places + data.numbers.resource_places);
        EXPECT_GE(layout.at("page").at("offer").size(), places);
        EXPECT_GE(layout.at("page").at("request").size(), places);
        for (int i = 0; i < 7; ++i)
            ASSERT_TRUE(
                put_by_click(*game.walk, *full, layout, false, data.items->find("ballast_ice")))
                << i;
        ASSERT_TRUE(put_by_click(*game.walk, *full, layout, true, data.items->find("tide_chart")));
        game.walk->run_ticks(3);
        keep_shot(game.walk->picture(), "trade_full_table_seven_ice");
        EXPECT_TRUE(full->session().acceptable(games::trade::category::resources));
        game.run.session->screens().pop();
    }
    // Every heading's words fit the row it is drawn in, from where an item's words start.
    render::indexed_renderer measure;
    auto* const page = open_trade(game, 2);
    ASSERT_NE(page, nullptr);
    const auto& assets = page->page_assets();
    const int room = rows[0][2].get<int>() - rows[0][0].get<int>() - assets.layout.list_text.x;
    for (const auto& family : data.items->families()) {
        const auto words = games::screens::trade_heading_words(family);
        EXPECT_LT(measure.text_width(assets.label_font, words), room) << words;
    }
    game.run.session->screens().pop();
}

TEST(long_ebb_rules, a_buttons_words_are_centred_in_the_button) {
    SKIP_WITHOUT_LARGE_FILES();
    started_game game("starspeed_long_ebb_rules_centred");
    ASSERT_TRUE(game.begin());
    const auto layout = nlohmann::json::parse(text_of("layouts/trade.json"));
    for (const auto& [species, offer] : trade_pages) {
        auto* const page = open_trade(game, species, offer);
        ASSERT_NE(page, nullptr);
        game.walk->run_ticks(3);
        const auto& picture = game.walk->picture();
        int centred = 0, height_of_capitals = 0;
        for (int b = 0; b < 4; ++b) {
            const auto box = layout.at("page")
                                 .at("buttons")[static_cast<std::size_t>(b)]
                                 .at("area")
                                 .get<std::array<int, 4>>();
            int left = 99999, right = -1, top = 99999, bottom = -1;
            for (int y = box[1]; y <= box[3]; ++y)
                for (int x = box[0]; x <= box[2]; ++x)
                    if (is_light(picture, x, y)) {
                        left = std::min(left, x), right = std::max(right, x);
                        top = std::min(top, y), bottom = std::max(bottom, y);
                    }
            if (right < 0)
                continue;
            ++centred;
            // The picture is 192 wide and 72 high from the corner of the click area.
            const int across = box[0] + 96, down = box[1] + 36;
            EXPECT_LE(std::abs((left + right + 1) / 2 - across), 1)
                << species << offer << " button " << b << " across";
            // (A word with a tail below the line, as Engine's g, is measured by its top.)
            if (height_of_capitals == 0)
                height_of_capitals = bottom - top + 1;
            EXPECT_LE(std::abs(top + height_of_capitals / 2 - down), 1)
                << species << offer << " button " << b << " down";
        }
        EXPECT_EQ(centred, 4) << "the page's four buttons all have their words";
        game.run.session->screens().pop();
    }
}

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
