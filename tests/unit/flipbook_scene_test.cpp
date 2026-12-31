// A scene of frames shown in turn: the reader, the animation it makes and a pack that gives one.
#include "formats/modern/png.h"
#include "games/common/screens/animated_scene.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/supply/flipbook_scene.h"
#include "vfs/vfs.h"

#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
namespace supply = games::supply;

/// A picture of two frames side by side, 4 x 4 each: the first in colour 1, the second in colour 2,
/// each with a clear corner (colour 0), and a palette of its own.
content::image sheet() {
    content::image s;
    s.width = 8, s.height = 4;
    s.pixels.assign(32, 0);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 8; ++x)
            if (!(x % 4 == 0 && y == 0))
                s.pixels[static_cast<std::size_t>(y * 8 + x)] = x < 4 ? 1 : 2;
    s.pal.emplace();
    s.pal->colors[1] = {200, 0, 0};
    s.pal->colors[2] = {0, 200, 0};
    s.pal_first = 0, s.pal_last = 15;
    return s;
}

constexpr const char* scene_text = R"({
  "kind": "speaker", "speaker": "Someone", "species": 3, "terrain": "bridge",
  "space": [64, 32], "picture": "face.png", "at": [10, 5], "frame_size": [4, 4],
  "frames": [[0, 0, 4, 4], [4, 0, 4, 4]], "loop": [0, 1], "ticks_a_frame": 3})";

supply::sheet_loader loader() {
    return [](const std::string& file) -> core::result<content::image> {
        if (file != "face.png")
            return core::fail(core::errc::not_found, file + " is not there");
        return sheet();
    };
}

formats::pan_file made(const std::string& text = scene_text) {
    auto pan = supply::read_flipbook_scene(text, "scenes/2d/s.json", loader());
    EXPECT_TRUE(pan) << (pan ? "" : pan.error().message);
    return pan ? std::move(*pan) : formats::pan_file{};
}

/// The scene's picture colours at (11, 5), the top left of a frame plus one, tick after tick for
/// `ticks` ticks, in the scene made from `text`.
std::vector<int> colours_seen(const std::string& text, int ticks) {
    content::image backdrop;
    backdrop.width = 64, backdrop.height = 32;
    backdrop.pixels.assign(64 * 32, 9);
    games::screens::animated_scene scene(backdrop, std::make_shared<formats::pan_file>(made(text)));
    std::vector<int> seen;
    for (int i = 0; i < ticks; ++i) {
        seen.push_back(scene.image().pixels[static_cast<std::size_t>(5 * 64 + 11)]);
        scene.step();
    }
    return seen;
}

} // namespace

TEST(flipbook_scene, makes_a_pan_with_a_sprite_for_each_frame_and_the_sheets_colours) {
    const auto pan = made();
    ASSERT_EQ(pan.sprites.size(), 2u);
    EXPECT_EQ(pan.sprites[0].width, 4);
    EXPECT_EQ(pan.sprites[1].pixels[1], 2); // (the second frame's second pixel)
    EXPECT_EQ(pan.sprites[1].pixels[0], 0); // (its clear corner)
    EXPECT_NE(pan.cel_table[0], 0);
    EXPECT_NE(pan.cel_table[1], 0);
    EXPECT_EQ(pan.cel_table[2], 0);
    ASSERT_TRUE(pan.palette);
    EXPECT_EQ(pan.palette->colors.colors[2].g, 200);
    EXPECT_EQ(pan.width(), 64);
    EXPECT_EQ(pan.height(), 32);
}

TEST(flipbook_scene, runs_as_the_screens_run_a_scene_showing_each_frame_its_ticks_and_looping) {
    // Three ticks of each frame in turn, over and over.
    EXPECT_EQ(colours_seen(scene_text, 15),
              (std::vector<int>{1, 1, 1, 2, 2, 2, 1, 1, 1, 2, 2, 2, 1, 1, 1}));
    // The clear corner shows the scene's picture, and nothing is drawn outside the frame.
    content::image backdrop;
    backdrop.width = 64, backdrop.height = 32;
    backdrop.pixels.assign(64 * 32, 9);
    games::screens::animated_scene scene(backdrop, std::make_shared<formats::pan_file>(made()));
    EXPECT_EQ(scene.image().pixels[static_cast<std::size_t>(5 * 64 + 10)], 9);
    EXPECT_EQ(scene.image().pixels[static_cast<std::size_t>(5 * 64 + 14)], 9);
}

TEST(flipbook_scene,
     a_loop_of_one_frame_shows_it_for_ever_and_one_tick_a_frame_changes_every_tick) {
    auto one = std::string(scene_text);
    one.replace(one.find("[0, 1], \"ticks"), 6, "[1]");
    const auto always = colours_seen(one, 40);
    EXPECT_EQ(always, std::vector<int>(40, 2));
    auto quick = std::string(scene_text);
    quick.replace(quick.find("\"ticks_a_frame\": 3"), 18, "\"ticks_a_frame\": 1");
    EXPECT_EQ(colours_seen(quick, 6), (std::vector<int>{1, 2, 1, 2, 1, 2}));
}

TEST(flipbook_scene, refuses_what_is_not_the_form_and_names_the_place) {
    const auto fails = [](const std::string& text, const std::string& expect) {
        const auto pan = supply::read_flipbook_scene(text, "scenes/2d/s.json", loader());
        ASSERT_FALSE(pan) << text;
        EXPECT_NE(pan.error().message.find("scenes/2d/s.json: "), std::string::npos);
        EXPECT_NE(pan.error().message.find(expect), std::string::npos) << pan.error().message;
    };
    const auto changed = [](const std::string& from, const std::string& to) {
        auto text = std::string(scene_text);
        const auto at = text.find(from);
        EXPECT_NE(at, std::string::npos) << from;
        return text.replace(at, from.size(), to);
    };
    fails("{", "is not JSON");
    fails("[]", "must be an object");
    fails(changed("\"speaker\": \"Someone\"", "\"colour\": 1"), "'colour' is not a key of a scene");
    fails(changed("\"kind\": \"speaker\"", "\"kind\": \"terrain\""), "'kind' must be \"speaker\"");
    fails(changed("\"at\": [10, 5]", "\"at\": [10]"), "'at' must be two whole numbers");
    fails(changed("\"ticks_a_frame\": 3", "\"ticks_a_frame\": 0"),
          "'ticks_a_frame' must be a whole number from 1 to 255");
    fails(changed("\"ticks_a_frame\": 3", "\"ticks_a_frame\": 256"),
          "'ticks_a_frame' must be a whole number from 1 to 255");
    fails(changed("\"species\": 3", "\"species\": \"3\""), "'species' must be a whole number");
    fails(changed("\"picture\": \"face.png\", ", ""), "'picture' is needed");
    fails(changed("\"face.png\"", "\"../face.png\""), "'picture' must be a plain file name");
    fails(changed("\"face.png\"", "\"other.png\""), "'picture': other.png is not there");
    fails(changed("[[0, 0, 4, 4], [4, 0, 4, 4]]", "[]"), "'frames' must be a list of 1 to 250");
    fails(changed("[4, 0, 4, 4]", "[5, 0, 4, 4]"), "'frames' 1 is not wholly inside the picture");
    fails(changed("[4, 0, 4, 4]", "[4, 0, 0, 4]"), "'frames' 1 must be [x, y, width, height]");
    fails(changed("\"loop\": [0, 1]", "\"loop\": [0, 2]"), "'loop' 1 is not a frame of 'frames'");
    fails(changed("\"loop\": [0, 1]", "\"loop\": []"), "'loop' must be a list of 1 to 256");
}

TEST(flipbook_scene, cuts_frames_in_full_colour_and_bounds_the_frames) {
    const auto rgba = [](const std::string&) -> core::result<content::image> {
        content::image s;
        s.width = 8, s.height = 4, s.format = content::pixel_format::rgba8;
        for (int i = 0; i < 32; ++i)
            s.pixels.insert(s.pixels.end(), {static_cast<std::uint8_t>(i), 5, 6, 128});
        return s;
    };
    const auto pan = supply::read_flipbook_scene(scene_text, "s.json", rgba);
    ASSERT_TRUE(pan) << pan.error().message;
    EXPECT_FALSE(pan->palette);
    ASSERT_EQ(pan->sprites.size(), 2u);
    EXPECT_EQ(pan->sprites[1].format, content::pixel_format::rgba8);
    ASSERT_EQ(pan->sprites[1].pixels.size(), 4u * 4 * 4);
    EXPECT_EQ(pan->sprites[1].pixels[4 * 4], 12); // (the second row of the second frame)
    EXPECT_EQ(pan->sprites[1].pixels[4 * 4 + 3], 128);
    // More than 250 frames are refused before any are cut.
    std::string frames = "[";
    for (int i = 0; i < 251; ++i)
        frames += std::string(i ? "," : "") + "[0, 0, 1, 1]";
    const auto many =
        supply::read_flipbook_scene(R"({"picture": "face.png", "at": [0, 0], "frames": )" + frames +
                                        R"(], "loop": [0], "ticks_a_frame": 2})",
                                    "s.json", loader());
    ASSERT_FALSE(many);
    EXPECT_NE(many.error().message.find("1 to 250"), std::string::npos);
}

TEST(flipbook_scene, a_pack_gives_it_in_its_scenes_folder_with_the_picture_beside_it) {
    const auto png = formats::encode_png(sheet());
    ASSERT_TRUE(png);
    vfs::vfs files;
    auto source = std::make_unique<vfs::memory_source>();
    source->add("clusters/1.json", R"({"systems": [{"name": "A", "position": [0, 0, 0]}]})");
    source->add("scenes/2d/s.json", std::string_view(scene_text));
    source->add("scenes/2d/face.png", *png);
    files.mount("pack", std::move(source));
    const auto content = games::pack::read_pack_content(files);
    ASSERT_TRUE(content) << content.error().message;
    const auto pan = (*content)->animation("s");
    ASSERT_TRUE(pan);
    EXPECT_EQ(pan->sprites.size(), 2u);
    EXPECT_EQ(pan->sprites[0].pixels[1], 1);
    // A scene the pack has not, or a name that is not plain: none.
    EXPECT_FALSE((*content)->animation("other"));
    EXPECT_FALSE((*content)->animation("../s"));
}

TEST(flipbook_scene, a_terrain_scene_gives_its_picture_and_refuses_what_is_not_one) {
    const std::string text = R"({"kind": "terrain", "picture": "face.png", "system": "Harbour",
        "size": [8, 4], "turns": [{"first": 1, "count": 2, "way": 1}]})";
    const auto terrain = supply::read_terrain_scene(text, "scenes/2d/t.json", loader());
    ASSERT_TRUE(terrain) << terrain.error().message;
    EXPECT_EQ(terrain->width, 8);
    EXPECT_EQ(terrain->height, 4);
    EXPECT_TRUE(terrain->pal.has_value());
    const auto fails = [&](const std::string& from, const std::string& to,
                           const std::string& said) {
        auto changed = text;
        changed.replace(changed.find(from), from.size(), to);
        const auto read = supply::read_terrain_scene(changed, "scenes/2d/t.json", loader());
        ASSERT_FALSE(read) << changed;
        EXPECT_NE(read.error().message.find(said), std::string::npos) << read.error().message;
    };
    fails("\"terrain\"", "\"speaker\"", "'kind' must be \"terrain\"");
    fails("\"picture\": \"face.png\", ", "", "'picture' is needed");
    fails("\"face.png\"", "\"../face.png\"", "'picture' must be a plain file name");
    fails("\"system\": \"Harbour\"", "\"colour\": 2", "'colour' is not a key of a terrain");
    fails("face.png", "none.png", "none.png");
    // A picture without a palette is read in full colour, and refused in grey.
    const auto plain_png = [](content::pixel_format format) {
        return [format](const std::string&) -> core::result<content::image> {
            content::image s;
            s.width = 8, s.height = 4, s.format = format;
            s.pixels.assign(32 * static_cast<std::size_t>(s.bytes_per_pixel()), 255);
            return s;
        };
    };
    const auto full =
        supply::read_terrain_scene(text, "t.json", plain_png(content::pixel_format::rgba8));
    ASSERT_TRUE(full) << full.error().message;
    EXPECT_EQ(full->format, content::pixel_format::rgba8);
    EXPECT_FALSE(
        supply::read_terrain_scene(text, "t.json", plain_png(content::pixel_format::indexed8)));
}
