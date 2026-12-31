// The two-plane truecolour renderer: the same pictures as the indexed renderer at a pixel to a
// unit, the same reduced at more, RGBA pictures over and under indexed drawing, and fonts finer
// than a unit.
#include "content/convert.h"
#include "render/indexed_renderer.h"
#include "render/raster.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <gtest/gtest.h>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::render;

namespace {

content::image indexed_picture(int w, int h, std::initializer_list<int> px) {
    content::image i;
    i.width = w, i.height = h;
    for (int p : px)
        i.pixels.push_back(static_cast<std::uint8_t>(p));
    return i;
}

content::image rgba_picture(int w, int h, std::array<std::uint8_t, 4> colour) {
    content::image i;
    i.width = w, i.height = h;
    i.format = content::pixel_format::rgba8;
    for (int n = 0; n < w * h; ++n)
        i.pixels.insert(i.pixels.end(), colour.begin(), colour.end());
    return i;
}

/// A font of four glyphs ('A'..'D'), three rows and a descender; glyph c is 0xE0 >> c on each row.
content::font small_font(bool proportional) {
    content::font f;
    f.first_char = 'A';
    f.glyph_count = 4;
    f.height = 3;
    f.descender = 1;
    f.spacing = 1;
    f.fixed_width = proportional ? 0 : 4;
    if (proportional)
        f.widths = {3, 4, 5, 6};
    for (int c = 0; c < 4; ++c)
        f.glyphs.push_back(std::vector<std::uint8_t>(4, static_cast<std::uint8_t>(0xE0 >> c)));
    return f;
}

/// A palette where colour n is (n, 255 - n, n / 2).
std::vector<content::rgb> ramp() {
    std::vector<content::rgb> colours;
    for (int n = 0; n < 256; ++n)
        colours.push_back({static_cast<std::uint8_t>(n), static_cast<std::uint8_t>(255 - n),
                           static_cast<std::uint8_t>(n / 2)});
    return colours;
}

/// Everything a screen draws by index, on any renderer: pages, every pen operation, lines in all
/// directions, spans, rectangles, colour swaps, overlapping copies, clipped and stretched and
/// flipped sprites, and both kinds of font with every clipping.
void draw_everything(renderer& r, bool stretched) {
    r.set_palette(0, ramp());
    const page_id back = r.create_page();
    r.clear(back, 3);
    r.clear(0, 1);
    view inner;
    inner.origin_x = 20, inner.origin_y = 10, inner.max_x = 100, inner.max_y = 60;
    for (int n = 0; n < 40; ++n) {
        const auto op = static_cast<color_op>(n % 4);
        r.plot(inner, {static_cast<color_index>(n * 7), op}, n * 3 - 5, n * 2 - 3);
        r.line({}, {static_cast<color_index>(n + 30), op}, 160, 100, 160 + (n - 20) * 9,
               100 + ((n * 13) % 41 - 20) * 5);
    }
    std::vector<std::uint16_t> left(200), right(200);
    for (int y = 0; y < 200; ++y) {
        left[static_cast<std::size_t>(y)] = static_cast<std::uint16_t>((y * 3) % 50);
        right[static_cast<std::size_t>(y)] = static_cast<std::uint16_t>(40 + (y * 7) % 60);
    }
    right[5] = left[5] = 0;
    view spans;
    spans.skip_x = 12;
    right[6] = left[6] = 12;
    r.fill_spans(spans, 77, 2, 150, left, right);
    r.fill_rect(inner, {200, color_op::bit_xor}, {-5, -5, 30, 20});
    r.fill_rect({}, {9, color_op::replace}, {300, 180, 40, 40});
    r.replace_color({}, {0, 0, 160, 100}, 77, 78);
    r.copy_rect({}, 10, 10, 31, 17, {}, 13, 11); // overlapping itself
    r.copy_rect({}, 0, 0, 50, 50, {back}, 280, 170);
    const auto sprite = indexed_picture(4, 3, {0, 5, 6, 0, 7, 0, 8, 9, 10, 11, 0, 12});
    r.draw_sprite(inner, -2, -1, sprite);
    r.draw_sprite(inner, 98, 59, sprite);
    r.draw_sprite({}, 318, 198, sprite);
    if (stretched) {
        r.draw_sprite_scaled(inner, 5, 5, 11, 7, sprite);
        r.draw_sprite_scaled(inner, 30, 5, -9, -13, sprite);
        r.draw_sprite_scaled(inner, -3, 50, 17, 20, sprite);
    }
    text_style style;
    style.fg = 14;
    for (const bool proportional : {false, true}) {
        const auto font = small_font(proportional);
        for (const unsigned clipping :
             {unsigned{clip_none}, unsigned{clip_right}, unsigned{clip_left},
              unsigned{clip_vertical}, unsigned{clip_all}}) {
            style.opaque = clipping == clip_left;
            style.descender_rows = clipping == clip_vertical;
            style.background = 33;
            const int y = static_cast<int>(clipping) * 9 + (proportional ? 60 : 0) - 4;
            r.draw_text(inner, font, style, -6, y,
                        "AB\x85"
                        "CDDA\x91"
                        "BC",
                        clipping);
            r.draw_text(inner, font, style, 90, y + 2, "DCBAABCD", clipping);
        }
    }
    r.swap_with_screen(back);
    r.show(back);
    r.destroy_page(back);
}

/// What `draw_everything` makes on the indexed renderer.
content::image indexed_reference(bool stretched) {
    indexed_renderer r;
    draw_everything(r, stretched);
    return r.screen_image();
}

/// A picture `k` times as large reduced to a pixel per block, checking every block is one colour.
content::image reduced(const content::image& picture, int k) {
    content::image out;
    out.width = picture.width / k;
    out.height = picture.height / k;
    out.format = picture.format;
    const int bytes = picture.bytes_per_pixel();
    for (int y = 0; y < out.height; ++y)
        for (int x = 0; x < out.width; ++x) {
            const auto first = static_cast<std::size_t>((y * k * picture.width + x * k) * bytes);
            for (int dy = 0; dy < k; ++dy)
                for (int dx = 0; dx < k; ++dx)
                    for (int b = 0; b < bytes; ++b) {
                        const auto i = static_cast<std::size_t>(
                            ((y * k + dy) * picture.width + x * k + dx) * bytes + b);
                        EXPECT_EQ(picture.pixels[i],
                                  picture.pixels[first + static_cast<std::size_t>(b)])
                            << "block " << x << "," << y << " is not one colour";
                    }
            for (int b = 0; b < bytes; ++b)
                out.pixels.push_back(picture.pixels[first + static_cast<std::size_t>(b)]);
        }
    return out;
}

const std::uint8_t* pixel_at(const content::image& rgba, int x, int y) {
    return &rgba.pixels[static_cast<std::size_t>((y * rgba.width + x) * 4)];
}

void expect_colour(const content::image& rgba, int x, int y, content::rgb colour) {
    const auto* p = pixel_at(rgba, x, y);
    EXPECT_EQ((content::rgb{p[0], p[1], p[2]}), colour) << "at " << x << "," << y;
}

/// The colour of the screen's pixel (`x`, `y`) as it is shown.
content::rgb shown_at(two_plane_renderer& r, int x, int y) {
    const auto& screen = r.screen_image();
    const auto at = static_cast<std::size_t>(y * screen.width + x) * 4;
    return {screen.pixels[at], screen.pixels[at + 1], screen.pixels[at + 2]};
}

/// Colour `n` of 4096, each another one.
content::rgb one_of_many(int n) {
    return {static_cast<std::uint8_t>(n % 16 * 17), static_cast<std::uint8_t>(n / 16 % 16 * 17),
            static_cast<std::uint8_t>(n / 256 * 17)};
}

} // namespace

TEST(two_plane, at_a_pixel_to_a_unit_its_index_plane_is_the_indexed_renderers_picture) {
    const auto expected = indexed_reference(true);
    two_plane_renderer r(1);
    draw_everything(r, true);
    const auto indices = r.indices(0);
    ASSERT_EQ(indices.size(), expected.pixels.size());
    EXPECT_TRUE(std::equal(indices.begin(), indices.end(), expected.pixels.begin()));
    for (const auto mark : r.marks(0))
        ASSERT_EQ(mark, 1);
    const auto composite = r.screen_image();
    const auto shown = content::to_rgba(expected);
    ASSERT_TRUE(shown);
    EXPECT_EQ(composite.pixels, shown->pixels);
    const auto snap = r.snapshot();
    EXPECT_EQ(snap.format, content::pixel_format::indexed8);
    EXPECT_EQ(snap.pixels, expected.pixels);
}

TEST(two_plane, random_drawing_matches_the_indexed_renderer_pixel_for_pixel) {
    std::mt19937 rng(19);
    const auto any = [&](int lo, int hi) {
        return std::uniform_int_distribution<int>(lo, hi)(rng);
    };
    for (int round = 0; round < 20; ++round) {
        indexed_renderer a;
        two_plane_renderer b(1);
        std::array<renderer*, 2> both{&a, &b};
        const auto sprite = indexed_picture(3, 2, {1, 0, 2, 3, 4, 0});
        const auto font = small_font(round % 2 == 0);
        for (int n = 0; n < 200; ++n) {
            view v;
            v.origin_x = any(-10, 40), v.origin_y = any(-10, 40);
            v.max_x = any(-1, 300), v.max_y = any(-1, 190);
            const pen p{static_cast<color_index>(any(0, 255)), static_cast<color_op>(any(0, 3))};
            const int what = any(0, 7);
            const int x = any(-20, 330), y = any(-20, 210), x1 = any(-20, 330), y1 = any(-20, 210);
            for (auto* r : both) {
                text_style style;
                style.fg = p.color;
                style.opaque = what == 7;
                switch (what) {
                case 0:
                    r->plot(v, p, x, y);
                    break;
                case 1:
                    r->line(v, p, x, y, x1, y1);
                    break;
                case 2:
                    r->fill_rect(v, p, {x, y, any(0, 0) + 13, 9});
                    break;
                case 3:
                    r->replace_color(v, {x, y, 40, 30}, p.color, 99);
                    break;
                case 4:
                    r->copy_rect(v, x, y, 21, 15, {}, x1, y1);
                    break;
                case 5:
                    r->draw_sprite(v, x, y, sprite);
                    break;
                case 6:
                    r->draw_sprite_scaled(v, x, y, x1 / 8 - 20, y1 / 8 - 13, sprite);
                    break;
                default:
                    r->draw_text(v, font, style, x, y,
                                 "ABCD\x8A"
                                 "DCBA",
                                 p.color.entry() & 7u);
                    break;
                }
            }
        }
        const auto& expected = a.screen_image().pixels;
        const auto got = b.indices(0);
        ASSERT_TRUE(std::equal(got.begin(), got.end(), expected.begin(), expected.end()))
            << "round " << round;
    }
}

TEST(two_plane, at_more_pixels_to_a_unit_the_picture_reduces_to_the_indexed_renderers) {
    const auto expected = content::to_rgba(indexed_reference(false));
    ASSERT_TRUE(expected);
    for (const int k : {2, 3}) {
        two_plane_renderer r(k);
        draw_everything(r, false);
        const auto& picture = r.screen_image();
        ASSERT_EQ(picture.width, 320 * k);
        ASSERT_EQ(picture.height, 200 * k);
        EXPECT_EQ(reduced(picture, k).pixels, expected->pixels) << "k = " << k;
        // A screen drawn again from the snapshot sees a pixel to a unit, as before.
        const auto snap = r.snapshot();
        EXPECT_EQ(snap.width, 320);
        EXPECT_EQ(snap.pixels, indexed_reference(false).pixels);
    }
}

TEST(two_plane, text_measures_and_places_in_units_whatever_the_pixels_to_a_unit) {
    for (const bool proportional : {false, true}) {
        const auto font = small_font(proportional);
        indexed_renderer one;
        text_style s1;
        const int end1 = one.draw_text({}, font, s1, 7, 9, "ABCDDCBA");
        for (const int k : {1, 2, 4}) {
            two_plane_renderer r(k);
            text_style s;
            EXPECT_EQ(r.draw_text({}, font, s, 7, 9, "ABCDDCBA"), end1);
            EXPECT_EQ(r.text_width(font, "AB\x81"
                                         "CD"),
                      one.text_width(font, "AB\x81"
                                           "CD"));
        }
    }
}

TEST(two_plane, a_font_finer_than_a_unit_is_drawn_at_the_pictures_pixels) {
    // One glyph, 'A': four pixels wide and high, a checkerboard, two pixels to a unit.
    content::font fine;
    fine.first_char = 'A';
    fine.glyph_count = 1;
    fine.height = 4;
    fine.fixed_width = 4;
    fine.spacing = 1;
    fine.detail = 2;
    fine.glyphs.push_back({0xA0, 0x50, 0xA0, 0x50});
    // Five pixels of font a letter: two letters are ten, five units.
    two_plane_renderer exact(2);
    EXPECT_EQ(exact.text_width(fine, "AA"), 5);
    text_style style;
    style.fg = 9;
    EXPECT_EQ(exact.draw_text({}, fine, style, 3, 4, "AA"), 8);
    const auto idx = exact.indices(0);
    const int w = 640;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 10; ++x) {
            const int col = x % 5;
            const bool ink = col < 4 && ((col + y) % 2 == 0);
            EXPECT_EQ(idx[static_cast<std::size_t>((8 + y) * w + 6 + x)], ink ? 9 : 0)
                << x << "," << y;
        }
    // Half a unit of text is one unit; an odd measure rounds up.
    EXPECT_EQ(exact.text_width(fine, "A"), 3);
    // At four pixels to a unit each pixel of the font is a block of two.
    two_plane_renderer coarse(4);
    text_style s4;
    s4.fg = 9;
    EXPECT_EQ(coarse.draw_text({}, fine, s4, 3, 4, "AA"), 8);
    const auto idx4 = coarse.indices(0);
    EXPECT_EQ(idx4[static_cast<std::size_t>(16 * 1280 + 12)], 9);
    EXPECT_EQ(idx4[static_cast<std::size_t>(17 * 1280 + 13)], 9);
    EXPECT_EQ(idx4[static_cast<std::size_t>(16 * 1280 + 14)], 0);
    // Cut to the view, in the picture's pixels.
    two_plane_renderer cut(2);
    view v;
    v.max_x = 4, v.max_y = 0;
    text_style sc;
    sc.fg = 9;
    cut.draw_text(v, fine, sc, 3, 0, "AA");
    const auto idxc = cut.indices(0);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 20; ++x)
            if (x >= 10 || y >= 2) {
                EXPECT_EQ(idxc[static_cast<std::size_t>(y * 640 + x)], 0) << x << "," << y;
            }
    // The indexed renderer draws it too, a pixel to a unit (every other pixel of the font).
    indexed_renderer one;
    text_style s1;
    s1.fg = 9;
    EXPECT_EQ(one.draw_text({}, fine, s1, 3, 4, "AA"), 8);
    EXPECT_EQ(one.get_pixel(0, 3, 4), 9);
}

TEST(two_plane, a_mixed_frame_recolours_only_the_indexed_pixels_still_shown) {
    // An RGBA background, indexed text over it, then an RGBA sprite over part of the text.
    for (const int k : {1, 3}) {
        two_plane_renderer r(k, {64, 32, core::layout_space::pixel_shape::square});
        r.set_palette(0, ramp());
        r.draw_sprite({}, 0, 0, rgba_picture(64, 32, {10, 20, 30, 255}));
        // A bar of glyphs: 'D' is six columns wide, three rows, all ink in its first three.
        auto font = small_font(true);
        for (auto& g : font.glyphs)
            g.assign(4, 0xFF);
        text_style style;
        style.fg = 40;
        r.draw_text({}, font, style, 4, 4, "DDD");
        r.draw_sprite({}, 8, 4, rgba_picture(6, 2, {200, 100, 50, 255}));
        // The text's colour changes.
        r.set_palette(40, std::vector<content::rgb>{{1, 2, 3}});
        const auto& frame = r.screen_image();
        ASSERT_EQ(frame.width, 64 * k);
        const auto unit = [&](int ux, int uy, content::rgb c) {
            for (int dy = 0; dy < k; ++dy)
                for (int dx = 0; dx < k; ++dx)
                    expect_colour(frame, ux * k + dx, uy * k + dy, c);
        };
        unit(4, 4, {1, 2, 3});       // text still shown: the new colour
        unit(5, 6, {1, 2, 3});       // its last row, beside the sprite
        unit(8, 4, {200, 100, 50});  // under the sprite: the sprite
        unit(13, 5, {200, 100, 50}); // the sprite's last pixel
        unit(14, 5, {1, 2, 3});      // text again beyond it
        unit(8, 6, {1, 2, 3});       // the row under the sprite is text
        unit(0, 0, {10, 20, 30});    // the background
        unit(30, 20, {10, 20, 30});
        // The marks say which plane each pixel shows.
        const auto marks = r.marks(0);
        EXPECT_EQ(marks[static_cast<std::size_t>(4 * k * 64 * k + 4 * k)], 1);
        EXPECT_EQ(marks[static_cast<std::size_t>(4 * k * 64 * k + 8 * k)], 0);
        // A snapshot of a mixed frame is the composite, a pixel to a unit.
        const auto snap = r.snapshot();
        EXPECT_EQ(snap.format, content::pixel_format::rgba8);
        EXPECT_EQ(snap.width, 64);
        expect_colour(snap, 4, 4, {1, 2, 3});
        expect_colour(snap, 9, 5, {200, 100, 50});
    }
}

TEST(two_plane, rgba_pictures_are_clear_at_alpha_zero_and_blended_between) {
    two_plane_renderer r(2, {8, 8, core::layout_space::pixel_shape::square});
    r.set_palette(0, ramp());
    r.clear(0, 100);
    content::image sprite = rgba_picture(2, 1, {255, 255, 255, 0});
    sprite.pixels[4] = 0, sprite.pixels[5] = 0, sprite.pixels[6] = 0, sprite.pixels[7] = 128;
    const auto drawn = r.draw_sprite({}, 1, 1, sprite);
    ASSERT_TRUE(drawn);
    EXPECT_EQ(*drawn, (rect{1, 1, 2, 1}));
    const auto& frame = r.screen_image();
    expect_colour(frame, 2, 2, {100, 155, 50}); // clear: the palette's colour 100
    // Half of black over colour 100.
    expect_colour(frame, 4, 2, {50, 77, 25});
    EXPECT_EQ(r.get_pixel(0, 1, 1), 100);
    EXPECT_EQ(r.get_pixel(0, 2, 1), 0); // shows its colour, not an index
    // A blended pixel keeps its colour when the palette changes; a pen marks it indexed again.
    r.set_palette(100, std::vector<content::rgb>{{0, 0, 0}});
    expect_colour(r.screen_image(), 4, 2, {50, 77, 25});
    r.plot({}, {7, color_op::replace}, 2, 1);
    expect_colour(r.screen_image(), 4, 2, {7, 248, 3});
    // A colour swap passes over pixels that show their colour.
    r.draw_sprite({}, 0, 0, rgba_picture(1, 1, {9, 9, 9, 255}));
    r.replace_color({}, {0, 0, 8, 8}, 0, 5);
    expect_colour(r.screen_image(), 0, 0, {9, 9, 9});
}

TEST(two_plane, a_stretched_picture_is_sampled_at_the_pictures_pixels) {
    // A 2 x 2 picture stretched into one unit at two pixels to a unit keeps all four.
    two_plane_renderer r(2, {4, 4, core::layout_space::pixel_shape::square});
    const auto drawn = r.draw_sprite_scaled({}, 1, 1, 1, 1, indexed_picture(2, 2, {1, 2, 3, 4}));
    ASSERT_TRUE(drawn);
    EXPECT_EQ(*drawn, (rect{1, 1, 1, 1}));
    const auto idx = r.indices(0);
    EXPECT_EQ(idx[2 * 8 + 2], 1);
    EXPECT_EQ(idx[2 * 8 + 3], 2);
    EXPECT_EQ(idx[3 * 8 + 2], 3);
    EXPECT_EQ(idx[3 * 8 + 3], 4);
    // An RGBA layer the size of its view, in the picture's pixels, lands pixel for pixel.
    content::image layer = rgba_picture(4, 4, {0, 0, 0, 255});
    for (int i = 0; i < 16; ++i)
        layer.pixels[static_cast<std::size_t>(i * 4)] = static_cast<std::uint8_t>(i);
    view v;
    v.origin_x = 1, v.origin_y = 1, v.max_x = 1, v.max_y = 1;
    r.draw_sprite_scaled(v, 0, 0, 2, 2, layer);
    const auto& frame = r.screen_image();
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            EXPECT_EQ(pixel_at(frame, 2 + x, 2 + y)[0], y * 4 + x);
}

TEST(two_plane, copies_and_page_swaps_carry_both_planes_and_the_marks) {
    two_plane_renderer r(2, {16, 8, core::layout_space::pixel_shape::square});
    r.set_palette(0, ramp());
    r.clear(0, 4);
    r.draw_sprite({}, 0, 0, rgba_picture(2, 2, {50, 60, 70, 255}));
    const page_id back = r.create_page();
    r.copy_rect({}, 0, 0, 3, 2, {back}, 5, 3);
    r.swap_with_screen(back);
    const auto& frame = r.screen_image();
    expect_colour(frame, 10, 6, {50, 60, 70});
    expect_colour(frame, 13, 7, {50, 60, 70});
    expect_colour(frame, 14, 6, {4, 251, 2});
    expect_colour(frame, 0, 0, {0, 255, 0}); // the page made blank
    // Planes kept and put back.
    const auto kept = r.planes();
    r.clear(0, 9);
    r.restore(kept);
    EXPECT_EQ(r.screen_image().pixels, kept.composite().pixels);
}

TEST(two_plane, a_new_space_starts_an_empty_screen_of_its_size_times_the_pixels_to_a_unit) {
    two_plane_renderer r(3);
    r.clear(0, 5);
    r.begin_frame({1280, 720, core::layout_space::pixel_shape::square});
    EXPECT_EQ(r.width(), 1280);
    EXPECT_EQ(r.screen_image().width, 3840);
    EXPECT_EQ(r.screen_image().height, 2160);
    EXPECT_EQ(r.get_pixel(0, 0, 0), 0);
    r.plot({}, {6, color_op::replace}, 1279, 719);
    EXPECT_EQ(r.get_pixel(0, 1279, 719), 6);
    EXPECT_EQ(r.indices(0).back(), 6);
}

TEST(two_plane, refuses_a_page_too_large_and_takes_sizes_below_zero_as_none) {
    EXPECT_THROW(two_plane_renderer(16, {4000, 4000, core::layout_space::pixel_shape::square}),
                 std::length_error);
    two_plane_renderer r(2);
    EXPECT_THROW(r.begin_frame({100000, 100000, core::layout_space::pixel_shape::square}),
                 std::length_error);
    EXPECT_EQ(r.width(), 320); // (a refused size leaves the one there was)
    two_plane_renderer none(1, {-5, -7, core::layout_space::pixel_shape::square});
    EXPECT_EQ(none.width(), 0);
    EXPECT_EQ(none.screen_image().pixels.size(), 0u);
    none.plot({}, {3, color_op::replace}, 0, 0);
    EXPECT_EQ(two_plane_renderer(1000).pixels_per_unit(), two_plane_renderer::max_pixels_per_unit);
    EXPECT_EQ(two_plane_renderer(-3).pixels_per_unit(), 1);
}

TEST(two_plane, planes_of_mismatched_sizes_composite_and_copy_only_what_they_hold) {
    two_plane_renderer r(1, {4, 4, core::layout_space::pixel_shape::square});
    r.clear(0, 1);
    auto whole = r.planes();
    auto cut = whole;
    cut.index.resize(5);
    cut.rgba.resize(3 * 4);
    EXPECT_EQ(cut.pixel_count(), 3u);
    const auto shown = cut.composite();
    EXPECT_EQ(shown.width, 4);
    ASSERT_EQ(shown.pixels.size(), 64u);
    EXPECT_EQ(shown.pixels[15 * 4 + 3], 255); // (black beyond what it holds)
    cut.copy_pixel(whole, 2);
    cut.copy_pixel(whole, 10); // (past what it holds: left)
    whole.copy_pixel(cut, 10);
    auto odd = whole;
    odd.width = -3;
    EXPECT_EQ(odd.pixel_count(), 0u);
    EXPECT_TRUE(odd.composite().pixels.empty());
    r.restore(odd);
    r.restore(cut); // (not whole: nothing put back)
}

/// The composite as it is told: each pixel in its palette colour or its own, opaque; black where
/// the planes hold none.
std::vector<std::uint8_t> composite_by_the_book(const frame_planes& f) {
    const auto w = static_cast<std::size_t>(std::max(0, f.width));
    const auto h = static_cast<std::size_t>(std::max(0, f.height));
    std::vector<std::uint8_t> out(w * h * 4, 0);
    for (std::size_t i = 0; i < w * h; ++i)
        out[i * 4 + 3] = 255;
    for (std::size_t i = 0; i < f.pixel_count(); ++i) {
        if (f.indexed[i]) {
            const auto c = f.pal.colors[f.index[i]];
            out[i * 4] = c.r, out[i * 4 + 1] = c.g, out[i * 4 + 2] = c.b;
        } else {
            for (std::size_t c = 0; c < 3; ++c)
                out[i * 4 + c] = f.rgba[i * 4 + c];
        }
    }
    return out;
}

TEST(two_plane, the_composite_into_a_kept_picture_is_the_one_told_whatever_the_picture_held_before) {
    std::mt19937 rng(7);
    const auto byte = [&rng] { return static_cast<std::uint8_t>(rng() & 0xFF); };
    content::image kept;
    // Sizes that grow, shrink and stay, planes whole and cut short, and a picture that held
    // other pixels before each time.
    for (const auto [w, h, cut_to] : {std::array{13, 7, -1}, std::array{13, 7, 40}, std::array{5, 3, -1},
                                      std::array{40, 25, 300}, std::array{40, 25, -1}, std::array{0, 4, -1}}) {
        frame_planes f;
        f.width = w, f.height = h;
        const auto n = static_cast<std::size_t>(w * h);
        for (std::size_t i = 0; i < n; ++i) {
            f.index.push_back(byte());
            f.indexed.push_back(rng() & 1);
            for (int c = 0; c < 4; ++c)
                f.rgba.push_back(byte()); // (any alpha: the picture is opaque)
        }
        for (auto& colour : f.pal.colors)
            colour = {byte(), byte(), byte()};
        if (cut_to >= 0 && static_cast<std::size_t>(cut_to) < n) {
            f.index.resize(static_cast<std::size_t>(cut_to));
            f.rgba.resize(static_cast<std::size_t>(cut_to) * 4 + 4);
        }
        f.composite_into(kept);
        EXPECT_EQ(kept.width, w);
        EXPECT_EQ(kept.height, h);
        EXPECT_EQ(kept.format, content::pixel_format::rgba8);
        EXPECT_FALSE(kept.pal);
        EXPECT_EQ(kept.pixels, composite_by_the_book(f)) << w << "x" << h << " cut to " << cut_to;
        EXPECT_EQ(f.composite().pixels, kept.pixels);
    }
}

TEST(two_plane, the_screen_picture_follows_the_page_frame_after_frame) {
    two_plane_renderer r(2, {16, 8, core::layout_space::pixel_shape::square});
    r.set_palette(0, ramp());
    r.clear(0, 3);
    r.draw_sprite({}, 1, 1, rgba_picture(3, 3, {10, 20, 30, 255}));
    r.draw_sprite({}, 5, 2, rgba_picture(2, 2, {200, 100, 50, 90}));
    EXPECT_EQ(r.screen_image().pixels, composite_by_the_book(r.planes()));
    // The next frame is another picture, over what the last one had.
    r.clear(0, 9);
    r.draw_sprite({}, 8, 4, rgba_picture(4, 2, {1, 2, 3, 255}));
    r.set_palette(0, ramp());
    EXPECT_EQ(r.screen_image().pixels, composite_by_the_book(r.planes()));
    r.begin_frame({20, 10, core::layout_space::pixel_shape::square});
    EXPECT_EQ(r.screen_image().width, 40);
    EXPECT_EQ(r.screen_image().pixels, composite_by_the_book(r.planes()));
}

/// A random view of a page `units_w` x `units_h` units: an origin and a window that may reach past
/// the page or be cut short of it.
view random_view(std::mt19937& rng, int units_w, int units_h) {
    const auto below = [&rng](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    view v;
    v.origin_x = below(units_w + 6) - 3;
    v.origin_y = below(units_h + 6) - 3;
    if (rng() % 3) {
        v.max_x = below(units_w + 4) - 1;
        v.max_y = below(units_h + 4) - 1;
    }
    return v;
}

TEST(two_plane, an_indexed_picture_covers_the_units_inside_the_view_and_the_page_by_a_block_of_pixels_each) {
    std::mt19937 rng(11);
    const auto below = [&rng](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    for (const int k : {1, 2, 3}) {
        const int uw = 17, uh = 11;
        for (int round = 0; round < 60; ++round) {
            two_plane_renderer r(k, {uw, uh, core::layout_space::pixel_shape::square});
            r.set_palette(0, ramp());
            r.clear(0, 2);
            r.draw_sprite({}, 4, 3, rgba_picture(5, 4, {9, 8, 7, 255})); // (a plane of its own under)
            const auto before_index = std::vector<std::uint8_t>(r.indices(0).begin(), r.indices(0).end());
            const auto before_marks = std::vector<std::uint8_t>(r.marks(0).begin(), r.marks(0).end());
            content::image sprite;
            sprite.width = 1 + below(9), sprite.height = 1 + below(7);
            for (int n = 0; n < sprite.width * sprite.height; ++n)
                sprite.pixels.push_back(below(3) ? static_cast<std::uint8_t>(1 + below(250)) : 0);
            const view v = random_view(rng, uw, uh);
            const int x = below(uw + 12) - 6, y = below(uh + 10) - 5;
            const auto drawn = r.draw_sprite(v, x, y, sprite);

            auto index = before_index;
            auto marks = before_marks;
            const int max_x = v.max_x == view::whole_page ? uw - 1 : v.max_x;
            const int max_y = v.max_y == view::whole_page ? uh - 1 : v.max_y;
            int left = sprite.width, top = sprite.height, right = -1, bottom = -1;
            for (int row = 0; row < sprite.height; ++row)
                for (int col = 0; col < sprite.width; ++col) {
                    if (x + col < 0 || x + col > max_x || y + row < 0 || y + row > max_y)
                        continue;
                    left = std::min(left, col), right = std::max(right, col);
                    top = std::min(top, row), bottom = std::max(bottom, row);
                    const int ux = v.origin_x + x + col, uy = v.origin_y + y + row;
                    const auto colour = sprite.pixels[static_cast<std::size_t>(row * sprite.width + col)];
                    if (!colour || ux < 0 || ux >= uw || uy < 0 || uy >= uh)
                        continue;
                    for (int j = 0; j < k; ++j)
                        for (int i = 0; i < k; ++i) {
                            const auto at = static_cast<std::size_t>((uy * k + j) * uw * k + ux * k + i);
                            index[at] = colour;
                            marks[at] = 1;
                        }
                }
            EXPECT_EQ(std::vector<std::uint8_t>(r.indices(0).begin(), r.indices(0).end()), index)
                << "k " << k << " round " << round;
            EXPECT_EQ(std::vector<std::uint8_t>(r.marks(0).begin(), r.marks(0).end()), marks)
                << "k " << k << " round " << round;
            // (The part drawn is the part of the picture inside the window, whether or not the
            // page has room for it.)
            if (right < 0)
                EXPECT_FALSE(drawn);
            else
                EXPECT_EQ(drawn, (rect{x + left, y + top, right - left + 1, bottom - top + 1}));
        }
    }
}

TEST(two_plane, a_layer_of_the_pages_own_pixels_is_blended_over_the_page_where_it_covers_it) {
    std::mt19937 rng(5);
    const auto below = [&rng](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    for (const int k : {1, 2, 3}) {
        const int uw = 9, uh = 6;
        const int pw = uw * k, ph = uh * k;
        for (int round = 0; round < 40; ++round) {
            two_plane_renderer r(k, {uw, uh, core::layout_space::pixel_shape::square});
            r.set_palette(0, ramp());
            r.clear(0, 40);
            r.draw_sprite({}, 2, 1, rgba_picture(3, 2, {200, 10, 20, 255}));
            const auto under = r.screen_image().pixels;
            // A layer of the page's size (or, in the same units, one that sticks out of it), with
            // coverage of none, all and part.
            const int lw = (uw + below(3)) * k, lh = (uh + below(3)) * k;
            content::image layer;
            layer.width = lw, layer.height = lh;
            layer.format = content::pixel_format::rgba8;
            for (int n = 0; n < lw * lh; ++n) {
                const int kind = below(4);
                const std::uint8_t alpha = kind == 0 ? 255 : kind == 1 ? 0 : static_cast<std::uint8_t>(1 + below(254));
                layer.pixels.insert(layer.pixels.end(), {static_cast<std::uint8_t>(below(256)),
                                                         static_cast<std::uint8_t>(below(256)),
                                                         static_cast<std::uint8_t>(below(256)), alpha});
            }
            const view v = random_view(rng, uw, uh);
            const int x = below(5) - 2, y = below(5) - 2;
            r.draw_sprite_scaled(v, x, y, lw / k, lh / k, layer);
            const auto after = r.screen_image().pixels;
            const int max_x = v.max_x == view::whole_page ? uw - 1 : v.max_x;
            const int max_y = v.max_y == view::whole_page ? uh - 1 : v.max_y;
            for (int py = 0; py < ph; ++py)
                for (int px = 0; px < pw; ++px) {
                    // The layer's pixel here, if it covers it and the window lets it through.
                    const int col = px - (v.origin_x + x) * k, row = py - (v.origin_y + y) * k;
                    const int wx = px / k - v.origin_x, wy = py / k - v.origin_y; // (units, in the window)
                    const bool inside = col >= 0 && col < lw && row >= 0 && row < lh && wx >= 0 &&
                                        wx <= max_x && wy >= 0 && wy <= max_y;
                    const auto at = static_cast<std::size_t>(py * pw + px) * 4;
                    std::array<int, 3> want{under[at], under[at + 1], under[at + 2]}; // (as ints)
                    if (inside) {
                        const auto* c = &layer.pixels[static_cast<std::size_t>(row * lw + col) * 4];
                        if (c[3] == 255)
                            want = {c[0], c[1], c[2]};
                        else if (c[3] != 0)
                            for (std::size_t ch = 0; ch < 3; ++ch)
                                want[ch] = (c[ch] * c[3] + under[at + ch] * (255 - c[3]) + 127) / 255;
                    }
                    ASSERT_EQ((std::array<int, 3>{after[at], after[at + 1], after[at + 2]}), want)
                        << "k " << k << " round " << round << " pixel " << px << "," << py;
                }
        }
    }
}

// A palette changed once a frame with a layer has been told (and shown) leaves the layer alone:
// the picture is not made whole again, so nothing is drawn or read back for it, and it is the
// picture it would have been.
TEST(two_plane, a_palette_changed_after_the_frame_was_told_does_not_draw_the_layer_again) {
    int painted = 0;
    const auto frame_of = [&painted](two_plane_renderer& r) {
        r.set_layers_kept(true);
        r.set_palette(0, ramp());
        r.clear(0, 40);
        render::mesh_layer layer;
        layer.start(4, 4);
        render::mesh_layer::pass pass;
        pass.scissor = {0, 0, 2, 4};
        pass.paint = [&painted](const render::mesh_layer::pass&, std::uint8_t* rgba, int width, int,
                                std::vector<float>&) {
            ++painted;
            for (int y = 0; y < 4; ++y)
                std::fill_n(rgba + y * width * 4, 8, std::uint8_t{200});
        };
        layer.add(std::move(pass));
        r.place_layer({}, 1, 1, 4, 4, layer);
        // (A colour partly clear, over the layer and beside it: it waits for what is under it.)
        r.draw_sprite({}, 0, 0, rgba_picture(6, 3, {10, 220, 30, 100}));
    };
    const content::rgb changed{1, 2, 3};
    const std::span<const content::rgb> one(&changed, 1);
    two_plane_renderer untold(1, {8, 8, core::layout_space::pixel_shape::square});
    frame_of(untold);
    untold.set_palette(40, one);
    const auto want = untold.screen_image().pixels;
    painted = 0;

    two_plane_renderer told(1, {8, 8, core::layout_space::pixel_shape::square});
    frame_of(told);
    ASSERT_NE(told.describe_frame().meshes, nullptr);
    told.set_palette(40, one);
    EXPECT_EQ(painted, 0);
    EXPECT_EQ(told.screen_image().pixels, want);
    EXPECT_EQ(painted, 1);
    // Told again before it is made whole, it is made whole first: an executor blends the colours
    // waiting in one palette.
    painted = 0;
    two_plane_renderer again(1, {8, 8, core::layout_space::pixel_shape::square});
    frame_of(again);
    (void)again.describe_frame();
    again.set_palette(40, one);
    EXPECT_EQ(again.describe_frame().meshes, nullptr);
    EXPECT_EQ(painted, 1);
    EXPECT_EQ(again.screen_image().pixels, want);
}

TEST(two_plane, the_entries_it_may_be_showing_are_told_with_the_layer_still_to_draw) {
    int painted = 0;
    two_plane_renderer r(2, {8, 8, core::layout_space::pixel_shape::square});
    r.set_layers_kept(true);
    r.set_palette(0, ramp());
    r.clear(0, 40);
    r.plot({}, {41, color_op::replace}, 7, 7);
    render::mesh_layer layer;
    layer.start(16, 16);
    render::mesh_layer::pass pass;
    pass.scissor = {0, 0, 2, 4};
    pass.paint = [&painted](const render::mesh_layer::pass&, std::uint8_t*, int, int,
                            std::vector<float>&) { ++painted; };
    layer.add(std::move(pass));
    r.place_layer({}, 0, 0, 8, 8, layer);
    r.plot({}, {42, color_op::replace}, 3, 3);
    r.draw_sprite({}, 0, 0, rgba_picture(6, 3, {10, 220, 30, 100})); // (colours that wait)
    const auto shown = r.entries_shown();
    for (const std::size_t entry : {40u, 41u, 42u})
        EXPECT_TRUE(shown.test(entry)) << entry;
    EXPECT_FALSE(shown.test(43));
    r.set_free_entry(43, {1, 2, 3});
    EXPECT_EQ(r.palette().colors[43], (content::rgb{1, 2, 3}));
    EXPECT_EQ(painted, 0);
    // The frame made whole shows none that was not told.
    static_cast<void>(r.screen_image());
    EXPECT_EQ(painted, 1);
    const auto indices = r.indices(0), marks = r.marks(0);
    for (std::size_t i = 0; i < indices.size(); ++i)
        EXPECT_TRUE(!marks[i] || shown.test(indices[i])) << i;
    // What was drawn over the layer of a frame before is not of this one.
    r.clear(0, 50);
    layer.start(16, 16);
    r.place_layer({}, 0, 0, 8, 8, layer);
    EXPECT_FALSE(r.entries_shown().test(42));
}

TEST(two_plane,
     a_rule_for_the_pixels_to_a_unit_follows_each_space_and_makes_the_pages_again_when_it_changes) {
    two_plane_renderer r(1);
    r.set_unit_rule([](const core::layout_space& s) { return 1920 / s.width; });
    r.begin_frame({960, 540, core::layout_space::pixel_shape::square});
    EXPECT_EQ(r.pixels_per_unit(), 2);
    EXPECT_EQ(r.screen_image().width, 1920);
    EXPECT_EQ(r.screen_image().height, 1080);
    const auto other = r.create_page();
    r.clear(other, 5);
    r.plot({}, {7, color_op::replace}, 959, 539);
    EXPECT_EQ(r.get_pixel(0, 959, 539), 7);
    // The next space is a pixel to a unit: the screen and the other page are the new size, blank.
    r.begin_frame({1920, 1080, core::layout_space::pixel_shape::square});
    EXPECT_EQ(r.pixels_per_unit(), 1);
    EXPECT_EQ(r.screen_image().width, 1920);
    EXPECT_EQ(r.get_pixel(0, 959, 539), 0);
    EXPECT_EQ(r.planes(other).width, 1920);
    EXPECT_EQ(r.get_pixel(other, 100, 100), 0);
    r.plot({}, {9, color_op::replace}, 1919, 1079);
    EXPECT_EQ(r.get_pixel(0, 1919, 1079), 9);
    // The same space again changes nothing.
    r.begin_frame({1920, 1080, core::layout_space::pixel_shape::square});
    EXPECT_EQ(r.get_pixel(0, 1919, 1079), 9);
    // An answer is kept to 1 to the most; one that would make a page too large leaves the size
    // there was.
    r.set_unit_rule([](const core::layout_space&) { return 1000; });
    EXPECT_THROW(r.begin_frame({4000, 4000, core::layout_space::pixel_shape::square}),
                 std::length_error);
    EXPECT_EQ(r.pixels_per_unit(), 1);
    EXPECT_EQ(r.width(), 1920);
    r.set_unit_rule([](const core::layout_space&) { return 0; });
    r.begin_frame({10, 10, core::layout_space::pixel_shape::square});
    EXPECT_EQ(r.pixels_per_unit(), 1);
}

TEST(two_plane, points_and_lines_are_cut_to_the_view_only_when_it_says) {
    const core::layout_space space{40, 30};
    indexed_renderer open(space), cut(space);
    two_plane_renderer fine(1, space);
    view v;
    v.origin_x = 10, v.origin_y = 8, v.max_x = 14, v.max_y = 9;
    const pen p{5, color_op::replace};
    const auto draw = [&](renderer& r, const view& into) {
        for (const auto& [x, y] : {std::pair{-3, 4}, {0, 0}, {14, 9}, {15, 9}, {14, 10}, {6, -1}})
            r.plot(into, p, x, y);
        r.line(into, p, -8, -6, 25, 19);
        r.line(into, p, -4, 7, 19, 2);
        r.line(into, p, 7, -9, 7, 22);
    };
    auto asked = v;
    asked.clip_lines = true;
    draw(open, v);
    draw(cut, asked);
    draw(fine, asked);
    int spilled = 0, differing = 0, fine_differing = 0, inside_drawn = 0;
    for (int y = 0; y < 30; ++y)
        for (int x = 0; x < 40; ++x) {
            const bool inside = x >= 10 && x <= 24 && y >= 8 && y <= 17;
            // (Cut: what the uncut drawing has inside the view, and nothing outside it.)
            differing += cut.get_pixel(0, x, y) != (inside ? open.get_pixel(0, x, y) : 0);
            fine_differing += fine.get_pixel(0, x, y) != cut.get_pixel(0, x, y);
            spilled += !inside && open.get_pixel(0, x, y) != 0;
            inside_drawn += cut.get_pixel(0, x, y) != 0;
        }
    EXPECT_EQ(differing, 0);
    EXPECT_EQ(fine_differing, 0);
    EXPECT_GT(spilled, 0) << "without it they go on to the page's edges";
    EXPECT_GT(inside_drawn, 20);
}

// A stretched picture is put on the page by rows, its source columns and rows worked out once. It
// is held here to the stepping taken pixel by pixel (`raster::scaled`), each pixel written by
// itself: flipped, cut by the view and by the page, with clear, partly clear and opaque pixels, at
// several pixels to a unit, and over a kept layer.
TEST(two_plane, a_stretched_picture_is_the_stepping_taken_pixel_by_pixel) {
    std::mt19937 random(20260101);
    const auto pick = [&](int below) {
        return static_cast<int>(random() % static_cast<std::uint32_t>(below));
    };
    constexpr int w = 23, h = 17;
    int drawn = 0, kept_drawn = 0;
    for (int step = 0; step < 3000; ++step) {
        const int k = 1 + pick(3);
        const bool kept = k == 1 && pick(2) == 0;
        // (The reference has a unit to each of the other's pixels.)
        two_plane_renderer r(k, {w, h}), ref(1, {w * k, h * k});
        for (auto* each : {&r, &ref}) {
            each->set_palette(0, ramp());
            each->clear(0, 3);
            if (kept) {
                each->set_layers_kept(true);
                mesh_layer layer;
                layer.start(w, h);
                each->place_layer({}, 0, 0, w, h, layer);
                each->fill_rect({}, {9}, {2, 2, 7, 5});
            }
        }
        content::image sprite;
        sprite.width = 1 + pick(9), sprite.height = 1 + pick(9);
        const bool rgba = pick(2) == 0;
        if (rgba)
            sprite.format = content::pixel_format::rgba8;
        for (int n = 0; n < sprite.width * sprite.height; ++n) {
            if (!rgba) {
                sprite.pixels.push_back(static_cast<std::uint8_t>(pick(3) == 0 ? 0 : pick(256)));
                continue;
            }
            const int a = pick(3);
            for (int c = 0; c < 3; ++c)
                sprite.pixels.push_back(static_cast<std::uint8_t>(pick(256)));
            sprite.pixels.push_back(static_cast<std::uint8_t>(a == 0   ? 0
                                                              : a == 1 ? 255
                                                                       : 1 + pick(254)));
        }
        view v;
        v.origin_x = pick(9) - 4, v.origin_y = pick(9) - 4;
        v.max_x = pick(w + 6), v.max_y = pick(h + 6);
        const int x = pick(w + 20) - 14, y = pick(h + 20) - 14;
        const int sw = (pick(2) ? 1 : -1) * (1 + pick(40)),
                  sh = (pick(2) ? 1 : -1) * (1 + pick(30));
        // (A picture of the page's own pixels goes another way, told of elsewhere.)
        if (rgba && sw * k == sprite.width && sh * k == sprite.height)
            continue;
        r.draw_sprite_scaled(v, x, y, sw, sh, sprite);
        view fine = v;
        fine.origin_x *= k, fine.origin_y *= k;
        fine.max_x = (v.max_x + 1) * k - 1, fine.max_y = (v.max_y + 1) * k - 1;
        raster::scaled(fine, x * k, y * k, sw * k, sh * k, sprite.width, sprite.height,
                       [&](int px, int py, int col, int row) {
                           const auto i = static_cast<std::size_t>(row * sprite.width + col);
                           content::image one;
                           one.width = one.height = 1;
                           one.format = sprite.format;
                           const auto n = rgba ? std::size_t{4} : std::size_t{1};
                           one.pixels.assign(sprite.pixels.begin() + static_cast<long>(i * n),
                                             sprite.pixels.begin() + static_cast<long>(i * n + n));
                           ref.draw_sprite({}, px, py, one);
                           ++drawn;
                       });
        if (kept) {
            ++kept_drawn;
            const auto a = r.describe_frame(), b = ref.describe_frame();
            ASSERT_TRUE(
                std::equal(a.covers.begin(), a.covers.end(), b.covers.begin(), b.covers.end()))
                << "step " << step;
            ASSERT_EQ(a.over_top, b.over_top) << "step " << step;
            ASSERT_EQ(a.over_bottom, b.over_bottom) << "step " << step;
            ASSERT_EQ(a.blends.size(), b.blends.size()) << "step " << step;
        }
        const auto mine = r.planes(), theirs = ref.planes();
        ASSERT_EQ(mine.index, theirs.index) << "step " << step;
        ASSERT_EQ(mine.indexed, theirs.indexed) << "step " << step;
        ASSERT_EQ(mine.rgba, theirs.rgba) << "step " << step;
    }
    EXPECT_GT(drawn, 100000);
    EXPECT_GT(kept_drawn, 100);
}

TEST(two_plane, what_is_hidden_of_a_picture_or_a_dot_is_left_out_to_the_pixel) {
    constexpr int w = 20, h = 12, k = 3;
    const rect area{9, 6, 30, 21};
    // (Every third pixel of the area across is nearer than the thing.)
    std::vector<float> depths;
    for (int y = 0; y < area.h; ++y)
        for (int x = 0; x < area.w; ++x)
            depths.push_back(x % 3 == 0 ? 2.0f : 0.5f);
    const hidden_by by{area, k, depths.data(), 1.0f};
    const auto indexed = indexed_picture(2, 2, {200, 201, 202, 203});
    const auto rgba = rgba_picture(2, 2, {10, 20, 250, 128});
    for (const auto* sprite : {&indexed, &rgba}) {
        two_plane_renderer behind(k, {w, h}), whole(k, {w, h}), empty(k, {w, h});
        for (auto* each : {&behind, &whole, &empty}) {
            each->set_palette(0, ramp());
            each->clear(0, 3);
        }
        view v;
        v.max_x = w - 1, v.max_y = h - 1;
        whole.draw_sprite_scaled(v, 1, 1, 14, 9, *sprite);
        behind.draw_sprite_behind(v, 1, 1, 14, 9, *sprite, by);
        const auto seen = behind.screen_image(), all = whole.screen_image(),
                   none = empty.screen_image();
        int hidden = 0;
        for (int y = 0; y < h * k; ++y)
            for (int x = 0; x < w * k; ++x) {
                const auto i = static_cast<std::size_t>(y * w * k + x) * 4;
                const auto same = [&](const content::image& other) {
                    return std::equal(&seen.pixels[i], &seen.pixels[i] + 4, &other.pixels[i]);
                };
                ASSERT_TRUE(same(by.hides(x, y) ? none : all)) << x << ", " << y;
                hidden += by.hides(x, y) &&
                          !std::equal(&all.pixels[i], &all.pixels[i] + 4, &none.pixels[i]);
            }
        EXPECT_GT(hidden, 100);
        // Without depths nothing is hidden.
        empty.draw_sprite_behind(v, 1, 1, 14, 9, *sprite, {});
        EXPECT_EQ(empty.screen_image().pixels, all.pixels);
    }
    two_plane_renderer r(k, {w, h});
    r.set_palette(0, ramp());
    r.clear(0, 3);
    r.plot_behind({}, {200, color_op::replace}, 5, 4, by);
    const auto shown = r.screen_image();
    for (int x = 0; x < k; ++x)
        EXPECT_EQ(shown.pixels[static_cast<std::size_t>(4 * k * w * k + 5 * k + x) * 4],
                  x == 0 ? 3 : 200);
}

TEST(own_ink, a_screen_shows_any_number_of_colours_and_the_palette_changes_none_of_them) {
    two_plane_renderer r(1);
    r.set_palette(0, ramp());
    for (int n = 0; n < 4096; ++n)
        r.fill_rect({}, {one_of_many(n)}, {n % 128 * 2, n / 128 * 2, 2, 2});
    r.fill_rect({}, {7}, {300, 0, 2, 2});
    const std::vector<content::rgb> black(256);
    r.set_palette(0, black);
    for (int n = 0; n < 4096; ++n)
        ASSERT_EQ(shown_at(r, n % 128 * 2 + 1, n / 128 * 2 + 1), one_of_many(n)) << n;
    EXPECT_EQ(shown_at(r, 300, 0), content::rgb{});
    // (An entry drawn over one follows the palette again.)
    r.set_palette(0, ramp());
    r.fill_rect({}, {7}, {0, 0, 2, 2});
    EXPECT_EQ(shown_at(r, 1, 1), ramp()[7]);
}

TEST(own_ink,
     words_lines_points_and_a_cleared_page_are_in_it_and_the_indexed_renderer_takes_the_nearest) {
    const content::rgb ground{12, 34, 56}, words{200, 100, 1}, line{1, 250, 129}, dot{77, 78, 79};
    const auto font = small_font(false);
    const auto draw = [&](renderer& r) {
        r.set_palette(0, ramp());
        r.clear(0, ground);
        text_style style;
        style.fg = words;
        r.draw_text({}, font, style, 10, 10, "A");
        r.line({}, {line}, 30, 30, 40, 30);
        r.plot({}, {dot}, 50, 50);
        r.replace_color({}, {50, 50, 1, 1}, dot, words);
        r.replace_color({}, {35, 30, 1, 1}, line, 9);
    };
    two_plane_renderer full(1);
    draw(full);
    EXPECT_EQ(shown_at(full, 0, 0), ground);
    EXPECT_EQ(shown_at(full, 10, 10), words);
    EXPECT_EQ(shown_at(full, 34, 30), line);
    EXPECT_EQ(shown_at(full, 35, 30), ramp()[9]);
    EXPECT_EQ(shown_at(full, 50, 50), words);
    indexed_renderer indexed;
    draw(indexed);
    content::palette colours;
    std::ranges::copy(ramp(), colours.colors.begin());
    EXPECT_EQ(indexed.get_pixel(0, 0, 0), nearest_entry(colours, ground));
    EXPECT_EQ(indexed.get_pixel(0, 10, 10), nearest_entry(colours, words));
    EXPECT_EQ(indexed.get_pixel(0, 34, 30), nearest_entry(colours, line));
}
