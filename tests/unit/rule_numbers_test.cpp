// The numbers a game's rules are made of (the tank, the craft store, the table's places and the
// starting pods), read from a game's own file and used where the program once fixed them; and the
// switch that makes a game give them all and answer for every rule of its own.
#include "ext/registry.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/default_rules.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/home_refit.h"
#include "games/common/combat/species_makers.h"
#include "games/common/hooks/game_flow.h"
#include "games/common/hooks/game_pages.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/page_keys.h"
#include "games/common/hooks/port_pages.h"
#include "games/common/hooks/world_events.h"
#include "games/common/host/game_host.h"
#include "games/common/module/builtin_module.h"
#include "games/common/pack/pack_game.h"
#include "games/common/pack/pack_manifest.h"
#include "games/common/screens/screens.h"
#include "games/common/trade/rule_numbers.h"
#include "games/common/trade/trade.h"
#include "games/hyperspeed/hyperspeed_rules.h"
#include "games/originals/originals.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::common {
void load_module(hooks::mod_host& host);
}

namespace {

using namespace starspeed;
namespace trade = games::trade;
using games::trade::rule_numbers;

/// A game's data with the numbers the file gives.
games::hooks::game_data data_with(std::string_view text) {
    games::hooks::game_data data;
    const auto added = games::common::add_game_data(data, games::common::numbers_file, text);
    EXPECT_TRUE(added) << (added ? "" : added.error().message);
    return data;
}

const char* const all_numbers =
    R"({"tank": 360, "craft_store": 6, "component_places": 6, "resource_places": 4, "starting_pods": 0})";

/// A species that sells fuel (price 1) and the item 0, and buys the item 1, for the table's tests.
trade::price_row fuel_row() {
    trade::price_row row;
    row.sells[trade::fuel_item] = 1;
    row.sells[0] = 1;
    row.buys[1] = 1;
    row.buys[trade::first_resource] = 1;
    return row;
}

std::filesystem::path fresh_dir(const char* name) {
    const auto dir = starspeed::test_files::temp_root() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

/// The pack the tests ship, mounted.
struct test_pack {
    vfs::vfs files;
    test_pack() {
        auto source =
            vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
        if (source)
            files.mount("pack", std::move(*source));
    }
};

} // namespace

TEST(rule_numbers, are_the_original_games_unless_the_game_gives_others) {
    const rule_numbers original;
    EXPECT_EQ(original.tank, 500);
    EXPECT_EQ(original.craft_store, 10);
    EXPECT_EQ(original.component_places, 12);
    EXPECT_EQ(original.resource_places, 8);
    EXPECT_EQ(original.starting_pods, 3);
    EXPECT_EQ(original.given, 0u);
    EXPECT_FALSE(original.complete());
    // (What the program's constants are, which the games' own data replaces.)
    EXPECT_EQ(trade::full_fuel, 500);
    EXPECT_EQ(trade::full_missiles, 10);
    EXPECT_EQ(trade::max_component_slots, 12);
    EXPECT_EQ(trade::max_resource_slots, 8);
    for (const auto game_module : {"starspeed.lightspeed", "starspeed.hyperspeed"}) {
        const auto data = games::common::shipped_game_data(game_module);
        ASSERT_TRUE(data) << data.error().message;
        EXPECT_EQ(data->numbers, original) << game_module;
    }
}

TEST(rule_numbers, a_file_sets_the_numbers_it_gives_and_notes_which) {
    const auto all = data_with(all_numbers);
    EXPECT_EQ(all.numbers.tank, 360);
    EXPECT_EQ(all.numbers.craft_store, 6);
    EXPECT_EQ(all.numbers.component_places, 6);
    EXPECT_EQ(all.numbers.resource_places, 4);
    EXPECT_EQ(all.numbers.starting_pods, 0);
    EXPECT_TRUE(all.numbers.complete());
    const auto some = data_with(R"({"tank": 400, "starting_pods": 2})");
    EXPECT_EQ(some.numbers.tank, 400);
    EXPECT_EQ(some.numbers.starting_pods, 2);
    EXPECT_EQ(some.numbers.craft_store, 10); // (left as the originals have it)
    EXPECT_FALSE(some.numbers.complete());
    EXPECT_NE(some.numbers.given, 0u);
}

TEST(rule_numbers, a_bad_file_is_refused_naming_the_file_and_the_place_and_changes_nothing) {
    games::hooks::game_data data;
    const std::vector<std::pair<std::string, std::string>> bad{
        {R"({"tanks": 360})", "tanks"},                      // an unknown key
        {R"({"tank": "360"})", "tank"},                      // text, not a number
        {R"({"tank": 360.5})", "tank"},                      // not whole
        {R"({"tank": true})", "tank"},                       // a flag
        {R"({"tank": 0})", "tank"},                          // too small
        {R"({"tank": 32768})", "tank"},                      // too large
        {R"({"craft_store": -1})", "craft_store"},           //
        {R"({"component_places": 13})", "component_places"}, // more than the page has
        {R"({"component_places": 0})", "component_places"},
        {R"({"resource_places": 9})", "resource_places"},
        {R"({"starting_pods": 40000})", "starting_pods"},
        {R"({})", "no number"}, // nothing in it
        {R"([1, 2])", "object"},
        {R"({"tank": )", "numbers.json"}, // not JSON at all
    };
    for (const auto& [text, place] : bad) {
        const auto added = games::common::add_game_data(data, games::common::numbers_file, text);
        ASSERT_FALSE(added) << text;
        EXPECT_NE(added.error().message.find("rules/numbers.json"), std::string::npos)
            << added.error().message;
        EXPECT_NE(added.error().message.find(place), std::string::npos) << added.error().message;
        EXPECT_EQ(data.numbers, rule_numbers{}) << text;
    }
    // A file too long to be a list of five numbers is refused without being read.
    std::string padded = R"({"tank": 360,)" + std::string(5000, ' ') + R"("craft_store": 6})";
    EXPECT_FALSE(games::common::add_game_data(data, games::common::numbers_file, padded));
}

TEST(rule_numbers, a_mod_cannot_change_the_numbers) {
    auto data = data_with(all_numbers);
    EXPECT_FALSE(
        games::common::add_mod_data(data, games::common::numbers_file, R"({"tank": 100})"));
    EXPECT_EQ(data.numbers.tank, 360);
}

TEST(rule_numbers, the_table_has_the_places_the_game_gives) {
    rule_numbers numbers;
    numbers.component_places = 2;
    numbers.resource_places = 1;
    trade::holdings held;
    held.components[1] = 5;
    held.resources[0] = 5;
    trade::session table(fuel_row(), held, 100, numbers);
    EXPECT_EQ(table.offer(1), trade::status::ok);
    EXPECT_EQ(table.offer(1), trade::status::ok);
    EXPECT_EQ(table.offer(1), trade::status::table_full); // (the original's table has twelve)
    EXPECT_EQ(table.request(0), trade::status::ok);
    EXPECT_EQ(table.request(0), trade::status::ok);
    EXPECT_EQ(table.request(0), trade::status::table_full);
    EXPECT_EQ(table.offer(trade::first_resource), trade::status::ok);
    EXPECT_EQ(table.offer(trade::first_resource), trade::status::table_full);
    // The same table with the original's numbers still has room.
    trade::session original(fuel_row(), held, 100);
    for (int i = 0; i < 5; ++i)
        EXPECT_EQ(original.offer(1), trade::status::ok);
}

TEST(rule_numbers, a_deal_for_fuel_fills_the_games_tank_and_only_below_it) {
    rule_numbers numbers;
    numbers.tank = 360;
    trade::holdings held;
    held.components[1] = 5;
    trade::session low(fuel_row(), held, 359, numbers);
    EXPECT_TRUE(low.species_sells(trade::fuel_item));
    ASSERT_EQ(low.request(trade::fuel_item), trade::status::ok);
    ASSERT_EQ(low.offer(1), trade::status::ok);
    const auto deal = low.accept(trade::category::components);
    EXPECT_TRUE(deal.accepted);
    EXPECT_TRUE(deal.refilled_fuel);
    EXPECT_EQ(low.fuel_level(), 360); // (not the original's 500)
    // A tank of the original's size is not full at 360, and the game's is.
    trade::session full(fuel_row(), held, 360, numbers);
    EXPECT_FALSE(full.species_sells(trade::fuel_item));
    EXPECT_EQ(full.request(trade::fuel_item), trade::status::fuel_unavailable);
    trade::session original(fuel_row(), held, 360);
    EXPECT_TRUE(original.species_sells(trade::fuel_item));
}

TEST(rule_numbers, the_trade_screens_hold_the_games_numbers) {
    rule_numbers numbers;
    numbers.tank = 360;
    numbers.component_places = 3;
    content::string_table strings;
    trade::ship_cargo cargo;
    cargo.fuel = 360;
    cargo.goods.components[1] = 9;
    games::screens::trade_screen screen(strings, "species", fuel_row(), cargo, nullptr, numbers);
    EXPECT_FALSE(screen.session().species_sells(trade::fuel_item)); // (the tank is full)
    cargo.fuel = 100;
    games::screens::trade_screen low(strings, "species", fuel_row(), cargo, nullptr, numbers);
    EXPECT_TRUE(low.session().species_sells(trade::fuel_item));
}

TEST(rule_numbers, a_refit_fills_the_games_tank_store_and_pods) {
    games::common::home_refit_state state;
    state.fuel = 1, state.missiles = 1, state.pods = 9, state.armour = 2, state.since_home = 120;
    rule_numbers numbers;
    numbers.tank = 360, numbers.craft_store = 6, numbers.starting_pods = 1;
    const auto refit = games::common::home_refit(state, numbers);
    EXPECT_EQ(refit.fuel, 360);
    EXPECT_EQ(refit.missiles, 6);
    EXPECT_EQ(refit.pods, 1);
    EXPECT_EQ(refit.armour, 4); // (the armour's rule is unchanged: one for each fifty days)
    const auto original = games::common::home_refit(state);
    EXPECT_EQ(original.fuel, 500);
    EXPECT_EQ(original.missiles, 10);
    EXPECT_EQ(original.pods, 3);
}

namespace {

/// The test pack's game, started, with the numbers the file gives.
struct numbered_game {
    test_pack pack;
    std::unique_ptr<games::common::campaign> game;
    games::hooks::game_data data;
    explicit numbered_game(std::string_view numbers) {
        auto loaded = games::pack::load_pack(pack.files, fresh_dir("starspeed_rule_numbers_test"));
        EXPECT_TRUE(loaded) << (loaded ? "" : loaded.error().message);
        game = std::move(loaded->campaign);
        data = game->data();
        EXPECT_TRUE(games::common::add_game_data(data, games::common::numbers_file, numbers));
        game->use_game_data(data);
    }
};

} // namespace

TEST(rule_numbers, a_new_game_starts_with_the_games_tank_craft_and_pods) {
    numbered_game g(all_numbers);
    ASSERT_TRUE(g.game->begin_new_game(1));
    const auto player = g.game->world().view<games::player_tag>().front();
    const auto& cargo = g.game->world().get<trade::ship_cargo>(player);
    EXPECT_EQ(cargo.fuel, 360);
    EXPECT_EQ(cargo.missiles, 6);
    EXPECT_EQ(g.game->mining_hold_of(player).pods, 0);
    // The cockpit's gauge reads the game's full tank as full.
    EXPECT_EQ(g.game->instruments().fuel, 500);
}

TEST(rule_numbers, a_new_game_without_numbers_starts_as_the_originals_do) {
    numbered_game g(R"({"tank": 500})");
    ASSERT_TRUE(g.game->begin_new_game(1));
    const auto player = g.game->world().view<games::player_tag>().front();
    const auto& cargo = g.game->world().get<trade::ship_cargo>(player);
    EXPECT_EQ(cargo.fuel, 500);
    EXPECT_EQ(cargo.missiles, 10);
    EXPECT_EQ(g.game->mining_hold_of(player).pods, 3);
}

TEST(rule_numbers, a_base_beaten_fills_the_games_tank) {
    numbered_game g(R"({"tank": 360})");
    ASSERT_TRUE(g.game->begin_new_game(1));
    const auto player = g.game->world().view<games::player_tag>().front();
    g.game->world().get<trade::ship_cargo>(player).fuel = 5;
    const auto home = g.game->world().get<games::location>(player).system;
    ASSERT_TRUE(g.game->world().valid(home));
    g.game->win_fight(home, 2, 0); // (a base: a fight of level 0)
    EXPECT_EQ(g.game->world().get<trade::ship_cargo>(player).fuel, 360);
}

TEST(rule_numbers, a_beaten_fleet_is_gone_for_the_visit_only_and_a_fight_in_open_space_keeps_it) {
    numbered_game g(R"({"tank": 360})");
    g.data.rules.fleets_stay_gone = true;
    g.game->use_game_data(g.data);
    ASSERT_TRUE(g.game->begin_new_game(1));
    const auto player = g.game->world().view<games::player_tag>().front();
    const auto home = g.game->world().get<games::location>(player).system;
    ASSERT_TRUE(g.game->world().valid(home));
    EXPECT_FALSE(g.game->fleet_beaten_at(home));
    g.game->win_fight(home, 2, 2);
    EXPECT_TRUE(g.game->fleet_beaten_at(home));
    // A fight won in open space (no system) beats no fleet and does not give this one back.
    g.game->win_fight(entt::null, 2, 2);
    EXPECT_TRUE(g.game->fleet_beaten_at(home)) << "the visit goes on";
    // A pod landing at the home is a new arrival: the fleet may meet the ship again.
    ASSERT_TRUE(g.game->bring_pod_home());
    EXPECT_FALSE(g.game->fleet_beaten_at(home));
    // (Beaten again, and a visit ended by a move that carries the ship off clears it.)
    g.game->win_fight(home, 2, 2);
    ASSERT_TRUE(g.game->fleet_beaten_at(home));
    g.game->end_the_visit();
    EXPECT_FALSE(g.game->fleet_beaten_at(home));
    // A game without the rule keeps no such mark at all.
    numbered_game plain(R"({"tank": 360})");
    ASSERT_TRUE(plain.game->begin_new_game(1));
    const auto there =
        plain.game->world()
            .get<games::location>(plain.game->world().view<games::player_tag>().front())
            .system;
    plain.game->win_fight(there, 2, 2);
    EXPECT_FALSE(plain.game->fleet_beaten_at(there));
}

TEST(rule_numbers, the_gauge_shows_the_games_tank_in_proportion) {
    numbered_game g(R"({"tank": 250})");
    ASSERT_TRUE(g.game->begin_new_game(1));
    const auto player = g.game->world().view<games::player_tag>().front();
    g.game->world().get<trade::ship_cargo>(player).fuel = 125;
    EXPECT_EQ(g.game->instruments().fuel, 250); // (half a tank is half the gauge's 500)
}

TEST(own_rules, a_manifest_says_it_and_only_true_or_false) {
    const auto yes =
        games::pack::read_pack_manifest("id = \"p\"\nname = \"P\"\napi = 1\nown_rules = true\n");
    ASSERT_TRUE(yes) << yes.error().message;
    EXPECT_TRUE(yes->own_rules);
    const auto no = games::pack::read_pack_manifest("id = \"p\"\nname = \"P\"\napi = 1\n");
    ASSERT_TRUE(no);
    EXPECT_FALSE(no->own_rules);
    EXPECT_FALSE(games::pack::read_pack_manifest(
        "id = \"p\"\nname = \"P\"\napi = 1\nown_rules = \"yes\"\n"));
    EXPECT_FALSE(
        games::pack::read_pack_manifest("id = \"p\"\nname = \"P\"\napi = 1\nown_rules = 1\n"));
    games::hooks::game_data data;
    ASSERT_TRUE(games::pack::apply_pack_options(data, *yes));
    EXPECT_TRUE(data.program.own_rules);
}

TEST(own_rules, a_game_must_give_every_number_or_is_refused_naming_the_file) {
    const auto dir = fresh_dir("starspeed_own_rules_numbers_test");
    std::filesystem::create_directories(dir / "rules");
    std::ofstream(dir / "game.toml") << "id = \"p\"\nname = \"P\"\napi = 1\nown_rules = true\n";
    const auto numbers = dir / "rules" / "numbers.json";
    const auto read = [&]() {
        vfs::vfs files;
        auto source = vfs::directory_source::open(dir.string());
        EXPECT_TRUE(source);
        files.mount("pack", std::move(*source));
        games::hooks::game_data data;
        data.program.own_rules = true;
        return games::pack::read_pack_numbers(files, data);
    };
    // No file: refused.
    auto refused = read();
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("rules/numbers.json"), std::string::npos)
        << refused.error().message;
    // A file with some of them: refused.
    std::ofstream(numbers) << R"({"tank": 360, "craft_store": 6})";
    EXPECT_FALSE(read());
    // All of them: read, with the game's list of items.
    std::ofstream(numbers) << all_numbers;
    std::ofstream(dir / "rules" / "items.json")
        << R"({"items": [{"id": "a", "family": "f", "kind": "fitted"}]})";
    EXPECT_TRUE(read());
    // A game without own_rules needs none.
    std::filesystem::remove(numbers);
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir.string());
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    games::hooks::game_data data;
    EXPECT_TRUE(games::pack::read_pack_numbers(files, data));
    EXPECT_EQ(data.numbers, rule_numbers{});
}

TEST(own_rules, a_pack_without_the_switch_reads_its_numbers_from_its_own_file_only) {
    const auto dir = fresh_dir("starspeed_pack_numbers_test");
    std::filesystem::create_directories(dir / "rules");
    std::ofstream(dir / "game.toml") << "id = \"p\"\nname = \"P\"\napi = 1\n";
    std::ofstream(dir / "rules" / "numbers.json") << R"({"tank": 300})";
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir.string());
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    games::hooks::game_data data;
    ASSERT_TRUE(games::pack::read_pack_numbers(files, data));
    EXPECT_EQ(data.numbers.tank, 300);
    EXPECT_EQ(data.numbers.craft_store, 10);
    // A file with a number out of range stops the game with the file named.
    std::ofstream(dir / "rules" / "numbers.json") << R"({"tank": 0})";
    games::hooks::game_data other;
    const auto refused = games::pack::read_pack_numbers(files, other);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("rules/numbers.json"), std::string::npos);
}

namespace {

using namespace games;

/// What a game with its own rules gives in place of each rule of the original games: answers that
/// never reach them.
struct own_travel final : hooks::travel_rules {
    int fuel_for(int, int) const override { return 1; }
    std::vector<int> legs(int) const override { return {1}; }
    common::encounter roll_encounter(const common::encounter_world&) override { return {}; }
    bool attacks(int, hooks::species_number, const common::attack_rule&, const hooks::standing_fn&,
                 const hooks::random15_fn&) override {
        return false;
    }
    bool answers_hail(int, hooks::species_number, bool) const override { return false; }
    int meeting_seconds(int, hooks::species_number, int) const override { return 1; }
};
struct own_trade final : hooks::trade_rules {
    trade::price_row prices(hooks::species_number,
                            const trade::price_row& standard) const override {
        return standard;
    }
    bool acceptable(int, int) const override { return true; }
};
struct own_combat final : hooks::combat_rules {
    std::int16_t damage_unit(int, std::int64_t) const override { return 1; }
    int hit_amount(hooks::species_number, int amount) const override { return amount; }
    int systems_hit(combat::ship_systems&, hooks::species_number, hooks::hit_effect, int,
                    core::rng&) const override {
        return 0;
    }
    hooks::approach_rules approach(hooks::species_number,
                                   const hooks::approach_rules& standard) const override {
        return standard;
    }
};
struct own_fights final : hooks::fight_rules {
    std::shared_ptr<const combat::enemy_species> species(hooks::species_number,
                                                         const hooks::fight_data&) const override {
        return nullptr;
    }
};
struct own_ship final : hooks::ship_rules {
    int gun_delay(const hooks::declared_ship&) const override { return 1; }
    int gun_damage(const hooks::declared_ship&) const override { return 1; }
    int power_capacity(const hooks::declared_ship&) const override { return 1; }
    int shield_front(const hooks::declared_ship&) const override { return 0; }
    int shield_back(const hooks::declared_ship&) const override { return 0; }
    int drive_working(const hooks::declared_ship&) const override { return 1; }
    int fuel_for(const hooks::declared_ship&, int length) const override { return length; }
    int hit(hooks::declared_ship&, hooks::hit_effect, int, core::rng&) const override { return 0; }
    int demand(hooks::declared_ship&, int, core::rng&) const override { return 0; }
    void strip(hooks::declared_ship&, core::rng&) const override {}
    void surrender(hooks::declared_ship&) const override {}
    void restore(hooks::declared_ship&, int) const override {}
};
struct own_mining final : hooks::mining_rules {
    survey::mine_result mine(survey::mining_hold&, survey::mining_site&,
                             trade::holdings*) const override {
        return survey::mine_result::mined;
    }
};
struct own_ending final : hooks::ending_rules {
    bool ends_at(const entt::registry&, entt::entity) const override { return false; }
    hooks::ending_outcome outcome(hooks::campaign_view&) override { return {}; }
};
struct own_flow final : hooks::game_flow {
    std::optional<hooks::flow_step> next(hooks::campaign_view&, const hooks::flow_event&) override {
        return std::nullopt;
    }
};
struct own_species final : hooks::species_rules {
    void start(hooks::campaign_view&, hooks::variable_map&) override {}
    void take_stock(hooks::campaign_view&, hooks::variable_map&) override {}
    void settle_tally(hooks::campaign_view&, hooks::variable_map&, hooks::species_number) override {
    }
};
struct own_talk final : hooks::talk_actions {
    hooks::talk_result run(hooks::campaign_view&, const hooks::talk_call&) override { return {}; }
    void opened(hooks::campaign_view&, hooks::species_number) override {}
    std::function<std::string(int)> insert(hooks::campaign_view&, hooks::species_number) override {
        return {};
    }
};
struct own_world final : hooks::world_events {
    void leg_flown(hooks::campaign_view&, int) override {}
    void arrived(hooks::campaign_view&, entt::entity) override {}
    bool fight_won(hooks::campaign_view&, hooks::species_number, int) override { return false; }
    bool spares_base(hooks::campaign_view&, hooks::species_number, entt::entity) override {
        return false;
    }
    void base_beaten(hooks::campaign_view&, entt::entity) override {}
    void ship_lost(hooks::campaign_view&) override {}
    hooks::home_refit_state home_visit(hooks::campaign_view&,
                                       hooks::home_refit_state arriving) override {
        return arriving;
    }
    hooks::pod_trip pod(hooks::campaign_view&) override { return {}; }
};
struct own_pages final : hooks::game_pages {
    std::unique_ptr<ui::screen> status_page(hooks::campaign_view&) override { return nullptr; }
    std::unique_ptr<ui::screen> ending(hooks::campaign_view&,
                                       const common::ending_outcome&) override {
        return nullptr;
    }
};
struct own_lines final : hooks::menu_lines {
    std::vector<hooks::menu_line> below(hooks::campaign_view&, std::string_view) override {
        return {};
    }
};
struct own_keys final : hooks::page_keys {
    std::unique_ptr<ui::screen> pressed(hooks::campaign_view&, const input::input_state&) override {
        return nullptr;
    }
};
struct own_port final : hooks::port_pages {
    std::unique_ptr<ui::screen> title(hooks::campaign_view&) override { return nullptr; }
    std::unique_ptr<ui::screen> pause_menu(hooks::campaign_view&, pause_answer, bool,
                                           bool) override {
        return nullptr;
    }
    std::unique_ptr<ui::screen> settings(hooks::campaign_view&) override { return nullptr; }
    std::unique_ptr<ui::screen> file_dialog(hooks::campaign_view&, bool, screen_sink) override {
        return nullptr;
    }
};

/// Replaces `T` by `Own`, which never calls what it replaces.
template <class T, class Own> void replace(ext::context& context) {
    context.decorate<T>(
        [](std::unique_ptr<T>) -> std::unique_ptr<T> { return std::make_unique<Own>(); });
}

/// A module of a game with its own rules that replaces every rule of the original games.
void replace_every_rule(ext::context& context) {
    replace<hooks::travel_rules, own_travel>(context);
    replace<hooks::trade_rules, own_trade>(context);
    replace<hooks::combat_rules, own_combat>(context);
    replace<hooks::fight_rules, own_fights>(context);
    replace<hooks::ship_rules, own_ship>(context);
    replace<hooks::mining_rules, own_mining>(context);
    replace<hooks::ending_rules, own_ending>(context);
    replace<hooks::game_flow, own_flow>(context);
    replace<hooks::species_rules, own_species>(context);
    replace<hooks::talk_actions, own_talk>(context);
    replace<hooks::world_events, own_world>(context);
    replace<hooks::game_pages, own_pages>(context);
    replace<hooks::menu_lines, own_lines>(context);
    replace<hooks::page_keys, own_keys>(context);
    replace<hooks::port_pages, own_port>(context);
}

/// Makes reaching a rule of the original games throw, naming the service, for as long as it lives.
struct throwing_stop {
    common::inherited_rule_stop before;
    throwing_stop()
        : before(common::set_inherited_rule_stop(
              [](std::string_view service) { throw std::runtime_error(std::string(service)); })) {}
    ~throwing_stop() { common::set_inherited_rule_stop(std::move(before)); }
};

std::string reached(const std::function<void()>& ask) {
    try {
        ask();
    } catch (const std::runtime_error& e) {
        return e.what();
    }
    return {};
}

} // namespace

TEST(own_rules, a_rule_of_the_originals_that_is_reached_stops_the_program_naming_it) {
    throwing_stop stop;
    const auto services = common::default_rules({}, nullptr, nullptr, true);
    EXPECT_EQ(
        reached([&] { (void)ext::service_ref<hooks::trade_rules>(*services)->acceptable(1, 1); }),
        "trade_rules");
    EXPECT_EQ(
        reached([&] { (void)ext::service_ref<hooks::travel_rules>(*services)->fuel_for(50, 3); }),
        "travel_rules");
    EXPECT_EQ(
        reached([&] { (void)ext::service_ref<hooks::combat_rules>(*services)->hit_amount(2, 1); }),
        "combat_rules");
    EXPECT_EQ(reached([&] {
                  (void)ext::service_ref<hooks::ending_rules>(*services)->ends_at(entt::registry{},
                                                                                  entt::null);
              }),
              "ending_rules");
    EXPECT_EQ(reached([&] {
                  survey::mining_hold hold;
                  survey::mining_site site;
                  (void)ext::service_ref<hooks::mining_rules>(*services)->mine(hold, site, nullptr);
              }),
              "mining_rules");
}

TEST(own_rules, a_fights_rules_and_the_pages_of_the_originals_are_refused_not_a_stop) {
    throwing_stop stop;
    const auto services = common::default_rules({}, nullptr, nullptr, true);
    // No rules for the species and no page: the caller shows nothing, and the program goes on.
    const combat::stats_book book;
    const std::map<std::string, core::byte_vector> files;
    const hooks::fight_data data{book, files, [](int) { return nullptr; }};
    std::shared_ptr<const combat::enemy_species> rules;
    EXPECT_EQ(
        reached([&] { rules = ext::service_ref<hooks::fight_rules>(*services)->species(3, data); }),
        "");
    EXPECT_EQ(rules, nullptr);
    const auto listed = common::inherited_rules(*services);
    EXPECT_NE(std::find(listed.begin(), listed.end(), "fight_rules"), listed.end());
}

TEST(own_rules, a_module_that_replaces_a_rule_never_reaches_the_original) {
    throwing_stop stop;
    const auto services = common::default_rules(
        [](ext::context& context) { replace<hooks::trade_rules, own_trade>(context); }, nullptr,
        nullptr, true);
    EXPECT_EQ(reached([&] {
                  EXPECT_TRUE(ext::service_ref<hooks::trade_rules>(*services)->acceptable(1, 5));
              }),
              "");
    // A module that wraps the rule and calls it reaches the original.
    struct calling final : hooks::trade_rules {
        explicit calling(std::unique_ptr<hooks::trade_rules> next) : next_(std::move(next)) {}
        trade::price_row prices(hooks::species_number s,
                                const trade::price_row& standard) const override {
            return next_->prices(s, standard);
        }
        bool acceptable(int offered, int requested) const override {
            return next_->acceptable(offered, requested);
        }
        std::unique_ptr<hooks::trade_rules> next_;
    };
    const auto wrapped = common::default_rules(
        [](ext::context& context) {
            context.decorate<hooks::trade_rules>([](std::unique_ptr<hooks::trade_rules> next) {
                return std::unique_ptr<hooks::trade_rules>(
                    std::make_unique<calling>(std::move(next)));
            });
        },
        nullptr, nullptr, true);
    EXPECT_EQ(
        reached([&] { (void)ext::service_ref<hooks::trade_rules>(*wrapped)->acceptable(1, 5); }),
        "trade_rules");
}

TEST(own_rules, a_game_without_the_switch_reaches_the_originals_as_ever) {
    throwing_stop stop;
    const auto services = common::default_rules();
    EXPECT_EQ(reached([&] {
                  EXPECT_TRUE(ext::service_ref<hooks::trade_rules>(*services)->acceptable(5, 5));
              }),
              "");
    EXPECT_EQ(ext::service_ref<hooks::travel_rules>(*services)->fuel_for(50, 3), 50);
}

TEST(own_rules, the_rules_a_game_still_has_as_the_originals_are_listed) {
    // The two original games have them all.
    const std::vector<std::string> all{
        "travel_rules", "trade_rules",  "combat_rules", "fight_rules",   "ship_rules",
        "mining_rules", "ending_rules", "game_flow",    "species_rules", "talk_actions",
        "world_events", "game_pages",   "menu_lines",   "page_keys",     "port_pages"};
    auto first = originals::default_rules();
    auto listed = common::inherited_rules(*first);
    EXPECT_FALSE(listed.empty());
    // (The second game replaces some of them.)
    auto second = hyperspeed::default_rules();
    const auto second_listed = common::inherited_rules(*second);
    EXPECT_FALSE(second_listed.empty());
    for (const auto& name : second_listed)
        EXPECT_NE(std::find(all.begin(), all.end(), name), all.end()) << name;
    std::sort(listed.begin(), listed.end());
    auto sorted = all;
    std::sort(sorted.begin(), sorted.end());
    EXPECT_EQ(listed, sorted);
    // A game that has replaced one of them: the list names the rest.
    const auto some = common::default_rules(
        [](ext::context& context) { replace<hooks::trade_rules, own_trade>(context); }, nullptr,
        nullptr, true);
    const auto rest = common::inherited_rules(*some);
    EXPECT_EQ(rest.size(), all.size() - 1);
    EXPECT_EQ(std::find(rest.begin(), rest.end(), "trade_rules"), rest.end());
}

TEST(own_rules, a_game_that_replaces_every_rule_has_none_of_the_originals) {
    const auto services = common::default_rules(replace_every_rule, nullptr, nullptr, true);
    EXPECT_TRUE(common::inherited_rules(*services).empty());
    // (And the campaign says the same of the services it was given.)
    test_pack pack;
    auto loaded =
        games::pack::load_pack(pack.files, fresh_dir("starspeed_own_rules_campaign_test"));
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_FALSE(loaded->campaign->inherited_rules().empty());
    loaded->campaign->use_own_services(services);
    EXPECT_TRUE(loaded->campaign->inherited_rules().empty());
}

TEST(own_rules, the_host_gives_the_modules_the_switch_a_game_data_says) {
    for (const bool own : {false, true}) {
        vfs::vfs files;
        auto host = games::host::game_host::open_pack(files, std::string(games::common_module_id));
        host->data_to_set().program.own_rules = own;
        const games::builtin_module table[] = {
            {games::common_module_id, games::load_common_module}};
        ASSERT_TRUE(host->load_modules(table));
        throwing_stop stop;
        const auto asked = reached([&] {
            (void)ext::service_ref<hooks::trade_rules>(host->services())->acceptable(1, 1);
        });
        EXPECT_EQ(asked, own ? "trade_rules" : "");
        EXPECT_FALSE(common::inherited_rules(host->services()).empty());
    }
}

TEST(rule_numbers, the_schemas_name_the_keys_and_bounds_the_reader_has) {
    const auto read = [](const std::string& path) {
        std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + path);
        return nlohmann::json::parse(in);
    };
    const auto numbers = read("/docs/modding/schemas/rule_numbers.schema.json");
    const auto& keys = numbers.at("properties");
    EXPECT_FALSE(numbers.at("additionalProperties").get<bool>());
    EXPECT_EQ(keys.size(), 5u);
    EXPECT_EQ(keys.at("tank").at("maximum").get<int>(), rule_numbers::largest);
    EXPECT_EQ(keys.at("component_places").at("maximum").get<int>(),
              rule_numbers::original_component_places);
    EXPECT_EQ(keys.at("resource_places").at("maximum").get<int>(),
              rule_numbers::original_resource_places);
    // Every key and every bound the schema gives is read as the schema says: the top of each is
    // accepted, one more is not.
    for (const auto& [key, rule] : keys.items()) {
        const int most = rule.at("maximum").get<int>(), least = rule.at("minimum").get<int>();
        games::hooks::game_data data;
        EXPECT_TRUE(games::common::add_game_data(data, games::common::numbers_file,
                                                 "{\"" + key + "\": " + std::to_string(most) + "}"))
            << key;
        EXPECT_TRUE(games::common::add_game_data(
            data, games::common::numbers_file, "{\"" + key + "\": " + std::to_string(least) + "}"))
            << key;
        EXPECT_FALSE(
            games::common::add_game_data(data, games::common::numbers_file,
                                         "{\"" + key + "\": " + std::to_string(most + 1) + "}"))
            << key;
        EXPECT_FALSE(
            games::common::add_game_data(data, games::common::numbers_file,
                                         "{\"" + key + "\": " + std::to_string(least - 1) + "}"))
            << key;
    }
    const auto game = read("/docs/modding/schemas/game.schema.json");
    EXPECT_TRUE(game.at("properties").contains("own_rules"));
}

// ------------------------------------------------------------------- the home visit and the pod

namespace {

/// World events that change what a visit home does and what the pod's trip is, and note that the
/// ship was lost.
class own_home final : public games::hooks::world_events_forward {
public:
    own_home(std::unique_ptr<games::hooks::world_events> next, int& lost)
        : world_events_forward(std::move(next)), lost_(lost) {}
    games::hooks::home_refit_state home_visit(games::hooks::campaign_view&,
                                              games::hooks::home_refit_state arriving) override {
        arriving.fuel = 77, arriving.missiles = 3, arriving.pods = 2;
        arriving.armour += 1; // (and not the days away)
        arriving.since_home = 0;
        return arriving;
    }
    games::hooks::pod_trip pod(games::hooks::campaign_view&) override {
        games::hooks::pod_trip trip;
        trip.replaces_ship = false, trip.restocks = false, trip.days = 0, trip.armour = 4;
        return trip;
    }
    void ship_lost(games::hooks::campaign_view& view) override {
        ++lost_;
        world_events_forward::ship_lost(view);
    }

private:
    int& lost_;
};

/// A game of the test pack with the services of the original games, the world events wrapped by
/// `own_home` if asked.
struct homed_game {
    numbered_game g{all_numbers};
    int lost = 0;
    entt::entity player = entt::null;
    explicit homed_game(bool own) {
        const auto services = games::common::default_rules([&](ext::context& context) {
            if (own)
                context.decorate<games::hooks::world_events>(
                    [this](std::unique_ptr<games::hooks::world_events> next) {
                        return std::unique_ptr<games::hooks::world_events>(
                            std::make_unique<own_home>(std::move(next), lost));
                    });
        });
        g.game->use_own_services(services);
        EXPECT_TRUE(g.game->begin_new_game(1));
        player = g.game->world().view<games::player_tag>().front();
    }
    trade::ship_cargo& cargo() { return g.game->world().get<trade::ship_cargo>(player); }
    auto& vars() { return g.game->world().get<games::variables>(player).values; }
};

} // namespace

TEST(world_events, the_originals_pod_and_home_visit_are_todays_constants) {
    const games::hooks::pod_trip trip;
    EXPECT_TRUE(trip.replaces_ship);
    EXPECT_TRUE(trip.restocks);
    EXPECT_EQ(trip.days, 2000);
    EXPECT_EQ(trip.armour, 15);
    EXPECT_EQ(trip.armour, games::combat::ship_systems::new_ship_armour);
    // The originals' step answers the refit the program always made.
    homed_game game(false);
    games::hooks::home_refit_state arriving;
    arriving.fuel = 1, arriving.missiles = 1, arriving.pods = 9, arriving.armour = 2;
    arriving.since_home = 120;
    auto seen = games::common::campaign_view_adapter(*game.g.game);
    auto& rules = *ext::service_ref<games::hooks::world_events>(game.g.game->services());
    const auto done = rules.home_visit(seen, arriving);
    const auto today = games::common::home_refit(arriving, game.g.game->data().numbers);
    EXPECT_EQ(done.fuel, today.fuel);
    EXPECT_EQ(done.missiles, today.missiles);
    EXPECT_EQ(done.pods, today.pods);
    EXPECT_EQ(done.armour, today.armour);
    EXPECT_EQ(done.since_home, 0);
    EXPECT_EQ(rules.pod(seen), trip);
}

TEST(world_events, a_game_that_refuses_no_journey_is_not_asked_for_the_legs_of_one) {
    // The originals' rules (and a decorator that leaves it be) say they refuse none: the chart's
    // drive then never asks the travel rules for the legs only to count them.
    for (const bool own : {false, true}) {
        homed_game game(own);
        auto seen = games::common::campaign_view_adapter(*game.g.game);
        auto& rules = *ext::service_ref<games::hooks::world_events>(game.g.game->services());
        EXPECT_FALSE(rules.refuses_journeys()) << own;
        EXPECT_EQ(rules.refuse_journey(seen, entt::null, entt::null, 3), "");
        EXPECT_FALSE(rules.notes_journeys()) << own;
        EXPECT_EQ(rules.journey_note(seen, entt::null, entt::null, 3), "");
        // (A saved game loaded is told to the rules, which the originals' leave as it was.)
        const auto before = game.vars();
        rules.loaded(seen);
        EXPECT_EQ(game.vars(), before);
    }
}

TEST(world_events, a_visit_home_is_what_the_games_step_makes_of_the_ship) {
    homed_game plain(false);
    plain.cargo().fuel = 5;
    plain.vars()["time.since_home"] = 120;
    const int armour = plain.g.game->player_ship().armour();
    plain.g.game->visit_home();
    EXPECT_EQ(plain.cargo().fuel, 360); // (the game's tank)
    EXPECT_EQ(plain.g.game->player_ship().armour(), armour + 2);
    EXPECT_EQ(plain.vars()["time.since_home"], 0);

    homed_game own(true);
    own.cargo().fuel = 5;
    own.vars()["time.since_home"] = 120;
    const int own_armour = own.g.game->player_ship().armour();
    own.g.game->visit_home();
    EXPECT_EQ(own.cargo().fuel, 77);
    EXPECT_EQ(own.cargo().missiles, 3);
    EXPECT_EQ(own.g.game->mining_hold_of(own.player).pods, 2);
    EXPECT_EQ(own.g.game->player_ship().armour(), own_armour + 1);
}

TEST(world_events, the_pod_takes_the_ship_and_goods_and_days_the_games_step_gives) {
    // As the originals have it: a new ship, the starting goods, the days, armour fifteen.
    homed_game plain(false);
    plain.vars()["time.since_home"] = 120;
    plain.vars()["score.total"] = 10;
    ASSERT_TRUE(plain.g.game->bring_pod_home());
    EXPECT_EQ(plain.vars()["score.total"], 10 + 2000 - 120);
    EXPECT_EQ(plain.g.game->player_ship().armour(), 15);

    // A game whose step keeps the ship and the goods, takes no days, and has its own armour; its
    // ship_lost is told, as in the originals.
    homed_game own(true);
    own.vars()["time.since_home"] = 120;
    own.vars()["score.total"] = 10;
    ASSERT_TRUE(own.g.game->bring_pod_home());
    EXPECT_EQ(own.vars()["score.total"], 10 - 120);
    EXPECT_EQ(own.g.game->player_ship().armour(), 4);
    EXPECT_EQ(own.lost, 1);
}

TEST(own_rules, a_game_must_give_its_translators_places_and_declare_its_endings) {
    const auto dir = fresh_dir("starspeed_own_rules_descriptions_test");
    std::filesystem::create_directories(dir / "layouts");
    std::ofstream(dir / "game.toml") << "id = \"p\"\nname = \"P\"\napi = 1\nown_rules = true\n";
    const auto check = [&](bool own) {
        vfs::vfs files;
        auto source = vfs::directory_source::open(dir.string());
        EXPECT_TRUE(source);
        files.mount("pack", std::move(*source));
        games::hooks::game_data data;
        data.program.own_rules = own;
        return games::pack::read_pack_descriptions(files, data);
    };
    const auto said = [](const core::result<void>& r) {
        return r ? std::string() : r.error().message;
    };
    // No record: nothing is asked (the screen it lays out is withheld).
    EXPECT_TRUE(check(true));
    // The translator's places: both counts are the game's to give.
    std::ofstream(dir / "layouts" / "talk.json") << R"({"places": []})";
    EXPECT_NE(
        said(check(true)).find("layouts/talk.json: a game with its own rules must give 'choices'"),
        std::string::npos)
        << said(check(true));
    EXPECT_TRUE(check(false)) << "a game without the switch has the originals' panel";
    std::ofstream(dir / "layouts" / "talk.json") << R"({"choices": 5})";
    EXPECT_NE(said(check(true)).find("'buttons'"), std::string::npos) << said(check(true));
    std::ofstream(dir / "layouts" / "talk.json") << R"({"choices": 5, "buttons": 2})";
    EXPECT_TRUE(check(true));
    // The ending's outcomes: each declared as an object, with a name.
    std::ofstream(dir / "layouts" / "ending.json") << R"({"outcomes": [[[0], [0]]]})";
    EXPECT_NE(said(check(true)).find("layouts/ending.json: outcome 0"), std::string::npos)
        << said(check(true));
    EXPECT_TRUE(check(false));
    std::ofstream(dir / "layouts" / "ending.json")
        << R"({"outcomes": [{"name": "a", "passes": [[0], [0]]}, {"passes": [[0], [0]]}]})";
    EXPECT_NE(said(check(true)).find("outcome 1"), std::string::npos) << said(check(true));
    std::ofstream(dir / "layouts" / "ending.json")
        << R"({"outcomes": [{"name": "a", "passes": [[0], [0]]}]})";
    EXPECT_TRUE(check(true));
}

TEST(own_rules, a_game_with_own_rules_that_replaces_no_rule_of_a_journey_is_still_told_it_has_the_travel_rules) {
    // The four rules of a meeting (who is met, whether a fleet attacks, whether it answers a hail, how long a meeting
    // lasts) are the program's own, driven by the game's data: reaching them is no mistake in a game with its own rules.
    // The two that are the originals' numbers (what a leg burns and how a journey is cut) still stop it, and the
    // service is still listed as the originals' for as long as the game replaces none of them.
    throwing_stop stop;
    const auto services = common::default_rules({}, nullptr, nullptr, true);
    const auto listed = common::inherited_rules(*services);
    EXPECT_NE(std::find(listed.begin(), listed.end(), "travel_rules"), listed.end());
    auto& travel = *ext::service_ref<hooks::travel_rules>(*services);
    EXPECT_EQ(reached([&] { (void)travel.fuel_for(50, 3); }), "travel_rules");
    EXPECT_EQ(reached([&] { (void)travel.legs(100); }), "travel_rules");
    common::encounter_world world;
    world.table = nullptr;
    world.met = false;
    world.random = [] { return 0; };
    EXPECT_EQ(reached([&] { EXPECT_EQ(travel.roll_encounter(world).species, -1); }), "");
    const common::attack_rule never{.what = common::attack_rule::kind::never, .chance = {}};
    EXPECT_EQ(reached([&] {
                  EXPECT_FALSE(travel.attacks(1, 2, never, [](int, unsigned) { return 0; }, [] { return 0; }));
              }),
              "");
    EXPECT_EQ(reached([&] {
                  EXPECT_TRUE(travel.answers_hail(1, 2, false));
                  EXPECT_FALSE(travel.answers_hail(1, 2, true));
                  EXPECT_EQ(travel.meeting_seconds(1, 2, 7), 7);
              }),
              "");
    // Replacing the service with one that wraps it and calls on still reaches the rules a game must replace.
    struct fuel_asking final : hooks::travel_rules_forward {
        using travel_rules_forward::travel_rules_forward;
    };
    const auto wrapped = common::default_rules(
        [](ext::context& context) {
            context.decorate<hooks::travel_rules>([](std::unique_ptr<hooks::travel_rules> next) {
                return std::unique_ptr<hooks::travel_rules>(std::make_unique<fuel_asking>(std::move(next)));
            });
        },
        nullptr, nullptr, true);
    auto& through = *ext::service_ref<hooks::travel_rules>(*wrapped);
    EXPECT_EQ(reached([&] { (void)through.fuel_for(50, 3); }), "travel_rules");
    EXPECT_EQ(reached([&] { (void)through.meeting_seconds(1, 2, 7); }), "");
}
