// A conversation's words in JSON: the reader, a pack that gives them, and the form a game's own
// words folder already holds.
#include "games/common/pack/pack_content.h"
#include "games/common/supply/dialogue_json.h"
#include "vfs/vfs.h"

#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>

namespace {

using namespace starspeed;
namespace supply = games::supply;

constexpr const char* small = R"({
  "speaker": "Warden", "species": 5, "face": 3,
  "labels": ["Yes.", "No.", "Leave"],
  "nodes": [
    {"name": "start", "prose": ["Well?", "Speak."], "left": [0, "No."], "right": ["Leave"]},
    {"name": "end", "prose": "Gone.", "right": [2, 1]}
  ]
})";

std::string read_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

} // namespace

TEST(dialogue_json, reads_labels_first_then_the_prose_of_each_node) {
    const auto bin = supply::read_dialogue_json(small, "words/w.json");
    ASSERT_TRUE(bin) << bin.error().message;
    ASSERT_EQ(bin->nodes.size(), 2u);
    // (the pool holds the labels in order, so a label's number is its place; then the prose)
    EXPECT_EQ(bin->text_at(bin->offset_of(0)), "Yes.");
    EXPECT_EQ(bin->text_at(bin->offset_of(2)), "Leave");
    EXPECT_EQ(bin->prose(0), "Well?\rSpeak.");
    EXPECT_EQ(bin->prose(1), "Gone.");
    EXPECT_EQ(bin->number_of(bin->nodes[0].left[0]), 0);
    EXPECT_EQ(bin->number_of(bin->nodes[0].left[1]), 1); // named by its text
    EXPECT_EQ(bin->nodes[0].left_count, 2);
    EXPECT_EQ(bin->nodes[0].right_count, 1);
    EXPECT_EQ(bin->options(0), (std::vector<std::string>{"Yes.", "No.", "Leave"}));
    EXPECT_EQ(bin->nodes[1].left_count, 0);
    EXPECT_EQ(bin->options(1), (std::vector<std::string>{"Leave", "No."}));
}

TEST(dialogue_json, refuses_what_is_not_the_form_and_names_the_place) {
    const auto fails = [](const std::string& text, const std::string& expect) {
        const auto bin = supply::read_dialogue_json(text, "words/w.json");
        ASSERT_FALSE(bin) << text;
        EXPECT_NE(bin.error().message.find("words/w.json: "), std::string::npos);
        EXPECT_NE(bin.error().message.find(expect), std::string::npos) << bin.error().message;
    };
    fails("{", "is not JSON");
    fails("[]", "must be an object");
    fails(R"({"labels": [], "nodes": [{"prose": "x"}], "extra": 1})", "'extra' is not a key");
    fails(R"({"labels": [], "nodes": []})", "'nodes' must be a list of at least one");
    fails(R"({"labels": [3], "nodes": [{"prose": "x"}]})", "label 0 must be a text");
    fails(R"({"labels": ["café"], "nodes": [{"prose": "x"}]})", "printable ASCII");
    fails(R"({"labels": [], "nodes": [{"prose": "x", "colour": 1}]})",
          "node 0: 'colour' is not a key of a node");
    fails(R"({"labels": [], "nodes": [{}]})", "node 0: 'prose' is needed");
    fails(R"({"labels": ["a"], "nodes": [{"prose": "x", "right": ["b"]}]})",
          "node 0: 'right' choice 0 is not a number or text of 'labels'");
    fails(R"({"labels": ["a"], "nodes": [{"prose": "x", "right": [1]}]})", "choice 0");
    fails(R"({"labels": ["a"], "nodes": [{"prose": "x", "right": [0, 0, 0]}]})",
          "has more than 2 choices");
    fails(R"({"labels": ["a"], "nodes": [{"prose": "x", "left": [0,0,0,0,0,0,0]}]})",
          "has more than 6 choices");
    fails(R"({"labels": ["a"], "nodes": [{"prose": 5}]})", "'prose' must be a text");
    fails(R"({"labels": ["a"], "nodes": [{"prose": "x", "name": 1}]})", "'name' must be a string");
}

TEST(dialogue_json, keeps_to_the_places_the_screen_has) {
    formats::dialog_limits five;
    five.left = 2;
    const auto bin = supply::read_dialogue_json(
        R"({"labels": ["a"], "nodes": [{"prose": "x", "left": [0, 0, 0]}]})", "w", five);
    ASSERT_FALSE(bin);
    EXPECT_NE(bin.error().message.find("has more than 2 choices"), std::string::npos);
}

TEST(dialogue_json, bounds_the_size_of_a_pool) {
    // (offsets are 16 bits: more text than they can name is refused rather than wrapped)
    nlohmann::json in;
    in["labels"] = nlohmann::json::array();
    in["nodes"] = nlohmann::json::array();
    for (int i = 0; i < 100; ++i)
        in["nodes"].push_back({{"prose", std::string(1000, 'a')}});
    const auto bin = supply::read_dialogue_json(in.dump(), "w");
    ASSERT_FALSE(bin);
    EXPECT_NE(bin.error().message.find("more text than a conversation can hold"),
              std::string::npos);
}

TEST(dialogue_json, a_pack_gives_a_speakers_words_from_its_words_folder) {
    vfs::vfs files;
    auto source = std::make_unique<vfs::memory_source>();
    source->add("clusters/1.json", R"({"systems": [{"name": "A", "position": [0, 0, 0]}]})");
    source->add("words/w.json", std::string_view(small));
    source->add("words/bad.json", std::string_view("{"));
    files.mount("pack", std::move(source));
    auto content = games::pack::read_pack_content(files);
    ASSERT_TRUE(content) << content.error().message;

    const auto said = (*content)->dialogue("words/w.json");
    ASSERT_TRUE(said);
    ASSERT_TRUE(*said) << said->error().message;
    EXPECT_EQ((*said)->nodes.size(), 2u);
    // Nothing for a file the pack has not, or a name that is not a plain path in `words`.
    EXPECT_FALSE((*content)->dialogue("words/none.json"));
    EXPECT_FALSE((*content)->dialogue("words/../clusters/1.json"));
    EXPECT_FALSE((*content)->dialogue("clusters/1.json"));
    EXPECT_FALSE((*content)->dialogue("words/w"));
    // A file that is there and bad is an error naming it.
    const auto broken = (*content)->dialogue("words/bad.json");
    ASSERT_TRUE(broken);
    ASSERT_FALSE(*broken);
    EXPECT_NE(broken->error().message.find("words/bad.json: is not JSON"), std::string::npos);
}

TEST(dialogue_json, reads_the_form_a_games_own_words_folder_holds) {
    // The game in games/long_ebb writes its four conversations in this form; every file reads, with
    // the translator's six left-hand places, and its labels come first in the pool.
    const std::string folder = std::string(STARSPEED_SOURCE_DIR) + "/games/long_ebb/words/";
    for (const char* name : {"warden", "vellid", "orrow", "sesh"}) {
        const auto text = read_text(folder + name + ".json");
        if (text.empty())
            GTEST_SKIP() << "the game's folder is not in this tree";
        formats::dialog_limits limits;
        limits.left = 6;
        const auto bin =
            supply::read_dialogue_json(text, std::string("words/") + name + ".json", limits);
        ASSERT_TRUE(bin) << name << ": " << bin.error().message;
        const auto in = nlohmann::json::parse(text);
        ASSERT_EQ(bin->nodes.size(), in.at("nodes").size()) << name;
        for (std::size_t i = 0; i < in.at("labels").size(); ++i)
            EXPECT_EQ(bin->text_at(bin->offset_of(static_cast<int>(i))),
                      in.at("labels")[i].get<std::string>())
                << name << " label " << i;
        for (std::size_t n = 0; n < bin->nodes.size(); ++n) {
            EXPECT_EQ(bin->nodes[n].right_count, in.at("nodes")[n].at("right").size());
            EXPECT_FALSE(bin->prose(n).empty()) << name << " node " << n;
        }
    }
}
