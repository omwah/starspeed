// A talk's speaker that is a 3D model: what its scene may say, that it goes where a sprite goes,
// where it stands in the picture, and that its mouth and its face move as the talk has them.
#include "games/common/dialog/dialog.h"
#include "games/common/screens/sprite_draw.h"
#include "games/wide/room/live_speaker.h"
#include "moving_models.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;

constexpr const char* list = R"({"meshes": [
  {"name": "gate", "file": "gate.glb", "scale": 1, "radius": 9,
   "actions": {"idle": "swing", "talk": {"clip": "open", "loop": true}}},
  {"name": "face", "file": "face.glb", "scale": 1, "radius": 9,
   "expressions": {"glad": {"smile": 60}}, "mouth": {"open": "mouth_open"}}]})";

core::result<core::byte_vector> file_of(const std::string& name) {
    std::string text;
    if (name == "ships.json")
        text = list;
    else if (name == "gate.glb" || name == "face.glb") {
        const auto made =
            name == "gate.glb" ? test::gate_maker().file() : test::face_maker().file();
        return core::byte_vector(made.begin(), made.end());
    } else
        return core::fail(core::errc::not_found, name);
    return core::byte_vector(text.begin(), text.end());
}

core::result<animation::sprite_speaker> read(const std::string& keys) {
    room::figure_store models([](const std::string& file) { return file_of(file); });
    return room::read_model_speaker(R"({"kind": "sprite", )" + keys + "}", "scenes/2d/who.json",
                                    models);
}

std::string refused(const std::string& keys) {
    const auto made = read(keys);
    EXPECT_FALSE(made) << keys;
    return made ? std::string() : made.error().message;
}

std::shared_ptr<const animation::sprite_speaker> speaker_of(const std::string& keys) {
    auto made = read(keys);
    EXPECT_TRUE(made) << made.error().message;
    return made ? std::make_shared<const animation::sprite_speaker>(std::move(*made)) : nullptr;
}

constexpr int wide = 100, high = 80;

/// What the speaker looks like on a stage in the middle of a page a border of 10 larger.
std::vector<int> picture(const screens::sprite_speaker_view& who, int across = wide) {
    render::indexed_renderer r;
    r.begin_frame({wide + 20, high + 20});
    content::palette colours;
    for (std::size_t i = 0; i < 256; ++i) {
        const auto shade = static_cast<std::uint8_t>(i);
        colours.colors[i] = {shade, shade, shade};
    }
    r.set_palette(0, colours.colors);
    r.clear(0, 0);
    screens::speaker_stage stage;
    stage.area = {10, 10, wide, high};
    stage.across = across;
    stage.in_entries = true;
    who.draw(r, {}, 10, 10, {}, &stage);
    std::vector<int> out;
    for (int y = 0; y < high + 20; ++y)
        for (int x = 0; x < wide + 20; ++x)
            out.push_back(r.get_pixel(0, x, y));
    return out;
}

struct box {
    int left = 1000, top = 1000, right = -1, bottom = -1;
};
box drawn(const std::vector<int>& pixels) {
    box out;
    for (int y = 0; y < high + 20; ++y)
        for (int x = 0; x < wide + 20; ++x)
            if (pixels[static_cast<std::size_t>(y * (wide + 20) + x)] != 0) {
                out.left = std::min(out.left, x), out.right = std::max(out.right, x);
                out.top = std::min(out.top, y), out.bottom = std::max(out.bottom, y);
            }
    return out;
}

} // namespace

TEST(live_speaker, a_scene_says_what_is_wrong_with_it_and_what_the_model_has) {
    EXPECT_NE(refused(R"("sprite": "ships:nobody")").find("ships:nobody"), std::string::npos);
    EXPECT_NE(refused(R"("sprite": "ships:face", "expression": "cross")").find("glad"),
              std::string::npos)
        << "the expressions there are, are named";
    EXPECT_NE(refused(R"("sprite": "ships:face", "talk": "shout")").find("'talk'"),
              std::string::npos);
    EXPECT_NE(refused(R"("sprite": "ships:face", "height": 90)").find("'at'"), std::string::npos);
    for (const char* wrong :
         {R"("height": 0, "at": [1, 1])", R"("turn": 400)", R"("origin": "head")",
          R"("expression": "")", R"("expression": 4)", R"("camera": 4)",
          R"("camera": {"wide": 180})", R"("camera": {"zoom": 0})",
          R"("camera": {"pixels": "room"})", R"("camera": {"scale": 100})", R"("light": [1])",
          R"("light": {"strength": -1})", R"("loop": [0])", R"("at": [1])", R"("space": [0, 4])"})
        EXPECT_NE(
            refused(std::string(R"("sprite": "ships:face", )") + wrong).find("scenes/2d/who.json"),
            std::string::npos)
            << wrong;
}

TEST(live_speaker, it_takes_the_keys_of_a_sprite_and_a_sprite_none_of_its_own) {
    // (A scene written for a sprite, with the name alone changed.)
    const auto speaker = speaker_of(
        R"("sprite": "ships:face", "at": [5, 6], "space": [50, 40], "idle": "idle", "talk": "talk", "talk_ticks": {"least": 9}, "speaker": "Who")");
    ASSERT_TRUE(speaker);
    EXPECT_EQ(speaker->least, 9);
    EXPECT_EQ(speaker->space_w, 50);
    EXPECT_EQ(speaker->talk, speaker->idle) << "it has no clip to talk in, and goes on standing";
    EXPECT_TRUE(room::is_model_speaker(R"({"kind": "sprite", "sprite": "ships:face"})"));
    EXPECT_FALSE(room::is_model_speaker(R"({"kind": "sprite", "sprite": "face"})"));
    EXPECT_FALSE(room::is_model_speaker("not a file"));
    EXPECT_EQ(room::key_of_a_model(R"({"kind": "sprite", "sprite": "face", "turn": 3})"), "turn");
    EXPECT_EQ(room::key_of_a_model(R"({"kind": "sprite", "sprite": "face", "at": [1, 2]})"), "");
}

TEST(live_speaker, its_mouth_moves_for_its_words_and_then_is_still) {
    screens::sprite_speaker_view who(
        speaker_of(R"("sprite": "ships:face", "talk_ticks": {"least": 60, "per_letter": 0})"));
    const auto still = picture(who);
    EXPECT_EQ(picture(who), still);
    who.speak("Oh, a long way off");
    std::set<std::vector<int>> seen;
    for (int t = 0; t < 60; ++t) {
        who.step();
        seen.insert(picture(who));
    }
    EXPECT_GT(seen.size(), 3u) << "the mouth opens and shuts";
    for (int t = 0; t < 60; ++t)
        who.step();
    EXPECT_FALSE(who.talking());
    EXPECT_EQ(picture(who), still);
    // (Words of no time are not said.)
    screens::sprite_speaker_view quiet(
        speaker_of(R"("sprite": "ships:face", "talk_ticks": {"least": 0, "per_letter": 0})"));
    quiet.speak("Oh");
    quiet.step();
    EXPECT_EQ(picture(quiet), still);
}

TEST(live_speaker, its_face_comes_to_an_expression_and_goes_back_to_its_own) {
    screens::sprite_speaker_view plain(speaker_of(R"("sprite": "ships:face")")),
        glad(speaker_of(R"("sprite": "ships:face", "expression": "glad")"));
    const auto still = picture(plain), smiling = picture(glad);
    EXPECT_NE(still, smiling) << "it has its own look from the start";
    const auto come_to = [](screens::sprite_speaker_view& who, const char* look) {
        const bool known = who.express(look);
        for (int t = 0; t < 30; ++t)
            who.step();
        return known;
    };
    EXPECT_TRUE(come_to(plain, "glad"));
    EXPECT_EQ(picture(plain), smiling);
    EXPECT_TRUE(come_to(plain, ""));
    EXPECT_EQ(picture(plain), still);
    EXPECT_TRUE(come_to(glad, "smile")) << "a shape alone does as well";
    EXPECT_NE(picture(glad), smiling);
    EXPECT_FALSE(come_to(glad, "cross"));
    EXPECT_EQ(picture(glad), smiling) << "its own, where the model has none of that name";
}

TEST(live_speaker, its_head_is_in_the_scene_whatever_the_model_and_nothing_is_drawn_beside_it) {
    for (const char* name : {"gate", "face"}) {
        const auto seen = drawn(picture(screens::sprite_speaker_view(
            speaker_of(std::string(R"("sprite": "ships:)") + name + "\""))));
        EXPECT_GT(seen.top, 10) << name << ": a little is free over the head";
        EXPECT_LT(seen.top, 10 + high / 2) << name;
        EXPECT_GE(seen.left, 10) << name;
        EXPECT_LT(seen.right, 10 + wide) << name;
        EXPECT_EQ(seen.bottom, 10 + high - 1) << name << ": it goes on below the picture";
    }
    // Far nearer, it is cut off at the scene's edges.
    const auto near = drawn(picture(screens::sprite_speaker_view(
        speaker_of(R"("sprite": "ships:face", "camera": {"zoom": 2000})"))));
    EXPECT_EQ(near.left, 10);
    EXPECT_EQ(near.top, 10);
    EXPECT_EQ(near.right, 10 + wide - 1);
    EXPECT_EQ(near.bottom, 10 + high - 1);
    // With a height it stands at its place, in the units of its space.
    const auto stands = drawn(picture(
        screens::sprite_speaker_view(speaker_of(
            R"("sprite": "ships:gate", "height": 80, "at": [100, 120], "space": [200, 160])")),
        200));
    EXPECT_NEAR(stands.bottom, 10 + 60, 2);
    EXPECT_NEAR(stands.top, 10 + 20, 2);
}

TEST(live_speaker, it_is_never_drawn_in_the_entries_that_turn) {
    render::indexed_renderer r;
    r.begin_frame({wide, high});
    content::palette colours;
    for (std::size_t i = 0; i < 256; ++i) {
        const auto shade = static_cast<std::uint8_t>(i);
        colours.colors[i] = {shade, shade, shade};
    }
    r.set_palette(0, colours.colors);
    r.clear(0, 0);
    screens::speaker_stage stage;
    stage.area = {0, 0, wide, high};
    stage.across = wide;
    stage.in_entries = true;
    for (std::size_t i = 0; i < 256; i += 2)
        stage.turning.set(i);
    screens::sprite_speaker_view(speaker_of(R"("sprite": "ships:face")"))
        .draw(r, {}, 0, 0, {}, &stage);
    int painted = 0;
    for (int y = 0; y < high; ++y)
        for (int x = 0; x < wide; ++x)
            if (const int entry = r.get_pixel(0, x, y); entry != 0) {
                ++painted;
                EXPECT_TRUE(entry % 2 == 1 && entry < 240) << entry;
            }
    EXPECT_GT(painted, 0);
}

TEST(live_speaker, a_state_of_a_conversation_says_the_look_and_its_names_are_filled) {
    const auto graph = [](const char* look) {
        return dialog::parse_conversation(nlohmann::json::parse(
            std::string(
                R"({"bin": "words/a.json", "start": [{"state": "a"}], "inserts": {"mood": "how"},
                    "states": {"a": {"node": 0, "continue": "b", "expression": )") +
            look + R"(}, "b": {"node": 0, "continue": "$end"}}})"));
    };
    for (const char* wrong : {"4", "\"\"", "[\"glad\"]"}) {
        const auto made = graph(wrong);
        ASSERT_FALSE(made) << wrong;
        EXPECT_NE(made.error().message.find("'expression' of state 'a'"), std::string::npos);
    }
    const auto made = graph("\"glad\"");
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_EQ(made->find("a")->expression, "glad");
    EXPECT_EQ(made->find("b")->expression, "");
    const auto named = graph("\"{mood}\"");
    ASSERT_TRUE(named) << named.error().message;
    std::map<std::string, std::int64_t> variables{{"how", 7}};
    dialog::conversation_runner runner(*named, variables);
    EXPECT_EQ(runner.expression(), "7");
}
