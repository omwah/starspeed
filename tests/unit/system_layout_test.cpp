// The description of a game's star systems (the places a system has for deposits, the kinds of
// deposit and what each yields, the fields a system keeps): the original games' equals the
// constants it replaces, a game's own file is read as the schema says, and a game with other counts
// reads its clusters, keeps its deposits as a list, mines them and saves them.
#include "dos16/formats/cluster.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/travel.h"
#include "games/common/hooks/game_data.h"
#include "games/common/json_whole.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/survey/survey.h"
#include "games/common/trade/trade.h"
#include "games/common/world/components.h"
#include "games/common/world/system_layout.h"
#include "games/common/world/world_save.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/pack_game.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace starspeed;
using games::system_layout;
namespace common = games::common;

/// A game's own systems: three places, two kinds (the first yields an item) and two fields.
const char* const own_systems =
    R"({"places": 3, "kinds": [{"name": "ice", "yields": "ballast_ice"}, {"name": "dust"}],
        "fields": {"drowns_on": {"min": 0, "max": 60}, "drowned": {"min": 0, "max": 1}}})";

std::filesystem::path fresh_dir(const char* name) {
    const auto dir = starspeed::test_files::temp_root() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "clusters");
    std::filesystem::create_directories(dir / "rules");
    std::ofstream(dir / "game.toml") << "id = \"p\"\nname = \"P\"\napi = 1\n";
    return dir;
}

/// The layout the text gives (the test fails if it is refused).
system_layout layout_of(std::string_view text = own_systems) {
    system_layout out;
    std::string why;
    EXPECT_TRUE(games::read_system_layout(text, out, why)) << why;
    return out;
}

/// A pack at `dir` mounted, and what its cluster 1 reads as.
struct pack_at {
    vfs::vfs files;
    explicit pack_at(const std::filesystem::path& dir) {
        auto source = vfs::directory_source::open(dir.string());
        EXPECT_TRUE(source);
        files.mount("pack", std::move(*source));
    }
    core::result<starspeed::content::cluster> cluster() {
        auto content = games::pack::open_pack_content(files);
        auto read = content->cluster(1);
        EXPECT_TRUE(read.has_value());
        return *read;
    }
};

} // namespace

TEST(system_layout, the_original_games_is_the_constants_it_replaces_field_for_field) {
    const auto& original = system_layout::original();
    EXPECT_FALSE(original.declared);
    EXPECT_EQ(original.places, 11u);
    EXPECT_EQ(original.places, starspeed::content::star_system{}.deposits.size());
    EXPECT_EQ(original.places, games::system_deposits{}.slots.size());
    EXPECT_EQ(original.kinds.size(), static_cast<std::size_t>(games::survey::deposit_type_count));
    EXPECT_EQ(original.kinds.size(), games::survey::mining_hold{}.stock.size());
    EXPECT_TRUE(original.fields.empty());
    // The first four kinds yield the hold's four resources, in order; the fifth, a place to
    // settle, yields nothing.
    for (std::size_t i = 0; i < 4; ++i)
        EXPECT_EQ(original.kinds[i].yields, "resource_" + std::to_string(i));
    EXPECT_EQ(games::trade::resource_count, 4);
    EXPECT_EQ(original.kinds[4].yields, "");
    EXPECT_EQ(original.kind_named("kind_3"), 3);
    EXPECT_EQ(original.kind_named("ice"), -1);
    // The original file's form has eleven places a system, which is what a parsed system has.
    starspeed::content::cluster c;
    c.systems.resize(1);
    c.systems[0].name = "A";
    const auto parsed = formats::parse_cluster(formats::write_cluster(c));
    ASSERT_TRUE(parsed) << parsed.error().message;
    EXPECT_EQ(parsed->systems[0].deposits.size(), original.places);
}

TEST(system_layout, a_game_without_a_file_has_the_originals_and_so_do_both_original_games) {
    EXPECT_EQ(games::hooks::game_data{}.systems, system_layout::original());
    for (const auto module : {"starspeed.lightspeed", "starspeed.hyperspeed"}) {
        const auto data = common::shipped_game_data(module);
        ASSERT_TRUE(data) << data.error().message;
        EXPECT_EQ(data->systems, system_layout::original()) << module;
    }
}

TEST(system_layout, a_games_own_file_declares_the_places_the_kinds_and_the_fields) {
    const auto l = layout_of();
    EXPECT_TRUE(l.declared);
    EXPECT_EQ(l.places, 3u);
    ASSERT_EQ(l.kinds.size(), 2u);
    EXPECT_EQ(l.kinds[0].name, "ice");
    EXPECT_EQ(l.kinds[0].yields, "ballast_ice");
    EXPECT_EQ(l.kinds[1].yields, "");
    EXPECT_EQ(l.kind_named("dust"), 1);
    ASSERT_EQ(l.fields.size(), 2u);
    ASSERT_NE(l.field("drowns_on"), nullptr);
    EXPECT_EQ(l.field("drowns_on")->most, 60);
    EXPECT_EQ(l.field("nothing"), nullptr);
    // A game may have no deposits at all.
    EXPECT_EQ(layout_of(R"({"places": 0, "kinds": [{"name": "ice"}]})").places, 0u);
    // The data file reads into a game's data.
    games::hooks::game_data data;
    ASSERT_TRUE(common::add_game_data(data, common::systems_file, own_systems));
    EXPECT_EQ(data.systems, l);
}

TEST(system_layout, a_bad_file_is_refused_naming_the_place_and_changes_nothing) {
    const std::vector<std::pair<std::string, std::string>> bad{
        {R"([])", "must be an object"},
        {R"({"kinds": [{"name": "a"}]})", "places"},
        {R"({"places": 3})", "kinds"},
        {R"({"places": -1, "kinds": [{"name": "a"}]})", "places"},
        {R"({"places": 33, "kinds": [{"name": "a"}]})", "places"},
        {R"({"places": "3", "kinds": [{"name": "a"}]})", "places"},
        {R"({"places": 3.5, "kinds": [{"name": "a"}]})", "places"},
        {R"({"places": 3, "kinds": []})", "kinds"},
        {R"({"places": 3, "kinds": {}})", "kinds"},
        {R"({"places": 3, "kinds": [{"name": "A"}]})", "name"},
        {R"({"places": 3, "kinds": [{"name": 4}]})", "name"},
        {R"({"places": 3, "kinds": [{}]})", "name"},
        {R"({"places": 3, "kinds": [{"name": "a", "colour": 1}]})", "colour"},
        {R"({"places": 3, "kinds": [{"name": "a", "yields": "Bad Id"}]})", "yields"},
        {R"({"places": 3, "kinds": [{"name": "a", "yields": 4}]})", "yields"},
        {R"({"places": 3, "kinds": [{"name": "a"}, {"name": "a"}]})", "two kinds"},
        {R"({"places": 3, "kinds": [{"name": "a"}], "fields": []})", "fields"},
        {R"({"places": 3, "kinds": [{"name": "a"}], "fields": {"Big": {"min": 0, "max": 1}}})",
         "Big"},
        {R"({"places": 3, "kinds": [{"name": "a"}], "fields": {"f": {"min": 0}}})", "max"},
        {R"({"places": 3, "kinds": [{"name": "a"}], "fields": {"f": {"min": 3, "max": 1}}})",
         "above"},
        {R"({"places": 3, "kinds": [{"name": "a"}], "fields": {"f": {"min": 0, "max": 40000}}})",
         "f.max"},
        {R"({"places": 3, "kinds": [{"name": "a"}], "extra": 1})", "extra"},
    };
    for (const auto& [text, place] : bad) {
        games::hooks::game_data data;
        const auto before = data.systems;
        const auto added = common::add_game_data(data, common::systems_file, text);
        ASSERT_FALSE(added) << text;
        EXPECT_NE(added.error().message.find("rules/systems.json"), std::string::npos)
            << added.error().message;
        EXPECT_NE(added.error().message.find(place), std::string::npos)
            << text << ": " << added.error().message;
        EXPECT_EQ(data.systems, before) << text;
    }
    // The bounds: the most it holds is read, one more is not.
    std::string kinds, fields;
    for (std::size_t i = 0; i <= system_layout::most_kinds; ++i)
        kinds += (i ? "," : "") + std::string("{\"name\": \"k") + std::to_string(i) + "\"}";
    for (std::size_t i = 0; i <= system_layout::most_fields; ++i)
        fields += (i ? "," : "") + std::string("\"f") + std::to_string(i) +
                  "\": {\"min\": 0, \"max\": 1}";
    const auto with = [&](std::size_t n_kinds, std::size_t n_fields) {
        std::string k = "[", f = "{";
        for (std::size_t i = 0; i < n_kinds; ++i)
            k += (i ? "," : "") + std::string("{\"name\": \"k") + std::to_string(i) + "\"}";
        for (std::size_t i = 0; i < n_fields; ++i)
            f += (i ? "," : "") + std::string("\"f") + std::to_string(i) +
                 "\": {\"min\": 0, \"max\": 1}";
        system_layout out;
        std::string why;
        return games::read_system_layout(
            "{\"places\": 32, \"kinds\": " + k + "], \"fields\": " + f + "}}", out, why);
    };
    EXPECT_TRUE(with(system_layout::most_kinds, system_layout::most_fields));
    EXPECT_FALSE(with(system_layout::most_kinds + 1, 0));
    EXPECT_FALSE(with(1, system_layout::most_fields + 1));
    system_layout out;
    std::string why;
    EXPECT_FALSE(games::read_system_layout(std::string(70000, ' '), out, why));
}

TEST(system_layout, a_mod_cannot_change_it_and_a_game_with_its_own_rules_must_give_it) {
    games::hooks::game_data data;
    const auto refused = common::add_mod_data(data, common::systems_file, own_systems);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("a mod cannot"), std::string::npos);
    const auto dir = fresh_dir("starspeed_systems_own_rules_test");
    const auto read = [&](bool own_rules) {
        pack_at pack(dir);
        games::hooks::game_data d;
        d.program.own_rules = own_rules;
        auto result = games::pack::read_pack_systems(pack.files, d);
        return std::pair{result, d.systems};
    };
    const auto [no_file, ignored] = read(true);
    ASSERT_FALSE(no_file);
    EXPECT_NE(no_file.error().message.find("rules/systems.json"), std::string::npos);
    EXPECT_TRUE(read(false).first);
    EXPECT_EQ(read(false).second, system_layout::original());
    std::ofstream(dir / "rules" / "systems.json") << own_systems;
    for (const bool own : {true, false}) {
        const auto [ok, layout] = read(own);
        ASSERT_TRUE(ok) << ok.error().message;
        EXPECT_EQ(layout, layout_of());
    }
}

TEST(system_layout, a_pack_without_a_file_reads_its_clusters_in_the_originals_form) {
    const auto dir = fresh_dir("starspeed_systems_original_form_test");
    std::ofstream(dir / "clusters" / "1.json")
        << R"({"systems": [{"name": "A", "position": [1, 2, 3], "deposits": [{"type": 2}, null, null, null, null, null, null, null, null, null, {"type": 4, "mined": true}]},
                           {"name": "B", "position": [4, 5, 6]}]})";
    pack_at pack(dir);
    const auto cluster = pack.cluster();
    ASSERT_TRUE(cluster) << cluster.error().message;
    EXPECT_EQ(cluster->systems[0].deposits.size(), 11u);
    EXPECT_EQ(cluster->systems[0].deposits[0], 2);
    EXPECT_EQ(cluster->systems[0].deposits[10], 0x14);
    EXPECT_EQ(cluster->systems[1].deposits, std::vector<std::uint8_t>(11, 0xFF));
    EXPECT_TRUE(cluster->systems[0].fields.empty());
    // The originals' form wants eleven, a number from 0 to 4, and has no fields.
    for (
        const char* text : {
            R"({"systems": [{"name": "A", "position": [1, 2, 3], "deposits": [null]}]})",
            R"({"systems": [{"name": "A", "position": [1, 2, 3], "deposits": [{"type": "ice"}, null, null, null, null, null, null, null, null, null, null]}]})",
            R"({"systems": [{"name": "A", "position": [1, 2, 3], "fields": {"drowned": 1}}]})",
        }) {
        std::ofstream(dir / "clusters" / "1.json") << text;
        EXPECT_FALSE(pack_at(dir).cluster()) << text;
    }
}

TEST(system_layout, a_pack_with_a_file_reads_its_clusters_with_other_counts_and_fields) {
    const auto dir = fresh_dir("starspeed_systems_own_form_test");
    std::ofstream(dir / "rules" / "systems.json") << own_systems;
    std::ofstream(dir / "clusters" / "1.json") << R"({"systems": [
              {"name": "A", "position": [1, 2, 3], "surveyed": true,
               "deposits": [{"type": "ice"}, {"type": "dust", "mined": true}], "fields": {"drowns_on": 20}},
              {"name": "B", "position": [4, 5, 6]},
              {"name": "C", "position": [7, 8, 9], "deposits": [{"type": "dust"}, {"type": "dust"}, {"type": "ice"}]}]})";
    pack_at pack(dir);
    const auto cluster = pack.cluster();
    ASSERT_TRUE(cluster) << cluster.error().message;
    EXPECT_EQ(cluster->systems[0].deposits, (std::vector<std::uint8_t>{0, 0x11}));
    EXPECT_EQ(cluster->systems[0].fields.at("drowns_on"), 20);
    EXPECT_EQ(cluster->systems[0].fields.at("drowned"), 0); // (left out: nothing)
    EXPECT_TRUE(cluster->systems[1].deposits.empty());      // (no deposits at all)
    EXPECT_EQ(cluster->systems[2].deposits, (std::vector<std::uint8_t>{1, 1, 0}));
    for (
        const char* text : {
            // more than the places, a number for a name, a name that is no kind, an unknown key,
            // a null, a field the game does not have, one out of its range, a field not an object
            R"({"systems": [{"name": "A", "position": [1, 2, 3], "deposits": [{"type": "ice"}, {"type": "ice"}, {"type": "ice"}, {"type": "ice"}]}]})",
            R"({"systems": [{"name": "A", "position": [1, 2, 3], "deposits": [{"type": 0}]}]})",
            R"({"systems": [{"name": "A", "position": [1, 2, 3], "deposits": [{"type": "salt"}]}]})",
            R"({"systems": [{"name": "A", "position": [1, 2, 3], "deposits": [{"type": "ice", "colour": 1}]}]})",
            R"({"systems": [{"name": "A", "position": [1, 2, 3], "deposits": [null]}]})",
            R"({"systems": [{"name": "A", "position": [1, 2, 3], "fields": {"depth": 1}}]})",
            R"({"systems": [{"name": "A", "position": [1, 2, 3], "fields": {"drowned": 2}}]})",
            R"({"systems": [{"name": "A", "position": [1, 2, 3], "fields": {"drowned": "1"}}]})",
            R"({"systems": [{"name": "A", "position": [1, 2, 3], "fields": 3}]})",
        }) {
        std::ofstream(dir / "clusters" / "1.json") << text;
        EXPECT_FALSE(pack_at(dir).cluster()) << text;
    }
}

TEST(system_layout, a_system_keeps_its_deposits_as_a_list_and_its_fields_and_saves_them) {
    starspeed::content::cluster c;
    c.systems.resize(3);
    c.systems[0].name = "A";
    c.systems[0].deposits = {0, 0x11};
    c.systems[0].fields = {{"drowns_on", 20}, {"drowned", 1}};
    c.systems[1].name = "B";
    c.systems[1].deposits = {};
    c.systems[2].name = "C"; // (the originals' eleven)
    entt::registry world;
    const auto systems = games::spawn_cluster(world, c);
    ASSERT_EQ(systems.size(), 3u);
    EXPECT_EQ(world.get<games::system_deposits>(systems[0]).slots,
              (std::vector<std::uint8_t>{0, 0x11}));
    EXPECT_TRUE(world.get<games::system_deposits>(systems[1]).slots.empty());
    EXPECT_EQ(world.get<games::system_deposits>(systems[2]).slots.size(), 11u);
    EXPECT_EQ(world.get<games::system_fields>(systems[0]).values.at("drowns_on"), 20);
    EXPECT_FALSE(world.all_of<games::system_fields>(systems[1])); // (none declared: none kept)
    // They round-trip through a saved game.
    const auto serializers = games::world_serializers();
    const auto doc = save::write_save(world, serializers, {});
    entt::registry loaded;
    ASSERT_TRUE(save::read_save(doc, serializers, loaded));
    const auto again = games::systems_in_file_order(loaded);
    ASSERT_EQ(again.size(), 3u);
    EXPECT_EQ(loaded.get<games::system_deposits>(again[0]).slots,
              (std::vector<std::uint8_t>{0, 0x11}));
    EXPECT_TRUE(loaded.get<games::system_deposits>(again[1]).slots.empty());
    EXPECT_EQ(loaded.get<games::system_deposits>(again[2]).slots.size(), 11u);
    EXPECT_EQ(loaded.get<games::system_fields>(again[0]).values.at("drowned"), 1);
    // A list longer than a game may declare, or a field list too long, is refused naming the
    // component.
    auto damaged = doc;
    damaged["entities"][0]["system_deposits"] = save::json(std::vector<int>(33, 1));
    entt::registry broken;
    const auto result = save::read_save(damaged, serializers, broken);
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().message.find("system_deposits"), std::string::npos);
}

TEST(system_layout, the_originals_cluster_file_keeps_eleven_places_whatever_the_list_holds) {
    starspeed::content::cluster c;
    c.systems.resize(2);
    c.systems[0].name = "A";
    c.systems[0].deposits.assign(11, 0xFF);
    c.systems[0].deposits[3] = 0x12;
    c.systems[1].name = "B";
    c.systems[1].deposits = {1, 2}; // (fewer than eleven: the rest is empty)
    const auto bytes = formats::write_cluster(c);
    const auto parsed = formats::parse_cluster(bytes);
    ASSERT_TRUE(parsed) << parsed.error().message;
    EXPECT_EQ(parsed->systems[0].deposits, c.systems[0].deposits);
    EXPECT_EQ(
        parsed->systems[1].deposits,
        (std::vector<std::uint8_t>{1, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}));
}

TEST(system_layout, mining_keeps_a_stock_for_each_kind_the_game_has) {
    using namespace games::survey;
    // Two kinds: a third kind's deposit is consumed and adds to no stock.
    mining_hold hold;
    hold.pods = 3;
    hold.stock.assign(2, 0);
    mining_site site;
    site.deposit = 1;
    EXPECT_EQ(mine(hold, site), mine_result::mined);
    EXPECT_EQ(hold.stock, (std::vector<int>{0, 1}));
    site.deposit = 3;
    EXPECT_EQ(mine(hold, site), mine_result::mined);
    EXPECT_EQ(hold.stock, (std::vector<int>{0, 1}));
    EXPECT_EQ(hold.pods, 1);
    // The originals' hold has five.
    EXPECT_EQ(mining_hold{}.stock.size(), 5u);
    // What is mined goes into the hold's resources only where the kinds yield to them.
    games::trade::holdings cargo;
    mining_hold h2;
    h2.pods = 2;
    mining_site yields;
    yields.deposit = 2;
    EXPECT_EQ(mine_into(h2, yields, &cargo), mine_result::mined);
    EXPECT_EQ(cargo.resources[2], 1);
    mining_site elsewhere;
    elsewhere.deposit = 1;
    elsewhere.yields_to_hold = false;
    EXPECT_EQ(mine_into(h2, elsewhere, &cargo), mine_result::mined);
    EXPECT_EQ(cargo.resources[1], 0);
    EXPECT_EQ(h2.stock[1], 1);
}

TEST(system_layout, a_stock_of_any_length_up_to_the_most_kinds_is_saved_and_more_is_refused) {
    entt::registry world;
    const auto player = games::ensure_player(world);
    world.emplace<games::survey::mining_hold>(player, games::survey::mining_hold{4, {1, 2}});
    save::component_serializers serializers = games::world_serializers();
    games::survey::add_mining_serializer(serializers);
    const auto doc = save::write_save(world, serializers, {});
    entt::registry loaded;
    ASSERT_TRUE(save::read_save(doc, serializers, loaded));
    const auto& hold =
        loaded.get<games::survey::mining_hold>(*loaded.view<games::player_tag>().begin());
    EXPECT_EQ(hold.pods, 4);
    EXPECT_EQ(hold.stock, (std::vector<int>{1, 2}));
    auto damaged = doc;
    bool changed = false;
    for (auto& entity : damaged["entities"])
        if (entity.contains("mining_hold")) {
            entity["mining_hold"]["stock"] = std::vector<int>(17, 1);
            changed = true;
        }
    ASSERT_TRUE(changed);
    entt::registry broken;
    EXPECT_FALSE(save::read_save(damaged, serializers, broken));
}

TEST(system_layout, the_information_page_finds_a_deposit_only_within_the_systems_list) {
    using games::screens::starmap_screen;
    const std::vector<std::uint8_t> three{0, 0x11, 1};
    EXPECT_EQ(starmap_screen::deposit_of(three, 1), 0);
    EXPECT_EQ(starmap_screen::deposit_of(three, 3), 1);
    EXPECT_EQ(starmap_screen::deposit_of(three, 4), 0xFF);
    EXPECT_EQ(starmap_screen::deposit_of(three, 0), 0xFF);
    EXPECT_EQ(starmap_screen::deposit_of(std::vector<std::uint8_t>{}, 1), 0xFF);
}

TEST(system_layout, a_game_of_its_own_starts_with_a_stock_for_each_of_its_kinds) {
    const auto dir = fresh_dir("starspeed_systems_game_test");
    std::filesystem::copy(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack", dir,
                          std::filesystem::copy_options::recursive |
                              std::filesystem::copy_options::overwrite_existing);
    std::filesystem::create_directories(dir / "rules");
    std::ofstream(dir / "rules" / "systems.json") << own_systems;
    std::ofstream(dir / "clusters" / "1.json") << R"({"systems": [
              {"name": "Alpha", "position": [100, 50, 10], "species": 1, "kind": "home", "surveyed": true,
               "deposits": [{"type": "ice"}]},
              {"name": "Beta", "position": [220, 120, 30], "fields": {"drowns_on": 7}}]})";
    pack_at pack(dir);
    auto loaded = games::pack::load_pack(pack.files, fresh_dir("starspeed_systems_game_saves"));
    ASSERT_TRUE(loaded) << loaded.error().message;
    auto& game = loaded->campaign;
    ASSERT_TRUE(game->begin_new_game(1));
    EXPECT_EQ(game->data().systems, layout_of());
    const auto player = game->world().view<games::player_tag>().front();
    EXPECT_EQ(game->mining_hold_of(player).stock.size(), 2u);
    const auto systems = games::systems_in_file_order(game->world());
    ASSERT_EQ(systems.size(), 2u);
    EXPECT_EQ(game->world().get<games::system_deposits>(systems[0]).slots,
              std::vector<std::uint8_t>{0});
    EXPECT_TRUE(game->world().get<games::system_deposits>(systems[1]).slots.empty());
    EXPECT_EQ(game->world().get<games::system_fields>(systems[1]).values.at("drowns_on"), 7);
}

TEST(system_layout, the_schema_names_the_keys_and_bounds_the_reader_has) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) +
                     "/docs/modding/schemas/systems.schema.json");
    ASSERT_TRUE(in.good());
    const auto schema = nlohmann::json::parse(in);
    EXPECT_FALSE(schema.at("additionalProperties").get<bool>());
    const auto& keys = schema.at("properties");
    EXPECT_EQ(keys.size(), 3u);
    EXPECT_EQ(keys.at("places").at("maximum").get<std::size_t>(), system_layout::most_places);
    EXPECT_EQ(keys.at("kinds").at("maxItems").get<std::size_t>(), system_layout::most_kinds);
    EXPECT_EQ(keys.at("fields").at("maxProperties").get<std::size_t>(), system_layout::most_fields);
}

TEST(system_layout, an_encounter_looks_at_the_first_nineteen_systems_unless_the_table_says_more) {
    for (const auto module : {"starspeed.lightspeed", "starspeed.hyperspeed"}) {
        const auto data = common::shipped_game_data(module);
        ASSERT_TRUE(data) << data.error().message;
        EXPECT_EQ(data->encounters_of(1)->systems_looked_at, 19) << module;
    }
    EXPECT_EQ(common::encounter_table::original_systems_looked_at, 19);
    // Twenty-five systems in the file; the only one near the ship, of an alien species, is the
    // twenty-second.
    common::encounter_world world;
    world.random = [] { return 0; };
    world.lives = [](int) { return true; };
    world.signed_treaty = [](int) { return false; };
    for (int i = 0; i < 25; ++i)
        world.systems.push_back(
            {static_cast<std::int16_t>(i == 21 ? 10 : 0), 0, 0, i == 21 ? 3 : 0});
    common::encounter_table table;
    table.meet_one_in = 1;
    table.pick_modulus = 1;
    table.near_from = 0;
    table.near_radius = 100;
    world.table = &table;
    EXPECT_EQ(common::roll_encounter(world).species,
              common::no_meeting); // (not among the first nineteen)
    table.systems_looked_at = 22;
    EXPECT_EQ(common::roll_encounter(world).species, 3);
    table.systems_looked_at = 21;
    EXPECT_EQ(common::roll_encounter(world).species, common::no_meeting);
    // The data file says it, from 1 to 256.
    games::hooks::game_data data;
    const std::string head =
        R"({"clusters": {"1": {"meet_one_in": 2, "pick_modulus": 10, "near_from": 5, "near_radius": 9, "ranges": [], "systems_looked_at": )";
    ASSERT_TRUE(common::add_game_data(data, "encounters.json", head + "256}}}"));
    EXPECT_EQ(data.encounters_of(1)->systems_looked_at, 256);
    for (const char* bad : {"0", "257", "\"19\"", "1.5"}) {
        const auto before = data.encounters_of(1)->systems_looked_at;
        EXPECT_FALSE(common::add_game_data(data, "encounters.json", head + bad + "}}}")) << bad;
        EXPECT_EQ(data.encounters_of(1)->systems_looked_at, before);
    }
    // Left out, a table has the original's.
    ASSERT_TRUE(common::add_game_data(
        data, "encounters.json",
        R"({"clusters": {"2": {"meet_one_in": 2, "pick_modulus": 10, "near_from": 5, "near_radius": 9, "ranges": []}}})"));
    EXPECT_EQ(data.encounters_of(2)->systems_looked_at, 19);
}

TEST(system_layout, a_saved_game_is_read_by_the_layout_the_game_has) {
    starspeed::content::cluster c;
    c.systems.resize(1);
    c.systems[0].name = "A";
    c.systems[0].deposits.assign(11, 0xFF);
    // The originals' layout: exactly eleven places, each a whole number from 0 to 255.
    const system_layout original = system_layout::original();
    const auto original_serializers =
        games::world_serializers([&]() -> const system_layout& { return original; });
    entt::registry world;
    games::spawn_cluster(world, c);
    const auto doc = save::write_save(world, original_serializers, {});
    const auto reads = [&](const save::component_serializers& serializers,
                           const save::json& changed) {
        entt::registry loaded;
        return save::read_save(changed, serializers, loaded).has_value();
    };
    EXPECT_TRUE(reads(original_serializers, doc));
    const auto with_deposits = [&](const save::json& deposits) {
        auto changed = doc;
        for (auto& entity : changed["entities"])
            if (entity.contains("system_deposits"))
                entity["system_deposits"] = deposits;
        return changed;
    };
    EXPECT_FALSE(reads(original_serializers, with_deposits(std::vector<int>(10, 1))));
    EXPECT_FALSE(reads(original_serializers, with_deposits(std::vector<int>(12, 1))));
    EXPECT_FALSE(reads(original_serializers,
                       with_deposits(save::json::parse("[1,2,3,4,5,6,7,8,9,10,300]"))));
    EXPECT_FALSE(
        reads(original_serializers, with_deposits(save::json::parse("[1,2,3,4,5,6,7,8,9,10,-1]"))));
    EXPECT_FALSE(reads(original_serializers,
                       with_deposits(save::json::parse("[1,2,3,4,5,6,7,8,9,10,1.5]"))));
    EXPECT_TRUE(reads(original_serializers,
                      with_deposits(save::json::parse("[1,2,3,4,5,6,7,8,9,10,255]"))));
    // A layout of a game's own: up to its places, and the fields it declared within their ranges.
    const auto own = layout_of();
    const auto own_serializers =
        games::world_serializers([&]() -> const system_layout& { return own; });
    EXPECT_TRUE(reads(own_serializers, with_deposits(std::vector<int>{})));
    EXPECT_TRUE(reads(own_serializers, with_deposits(std::vector<int>(3, 1))));
    EXPECT_FALSE(reads(own_serializers, with_deposits(std::vector<int>(4, 1))));
    const auto with_fields = [&](const save::json& fields) {
        auto changed = with_deposits(std::vector<int>(3, 1)); // (as many as the game has places)
        changed["entities"][0]["system_fields"] = fields;
        return changed;
    };
    EXPECT_TRUE(reads(own_serializers, with_fields(save::json{{"drowns_on", 60}, {"drowned", 1}})));
    EXPECT_FALSE(reads(own_serializers, with_fields(save::json{{"drowns_on", 61}})));
    EXPECT_FALSE(reads(own_serializers, with_fields(save::json{{"drowned", -1}})));
    EXPECT_FALSE(reads(own_serializers, with_fields(save::json{{"drowned", 0.5}})));
    EXPECT_FALSE(reads(own_serializers, with_fields(save::json{{"other", 1}})));
    // The stock of a hold has a count for each kind the game has.
    save::component_serializers mining;
    games::survey::add_mining_serializer(mining, [&] { return own.kinds.size(); });
    entt::registry ship;
    ship.emplace<games::survey::mining_hold>(ship.create(), games::survey::mining_hold{2, {1, 2}});
    const auto saved = save::write_save(ship, mining, {});
    EXPECT_TRUE(reads(mining, saved));
    auto shorter = saved;
    for (auto& entity : shorter["entities"])
        if (entity.contains("mining_hold"))
            entity["mining_hold"]["stock"] = std::vector<int>{1};
    EXPECT_FALSE(reads(mining, shorter));
}

TEST(system_layout, a_whole_number_past_what_a_signed_number_holds_is_too_large_not_wrapped) {
    EXPECT_FALSE(common::is_whole_in(save::json::parse("18446744073709551615"), -5, 5));
    EXPECT_FALSE(common::is_whole_in(save::json::parse("9223372036854775808"), -5, 5));
    EXPECT_TRUE(common::is_whole_in(save::json::parse("-5"), -5, 5));
    EXPECT_FALSE(common::is_whole_in(save::json::parse("2.0"), -5, 5));
    // The reader of a game's own systems, and of its numbers, refuse it as well.
    std::string why;
    system_layout out;
    EXPECT_FALSE(games::read_system_layout(
        R"({"places": 18446744073709551615, "kinds": [{"name": "ice"}]})", out, why));
    games::hooks::game_data data;
    EXPECT_FALSE(common::add_game_data(
        data, common::species_fields_file,
        R"({"aliens": 3, "fields": {"debt": {"min": 18446744073709551615, "max": 200}}})"));
}

TEST(system_layout, a_system_may_have_an_id_and_be_taken_out_of_new_games) {
    const auto dir = fresh_dir("starspeed_system_ids");
    const auto cluster = [&](const std::string& systems) {
        std::ofstream(dir / "clusters/1.json") << "{\"systems\": [" << systems << "]}";
        return pack_at(dir).cluster();
    };
    const std::string at = "\"position\": [1, 2, 3]";
    const auto read = cluster(R"({"name": "Far Reach", "id": "Harbour", )" + at + "}, " +
                              R"({"name": "Margin", "retired": true, )" + at + "}, " +
                              R"({"name": "Slag", )" + at + "}");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->systems[0].key(), "Harbour");
    EXPECT_EQ(read->systems[1].key(), "Margin");

    // A new game leaves the retired one out, and the others keep their numbers.
    entt::registry world;
    games::spawn_cluster(world, *read);
    ASSERT_EQ(games::systems_in_file_order(world).size(), 2u);
    const auto slag = games::system_numbered(world, 2);
    ASSERT_TRUE(slag != entt::null);
    EXPECT_EQ(world.get<games::star_system_info>(slag).name, "Slag");
    EXPECT_EQ(games::number_of_system(world, slag), 2);
    EXPECT_TRUE(games::system_numbered(world, 1) == entt::null);
    EXPECT_TRUE(games::system_numbered(world, -1) == entt::null);
    EXPECT_EQ(games::number_of_system(world, entt::null), -1);

    // The id is saved where there is one, and only there.
    const auto layout = system_layout::original();
    const auto serializers =
        games::world_serializers([&]() -> const system_layout& { return layout; });
    auto doc = save::write_save(world, serializers, {});
    int with_id = 0;
    for (const auto& entity : doc["entities"])
        with_id += entity.dump().find("\"id\":\"Harbour\"") != std::string::npos ? 1 : 0;
    EXPECT_EQ(with_id, 1);
    EXPECT_EQ(doc.dump().find("\"id\":\"\""), std::string::npos);
    entt::registry loaded;
    ASSERT_TRUE(save::read_save(doc, serializers, loaded));
    const auto first = games::system_numbered(loaded, 0);
    ASSERT_TRUE(first != entt::null);
    auto& info = loaded.get<games::star_system_info>(first);
    EXPECT_EQ(info.name, "Far Reach");
    EXPECT_EQ(info.key(), "Harbour");
    // What the game itself calls it goes for its files too.
    info.call("New Hope");
    EXPECT_EQ(info.key(), "New Hope");
    // A save from before the numbers were kept has them by the order.
    for (const auto e : games::systems_in_file_order(loaded))
        loaded.get<games::star_system_info>(e).index = 0xFFFF;
    const auto all = games::systems_in_file_order(loaded);
    EXPECT_TRUE(games::system_numbered(loaded, 1) == all[1]);
    EXPECT_EQ(games::number_of_system(loaded, all[1]), 1);

    for (const auto& [text, why] : std::vector<std::pair<std::string, std::string>>{
             {R"({"name": "A", "id": "", )" + at + "}", "'id' must be the name"},
             {R"({"name": "A", "id": 3, )" + at + "}", "'id' must be the name"},
             {R"({"name": "A", "formerly": "B", )" + at + "}", "'formerly' must be a list"},
             {R"({"name": "A", "formerly": [""], )" + at + "}", "'formerly' must be a list"},
             {R"({"name": "A", )" + at + R"(}, {"name": "B", "retired": 1, )" + at + "}",
              "'retired' must be true or false"},
             {R"({"name": "A", "retired": true, )" + at + "}",
              "where a game in this cluster begins"},
             {R"({"name": "A", )" + at + R"(}, {"name": "B", "id": "a", )" + at + "}",
              "by that name too"}}) {
        const auto bad = cluster(text);
        ASSERT_FALSE(bad) << text;
        EXPECT_NE(bad.error().message.find(why), std::string::npos) << bad.error().message;
    }
    std::filesystem::remove_all(dir);
}
