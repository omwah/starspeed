// Sprites drawn in Aseprite: the reader of an indexed .ase (frames as indices composed from their
// visible layers, links followed, milliseconds to ticks, tags, slices as origin and points), held
// frame for frame to the same sprite given as JSON and a sheet; what it refuses (full colour,
// grey, another palette, another clear colour, tilemaps, no tags, files too large, compressed
// pixels that come to more than they say); files cut short or spoilt anywhere, which are refused
// and never read past their end (the sanitizer builds run this); and what the import writes,
// read back as the game reads it. The files are tests/fixtures/sprites/, written by
// tools/aseprite_fixtures.py.
#include "games/common/animation/sprite.h"
#include "games/wide/supply/sprite_ase.h"
#include "games/wide/supply/sprite_json.h"
#include "wide/formats/aseprite_read.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace anim = games::animation;
namespace supply = games::supply;
namespace fs = std::filesystem;

const fs::path fixtures = fs::path(STARSPEED_SOURCE_DIR) / "tests/fixtures/sprites";

std::vector<std::uint8_t> bytes_of(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    EXPECT_TRUE(in) << path;
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// The palette of the fixtures: entry i is (i, 7i mod 256, 255 - i).
supply::game_palette test_palette() {
    supply::game_palette p;
    for (int i = 0; i < 256; ++i)
        p.colours.colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i),
                                                         static_cast<std::uint8_t>((7 * i) % 256),
                                                         static_cast<std::uint8_t>(255 - i)};
    p.from = "that of the test";
    return p;
}

core::result<anim::sprite_sheet> read_ase(const std::string& name) {
    const auto palette = test_palette();
    return supply::read_aseprite_sprite(bytes_of(fixtures / name), "sprites/" + name, &palette);
}

/// The fixture `name` (.json and its sheet) read as the game reads a sprite's JSON.
core::result<anim::sprite_sheet> read_json(const std::string& name) {
    const auto bytes = bytes_of(fixtures / name);
    return supply::read_sprite(
        std::string(bytes.begin(), bytes.end()), "sprites/" + name,
        [](const std::string& file) { return formats::decode_png(bytes_of(fixtures / file)); }, {});
}

/// The frames shown at each of `ticks` ticks of a player started on `tag`.
std::vector<int> played(const std::shared_ptr<const anim::sprite_sheet>& sheet,
                        const std::string& tag, int ticks) {
    anim::sprite_player p(sheet);
    EXPECT_TRUE(p.play(tag));
    std::vector<int> out{p.frame()};
    for (int t = 1; t < ticks; ++t) {
        p.step();
        out.push_back(p.frame());
    }
    return out;
}

std::string refusal(const std::vector<std::uint8_t>& bytes) {
    const auto palette = test_palette();
    const auto read = supply::read_aseprite_sprite(bytes, "sprites/x.ase", &palette);
    return read ? std::string() : read.error().message;
}

} // namespace

TEST(sprite_ase, milliseconds_become_ticks_each_frame_ending_at_the_tick_nearest_its_end) {
    // (70 ticks a second: 100 ms is 7 ticks; 14 more end at 7.98, tick 8; a frame shorter than
    // half a tick is given its one tick all the same.)
    EXPECT_EQ(supply::ticks_of_milliseconds({100, 14, 250, 50, 7}),
              (std::vector<int>{7, 1, 17, 4, 1}));
    EXPECT_EQ(supply::ticks_of_milliseconds({1000}), (std::vector<int>{70}));
    // A frame of 50 ms is 3.5 ticks: the ends fall on 4, 7, 11, 14 (halves rounded up), so the
    // frames come to the whole's ticks and do not drift.
    EXPECT_EQ(supply::ticks_of_milliseconds({50, 50, 50, 50}), (std::vector<int>{4, 3, 4, 3}));
    EXPECT_EQ(supply::ticks_of_milliseconds({1, 1, 1}), (std::vector<int>{1, 1, 1}));
    EXPECT_EQ(supply::ticks_of_milliseconds({1, 1, 1, 100}), (std::vector<int>{1, 1, 1, 4}))
        << "103 ms end at tick 7: the ticks given to short frames are taken from the next";
}

TEST(sprite_ase, an_aseprite_file_gives_the_sprite_its_json_and_sheet_give_frame_for_frame) {
    // (speaker.json and speaker.png are worked out by tools/aseprite_fixtures.py on their own,
    // from the same drawing, not by the reader.)
    const auto ase = read_ase("speaker.ase");
    ASSERT_TRUE(ase) << ase.error().message;
    const auto json = read_json("speaker.json");
    ASSERT_TRUE(json) << json.error().message;
    ASSERT_EQ(ase->frames.size(), json->frames.size());
    for (std::size_t k = 0; k < ase->frames.size(); ++k) {
        SCOPED_TRACE("frame " + std::to_string(k));
        const auto& a = ase->frames[k];
        const auto& b = json->frames[k];
        EXPECT_EQ(std::tie(a.x, a.y, a.w, a.h), std::tie(b.x, b.y, b.w, b.h));
        EXPECT_EQ(std::tie(a.origin_x, a.origin_y), std::tie(b.origin_x, b.origin_y));
        EXPECT_EQ(a.ticks, b.ticks);
        EXPECT_EQ(a.picture.pixels, b.picture.pixels);
    }
    ASSERT_EQ(ase->tags.size(), json->tags.size());
    for (std::size_t i = 0; i < ase->tags.size(); ++i) {
        EXPECT_EQ(ase->tags[i].name, json->tags[i].name);
        EXPECT_EQ(std::tie(ase->tags[i].from, ase->tags[i].to, ase->tags[i].direction,
                           ase->tags[i].repeat),
                  std::tie(json->tags[i].from, json->tags[i].to, json->tags[i].direction,
                           json->tags[i].repeat));
    }
    EXPECT_EQ(supply::sprite_difference(*json, *ase), "");
    EXPECT_EQ(ase->palette->colors[9], test_palette().colours.colors[9]);
    // The hidden layer (99) and the layer in the hidden group (98) are not drawn; the frame-0
    // corner the body leaves clear is clear.
    for (const auto& f : ase->frames)
        for (const auto v : f.picture.pixels)
            EXPECT_TRUE(v != 99 && v != 98) << int{v};
    EXPECT_EQ(ase->frames[0].picture.pixels[0], 0);
}

TEST(sprite_ase, tags_play_in_their_directions_and_slices_give_the_origin_and_points) {
    auto read = read_ase("speaker.ase");
    ASSERT_TRUE(read) << read.error().message;
    const auto s = std::make_shared<const anim::sprite_sheet>(std::move(*read));
    // Frames of 7, 1, 17, 4 and 1 ticks.
    EXPECT_EQ(played(s, "idle", 9), (std::vector<int>{0, 0, 0, 0, 0, 0, 0, 1, 0}));
    // To and fro over 2 to 4, two passes: 2 (17), 3 (4), 4 (1), 3 (4), 2 (17), then it holds.
    auto talk = played(s, "talk", 45);
    EXPECT_EQ(talk[0], 2);
    EXPECT_EQ(talk[17], 3);
    EXPECT_EQ(talk[21], 4);
    EXPECT_EQ(talk[22], 3);
    EXPECT_EQ(talk[26], 2);
    EXPECT_EQ(talk[44], 2);
    anim::sprite_player p(s);
    p.play("talk");
    for (int t = 0; t < 44; ++t)
        p.step();
    EXPECT_TRUE(p.finished()) << "repeat 2: one pass there and one back";
    EXPECT_EQ(played(s, "back", 2), (std::vector<int>{4, 3}));
    EXPECT_EQ(played(s, "ppr", 1), (std::vector<int>{3}));
    // The origin slice's pivot, from each key on: (5, 7) on frames 0-2, then (1 + 3, 0 + 6).
    EXPECT_EQ(std::pair(s->frames[2].origin_x, s->frames[2].origin_y), std::pair(5, 7));
    EXPECT_EQ(std::pair(s->frames[3].origin_x, s->frames[3].origin_y), std::pair(4, 6));
    // The mouth slice has no pivot: its middle. A key of no size on frame 4 leaves it off.
    EXPECT_EQ(s->point("mouth", 1), (std::optional<std::pair<int, int>>{{5, 3}}));
    EXPECT_EQ(s->point("mouth", 3), (std::optional<std::pair<int, int>>{{4, 5}}));
    EXPECT_EQ(s->point("mouth", 4), std::nullopt);
    EXPECT_EQ(s->tag_index("origin"), -1);
    EXPECT_TRUE(s->points.size() == 1) << "the origin slice is not a point";
}

TEST(sprite_ase, layers_with_uuids_are_read) {
    const auto read = read_ase("uuid.ase");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->frames[0].picture.pixels, std::vector<std::uint8_t>(12, 1));
}

TEST(sprite_ase, a_file_in_full_colour_keeps_its_colours_and_blends_its_layers) {
    // (Two layers: one of an opaque colour but for a clear pixel, and over its left half one half
    // clear in a layer half opaque, so a quarter of it shows.)
    const auto read = read_ase("rgba_layers.ase");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_FALSE(read->palette);
    const auto whole = anim::whole_cut(read->frames[0]);
    ASSERT_EQ(whole.format, content::pixel_format::rgba8);
    ASSERT_EQ(whole.pixels.size(), 4u * 3 * 4);
    const auto at = [&](int x, int y) {
        const auto* const p = &whole.pixels[static_cast<std::size_t>(y * 4 + x) * 4];
        return std::array<int, 4>{p[0], p[1], p[2], p[3]};
    };
    EXPECT_EQ(at(3, 0), (std::array<int, 4>{200, 100, 40, 255}));
    EXPECT_EQ(at(3, 2), (std::array<int, 4>{0, 0, 0, 0})) << "the clear pixel";
    const auto mixed = at(0, 0);
    EXPECT_NEAR(mixed[0], 150, 2);
    EXPECT_NEAR(mixed[1], 75, 2);
    EXPECT_NEAR(mixed[2], 94, 2);
    EXPECT_EQ(mixed[3], 255);
    // What the import writes of it is read back the same.
    const auto sheet = supply::sheet_of(*read);
    ASSERT_EQ(sheet.format, content::pixel_format::rgba8);
    const auto again = supply::read_sprite(
        supply::sprite_json_text(*read, "s.png", ""), "sprites/s.json",
        [&](const std::string&) -> core::result<content::image> { return sheet; }, {});
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(supply::sprite_difference(*again, *read), "");
}

TEST(sprite_ase, what_the_game_cannot_draw_is_refused_saying_why) {
    const struct {
        const char* file;
        const char* says;
    } cases[] = {
        {"rgba_multiply.ase", "the layer 'shade' is blended in another mode than Normal"},
        {"grey.ase", "is in grey"},
        {"other_palette.ase", "its palette differs from the game's (that of the test) in "
                              "entries 5, 9-11"},
        {"transparent3.ase", "its transparent colour is entry 3, and the game's clear colour is "
                             "entry 0"},
        {"tilemap.ase", "the layer 'tiles' is a tilemap"},
        {"no_tags.ase", "has no tags"},
        {"huge.ase", "has 4096 frames of 4096 by 4096, which come to more than 67108864 pixels"},
        {"bomb.ase", "a cel's compressed pixels come to more than its 4 by 3"},
        {"wide_cel.ase", "the cels come to more than 67108864 pixels all told"},
    };
    for (const auto& c : cases) {
        SCOPED_TRACE(c.file);
        const auto why = refusal(bytes_of(fixtures / c.file));
        EXPECT_TRUE(why.starts_with("sprites/x.ase: ")) << why;
        EXPECT_NE(why.find(c.says), std::string::npos) << why;
    }
    // Without a game's palette (a pack whose menus show no palette picture), the file's own.
    const auto own = supply::read_aseprite_sprite(bytes_of(fixtures / "other_palette.ase"),
                                                  "sprites/x.ase", nullptr);
    ASSERT_TRUE(own) << own.error().message;
    EXPECT_EQ(own->palette->colors[9], (content::rgb{1, 2, 3}));
    EXPECT_NE(refusal({}).find("is not an Aseprite file"), std::string::npos);
}

TEST(sprite_ase, a_file_cut_short_or_spoilt_anywhere_is_refused_or_read_never_past_its_end) {
    const auto whole = bytes_of(fixtures / "speaker.ase");
    // Cut at every length: as it is (its header says more than it has), and with the header's
    // size made the length's, so that the reader walks on to where it is cut.
    for (std::size_t n = 0; n < whole.size(); ++n) {
        std::vector<std::uint8_t> cut(whole.begin(),
                                      whole.begin() + static_cast<std::ptrdiff_t>(n));
        ASSERT_NE(refusal(cut), "") << n;
        if (n >= 4) {
            for (int i = 0; i < 4; ++i)
                cut[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(n >> (8 * i));
            ASSERT_NE(refusal(cut), "") << n;
        }
    }
    // Each byte set to 0, 255 and its complement: read or refused, nothing more.
    int read = 0;
    for (std::size_t i = 0; i < whole.size(); ++i)
        for (const int way : {0, 1, 2}) {
            auto spoilt = whole;
            spoilt[i] = way == 0 ? 0 : way == 1 ? 255 : static_cast<std::uint8_t>(~spoilt[i]);
            read += refusal(spoilt).empty() ? 1 : 0;
        }
    EXPECT_GT(read, 0) << "some bytes (pixels, names) may be anything";
    // Runs of bytes changed at random places, the same each run.
    std::uint32_t seed = 12345;
    const auto next = [&seed] {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 8;
    };
    for (int round = 0; round < 3000; ++round) {
        auto spoilt = whole;
        const int changes = 1 + static_cast<int>(next() % 4);
        for (int c = 0; c < changes; ++c)
            spoilt[next() % spoilt.size()] = static_cast<std::uint8_t>(next());
        (void)refusal(spoilt);
    }
    // And the other fixtures cut and spoilt the same way, more coarsely.
    for (const char* name : {"uuid.ase", "bomb.ase", "tilemap.ase"}) {
        const auto file = bytes_of(fixtures / name);
        for (std::size_t n = 0; n < file.size(); n += 7) {
            auto cut = std::vector<std::uint8_t>(file.begin(),
                                                 file.begin() + static_cast<std::ptrdiff_t>(n));
            (void)refusal(cut);
            auto spoilt = file;
            spoilt[n] ^= 0x5A;
            (void)refusal(spoilt);
        }
    }
}

TEST(sprite_ase, the_reader_is_held_to_its_limits_before_it_makes_anything) {
    formats::aseprite_limits small;
    small.pixels = 100;
    const auto too_many = formats::decode_aseprite(bytes_of(fixtures / "speaker.ase"), small);
    ASSERT_FALSE(too_many);
    EXPECT_NE(too_many.error().message.find("which come to more than 100 pixels"),
              std::string::npos)
        << too_many.error().message;
    small = {};
    small.bytes = 1000;
    EXPECT_FALSE(formats::decode_aseprite(bytes_of(fixtures / "speaker.ase"), small));
    const auto read = formats::decode_aseprite(bytes_of(fixtures / "speaker.ase"));
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->durations, (std::vector<int>{100, 14, 250, 50, 7}));
    ASSERT_EQ(read->layers.size(), 6u);
    EXPECT_TRUE(read->layers[0].drawn);
    EXPECT_FALSE(read->layers[1].drawn) << "hidden";
    EXPECT_TRUE(read->layers[2].group);
    EXPECT_TRUE(read->layers[3].drawn) << "in a visible group";
    EXPECT_FALSE(read->layers[5].drawn) << "in a hidden group";
    ASSERT_EQ(read->slices.size(), 2u);
    EXPECT_EQ(read->slices[1].keys.size(), 3u);
}

TEST(sprite_ase, what_the_import_writes_is_read_as_the_same_sprite_keeping_layers_and_hit) {
    const auto ase = read_ase("speaker.ase");
    ASSERT_TRUE(ase) << ase.error().message;
    const auto sheet = supply::sheet_of(*ase);
    EXPECT_EQ(std::pair(sheet.width, sheet.height), std::pair(50, 8));
    const std::string kept =
        R"({"format": 1, "events": {"talk": {"3": "blink"}}, "hit": "pixels", "tags": {}})";
    const auto text = supply::sprite_json_text(*ase, "speaker.png", kept);
    EXPECT_NE(text.find(R"("events": {)"
                        "\n"
                        R"(    "talk": {"3": "blink"})"),
              std::string::npos)
        << text;
    EXPECT_NE(text.find(R"("hit": "pixels")"), std::string::npos) << text;
    EXPECT_NE(supply::sprite_json_text(*ase, "speaker.png", R"({"dye_mask": "suit_dyes.png"})")
                  .find(R"("dye_mask": "suit_dyes.png")"),
              std::string::npos);
    const auto back =
        supply::read_sprite(text, "sprites/speaker.json",
                            [&](const std::string& file) -> core::result<content::image> {
                                EXPECT_EQ(file, "speaker.png");
                                return sheet;
                            },
                            {});
    ASSERT_TRUE(back) << back.error().message << "\n" << text;
    EXPECT_EQ(supply::sprite_difference(*back, *ase), "");
    EXPECT_EQ(back->hit, anim::sprite_hit::pixels);
    EXPECT_EQ(back->tags[static_cast<std::size_t>(back->tag_index("talk"))].events.size(), 1u);
    // A sprite that is not the .ase's is told where it first differs.
    auto other = *back;
    other.frames[3].ticks += 1;
    EXPECT_EQ(supply::sprite_difference(other, *ase),
              "frame 3 is shown for 5 ticks, in the .ase 4");
}

TEST(sprite_ase, a_cel_far_wider_than_the_canvas_linked_through_every_frame_is_read_at_once) {
    // (A cel of 65535 x 64 on a canvas of 1 x 64, linked from 1023 frames: only the column on the
    // canvas is composed, once a frame.)
    const auto bytes = bytes_of(fixtures / "wide_linked.ase");
    const auto start = std::chrono::steady_clock::now();
    const auto read = formats::decode_aseprite(bytes);
    const auto took = std::chrono::steady_clock::now() - start;
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->frames.size(), 1024u);
    EXPECT_EQ(read->frames[1023].pixels, std::vector<std::uint8_t>(64, 1));
    EXPECT_LT(std::chrono::duration_cast<std::chrono::milliseconds>(took).count(), 1000);
}

TEST(sprite_ase, chained_links_odd_palettes_and_too_much_composing_are_refused) {
    EXPECT_NE(refusal(bytes_of(fixtures / "chain.ase"))
                  .find("frame 2, chunk 0: a cel of layer 0 is linked to frame 1, whose cel is "
                        "itself linked"),
              std::string::npos);
    EXPECT_NE(refusal(bytes_of(fixtures / "palette_flags.ase"))
                  .find("a palette entry has flags (2) that are not read"),
              std::string::npos);
    EXPECT_NE(refusal(bytes_of(fixtures / "old_palette_runs.ase"))
                  .find("an old palette of more than one run of colours is not read"),
              std::string::npos);
    // (The speaker's drawn cels come to some hundreds of pixels on the canvas: a cap of 100
    // refuses it before a frame is composed.)
    formats::aseprite_limits small;
    small.work = 100;
    const auto busy = formats::decode_aseprite(bytes_of(fixtures / "speaker.ase"), small);
    ASSERT_FALSE(busy);
    EXPECT_NE(busy.error().message.find("its frames' drawn cels come to more than 100 pixels on "
                                        "the canvas all told"),
              std::string::npos)
        << busy.error().message;
}

TEST(sprite_ase, a_frame_of_no_milliseconds_takes_the_files_speed_or_else_one_tick) {
    const auto with_speed = read_ase("zero_ms.ase");
    ASSERT_TRUE(with_speed) << with_speed.error().message;
    EXPECT_EQ(with_speed->frames[0].ticks, 7) << "the header's 100 ms";
    const auto without = read_ase("zero_ms_no_speed.ase");
    ASSERT_TRUE(without) << without.error().message;
    EXPECT_EQ(without->frames[0].ticks, 1);
}
