// What `starspeed-pack check` says of a pack's sprites (sprites/) and of a talk's speaker that is a
// sprite (a scene of scenes/2d/ of kind "sprite"). Each is made by changing one file of the example
// pack small-flight, whose wardens' speaker is a sprite.
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;
using namespace starspeed::test_files;

const fs::path source = STARSPEED_SOURCE_DIR;

fs::path copy_of(const std::string& name) {
    const fs::path to = temp_root() / ("sprite_check_" + name);
    fs::remove_all(to);
    fs::copy(source / "packs/examples/small-flight", to, fs::copy_options::recursive);
    return to;
}

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// `file`'s text with `from` (which must be in it) put as `to`.
void change(const fs::path& file, const std::string& from, const std::string& to) {
    auto text = text_of(file);
    const auto at = text.find(from);
    ASSERT_NE(at, std::string::npos) << from;
    text.replace(at, from.size(), to);
    std::ofstream(file, std::ios::binary) << text;
}

std::string all_of(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

/// The problem of `file` that says `what`, or null.
const problem* told(const std::vector<problem>& found, std::string_view file,
                    std::string_view what) {
    const auto p = std::ranges::find_if(found, [&](const problem& p) {
        return p.file == file && p.what.find(what) != std::string::npos;
    });
    return p == found.end() ? nullptr : &*p;
}

} // namespace

TEST(pack_sprite_check, the_example_speaker_and_its_sprites_pass) {
    const auto found = check_pack(source / "packs/examples/small-flight");
    for (const auto& p : found)
        EXPECT_EQ(p.file.find("sprite"), std::string::npos) << format(p);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
}

TEST(pack_sprite_check, a_pack_with_sprites_that_does_not_say_their_format_is_an_error) {
    // (A starspeed from before sprites played the example's wardens without their speaker, on the
    // plain page, and said nothing: format 3 makes it refuse the pack.)
    for (const auto& [name, given] :
         {std::pair{"format_2", std::string("format = 2\n")}, {"format_none", std::string()}}) {
        SCOPED_TRACE(name);
        const auto pack = copy_of(name);
        change(pack / "game.toml", "format = 3\n", given);
        const auto found = check_pack(pack);
        const auto* p = told(found, "game.toml", "which pack format 3 brought: say format = 3");
        ASSERT_NE(p, nullptr) << all_of(found);
        EXPECT_FALSE(p->warning);
        EXPECT_NE(p->what.find("scenes/2d/warden.json"), std::string::npos) << format(*p);
    }
}

TEST(pack_sprite_check, a_frame_cut_outside_its_sheet_is_an_error_naming_the_sprite_and_the_frame) {
    const auto pack = copy_of("outside");
    change(pack / "sprites/warden.json", "[392, 0, 56, 72]", "[400, 0, 56, 72]");
    const auto found = check_pack(pack);
    const auto* p =
        told(found, "sprites/warden.json", "is not wholly inside the sheet warden.png (448 by 72)");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    EXPECT_NE(p->what.find("'frames' 7"), std::string::npos) << format(*p);
    // (The speaker that names it says why it cannot be shown, in the sprite's own words; the mouth
    // its layer names is still named.)
    EXPECT_NE(told(found, "scenes/2d/warden.json", "sprites/warden.json: 'frames' 7"), nullptr)
        << all_of(found);
    EXPECT_EQ(told(found, "sprites/warden_mouth.json", "never shows it"), nullptr) << all_of(found);
}

TEST(pack_sprite_check, a_speaker_whose_sprite_lacks_its_talk_tag_is_an_error) {
    const auto pack = copy_of("no_talk");
    change(pack / "scenes/2d/warden.json", R"("talk": "talk")", R"("talk": "shout")");
    const auto found = check_pack(pack);
    const auto* p = told(found, "scenes/2d/warden.json", "the sprite warden has no tag 'shout'");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
}

TEST(pack_sprite_check, an_event_outside_its_tag_and_a_layer_of_a_missing_sprite_are_errors) {
    auto pack = copy_of("event");
    change(pack / "sprites/warden.json", R"("hit": "pixels")",
           R"("events": {"idle": {"5": "blink"}}, "hit": "pixels")");
    auto found = check_pack(pack);
    ASSERT_NE(told(found, "sprites/warden.json", "is not a frame of the tag (0 to 3)"), nullptr)
        << all_of(found);
    pack = copy_of("layer");
    change(pack / "sprites/warden.json", R"("sprite": "warden_mouth")", R"("sprite": "lips")");
    found = check_pack(pack);
    ASSERT_NE(told(found, "sprites/warden.json", "sprites/lips.json: there is no such file"),
              nullptr)
        << all_of(found);
    // (The mouth's sprite is then named by nothing: a warning.)
    const auto* unused = told(found, "sprites/warden_mouth.json", "the game never shows it");
    ASSERT_NE(unused, nullptr) << all_of(found);
    EXPECT_TRUE(unused->warning);
}

TEST(pack_sprite_check, a_sprite_no_speaker_or_layer_names_is_a_warning) {
    const auto pack = copy_of("unnamed");
    fs::copy_file(pack / "sprites/warden.json", pack / "sprites/spare.json");
    const auto found = check_pack(pack);
    const auto* p = told(found, "sprites/spare.json", "no speaker");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
}

TEST(pack_sprite_check, a_key_a_sprite_speaker_does_not_take_is_an_error) {
    const auto pack = copy_of("not_a_flip_book");
    change(pack / "scenes/2d/warden.json", R"("kind": "sprite")",
           R"("kind": "sprite", "loop": [0])");
    const auto found = check_pack(pack);
    ASSERT_NE(told(found, "scenes/2d/warden.json", "'loop' is not a key of a sprite speaker"),
              nullptr)
        << all_of(found);
}

TEST(pack_sprite_check, frames_whose_cuts_come_to_more_than_64_megapixels_are_an_error) {
    const auto pack = copy_of("too_many_pixels");
    // (The warden's whole sheet, 448 by 72, cut 2081 times: 67126272 pixels.)
    std::string frames = "[";
    for (int k = 0; k < 2081; ++k)
        frames += std::string(k ? ", " : "") + R"({"cut": [0, 0, 448, 72], "ticks": 1})";
    std::ofstream(pack / "sprites/huge.json", std::ios::binary)
        << R"({"format": 1, "sheet": "warden.png", "frames": )" << frames
        << R"(], "tags": {"idle": {"from": 0, "to": 0}}})";
    const auto found = check_pack(pack);
    const auto* p = told(found, "sprites/huge.json",
                         "the frames' cuts come to more than 67108864 pixels (64 MPx) all told");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    EXPECT_EQ(p->place, "'frames' 2080") << format(*p);
}

TEST(pack_sprite_check, a_next_that_names_a_mirror_passes_and_one_that_names_nothing_is_an_error) {
    auto pack = copy_of("next_mirror");
    change(pack / "sprites/warden.json", R"("idle": {"from": 0, "to": 3},)",
           R"("idle": {"from": 0, "to": 3, "mirror_as": "idle_w"},
    "nod": {"from": 4, "to": 5, "repeat": 1, "next": "idle_w"},)");
    auto found = check_pack(pack);
    for (const auto& p : found)
        EXPECT_NE(p.file, "sprites/warden.json") << format(p);
    pack = copy_of("next_nothing");
    change(pack / "sprites/warden.json", R"("idle": {"from": 0, "to": 3},)",
           R"("idle": {"from": 0, "to": 3, "next": "idle_w"},)");
    found = check_pack(pack);
    ASSERT_NE(told(found, "sprites/warden.json",
                   "'next' must name a tag of 'tags' or one a 'mirror_as' makes"),
              nullptr)
        << all_of(found);
}
