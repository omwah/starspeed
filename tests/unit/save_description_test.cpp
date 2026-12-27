// A game's own saved game: what a game with a description of its own (items, systems, ship) saves
// is written by names and ids, says what it was made for, and is refused, naming what differs, by
// a game that is not that; the original games' saved games stay as they were.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/save_description.h"
#include "games/common/campaign/subsystem_services.h"
#include "games/common/hooks/game_data.h"
#include "games/common/survey/survey.h"
#include "games/common/trade/trade_components.h"
#include "games/common/world/system_layout.h"
#include "games/common/world/world_save.h"
#include "games/wide/pack/pack_game.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using nlohmann::json;
namespace common = games::common;

const char* const items_text = R"({"items": [
  {"id": "coil", "family": "parts", "kind": "fitted"},
  {"id": "bell", "family": "parts", "kind": "fitted"},
  {"id": "lens", "family": "parts", "kind": "fitted"},
  {"id": "fuel", "family": "parts", "kind": "tank"},
  {"id": "ice", "family": "goods", "kind": "carried"}]})";

const char* const ship_text = R"({
  "bays": [
    {"name": "drive", "sockets": [{"takes": ["coil", "bell"], "repeat": 2}]},
    {"name": "lance", "sockets": [{"takes": ["lens"]}]}
  ],
  "new_ship": {"fitted": {"drive": ["coil", "bell"], "lance": ["lens"]}, "spares": {"coil": 2}, "plating": 1}
})";

/// The own-systems text of the layout tests: three places and two kinds.
const char* const systems_text =
    R"({"places": 3, "kinds": [{"name": "ice", "yields": "ice"}, {"name": "dust"}],
        "fields": {"drowned": {"min": 0, "max": 1}}})";

/// A game's data: items, then a ship, as a pack's files give them.
games::hooks::game_data data_with(const char* items, const char* ship = ship_text) {
    games::hooks::game_data data;
    const auto given = common::add_game_data(data, common::items_file, items);
    EXPECT_TRUE(given) << (given ? "" : given.error().message);
    if (ship) {
        const auto added = common::add_game_data(data, common::ship_file, ship);
        EXPECT_TRUE(added) << (added ? "" : added.error().message);
    }
    return data;
}

/// The fixture pack's game, started in a directory of its own (with the data it is then given).
struct started {
    vfs::vfs files;
    std::unique_ptr<games::common::campaign> game;
    std::filesystem::path dir;
    explicit started(const char* name) {
        auto source =
            vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
        EXPECT_TRUE(source);
        files.mount("pack", std::move(*source));
        dir = starspeed::test_files::temp_root() / name;
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        auto loaded = games::pack::load_pack(files, dir);
        EXPECT_TRUE(loaded) << (loaded ? "" : loaded.error().message);
        if (loaded)
            game = std::move(loaded->campaign);
    }
    /// The saved document of the game now.
    json saved(const char* file = "saved.json") {
        const auto result = game->save_to(dir / file);
        EXPECT_TRUE(result) << (result ? "" : result.error().message);
        std::ifstream in(dir / file);
        return json::parse(in);
    }
};

} // namespace

TEST(save_description, a_game_of_its_own_items_and_ship_describes_itself_and_saves_by_ids) {
    started g("starspeed_save_description_own");
    ASSERT_NE(g.game, nullptr);
    const auto data = data_with(items_text);
    g.game->use_game_data(data);
    auto* trade = dynamic_cast<common::trade_access*>(g.game->subsystem("trade"));
    ASSERT_NE(trade, nullptr);
    trade->prices().assign(2, games::trade::price_row(5)); // (the pack has no species: two rows)
    g.game->start_new_game(1);
    trade->prices()[0].sells[1] = 9;
    trade->prices()[0].buys[4] = 3;
    const auto doc = g.saved();
    // What it was made for, by ids and names.
    ASSERT_TRUE(doc.contains("description"));
    const auto& described = doc.at("description");
    EXPECT_EQ(described.at("items").at("coil").at("kind"), "fitted");
    EXPECT_EQ(described.at("items").at("ice").at("kind"), "carried");
    EXPECT_EQ(described.at("items").at("fuel").at("kind"), "tank");
    EXPECT_EQ(described.at("ship").at("bays").at("drive").size(), 2u);
    EXPECT_FALSE(described.contains("subsystems")); // (all eight are there)
    // The hold is counts by the ids of items, and a price row is prices by them.
    json cargo;
    for (const auto& entity : doc.at("entities"))
        if (entity.contains("ship_cargo"))
            cargo = entity.at("ship_cargo");
    ASSERT_TRUE(cargo.is_object());
    EXPECT_TRUE(cargo.at("components").is_object());
    EXPECT_TRUE(cargo.at("components").contains("lens"));
    EXPECT_FALSE(cargo.at("components").contains("ice")); // (carried: among the resources)
    EXPECT_TRUE(cargo.at("resources").contains("ice"));
    const auto& row = doc.at("prices").at("0");
    EXPECT_EQ(row.at("sells").at("bell"), 9);
    EXPECT_EQ(row.at("buys").at("ice"), 3);
    EXPECT_TRUE(row.at("sells").is_object());
}

TEST(save_description, a_game_reads_back_what_it_saved_by_ids) {
    started g("starspeed_save_description_round");
    ASSERT_NE(g.game, nullptr);
    const auto data = data_with(items_text);
    g.game->use_game_data(data);
    auto* trade = dynamic_cast<common::trade_access*>(g.game->subsystem("trade"));
    ASSERT_NE(trade, nullptr);
    trade->prices().assign(2, games::trade::price_row(5)); // (the pack has no species: two rows)
    g.game->start_new_game(1);
    trade->prices()[1].sells[2] = 17;
    const auto before = g.game->state_hash();
    const auto doc = g.saved();
    trade->prices()[1].sells[2] = 4; // (a change since)
    const auto loaded = g.game->load_from(g.dir / "saved.json");
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(trade->prices()[1].sells[2], 17);
    EXPECT_EQ(g.game->state_hash(), before);
    // A saved game that has the ids in another order is the same game.
    auto shuffled = doc;
    auto& comps = shuffled["entities"];
    for (auto& entity : comps)
        if (entity.contains("ship_cargo")) {
            json reordered = json::object();
            for (auto it = entity["ship_cargo"]["components"].rbegin();
                 it != entity["ship_cargo"]["components"].rend(); ++it)
                reordered[it.key()] = it.value();
            entity["ship_cargo"]["components"] = reordered;
        }
    std::ofstream(g.dir / "shuffled.json") << shuffled.dump();
    EXPECT_TRUE(g.game->load_from(g.dir / "shuffled.json"));
}

TEST(save_description, a_count_or_a_price_of_an_item_the_game_has_not_is_refused_naming_it) {
    started g("starspeed_save_description_unknown");
    ASSERT_NE(g.game, nullptr);
    const auto data = data_with(items_text);
    g.game->use_game_data(data);
    auto* trade = dynamic_cast<common::trade_access*>(g.game->subsystem("trade"));
    ASSERT_NE(trade, nullptr);
    trade->prices().assign(1, games::trade::price_row(5));
    g.game->start_new_game(1);
    trade->prices()[0].sells[0] = 2; // (a row that has changed is saved)
    const auto doc = g.saved();
    const auto hash_now = g.game->state_hash();
    const auto refused = [&](auto change) {
        auto bad = doc;
        change(bad);
        std::ofstream(g.dir / "bad.json") << bad.dump();
        const auto loaded = g.game->load_from(g.dir / "bad.json");
        return loaded ? std::string() : loaded.error().message;
    };
    const auto cargo = [](json& d) -> json& {
        for (auto& entity : d["entities"])
            if (entity.contains("ship_cargo"))
                return entity["ship_cargo"];
        throw std::runtime_error("no cargo");
    };
    EXPECT_NE(refused([&](json& d) { cargo(d)["components"]["gem"] = 1; }).find("gem"),
              std::string::npos);
    EXPECT_NE(refused([&](json& d) { cargo(d)["components"].erase("bell"); }).find("bell"),
              std::string::npos);
    EXPECT_NE(refused([&](json& d) { cargo(d)["resources"]["ice"] = "much"; }).find("ice"),
              std::string::npos);
    // (A count is a whole number from 0 up: it is not cut to fit.)
    EXPECT_NE(refused([&](json& d) { cargo(d)["resources"]["ice"] = -1; }).find("ice"),
              std::string::npos);
    EXPECT_NE(
        refused([&](json& d) { cargo(d)["components"]["coil"] = 4294967296ull; }).find("coil"),
        std::string::npos);
    EXPECT_NE(refused([&](json& d) { d["prices"]["0"]["sells"]["gem"] = 1; }).find("gem"),
              std::string::npos);
    EXPECT_NE(refused([&](json& d) { d["prices"]["0"]["buys"]["coil"] = 256; }).find("coil"),
              std::string::npos);
    EXPECT_NE(refused([&](json& d) { d["prices"]["0"]["buys"].erase("ice"); }).find("ice"),
              std::string::npos);
    // (A refused load changes nothing, even when the price row is read last.)
    trade->prices()[0].sells[0] = 3;
    const auto changed = g.game->state_hash();
    EXPECT_NE(refused([&](json& d) { d["prices"]["0"]["sells"]["gem"] = 1; }).find("gem"),
              std::string::npos);
    EXPECT_EQ(g.game->state_hash(), changed);
    EXPECT_EQ(trade->prices()[0].sells[0], 3);
    EXPECT_NE(changed, hash_now);
}

TEST(save_description, a_game_of_other_items_refuses_the_saved_game_and_says_what_differs) {
    started g("starspeed_save_description_other");
    ASSERT_NE(g.game, nullptr);
    const auto data = data_with(items_text);
    g.game->use_game_data(data);
    g.game->start_new_game(1);
    g.saved();
    // The same game with a gem more, a lens that is carried, and a bay missing.
    const auto more = data_with(R"({"items": [
      {"id": "coil", "family": "parts", "kind": "fitted"},
      {"id": "bell", "family": "parts", "kind": "fitted"},
      {"id": "lens", "family": "parts", "kind": "carried"},
      {"id": "fuel", "family": "parts", "kind": "tank"},
      {"id": "gem", "family": "goods", "kind": "carried"},
      {"id": "ice", "family": "goods", "kind": "carried"}]})",
                                nullptr);
    g.game->use_game_data(more);
    const auto loaded = g.game->load_from(g.dir / "saved.json");
    ASSERT_FALSE(loaded);
    const auto& why = loaded.error().message;
    EXPECT_NE(why.find("items"), std::string::npos) << why;
    EXPECT_NE(why.find("gem"), std::string::npos) << why;
    EXPECT_NE(why.find("lens"), std::string::npos) << why;
    EXPECT_NE(why.find("ship"), std::string::npos) << why;
}

TEST(save_description, the_originals_form_has_no_description_and_no_ids) {
    started g("starspeed_save_description_plain");
    ASSERT_NE(g.game, nullptr);
    g.game->start_new_game(1);
    const auto doc = g.saved();
    EXPECT_FALSE(doc.contains("description"));
    for (const auto& entity : doc.at("entities"))
        if (entity.contains("ship_cargo")) {
            EXPECT_TRUE(entity.at("ship_cargo").at("components").is_array());
            EXPECT_EQ(entity.at("ship_cargo").at("components").size(), 18u);
        }
    EXPECT_TRUE(g.game->load_from(g.dir / "saved.json"));
    // A saved game of a game with a description is not this game's.
    started other("starspeed_save_description_plain_other");
    ASSERT_NE(other.game, nullptr);
    const auto data = data_with(items_text);
    other.game->use_game_data(data);
    other.game->start_new_game(1);
    other.saved("theirs.json");
    std::filesystem::copy_file(other.dir / "theirs.json", g.dir / "theirs.json");
    const auto refused = g.game->load_from(g.dir / "theirs.json");
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("description"), std::string::npos)
        << refused.error().message;
    // And the other way: a saved game with none is refused by a game that has one.
    std::filesystem::copy_file(g.dir / "saved.json", other.dir / "ours.json");
    const auto the_other = other.game->load_from(other.dir / "ours.json");
    ASSERT_FALSE(the_other);
    EXPECT_NE(the_other.error().message.find("description"), std::string::npos);
}

TEST(save_description, differences_are_named_by_place_and_bounded) {
    const json game = {{"items", {{"a", {{"kind", "fitted"}}}, {"b", {{"kind", "carried"}}}}},
                       {"ship", {{"bays", {{"x", json::array({json::array({"a"})})}}}}}};
    EXPECT_TRUE(common::description_differences(game, game).empty());
    EXPECT_TRUE(common::description_differences(json::object(), json::object()).empty());
    auto saved = game;
    saved["items"].erase("b");
    saved["items"]["c"] = {{"kind", "tank"}};
    saved["items"]["a"]["kind"] = "carried";
    saved["ship"]["bays"]["x"][0] = json::array({"b"});
    const auto lines = common::description_differences(saved, game);
    ASSERT_EQ(lines.size(), 4u);
    const auto all = [&] {
        std::string text;
        for (const auto& l : lines)
            text += l + "\n";
        return text;
    }();
    EXPECT_NE(all.find("items: the game has 'b'"), std::string::npos) << all;
    EXPECT_NE(all.find("items: the saved game has 'c'"), std::string::npos) << all;
    EXPECT_NE(all.find("items.a.kind"), std::string::npos) << all;
    EXPECT_NE(all.find("ship.bays.x"), std::string::npos) << all;
    // A game with a description and a saved game without one, and the other way, are told apart.
    EXPECT_EQ(common::description_differences(json::object(), game).size(), 1u);
    EXPECT_EQ(common::description_differences(game, json::object()).size(), 1u);
    // Many differences are cut short.
    json wide = json::object(), none = json::object();
    for (int i = 0; i < 40; ++i)
        wide["k" + std::to_string(i)] = i;
    none["other"] = 1;
    EXPECT_LE(common::description_differences(none, wide).size(), common::most_difference_lines);
    // What a saved game says is shown short and without control characters.
    json untidy = {{"items", {{std::string("bad\nkey\x01") + std::string(200, 'x'), 1}}}};
    json plain = {{"items", json::object()}};
    for (const auto& line : common::description_differences(untidy, plain))
        for (const char c : line) {
            EXPECT_GE(static_cast<unsigned char>(c), 0x20) << line;
            EXPECT_LT(line.size(), 200u) << line;
        }
    json value_saved = {{"v", std::string(500, 'y')}}, value_game = {{"v", "z"}};
    const auto cut = common::description_differences(value_saved, value_game);
    ASSERT_EQ(cut.size(), 1u);
    EXPECT_LT(cut[0].size(), 200u);
}

TEST(save_description, a_game_has_a_description_of_its_own_only_when_it_gave_one) {
    games::hooks::game_data plain;
    EXPECT_FALSE(common::has_own_description(plain, 8));
    EXPECT_TRUE(common::has_own_description(plain, 7)); // (a subsystem left out)
    EXPECT_TRUE(common::describe_game(plain, {}).contains("subsystems"));
    const auto items_only = data_with(items_text, nullptr);
    EXPECT_TRUE(common::has_own_description(items_only, 8));
    const auto described = common::describe_game(items_only, {});
    EXPECT_TRUE(described.contains("items"));
    EXPECT_FALSE(described.contains("ship"));
    EXPECT_FALSE(described.contains("systems"));
    games::hooks::game_data with_systems;
    ASSERT_TRUE(common::add_game_data(with_systems, common::systems_file, systems_text));
    const auto sys = common::describe_game(with_systems, {});
    EXPECT_EQ(sys.at("systems").at("places"), 3);
    EXPECT_TRUE(sys.at("systems").at("kinds").contains("dust"));
    EXPECT_EQ(sys.at("systems").at("fields").at("drowned").at("max"), 1);
}

TEST(save_description, systems_of_a_described_layout_keep_no_unnamed_bytes) {
    games::system_layout own;
    std::string why;
    ASSERT_TRUE(games::read_system_layout(systems_text, own, why)) << why;
    const auto serializers =
        games::world_serializers([&]() -> const games::system_layout& { return own; });
    entt::registry world;
    const auto made = world.create();
    world.emplace<games::star_system_info>(made, games::star_system_info{"A", {}, 1, 2, 3});
    world.emplace<games::system_deposits>(
        made, games::system_deposits{{0, 0x11, 0xFF}}); // (ice, mined dust, none)
    world.emplace<games::system_state>(made);
    const auto doc = save::write_save(world, serializers, {});
    const auto& entity = doc.at("entities").at(0);
    EXPECT_FALSE(entity.at("star_system_info").contains("trailer"));
    EXPECT_FALSE(entity.at("star_system_info").contains("header_fields"));
    EXPECT_TRUE(entity.at("system_state").is_object());
    const auto& deposits = entity.at("system_deposits");
    ASSERT_EQ(deposits.size(), 3u);
    EXPECT_EQ(deposits[0], (json{{"kind", "ice"}, {"mined", false}}));
    EXPECT_EQ(deposits[1], (json{{"kind", "dust"}, {"mined", true}}));
    EXPECT_TRUE(deposits[2].is_null());
    // It reads back as it was, and a kind the game has not is refused naming it.
    entt::registry again;
    ASSERT_TRUE(save::read_save(doc, serializers, again));
    const auto system = games::systems_in_file_order(again);
    (void)system;
    auto bad = doc;
    bad["entities"][0]["system_deposits"][0]["kind"] = "gold";
    entt::registry broken;
    const auto refused = save::read_save(bad, serializers, broken);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("gold"), std::string::npos);
    // A deposit of a kind the game does not declare cannot be written by name: it is refused.
    world.get<games::system_deposits>(made).slots = {0x05};
    try {
        (void)save::write_save(world, serializers, {});
        ADD_FAILURE() << "a deposit of an undeclared kind was written";
    } catch (const std::exception& e) {
        EXPECT_NE(std::string(e.what()).find("kind 5"), std::string::npos) << e.what();
    }
    world.get<games::system_deposits>(made).slots = {0, 0x11, 0xFF};
    // The originals' layout still writes its bytes, as before.
    const games::system_layout original = games::system_layout::original();
    const auto original_serializers =
        games::world_serializers([&]() -> const games::system_layout& { return original; });
    world.get<games::system_deposits>(made).slots.assign(11, 0xFF);
    const auto theirs = save::write_save(world, original_serializers, {});
    EXPECT_TRUE(theirs.at("entities").at(0).at("star_system_info").contains("trailer"));
    EXPECT_TRUE(theirs.at("entities").at(0).at("system_deposits").at(0).is_number());
}

TEST(save_description, the_mining_stock_of_a_described_game_is_by_the_names_of_its_kinds) {
    save::component_serializers mining;
    const std::vector<std::string> names = {"ice", "dust"};
    games::survey::add_mining_serializer(
        mining, [&] { return names.size(); }, [&] { return names; });
    entt::registry ship;
    ship.emplace<games::survey::mining_hold>(ship.create(), games::survey::mining_hold{2, {5, 6}});
    const auto doc = save::write_save(ship, mining, {});
    EXPECT_EQ(doc.at("entities").at(0).at("mining_hold").at("stock"),
              (json{{"ice", 5}, {"dust", 6}}));
    entt::registry back;
    ASSERT_TRUE(save::read_save(doc, mining, back));
    EXPECT_EQ(back.view<games::survey::mining_hold>().size(), 1u);
    for (auto [e, hold] : back.view<games::survey::mining_hold>().each())
        EXPECT_EQ(hold.stock, (std::vector<int>{5, 6}));
    for (const char* bad : {R"({"ice": 1})", R"({"ice": 1, "dust": 2, "gold": 3})",
                            R"({"ice": -1, "dust": 2})", R"({"ice": 1, "dust": 3000000000})"}) {
        auto changed = doc;
        changed["entities"][0]["mining_hold"]["stock"] = json::parse(bad);
        entt::registry broken;
        EXPECT_FALSE(save::read_save(changed, mining, broken)) << bad;
    }
}

TEST(save_description, price_rows_by_id_round_trip_and_refuse_what_does_not_fit) {
    const auto items =
        games::trade::item_table::make({{"a", "f", "", games::trade::item_kind::fitted, false},
                                        {"b", "f", "", games::trade::item_kind::carried, false}});
    ASSERT_TRUE(items);
    games::trade::price_row row(std::vector<std::uint8_t>{4, 5}, std::vector<std::uint8_t>{0, 7});
    const auto saved = common::price_row_by_id(row, *items);
    EXPECT_EQ(saved.at("sells").at("b"), 5);
    const auto read = common::price_row_from_ids(saved, *items);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->sells, row.sells);
    EXPECT_EQ(read->buys, row.buys);
    EXPECT_FALSE(common::price_row_from_ids(json::array(), *items));
    auto no_side = saved;
    no_side.erase("buys");
    EXPECT_FALSE(common::price_row_from_ids(no_side, *items));
    auto negative = saved;
    negative["sells"]["a"] = -1;
    EXPECT_FALSE(common::price_row_from_ids(negative, *items));
}
