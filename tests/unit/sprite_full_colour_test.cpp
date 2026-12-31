// Sprites in full colour: a sheet that is an RGBA picture is cut to what is not clear, drawn with
// its own transparency (a soft shadow lies on whatever is behind it) as it is, flipped and at
// another size, hit where it is solid, dyed by its mask, and shown by a renderer of 256 colours in
// the nearest of them; what the reader refuses of it.
#include "formats/modern/png.h"
#include "games/common/animation/sprite.h"
#include "games/common/screens/pilot.h"
#include "games/common/screens/pilot_screen.h"
#include "games/common/screens/sprite_colour.h"
#include "games/common/screens/sprite_draw.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "games/wide/pack/pilot_json.h"
#include "games/wide/supply/sprite_json.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace anim = games::animation;

using rgba = std::array<int, 4>;

content::image picture(int w, int h) {
    content::image out;
    out.width = w, out.height = h;
    out.format = content::pixel_format::rgba8;
    out.pixels.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
    return out;
}

void put(content::image& p, int x, int y, rgba c) {
    for (std::size_t k = 0; k < 4; ++k)
        p.pixels[static_cast<std::size_t>(y * p.width + x) * 4 + k] =
            static_cast<std::uint8_t>(c[k]);
}

rgba at(const content::image& p, int x, int y) {
    const auto* const c = &p.pixels[static_cast<std::size_t>(y * p.width + x) * 4];
    return {c[0], c[1], c[2], c[3]};
}

/// One frame of 12 by 10: a red block (4 to 7 across, 2 to 6 down), its left column (4) of cloth,
/// and under it a row of shadow half clear (3 to 8 across, at 7).
content::image sheet() {
    auto out = picture(12, 10);
    for (int y = 2; y < 7; ++y)
        for (int x = 4; x < 8; ++x)
            put(out, x, y, x == 4 ? rgba{100, 100, 100, 255} : rgba{200, 30, 20, 255});
    for (int x = 3; x < 9; ++x)
        put(out, x, 7, {0, 0, 0, 128});
    return out;
}

/// The mask of it: the cloth is of entry 17, the middle one of the ramp 16 to 18.
content::image mask() {
    content::image out;
    out.width = 12, out.height = 10;
    out.pixels.assign(120, 0);
    for (int y = 2; y < 7; ++y)
        out.pixels[static_cast<std::size_t>(y * 12 + 4)] = 17;
    out.pal.emplace();
    out.pal->colors[16] = {50, 50, 50};
    out.pal->colors[17] = {100, 100, 100};
    out.pal->colors[18] = {150, 150, 150};
    out.pal->colors[40] = {0, 0, 100};
    out.pal->colors[41] = {0, 0, 150};
    out.pal->colors[42] = {0, 0, 200};
    out.pal_first = 0, out.pal_last = 255;
    return out;
}

core::result<anim::sprite_sheet> read(const std::string& more, content::image dyes = mask()) {
    return supply::read_sprite(
        R"({"format": 1, "sheet": "s.png", "frames": [{"cut": [0, 0, 12, 10], "origin": [6, 7], "ticks": 1}],
            "tags": {"stand_s": {"from": 0, "to": 0}})" +
            more + "}",
        "sprites/test.json",
        [&](const std::string& file) -> core::result<content::image> {
            return file == "s.png" ? sheet() : dyes;
        },
        {});
}

/// What the renderer shows after `draw` on a floor of `under`, of `k` pixels to a unit.
template <typename Draw> content::image shown(int k, content::rgb under, Draw&& draw) {
    render::two_plane_renderer r(k, core::layout_space{40, 30});
    r.begin_frame({40, 30});
    const std::array<content::rgb, 1> colour{under};
    r.set_palette(1, colour);
    r.clear(0, 1);
    draw(r);
    return r.screen_image();
}

} // namespace

TEST(sprite_full_colour, a_frame_holds_only_what_is_not_clear_and_its_whole_cut_can_be_had) {
    const auto s = read(R"(, "dye_mask": "m.png")");
    ASSERT_TRUE(s) << s.error().message;
    const auto& f = s->frames[0];
    EXPECT_EQ(f.w, 12);
    EXPECT_EQ(f.h, 10);
    EXPECT_EQ(std::pair(f.part_x, f.part_y), std::pair(3, 2));
    EXPECT_EQ(std::pair(f.picture.width, f.picture.height), std::pair(6, 6));
    EXPECT_EQ(std::pair(f.dye_mask.width, f.dye_mask.height), std::pair(6, 6));
    EXPECT_EQ(anim::whole_cut(f).pixels, sheet().pixels);
}

TEST(sprite_full_colour, a_shadow_is_not_hit_where_the_pixels_are_what_a_pointer_hits) {
    const auto s = read(R"(, "hit": "pixels")");
    ASSERT_TRUE(s) << s.error().message;
    EXPECT_TRUE(anim::sprite_hits(*s, 0, false, 0, -2));
    EXPECT_FALSE(anim::sprite_hits(*s, 0, false, -5, -2)) << "clear";
    auto faint = *s;
    for (std::size_t i = 3; i < faint.frames[0].picture.pixels.size(); i += 4)
        faint.frames[0].picture.pixels[i] = 100;
    EXPECT_FALSE(anim::sprite_hits(faint, 0, false, 0, -2)) << "less than half opaque";
}

TEST(sprite_full_colour, a_shadow_lies_on_the_floor_as_it_is_flipped_and_at_another_size) {
    const auto s = read("");
    ASSERT_TRUE(s) << s.error().message;
    const content::rgb floor{100, 200, 60};
    for (const int k : {1, 2}) {
        SCOPED_TRACE(k);
        const auto plain = shown(k, floor, [&](render::renderer& r) {
            screens::draw_sprite_frame(r, {}, 20, 20, *s, 0, false);
        });
        // (The cut's corner is at (14, 13).)
        EXPECT_EQ(at(plain, 19 * k, 16 * k), (rgba{200, 30, 20, 255}));
        const auto shade = at(plain, 17 * k, 20 * k);
        EXPECT_NEAR(shade[0], 50, 1);
        EXPECT_NEAR(shade[1], 100, 1);
        EXPECT_NEAR(shade[2], 30, 1);
        EXPECT_EQ(at(plain, 16 * k, 20 * k), (rgba{100, 200, 60, 255}));
        const auto flipped = shown(k, floor, [&](render::renderer& r) {
            screens::draw_sprite_frame(r, {}, 20, 20, *s, 0, true);
        });
        // (About the origin: the frame's column 3 comes at 23, the cloth's, 4, at 22.)
        EXPECT_NEAR(at(flipped, 23 * k, 20 * k)[1], 100, 1);
        // (A flipped picture is stretched a pixel off, as one of a palette is: its last one is
        // looked at.)
        EXPECT_EQ(at(flipped, 22 * k + k - 1, 16 * k), (rgba{100, 100, 100, 255}));
        EXPECT_EQ(at(flipped, 24 * k, 20 * k), (rgba{100, 200, 60, 255}));
        const auto small = shown(k, floor, [&](render::renderer& r) {
            screens::draw_sprite_frame(r, {}, 20, 20, *s, 0, false, nullptr, {1, 2});
        });
        // (The block is 2 wide from 19, and 2.5 high to 20; the shadow half a unit high under it.)
        EXPECT_EQ(at(small, 20 * k, 18 * k), (rgba{200, 30, 20, 255}));
        EXPECT_NEAR(at(small, 20 * k, 20 * k)[1], k == 1 ? 150 : 100, 2);
    }
}

TEST(sprite_full_colour, a_picture_resized_has_the_mean_of_what_each_pixel_covers) {
    auto p = picture(4, 1);
    put(p, 0, 0, {200, 0, 0, 255});
    put(p, 1, 0, {0, 0, 0, 0});
    put(p, 2, 0, {100, 0, 0, 255});
    put(p, 3, 0, {0, 100, 0, 255});
    const auto half = screens::resized(p, 0, 0, 1, 2, false);
    ASSERT_EQ(half.picture.width, 2);
    EXPECT_EQ(half.x, 0);
    // (A clear pixel gives no colour, only clearness; the row covers half the one drawn.)
    EXPECT_NEAR(at(half.picture, 0, 0)[0], 200, 1);
    EXPECT_NEAR(at(half.picture, 0, 0)[3], 64, 1);
    EXPECT_NEAR(at(half.picture, 1, 0)[0], 50, 1);
    EXPECT_NEAR(at(half.picture, 1, 0)[1], 50, 1);
    EXPECT_NEAR(at(half.picture, 1, 0)[3], 128, 1);
    const auto turned = screens::resized(p, 0, 0, 1, 2, true);
    EXPECT_NEAR(at(turned.picture, 1, 0)[0], 200, 1);
    // At its own size it is itself, wherever it lies; at two pixels to a unit, whole units.
    const auto same = screens::resized(p, -7, 3, 3, 3, false);
    EXPECT_EQ(same.picture.pixels, p.pixels);
    EXPECT_EQ(std::pair(same.x, same.y), std::pair(-7, 3));
    const auto fine = screens::resized(p, -1, -1, 3, 4, false, 2);
    EXPECT_EQ(fine.picture.width % 2, 0);
    EXPECT_EQ(fine.x, -1);
}

TEST(sprite_full_colour, cloth_is_dyed_by_the_mask_and_what_has_none_keeps_its_colour) {
    const auto s = read(R"(, "dye_mask": "m.png")");
    ASSERT_TRUE(s) << s.error().message;
    auto dye = screens::sprite_dye::none();
    dye.runs = {{16, 3}};
    const auto& f = s->frames[0];
    EXPECT_EQ(screens::dyed(f, dye, *s->palette).pixels, f.picture.pixels) << "nothing changed";
    dye.table[16] = 40, dye.table[17] = 41, dye.table[18] = 42;
    const auto blue = screens::dyed(f, dye, *s->palette);
    EXPECT_EQ(at(blue, 1, 0), (rgba{0, 0, 150, 255}));
    EXPECT_EQ(at(blue, 2, 0), (rgba{200, 30, 20, 255}));
    // A shade between two entries comes between the two they become (150 and, the ramp being
    // evened out along its length, 175).
    auto between = f;
    for (std::size_t k = 0; k < 3; ++k)
        between.picture.pixels[4 + k] = 125;
    const auto made = at(screens::dyed(between, dye, *s->palette), 1, 0);
    EXPECT_NEAR(made[2], 163, 3);
    EXPECT_LT(made[0], 4);
    // The pilot page shows the suit so, and finds the figure without its shadow.
    screens::pilot_suit suit;
    suit.sheet = std::make_shared<const anim::sprite_sheet>(*s);
    suit.ramps = {{"first", 16, 3}};
    suit.schemes = {{"blue", "Blue", {{"first", {40, 41, 42}}}}};
    const auto painted = screens::pilot_picture(suit, 0);
    EXPECT_EQ(painted.pixels, blue.pixels);
    auto half_shade = painted;
    for (int x = 0; x < half_shade.width; ++x)
        half_shade.pixels[static_cast<std::size_t>(5 * half_shade.width + x) * 4 + 3] = 90;
    const auto solid = screens::solid_part(half_shade);
    ASSERT_TRUE(solid);
    EXPECT_EQ((std::array<int, 4>{solid->x, solid->y, solid->w, solid->h}),
              (std::array<int, 4>{1, 0, 4, 5}));
    // Only the frame it shows is kept of a costume for the page.
    const auto kept = screens::standing_only(*s);
    EXPECT_EQ(kept->frames[0].picture.pixels, f.picture.pixels);
}

/// A mask in plain colours: the cloth red, but for its last pixel, which is a green one; the red
/// block has the mask clear, and the shadow black.
content::image plain_mask() {
    auto out = picture(12, 10);
    for (int y = 2; y < 7; ++y)
        put(out, 4, y, y == 6 ? rgba{10, 240, 20, 255} : rgba{250, 5, 0, 255});
    for (int x = 3; x < 9; ++x)
        put(out, x, 7, {0, 0, 0, 255});
    return out;
}

/// The same in greys, without a palette.
content::image grey_mask() {
    const auto from = plain_mask();
    content::image out;
    out.width = 12, out.height = 10;
    for (std::size_t i = 0; i < from.pixels.size(); i += 4)
        out.pixels.push_back(from.pixels[i] > 200 ? 200 : from.pixels[i + 1] > 200 ? 90 : 0);
    return out;
}

TEST(sprite_full_colour, cloths_are_dyed_by_a_mask_in_plain_colours_or_greys_with_no_palette) {
    for (const bool grey : {false, true}) {
        SCOPED_TRACE(grey ? "greys" : "colours");
        const auto s = read(R"(, "dye_mask": "m.png")", grey ? grey_mask() : plain_mask());
        ASSERT_TRUE(s) << s.error().message;
        EXPECT_FALSE(s->palette);
        EXPECT_TRUE(s->masked);
        const auto& f = s->frames[0];
        const content::rgb first = grey ? content::rgb{200, 200, 200} : content::rgb{255, 0, 0};
        const content::rgb second = grey ? content::rgb{90, 90, 90} : content::rgb{0, 255, 0};
        screens::pilot_suit suit;
        suit.sheet = std::make_shared<const anim::sprite_sheet>(*s);
        suit.ramps = {{"jacket", 0, 0, first, {{50, 50, 50}, {150, 150, 150}}},
                      {"belt", 0, 0, second, {{90, 90, 90}}}};
        suit.schemes = {{"own", "Own", {}, {}},
                        {"blue", "Blue", {}, {{"jacket", {{0, 0, 100}, {0, 0, 200}}}}},
                        {"both",
                         "Both",
                         {},
                         {{"jacket", {{0, 0, 100}, {0, 0, 200}}}, {"belt", {{190, 40, 0}}}}}};
        EXPECT_EQ(screens::pilot_picture(suit, 0).pixels, f.picture.pixels);
        const auto blue = screens::pilot_picture(suit, 1), both = screens::pilot_picture(suit, 2);
        // (Halfway along the cloth's colours: halfway along what they become.)
        EXPECT_EQ(at(blue, 1, 0), (rgba{0, 0, 150, 255}));
        EXPECT_EQ(at(blue, 2, 0), (rgba{200, 30, 20, 255})) << "not cloth";
        EXPECT_EQ(at(blue, 1, 5), at(f.picture, 1, 5)) << "the shadow";
        EXPECT_EQ(at(blue, 1, 4), (rgba{100, 100, 100, 255})) << "a cloth the scheme leaves out";
        // (Ten off the one colour it is drawn in: ten off what that becomes.)
        EXPECT_EQ(at(both, 1, 4), (rgba{200, 50, 10, 255}));
        // A room's figure is drawn so too, in full colour and in the nearest of 256.
        const auto dye = screens::pilot_dye(suit, 1);
        const auto drawn = shown(1, {100, 200, 60}, [&](render::renderer& r) {
            screens::draw_sprite_frame(r, {}, 20, 20, *s, 0, false, &dye);
        });
        EXPECT_EQ(at(drawn, 18, 16), (rgba{0, 0, 150, 255}));
        render::indexed_renderer r;
        r.begin_frame({40, 30});
        const std::array<content::rgb, 2> colours{{{101, 99, 100}, {4, 2, 140}}};
        r.set_palette(7, colours);
        r.clear(0, 0);
        screens::draw_sprite_frame(r, {}, 20, 20, *s, 0, false, &dye);
        EXPECT_EQ(r.get_pixel(0, 18, 16), 8);
    }
}

TEST(sprite_full_colour, a_palette_masks_clear_entry_is_of_no_cloth_whatever_its_colour) {
    content::image mask;
    mask.width = 2, mask.height = 1;
    mask.pixels = {0, 1};
    content::palette colours;
    colours.colors[0] = colours.colors[1] = {255, 0, 0};
    const std::vector<screens::dyed_cloth> cloths{{{255, 0, 0}, {{1, 2, 3}}, {{4, 5, 6}}}};
    EXPECT_EQ(screens::cloth_at(mask, 0, cloths, colours), -1);
    EXPECT_EQ(screens::cloth_at(mask, 1, cloths, colours), 0);
}

TEST(sprite_full_colour, a_suits_cloths_are_read_with_their_colours_or_refused) {
    const auto page = [](const std::string& ramps, const std::string& to, bool plain = true) {
        const std::string words = R"({"words": {"title": "T", "suit": "S", "colours": "C",
            "name": "N", "another": "A", "begin": "B", "back": "K"}, "names": ["Ada"], "suits":
            [{"id": "s", "name": "S", "costume": "c", "ramps": )";
        const std::map<std::string, content::rgb, std::less<>> names{{"rust", {200, 90, 60}}};
        return games::pack::read_pilot_page(
            words + ramps + R"(, "schemes": [{"id": "a", "name": "A", "colours": )" + to + "}]}]}",
            "pilot.json", vfs::vfs{},
            [&](const std::string&) -> core::result<std::shared_ptr<const anim::sprite_sheet>> {
                auto s = read(R"(, "dye_mask": "m.png")", plain ? plain_mask() : mask());
                if (!s)
                    return std::unexpected(s.error());
                return std::make_shared<const anim::sprite_sheet>(std::move(*s));
            },
            &names);
    };
    const std::string red = R"({"jacket": {"mask": [255, 0, 0], "colours": [[1, 2, 3], "rust"]}})";
    const auto good = page(red, R"({"jacket": ["rust", [4, 5, 6]]})");
    ASSERT_TRUE(good) << good.error().message;
    const auto dye = screens::pilot_dye(good->suits[0], 0);
    ASSERT_EQ(dye.cloths.size(), 1u);
    EXPECT_EQ(
        dye.cloths[0],
        (screens::dyed_cloth{{255, 0, 0}, {{1, 2, 3}, {200, 90, 60}}, {{200, 90, 60}, {4, 5, 6}}}));
    EXPECT_TRUE(page(R"({"jacket": [16, 3]})", R"({"jacket": [40, 41, 42]})", false));
    EXPECT_FALSE(page(R"({"jacket": [16, 3]})", R"({"jacket": [40, 41, 42]})"))
        << "a run of entries, and the mask has none";
    EXPECT_FALSE(page(red, R"({"jacket": ["rust"]})")) << "too few";
    EXPECT_FALSE(page(red, R"({"jacket": ["rust", 7]})")) << "an entry";
    EXPECT_FALSE(page(red, R"({"jacket": ["rust", "moss"]})")) << "no such name";
    EXPECT_FALSE(page(R"({"a": {"mask": [0, 0, 0], "colours": [[1, 2, 3]]}})", "{}"));
    EXPECT_FALSE(page(R"({"a": {"mask": [9, 0, 0], "colours": []}})", "{}"));
    EXPECT_FALSE(page(R"({"a": {"mask": [9, 0, 0], "colours": [[1, 2, 3]]},
                          "b": {"mask": [9, 0, 0], "colours": [[1, 2, 3]]}})",
                      "{}"));
    EXPECT_FALSE(
        page(R"({"a": {"mask": [9, 0, 0], "colours": [[1, 2, 3]]}, "b": [16, 3]})", "{}", false));
}

TEST(sprite_full_colour, the_pilots_page_takes_a_background_in_full_colour) {
    auto ground = picture(2, 1);
    put(ground, 0, 0, {200, 90, 60, 255});
    put(ground, 1, 0, {10, 90, 160, 255});
    const auto png = formats::encode_png(ground);
    ASSERT_TRUE(png);
    vfs::vfs files;
    auto source = std::make_unique<vfs::memory_source>();
    source->add("pictures/ground.png", *png);
    files.mount("pack", std::move(source));
    const auto page = games::pack::read_pilot_page(
        R"({"background": "ground", "words": {"title": "T", "suit": "S", "colours": "C",
            "name": "N", "another": "A", "begin": "B", "back": "K"}, "names": ["Ada"], "suits":
            [{"id": "s", "name": "S", "costume": "c",
              "ramps": {"jacket": {"mask": [255, 0, 0], "colours": [[1, 2, 3]]}},
              "schemes": [{"id": "a", "name": "A", "colours": {}}]}]})",
        "pilot.json", files,
        [&](const std::string&) -> core::result<std::shared_ptr<const anim::sprite_sheet>> {
            auto s = read(R"(, "dye_mask": "m.png")", plain_mask());
            if (!s)
                return std::unexpected(s.error());
            return std::make_shared<const anim::sprite_sheet>(std::move(*s));
        });
    ASSERT_TRUE(page) << page.error().message;
    // (A display of 256 colours shows it in the nearest of them.)
    content::font font;
    font.first_char = 32, font.glyph_count = 95, font.height = 1, font.fixed_width = 1;
    font.glyphs.assign(95, std::vector<std::uint8_t>{0x80});
    games::session session(font, ui::default_bindings());
    session.renderer().set_palette(
        100, std::array<content::rgb, 2>{content::rgb{201, 90, 60}, content::rgb{10, 91, 160}});
    session.screens().push(std::make_unique<screens::pilot_screen>(
        std::make_shared<const screens::pilot_page>(*page), nullptr));
    const auto& frame = session.draw();
    ASSERT_EQ(frame.format, content::pixel_format::indexed8);
    EXPECT_EQ(frame.pixels.front(), 100);
    // (The rest of the first row is the picture's other half.)
    EXPECT_NE(std::find(frame.pixels.begin(), frame.pixels.begin() + frame.width, 101),
              frame.pixels.begin() + frame.width);
}

TEST(sprite_full_colour, a_figure_standing_is_read_from_as_much_of_its_sheet_as_it_needs) {
    // (Two frames, one under the other: the tag's is the upper, and the lower is not looked at.)
    const std::string text = R"({"format": 1, "sheet": "s.png", "dye_mask": "m.png", "frames": [
        {"cut": [0, 5, 12, 5], "ticks": 1}, {"cut": [0, 0, 12, 8], "origin": [6, 7], "ticks": 1}],
        "tags": {"walk_s": {"from": 0, "to": 0}, "stand_s": {"from": 1, "to": 1}}})";
    std::vector<int> asked;
    const auto load = [&](const std::string& file, int rows) -> core::result<content::image> {
        asked.push_back(rows);
        auto out = file == "s.png" ? sheet() : mask();
        if (rows > 0) {
            out.pixels.resize(out.pixels.size() / 10 * static_cast<std::size_t>(rows));
            out.height = rows;
        }
        return out;
    };
    const auto one = supply::read_sprite_standing(text, "sprites/test.json", "stand_s", load, {});
    ASSERT_TRUE(one) << one.error().message;
    EXPECT_EQ(asked, (std::vector<int>{8, 8}));
    const auto all = supply::read_sprite_standing(text, "sprites/test.json", "jump", load, {});
    ASSERT_TRUE(all) << all.error().message;
    ASSERT_EQ(one->frames.size(), 2u);
    EXPECT_EQ(one->frames[1].picture.pixels, all->frames[1].picture.pixels);
    EXPECT_EQ(one->frames[1].dye_mask.pixels, all->frames[1].dye_mask.pixels);
    EXPECT_TRUE(one->frames[0].picture.pixels.empty());
    EXPECT_FALSE(all->frames[0].picture.pixels.empty());
}

TEST(sprite_full_colour, a_sheet_unpacked_as_it_is_drawn_gives_the_frames_of_one_read_whole) {
    const std::string text = R"({"format": 1, "sheet": "s.png", "dye_mask": "m.png", "frames": [
        {"cut": [0, 5, 12, 5], "ticks": 1}, {"cut": [0, 0, 12, 8], "origin": [6, 7], "ticks": 1}],
        "hit": "pixels",
        "tags": {"walk_s": {"from": 0, "to": 0}, "stand_s": {"from": 1, "to": 1}}})";
    for (const auto& dyes : {mask(), plain_mask()}) {
        SCOPED_TRACE(dyes.pal ? "a palette mask" : "a mask in plain colours");
        int unpacked = 0;
        bool spoilt = false;
        const auto open = [&](const std::string& file, int) -> core::result<supply::opened_sheet> {
            auto about = file == "s.png" ? sheet() : dyes;
            about.pixels.clear();
            return supply::opened_sheet{about, [&, file]() -> core::result<content::image> {
                                            ++unpacked;
                                            if (spoilt)
                                                return core::fail(core::errc::bad_format, "spoilt");
                                            return file == "s.png" ? sheet() : dyes;
                                        }};
        };
        const auto whole =
            supply::read_sprite(text, "sprites/test.json",
                                [&](const std::string& file) -> core::result<content::image> {
                                    return file == "s.png" ? sheet() : dyes;
                                },
                                {});
        ASSERT_TRUE(whole) << whole.error().message;
        for (const bool beside : {false, true}) {
            unpacked = 0;
            const auto late = supply::read_sprite_late(text, "sprites/test.json", {}, open, {});
            ASSERT_TRUE(late) << late.error().message;
            EXPECT_EQ(unpacked, 0) << "nothing is unpacked until it is drawn";
            if (beside)
                late->begin_pictures();
            for (int i = 0; i < 2; ++i) {
                EXPECT_EQ(late->drawn(i).picture.pixels, whole->drawn(i).picture.pixels);
                EXPECT_EQ(late->drawn(i).dye_mask.pixels, whole->drawn(i).dye_mask.pixels);
                EXPECT_EQ(late->drawn(i).part_y, whole->drawn(i).part_y);
            }
            EXPECT_EQ(unpacked, 2) << "the sheet and its mask, once each";
            EXPECT_EQ(anim::sprite_hits(*late, 1, false, 0, -2),
                      anim::sprite_hits(*whole, 1, false, 0, -2));
        }
        // (Pixels that turn out bad only then: nothing is drawn or hit, and the game goes on.)
        spoilt = true;
        const auto bad = supply::read_sprite_late(text, "sprites/test.json", {}, open, {});
        ASSERT_TRUE(bad) << bad.error().message;
        render::two_plane_renderer r(1, core::layout_space{40, 30});
        r.begin_frame({40, 30});
        EXPECT_FALSE(screens::draw_sprite_frame(r, {}, 20, 20, *bad, 1, false));
        EXPECT_FALSE(anim::sprite_hits(*bad, 1, false, 0, -2));
    }
}

TEST(sprite_full_colour, a_picture_packed_and_unpacked_is_the_same_to_the_bit) {
    // (Still parts, soft steps, colours that come again, edges part clear, and noise; a clear pixel
    // may have a colour too.)
    auto p = picture(97, 61);
    unsigned noise = 3;
    for (std::size_t i = 0; i < p.pixels.size(); ++i) {
        noise = noise * 1103515245u + 12345u;
        const auto n = static_cast<std::uint8_t>(noise >> 16);
        const auto pixel = i / 4, part = pixel / 400 % 6, channel = i % 4;
        p.pixels[i] = part == 0   ? 0
                      : part == 1 ? static_cast<std::uint8_t>(pixel * (channel + 1) / 3)
                      : part == 2 ? (channel == 3 ? 255 : static_cast<std::uint8_t>(n % 5 + 253))
                      : part == 3 ? (pixel % 2 == 0 ? 200 : 40)
                      : part == 4 ? (channel == 3 ? n : 90)
                                  : n;
    }
    const anim::packed_picture packed(p);
    EXPECT_EQ(std::pair(packed.width(), packed.height()), std::pair(97, 61));
    EXPECT_TRUE(packed.pixels() == p.pixels);
    auto indices = p;
    indices.format = content::pixel_format::indexed8;
    indices.pixels.resize(97 * 61);
    EXPECT_TRUE(anim::packed_picture(indices).pixels() == indices.pixels);
    EXPECT_TRUE(anim::packed_picture(content::image{}).pixels().empty());
    EXPECT_LT(anim::packed_picture(picture(500, 500)).bytes(), 5000u) << "a clear picture";
}

TEST(sprite_full_colour, a_long_sheet_is_cut_from_its_rows_and_holds_unpacked_only_what_is_shown) {
    // 150 frames one under the other, each of its own colours, the last cut from the first's place.
    constexpr int count = 150, side = 10;
    auto all = picture(side, side * count);
    auto dyes = all;
    dyes.format = content::pixel_format::indexed8;
    dyes.pixels.assign(static_cast<std::size_t>(side * side * count), 0);
    dyes.pal.emplace();
    std::string text = R"({"format": 1, "sheet": "s.png", "dye_mask": "m.png", "frames": [)";
    for (int f = 0; f < count; ++f) {
        for (int i = 0; i < side * side; ++i) {
            const auto at = static_cast<std::size_t>(f * side * side + i);
            put(all, i % side, f * side + i / side, {f, i, i * f % 256, 255});
            dyes.pixels[at] = static_cast<std::uint8_t>((f + i) % 7);
        }
        text += R"({"cut": [0, )" + std::to_string(f * side) + R"(, 10, 10], "ticks": 1}, )";
    }
    text += R"({"cut": [0, 0, 10, 10], "ticks": 1}], "tags": {"walk": {"from": 0, "to": 150}}})";
    class rows final : public supply::picture_rows {
    public:
        rows(const content::image& of, int until) : of_(of), until_(until) {}
        const std::uint8_t* next() override {
            const auto line = static_cast<std::size_t>(of_.width * of_.bytes_per_pixel());
            return at_ == until_ ? nullptr
                                 : of_.pixels.data() + static_cast<std::size_t>(at_++) * line;
        }

    private:
        const content::image& of_;
        int until_, at_ = 0;
    };
    // (Read whole; by rows; and by rows that end early, where the rest is had from the whole.)
    for (const int until : {0, side * count, 407}) {
        const auto open = [&](const std::string& file, int) -> core::result<supply::opened_sheet> {
            const auto& of = file == "s.png" ? all : dyes;
            auto about = of;
            about.pixels.clear();
            supply::opened_sheet out{about, [&of] { return core::result<content::image>(of); }};
            if (until > 0)
                out.rows = [&of, until] { return std::make_unique<rows>(of, until); };
            return out;
        };
        const auto late = supply::read_sprite_late(text, "sprites/test.json", {}, open, {});
        ASSERT_TRUE(late) << late.error().message;
        const auto* const first = &late->drawn(0);
        const std::size_t one = side * side * 5;
        for (const int pass : {0, 1})
            for (int f = 0; f <= count; ++f) {
                const auto& got = late->drawn(f);
                const auto at = static_cast<std::ptrdiff_t>(f % count * side * side);
                ASSERT_TRUE(std::equal(got.picture.pixels.begin(), got.picture.pixels.end(),
                                       all.pixels.begin() + at * 4,
                                       all.pixels.begin() + at * 4 + 400))
                    << "frame " << f << ", pass " << pass;
                ASSERT_TRUE(std::equal(got.dye_mask.pixels.begin(), got.dye_mask.pixels.end(),
                                       dyes.pixels.begin() + at, dyes.pixels.begin() + at + 100));
            }
        EXPECT_EQ(first, &late->drawn(0)) << "a frame stays where it is";
        EXPECT_LE(late->late->shown_bytes(), one * (anim::late_frames::kept_for + 2));
        // (More figures of the sprite than that, each at a frame of its own, picture after picture:
        // none is let go. Once there is one figure again, they are.)
        constexpr int figures = 120;
        for (int shown = 0; shown < 3; ++shown) {
            late->begin_pictures();
            late->begin_pictures(); // (each figure asks)
            for (int f = 0; f < figures; ++f)
                (void)late->drawn(f);
        }
        late->begin_pictures();
        EXPECT_GE(late->late->shown_bytes(), one * figures);
        for (int shown = 0; shown < 300; ++shown) {
            late->begin_pictures();
            (void)late->drawn(shown % 2);
        }
        late->begin_pictures();
        (void)late->drawn(count - 1);
        EXPECT_LE(late->late->shown_bytes(), one * 3);
    }
}

TEST(sprite_full_colour,
     sheets_dropped_as_they_are_unpacked_beside_the_game_wait_for_their_threads) {
    const std::string text = R"({"format": 1, "sheet": "s.png", "frames": [
        {"cut": [0, 0, 12, 8], "origin": [6, 7], "ticks": 1}],
        "tags": {"stand_s": {"from": 0, "to": 0}}})";
    std::atomic<int> unpacking = 0, unpacked = 0;
    const auto open = [&](const std::string&, int) -> core::result<supply::opened_sheet> {
        auto about = sheet();
        about.pixels.clear();
        return supply::opened_sheet{about, [&]() -> core::result<content::image> {
                                        ++unpacking;
                                        auto made = sheet();
                                        ++unpacked;
                                        --unpacking;
                                        return made;
                                    }};
    };
    for (int round = 0; round < 20; ++round) {
        std::vector<anim::sprite_sheet> sheets;
        for (int i = 0; i < 12; ++i) {
            auto late = supply::read_sprite_late(text, "sprites/test.json", {}, open, {});
            ASSERT_TRUE(late) << late.error().message;
            late->begin_pictures();
            late->begin_pictures(); // (asked at each picture: begun once)
            sheets.push_back(std::move(*late));
        }
        // (Some are drawn while they are unpacked; the rest go before they are, or as they are.)
        for (std::size_t i = 0; i < sheets.size(); i += 3)
            EXPECT_EQ(sheets[i].drawn(0).picture.format, content::pixel_format::rgba8);
        sheets.clear();
        EXPECT_EQ(unpacking, 0) << "nothing is unpacked for a sheet that is gone";
    }
    EXPECT_GE(unpacked, 20 * 4);
    EXPECT_LE(unpacked, 20 * 12) << "each once at most";
}

TEST(sprite_full_colour, a_renderer_of_256_colours_shows_the_nearest_of_them) {
    const auto s = read("");
    ASSERT_TRUE(s) << s.error().message;
    render::indexed_renderer r;
    r.begin_frame({40, 30});
    const std::array<content::rgb, 3> colours{{{198, 32, 22}, {101, 99, 100}, {0, 0, 0}}};
    r.set_palette(7, colours);
    r.clear(0, 0);
    screens::draw_sprite_frame(r, {}, 20, 20, *s, 0, false);
    EXPECT_EQ(r.get_pixel(0, 20, 16), 7);
    EXPECT_EQ(r.get_pixel(0, 18, 16), 8);
    EXPECT_EQ(r.get_pixel(0, 15, 16), 0);
}

TEST(sprite_full_colour, a_mask_that_cannot_be_used_is_refused_saying_why) {
    const auto refused = [](const core::result<anim::sprite_sheet>& s, const std::string& why) {
        ASSERT_FALSE(s);
        EXPECT_NE(s.error().message.find(why), std::string::npos) << s.error().message;
    };
    refused(read(R"(, "dye_mask": 3)"), "'dye_mask' must be the plain name of a picture");
    auto small = mask();
    small.height = 5;
    small.pixels.resize(60);
    refused(read(R"(, "dye_mask": "m.png")", small),
            "'dye_mask' must be of the sheet's size, as each of its pixels tells of the sheet's "
            "pixel in the same place: 'm.png' is 12 by 5, and 's.png' is 12 by 10");
}
