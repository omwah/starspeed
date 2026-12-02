// The description of a game's speakers (how they are numbered and what each keeps, by name with a
// range): the original games' equals the constants it replaces, a game's own file is read as the
// schema says, and a game with other counts and fields gets its attack rules, starting records and
// variables by name.
#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/species.h"
#include "games/common/campaign/travel.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/species_layout.h"
#include "games/common/pack/pack_game.h"
#include "games/common/world/species_ids.h"
#include "games/common/world/world_fields.h"
#include "games/originals/originals.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace {

using namespace starspeed;
namespace common = games::common;
namespace hooks = games::hooks;

/// A game's own species and fields: three aliens and three fields, one of them a count to 200.
const char* const own_fields =
    R"({"aliens": 3, "fields": {"grievance": {"min": 0, "max": 24}, "treaty": {"min": 0, "max": 1},
        "debt": {"min": -50, "max": 200}}})";

/// A game's data with the file of species' fields read.
hooks::game_data own_data(std::string_view text = own_fields) {
    hooks::game_data data;
    const auto added = common::add_game_data(data, common::species_fields_file, text);
    EXPECT_TRUE(added) << (added ? "" : added.error().message);
    return data;
}

/// Reads a file into data and says what it said if it was refused ("" if it was read).
std::string refusal(hooks::game_data& data, std::string_view file, std::string_view text) {
    const auto added = common::add_game_data(data, file, text);
    return added ? "" : added.error().message;
}

std::filesystem::path fresh_dir(const char* name) {
    const auto dir = starspeed::test_files::temp_root() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

} // namespace

TEST(species_layout, the_original_games_is_the_constants_it_replaces_field_for_field) {
    const auto original = hooks::species_layout::original();
    EXPECT_TRUE(original.positional);
    EXPECT_EQ(original.player, games::player_species);
    EXPECT_EQ(original.player, 1);
    EXPECT_EQ(original.first_alien, games::first_alien_species);
    EXPECT_EQ(original.first_alien, 2);
    EXPECT_EQ(original.record_size, common::record_size);
    EXPECT_EQ(original.record_size, 29u);
    EXPECT_EQ(original.row_size, common::row_size);
    EXPECT_EQ(original.row_size, 23u);
    EXPECT_EQ(original.last_species(), common::last_record_species);
    EXPECT_EQ(static_cast<std::size_t>(original.aliens), games::second_game_aliens);
    // The fields stand where the program has them: the standing at 1, the treaty at 8, the
    // meeting at 10; each is named as the world's variables name it.
    ASSERT_NE(original.field("standing"), nullptr);
    EXPECT_EQ(original.field("standing")->offset, 1u);
    EXPECT_EQ(original.field("treaty")->offset, 8u);
    EXPECT_EQ(original.field("met")->offset, 10u);
    EXPECT_EQ(original.field("nothing"), nullptr);
    for (const auto& f : original.fields) {
        EXPECT_LT(f.offset, original.record_size);
        EXPECT_EQ(common::species_field(5, f.offset), "species.5." + f.name) << f.name;
        EXPECT_EQ(original.variable(5, f.offset), common::species_field(5, f.offset));
        EXPECT_EQ(original.field_at(f.offset), &f);
    }
    // (The standing is kept between 1 and 24.)
    EXPECT_EQ(original.clamped("standing", 99), 24);
    EXPECT_EQ(original.clamped("standing", -3), 1);
    EXPECT_EQ(original.clamped("nothing", 99), 99);
}

TEST(species_layout, a_field_named_in_code_is_the_variable_the_originals_keep_it_in) {
    // The treaty and the meeting, which the campaign reads by name, are the bytes at 8 and 10.
    const auto original = hooks::species_layout::original();
    for (int species = original.first_alien; species <= original.last_species(); ++species) {
        EXPECT_EQ(hooks::species_layout::named(species, "treaty"),
                  original.variable(species, original.field("treaty")->offset));
        EXPECT_EQ(hooks::species_layout::named(species, "met"), common::species_field(species, 10));
    }
    // A declared game keeps a field of that name the same way.
    const auto data = own_data();
    EXPECT_EQ(hooks::species_layout::named(3, "treaty"),
              data.layout.variable(3, data.layout.field("treaty")->offset));
}

TEST(species_layout, a_game_without_a_file_has_the_originals_and_so_do_both_original_games) {
    const hooks::game_data none;
    EXPECT_EQ(none.layout, hooks::species_layout::original());
    for (const auto module : {"starspeed.lightspeed", "starspeed.hyperspeed"}) {
        const auto data = common::shipped_game_data(module);
        ASSERT_TRUE(data) << data.error().message;
        auto layout = data->layout;
        // (What differs is the names of the saved game's variables, which are the games' own data.)
        EXPECT_FALSE(layout.saved_variables.empty()) << module;
        layout.saved_variables.clear();
        EXPECT_EQ(layout, hooks::species_layout::original()) << module;
    }
}

TEST(species_layout, the_names_of_the_saved_games_variables_are_part_of_the_description) {
    const auto data = common::shipped_game_data("starspeed.lightspeed");
    ASSERT_TRUE(data);
    EXPECT_EQ(data->layout.saved_variables.at("byte_b"), "fel_stage");
    hooks::game_data other;
    EXPECT_EQ(
        refusal(other, "game.json",
                R"({"program": {"saved_variables": {"byte_b": "first", "long_a": "second"}}})"),
        "");
    EXPECT_EQ(other.layout.saved_variables.at("byte_b"), "first");
    EXPECT_EQ(other.layout.saved_variables.at("long_a"), "second");
    EXPECT_NE(refusal(other, "game.json", R"({"program": {"saved_variables": {"byte_z": "x"}}})"),
              "");
}

TEST(species_layout, a_games_own_file_declares_the_aliens_and_the_fields_by_name) {
    const auto data = own_data();
    const auto& l = data.layout;
    EXPECT_FALSE(l.positional);
    EXPECT_EQ(l.aliens, 3);
    EXPECT_EQ(l.last_species(), 4);
    EXPECT_TRUE(l.is_alien(2));
    EXPECT_TRUE(l.is_alien(4));
    EXPECT_FALSE(l.is_alien(5));
    EXPECT_FALSE(l.is_alien(1));
    ASSERT_EQ(l.fields.size(), 3u);
    ASSERT_NE(l.field("debt"), nullptr);
    EXPECT_EQ(l.field("debt")->least, -50);
    EXPECT_EQ(l.field("debt")->most, 200);
    // A declared game has no positions: a variable is named by species and field.
    EXPECT_EQ(l.variable(3, l.field("treaty")->offset), "species.3.treaty");
    EXPECT_EQ(l.variable(2, l.field("debt")->offset), "species.2.debt");
    EXPECT_EQ(l.clamped("debt", 900), 200);
    EXPECT_EQ(l.clamped("debt", -900), -50);
    EXPECT_EQ(l.clamped("treaty", 5), 1);
    EXPECT_EQ(l.record_size, 0u);
    EXPECT_EQ(l.row_size, 0u);
}

TEST(species_layout, a_bad_file_is_refused_naming_the_file_and_the_place_and_changes_nothing) {
    const std::vector<std::pair<std::string, std::string>> bad{
        {R"([])", "must be an object"},
        {R"({"fields": {"a": {"min": 0, "max": 1}}})", "aliens"}, // no aliens
        {R"({"aliens": 3})", "fields"},                           // no fields
        {R"({"aliens": 0, "fields": {"a": {"min": 0, "max": 1}}})", "aliens"},
        {R"({"aliens": 65, "fields": {"a": {"min": 0, "max": 1}}})", "aliens"},
        {R"({"aliens": "3", "fields": {"a": {"min": 0, "max": 1}}})", "aliens"},
        {R"({"aliens": 3.5, "fields": {"a": {"min": 0, "max": 1}}})", "aliens"},
        {R"({"aliens": 3, "fields": {}})", "fields"},
        {R"({"aliens": 3, "fields": []})", "fields"},
        {R"({"aliens": 3, "fields": {"Big": {"min": 0, "max": 1}}})", "small letters"},
        {R"({"aliens": 3, "fields": {"a": {"min": 0}}})", "max"},
        {R"({"aliens": 3, "fields": {"a": {"min": 0, "max": 1, "step": 2}}})", "step"},
        {R"({"aliens": 3, "fields": {"a": {"min": 5, "max": 1}}})", "above"},
        {R"({"aliens": 3, "fields": {"a": {"min": -32769, "max": 1}}})", "a.min"},
        {R"({"aliens": 3, "fields": {"a": {"min": 0, "max": 32768}}})", "a.max"},
        {R"({"aliens": 3, "fields": {"a": {"min": 0, "max": true}}})", "a.max"},
        {R"({"aliens": 3, "fields": {"a": {"min": 0, "max": 1}}, "extra": 1})", "extra"},
        {R"({"aliens": 3, "fields": {"a": {"min": 0, "max": 1}}, "saved_variables": {"x": "y"}})",
         "saved_variables"},
    };
    for (const auto& [text, place] : bad) {
        hooks::game_data data;
        const auto before = data.layout;
        const auto why = refusal(data, common::species_fields_file, text);
        EXPECT_NE(why.find("rules/species_fields.json"), std::string::npos) << text << ": " << why;
        EXPECT_NE(why.find(place), std::string::npos) << text << ": " << why;
        EXPECT_EQ(data.layout, before) << text;
    }
    // More fields than the reader holds.
    std::string many = R"({"aliens": 3, "fields": {)";
    for (std::size_t i = 0; i <= hooks::species_layout::most_declared_fields; ++i)
        many += (i ? "," : "") + std::string("\"f") + std::to_string(i) +
                "\": {\"min\": 0, \"max\": 1}";
    many += "}}";
    hooks::game_data data;
    EXPECT_NE(refusal(data, common::species_fields_file, many), "");
    // The most it holds is read.
    EXPECT_EQ(refusal(data, common::species_fields_file,
                      R"({"aliens": 64, "fields": {"a": {"min": 0, "max": 1}}})"),
              "");
    // A file too long to be one.
    EXPECT_NE(refusal(data, common::species_fields_file, std::string(70000, ' ')), "");
}

TEST(species_layout, the_file_comes_before_the_species_and_a_mod_cannot_give_it) {
    hooks::game_data data;
    ASSERT_EQ(refusal(data, "species.json", R"({"species": [{"number": 2, "name": "first"}]})"),
              "");
    EXPECT_NE(refusal(data, common::species_fields_file, own_fields), "");
    EXPECT_TRUE(data.layout.positional);
    hooks::game_data other = own_data();
    const auto refused = common::add_mod_data(other, common::species_fields_file, own_fields);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("a mod cannot"), std::string::npos);
}

TEST(species_layout, species_are_numbered_within_the_aliens_the_layout_has_room_for) {
    auto data = own_data();
    EXPECT_EQ(refusal(data, "species.json", R"({"species": [{"number": 4, "name": "last"}]})"), "");
    EXPECT_NE(refusal(data, "species.json", R"({"species": [{"number": 5, "name": "past"}]})"), "");
    // The originals' layout has room to 30.
    hooks::game_data original;
    EXPECT_EQ(refusal(original, "species.json", R"({"species": [{"number": 30, "name": "last"}]})"),
              "");
    EXPECT_NE(refusal(original, "species.json", R"({"species": [{"number": 31, "name": "past"}]})"),
              "");
    // Encounters name only species the layout has.
    EXPECT_EQ(
        refusal(
            data, "encounters.json",
            R"({"clusters": {"1": {"meet_one_in": 2, "pick_modulus": 10, "near_from": 5, "near_radius": 9,
          "ranges": [{"low": 0, "high": 5, "species": 4}]}}})"),
        "");
    EXPECT_NE(
        refusal(
            data, "encounters.json",
            R"({"clusters": {"2": {"meet_one_in": 2, "pick_modulus": 10, "near_from": 5, "near_radius": 9,
          "ranges": [{"low": 0, "high": 5, "species": 5}]}}})"),
        "");
}

TEST(species_layout, an_attack_rule_names_a_field_and_a_declared_game_has_no_other_way) {
    auto data = own_data();
    ASSERT_EQ(refusal(data, "species.json", R"({"species": [{"number": 2, "name": "wary", "attacks":
        {"1": {"what": "standing", "field": "debt", "test": "above", "value": 150}}}]})"),
              "");
    const auto& rule = data.traits(2)->attacks.at(1);
    EXPECT_EQ(rule.offset, data.layout.field("debt")->offset);
    EXPECT_TRUE(rule.whole_values);
    EXPECT_EQ(rule.value, 150); // (past a signed byte: the field's own range, to 200)
    for (const char* text : {
             // no field, an offset, both, a name that is no field, a value past the field's range
             R"({"what": "standing", "value": 1})",
             R"({"what": "standing", "offset": 1, "value": 1})",
             R"({"what": "standing", "field": "grievance", "offset": 1, "value": 1})",
             R"({"what": "standing", "field": "nothing", "value": 1})",
             R"({"what": "standing", "field": 7, "value": 1})",
             R"({"what": "standing", "field": "grievance", "value": 25})",
             R"({"what": "standing", "field": "debt", "value": -51})",
         }) {
        const auto why = refusal(
            data, "clusters.json",
            std::string(R"({"clusters": [{"number": 1, "unlisted_attacks": )") + text + "}]}");
        EXPECT_NE(why, "") << text;
    }
    // The originals' layout takes a field's name too, and has the byte it stands at.
    hooks::game_data original;
    ASSERT_EQ(
        refusal(original, "species.json", R"({"species": [{"number": 2, "name": "wary", "attacks":
        {"1": {"what": "standing", "field": "treaty", "value": 1}}}]})"),
        "");
    EXPECT_EQ(original.traits(2)->attacks.at(1).offset, 8u);
    EXPECT_FALSE(original.traits(2)->attacks.at(1).whole_values);
    ASSERT_EQ(
        refusal(original, "species.json", R"({"species": [{"number": 3, "name": "old", "attacks":
        {"1": {"what": "standing", "offset": 8, "value": 1}}}]})"),
        "");
    EXPECT_EQ(original.traits(3)->attacks.at(1).offset, 8u);
    EXPECT_NE(
        refusal(original, "species.json", R"({"species": [{"number": 4, "name": "bad", "attacks":
        {"1": {"what": "standing", "field": "nothing", "value": 1}}}]})"),
        "");
}

TEST(species_layout, a_rule_by_a_field_of_the_originals_takes_the_values_a_signed_byte_can_match) {
    const auto read = [](const char* value) {
        hooks::game_data original;
        return refusal(original, "species.json",
                       std::string(R"({"species": [{"number": 2, "name": "wary", "attacks":
            {"1": {"what": "standing", "field": "treaty", "value": )") +
                           value + "}}}]}");
    };
    EXPECT_EQ(read("127"), "");
    EXPECT_EQ(read("-128"), "");
    EXPECT_NE(read("128"),
              ""); // (a byte of 128 or more reads as a negative one: it would never match)
    EXPECT_NE(read("255"), "");
    EXPECT_NE(read("-129"), "");
}

TEST(species_layout, a_rule_of_a_declared_field_reads_the_whole_number_and_a_byte_is_still_signed) {
    common::attack_rule rule;
    rule.what = common::attack_rule::kind::standing;
    rule.test = common::attack_rule::compare::above;
    rule.value = 150;
    rule.offset = 0;
    const auto standing = [](int, unsigned) { return 200; };
    const auto random = [] { return 0; };
    // 200 read as a byte is -56; read whole it is above 150.
    EXPECT_FALSE(common::species_attacks(rule, 2, standing, random));
    rule.whole_values = true;
    EXPECT_TRUE(common::species_attacks(rule, 2, standing, random));
}

TEST(species_layout,
     a_starting_record_names_its_fields_in_a_declared_game_and_keeps_bytes_in_the_originals) {
    auto data = own_data();
    ASSERT_EQ(
        refusal(
            data, "species.json",
            R"({"species": [{"number": 2, "name": "a", "starting_record": {"grievance": 3, "debt": 150}}]})"),
        "");
    const auto& record = data.traits(2)->starting_record;
    EXPECT_EQ(record.at(static_cast<int>(data.layout.field("grievance")->offset)), 3);
    EXPECT_EQ(record.at(static_cast<int>(data.layout.field("debt")->offset)), 150);
    for (const char* text :
         {R"({"nothing": 1})", R"({"grievance": 25})", R"({"debt": -51})", R"({"1": 1})"})
        EXPECT_NE(
            refusal(data, "species.json",
                    std::string(R"({"species": [{"number": 3, "name": "b", "starting_record": )") +
                        text + "}]}"),
            "")
            << text;
    hooks::game_data original;
    ASSERT_EQ(
        refusal(
            original, "species.json",
            R"({"species": [{"number": 2, "name": "a", "starting_record": {"1": 3, "treaty": 1, "28": 7}}]})"),
        "");
    const auto& bytes = original.traits(2)->starting_record;
    EXPECT_EQ(bytes.at(1), 3);
    EXPECT_EQ(bytes.at(8), 1);
    EXPECT_EQ(bytes.at(28), 7);
    EXPECT_NE(refusal(original, "species.json",
                      R"({"species": [{"number": 3, "name": "b", "starting_record": {"29": 1}}]})"),
              "");
}

TEST(species_layout,
     a_game_with_its_own_rules_must_describe_its_species_or_is_refused_naming_the_file) {
    const auto dir = fresh_dir("starspeed_species_fields_test");
    std::filesystem::create_directories(dir / "rules");
    std::ofstream(dir / "game.toml") << "id = \"p\"\nname = \"P\"\napi = 1\n";
    const auto file = dir / "rules" / "species_fields.json";
    const auto read = [&](bool own_rules) {
        vfs::vfs files;
        auto source = vfs::directory_source::open(dir.string());
        EXPECT_TRUE(source);
        files.mount("pack", std::move(*source));
        hooks::game_data data;
        data.program.own_rules = own_rules;
        auto result = games::pack::read_pack_species_fields(files, data);
        return std::pair{result, data.layout};
    };
    auto [no_file, same] = read(true);
    ASSERT_FALSE(no_file);
    EXPECT_NE(no_file.error().message.find("rules/species_fields.json"), std::string::npos);
    EXPECT_TRUE(read(false).first); // (a game without own rules has the originals' records)
    EXPECT_EQ(read(false).second, hooks::species_layout::original());
    std::ofstream(file) << own_fields;
    for (const bool own : {true, false}) {
        const auto [ok, layout] = read(own);
        ASSERT_TRUE(ok) << ok.error().message;
        EXPECT_FALSE(layout.positional);
        EXPECT_EQ(layout.aliens, 3);
    }
    std::ofstream(file) << R"({"aliens": 3})";
    const auto [broken, ignored] = read(false);
    ASSERT_FALSE(broken);
    EXPECT_NE(broken.error().message.find("rules/species_fields.json"), std::string::npos);
}

TEST(species_layout, the_schema_names_the_keys_and_bounds_the_reader_has) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) +
                     "/docs/modding/schemas/species_fields.schema.json");
    ASSERT_TRUE(in.good());
    const auto schema = nlohmann::json::parse(in);
    EXPECT_FALSE(schema.at("additionalProperties").get<bool>());
    EXPECT_EQ(schema.at("properties").at("aliens").at("maximum").get<int>(),
              hooks::species_layout::most_declared_aliens);
    EXPECT_EQ(schema.at("properties").at("fields").at("maxProperties").get<std::size_t>(),
              hooks::species_layout::most_declared_fields);
    const auto& range = schema.at("properties").at("fields").at("additionalProperties");
    EXPECT_EQ(range.at("properties").at("min").at("minimum").get<int>(), -32768);
    EXPECT_EQ(range.at("properties").at("max").at("maximum").get<int>(), 32767);
    EXPECT_EQ(schema.at("properties").size(), 3u);
}

TEST(species_layout,
     an_outcome_moves_the_standing_where_a_declared_layout_keeps_it_within_its_range) {
    const auto data =
        own_data(); // (fields by place, as the file's keys sort: debt 0, grievance 1, treaty 2)
    std::map<std::string, std::int64_t> vars;
    common::species_bytes bytes(vars);
    games::combat::outcome_effect effect;
    effect.standing = 5;
    common::apply_outcome(bytes, vars, 3, effect, &data.layout);
    // The second field is kept by name and held to its own range (0 to 24), not as a byte.
    EXPECT_EQ(vars.at("species.3.grievance"), 5);
    EXPECT_EQ(vars.count(common::species_field(3, 1)), 0u);
    effect.standing = 30;
    common::apply_outcome(bytes, vars, 3, effect, &data.layout);
    EXPECT_EQ(vars.at("species.3.grievance"), 24);
    effect.standing = -90;
    common::apply_outcome(bytes, vars, 3, effect, &data.layout);
    EXPECT_EQ(vars.at("species.3.grievance"), 0);
    // A number the layout has no room for is left alone.
    effect.standing = 1;
    common::apply_outcome(bytes, vars, 9, effect, &data.layout);
    EXPECT_EQ(vars.count("species.9.grievance"), 0u);
}
