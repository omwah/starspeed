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

TEST(game_words, a_game_that_gives_no_view_words_has_the_directions_and_may_say_its_own) {
    const games::supply::fight_words words;
    EXPECT_EQ(words.view_fore, "FORE");
    EXPECT_EQ(words.view_starboard, "STARBOARD");
    EXPECT_EQ(words.view_aft, "AFT");
    EXPECT_EQ(words.view_port, "PORT");
    EXPECT_EQ(words.view_turret, "TURRET");
    // (A game's file that leaves them out keeps them; a mod may change one, or empty it.)
    auto files = with_mods({{"words", R"({"surrender": "We yield."})"}});
    games::supply::fight_words kept;
    ASSERT_TRUE(games::supply::apply_word_changes(files, kept));
    EXPECT_EQ(kept.view_aft, "AFT");
    auto changed = with_mods({{"words", R"({"view_aft": "ASTERN", "view_turret": ""})"}});
    games::supply::fight_words said;
    ASSERT_TRUE(games::supply::apply_word_changes(changed, said));
    EXPECT_EQ(said.view_aft, "ASTERN");
    EXPECT_EQ(said.view_turret, "");
    EXPECT_EQ(said.view_fore, "FORE");
    auto wrong = with_mods({{"words", R"({"view_port": 3})"}});
    games::supply::fight_words refused;
    EXPECT_FALSE(games::supply::apply_word_changes(wrong, refused));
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
        if (!result) {
            EXPECT_NE(result.error().message.find("mod:words"), std::string::npos) << text;
        }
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

namespace {

/// A mod that changes the screens' words with `text`.
vfs::vfs with_screen_words(const char* text) {
    vfs::vfs files;
    auto source = std::make_unique<vfs::memory_source>();
    source->add("content/screen_words.json", text);
    files.mount("mod:screens", std::move(source));
    return files;
}

} // namespace

TEST(game_words, the_system_pages_words_are_changed_by_name_and_the_rest_keep_the_originals) {
    auto files = with_screen_words(R"({"system_page": {"owner": "Held by: ",
        "menu": ["Speak to ", "", "Dig"], "messages": ["Dug."], "deposit_kinds": ["Ice"]}})");
    games::supply::screen_words words;
    ASSERT_TRUE(games::supply::apply_word_changes(files, words));
    EXPECT_EQ(words.system_page.owner, "Held by: ");
    EXPECT_EQ(words.system_page.menu, (std::vector<std::string>{"Speak to ", "", "Dig"}));
    EXPECT_EQ(words.system_page.messages, (std::vector<std::string>{"Dug."}));
    EXPECT_EQ(words.system_page.deposit_kinds, (std::vector<std::string>{"Ice"}));
    EXPECT_TRUE(words.system_page.status.empty()) << "left out: the original's";
}

TEST(game_words, a_pack_names_the_species_for_every_screen_and_no_more_than_it_has_places_for) {
    auto files = with_screen_words(R"({"species_names": ["Vellid", "Orrow"]})");
    games::supply::screen_words words;
    ASSERT_TRUE(games::supply::apply_word_changes(files, words));
    EXPECT_EQ(words.species_names, (std::vector<std::string>{"Vellid", "Orrow"}));
    std::string many = R"({"species_names": [)";
    for (int i = 0; i < 65; ++i)
        many += (i ? ", \"a\"" : "\"a\"");
    many += "]}";
    auto too_many = with_screen_words(many.c_str());
    games::supply::screen_words other;
    const auto result = games::supply::apply_word_changes(too_many, other);
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().message.find("species_names"), std::string::npos);
}

TEST(game_words, a_pack_gives_the_words_of_its_own_ending_pages_in_a_bounded_list) {
    auto files = with_screen_words(R"({"ending": ["Fair wind", "Day %d"]})");
    games::supply::screen_words words;
    ASSERT_TRUE(games::supply::apply_word_changes(files, words));
    EXPECT_EQ(words.ending, (std::vector<std::string>{"Fair wind", "Day %d"}));
    EXPECT_TRUE(games::supply::screen_words{}.ending.empty()) << "the original games have none";
    std::string many = R"({"ending": [)";
    for (int i = 0; i < 257; ++i)
        many += (i ? ", \"a\"" : "\"a\"");
    many += "]}";
    auto too_many = with_screen_words(many.c_str());
    games::supply::screen_words other;
    auto result = games::supply::apply_word_changes(too_many, other);
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().message.find("ending"), std::string::npos);
    const auto long_word = R"({"ending": [")" + std::string(1001, 'a') + R"("]})";
    auto too_long = with_screen_words(long_word.c_str());
    games::supply::screen_words third;
    result = games::supply::apply_word_changes(too_long, third);
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().message.find("1000"), std::string::npos);
}

TEST(game_words, a_pack_gives_the_words_of_its_own_rules_in_a_bounded_list) {
    auto files = with_screen_words(R"({"rules": ["Ebb close", "Day %d"]})");
    games::supply::screen_words words;
    ASSERT_TRUE(games::supply::apply_word_changes(files, words));
    EXPECT_EQ(words.rules, (std::vector<std::string>{"Ebb close", "Day %d"}));
    EXPECT_TRUE(games::supply::screen_words{}.rules.empty()) << "the original games have none";
    std::string many = R"({"rules": [)";
    for (int i = 0; i < 65; ++i)
        many += (i ? ", \"a\"" : "\"a\"");
    many += "]}";
    auto too_many = with_screen_words(many.c_str());
    games::supply::screen_words other;
    auto result = games::supply::apply_word_changes(too_many, other);
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().message.find("rules"), std::string::npos);
    const auto long_word = R"({"rules": [")" + std::string(201, 'a') + R"("]})";
    auto too_long = with_screen_words(long_word.c_str());
    games::supply::screen_words third;
    result = games::supply::apply_word_changes(too_long, third);
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().message.find("200"), std::string::npos);
}

TEST(game_words, the_system_page_has_places_for_so_many_words_and_no_more) {
    for (const char* text :
         {R"({"system_page": {"kinds": ["a", "b", "c", "d"]}})",
          R"({"system_page": {"menu": ["a", "b", "c", "d", "e", "f", "g"]}})",
          R"({"system_page": {"messages": ["a", "b", "c", "d", "e"]}})",
          R"({"system_page": {"colour": "red"}})", R"({"system_page": {"owner": 3}})"}) {
        auto files = with_screen_words(text);
        games::supply::screen_words words;
        const auto result = games::supply::apply_word_changes(files, words);
        ASSERT_FALSE(result) << text;
        EXPECT_NE(result.error().message.find("system_page"), std::string::npos)
            << result.error().message;
    }
    // What a page says of a place not visited is two words at most.
    for (const bool over : {false, true}) {
        auto files = with_screen_words(over ? R"({"system_page": {"unvisited": ["a", "b", "c"]}})"
                                            : R"({"system_page": {"unvisited": ["a", "b"]}})");
        games::supply::screen_words words;
        const auto result = games::supply::apply_word_changes(files, words);
        EXPECT_EQ(static_cast<bool>(result), !over) << over;
        if (over)
            EXPECT_NE(result.error().message.find("system_page.unvisited"), std::string::npos)
                << result.error().message;
        else
            EXPECT_EQ(words.system_page.unvisited, (std::vector<std::string>{"a", "b"}));
    }
    // The descriptions are by system, so many are allowed, up to a bound.
    std::string list = R"({"system_page": {"descriptions": [)";
    for (int i = 0; i < 257; ++i)
        list += std::string(i ? ", " : "") + "\"d\"";
    for (const bool over : {false, true}) {
        auto text = list + "]}}";
        if (!over)
            text.erase(text.rfind(", \"d\""), 5);
        auto files = with_screen_words(text.c_str());
        games::supply::screen_words words;
        const auto result = games::supply::apply_word_changes(files, words);
        EXPECT_EQ(static_cast<bool>(result), !over) << over;
        if (over)
            EXPECT_NE(result.error().message.find("system_page.descriptions"), std::string::npos)
                << result.error().message;
        else
            EXPECT_EQ(words.system_page.descriptions.size(), 256u);
    }
}
