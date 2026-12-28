// A game's list of items: the original games' list is the program's old constants, field for field;
// a list of another length sizes the price rows, the holdings and the deals; and the file that
// gives it is read strictly.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/trade/item_table.h"
#include "games/common/trade/trade.h"
#include "games/common/trade/trade_components.h"
#include "games/wide/pack/pack_game.h"
#include "save/save.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cstdint>
#include <entt/entt.hpp>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
namespace trade = games::trade;

/// A game's list of nine items: three fitted parts (the third the currency), a tank's contents in
/// the middle, and two carried goods, with an unfitted spare at the end.
const char* const nine_items = R"({"items": [
  {"id": "hull", "family": "parts", "kind": "fitted", "name": "Hull plate"},
  {"id": "drive", "family": "parts", "kind": "fitted"},
  {"id": "coin", "family": "parts", "kind": "fitted", "currency": true},
  {"id": "fuel", "family": "parts", "kind": "tank"},
  {"id": "ore", "family": "goods", "kind": "carried"},
  {"id": "water", "family": "goods", "kind": "carried"},
  {"id": "spare", "family": "parts", "kind": "fitted"},
  {"id": "gas", "family": "goods", "kind": "carried"},
  {"id": "ice", "family": "goods", "kind": "carried"}]})";

trade::item_table nine() {
    games::hooks::game_data data;
    const auto added = games::common::add_game_data(data, games::common::items_file, nine_items);
    EXPECT_TRUE(added) << (added ? "" : added.error().message);
    return *data.items;
}

std::shared_ptr<const trade::item_table> nine_shared() {
    return std::make_shared<const trade::item_table>(nine());
}

std::filesystem::path fresh_dir(const char* name) {
    const auto dir = starspeed::test_files::temp_root() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

} // namespace

TEST(item_table, the_originals_list_is_the_programs_old_constants_field_for_field) {
    const auto& t = *trade::item_table::original();
    ASSERT_EQ(t.size(), static_cast<std::size_t>(trade::item_count));
    EXPECT_EQ(t.fitted_count(), static_cast<std::size_t>(trade::component_count));
    EXPECT_EQ(t.carried_count(), static_cast<std::size_t>(trade::resource_count));
    EXPECT_EQ(t.tank_item(), trade::fuel_item);
    EXPECT_EQ(t.currency_item(), trade::currency_item);
    for (int i = 0; i < trade::item_count; ++i) {
        // The kind and the table of every item, and its place among its own kind.
        const bool component = i < trade::component_count, fuel = i == trade::fuel_item,
                   resource = i >= trade::first_resource;
        EXPECT_EQ(t.at(i).kind, component ? trade::item_kind::fitted
                                : fuel    ? trade::item_kind::tank
                                          : trade::item_kind::carried)
            << i;
        EXPECT_EQ(t.category_of(i), trade::category_of(i)) << i;
        EXPECT_EQ(t.slot_of(i), fuel ? -1 : resource ? i - trade::first_resource : i) << i;
        EXPECT_EQ(t.at(i).currency, i == trade::currency_item) << i;
        EXPECT_EQ(t.at(i).family, resource ? "resources" : "components") << i;
    }
    EXPECT_EQ(t.families(), (std::vector<std::string>{"components", "resources"}));
    // The tables of a deal: the components and the fuel, and the resources.
    EXPECT_EQ(t.on_table(trade::category::components).size(), 19u);
    EXPECT_EQ(t.on_table(trade::category::resources), (std::vector<int>{19, 20, 21, 22}));
    EXPECT_EQ(t.valid(23), false);
    EXPECT_EQ(t.valid(-1), false);
}

TEST(item_table, a_game_that_gives_none_has_the_originals_and_so_do_the_default_rows_and_holdings) {
    const games::hooks::game_data data;
    EXPECT_EQ(*data.items, *trade::item_table::original());
    EXPECT_FALSE(data.gave_items);
    const trade::price_row row;
    EXPECT_EQ(row.sells.size(), 23u);
    EXPECT_EQ(row.buys.size(), 23u);
    const trade::holdings held;
    EXPECT_EQ(held.components.size(), 18u);
    EXPECT_EQ(held.resources.size(), 4u);
    // (The shipped modules of the originals give no file either.)
    for (const auto module : {"starspeed.lightspeed", "starspeed.hyperspeed"}) {
        const auto shipped = games::common::shipped_game_data(module);
        ASSERT_TRUE(shipped) << module;
        EXPECT_EQ(*shipped->items, *trade::item_table::original()) << module;
    }
}

TEST(item_table, a_list_is_refused_for_what_makes_it_no_list) {
    const auto make = [](std::vector<trade::item> items) {
        return trade::item_table::make(std::move(items));
    };
    EXPECT_FALSE(make({}));
    EXPECT_FALSE(make({{"A", "f", "", trade::item_kind::fitted, false}})); // an id is lower case
    EXPECT_FALSE(make({{"a", "", "", trade::item_kind::fitted, false}}));  // a family is needed
    EXPECT_FALSE(make({{"a", "f", "", trade::item_kind::fitted, false},
                       {"a", "f", "", trade::item_kind::fitted, false}})); // the same id twice
    EXPECT_FALSE(make({{"a", "f", "", trade::item_kind::tank, false},
                       {"b", "f", "", trade::item_kind::tank, false}})); // two tanks
    EXPECT_FALSE(make({{"a", "f", "", trade::item_kind::fitted, true},
                       {"b", "f", "", trade::item_kind::carried, true}})); // two currencies
    EXPECT_FALSE(make({{"a", "f", "", trade::item_kind::tank, true}}));    // fuel is not money
    std::vector<trade::item> many;
    for (std::size_t i = 0; i <= trade::item_table::largest; ++i)
        many.push_back({"i" + std::to_string(i), "f", "", trade::item_kind::fitted, false});
    EXPECT_FALSE(make(many));
    many.pop_back();
    EXPECT_TRUE(make(many)); // (the most there may be)
}

TEST(item_table, a_game_with_nine_items_is_read_and_the_places_follow_its_list) {
    const auto t = nine();
    EXPECT_EQ(t.size(), 9u);
    EXPECT_EQ(t.fitted_count(), 4u);
    EXPECT_EQ(t.carried_count(), 4u);
    EXPECT_EQ(t.tank_item(), 3);
    EXPECT_EQ(t.currency_item(), 2);
    EXPECT_EQ(t.find("water"), 5);
    EXPECT_EQ(t.find("nothing"), -1);
    EXPECT_EQ(t.slot_of(6), 3); // the fourth fitted item
    EXPECT_EQ(t.slot_of(7), 2); // the third carried item
    EXPECT_EQ(t.slot_of(3), -1);
    EXPECT_EQ(t.at(0).name, "Hull plate");
    EXPECT_EQ(t.families(), (std::vector<std::string>{"parts", "goods"}));
    EXPECT_EQ(t.in_family("goods"), (std::vector<int>{4, 5, 7, 8}));
    EXPECT_EQ(t.on_table(trade::category::components), (std::vector<int>{0, 1, 2, 3, 6}));
}

TEST(item_table, the_file_is_read_strictly_naming_the_place_and_changing_nothing) {
    games::hooks::game_data data;
    const std::vector<std::pair<std::string, std::string>> bad{
        {R"({"item": []})", "item"},                                            // an unknown key
        {R"({"items": []})", "items"},                                          // none
        {R"({"items": {}})", "items"},                                          // not a list
        {R"({"items": [{"id": "a", "family": "f"}]})", "kind"},                 // no kind
        {R"({"items": [{"id": "a", "family": "f", "kind": "worn"}]})", "kind"}, // no such kind
        {R"({"items": [{"id": "a", "family": "f", "kind": "fitted", "colour": 1}]})", "colour"},
        {R"({"items": [{"id": 1, "family": "f", "kind": "fitted"}]})", "id"},     // a number
        {R"({"items": [{"id": "A b", "family": "f", "kind": "fitted"}]})", "id"}, // not plain
        {R"({"items": [{"id": "a", "family": "f", "kind": "fitted", "name": 3}]})", "name"},
        {R"({"items": [{"id": "a", "family": "f", "kind": "fitted", "currency": 1}]})", "currency"},
        {R"({"items": [{"id": "a", "family": "f", "kind": "fitted"}, {"id": "a", "family": "f", "kind": "fitted"}]})",
         "the id is"},
        {R"({"items": [{"id": "a", "family": "f", "kind": "tank"}, {"id": "b", "family": "f", "kind": "tank"}]})",
         "only one"},
        {"[]", "object"},
    };
    for (const auto& [text, place] : bad) {
        const auto refused = games::common::add_game_data(data, games::common::items_file, text);
        ASSERT_FALSE(refused) << text;
        EXPECT_NE(refused.error().message.find("rules/items.json"), std::string::npos)
            << refused.error().message;
        EXPECT_NE(refused.error().message.find(place), std::string::npos)
            << text << ": " << refused.error().message;
        EXPECT_FALSE(data.gave_items) << text;
    }
    EXPECT_EQ(*data.items, *trade::item_table::original());
    // (A file of more items than there may be.)
    std::string many = R"({"items": [)";
    for (std::size_t i = 0; i <= trade::item_table::largest; ++i)
        many += std::string(i ? "," : "") + R"({"id": "i)" + std::to_string(i) +
                R"(", "family": "f", "kind": "fitted"})";
    EXPECT_FALSE(games::common::add_game_data(data, games::common::items_file, many + "]}"));
    // A mod cannot change them.
    const auto mod = games::common::add_mod_data(data, games::common::items_file, nine_items);
    ASSERT_FALSE(mod);
    EXPECT_NE(mod.error().message.find("items"), std::string::npos);
}

TEST(item_table, a_former_id_is_read_and_may_name_no_other_item) {
    const auto read = [](const std::string& list) {
        games::hooks::game_data data;
        const auto added = games::common::add_game_data(data, games::common::items_file,
                                                        R"({"items": [)" + list + "]}");
        return added ? data.items->at(0).formerly : std::vector<std::string>{"refused"};
    };
    const std::string a = R"({"id": "a", "family": "f", "kind": "fitted")";
    const std::string b = R"({"id": "b", "family": "f", "kind": "fitted")";
    EXPECT_TRUE(read(a + "}").empty());
    EXPECT_EQ(read(a + R"(, "formerly": ["old"]})"), std::vector<std::string>{"old"});
    for (const auto& bad :
         {a + R"(, "formerly": "old"})", a + R"(, "formerly": [""]})", a + R"(, "formerly": [1]})",
          a + R"(, "formerly": ["a"]})", a + R"(, "formerly": ["b"]},)" + b + "}",
          a + R"(, "formerly": ["old"]},)" + b + R"(, "formerly": ["old"]})",
          a + R"(, "formerly": ["v", "w", "x", "y", "z"]})"})
        EXPECT_EQ(read(bad), std::vector<std::string>{"refused"}) << bad;
}

TEST(item_table, the_schema_names_the_keys_the_reader_has) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/docs/modding/schemas/items.schema.json");
    ASSERT_TRUE(in);
    const auto schema = nlohmann::json::parse(in);
    EXPECT_FALSE(schema.at("additionalProperties").get<bool>());
    const auto& one = schema.at("properties").at("items").at("items");
    EXPECT_FALSE(one.at("additionalProperties").get<bool>());
    std::vector<std::string> keys;
    for (const auto& [key, rule] : one.at("properties").items())
        keys.push_back(key);
    std::sort(keys.begin(), keys.end());
    EXPECT_EQ(keys, (std::vector<std::string>{"added_later", "currency", "family", "formerly", "id",
                                              "kind", "name",
                                              "outline"}));
    EXPECT_EQ(schema.at("properties").at("items").at("maxItems").get<std::size_t>(),
              trade::item_table::largest);
    // Every kind the schema lists is read, and no other.
    for (const auto& kind : one.at("properties").at("kind").at("enum")) {
        games::hooks::game_data data;
        EXPECT_TRUE(games::common::add_game_data(
            data, games::common::items_file,
            R"({"items": [{"id": "a", "family": "f", "kind": )" + kind.dump() + "}]}"))
            << kind;
    }
    EXPECT_EQ(one.at("properties").at("kind").at("enum").size(), 3u);
}

TEST(item_holdings, are_counted_by_the_games_list_not_by_the_originals_numbers) {
    trade::holdings held(nine_shared());
    EXPECT_EQ(held.components.size(), 4u);
    EXPECT_EQ(held.resources.size(), 4u);
    held.add(6, 5); // the fourth fitted item
    held.add(7, 2); // the third carried item
    held.add(3, 9); // the tank's contents: not held
    held.add(9, 1); // no item
    EXPECT_EQ(held.count(6), 5);
    EXPECT_EQ(held.count(7), 2);
    EXPECT_EQ(held.count(3), 0);
    EXPECT_EQ(held.count(9), 0);
    EXPECT_EQ(held.components, (std::vector<std::int32_t>{0, 0, 0, 5}));
    EXPECT_EQ(held.resources, (std::vector<std::int32_t>{0, 0, 2, 0}));
    // (And the ship's cargo of the originals is as it was.)
    EXPECT_EQ(trade::ship_cargo{}.goods.count(trade::currency_item), 0);
}

TEST(item_price_rows, are_one_price_long_for_each_item_and_are_read_by_list_or_by_id) {
    const auto t = nine();
    std::vector<std::uint8_t> bytes(18, 0);
    bytes[1] = 4;     // sells the item 1
    bytes[9 + 5] = 6; // buys the item 5
    const auto row = trade::price_row::from_bytes(bytes, t);
    ASSERT_TRUE(row);
    EXPECT_EQ(row->sells[1], 4);
    EXPECT_EQ(row->buys[5], 6);
    EXPECT_EQ(row->sells.size(), 9u);
    EXPECT_FALSE(
        trade::price_row::from_bytes(std::vector<std::uint8_t>(46), t)); // the originals' length
    EXPECT_FALSE(trade::price_row::from_bytes(bytes));                   // (and the other way)

    games::hooks::game_data data;
    ASSERT_TRUE(games::common::add_game_data(data, games::common::items_file, nine_items));
    ASSERT_TRUE(games::common::add_game_data(
        data, games::common::prices_file,
        R"({"species": {"a": {"sells": {"hull": 3, "fuel": 1}, "buys": {"coin": 1, "ice": 2}},
                        "b": {"sells": [1,2,3,4,5,6,7,8,9], "buys": [0,0,0,0,0,0,0,0,9]}}})"));
    const auto& a = data.prices.at("a");
    EXPECT_EQ(a.sells, (std::vector<std::uint8_t>{3, 0, 0, 1, 0, 0, 0, 0, 0}));
    EXPECT_EQ(a.buys, (std::vector<std::uint8_t>{0, 0, 1, 0, 0, 0, 0, 0, 2}));
    EXPECT_EQ(data.prices.at("b").sells[8], 9);
    // A list of the wrong length, a name that is no item's and a price that is too high are
    // refused.
    for (const char* text : {
             R"({"species": {"a": {"sells": [1,2,3], "buys": [0,0,0,0,0,0,0,0,0]}}})",
             R"({"species": {"a": {"sells": {"nothing": 1}, "buys": {}}}})",
             R"({"species": {"a": {"sells": {"hull": 128}, "buys": {}}}})",
         })
        EXPECT_FALSE(games::common::add_game_data(data, games::common::prices_file, text)) << text;
    // The items come before any prices: a list given later would make the rows the wrong length.
    EXPECT_FALSE(games::common::add_game_data(data, games::common::items_file, nine_items));
    games::hooks::game_data originals;
    EXPECT_FALSE(
        games::common::add_game_data(originals, games::common::prices_file,
                                     R"({"species": {"a": {"sells": [1], "buys": [1]}}})"));
}

TEST(item_trade, a_deal_follows_the_games_list_with_its_tank_and_its_currency_where_it_puts_them) {
    const auto items = nine_shared();
    trade::holdings held(items);
    held.add(0, 3);  // hull plates
    held.add(2, 10); // the currency
    held.add(4, 2);  // ore
    trade::price_row row(items->size());
    row.sells[1] = 4; // sells a drive
    row.sells[3] = 1; // sells fuel
    row.sells[5] = 2; // sells water
    row.buys[0] = 2;  // buys hull plates
    row.buys[2] = 1;  // and the currency
    row.buys[4] = 1;  // and ore
    trade::rule_numbers numbers;
    numbers.tank = 120;
    trade::session s(row, held, 20, numbers);
    // Each item is on the table of its kind.
    EXPECT_EQ(s.offer(0), trade::status::ok);
    EXPECT_EQ(s.offer(4), trade::status::ok);
    EXPECT_EQ(s.offered(trade::category::components), (std::vector<int>{0}));
    EXPECT_EQ(s.offered(trade::category::resources), (std::vector<int>{4}));
    EXPECT_EQ(s.offer(3), trade::status::invalid_item); // the tank's contents cannot be offered
    EXPECT_EQ(s.offer(9), trade::status::invalid_item);
    EXPECT_EQ(s.offer(1), trade::status::not_traded);
    EXPECT_EQ(s.offer(5), trade::status::not_traded);
    EXPECT_EQ(s.available(0), 2);
    EXPECT_EQ(s.available(3), 0);
    // A request for the fuel (the tank's item, item 3) fills the tank to the game's number.
    EXPECT_TRUE(s.species_sells(3));
    EXPECT_EQ(s.request(3), trade::status::ok);
    EXPECT_FALSE(s.species_sells(3)); // (already on the table)
    EXPECT_EQ(s.request(3), trade::status::fuel_unavailable);
    EXPECT_EQ(s.request(1), trade::status::ok);
    EXPECT_EQ(s.request(5), trade::status::ok);
    EXPECT_EQ(s.requested(trade::category::components), (std::vector<int>{3, 1}));
    EXPECT_EQ(s.requested(trade::category::resources), (std::vector<int>{5}));
    EXPECT_EQ(s.offered_value(trade::category::components), 2);
    EXPECT_EQ(s.requested_value(trade::category::components), 5);
    EXPECT_FALSE(s.acceptable(trade::category::components));
    EXPECT_EQ(s.offer(2), trade::status::ok);
    EXPECT_EQ(s.offer(2), trade::status::ok);
    EXPECT_EQ(s.offer(2), trade::status::ok);
    EXPECT_TRUE(s.acceptable(trade::category::components));
    const auto deal = s.accept(trade::category::components);
    ASSERT_TRUE(deal.accepted);
    EXPECT_TRUE(deal.refilled_fuel);
    EXPECT_EQ(s.fuel_level(), 120);
    EXPECT_EQ(s.committed().count(1), 1); // the drive
    EXPECT_EQ(s.committed().count(0), 2); // a hull plate given
    EXPECT_EQ(s.committed().count(2), 7); // the currency given
    EXPECT_EQ(s.committed().count(4), 2); // the other table is untouched
    EXPECT_EQ(s.offered(trade::category::resources), (std::vector<int>{4}));
    // A row of another length than the list is read as not trading what it has no place for.
    trade::session short_row(trade::price_row(2), held, 0);
    EXPECT_EQ(short_row.prices().sells.size(), 9u);
    EXPECT_EQ(short_row.request(1), trade::status::not_traded);
}

TEST(item_trade, a_game_without_a_tank_item_has_no_fuel_to_ask_for) {
    std::vector<trade::item> list{{"a", "f", "", trade::item_kind::fitted, true},
                                  {"b", "f", "", trade::item_kind::fitted, false}};
    auto made = trade::item_table::make(list);
    ASSERT_TRUE(made);
    const auto items = std::make_shared<const trade::item_table>(*made);
    trade::holdings held(items);
    held.add(0, 1);
    trade::price_row row(2);
    row.buys[0] = 1;
    row.sells[1] = 1;
    trade::session s(row, held, 0);
    EXPECT_EQ(items->tank_item(), -1);
    EXPECT_EQ(s.offer(0), trade::status::ok);
    EXPECT_EQ(s.request(1), trade::status::ok);
    EXPECT_FALSE(s.species_sells(-1));
    const auto deal = s.accept(trade::category::components);
    EXPECT_TRUE(deal.accepted);
    EXPECT_FALSE(deal.refilled_fuel);
    EXPECT_EQ(s.committed().count(0), 0);
    EXPECT_EQ(s.committed().count(1), 1);
}

TEST(item_trade, a_pack_with_its_own_rules_must_give_its_list_of_items) {
    const auto dir = fresh_dir("starspeed_own_items_test");
    std::filesystem::create_directories(dir / "rules");
    std::ofstream(dir / "game.toml") << "id = \"p\"\nname = \"P\"\napi = 1\nown_rules = true\n";
    std::ofstream(dir / "rules" / "numbers.json")
        << R"({"tank": 360, "craft_store": 6, "component_places": 6, "resource_places": 4, "starting_pods": 0})";
    const auto read = [&](bool own) {
        vfs::vfs files;
        auto source = vfs::directory_source::open(dir.string());
        EXPECT_TRUE(source);
        files.mount("pack", std::move(*source));
        games::hooks::game_data data;
        data.program.own_rules = own;
        auto read = games::pack::read_pack_numbers(files, data);
        return std::pair{std::move(read), std::move(data)};
    };
    // Numbers but no list: refused, naming the file.
    const auto [refused, nothing] = read(true);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("rules/items.json"), std::string::npos)
        << refused.error().message;
    // A game without the switch has the originals' list.
    const auto [fine, originals] = read(false);
    EXPECT_TRUE(fine);
    EXPECT_FALSE(originals.gave_items);
    // With the list: read, and the game has it.
    std::ofstream(dir / "rules" / "items.json") << nine_items;
    const auto [given, own] = read(true);
    ASSERT_TRUE(given) << given.error().message;
    EXPECT_TRUE(own.gave_items);
    EXPECT_EQ(own.items->size(), 9u);
    // A list that is wrong is refused with the file named.
    std::ofstream(dir / "rules" / "items.json") << R"({"items": [{"id": "a"}]})";
    const auto [wrong, unread] = read(true);
    ASSERT_FALSE(wrong);
    EXPECT_NE(wrong.error().message.find("rules/items.json"), std::string::npos);
}

TEST(item_trade, the_ships_cargo_is_saved_and_loaded_by_the_games_list_and_refused_by_another) {
    const auto items = nine_shared();
    save::component_serializers serializers;
    trade::add_cargo_serializer(serializers, [items] { return items; });
    entt::registry world;
    const auto ship = world.create();
    trade::ship_cargo cargo{trade::holdings(items), 77, 3};
    cargo.goods.components = {4, 5, 6, 7};
    cargo.goods.resources = {8, 9, 10, 11};
    world.emplace<trade::ship_cargo>(ship, cargo);
    const auto doc = save::write_save(world, serializers, {});

    entt::registry again;
    ASSERT_TRUE(save::read_save(doc, serializers, again));
    const auto& back = again.get<trade::ship_cargo>(again.view<trade::ship_cargo>().front());
    EXPECT_EQ(back.goods.components, cargo.goods.components);
    EXPECT_EQ(back.goods.resources, cargo.goods.resources);
    EXPECT_EQ(back.goods.items(), *items);
    EXPECT_EQ(back.fuel, 77);

    // The originals' list does not fit this save: it is refused, not tied to the wrong list.
    save::component_serializers originals;
    trade::add_cargo_serializer(originals);
    entt::registry refused;
    EXPECT_FALSE(save::read_save(doc, originals, refused));
}
