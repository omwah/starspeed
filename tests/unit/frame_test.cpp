// A frame told in its layers: the layer of meshes and its passes, what the two-plane renderer tells
// of a frame (the planes under the meshes, the layer and its place, the over planes and what each
// of their pixels holds), and the software executor's picture of it, byte for byte the picture of
// the renderer that draws the layer at once, whatever is drawn over the layer and in what order.
#include "core/frame_stages.h"
#include "render/frame.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::render;

namespace {

core::layout_space space_of(int w, int h) {
    core::layout_space s;
    s.width = w;
    s.height = h;
    return s;
}

/// A pass that writes `colour` at the pixels `at` (x, y) of the layer, and notes that it was drawn.
mesh_layer::pass dots(std::vector<std::array<int, 2>> at, std::array<std::uint8_t, 4> colour,
                      int* drawn = nullptr) {
    return {{0, 0, 0, 0},
            {},
            [at = std::move(at), colour, drawn](const mesh_layer::pass&, std::uint8_t* rgba,
                                                int width, int height, std::vector<float>&) {
                if (drawn)
                    ++*drawn;
                for (const auto& [x, y] : at)
                    if (x >= 0 && y >= 0 && x < width && y < height)
                        for (std::size_t c = 0; c < 4; ++c)
                            rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                  static_cast<std::size_t>(x)) *
                                     4 +
                                 c] = colour[c];
            }};
}

content::image rgba_picture(int w, int h, std::array<std::uint8_t, 4> colour) {
    content::image i;
    i.width = w, i.height = h;
    i.format = content::pixel_format::rgba8;
    for (int n = 0; n < w * h; ++n)
        i.pixels.insert(i.pixels.end(), colour.begin(), colour.end());
    return i;
}

std::vector<content::rgb> ramp() {
    std::vector<content::rgb> colours;
    for (int n = 0; n < 256; ++n)
        colours.push_back({static_cast<std::uint8_t>(n), static_cast<std::uint8_t>(255 - n),
                           static_cast<std::uint8_t>(n / 2)});
    return colours;
}

/// The picture the software executor makes of what `r` tells of its frame.
content::image executed(two_plane_renderer& r) {
    content::image out;
    execute_software(r.describe_frame(), out);
    return out;
}

} // namespace

TEST(mesh_layer, a_started_layer_is_clear_and_of_its_size_and_has_no_passes) {
    mesh_layer layer;
    EXPECT_EQ(layer.pixels(), nullptr);
    layer.start(3, 2);
    ASSERT_NE(layer.pixels(), nullptr);
    EXPECT_EQ(layer.width(), 3);
    EXPECT_EQ(layer.height(), 2);
    layer.add(dots({{1, 1}}, {9, 9, 9, 255}));
    layer.start(3, 2);
    EXPECT_TRUE(layer.passes().empty());
    const auto& picture = layer.picture();
    EXPECT_EQ(picture.format, content::pixel_format::rgba8);
    EXPECT_EQ(picture.pixels, std::vector<std::uint8_t>(3 * 2 * 4, 0));
    layer.start(-4, 2);
    EXPECT_EQ(layer.width(), 0);
}

TEST(mesh_layer, its_passes_are_drawn_in_order_and_each_once) {
    mesh_layer layer;
    layer.start(4, 1);
    int first = 0, second = 0;
    layer.add(dots({{0, 0}, {1, 0}}, {1, 2, 3, 255}, &first));
    layer.add(dots({{1, 0}}, {7, 8, 9, 255}, &second));
    EXPECT_EQ(layer.passes().size(), 2u);
    const auto& once = layer.picture();
    EXPECT_EQ(std::vector<std::uint8_t>(once.pixels.begin(), once.pixels.begin() + 8),
              (std::vector<std::uint8_t>{1, 2, 3, 255, 7, 8, 9, 255}));
    (void)layer.picture();
    EXPECT_EQ(first, 1);
    EXPECT_EQ(second, 1);
    EXPECT_TRUE(layer.passes().empty());
}

TEST(mesh_layer, painting_into_a_copy_leaves_the_layer_and_its_passes_as_they_are) {
    mesh_layer layer;
    layer.start(2, 2);
    layer.add(dots({{1, 1}}, {5, 6, 7, 255}));
    content::image copy;
    layer.paint_into(copy);
    EXPECT_EQ(copy.pixels[12], 5);
    EXPECT_EQ(layer.passes().size(), 1u);
    EXPECT_EQ(layer.pixels()[12], 0);
    EXPECT_EQ(layer.picture().pixels, copy.pixels);
}

TEST(mesh_layer, the_places_of_the_samples_are_spread_about_the_pixels_middle) {
    EXPECT_EQ(sample_place(0, 1), (std::array<double, 2>{0, 0}));
    EXPECT_EQ(sample_place(0, 0), (std::array<double, 2>{0, 0}));
    for (const int samples : {4, 8, 64}) {
        SCOPED_TRACE(samples);
        std::set<double> across, down;
        double x = 0, y = 0;
        for (int s = 0; s < samples; ++s) {
            const auto at = sample_place(s, samples);
            EXPECT_LT(std::abs(at[0]), 0.5);
            EXPECT_LT(std::abs(at[1]), 0.5);
            across.insert(at[0]), down.insert(at[1]);
            x += at[0], y += at[1];
        }
        // (No two in a row or a column, and what they show is not moved.)
        EXPECT_EQ(across.size(), static_cast<std::size_t>(samples));
        EXPECT_EQ(down.size(), static_cast<std::size_t>(samples));
        EXPECT_NEAR(x / samples, 0, 1e-9);
        EXPECT_NEAR(y / samples, 0, 1e-9);
    }
}

TEST(mesh_layer, of_several_samples_its_picture_is_their_mean_and_its_alpha_the_share_that_drew) {
    mesh_layer layer;
    layer.start(4, 1, 4);
    EXPECT_EQ(layer.samples(), 4);
    const auto in = [&](int sample, std::vector<std::array<int, 2>> at,
                        std::array<std::uint8_t, 4> colour) {
        auto p = dots(std::move(at), colour);
        p.sample = sample;
        layer.add(std::move(p));
    };
    in(0, {{0, 0}, {1, 0}}, {100, 0, 10, 255});
    in(1, {{0, 0}}, {101, 0, 20, 255});
    in(2, {{0, 0}, {2, 0}}, {101, 0, 30, 255});
    in(3, {{0, 0}, {2, 0}}, {101, 0, 41, 255});
    in(-1, {{3, 0}}, {9, 8, 7, 255}); // (of no one sample: in each of them)
    const std::vector<std::uint8_t> expected{
        101, 0, 25, 255, // (403 / 4 and 101 / 4, to the nearest)
        100, 0, 10, 64,  // the colour of the one that drew, not darkened by those that did not
        101, 0, 36, 128, 9, 8, 7, 255};
    content::image copy;
    layer.paint_into(copy);
    EXPECT_EQ(copy.pixels, expected);
    EXPECT_EQ(layer.passes().size(), 5u) << "the layer is left as it is";
    EXPECT_EQ(layer.picture().pixels, expected);
    EXPECT_TRUE(layer.passes().empty());
    // Started again as usual, it is a layer of one.
    layer.start(4, 1);
    EXPECT_EQ(layer.samples(), 1);
    layer.add(dots({{1, 0}}, {1, 2, 3, 255}));
    EXPECT_EQ(layer.picture().pixels,
              (std::vector<std::uint8_t>{0, 0, 0, 0, 1, 2, 3, 255, 0, 0, 0, 0, 0, 0, 0, 0}));
}

TEST(mesh_layer, of_several_samples_is_drawn_whole_by_a_gpu_that_can_and_else_by_its_passes) {
    for (const bool can : {true, false})
        for (const bool on_gpu : {true, false}) {
            mesh_layer layer;
            layer.start(1, 1, 4);
            int passes = 0, asked = 0;
            for (int s = 0; s < 4; ++s) {
                auto p = dots({{0, 0}}, {5, 6, 7, 255}, &passes);
                p.sample = s;
                p.on_gpu = on_gpu;
                layer.add(std::move(p));
            }
            layer.draw_whole_with([&](const mesh_layer&, std::uint8_t* rgba) {
                ++asked;
                if (can)
                    rgba[0] = 50, rgba[3] = 255;
                return can;
            });
            const bool whole = can && on_gpu;
            EXPECT_EQ(layer.picture().pixels, (whole ? std::vector<std::uint8_t>{50, 0, 0, 255}
                                                     : std::vector<std::uint8_t>{5, 6, 7, 255}));
            EXPECT_EQ(asked, on_gpu ? 1 : 0) << "only a layer all of whose passes a GPU may draw";
            EXPECT_EQ(passes, whole ? 0 : 4);
        }
}

TEST(frame, an_executor_draws_the_layers_passes_once_counting_a_layer_drawn_on_the_processor) {
    two_plane_renderer r(1, space_of(4, 2));
    r.set_layers_kept(true);
    mesh_layer layer;
    layer.start(4, 2);
    int drawn = 0;
    layer.add(dots({{1, 1}}, {5, 6, 7, 255}, &drawn));
    r.place_layer({}, 0, 0, 4, 2, layer);
    const auto f = r.describe_frame();
    ASSERT_NE(f.meshes, nullptr);
    const auto expected = executed(r); // (the software executor draws the passes on a copy)
    const int before = drawn;
    core::stages_begin();
    draw_layer_passes(f);
    draw_layer_passes(f); // (drawn already: nothing more, and not counted again)
    const auto stages = core::stages_end();
    EXPECT_EQ(drawn, before + 1);
    EXPECT_EQ(stages.cpu_layers, 1u);
    EXPECT_TRUE(f.meshes->passes().empty());
    EXPECT_EQ(f.meshes->picture().pixels[(1 * 4 + 1) * 4], 5);
    // The frame comes out as before, and so does the renderer's own picture.
    EXPECT_EQ(executed(r).pixels, expected.pixels);
    EXPECT_EQ(r.screen_image().pixels, expected.pixels);
    // A frame without a layer: nothing.
    draw_layer_passes(r.describe_frame());
}

TEST(frame, a_renderer_without_planes_tells_its_picture_and_draws_a_layer_at_once) {
    indexed_renderer r;
    r.clear(0, 3);
    mesh_layer layer;
    layer.start(320, 200);
    layer.add(dots({{5, 5}}, {200, 100, 50, 255}));
    r.place_layer({}, 0, 0, 320, 200, layer);
    EXPECT_TRUE(layer.passes().empty()); // (drawn at once)
    const auto f = r.describe_frame();
    ASSERT_NE(f.picture, nullptr);
    EXPECT_EQ(f.meshes, nullptr);
    content::image out;
    execute_software(f, out);
    EXPECT_EQ(out.pixels, r.screen_image().pixels);
}

TEST(frame, without_a_layer_the_frame_is_the_screens_planes) {
    two_plane_renderer r(2, space_of(8, 4));
    r.set_layers_kept(true);
    r.set_palette(0, ramp());
    r.fill_rect({}, {9}, {1, 1, 2, 2});
    const auto f = r.describe_frame();
    EXPECT_EQ(f.picture, nullptr);
    EXPECT_EQ(f.meshes, nullptr);
    EXPECT_EQ(f.width, 16);
    EXPECT_EQ(f.height, 8);
    EXPECT_EQ(f.under.index.size(), 16u * 8u);
    EXPECT_TRUE(f.covers.empty());
    EXPECT_EQ(executed(r).pixels, r.screen_image().pixels);
}

TEST(frame, a_layer_of_the_screens_pixels_is_kept_and_what_is_drawn_after_is_noted_over_it) {
    two_plane_renderer r(2, space_of(8, 4));
    r.set_layers_kept(true);
    r.set_palette(0, ramp());
    r.clear(0, 4);
    mesh_layer layer;
    layer.start(16, 8);
    int drawn = 0;
    layer.add(dots({{2, 2}}, {10, 20, 30, 255}, &drawn));
    r.place_layer({}, 0, 0, 8, 4, layer);
    // (The renderer keeps the layer and gives back the one it had: none.)
    EXPECT_EQ(layer.width(), 0);
    EXPECT_EQ(drawn, 0);
    r.plot({}, {7}, 3, 1); // pixels (6..7, 2..3): their index
    const std::array<std::uint8_t, 4> half{100, 100, 100, 128};
    const auto soft = rgba_picture(1, 1, half);
    r.draw_sprite_scaled({}, 0, 0, 1, 1, rgba_picture(2, 2, half)); // waits on what is under
    r.draw_sprite({}, 1, 0, soft);                                  // (2..3, 0..1) wait too
    r.plot({}, {8}, 1, 0);                                          // then their index
    r.draw_sprite({}, 3, 1, soft); // over an index: blended at once
    const auto f = r.describe_frame();
    ASSERT_NE(f.meshes, nullptr);
    EXPECT_EQ(f.meshes->passes().size(), 1u);
    EXPECT_EQ(f.meshes_at.w, 16);
    EXPECT_EQ(f.meshes_at.h, 8);
    const auto held = [&](int x, int y) { return f.covers[static_cast<std::size_t>(y * 16 + x)]; };
    EXPECT_EQ(held(0, 0), cover::blends);
    EXPECT_EQ(held(2, 0), cover::blends_then_index);
    EXPECT_EQ(held(6, 2), cover::whole);
    EXPECT_EQ(held(4, 4), cover::none);
    EXPECT_EQ(f.blends.size(), 8u);
    EXPECT_EQ(f.over_top, 0);
    EXPECT_EQ(f.over_bottom, 4);
    EXPECT_EQ(f.under.index[0], 4);

    two_plane_renderer at_once(2, space_of(8, 4));
    at_once.set_layers_kept(false);
    at_once.set_palette(0, ramp());
    at_once.clear(0, 4);
    mesh_layer same;
    same.start(16, 8);
    same.add(dots({{2, 2}}, {10, 20, 30, 255}));
    at_once.place_layer({}, 0, 0, 8, 4, same);
    at_once.plot({}, {7}, 3, 1);
    at_once.draw_sprite_scaled({}, 0, 0, 1, 1, rgba_picture(2, 2, half));
    at_once.draw_sprite({}, 1, 0, soft);
    at_once.plot({}, {8}, 1, 0);
    at_once.draw_sprite({}, 3, 1, soft);
    EXPECT_EQ(at_once.describe_frame().meshes, nullptr);
    const auto& expected = at_once.screen_image();
    EXPECT_EQ(executed(r).pixels, expected.pixels);
    EXPECT_EQ(drawn, 1); // (on the executor's copy)
    EXPECT_EQ(r.screen_image().pixels, expected.pixels);
    EXPECT_EQ(drawn, 2);
    EXPECT_EQ(r.describe_frame().meshes, nullptr); // (made whole)
    EXPECT_EQ(r.planes().index, at_once.planes().index);
    EXPECT_EQ(r.planes().indexed, at_once.planes().indexed);
    EXPECT_EQ(r.planes().rgba, at_once.planes().rgba);
}

TEST(frame, a_layer_not_of_the_screens_pixels_or_with_keeping_off_is_drawn_at_once) {
    two_plane_renderer r(2, space_of(8, 4));
    r.set_layers_kept(true);
    mesh_layer layer;
    layer.start(8, 4); // (a pixel to a unit: stretched)
    layer.add(dots({{1, 1}}, {1, 1, 1, 255}));
    r.place_layer({}, 0, 0, 8, 4, layer);
    EXPECT_EQ(r.describe_frame().meshes, nullptr);
    r.set_layers_kept(false);
    mesh_layer fine;
    fine.start(16, 8);
    r.place_layer({}, 0, 0, 8, 4, fine);
    EXPECT_EQ(r.describe_frame().meshes, nullptr);
    EXPECT_FALSE(r.layers_kept());
}

TEST(frame, reading_the_screen_or_drawing_what_needs_what_is_under_makes_the_frame_whole) {
    const auto kept_with = [](auto&& then) {
        two_plane_renderer r(1, space_of(6, 6));
        r.set_layers_kept(true);
        r.set_palette(0, ramp());
        r.clear(0, 5);
        mesh_layer layer;
        layer.start(6, 6);
        layer.add(dots({{1, 1}}, {1, 2, 3, 255}));
        r.place_layer({}, 0, 0, 6, 6, layer);
        then(r);
        return r.describe_frame().meshes != nullptr;
    };
    EXPECT_FALSE(kept_with([](two_plane_renderer& r) { (void)r.get_pixel(0, 1, 1); }));
    EXPECT_FALSE(kept_with([](two_plane_renderer& r) { (void)r.snapshot(); }));
    EXPECT_FALSE(kept_with([](two_plane_renderer& r) { (void)r.planes(); }));
    EXPECT_FALSE(
        kept_with([](two_plane_renderer& r) { r.plot({}, {3, color_op::bit_xor}, 2, 2); }));
    EXPECT_FALSE(kept_with([](two_plane_renderer& r) { r.copy_rect({}, 0, 0, 2, 2, {}, 3, 3); }));
    // (A colour replaced where what is under shows it, and no pixel of the over planes holds it.)
    EXPECT_FALSE(kept_with([](two_plane_renderer& r) { r.replace_color({}, {0, 0, 2, 2}, 5, 6); }));
    EXPECT_FALSE(kept_with([](two_plane_renderer& r) {
        r.draw_sprite({}, 0, 0, rgba_picture(1, 1, {1, 1, 1, 9}));
        r.set_palette(3, ramp());
    }));
    // What needs nothing of what is under keeps it.
    EXPECT_TRUE(kept_with([](two_plane_renderer& r) { r.replace_color({}, {0, 0, 2, 2}, 7, 6); }));
    EXPECT_TRUE(kept_with([](two_plane_renderer& r) {
        r.fill_rect({}, {9}, {0, 0, 6, 6});
        r.replace_color({}, {0, 0, 2, 2}, 5, 6);
    }));
    EXPECT_TRUE(kept_with([](two_plane_renderer& r) { r.set_palette(3, ramp()); }));
    EXPECT_TRUE(kept_with([](two_plane_renderer& r) {
        const auto other = r.create_page();
        r.copy_rect({other}, 0, 0, 2, 2, {}, 3, 3);
    }));
}

TEST(frame, clearing_the_screen_drops_the_kept_layer_unpainted) {
    two_plane_renderer r(1, space_of(4, 4));
    r.set_layers_kept(true);
    mesh_layer layer;
    layer.start(4, 4);
    int drawn = 0;
    layer.add(dots({{1, 1}}, {1, 2, 3, 255}, &drawn));
    r.place_layer({}, 0, 0, 4, 4, layer);
    r.clear(0, 2);
    EXPECT_EQ(r.describe_frame().meshes, nullptr);
    EXPECT_EQ(drawn, 0);
    EXPECT_EQ(r.get_pixel(0, 1, 1), 2);
}

/// Draws the same random things on a renderer that keeps its layers and on one that draws them at
/// once, a layer put in now and then, the world's brushes and effects offered to be kept, and
/// compares the pictures (the executor's of the frame, and
/// the renderer's own every so often) and the planes.
TEST(frame, random_drawing_over_kept_layers_comes_out_as_drawn_at_once) {
    // (With words and shapes in entries alone, and with a third of them in colours of their own.)
    for (const auto& [per_unit, own] :
         {std::pair{1, false}, {2, false}, {3, false}, {1, true}, {2, true}, {3, true}}) {
        SCOPED_TRACE(std::to_string(per_unit) + (own ? ", own colours" : ", entries"));
        const int w = 12, h = 9;
        two_plane_renderer kept(per_unit, space_of(w, h)), at_once(per_unit, space_of(w, h));
        kept.set_layers_kept(true);
        at_once.set_layers_kept(false);
        std::mt19937 random(static_cast<std::uint32_t>(per_unit * 7919));
        const auto pick = [&](int below) {
            return static_cast<int>(random() % static_cast<std::uint32_t>(below));
        };
        const auto colour = [&]() -> std::array<std::uint8_t, 4> {
            const int a = pick(4);
            return {static_cast<std::uint8_t>(pick(256)), static_cast<std::uint8_t>(pick(256)),
                    static_cast<std::uint8_t>(pick(256)),
                    static_cast<std::uint8_t>(a == 0   ? 0
                                              : a == 1 ? 255
                                                       : 1 + pick(254))};
        };
        for (auto* r : {&kept, &at_once})
            r->set_palette(0, ramp());
        const auto other = kept.create_page();
        (void)at_once.create_page();
        for (auto* r : {&kept, &at_once})
            r->fill_rect({other}, {33}, {0, 0, w, h});
        const int pw = w * per_unit, ph = h * per_unit;
        int compared = 0, layers = 0, worlds = 0, effects = 0, shifts = 0;
        for (int step = 0; step < 1500; ++step) {
            const int what = pick(17);
            const rect area{pick(w) - 1, pick(h) - 1, 1 + pick(5), 1 + pick(4)};
            const auto c = static_cast<color_index>(pick(256));
            // (Everything random is taken before drawing, so that both are given the same.)
            const auto shade = colour();
            const int now = pick(8), then = pick(8), seldom = pick(30);
            const ink drawn =
                own && shade[1] % 3 == 0 ? ink(content::rgb{shade[0], c, shade[2]}) : ink(c);
            if (what == 0) {
                // A layer of a few pixels, opaque and not.
                std::vector<std::array<int, 2>> at;
                for (int n = 0; n < 12; ++n)
                    at.push_back({pick(pw), pick(ph)});
                const auto lay = [&](two_plane_renderer& r) {
                    mesh_layer layer;
                    layer.start(pw, ph);
                    layer.add(dots(at, shade));
                    layer.add(dots({at[0], at[1]}, {9, 8, 7, 200}));
                    r.place_layer({}, 0, 0, w, h, layer);
                };
                lay(kept);
                lay(at_once);
                ++layers;
            }
            if (what == 13) {
                // The world's brushes over a window: some of its units open, some with a colour.
                world_brushes w;
                w.units = area;
                for (int n = 0; n < area.w * area.h; ++n) {
                    w.open.push_back(pick(3) != 0 ? 1 : 0);
                    w.colours.push_back(pick(3) == 0 ? 0 : static_cast<std::uint8_t>(pick(256)));
                }
                auto copy = w;
                at_once.keep_world(copy);
                kept.keep_world(w);
                worlds += kept.describe_frame().world ? 1 : 0;
            }
            if (what == 16 && seldom < 15) {
                // The screen shaken: where it is kept, against the copy to a page and back.
                const int dx = pick(7) - 3, dy = then % 4 == 0 ? 0 : pick(7) - 3;
                kept.shift_screen(w, h, dx, dy);
                at_once.renderer::shift_screen(w, h, dx, dy);
                ++shifts;
            }
            // An effect's dot or line, kept where it may be (right after a layer, most often).
            const auto effect = [&](int x1, int y1, bool line, int shift) {
                view v;
                v.origin_x = area.x, v.origin_y = area.y;
                v.max_x = area.w, v.max_y = area.h;
                v.clip_lines = true;
                if (kept.keep_effect(v, {drawn}, 1, 1, x1, y1, line, shift, 0))
                    ++effects;
                else if (line)
                    kept.line(v, {drawn}, 1, 1, x1, y1);
                else
                    kept.plot(v, {drawn}, 1, 1);
                if (line)
                    at_once.line(v, {drawn}, 1, 1, x1, y1);
                else
                    at_once.plot(v, {drawn}, 1, 1);
            };
            if (what == 14 || (what == 0 && now < 4)) {
                const int x1 = pick(w) - area.x, y1 = pick(h) - area.y, shift = pick(256) - 128;
                effect(x1, y1, then % 2 == 0, shift);
                effect(x1 + 1, y1, then % 3 == 0, shift);
            }
            for (auto* r : {&kept, &at_once}) {
                switch (what) {
                case 1:
                    r->fill_rect({}, {drawn}, area);
                    break;
                case 2:
                    r->plot({}, {drawn}, area.x, area.y);
                    break;
                case 3:
                    r->line({}, {drawn}, area.x, area.y, area.x + area.w, area.y + area.h);
                    break;
                case 4: {
                    content::image sprite;
                    sprite.width = area.w, sprite.height = area.h;
                    for (int n = 0; n < area.w * area.h; ++n)
                        sprite.pixels.push_back(static_cast<std::uint8_t>((c + n) % 3 ? c + n : 0));
                    r->draw_sprite({}, area.x, area.y, sprite);
                    break;
                }
                case 5:
                case 6:
                    r->draw_sprite({}, area.x, area.y, rgba_picture(area.w, area.h, shade));
                    break;
                case 7:
                    // (A picture of the page's pixels, laid one to one.)
                    r->draw_sprite_scaled(
                        {}, area.x, area.y, area.w, area.h,
                        rgba_picture(area.w * per_unit, area.h * per_unit, shade));
                    break;
                case 8:
                    if (now < 4)
                        r->replace_color({}, area, drawn, static_cast<color_index>(c + 1));
                    else
                        r->replace_color({}, area, static_cast<color_index>(c + 1), drawn);
                    break;
                case 9:
                    r->copy_rect({other}, area.x, area.y, area.w, area.h, {}, area.y, area.x);
                    break;
                case 10:
                    if (now == 0)
                        r->copy_rect({}, area.x, area.y, area.w, area.h, {}, area.y, area.x);
                    else if (then == 0)
                        r->plot({}, {c, color_op::bit_xor}, area.x, area.y);
                    break;
                case 11:
                    if (now == 0) {
                        const content::rgb shade{c, 3, 4};
                        r->set_palette(c, std::span<const content::rgb>(&shade, 1));
                    }
                    break;
                case 12:
                    if (seldom == 0)
                        r->clear(0, drawn);
                    break;
                default:
                    break;
                }
            }
            if (step % 7 == 6) {
                ++compared;
                const auto& expected = at_once.screen_image();
                ASSERT_EQ(executed(kept).pixels, expected.pixels) << "step " << step;
                if (step % 14 == 13) {
                    ASSERT_EQ(kept.screen_image().pixels, expected.pixels) << "step " << step;
                    ASSERT_EQ(kept.planes().index, at_once.planes().index) << "step " << step;
                    ASSERT_EQ(kept.planes().indexed, at_once.planes().indexed);
                    // (A pixel that shows its index leaves its colour unread.)
                    const auto mine = kept.planes(), theirs = at_once.planes();
                    for (std::size_t i = 0; i < mine.indexed.size(); ++i) {
                        if (mine.indexed[i])
                            continue;
                        ASSERT_TRUE(std::equal(mine.rgba.begin() + static_cast<long>(i * 4),
                                               mine.rgba.begin() + static_cast<long>(i * 4 + 4),
                                               theirs.rgba.begin() + static_cast<long>(i * 4)))
                            << "step " << step << ", pixel " << i;
                    }
                }
            }
        }
        EXPECT_GT(compared, 100);
        EXPECT_GT(layers, 50);
        // (A world is kept only over units nothing in a colour of its own was drawn on since the
        // screen was cleared.)
        EXPECT_GT(worlds, own ? 10 : 20);
        EXPECT_GT(effects, 5);
        EXPECT_GT(shifts, 30);
    }
}
