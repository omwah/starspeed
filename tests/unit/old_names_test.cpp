#include "ext/mod_discovery.h"
#include "games/common/combat/ship_stats.h"
#include "games/common/dialog/dialog.h"
#include "games/common/old_names.h"
#include "games/common/world/components.h"
#include "games/common/world/world_save.h"
#include "games/originals/combat/original_species.h"
#include "save/save.h"
#include "temp_root.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>

using namespace starspeed;
namespace old_names = games::old_names;
using nlohmann::json;

TEST(old_names, the_word_is_changed_only_where_it_stands_by_itself) {
    EXPECT_EQ(old_names::renamed("race.3.standing"), "species.3.standing");
    EXPECT_EQ(old_names::renamed("zor_talk.named_race"), "zor_talk.named_species");
    EXPECT_EQ(old_names::renamed("insert_race"), "insert_species");
    EXPECT_EQ(old_names::renamed("race_names"), "species_names");
    EXPECT_EQ(old_names::renamed("hs_races"), "hs_species");
    EXPECT_EQ(old_names::renamed("trace.brace.racer"), "trace.brace.racer");
}

TEST(old_names, a_saved_game_of_the_first_format_is_given_the_new_names) {
    auto saved = json::parse(R"({"format": "starspeed-save", "version": 1, "game": "g",
        "about": {"race_names": ["A"], "resource_goal": 2},
        "entities": [
          {"star_system_info": {"name": "N", "x": 1, "y": 2, "z": 3, "race": 5, "kind": 0,
             "header_reserved": [0,0,0,0], "header_fields": [0,0,0], "trailer": [0,0,0,0,0,0]}},
          {"variables": {"race.3.standing": 4, "score.total": 7}}]})");
    old_names::convert_version_1_save(saved);
    EXPECT_EQ(saved["about"]["species_names"], json::array({"A"}));
    EXPECT_FALSE(saved["about"].contains("race_names"));

    entt::registry loaded;
    const auto header = save::read_save(saved, games::world_serializers(), loaded);
    ASSERT_TRUE(header) << header.error().message;
    int found = 0;
    for (const auto e : loaded.view<games::star_system_info>())
        found += loaded.get<games::star_system_info>(e).species == 5;
    for (const auto e : loaded.view<games::variables>()) {
        const auto& values = loaded.get<games::variables>(e).values;
        found += values.at("species.3.standing") == 4 && values.at("score.total") == 7 && values.size() == 2;
    }
    EXPECT_EQ(found, 2);
}

TEST(old_names, a_graph_using_an_old_name_is_refused) {
    const auto graph = [](const std::string& extra) {
        return json::parse(R"({"bin": "X.BIN", "start": [{"state": "a"}],
            "states": {"a": {"say": 0}}, )" + extra + "}");
    };
    for (const auto& extra : {R"("on_end": [{"effects": [{"var": "race.3.treaty", "set": 1}]}])",
                              R"("derived": {"x": {"of": "race.3.standing"}})", R"("insert_race": {"1": "a_var"})"}) {
        const auto parsed = games::dialog::parse_conversation(graph(extra));
        ASSERT_FALSE(parsed) << extra;
        EXPECT_NE(parsed.error().message.find("is now"), std::string::npos) << parsed.error().message;
    }
}

TEST(old_names, a_stats_change_naming_an_old_species_says_its_new_name) {
    const auto changed = games::combat::original_stats_book().with(R"({"second_race": {}})");
    ASSERT_FALSE(changed);
    EXPECT_NE(changed.error().message.find("second_species"), std::string::npos) << changed.error().message;
}

TEST(old_names, a_mod_holding_a_renamed_file_is_refused) {
    namespace fs = std::filesystem;
    const auto dir = starspeed::test_files::temp_root() / "starspeed_old_names_test";
    fs::remove_all(dir);
    fs::create_directories(dir / "old" / "dialog");
    std::ofstream(dir / "old" / "mod.toml")
        << "id = \"old\"\nversion = \"1\"\nkind = \"data\"\napi = 1\n";
    std::ofstream(dir / "old" / "dialog" / "races.json") << "[]";
    const auto mounted = ext::find_player_mods(dir, std::nullopt, old_names::files);
    ASSERT_FALSE(mounted);
    for (const char* part : {"'old'", "dialog/races.json", "dialog/species.json"})
        EXPECT_NE(mounted.error().message.find(part), std::string::npos) << mounted.error().message;
    fs::remove_all(dir);
}

TEST(old_names, a_conversations_text_that_is_a_former_name_is_words_not_a_name) {
    // ('race' is a former name, now 'species': a text compared or set may be the word all the
    // same; a key or another string still may not.)
    for (const char* words : {"race", "drag_race", "horse-race"}) {
        const std::string text =
            std::string(
                R"({"bin":"x","start":[{"when":[{"var":"story.sport","op":"==","value":")") +
            words + R"("}],"state":"a"}],"states":{"a":{"node":0,"continue":"$end",)" +
            R"("on_enter":[{"var":"story.last","set":")" + words + R"("}]}}})";
        const auto parsed = games::dialog::parse_conversation(json::parse(text));
        EXPECT_TRUE(parsed) << words << ": " << parsed.error().message;
    }
    EXPECT_FALSE(games::dialog::parse_conversation(json::parse(
        R"({"bin":"x","start":[{"state":"a"}],"states":{"a":{"node":0,"continue":"$end","actions":["race"]}}})")));
}
