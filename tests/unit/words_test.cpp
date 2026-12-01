// The game's words in JSON, and the changes mods make to them.
#include "games/common/supply/words_json.h"

#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <sstream>
#include <string>

namespace {

using namespace starspeed;
using nlohmann::json;

vfs::vfs with_mods(std::initializer_list<std::pair<const char*, const char*>> mods) {
    vfs::vfs files;
    for (const auto& [name, text] : mods) {
        auto source = std::make_unique<vfs::memory_source>();
        source->add("content/fight_words.json", text);
        files.mount(std::string("mod:") + name, std::move(source));
    }
    return files;
}

std::string read_schema(const std::string& family) {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/docs/modding/schemas/" + family +
                     ".schema.json");
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

// Every name the form has, and nothing else, is a property of the schema (as far as the form
// shows).
void expect_same_names(const json& form, const json& schema, const std::string& at) {
    if (!form.is_object())
        return;
    const auto& properties = schema.at("properties");
    for (const auto& [key, value] : form.items()) {
        ASSERT_TRUE(properties.contains(key)) << at << "." << key << " is not in the schema";
        if (properties.at(key).contains("properties"))
            expect_same_names(value, properties.at(key), at + "." + key);
    }
    for (const auto& [key, value] : properties.items())
        EXPECT_TRUE(form.contains(key)) << at << "." << key << " is only in the schema";
}

} // namespace

TEST(game_words, a_mod_changes_what_it_names_and_nothing_else) {
    auto files =
        with_mods({{"words", R"({"surrender": "We yield.", "demand": {"met": "Thanks."}})"}});
    games::supply::fight_words words;
    words.surrender = "old";
    words.demand.refused = "no";
    words.demand.met = "ok";
    words.fleet_gone = "gone";
    ASSERT_TRUE(games::supply::apply_word_changes(files, words));
    EXPECT_EQ(words.surrender, "We yield.");
    EXPECT_EQ(words.demand.met, "Thanks.");
    EXPECT_EQ(words.demand.refused, "no");
    EXPECT_EQ(words.fleet_gone, "gone");
}

TEST(game_words, later_mods_change_what_earlier_ones_did_and_a_list_is_given_whole) {
    auto files = with_mods({{"first", R"({"surrender": "A", "salvage": [1, 2, 3]})"},
                            {"second", R"({"surrender": "B", "salvage": [9, 8, 7, 6]})"}});
    games::supply::fight_words words;
    ASSERT_TRUE(games::supply::apply_word_changes(files, words));
    EXPECT_EQ(words.surrender, "B");
    EXPECT_EQ(words.salvage, (std::vector<std::uint8_t>{9, 8, 7, 6}));
}

TEST(game_words, a_game_without_mods_keeps_its_words) {
    vfs::vfs files;
    games::supply::fight_words words;
    words.surrender = "kept";
    ASSERT_TRUE(games::supply::apply_word_changes(files, words));
    EXPECT_EQ(words.surrender, "kept");
}

TEST(game_words, a_change_to_something_there_is_not_is_refused_naming_the_mod_and_the_word) {
    auto files = with_mods({{"words", R"({"demand": {"gift": "x"}})"}});
    games::supply::fight_words words;
    const auto result = games::supply::apply_word_changes(files, words);
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().message.find("mod:words"), std::string::npos);
    EXPECT_NE(result.error().message.find("demand.gift"), std::string::npos);
}

TEST(game_words, a_value_of_another_kind_a_null_and_a_text_that_is_not_json_are_refused) {
    for (const char* text : {R"({"surrender": 5})", R"({"surrender": null})", R"({"salvage": "x"})",
                             R"({"surrender": )", R"([1])"}) {
        auto files = with_mods({{"words", text}});
        games::supply::fight_words words;
        EXPECT_FALSE(games::supply::apply_word_changes(files, words)) << text;
    }
}

TEST(game_words, a_list_whose_items_are_wrong_is_refused) {
    auto files = with_mods({{"words", R"({"salvage": ["a"]})"}});
    games::supply::fight_words words;
    EXPECT_FALSE(games::supply::apply_word_changes(files, words));
}

TEST(game_words, a_line_that_is_absent_may_be_given) {
    auto files = with_mods(
        {{"words",
          R"({"from_the_hail": {"lines": ["a", "b", "c", "d"], "second_refusal": "e"}})"}});
    games::supply::fight_words words;
    ASSERT_FALSE(words.from_the_hail);
    ASSERT_TRUE(games::supply::apply_word_changes(files, words));
    ASSERT_TRUE(words.from_the_hail);
    EXPECT_EQ(words.from_the_hail->lines[3], "d");
    EXPECT_EQ(words.from_the_hail->second_refusal, "e");
}

TEST(game_words, the_schemas_name_what_the_forms_have) {
    expect_same_names(games::supply::words_to_json(games::supply::fight_words{}),
                      json::parse(read_schema("fight_words")), "fight_words");
    expect_same_names(games::supply::words_to_json(games::supply::world_names{}),
                      json::parse(read_schema("world_names")), "world_names");
    expect_same_names(games::supply::words_to_json(games::supply::screen_words{}),
                      json::parse(read_schema("screen_words")), "screen_words");
}

TEST(game_words, a_list_may_not_be_shorter_and_its_items_are_of_the_kind_and_size_the_table_has) {
    for (const char* text :
         {R"({"salvage": []})", R"({"salvage": [300, 1, 2, 3, 4, 5, 6, 7]})",
          R"({"salvage": [-1, 1, 2, 3, 4, 5, 6, 7]})", R"({"salvage": [1.5, 1, 2, 3, 4, 5, 6, 7]})",
          R"({"salvage": [1e30, 1, 2, 3, 4, 5, 6, 7]})"}) {
        auto files = with_mods({{"words", text}});
        games::supply::fight_words words;
        words.salvage = {1, 2, 3, 4, 5, 6, 7, 8};
        const auto result = games::supply::apply_word_changes(files, words);
        EXPECT_FALSE(result) << text;
        if (!result)
            EXPECT_NE(result.error().message.find("mod:words"), std::string::npos) << text;
    }
    auto files = with_mods({{"words", R"({"salvage": [9, 1, 2, 3, 4, 5, 6, 7, 8, 9]})"}});
    games::supply::fight_words words;
    words.salvage = {1, 2, 3, 4, 5, 6, 7, 8};
    ASSERT_TRUE(games::supply::apply_word_changes(files, words));
    EXPECT_EQ(words.salvage.size(), 10u);
}

TEST(game_words, a_wrong_item_in_a_list_or_under_an_absent_line_is_refused_naming_the_mod) {
    {
        auto files = with_mods({{"words", R"({"former_name": "x"})"}});
        games::supply::fight_words words;
        EXPECT_TRUE(games::supply::apply_word_changes(files, words));
    }
    auto files = with_mods(
        {{"words", R"({"from_the_hail": {"lines": [1, 2, 3, 4], "second_refusal": "e"}})"}});
    games::supply::fight_words words;
    const auto result = games::supply::apply_word_changes(files, words);
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().message.find("mod:words"), std::string::npos);
}
