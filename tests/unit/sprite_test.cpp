// Sprites: the player (tags, directions, repeats, chains, events, mirrors), the reader of a sprite
// and of a speaker that is one, the drawing (flipped, scaled, remapped), the hit test, a speaker
// that talks while a node's words are said, and the talk pages drawing one through their real
// screens: the plain page of the example pack small-flight, and a translator of a copy of
// small-trade whose speaker is made a sprite.
#include "formats/modern/png.h"
#include "games/common/animation/sprite.h"
#include "games/common/campaign/campaign.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/sprite_draw.h"
#include "games/common/ui/ui.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/supply/sprite_ase.h"
#include "games/wide/supply/sprite_json.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "temp_root.h"
#include "vfs/vfs.h"
#include "wide/formats/png_read.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace anim = games::animation;
namespace supply = games::supply;
namespace fs = std::filesystem;

/// A sheet of `n` frames side by side, 4 x 3 each, frame k in colour k + 1, its top left pixel
/// clear.
content::image strip(int n) {
    content::image s;
    s.width = 4 * n, s.height = 3;
    s.pixels.assign(static_cast<std::size_t>(s.width) * 3, 0);
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < s.width; ++x)
            if (!(x % 4 == 0 && y == 0))
                s.pixels[static_cast<std::size_t>(y * s.width + x)] =
                    static_cast<std::uint8_t>(x / 4 + 1);
    s.pal.emplace();
    s.pal_first = 0, s.pal_last = 255;
    return s;
}

/// The frames of a strip of `n`, each shown for `ticks[k]` ticks.
std::string frames_of(const std::vector<int>& ticks) {
    std::string out = "[";
    for (std::size_t k = 0; k < ticks.size(); ++k)
        out += (k ? ", " : "") + std::string("{\"cut\": [") + std::to_string(4 * k) +
               ", 0, 4, 3], \"origin\": [1, 2], \"ticks\": " + std::to_string(ticks[k]) + "}";
    return out + "]";
}

core::result<anim::sprite_sheet> read(const std::string& text, int frames = 4,
                                      supply::sprite_loader layers = {}) {
    return supply::read_sprite(
        text, "sprites/test.json",
        [frames](const std::string& file) -> core::result<content::image> {
            if (file == "short.png") { // (a picture that has not the pixels it says)
                auto cut = strip(frames);
                cut.pixels.resize(3);
                return cut;
            }
            return strip(frames);
        },
        layers);
}

std::shared_ptr<const anim::sprite_sheet> sheet_of(const std::string& text, int frames = 4) {
    auto s = read(text, frames);
    EXPECT_TRUE(s) << (s ? "" : s.error().message);
    return s ? std::make_shared<const anim::sprite_sheet>(std::move(*s)) : nullptr;
}

std::string sprite_text(const std::string& tags, const std::vector<int>& ticks = {2, 1, 3, 1},
                        const std::string& more = "") {
    return R"({"format": 1, "sheet": "s.png", "frames": )" + frames_of(ticks) + R"(, "tags": )" +
           tags + more + "}";
}

/// The frames shown at each of `ticks` ticks, the first as the tag is played.
std::vector<int> played(anim::sprite_player& p, int ticks) {
    std::vector<int> out{p.frame()};
    for (int t = 1; t < ticks; ++t) {
        p.step();
        out.push_back(p.frame());
    }
    return out;
}

} // namespace

TEST(sprite_player, a_tag_shows_each_frame_for_its_own_ticks_forward_and_round_again) {
    const auto s = sheet_of(sprite_text(R"({"all": {"from": 0, "to": 3}})"));
    anim::sprite_player p(s);
    ASSERT_TRUE(p.play("all"));
    EXPECT_EQ(played(p, 10), (std::vector<int>{0, 0, 1, 2, 2, 2, 3, 0, 0, 1}));
    EXPECT_EQ(p.passes(), 1);
    EXPECT_FALSE(p.finished());
    EXPECT_FALSE(p.play("none")) << "a tag the sprite has not";
}

TEST(sprite_player, reverse_and_to_and_fro_do_not_show_the_end_frames_twice) {
    const std::vector<int> one{1, 1, 1, 1};
    const auto s = sheet_of(sprite_text(R"({"back": {"from": 0, "to": 3, "direction": "reverse"},
        "pp": {"from": 0, "to": 3, "direction": "pingpong"},
        "ppr": {"from": 1, "to": 3, "direction": "pingpong_reverse"},
        "one": {"from": 2, "to": 2, "direction": "pingpong"}})",
                                        one));
    anim::sprite_player p(s);
    p.play("back");
    EXPECT_EQ(played(p, 6), (std::vector<int>{3, 2, 1, 0, 3, 2}));
    p.play("pp");
    EXPECT_EQ(played(p, 10), (std::vector<int>{0, 1, 2, 3, 2, 1, 0, 1, 2, 3}));
    p.play("ppr");
    EXPECT_EQ(played(p, 7), (std::vector<int>{3, 2, 1, 2, 3, 2, 1}));
    p.play("one");
    EXPECT_EQ(played(p, 3), (std::vector<int>{2, 2, 2}));
}

TEST(sprite_player, a_tag_that_repeats_ends_holding_its_last_frame_or_plays_its_next) {
    const std::vector<int> one{1, 1, 1, 1};
    const auto s = sheet_of(sprite_text(R"({"twice": {"from": 0, "to": 1, "repeat": 2},
        "wave": {"from": 0, "to": 2, "direction": "pingpong", "repeat": 2, "next": "rest"},
        "rest": {"from": 3, "to": 3}})",
                                        one));
    anim::sprite_player p(s);
    p.play("twice");
    EXPECT_EQ(played(p, 4), (std::vector<int>{0, 1, 0, 1}));
    p.step();
    EXPECT_TRUE(p.finished());
    EXPECT_TRUE(p.ended());
    p.step();
    EXPECT_EQ(p.frame(), 1) << "it holds its last frame";
    EXPECT_FALSE(p.ended()) << "told once";
    // To and fro twice is there and back: then the tag it names, at once.
    p.play("wave");
    EXPECT_EQ(played(p, 7), (std::vector<int>{0, 1, 2, 1, 0, 3, 3}));
    EXPECT_EQ(p.tag(), s->tag_index("rest"));
    EXPECT_FALSE(p.finished());
}

TEST(sprite_player, events_fire_once_as_their_frame_comes_up_and_a_mirror_is_flipped) {
    const auto s =
        sheet_of(sprite_text(R"({"walk": {"from": 0, "to": 3, "mirror_as": "walk_w"}})",
                             {2, 1, 3, 1}, R"(, "events": {"walk": {"0": "step", "2": "step2"}})"));
    anim::sprite_player p(s);
    p.play("walk");
    EXPECT_EQ(p.events(), (std::vector<std::string>{"step"}))
        << "the first frame's, as it is played";
    EXPECT_FALSE(p.flipped());
    std::vector<std::string> all;
    bool looped = false;
    for (int t = 0; t < 14; ++t) {
        p.step();
        for (const auto& e : p.events())
            all.push_back(e);
        looped = looped || p.looped();
    }
    // (Seven ticks a pass: the second pass's first frame at tick 7, the third's at 14.)
    EXPECT_EQ(all, (std::vector<std::string>{"step2", "step", "step2", "step"}));
    EXPECT_TRUE(looped);
    p.step();
    p.play("walk_w");
    EXPECT_TRUE(p.flipped());
    EXPECT_EQ(p.events(), (std::vector<std::string>{"step"})) << "a mirror takes its tag's events";
}

TEST(sprite_reader, a_sprite_is_read_with_its_frames_cut_its_tags_points_and_layers) {
    const auto mouth =
        sheet_of(sprite_text(R"({"talk": {"from": 0, "to": 1}, "shut": {"from": 0, "to": 0}})"));
    auto s = read(
        sprite_text(R"({"idle": {"from": 0, "to": 1}, "talk": {"from": 2, "to": 3}})", {2, 1, 3, 1},
                    R"(, "points": {"mouth": [{"at": [2, 1], "to": 1}, {"at": [3, 1], "from": 2}]},
                                 "layers": {"lips": {"sprite": "mouth", "at_point": "mouth", "tags": {"idle": "shut"}}},
                                 "hit": "pixels")"),
        4, [&](const std::string& name) -> core::result<std::shared_ptr<const anim::sprite_sheet>> {
            EXPECT_EQ(name, "mouth");
            return mouth;
        });
    ASSERT_TRUE(s) << s.error().message;
    ASSERT_EQ(s->frames.size(), 4U);
    EXPECT_EQ(s->frames[2].picture.pixels[5], 3)
        << "frame 2 is cut from the third part of the sheet";
    EXPECT_EQ(s->frames[2].origin_x, 1);
    EXPECT_EQ(s->frames[2].ticks, 3);
    EXPECT_EQ(s->tags.size(), 2U);
    EXPECT_EQ(s->point("mouth", 1), (std::pair{2, 1}));
    EXPECT_EQ(s->point("mouth", 3), (std::pair{3, 1}));
    EXPECT_FALSE(s->point("nose", 0));
    ASSERT_EQ(s->layers.size(), 1U);
    EXPECT_EQ(s->layers[0].tags.at("idle"), "shut");
    EXPECT_EQ(s->hit, anim::sprite_hit::pixels);
}

TEST(sprite_reader, what_is_wrong_is_refused_naming_the_file_and_the_place) {
    const std::string tags = R"({"idle": {"from": 0, "to": 3}})";
    const std::vector<std::pair<std::string, std::string>> cases = {
        {sprite_text(tags, {1, 1, 1, 1}, R"(, "colour": 3)"), "'colour' is not a key of a sprite"},
        {R"({"format": 2, "sheet": "s.png", "frames": [], "tags": {}})", "'format' must be 1"},
        {R"({"format": 1, "sheet": "s.png", "frames": [{"cut": [12, 0, 8, 3], "ticks": 1}], "tags": {"a": {"from": 0, "to": 0}}})",
         "'frames' 0 is not wholly inside the sheet s.png (16 by 3)"},
        {R"({"format": 1, "sheet": "s.png", "frames": [{"cut": [0, 0, 4, 3]}], "tags": {"a": {"from": 0, "to": 0}}})",
         "'frames' 0 has no 'ticks'"},
        {sprite_text(tags, {1, 7001, 1, 1}),
         "'frames' 1 'ticks' must be a whole number from 1 to 7000"},
        {sprite_text(tags, {1, 0, 1, 1}), "'frames' 1 'ticks' must be"},
        {sprite_text(R"({"idle": {"from": 0, "to": 4}})"),
         "'tags' idle 'to' must be a frame of the sprite, 0 to 3"},
        {sprite_text(R"({"idle": {"from": 2, "to": 1}})"), "'from' must not be after 'to'"},
        {sprite_text(
             R"({"idle": {"from": 0, "to": 1}, "talk": {"from": 2, "to": 3, "mirror_as": "idle"}})"),
         "'tags' talk 'mirror_as' names 'idle', which is a tag already"},
        {sprite_text(R"({"idle": {"from": 0, "to": 1, "next": "gone"}})"),
         "'tags' idle 'next' must name a tag"},
        {sprite_text(R"({"idle": {"from": 0, "to": 1}})", {1, 1, 1, 1},
                     R"(, "events": {"idle": {"3": "late"}})"),
         "'events' idle '3' is not a frame of the tag (0 to 1)"},
        {sprite_text(tags, {1, 1, 1, 1}, R"(, "events": {"talk": {"0": "x"}})"),
         "there is no tag 'talk'"},
        {sprite_text(tags, {1, 1, 1, 1},
                     R"(, "points": {"m": [{"at": [0, 0], "to": 2}, {"at": [1, 1], "from": 2}]})"),
         "'points' m: frame 2 is given twice"},
        {sprite_text(
             tags, {1, 1, 1, 1},
             R"(, "points": {"m": {"at": [0, 0]}}, "layers": {"l": {"sprite": "gone", "at_point": "m"}})"),
         "'layers' l 'sprite': sprites/gone.json: there is no such file"},
        {sprite_text(tags, {1, 1, 1, 1},
                     R"(, "layers": {"l": {"sprite": "gone", "at_point": "nose"}})"),
         "'layers' l 'at_point' must name a point of 'points'"},
        {sprite_text(tags, {1, 1, 1, 1}, R"(, "hit": "round")"),
         "'hit' must be \"box\" or \"pixels\""},
        {R"({"format": 1, "sheet": "short.png", "frames": [{"cut": [0, 0, 4, 3], "ticks": 1}], "tags": {"a": {"from": 0, "to": 0}}})",
         "'sheet' must be a palette picture"},
    };
    for (const auto& [text, why] : cases) {
        const auto s = read(
            text, 4,
            [](const std::string& name) -> core::result<std::shared_ptr<const anim::sprite_sheet>> {
                return core::fail(core::errc::invalid,
                                  "sprites/" + name + ".json: there is no such file");
            });
        ASSERT_FALSE(s) << text;
        EXPECT_NE(s.error().message.find("sprites/test.json: "), std::string::npos)
            << s.error().message;
        EXPECT_NE(s.error().message.find(why), std::string::npos)
            << s.error().message << "\n want: " << why;
    }
    // A layer's sprite with layers of its own, and a sprite with layers where none may be.
    auto layered = sheet_of(sprite_text(tags, {1, 1, 1, 1}));
    auto deep = std::make_shared<anim::sprite_sheet>(*layered);
    deep->layers.push_back({"x", "y", "m", {}, layered});
    const auto nested = read(
        sprite_text(
            tags, {1, 1, 1, 1},
            R"(, "points": {"m": {"at": [0, 0]}}, "layers": {"l": {"sprite": "deep", "at_point": "m"}})"),
        4, [&](const std::string&) -> core::result<std::shared_ptr<const anim::sprite_sheet>> {
            return deep;
        });
    ASSERT_FALSE(nested);
    EXPECT_NE(nested.error().message.find("which has layers of its own"), std::string::npos)
        << nested.error().message;
    const auto none = read(sprite_text(
        tags, {1, 1, 1, 1},
        R"(, "points": {"m": {"at": [0, 0]}}, "layers": {"l": {"sprite": "deep", "at_point": "m"}})"));
    ASSERT_FALSE(none);
    EXPECT_NE(none.error().message.find("may not have layers of its own"), std::string::npos);
}

TEST(sprite_player, a_tag_may_end_in_a_tag_a_mirror_as_makes) {
    const auto s = sheet_of(sprite_text(R"({"walk": {"from": 0, "to": 1, "mirror_as": "walk_w"},
        "turn": {"from": 2, "to": 3, "repeat": 1, "next": "walk_w"}})",
                                        {1, 1, 1, 1}));
    anim::sprite_player p(s);
    p.play("turn");
    EXPECT_EQ(played(p, 4), (std::vector<int>{2, 3, 0, 1}));
    EXPECT_EQ(p.tag(), s->tag_index("walk_w"));
    EXPECT_TRUE(p.flipped());
    // (A `next` that names neither a tag nor a mirror is refused, saying both.)
    const auto bad = read(
        sprite_text(R"({"walk": {"from": 0, "to": 1, "mirror_as": "walk_w", "next": "walk_e"}})"));
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find(
                  "'tags' walk 'next' must name a tag of 'tags' or one a 'mirror_as' makes"),
              std::string::npos)
        << bad.error().message;
}

TEST(sprite_reader, frames_whose_cuts_come_to_more_than_64_megapixels_are_refused) {
    // A sheet of 1024 by 64 (65536 pixels): 1024 whole cuts are 64 MPx, one more is too many.
    const auto big = [](int count) {
        std::string frames = "[";
        for (int k = 0; k < count; ++k)
            frames += std::string(k ? ", " : "") + R"({"cut": [0, 0, 1024, 64], "ticks": 1})";
        return R"({"format": 1, "sheet": "big.png", "frames": )" + frames +
               R"(], "tags": {"all": {"from": 0, "to": 0}}})";
    };
    const auto load = [](const std::string&) -> core::result<content::image> {
        content::image sheet;
        sheet.width = 1024, sheet.height = 64;
        sheet.pixels.assign(1024 * 64, 1);
        return sheet;
    };
    const auto at_most = supply::read_sprite(big(1024), "sprites/big.json", load, {});
    EXPECT_TRUE(at_most) << (at_most ? "" : at_most.error().message);
    const auto over = supply::read_sprite(big(1025), "sprites/big.json", load, {});
    ASSERT_FALSE(over);
    EXPECT_NE(over.error().message.find("sprites/big.json: 'frames' 1024: the frames' cuts come to "
                                        "more than 67108864 pixels (64 MPx) all told"),
              std::string::npos)
        << over.error().message;
}

TEST(sprite_reader, a_speaker_names_a_sprite_with_the_tags_it_plays) {
    const auto s = sheet_of(sprite_text(
        R"({"idle": {"from": 0, "to": 1}, "talk": {"from": 2, "to": 3}, "rest": {"from": 0, "to": 0}})"));
    const auto load =
        [&](const std::string& name) -> core::result<std::shared_ptr<const anim::sprite_sheet>> {
        if (name == "face")
            return s;
        return core::fail(core::errc::invalid, "sprites/" + name + ".json: there is no such file");
    };
    auto read = supply::read_sprite_speaker(
        R"({"kind": "sprite", "sprite": "face", "at": [20, 30], "idle": "rest", "space": [64, 40],
            "speaker": "Someone", "species": 2, "terrain": "hall", "talk_ticks": {"least": 10, "per_letter": 2, "most": 30}})",
        "scenes/2d/face.json", load);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->idle, "rest");
    EXPECT_EQ(read->talk, "talk");
    EXPECT_EQ(read->at_x, 20);
    EXPECT_EQ(read->talk_ticks(3), 16);
    EXPECT_EQ(read->talk_ticks(100), 30) << "at most 'most'";
    EXPECT_EQ(read->talk_ticks(0), 10);
    EXPECT_TRUE(supply::is_sprite_scene(R"({"kind": "sprite"})"));
    EXPECT_FALSE(supply::is_sprite_scene(R"({"kind": "speaker"})"));
    // (Where a flip-book is wanted, a sprite speaker is refused saying what it is.)
    const auto as_flip_book = supply::read_flipbook_scene(
        R"({"kind": "sprite", "sprite": "face", "at": [0, 0]})", "scenes/2d/face.json",
        [](const std::string&) -> core::result<content::image> { return strip(1); });
    ASSERT_FALSE(as_flip_book);
    EXPECT_NE(as_flip_book.error().message.find(
                  "is a sprite speaker, which only a conversation's 'pan' shows"),
              std::string::npos)
        << as_flip_book.error().message;
    for (
        const auto& [text, why] : std::vector<std::pair<std::string, std::string>>{
            {R"({"kind": "sprite", "sprite": "face", "at": [0, 0], "talk": "shout"})",
             "'talk': the sprite face has no tag 'shout'"},
            {R"({"kind": "sprite", "sprite": "gone", "at": [0, 0]})",
             "'sprite': sprites/gone.json: there is no such file"},
            {R"({"kind": "sprite", "sprite": "face"})", "'at' is needed"},
            {R"({"kind": "sprite", "sprite": "face", "at": [0, 0], "loop": [0]})",
             "'loop' is not a key of a sprite speaker"},
            {R"({"kind": "sprite", "sprite": "face", "at": [0, 0], "talk_ticks": {"least": 9, "most": 3}})",
             "'talk_ticks' must be an object whose 'most' is not below its 'least'"},
            {R"({"kind": "sprite", "sprite": "face", "at": [0, 0], "talk_ticks": {"least": 2000}})",
             "'talk_ticks' must be an object whose 'least' is not above 'most', which is 1400 "
             "where it is not given"}}) {
        const auto bad = supply::read_sprite_speaker(text, "scenes/2d/face.json", load);
        ASSERT_FALSE(bad) << text;
        EXPECT_NE(bad.error().message.find("scenes/2d/face.json: " + why), std::string::npos)
            << bad.error().message;
    }
}

TEST(sprite_draw, a_frame_is_drawn_at_its_origin_flipped_about_it_scaled_and_remapped) {
    const auto s = sheet_of(sprite_text(R"({"idle": {"from": 0, "to": 3}})"));
    render::indexed_renderer r;
    r.begin_frame({40, 30});
    r.clear(0, 0);
    // Frame 1 (colour 2) with its origin (1, 2) at (10, 10): its top left at (9, 8), clear there.
    screens::draw_sprite_frame(r, {}, 10, 10, *s, 1, false);
    EXPECT_EQ(r.get_pixel(0, 9, 8), 0);
    EXPECT_EQ(r.get_pixel(0, 10, 8), 2);
    EXPECT_EQ(r.get_pixel(0, 12, 10), 2);
    EXPECT_EQ(r.get_pixel(0, 13, 10), 0);
    // Flipped about the origin: the frame lies from 8 to 11, its clear pixel at the right.
    r.clear(0, 0);
    screens::draw_sprite_frame(r, {}, 10, 10, *s, 1, true);
    EXPECT_EQ(r.get_pixel(0, 11, 8), 0);
    EXPECT_EQ(r.get_pixel(0, 8, 8), 2);
    EXPECT_EQ(r.get_pixel(0, 7, 8), 0);
    // Remapped: colour 2 shown as 9.
    auto remap = screens::sprite_dye::none();
    remap.table[2] = 9;
    r.clear(0, 0);
    screens::draw_sprite_frame(r, {}, 10, 10, *s, 1, false, &remap);
    EXPECT_EQ(r.get_pixel(0, 10, 8), 9);
    EXPECT_EQ(r.get_pixel(0, 9, 8), 0) << "0 stays clear";
    // At twice the size: from (18, 16), 8 by 6, sampled as the renderer stretches every picture
    // (each pixel of it taken at the middle of its place: the first column and row are one wide).
    r.clear(0, 0);
    screens::draw_sprite_frame(r, {}, 20, 20, *s, 1, false, nullptr, {2, 1});
    EXPECT_EQ(r.get_pixel(0, 17, 17), 0);
    EXPECT_EQ(r.get_pixel(0, 18, 16), 0) << "the clear pixel";
    EXPECT_EQ(r.get_pixel(0, 19, 16), 2);
    EXPECT_EQ(r.get_pixel(0, 18, 17), 2);
    EXPECT_EQ(r.get_pixel(0, 24, 19), 2);
    EXPECT_EQ(r.get_pixel(0, 26, 19), 0);
    EXPECT_EQ(r.get_pixel(0, 20, 20), 2);
    EXPECT_EQ(r.get_pixel(0, 20, 22), 0) << "no lower than its six rows";
}

TEST(sprite_draw, a_point_hits_the_frame_by_its_box_or_its_pixels_flipped_or_not) {
    auto s = std::make_shared<anim::sprite_sheet>(
        *sheet_of(sprite_text(R"({"idle": {"from": 0, "to": 3}})")));
    // From the origin (1, 2): the frame is from -1 to 2 across and -2 to 0 down; its clear pixel at
    // (-1, -2).
    EXPECT_TRUE(anim::sprite_hits(*s, 0, false, -1, -2));
    EXPECT_FALSE(anim::sprite_hits(*s, 0, false, 3, 0));
    EXPECT_FALSE(anim::sprite_hits(*s, 0, false, 0, 1));
    s->hit = anim::sprite_hit::pixels;
    EXPECT_FALSE(anim::sprite_hits(*s, 0, false, -1, -2));
    EXPECT_TRUE(anim::sprite_hits(*s, 0, false, 0, -2));
    // Flipped, the clear pixel is at (1, -2).
    EXPECT_FALSE(anim::sprite_hits(*s, 0, true, 1, -2));
    EXPECT_TRUE(anim::sprite_hits(*s, 0, true, -1, -2));
    EXPECT_FALSE(anim::sprite_hits(*s, 9, false, 0, 0));
}

TEST(sprite_speaker, it_talks_for_its_words_then_rests_and_its_layer_follows_at_its_point) {
    const auto mouth =
        sheet_of(sprite_text(R"({"talk": {"from": 1, "to": 2}, "shut": {"from": 0, "to": 0}})"));
    auto face = read(
        sprite_text(
            R"({"idle": {"from": 0, "to": 1}, "talk": {"from": 2, "to": 3}})", {2, 1, 3, 1},
            R"(, "points": {"m": {"at": [3, 0]}}, "layers": {"lips": {"sprite": "mouth", "at_point": "m", "tags": {"idle": "shut"}}})"),
        4, [&](const std::string&) -> core::result<std::shared_ptr<const anim::sprite_sheet>> {
            return mouth;
        });
    ASSERT_TRUE(face) << face.error().message;
    auto speaker = std::make_shared<anim::sprite_speaker>();
    speaker->sheet = std::make_shared<const anim::sprite_sheet>(std::move(*face));
    speaker->at_x = 5, speaker->at_y = 6;
    speaker->least = 3, speaker->per_letter = 1, speaker->most = 50;
    screens::sprite_speaker_view v(speaker);
    EXPECT_FALSE(v.talking());
    EXPECT_EQ(v.body().frame(), 0);
    EXPECT_EQ(v.layer(0).frame(), 0) << "the layer's tag for idle";
    v.speak(screens::spoken_letters("Hi\r there"));
    EXPECT_TRUE(v.talking());
    EXPECT_EQ(v.body().frame(), 2);
    EXPECT_EQ(v.layer(0).frame(), 1);
    for (int t = 0; t < 9; ++t)
        v.step();
    EXPECT_TRUE(v.talking()) << "3 ticks and one a letter: 10";
    v.step();
    EXPECT_FALSE(v.talking());
    EXPECT_EQ(v.body().tag(), speaker->sheet->tag_index("idle"));
    EXPECT_EQ(v.layer(0).frame(), 0);
    // Drawn: the face's origin at (5, 6) of the scene at (10, 0), the mouth's origin at the face's
    // point.
    render::indexed_renderer r;
    r.begin_frame({40, 20});
    r.clear(0, 0);
    v.draw(r, {}, 10, 0);
    // (The face's frame 0, from (14, 4); the mouth's frame 0, origin (1, 2), at (14 + 3, 4 + 0):
    // from (16, 2).)
    EXPECT_EQ(r.get_pixel(0, 15, 5), 1);
    EXPECT_EQ(r.get_pixel(0, 17, 2), 1);
    EXPECT_EQ(r.get_pixel(0, 16, 2), 0) << "the mouth's clear corner shows what is under it";
    EXPECT_EQ(v.space(), (std::pair{8, 7}))
        << "what the first frame reaches, where no space is given";
    // Words of no ticks (a 'least' of 0, no letters) are not talked: it rests at once.
    auto quick = std::make_shared<anim::sprite_speaker>(*speaker);
    quick->least = 0;
    screens::sprite_speaker_view hushed(quick);
    hushed.speak(screens::spoken_letters(" \r "));
    EXPECT_FALSE(hushed.talking());
    EXPECT_EQ(hushed.body().tag(), speaker->sheet->tag_index("idle"));
    hushed.speak(2);
    EXPECT_TRUE(hushed.talking());
    EXPECT_EQ(hushed.body().tag(), speaker->sheet->tag_index("talk"));
}

namespace {

const fs::path source = STARSPEED_SOURCE_DIR;

/// The pack in `dir`, run as the launcher runs it, with a new game begun.
struct loaded_pack {
    long_ebb_tests::long_ebb_run run;
    games::common::campaign* game = nullptr;
    explicit loaded_pack(const fs::path& dir)
        : run(test_files::temp_root() / ("sprite_saves_" + dir.filename().string()), dir.string()) {
        const auto started = run.start();
        EXPECT_TRUE(started);
        if (started && run.game->begin_new_game(1))
            game = run.game;
    }
};

/// Runs `talk` a tick, then draws it on `r` and gives the picture's indices.
std::vector<std::uint8_t> tick_and_draw(ui::screen& talk, render::renderer& r,
                                        const content::font& font) {
    input::bindings b = ui::default_bindings();
    input::input_state in(b);
    ui::theme theme;
    ui::screen_context ctx{r, in, font, theme, 9};
    ctx.layout = talk.layout();
    talk.update(ctx);
    r.begin_frame(talk.layout());
    talk.draw(ctx);
    return r.screen_image().pixels;
}

/// Gives `r` small-flight's palette, as the pages before a talk leave it: a sprite in full colour
/// is drawn in the nearest of the renderer's colours.
void take_flight_palette(render::indexed_renderer& r) {
    std::ifstream in(source / "packs/examples/small-flight/pictures/title.png", std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), {});
    const auto title =
        formats::decode_png({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
    ASSERT_TRUE(title && title->pal);
    r.set_palette(0, title->pal->colors);
}

} // namespace

TEST(sprite_talk, the_plain_talk_page_draws_the_wardens_sprite_talking_then_resting) {
    loaded_pack run(source / "packs/examples/small-flight");
    ASSERT_NE(run.game, nullptr);
    auto page = run.game->meet(3, 1);
    auto* talk = dynamic_cast<games::screens::conversation_screen*>(page.get());
    ASSERT_NE(talk, nullptr);
    ASSERT_FALSE(talk->has_translator());
    const auto* speaker = talk->speaker_sprite();
    ASSERT_NE(speaker, nullptr) << "the conversation's pan is a sprite speaker";
    render::indexed_renderer r;
    take_flight_palette(r);
    // (Into the talk tag's second frame, where her head is a pixel lower than at rest.)
    std::vector<std::uint8_t> talking;
    for (int t = 0; t < 14; ++t)
        talking = tick_and_draw(*page, r, run.game->font());
    EXPECT_EQ(speaker->body().frame(), 5);
    EXPECT_TRUE(speaker->talking());
    // The warden's face (the palette's teal, 233) is in the scene's frame; nothing else draws it.
    const auto teal = std::ranges::count(talking, std::uint8_t{233});
    EXPECT_GT(teal, 100);
    const auto m = games::screens::default_metrics_for({1280, 720, true}, run.game->font());
    const auto g = games::screens::default_talk_geometry_for(m, 1);
    const int width = r.screen_image().width;
    for (std::size_t i = 0; i < talking.size(); ++i)
        if (talking[i] == 233) {
            ASSERT_TRUE(games::screens::in_rect(g.scene, static_cast<int>(i) % width,
                                                static_cast<int>(i) / width))
                << "a pixel of the speaker outside the scene's frame";
        }
    // Once the words are said (70 ticks and 3 a letter, at most 700), the warden rests.
    std::vector<std::uint8_t> resting;
    for (int t = 0; t < 700 && speaker->talking(); ++t)
        resting = tick_and_draw(*page, r, run.game->font());
    EXPECT_FALSE(speaker->talking());
    EXPECT_EQ(speaker->body().tag(), speaker->speaker().sheet->tag_index("idle"));
    EXPECT_EQ(speaker->layer(0).frame(), 0) << "the mouth is shut";
    EXPECT_NE(resting, talking);
}

TEST(sprite_talk, a_translators_speaker_that_is_a_sprite_is_drawn_over_its_terrain) {
    const auto dir = test_files::temp_root() / "sprite_small_trade";
    fs::remove_all(dir);
    fs::copy(source / "packs/examples/small-trade", dir, fs::copy_options::recursive);
    fs::create_directories(dir / "sprites");
    for (const char* file : {"warden.json", "warden.png"})
        fs::copy_file(source / "packs/examples/small-flight/sprites" / file,
                      dir / "sprites" / file);
    // (The mouth is brought in from its Aseprite file as its JSON and sheet, as the pack tool's
    // import writes them.)
    {
        std::ifstream in(source / "packs/examples/small-flight/sprites/warden_mouth.ase",
                         std::ios::binary);
        const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),
                                              std::istreambuf_iterator<char>()};
        const auto mouth = supply::read_aseprite_sprite(bytes, "sprites/warden_mouth.ase", nullptr);
        ASSERT_TRUE(mouth) << mouth.error().message;
        std::ofstream(dir / "sprites/warden_mouth.json", std::ios::binary)
            << supply::sprite_json_text(*mouth, "warden_mouth.png", "");
        const auto png = formats::encode_png(supply::sheet_of(*mouth));
        ASSERT_TRUE(png);
        std::ofstream(dir / "sprites/warden_mouth.png", std::ios::binary)
            .write(reinterpret_cast<const char*>(png->data()),
                   static_cast<std::streamsize>(png->size()));
    }
    std::ofstream(dir / "scenes/2d/wickers.json")
        << R"({"kind": "sprite", "sprite": "warden", "space": [1280, 720], "at": [920, 600]})";
    loaded_pack run(dir);
    ASSERT_NE(run.game, nullptr);
    auto page = run.game->meet(3, 1);
    auto* talk = dynamic_cast<games::screens::conversation_screen*>(page.get());
    ASSERT_NE(talk, nullptr);
    ASSERT_TRUE(talk->has_translator()) << "the scene is the terrain alone, the sprite over it";
    ASSERT_NE(talk->speaker_sprite(), nullptr);
    render::indexed_renderer r;
    tick_and_draw(*page, r, run.game->font());
    // (The sheet is drawn for a scene four times the terrain's 320 across.)
    // The middle of the warden's face: frame 4 (talking, the head at rest, its middle at (40, 34))
    // has its origin (40, 95) at (230, 150) of the terrain, which is at the layout's corner (0, 0).
    EXPECT_EQ(r.get_pixel(0, 230 - 1, 150 - 95 + 34), 233);
    EXPECT_EQ(talk->speaker_sprite()->body().frame(), 4);
}

TEST(sprite_talk, a_terrains_sprites_play_over_it_and_one_that_cannot_be_read_stops_the_game) {
    const auto dir = test_files::temp_root() / "sprite_moving_terrain";
    fs::remove_all(dir);
    fs::copy(source / "packs/examples/small-trade", dir, fs::copy_options::recursive);
    // (A sheet of two frames of one colour each, three ticks to a frame.)
    content::image sheet;
    sheet.width = 8, sheet.height = 4, sheet.format = content::pixel_format::rgba8;
    for (int i = 0; i < 32; ++i) {
        const bool first = i % 8 < 4;
        sheet.pixels.insert(sheet.pixels.end(), {static_cast<std::uint8_t>(first ? 255 : 1), 2,
                                                 static_cast<std::uint8_t>(first ? 3 : 254), 255});
    }
    const auto png = formats::encode_png(sheet);
    ASSERT_TRUE(png);
    std::ofstream(dir / "sprites/fire.png", std::ios::binary)
        .write(reinterpret_cast<const char*>(png->data()),
               static_cast<std::streamsize>(png->size()));
    std::ofstream(dir / "sprites/fire.json")
        << R"({"format": 1, "sheet": "fire.png", "frames": [{"cut": [0, 0, 4, 4], "ticks": 3},
               {"cut": [4, 0, 4, 4], "ticks": 3}], "tags": {"burn": {"from": 0, "to": 1}}})";
    const auto terrain = [&](const std::string& tag) {
        std::ofstream(dir / "scenes/2d/wick.json")
            << R"({"kind": "terrain", "picture": "wick.png", "sprites": [{"sprite": "fire", )"
            << R"("at": [2, 3], "tag": ")" << tag << "\"}]}";
    };
    terrain("burn");
    {
        loaded_pack run(dir);
        ASSERT_NE(run.game, nullptr);
        auto page = run.game->meet(3, 1);
        auto* talk = dynamic_cast<games::screens::conversation_screen*>(page.get());
        ASSERT_NE(talk, nullptr);
        ASSERT_TRUE(talk->has_translator());
        const auto at = talk->shown_translator()->layout.scene;
        render::two_plane_renderer r(1);
        std::vector<int> reds;
        for (int t = 0; t < 12; ++t) {
            tick_and_draw(*page, r, run.game->font());
            const auto& shown = r.screen_image();
            const auto i = static_cast<std::size_t>((at.y + 4) * shown.width + at.x + 3) * 4;
            ASSERT_EQ(shown.format, content::pixel_format::rgba8);
            reds.push_back(shown.pixels[i]);
        }
        EXPECT_EQ(reds, (std::vector<int>{255, 255, 1, 1, 1, 255, 255, 255, 1, 1, 1, 255}));
    }
    terrain("no_such_tag");
    long_ebb_tests::long_ebb_run refused(test_files::temp_root() / "sprite_saves_refused",
                                         dir.string());
    EXPECT_FALSE(refused.start());
}

TEST(sprite_talk, a_speaker_drawn_in_an_aseprite_file_is_read_as_it_is_and_drawn) {
    // (small-flight's warden without her JSON: the game reads sprites/warden.ase, her body as the
    // artist drew it, without the mouth layer the JSON adds.)
    const auto dir = test_files::temp_root() / "sprite_small_flight_ase";
    fs::remove_all(dir);
    fs::copy(source / "packs/examples/small-flight", dir, fs::copy_options::recursive);
    fs::remove(dir / "sprites/warden.json");
    fs::remove(dir / "sprites/warden.png");
    loaded_pack run(dir);
    ASSERT_NE(run.game, nullptr);
    auto page = run.game->meet(3, 1);
    auto* talk = dynamic_cast<games::screens::conversation_screen*>(page.get());
    ASSERT_NE(talk, nullptr);
    const auto* speaker = talk->speaker_sprite();
    ASSERT_NE(speaker, nullptr) << "the speaker's sprite is read from sprites/warden.ase";
    EXPECT_TRUE(speaker->speaker().sheet->layers.empty());
    EXPECT_EQ(speaker->speaker().sheet->frames.size(), 8u);
    render::indexed_renderer r;
    take_flight_palette(r);
    // (Into the talk tag's second frame, where her head is a pixel lower than at rest.)
    std::vector<std::uint8_t> talking;
    for (int t = 0; t < 14; ++t)
        talking = tick_and_draw(*page, r, run.game->font());
    EXPECT_EQ(speaker->body().frame(), 5);
    EXPECT_TRUE(speaker->talking());
    EXPECT_GT(std::ranges::count(talking, std::uint8_t{233}), 100) << "her face, in the frame";
    std::vector<std::uint8_t> resting;
    for (int t = 0; t < 700 && speaker->talking(); ++t)
        resting = tick_and_draw(*page, r, run.game->font());
    EXPECT_FALSE(speaker->talking());
    EXPECT_EQ(speaker->body().tag(), speaker->speaker().sheet->tag_index("idle"));
    EXPECT_NE(resting, talking);
}
