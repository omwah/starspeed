#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"

#include <gtest/gtest.h>
#include <vector>

using namespace starspeed;
using namespace starspeed::render;

namespace {

content::image make_sprite(int w, int h, std::initializer_list<int> px) {
    content::image i;
    i.width = w, i.height = h;
    for (int p : px)
        i.pixels.push_back(static_cast<std::uint8_t>(p));
    return i;
}

/// A 4-glyph ('A'..'D') font: 3 rows high + 1 descender, one byte per row.
/// Glyph c, row r is the single byte 0xE0 >> c (columns 0-2 for A, 1-3 for B, ...).
content::font make_font(bool proportional) {
    content::font f;
    f.first_char = 'A';
    f.glyph_count = 4;
    f.height = 3;
    f.descender = 1;
    f.spacing = 1;
    f.fixed_width = proportional ? 0 : 4;
    if (proportional)
        f.widths = {3, 4, 5, 6};
    f.row_bytes = 1;
    for (int c = 0; c < 4; ++c)
        f.glyphs.push_back(std::vector<std::uint8_t>(4, static_cast<std::uint8_t>(0xE0 >> c)));
    return f;
}

} // namespace

TEST(renderer, pages_clear_show_and_swap) {
    indexed_renderer r;
    const page_id p = r.create_page();
    EXPECT_GT(p, 0);
    r.clear(p, 7);
    EXPECT_EQ(r.get_pixel(0, 5, 5), 0);
    r.show(p);
    EXPECT_EQ(r.get_pixel(0, 5, 5), 7);
    r.clear(p, 9);
    r.swap_with_screen(p);
    EXPECT_EQ(r.get_pixel(0, 0, 0), 9);
    EXPECT_EQ(r.get_pixel(p, 0, 0), 7);
    r.destroy_page(p);
    EXPECT_THROW(r.clear(p, 0), std::out_of_range);
    EXPECT_EQ(r.create_page(), p); // the slot is reused
    EXPECT_EQ(r.get_pixel(0, -1, 0), 0);
    EXPECT_EQ(r.get_pixel(0, 320, 0), 0);
}

TEST(renderer, plot_applies_the_colour_operation_and_origin) {
    indexed_renderer r;
    view v;
    v.origin_x = 10, v.origin_y = 20;
    r.plot(v, {0b1100, color_op::replace}, 1, 2);
    EXPECT_EQ(r.get_pixel(0, 11, 22), 0b1100);
    r.plot(v, {0b0110, color_op::bit_and}, 1, 2);
    EXPECT_EQ(r.get_pixel(0, 11, 22), 0b0100);
    r.plot(v, {0b0011, color_op::bit_or}, 1, 2);
    EXPECT_EQ(r.get_pixel(0, 11, 22), 0b0111);
    r.plot(v, {0b0101, color_op::bit_xor}, 1, 2);
    EXPECT_EQ(r.get_pixel(0, 11, 22), 0b0010);
    r.plot(v, {1, color_op::replace}, 500, 500); // off the page: ignored
}

TEST(renderer, lines_include_both_end_points_in_every_direction) {
    indexed_renderer r;
    const pen p{5, color_op::replace};
    const int cases[][4] = {{10, 10, 50, 10}, {10, 10, 10, 50}, {10, 10, 40, 40}, {40, 40, 10, 10},
                            {10, 40, 40, 10}, {10, 10, 60, 30}, {10, 10, 30, 60}, {60, 30, 10, 10}};
    for (const auto& c : cases) {
        r.clear(0, 0);
        r.line({}, p, c[0], c[1], c[2], c[3]);
        EXPECT_EQ(r.get_pixel(0, c[0], c[1]), 5);
        EXPECT_EQ(r.get_pixel(0, c[2], c[3]), 5);
        int count = 0;
        for (auto v : r.pixels(0))
            count += v == 5;
        EXPECT_EQ(count, std::max(std::abs(c[2] - c[0]), std::abs(c[3] - c[1])) +
                             1); // one pixel per major step
    }
    r.clear(0, 0);
    r.line({}, p, 3, 3, 3, 3);
    EXPECT_EQ(r.get_pixel(0, 3, 3), 5);
}

TEST(renderer, a_line_and_its_reverse_are_the_same_picture) {
    indexed_renderer a, b;
    a.line({}, {1, color_op::replace}, 5, 7, 80, 33);
    b.line({}, {1, color_op::replace}, 80, 33, 5, 7);
    EXPECT_TRUE(std::equal(a.pixels(0).begin(), a.pixels(0).end(), b.pixels(0).begin()));
}

TEST(renderer, fill_spans_skips_degenerate_spans_at_the_edge_markers) {
    indexed_renderer r;
    std::vector<std::uint16_t> left(200, 0), right(200, 0);
    left[10] = 5, right[10] = 8; // a normal span
    left[11] = 9, right[11] = 3; // empty (right < left)
    left[12] = 0, right[12] = 0; // one pixel at x = 0: skipped
    left[13] = 7, right[13] = 7; // one pixel: drawn
    left[14] = 100, right[14] = 100;
    view v;
    v.skip_x = 100; // one pixel at skip_x: skipped
    r.fill_spans(v, 3, 10, 14, left, right);
    for (int x = 5; x <= 8; ++x)
        EXPECT_EQ(r.get_pixel(0, x, 10), 3);
    EXPECT_EQ(r.get_pixel(0, 4, 10), 0);
    EXPECT_EQ(r.get_pixel(0, 9, 10), 0);
    EXPECT_EQ(r.get_pixel(0, 3, 11), 0);
    EXPECT_EQ(r.get_pixel(0, 0, 12), 0);
    EXPECT_EQ(r.get_pixel(0, 7, 13), 3);
    EXPECT_EQ(r.get_pixel(0, 100, 14), 0);
}

TEST(renderer, copy_rect_between_pages_with_origins) {
    indexed_renderer r;
    const page_id p = r.create_page();
    r.clear(p, 4);
    view src{p}, dst{0};
    dst.origin_x = 100;
    r.copy_rect(src, 10, 10, 5, 3, dst, 1, 2);
    EXPECT_EQ(r.get_pixel(0, 101, 2), 4);
    EXPECT_EQ(r.get_pixel(0, 105, 4), 4);
    EXPECT_EQ(r.get_pixel(0, 106, 4), 0);
    EXPECT_EQ(r.get_pixel(0, 101, 5), 0);
}

TEST(renderer, fill_rect_is_clipped_to_the_page_for_a_huge_or_an_off_screen_rectangle) {
    indexed_renderer r({40, 30});
    r.fill_rect({}, {5}, {-100000, -100000, 200000, 200000});
    EXPECT_EQ(r.get_pixel(0, 0, 0), 5);
    EXPECT_EQ(r.get_pixel(0, 39, 29), 5);
    r.fill_rect({}, {0}, {0, 0, 40, 30});
    r.fill_rect({}, {6}, {35, 25, 4096, 4096});
    EXPECT_EQ(r.get_pixel(0, 34, 25), 0);
    EXPECT_EQ(r.get_pixel(0, 35, 25), 6);
    EXPECT_EQ(r.get_pixel(0, 39, 29), 6);
    // Off the page on every side, and with an origin that moves it on or off.
    for (const rect off : {rect{40, 0, 10, 10}, rect{-10, 0, 10, 10}, rect{0, 30, 10, 10},
                           rect{0, -10, 10, 10}, rect{0, 0, 0, 5}, rect{0, 0, -4, 5}})
        r.fill_rect({}, {9}, off);
    for (int y = 0; y < 30; ++y)
        for (int x = 0; x < 40; ++x)
            EXPECT_NE(r.get_pixel(0, x, y), 9);
    r.fill_rect({}, {0}, {0, 0, 40, 30});
    view moved{};
    moved.origin_x = 38, moved.origin_y = 28;
    r.fill_rect(moved, {7}, {0, 0, 100, 100});
    EXPECT_EQ(r.get_pixel(0, 37, 28), 0);
    EXPECT_EQ(r.get_pixel(0, 38, 28), 7);
    EXPECT_EQ(r.get_pixel(0, 39, 29), 7);
}

TEST(renderer, replace_color_only_touches_matching_pixels) {
    indexed_renderer r;
    r.clear(0, 1);
    r.plot({}, {2, color_op::replace}, 6, 6);
    r.replace_color({}, {5, 5, 4, 4}, 1, 9);
    EXPECT_EQ(r.get_pixel(0, 5, 5), 9);
    EXPECT_EQ(r.get_pixel(0, 6, 6), 2);
    EXPECT_EQ(r.get_pixel(0, 9, 9), 1);
}

TEST(renderer, sprites_are_transparent_at_zero_and_clipped) {
    indexed_renderer r;
    const auto s = make_sprite(3, 2, {1, 0, 2, 3, 4, 0});
    auto drawn = r.draw_sprite({}, 10, 10, s);
    ASSERT_TRUE(drawn);
    EXPECT_EQ(*drawn, (rect{10, 10, 3, 2}));
    EXPECT_EQ(r.get_pixel(0, 10, 10), 1);
    EXPECT_EQ(r.get_pixel(0, 11, 10), 0); // transparent: left alone
    EXPECT_EQ(r.get_pixel(0, 12, 10), 2);
    EXPECT_EQ(r.get_pixel(0, 11, 11), 4);

    r.clear(0, 0);
    view v;
    v.max_x = 100, v.max_y = 50;
    drawn = r.draw_sprite(v, -1, -1, s); // loses its left column and top row
    ASSERT_TRUE(drawn);
    EXPECT_EQ(*drawn, (rect{0, 0, 2, 1}));
    EXPECT_EQ(r.get_pixel(0, 0, 0), 4); // row 1, column 1 of the sprite
    EXPECT_EQ(r.get_pixel(0, 1, 0), 0); // row 1, column 2 is transparent
    EXPECT_FALSE(r.draw_sprite(v, 101, 0, s));
    EXPECT_FALSE(r.draw_sprite(v, 0, 51, s));
    EXPECT_FALSE(r.draw_sprite(v, -3, 0, s));
    drawn = r.draw_sprite(v, 99, 50, s); // clipped on the right and bottom
    ASSERT_TRUE(drawn);
    EXPECT_EQ(*drawn, (rect{99, 50, 2, 1}));
    EXPECT_FALSE(r.draw_sprite({}, 0, 0, content::image{}));
}

TEST(renderer, sprites_are_drawn_with_the_view_origin) {
    indexed_renderer r;
    view v;
    v.origin_x = 50, v.origin_y = 60;
    r.draw_sprite(v, 1, 1, make_sprite(1, 1, {7}));
    EXPECT_EQ(r.get_pixel(0, 51, 61), 7);
}

TEST(renderer, scaled_sprites_follow_the_drivers_accumulator) {
    indexed_renderer r;
    // Same size: an identical copy.
    const auto s = make_sprite(4, 4, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16});
    auto drawn = r.draw_sprite_scaled({}, 10, 10, 4, 4, s);
    ASSERT_TRUE(drawn);
    EXPECT_EQ(*drawn, (rect{10, 10, 4, 4}));
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            EXPECT_EQ(r.get_pixel(0, 10 + x, 10 + y), 1 + y * 4 + x);

    // Half size: the accumulator starts at -1 and gains 4 per step, subtracting 2 per source
    // step, so destination rows and columns 0 and 1 take source rows and columns 0 and 2.
    r.clear(0, 0);
    r.draw_sprite_scaled({}, 10, 10, 2, 2, s);
    EXPECT_EQ(r.get_pixel(0, 10, 10), 1);
    EXPECT_EQ(r.get_pixel(0, 11, 10), 3);
    EXPECT_EQ(r.get_pixel(0, 10, 11), 9);
    EXPECT_EQ(r.get_pixel(0, 11, 11), 11);

    // A negative width or height flips the picture.
    r.clear(0, 0);
    r.draw_sprite_scaled({}, 10, 10, -4, 4, s);
    EXPECT_EQ(r.get_pixel(0, 10, 10), 4);
    EXPECT_EQ(r.get_pixel(0, 13, 10), 1);
    r.clear(0, 0);
    r.draw_sprite_scaled({}, 10, 10, 4, -4, s);
    EXPECT_EQ(r.get_pixel(0, 10, 10), 13);
    EXPECT_EQ(r.get_pixel(0, 10, 13), 1);

    // Clipping reports the visible box.
    view v;
    v.max_x = 11;
    drawn = r.draw_sprite_scaled(v, 10, 10, 4, 4, s);
    ASSERT_TRUE(drawn);
    EXPECT_EQ(*drawn, (rect{10, 10, 2, 4}));
    EXPECT_FALSE(r.draw_sprite_scaled({}, 0, 0, 0, 5, s));
}

TEST(renderer, set_palette_and_screen_image) {
    indexed_renderer r;
    const content::rgb colors[] = {{1, 2, 3}, {4, 5, 6}};
    r.set_palette(254, colors);
    EXPECT_EQ(r.palette().colors[254], (content::rgb{1, 2, 3}));
    EXPECT_EQ(r.palette().colors[255], (content::rgb{4, 5, 6}));
    r.set_palette(255, colors); // wraps past 255
    EXPECT_EQ(r.palette().colors[0], (content::rgb{4, 5, 6}));
    const auto& img = r.screen_image();
    EXPECT_EQ(img.width, 320);
    EXPECT_TRUE(img.valid());
    ASSERT_TRUE(img.pal);
    EXPECT_EQ(img.pal->colors[254], (content::rgb{1, 2, 3}));
}

TEST(renderer_text, measures_and_advances) {
    indexed_renderer r;
    const auto fixed = make_font(false);
    const auto prop = make_font(true);
    EXPECT_EQ(r.text_width(fixed, "ABA"), 15);            // (4 + 1) each
    EXPECT_EQ(r.text_width(prop, "ABCD"), 4 + 5 + 6 + 7); // widths + spacing
    EXPECT_EQ(r.text_width(prop, "A\x85"
                                 "B"),
              4 + 5);                        // a colour code takes no space
    EXPECT_EQ(r.text_width(prop, "xyz"), 0); // not in the font
}

TEST(renderer_text, draws_glyph_bits_in_the_style_colour) {
    indexed_renderer r;
    text_style st;
    st.fg = 9;
    const auto f = make_font(true);
    const int end = r.draw_text({}, f, st, 10, 20, "A");
    // Glyph A is 0xE0: three pixels on in each of the rows (the width is 3).
    for (int row = 0; row < 3; ++row)
        for (int x = 0; x < 3; ++x)
            EXPECT_EQ(r.get_pixel(0, 10 + x, 20 + row), 9);
    EXPECT_EQ(r.get_pixel(0, 10, 23), 0); // descender rows only with the style flag
    EXPECT_EQ(end, 10 + 4);               // width 3 + spacing 1
}

TEST(renderer_text, optional_descender_rows_and_opaque_cells) {
    indexed_renderer r;
    r.clear(0, 2);
    text_style st;
    st.fg = 9, st.background = 5, st.opaque = true, st.descender_rows = true;
    const auto f = make_font(true);
    r.draw_text({}, f, st, 0, 0, "B");  // glyph B = 0x70: columns 1-3, cell width 4 + 1 spacing
    EXPECT_EQ(r.get_pixel(0, 0, 0), 5); // background in the cell
    EXPECT_EQ(r.get_pixel(0, 1, 0), 9);
    EXPECT_EQ(r.get_pixel(0, 4, 0), 5); // the spacing column is cleared too
    EXPECT_EQ(r.get_pixel(0, 1, 3), 9); // the descender row was drawn
    EXPECT_EQ(r.get_pixel(0, 5, 0), 2); // beyond the cell: untouched
}

TEST(renderer_text, high_bit_bytes_change_the_colour_and_persist) {
    indexed_renderer r;
    text_style st;
    st.fg = 1;
    const auto f = make_font(true);
    r.draw_text({}, f, st, 0, 0,
                "A\x87"
                "A"); // 0x87: switch to colour 7
    EXPECT_EQ(r.get_pixel(0, 0, 0), 1);
    EXPECT_EQ(r.get_pixel(0, 4, 0), 7);
    EXPECT_EQ(st.fg, 7); // the style keeps the last colour
}

TEST(renderer_text, fixed_width_text_is_cut_at_the_right_edge) {
    indexed_renderer r;
    text_style st;
    st.fg = 3;
    const auto f = make_font(false); // advance 5
    view v;
    v.max_x = 12;
    const int end = r.draw_text(v, f, st, 0, 0, "AAAA");
    // x runs 4, 9, 14 >= 12: the third glyph crosses the edge and is the last one drawn.
    EXPECT_EQ(r.get_pixel(0, 0, 0), 3);
    EXPECT_EQ(r.get_pixel(0, 5, 0), 3);
    EXPECT_EQ(r.get_pixel(0, 10, 0), 3);
    EXPECT_EQ(r.get_pixel(0, 15, 0), 0);
    EXPECT_EQ(end, 5 + 5 + 3); // the last advance loses the overhang
    r.clear(0, 0);
    r.draw_text(v, f, st, 0, 0, "AAAA", clip_none); // without clipping all four are drawn
    EXPECT_EQ(r.get_pixel(0, 15, 0), 3);
}

TEST(renderer_text, rows_outside_the_view_are_dropped) {
    indexed_renderer r;
    text_style st;
    st.fg = 3;
    const auto f = make_font(true);
    view v;
    v.max_y = 100;
    r.draw_text(v, f, st, 0, -2, "A"); // three rows high: only one row remains
    EXPECT_EQ(r.get_pixel(0, 0, 0), 3);
    EXPECT_EQ(r.get_pixel(0, 0, 1), 0);
    EXPECT_EQ(r.draw_text(v, f, st, 0, 200, "A"), 0); // entirely below: nothing, x unchanged
    EXPECT_EQ(r.get_pixel(0, 0, 199), 0);
}

TEST(renderer_text, empty_input_draws_nothing) {
    indexed_renderer r;
    text_style st;
    EXPECT_EQ(r.draw_text({}, make_font(true), st, 7, 7, ""), 7);
    EXPECT_EQ(r.draw_text({}, content::font{}, st, 7, 7, "A"), 7);
}

TEST(renderer, has_the_size_of_the_space_it_draws_for_and_views_reach_the_whole_page) {
    indexed_renderer r({640, 360});
    EXPECT_EQ(r.screen_image().width, 640);
    EXPECT_EQ(r.screen_image().height, 360);
    r.draw_sprite({}, 638, 358,
                  make_sprite(4, 4, {7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7}));
    EXPECT_EQ(r.get_pixel(0, 639, 359), 7);
    const auto page = r.create_page();
    r.fill_rect({page}, {9}, {0, 0, 1000, 1000});
    EXPECT_EQ(r.get_pixel(page, 639, 359), 9);

    r.begin_frame({640, 360});
    EXPECT_EQ(r.get_pixel(0, 639, 359), 7) << "the same space changes nothing";
    r.begin_frame({});
    EXPECT_EQ(r.screen_image().width, 320);
    EXPECT_EQ(r.screen_image().height, 200);
    EXPECT_EQ(r.screen_image().pixels.size(), 64000u);
    // A page made before keeps its size and what is on it; showing it puts on the screen what fits.
    EXPECT_EQ(r.get_pixel(page, 639, 359), 9);
    EXPECT_EQ(r.pixels(page).size(), 640u * 360u);
    r.show(page);
    EXPECT_EQ(r.get_pixel(0, 319, 199), 9);
    EXPECT_EQ(r.screen_image().pixels.size(), 64000u);
    const auto small = r.create_page();
    EXPECT_EQ(r.pixels(small).size(), 64000u);
    EXPECT_FALSE(r.draw_sprite({}, 320, 0, make_sprite(1, 1, {7})));
    EXPECT_FALSE(r.draw_sprite({}, 0, 200, make_sprite(1, 1, {7})));
}

namespace {

/// A font of one glyph, 'A', 20 columns wide and 2 rows high, ink in its last column and its first.
content::font wide_font() {
    content::font f;
    f.first_char = 'A';
    f.glyph_count = 1;
    f.height = 2;
    f.row_bytes = 3;
    f.fixed_width = 20;
    f.glyphs.push_back({0x80, 0x00, 0x10, 0x80, 0x00, 0x10}); // columns 0 and 19, both rows
    return f;
}

} // namespace

TEST(renderer_text, a_glyph_wider_than_sixteen_columns_is_drawn_whole_on_the_indexed_page) {
    indexed_renderer r;
    text_style st;
    st.fg = 9;
    const int end = r.draw_text({}, wide_font(), st, 4, 3, "A");
    EXPECT_EQ(end, 24);
    EXPECT_EQ(r.get_pixel(0, 4, 3), 9);
    EXPECT_EQ(r.get_pixel(0, 4 + 19, 3), 9) << "the last column is past the driver's two bytes";
    EXPECT_EQ(r.get_pixel(0, 4 + 19, 4), 9);
    EXPECT_EQ(r.get_pixel(0, 4 + 10, 3), 0);
}

TEST(renderer_text, a_glyph_wider_than_sixteen_columns_is_drawn_whole_in_the_two_plane_renderer) {
    two_plane_renderer r(2);
    r.set_palette(0, std::vector<content::rgb>(256, content::rgb{10, 20, 30}));
    text_style st;
    st.fg = 9;
    r.draw_text({}, wide_font(), st, 4, 3, "A");
    const auto planes = r.planes(0);
    const auto at = [&](int ux, int uy) {
        return planes.index[static_cast<std::size_t>(uy * 2 * planes.width + ux * 2)];
    };
    EXPECT_EQ(at(4, 3), 9);
    EXPECT_EQ(at(4 + 19, 3), 9);
    EXPECT_EQ(at(4 + 10, 3), 0);
}

TEST(renderer_text, a_font_of_sixteen_columns_or_fewer_keeps_the_drivers_routine) {
    content::font f = wide_font();
    EXPECT_TRUE(f.needs_fine_text());
    f.row_bytes = 2;
    EXPECT_FALSE(f.needs_fine_text());
    f.detail = 2;
    EXPECT_TRUE(f.needs_fine_text());
}
