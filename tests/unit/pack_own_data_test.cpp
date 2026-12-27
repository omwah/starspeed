// A pack brings its own species, clusters, who is met, prices, a talk's prices and rules, as files
// at its top, whichever module it runs on; a module's own copy stands in for a file it lacks.
#include "games/builtin_modules.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/host/game_host.h"
#include "games/common/module/builtin_module.h"
#include "games/common/trade/trade.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/pack_module.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::common {
void load_module(hooks::mod_host& host);
}

namespace {

using namespace starspeed;
namespace fs = std::filesystem;

const fs::path source = STARSPEED_SOURCE_DIR;
constexpr const char* own_data = "tests/fixtures/own_data_pack";

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

/// A copy of a fixture in a folder of this test's, to change.
fs::path copy_of(const std::string& fixture, const std::string& name) {
    const fs::path to = test_files::temp_root() / "own_data" / name;
    fs::remove_all(to);
    fs::create_directories(to.parent_path());
    fs::copy(source / fixture, to, fs::copy_options::recursive);
    return to;
}

void replace_in(const fs::path& file, const std::string& from, const std::string& to) {
    auto text = text_of(file);
    const auto at = text.find(from);
    ASSERT_NE(at, std::string::npos) << from;
    text.replace(at, from.size(), to);
    write(file, text);
}

void no_module(games::hooks::mod_host&) {}

/// A module that ships prices of its own, as one of the program's does.
void brings_prices(games::hooks::mod_host& host) {
    if (auto added = host.add_data_the_pack_lacks(
            "prices.json", R"({"species": {"sedge": {"sells": {}, "buys": {"kelp": 1}}}})");
        !added)
        throw std::runtime_error(added.error().message);
}

/// Gives the pack's prices.json the prices of single systems.
void write_systems(const fs::path& pack, const std::string& systems) {
    auto text = text_of(pack / "prices.json");
    const auto at = text.find('{');
    write(pack / "prices.json", text.insert(at + 1, "\"systems\": " + systems + ", "));
}

/// A pack read as the launcher reads it, up to the modules: its manifest, its options, the numbers
/// and items, the fields of the species and the systems, the game's own data files, and then the
/// modules (the common one, the pack's, and `other` for a pack that names a module of its own).
struct pack_data {
    vfs::vfs files;
    std::unique_ptr<games::host::game_host> host;
    std::string failure; ///< what stopped it (empty: nothing)

    explicit pack_data(const fs::path& dir, void (*other)(games::hooks::mod_host&) = no_module) {
        auto source_dir = vfs::directory_source::open(dir.string());
        if (!source_dir) {
            failure = source_dir.error().message;
            return;
        }
        files.mount("pack", std::move(*source_dir));
        const std::string_view others[] = {"starspeed.other"};
        const auto manifest = games::pack::read_manifest(files, others);
        if (!manifest) {
            failure = manifest.error().message;
            return;
        }
        host = games::host::game_host::open_pack(files, games::pack::module_of(*manifest));
        auto& data = host->data_to_set();
        const auto first = [&](const core::result<void>& done) {
            if (!done && failure.empty())
                failure = done.error().message;
            return failure.empty();
        };
        const games::builtin_module table[] = {
            {games::common_module_id, games::load_common_module},
            {games::pack::pack_module_id, games::pack::load_module},
            {"starspeed.other", other, true}};
        std::vector<std::string> warnings;
        if (first(games::pack::apply_pack_options(data, *manifest)) &&
            first(games::pack::read_pack_cues(files, data, warnings)) &&
            first(games::pack::read_pack_numbers(files, data)) &&
            first(games::pack::read_pack_species_fields(files, data)) &&
            first(games::pack::read_pack_systems(files, data)) &&
            first(games::pack::read_pack_game_data(files, data)))
            first(host->load_modules(table));
    }
    const games::hooks::game_data& data() const { return host->data(); }
};

} // namespace

TEST(pack_own_data, a_pack_with_no_module_has_the_species_the_files_give) {
    const pack_data run(source / own_data);
    ASSERT_TRUE(run.failure.empty()) << run.failure;
    const auto& data = run.data();
    ASSERT_EQ(data.species_list.size(), 2u);
    ASSERT_NE(data.traits(2), nullptr);
    ASSERT_NE(data.traits(3), nullptr);
    EXPECT_EQ(data.traits(2)->name, "sedge");
    EXPECT_EQ(data.traits(3)->name, "thorn");
    EXPECT_EQ(data.traits(4), nullptr);
    ASSERT_EQ(data.clusters.size(), 1u);
    EXPECT_EQ(data.clusters.front().number, 1);
    const auto* met = data.encounters_of(1);
    ASSERT_NE(met, nullptr);
    EXPECT_EQ(met->ranges.size(), 2u);
}

TEST(pack_own_data, the_prices_are_what_the_files_say_and_name_the_packs_items) {
    const pack_data run(source / own_data);
    ASSERT_TRUE(run.failure.empty()) << run.failure;
    const auto& data = run.data();
    ASSERT_TRUE(data.gave_items);
    const int salt = data.items->find("salt"), kelp = data.items->find("kelp"),
              fuel = data.items->find("fuel");
    ASSERT_GE(salt, 0);
    ASSERT_GE(kelp, 0);
    ASSERT_GE(fuel, 0);
    ASSERT_EQ(data.prices.size(), 2u);
    const auto& sedge = data.prices.at("sedge");
    EXPECT_EQ(sedge.sells.at(salt), 4);
    EXPECT_EQ(sedge.sells.at(fuel), 2);
    EXPECT_EQ(sedge.buys.at(kelp), 7);
    EXPECT_EQ(sedge.buys.at(salt), 0);
    const auto& thorn = data.prices.at("thorn");
    EXPECT_EQ(thorn.sells.at(kelp), 3);
    EXPECT_EQ(thorn.buys.at(salt), 9);
    // (A talk's own table, whose two sides are one deal.)
    ASSERT_TRUE(data.talk_prices.contains("sedge_cache"));
    EXPECT_EQ(data.talk_prices.at("sedge_cache").sells.at(salt), 2);
    EXPECT_EQ(data.talk_prices.at("sedge_cache").buys.at(kelp), 11);
    EXPECT_TRUE(data.one_table_offers.contains("sedge_cache"));
}

TEST(pack_own_data, the_rules_of_game_json_are_the_packs) {
    const pack_data run(source / own_data);
    ASSERT_TRUE(run.failure.empty()) << run.failure;
    EXPECT_TRUE(run.data().rules.journeys_must_be_paid);
}

TEST(pack_own_data, a_file_the_pack_leaves_out_changes_nothing) {
    const auto pack = copy_of(own_data, "left_out");
    for (const char* file : {"talk_prices.json", "game.json", "encounters.json"})
        fs::remove(pack / file);
    const pack_data run(pack);
    ASSERT_TRUE(run.failure.empty()) << run.failure;
    EXPECT_EQ(run.data().species_list.size(), 2u);
    EXPECT_FALSE(run.data().rules.journeys_must_be_paid);
    EXPECT_TRUE(run.data().talk_prices.empty());
    EXPECT_EQ(run.data().encounters_of(1), nullptr);
    EXPECT_EQ(run.data().prices.size(), 2u);
}

TEST(pack_own_data, a_pack_without_the_files_has_no_species_prices_or_rules_of_their_own) {
    const pack_data run(source / "tests/fixtures/pack");
    ASSERT_TRUE(run.failure.empty()) << run.failure;
    const auto& data = run.data();
    EXPECT_TRUE(data.species_list.empty());
    EXPECT_TRUE(data.clusters.empty());
    EXPECT_TRUE(data.encounters.empty());
    EXPECT_TRUE(data.prices.empty());
    EXPECT_TRUE(data.talk_prices.empty());
    EXPECT_FALSE(data.rules.journeys_must_be_paid);
}

TEST(pack_own_data, a_prices_file_naming_an_item_the_pack_lacks_is_refused_naming_file_and_item) {
    const auto pack = copy_of(own_data, "unknown_item");
    replace_in(pack / "prices.json", "\"kelp\": 7", "\"pepper\": 7");
    const pack_data run(pack);
    EXPECT_NE(run.failure.find("prices.json"), std::string::npos) << run.failure;
    EXPECT_NE(run.failure.find("pepper"), std::string::npos) << run.failure;
}

TEST(pack_own_data, a_species_file_with_a_key_it_does_not_know_is_refused_naming_file_and_key) {
    const auto pack = copy_of(own_data, "bad_species_key");
    replace_in(pack / "species.json", "\"hailable\": true", "\"hailing\": true");
    const pack_data run(pack);
    EXPECT_NE(run.failure.find("species.json"), std::string::npos) << run.failure;
    EXPECT_NE(run.failure.find("hailing"), std::string::npos) << run.failure;
}

TEST(pack_own_data, a_game_json_with_a_rule_the_program_lacks_is_refused_naming_file_and_rule) {
    const auto pack = copy_of(own_data, "bad_rule");
    replace_in(pack / "game.json", "journeys_must_be_paid", "journeys_are_free");
    const pack_data run(pack);
    EXPECT_NE(run.failure.find("game.json"), std::string::npos) << run.failure;
    EXPECT_NE(run.failure.find("journeys_are_free"), std::string::npos) << run.failure;
}

TEST(pack_own_data, a_talk_prices_file_is_refused_naming_file_and_table) {
    const auto pack = copy_of(own_data, "bad_table");
    replace_in(pack / "talk_prices.json", "sedge_cache", "Sedge Cache");
    const pack_data run(pack);
    EXPECT_NE(run.failure.find("talk_prices.json"), std::string::npos) << run.failure;
    EXPECT_NE(run.failure.find("Sedge Cache"), std::string::npos) << run.failure;
}

TEST(pack_own_data, the_files_are_read_in_order_so_prices_need_the_items_read_first) {
    // (Prices come after the items: the pack's list of items is read before them.)
    const auto pack = copy_of(own_data, "no_items");
    fs::remove(pack / "rules/items.json");
    const pack_data run(pack);
    // Without the pack's list the originals' items stand, and "salt" is not one of them.
    EXPECT_NE(run.failure.find("prices.json"), std::string::npos) << run.failure;
}

TEST(pack_own_data, a_pack_on_a_module_of_the_program_is_read_like_any_other) {
    const auto pack = copy_of(own_data, "on_a_module");
    replace_in(pack / "game.toml", "api = 1", "api = 1\nmodule = \"starspeed.other\"");
    const pack_data run(pack);
    ASSERT_TRUE(run.failure.empty()) << run.failure;
    EXPECT_EQ(run.data().species_list.size(), 2u);
    EXPECT_EQ(run.data().prices.size(), 2u);
    EXPECT_TRUE(run.data().rules.journeys_must_be_paid);
    // (And a fault in one stops it by name.)
    replace_in(pack / "species.json", "\"hailable\": true", "\"hailing\": true");
    const pack_data bad(pack);
    EXPECT_NE(bad.failure.find("species.json"), std::string::npos) << bad.failure;
    EXPECT_NE(bad.failure.find("hailing"), std::string::npos) << bad.failure;
}

TEST(pack_own_data, a_modules_own_copy_stands_in_only_for_a_file_the_pack_lacks) {
    const auto pack = copy_of(own_data, "stands_in");
    replace_in(pack / "game.toml", "api = 1", "api = 1\nmodule = \"starspeed.other\"");
    const auto notices_of = [](const pack_data& run) {
        std::string all;
        for (const auto& line : run.host->notices())
            all += line + "\n";
        return all;
    };
    const pack_data has(pack, brings_prices);
    ASSERT_TRUE(has.failure.empty()) << has.failure;
    const int kelp = has.data().items->find("kelp");
    EXPECT_EQ(has.data().prices.at("sedge").buys.at(kelp), 7);
    EXPECT_EQ(notices_of(has).find("prices.json"), std::string::npos);
    fs::remove(pack / "prices.json");
    const pack_data lacks(pack, brings_prices);
    ASSERT_TRUE(lacks.failure.empty()) << lacks.failure;
    EXPECT_EQ(lacks.data().prices.at("sedge").buys.at(kelp), 1);
    EXPECT_NE(notices_of(lacks).find("the pack has no prices.json, so the program's own copy of "
                                     "that file is used"),
              std::string::npos)
        << notices_of(lacks);
    // (A file that is there and is no JSON is never passed over.)
    write(pack / "prices.json", "{\"species\": ");
    const pack_data bad(pack, brings_prices);
    EXPECT_NE(bad.failure.find("prices.json"), std::string::npos) << bad.failure;
}

TEST(pack_own_data, the_prices_of_a_single_system_are_read) {
    const auto pack = copy_of(own_data, "system_prices");
    write_systems(
        pack, R"({"BRINE": {"change": {"buys": {"kelp": -2}}, "price": {"sells": {"salt": 0}}}})");
    const pack_data run(pack);
    ASSERT_TRUE(run.failure.empty()) << run.failure;
    const auto& data = run.data();
    ASSERT_TRUE(data.system_prices.contains("brine"));
    const int kelp = data.items->find("kelp"), salt = data.items->find("salt"),
              fuel = data.items->find("fuel");
    const auto row =
        games::trade::at_system(data.prices.at("sedge"), data.system_prices.at("brine"));
    EXPECT_EQ(row.buys.at(kelp), 5);
    EXPECT_EQ(row.sells.at(salt), 0);
    EXPECT_EQ(row.sells.at(fuel), 2);
}

TEST(pack_own_data, a_change_stays_a_price_and_leaves_what_is_not_traded) {
    games::trade::price_row row(3);
    row.sells = {5, 0, 120};
    games::trade::system_prices here;
    here.sells.change = {{0, -9}, {1, 4}, {2, 30}};
    here.buys.price = {{1, 6}};
    const auto out = games::trade::at_system(row, here);
    EXPECT_EQ(out.sells, (std::vector<std::uint8_t>{1, 0, 127}));
    EXPECT_EQ(out.buys, (std::vector<std::uint8_t>{0, 6, 0}));
}

TEST(pack_own_data, faults_in_the_prices_of_a_system_are_refused_with_plain_words) {
    const auto pack = copy_of(own_data, "bad_system_prices");
    for (
        const auto& [systems, words] :
        {std::pair{R"({"Nowhere": {"change": {"buys": {"kelp": 1}}}})", "no cluster has a system"},
         {R"({"Brine": {"change": {"buys": {"pepper": 1}}}})", "pepper"},
         {R"({"Brine": {}})", "give nothing"},
         {R"({"Brine": {"price": {"buys": {"kelp": 128}}}})", "from 0 to 127"},
         {R"({"Brine": {"change": {"buys": {"kelp": 1}}, "price": {"buys": {"kelp": 3}}}})",
          "give one of them"},
         {R"({"Brine": {"change": {"buys": {"kelp": 1}}}, "brine": {"change": {"buys": {"salt": 1}}}})",
          "brine"}}) {
        write_systems(pack, systems);
        const pack_data run(pack);
        EXPECT_NE(run.failure.find("prices.json"), std::string::npos) << systems << run.failure;
        EXPECT_NE(run.failure.find(words), std::string::npos) << systems << run.failure;
        fs::copy_file(source / own_data / "prices.json", pack / "prices.json",
                      fs::copy_options::overwrite_existing);
    }
}

namespace {

/// A copy of the own-data pack with a conversation for species 2 whose choice runs
/// `trade_special:<table>`, listed in `dialog/talks.json` and named by `[program] conversations`.
fs::path with_conversation(const std::string& name, const std::string& table) {
    const auto pack = copy_of(own_data, name);
    write(pack / "dialog/talks.json",
          R"([{"cluster": 1, "species": 2, "graph": "sedge", "bin": "words/sedge.json", "pan": "sedge"}])");
    write(pack / "dialog/sedge.json",
          R"({"bin": "words/sedge.json", "start": [{"state": "hall"}], "states": {"hall": {"node": 0, "list": [{"text": 0, "target": "hall", "actions": ["trade_special:)" +
              table + R"("]}], "choices": [{"target": "$end"}]}}})");
    write(pack / "words/sedge.json",
          R"({"labels": ["Trade", "Leave"], "nodes": [{"name": "hall", "prose": "Well met.", "right": ["Leave"]}]})");
    replace_in(pack / "game.toml", "subsystems = [\"chart\", \"travel\", \"trade\", \"talks\"]",
               "subsystems = [\"chart\", \"travel\", \"trade\", \"talks\"]\n\n[program]\nconversations = \"talks\"");
    return pack;
}

} // namespace

TEST(pack_own_data, a_conversation_opening_a_table_the_pack_lacks_stops_the_launcher) {
    const pack_data run(with_conversation("table_lacks", "nonesuch"));
    EXPECT_NE(run.failure.find("dialog/sedge.json"), std::string::npos) << run.failure;
    EXPECT_NE(run.failure.find("nonesuch"), std::string::npos) << run.failure;
    EXPECT_NE(run.failure.find("talk_prices.json"), std::string::npos) << run.failure;
}

TEST(pack_own_data, a_conversation_opening_a_table_the_pack_gives_starts) {
    const pack_data run(with_conversation("table_given", "sedge_cache"));
    EXPECT_TRUE(run.failure.empty()) << run.failure;
}

TEST(pack_own_data, a_bare_pack_on_the_common_module_meets_fleets_by_the_flow_with_no_lua) {
    // The pack has travel and species and no script: the flow of a journey is on, with the numbers' defaults.
    const pack_data run(source / own_data);
    ASSERT_TRUE(run.failure.empty()) << run.failure;
    EXPECT_TRUE(run.data().rules.journey_meetings);
    const auto* const table = run.data().encounters_of(1);
    ASSERT_NE(table, nullptr);
    EXPECT_EQ(table->leg_length, 60);
    EXPECT_EQ(table->meeting_seconds, 10);
    EXPECT_EQ(table->meet_one_in, 3);
    // With no table in the pack nobody is met.
    const auto none = copy_of(own_data, "no_table");
    fs::remove(none / "encounters.json");
    const pack_data bare(none);
    ASSERT_TRUE(bare.failure.empty()) << bare.failure;
    EXPECT_TRUE(bare.data().rules.journey_meetings);
    EXPECT_EQ(bare.data().encounters_of(1), nullptr);
}

TEST(pack_own_data, a_pack_may_turn_the_flow_off_and_a_pack_on_a_module_of_the_program_has_it_off) {
    const auto off = copy_of(own_data, "flow_off");
    write(off / "game.json", R"({"rules": {"journey_meetings": false}})");
    const pack_data run(off);
    ASSERT_TRUE(run.failure.empty()) << run.failure;
    EXPECT_FALSE(run.data().rules.journey_meetings);
    const auto pack = copy_of(own_data, "flow_on_a_module");
    replace_in(pack / "game.toml", "api = 1", "api = 1\nmodule = \"starspeed.other\"");
    const pack_data other(pack);
    ASSERT_TRUE(other.failure.empty()) << other.failure;
    EXPECT_FALSE(other.data().rules.journey_meetings);
}

TEST(pack_own_data, a_pack_on_the_common_module_names_its_views_unless_its_game_json_says_not) {
    const pack_data run(source / own_data);
    ASSERT_TRUE(run.failure.empty()) << run.failure;
    EXPECT_TRUE(run.data().rules.view_label);
    const auto off = copy_of(own_data, "view_label_off");
    write(off / "game.json", R"({"rules": {"view_label": false}})");
    const pack_data quiet(off);
    ASSERT_TRUE(quiet.failure.empty()) << quiet.failure;
    EXPECT_FALSE(quiet.data().rules.view_label);
    EXPECT_TRUE(quiet.data().rules.journey_meetings) << "the other rules stay";
    const auto pack = copy_of(own_data, "view_label_on_a_module");
    replace_in(pack / "game.toml", "api = 1", "api = 1\nmodule = \"starspeed.other\"");
    const pack_data other(pack);
    ASSERT_TRUE(other.failure.empty()) << other.failure;
    EXPECT_FALSE(other.data().rules.view_label);
}

TEST(pack_own_data, a_pack_may_turn_the_scanner_off_in_a_meeting_held_in_the_drive) {
    // (Left alone the target's display shows one of the fleet's ships turning while the ship is met in the drive.)
    const pack_data run(source / own_data);
    ASSERT_TRUE(run.failure.empty()) << run.failure;
    EXPECT_FALSE(run.data().rules.meeting_scanner_off);
    const auto off = copy_of(own_data, "scanner_off");
    write(off / "game.json", R"({"rules": {"meeting_scanner_off": true}})");
    const pack_data quiet(off);
    ASSERT_TRUE(quiet.failure.empty()) << quiet.failure;
    EXPECT_TRUE(quiet.data().rules.meeting_scanner_off);
    EXPECT_TRUE(quiet.data().rules.journey_meetings) << "the flow stays on";
}
