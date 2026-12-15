// The GPU executor of a frame told in its layers: its picture against the software executor's
// (byte for byte on every pixel but those the GPU's blending lays a waiting colour on, which are
// within 2 a channel), what it sends the device from one frame to the next (only the rows that
// changed, the palettes only when they change), the picture shown letterboxed and scaled on a
// target as SDL's renderer shows it, the overlay, the pointer's mapping, and the window made the
// GPU's own: its swapchain's format, resizing, full screen, and a lost device leaving the frames to
// software. Without a device the tests are skipped with a message, unless STARSPEED_REQUIRE_GPU=1.
#include "content/convert.h"
#include "core/frame_stages.h"
#include "gpu_frame_check.h"
#include "platform/letterbox.h"
#include "platform/overlay_text.h"
#include "platform/sdl_platform.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "unit/mesh_scenes.h"

#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <gtest/gtest.h>
#include <random>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::render;
using platform::frame_plane;

namespace {

core::layout_space space_of(int w, int h) {
    core::layout_space s;
    s.width = w;
    s.height = h;
    return s;
}

std::vector<content::rgb> ramp(int shift = 0) {
    std::vector<content::rgb> colours;
    for (int n = 0; n < 256; ++n)
        colours.push_back({static_cast<std::uint8_t>(n + shift), static_cast<std::uint8_t>(255 - n),
                           static_cast<std::uint8_t>(n / 2 + shift * 3)});
    return colours;
}

content::image rgba_picture(int w, int h, std::array<std::uint8_t, 4> colour) {
    content::image i;
    i.width = w, i.height = h;
    i.format = content::pixel_format::rgba8;
    for (int n = 0; n < w * h; ++n)
        i.pixels.insert(i.pixels.end(), colour.begin(), colour.end());
    return i;
}

/// A pass that writes `colour` at the pixels `at` (x, y) of the layer.
mesh_layer::pass dots(std::vector<std::array<int, 2>> at, std::array<std::uint8_t, 4> colour) {
    return {{0, 0, 0, 0},
            {},
            [at = std::move(at), colour](const mesh_layer::pass&, std::uint8_t* rgba, int width,
                                         int height, std::vector<float>&) {
                for (const auto& [x, y] : at)
                    if (x >= 0 && y >= 0 && x < width && y < height)
                        for (std::size_t c = 0; c < 4; ++c)
                            rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                  static_cast<std::size_t>(x)) *
                                     4 +
                                 c] = colour[c];
            }};
}

content::image software(const frame& f) {
    content::image out;
    execute_software(f, out);
    return out;
}

class gpu_frame : public ::testing::Test {
protected:
    void SetUp() override {
        std::string why;
        g = test::gpu_frames::open(why);
        if (!g) {
            if (test::gpu_required())
                FAIL() << "STARSPEED_REQUIRE_GPU=1 and no GPU: " << why;
            GTEST_SKIP() << "no GPU (" << why << "); set STARSPEED_REQUIRE_GPU=1 to fail instead";
        }
    }

    /// The executor's picture of what `r` tells, against the software executor's: byte for byte
    /// but on the pixels the GPU blended a colour on, those within 2 a channel.
    void expect_same(two_plane_renderer& r, const std::string& where) {
        const auto f = r.describe_frame();
        const auto truth = software(f);
        const auto made = g->make(f);
        ASSERT_FALSE(made.pixels.empty()) << where << ": " << g->error;
        const auto d = test::compare_frame_pictures(made, truth, g->executor().sent().blended_at);
        ASSERT_TRUE(d.same_size) << where;
        EXPECT_TRUE(d.ok()) << where << ": " << d.told();
        EXPECT_EQ(d.blended > 0, g->executor().sent().blends > 0) << where;
        worst = std::max(worst, d.worst_blended);
    }

    std::unique_ptr<test::gpu_frames> g;
    int worst = 0;
};

} // namespace

TEST_F(gpu_frame, the_planes_marks_and_palette_come_out_as_the_software_executor_makes_them) {
    for (const int k : {1, 2, 3}) {
        SCOPED_TRACE(k);
        two_plane_renderer r(k, space_of(37, 23));
        r.set_palette(0, ramp());
        r.clear(0, 5);
        r.fill_rect({}, {200}, {3, 2, 10, 6});
        r.draw_sprite({}, 8, 4, rgba_picture(9, 5, {10, 200, 30, 255}));
        r.draw_sprite({}, 12, 9, rgba_picture(9, 5, {250, 20, 130, 128})); // blended at once
        r.line({}, {77}, 0, 22, 36, 0);
        expect_same(r, "planes");
    }
}

TEST_F(gpu_frame, a_whole_picture_of_colours_or_of_indices_comes_out_as_it_is) {
    indexed_renderer r;
    r.begin_frame(space_of(320, 200));
    r.set_palette(0, ramp(7));
    r.clear(0, 9);
    r.fill_rect({}, {130}, {10, 10, 100, 50});
    const auto f = r.describe_frame();
    ASSERT_NE(f.picture, nullptr);
    const auto made = g->make(f);
    ASSERT_FALSE(made.pixels.empty()) << g->error;
    // (The software executor gives the picture of indices as it is: in its palette's colours.)
    const auto truth = content::to_rgba(software(f), &f.palette);
    ASSERT_TRUE(truth) << truth.error().message;
    const auto d = test::compare_frame_pictures(made, *truth, {});
    EXPECT_TRUE(d.ok()) << d.told();
    // An RGBA picture alone.
    frame whole;
    auto picture = rgba_picture(33, 17, {1, 2, 3, 255});
    for (std::size_t i = 0; i < picture.pixels.size(); i += 4)
        picture.pixels[i] = static_cast<std::uint8_t>(i / 4);
    whole.picture = &picture;
    whole.width = picture.width;
    whole.height = picture.height;
    const auto made_rgba = g->make(whole);
    ASSERT_FALSE(made_rgba.pixels.empty()) << g->error;
    EXPECT_TRUE(test::compare_frame_pictures(made_rgba, software(whole), {}).ok());
}

TEST_F(gpu_frame, the_layer_and_what_is_drawn_over_it_come_out_in_the_frames_order) {
    // Meshes over index and colour pixels (opaque and partly clear, in the palette they were put in
    // under), then over them an index, a colour, colours waiting on what is under them, and an
    // index after those; the palette changed in between.
    for (const int k : {1, 2}) {
        SCOPED_TRACE(k);
        const int w = 40, h = 25;
        two_plane_renderer r(k, space_of(w, h));
        r.set_layers_kept(true);
        r.set_palette(0, ramp());
        r.clear(0, 3);
        r.fill_rect({}, {90}, {0, 0, 20, 25});
        r.draw_sprite({}, 20, 0, rgba_picture(20, 25, {40, 50, 60, 255}));
        mesh_layer layer;
        layer.start(w * k, h * k);
        std::vector<std::array<int, 2>> solid, soft;
        for (int y = 0; y < h * k; y += 2)
            for (int x = 0; x < w * k; x += 3) {
                solid.push_back({x, y});
                soft.push_back({x + 1, y + 1});
            }
        layer.add(dots(solid, {255, 0, 0, 255}));
        layer.add(dots(soft, {0, 0, 255, 100}));
        r.place_layer({}, 0, 0, w, h, layer);
        const auto at_place = r.describe_frame();
        ASSERT_NE(at_place.meshes, nullptr);
        // (The palette changed after the layer was put in: its partly clear pixels are blended in
        // the one before, the rest shown in the new one.)
        const content::rgb changed{1, 2, 250};
        r.set_palette(90, std::span<const content::rgb>(&changed, 1));
        r.fill_rect({}, {44}, {2, 2, 5, 5});
        r.draw_sprite({}, 10, 10, rgba_picture(6, 4, {200, 200, 0, 255}));
        r.draw_sprite({}, 15, 15, rgba_picture(10, 6, {0, 255, 255, 77}));  // waiting colours
        r.draw_sprite({}, 16, 16, rgba_picture(10, 6, {255, 0, 255, 140})); // more, over them
        r.fill_rect({}, {12}, {18, 18, 2, 2});                                // an index after
        const auto f = r.describe_frame();
        ASSERT_NE(f.meshes, nullptr);
        ASSERT_FALSE(f.blends.empty());
        ASSERT_LT(f.over_top, f.over_bottom);
        expect_same(r, "layered");
        EXPECT_GT(g->executor().sent().blends, 0u);
    }
    EXPECT_LE(worst, 2);
}

TEST_F(gpu_frame, random_drawing_over_kept_layers_comes_out_as_the_software_executor_makes_it) {
    // As the frame description's own random test draws, a picture every 7 steps on one executor:
    // so the rows it keeps from the frame before are taken to it too.
    int compared = 0, with_blends = 0;
    for (const int k : {1, 2, 3}) {
        SCOPED_TRACE(k);
        const int w = 30, h = 20;
        two_plane_renderer r(k, space_of(w, h));
        r.set_layers_kept(true);
        std::mt19937 random(static_cast<std::uint32_t>(k * 104729));
        const auto pick = [&](int below) {
            return static_cast<int>(random() % static_cast<std::uint32_t>(below));
        };
        const auto colour = [&]() -> std::array<std::uint8_t, 4> {
            const int a = pick(4);
            return {static_cast<std::uint8_t>(pick(256)), static_cast<std::uint8_t>(pick(256)),
                    static_cast<std::uint8_t>(pick(256)),
                    static_cast<std::uint8_t>(a == 0 ? 0 : a == 1 ? 255 : 1 + pick(254))};
        };
        r.set_palette(0, ramp());
        const int pw = w * k, ph = h * k;
        for (int step = 0; step < 700; ++step) {
            const int what = pick(12);
            const rect area{pick(w) - 1, pick(h) - 1, 1 + pick(8), 1 + pick(6)};
            const auto c = static_cast<color_index>(pick(256));
            const auto shade = colour();
            switch (what) {
            case 0: {
                std::vector<std::array<int, 2>> at;
                for (int n = 0; n < 40; ++n)
                    at.push_back({pick(pw), pick(ph)});
                mesh_layer layer;
                layer.start(pw, ph);
                layer.add(dots(at, shade));
                layer.add(dots({at[0], at[1], at[2]}, {9, 8, 7, 200}));
                r.place_layer({}, 0, 0, w, h, layer);
                break;
            }
            case 1:
                r.fill_rect({}, {c}, area);
                break;
            case 2:
                r.line({}, {c}, area.x, area.y, area.x + area.w, area.y + area.h);
                break;
            case 3: {
                content::image sprite;
                sprite.width = area.w, sprite.height = area.h;
                for (int n = 0; n < area.w * area.h; ++n)
                    sprite.pixels.push_back(static_cast<std::uint8_t>((c + n) % 3 ? c + n : 0));
                r.draw_sprite({}, area.x, area.y, sprite);
                break;
            }
            case 4:
            case 5:
                r.draw_sprite({}, area.x, area.y, rgba_picture(area.w, area.h, shade));
                break;
            case 6:
                r.draw_sprite_scaled({}, area.x, area.y, area.w, area.h,
                                     rgba_picture(area.w * k, area.h * k, shade));
                break;
            case 7:
                r.replace_color({}, area, c, static_cast<color_index>(c + 1));
                break;
            case 8:
                if (pick(6) == 0) {
                    const content::rgb one{c, 3, 4};
                    r.set_palette(c, std::span<const content::rgb>(&one, 1));
                }
                break;
            case 9:
                if (pick(40) == 0)
                    r.clear(0, c);
                break;
            default:
                break;
            }
            if (step % 7 == 6) {
                ++compared;
                expect_same(r, "step " + std::to_string(step));
                if (g->executor().sent().blends > 0)
                    ++with_blends;
                if (HasFailure())
                    return;
            }
        }
    }
    EXPECT_GT(compared, 250);
    EXPECT_GT(with_blends, 10);
    std::printf("random frames: %d compared, %d with colours laid on by the GPU, worst channel "
                "difference %d\n",
                compared, with_blends, worst);
}

TEST_F(gpu_frame, only_the_rows_that_changed_are_sent_and_the_palettes_only_when_they_change) {
    const int w = 64, h = 40;
    two_plane_renderer r(1, space_of(w, h));
    r.set_palette(0, ramp());
    r.clear(0, 1);
    r.fill_rect({}, {9}, {4, 4, 20, 10});
    expect_same(r, "first");
    auto sent = g->executor().sent();
    EXPECT_EQ(sent.rows_of(frame_plane::under_index), h);
    EXPECT_EQ(sent.rows_of(frame_plane::under_marks), h);
    EXPECT_EQ(sent.rows_of(frame_plane::under_colour), h);
    EXPECT_TRUE(sent.palettes);
    // The same again: nothing.
    expect_same(r, "unchanged");
    sent = g->executor().sent();
    EXPECT_EQ(sent.bytes, 0u);
    EXPECT_FALSE(sent.palettes);
    // A small change (a cursor's blink): its rows of the index plane alone.
    r.fill_rect({}, {200}, {30, 21, 2, 3});
    expect_same(r, "blink");
    sent = g->executor().sent();
    EXPECT_EQ(sent.rows_of(frame_plane::under_index), 3);
    EXPECT_EQ(sent.rows_of(frame_plane::under_marks), 0);
    EXPECT_EQ(sent.rows_of(frame_plane::under_colour), 0);
    EXPECT_EQ(sent.bytes, 3u * w);
    // The palette alone (a fade, a cycle): no rows, the palettes.
    r.set_palette(0, ramp(40));
    expect_same(r, "palette");
    sent = g->executor().sent();
    EXPECT_EQ(sent.rows_of(frame_plane::under_index), 0);
    EXPECT_TRUE(sent.palettes);
    EXPECT_EQ(sent.bytes, 256u * 2u * 4u);
    // After the textures are taken to hold nothing known, all of it again.
    g->executor().forget();
    expect_same(r, "forgotten");
    EXPECT_EQ(g->executor().sent().rows_of(frame_plane::under_index), h);
    // A frame of another size: all of it, in new textures.
    two_plane_renderer other(2, space_of(w, h));
    other.set_palette(0, ramp());
    other.clear(0, 7);
    expect_same(other, "resized");
    EXPECT_EQ(g->executor().sent().rows_of(frame_plane::under_index), 2 * h);
    EXPECT_EQ(g->executor().width(), 2 * w);
}

TEST_F(gpu_frame, a_palette_fade_and_a_cycle_come_out_step_by_step) {
    const int w = 48, h = 30;
    two_plane_renderer r(2, space_of(w, h));
    r.set_palette(0, ramp());
    r.clear(0, 0);
    for (int n = 0; n < 16; ++n)
        r.fill_rect({}, {static_cast<color_index>(n * 16)}, {n * 3, 0, 3, h});
    r.draw_sprite({}, 5, 5, rgba_picture(10, 10, {100, 150, 200, 255})); // (does not fade)
    auto colours = ramp();
    for (int step = 0; step <= 8; ++step) {
        // A fade to black, halfway at step 4.
        std::vector<content::rgb> faded;
        for (const auto& c : colours)
            faded.push_back({static_cast<std::uint8_t>(c.r * (8 - step) / 8),
                             static_cast<std::uint8_t>(c.g * (8 - step) / 8),
                             static_cast<std::uint8_t>(c.b * (8 - step) / 8)});
        r.set_palette(0, faded);
        expect_same(r, "fade " + std::to_string(step));
        EXPECT_EQ(g->executor().sent().rows_of(frame_plane::under_index), step == 0 ? 2 * h : 0);
    }
    for (int step = 0; step < 6; ++step) {
        // Entries 16 to 31 turned by one.
        std::rotate(colours.begin() + 16, colours.begin() + 17, colours.begin() + 32);
        r.set_palette(0, colours);
        expect_same(r, "cycle " + std::to_string(step));
        EXPECT_TRUE(g->executor().sent().palettes);
    }
}

namespace {

/// The picture `p` (W x H) shown on a target `tw` x `th` as SDL's renderer shows it with letterbox
/// presentation and the nearest pixel: black bars, the picture's pixel under each target pixel's
/// centre.
content::image nearest_shown(const content::image& p, int tw, int th) {
    content::image out = rgba_picture(tw, th, {0, 0, 0, 255});
    const auto r = platform::letterbox(tw, th, p.width, p.height);
    for (int y = 0; y < th; ++y)
        for (int x = 0; x < tw; ++x) {
            const float u = (static_cast<float>(x) + 0.5f - r.x) / r.w;
            const float v = (static_cast<float>(y) + 0.5f - r.y) / r.h;
            if (u < 0 || v < 0 || u >= 1 || v >= 1)
                continue;
            const int sx = std::min(p.width - 1, static_cast<int>(u * static_cast<float>(p.width)));
            const int sy = std::min(p.height - 1, static_cast<int>(v * static_cast<float>(p.height)));
            for (std::size_t c = 0; c < 4; ++c)
                out.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(tw) +
                            static_cast<std::size_t>(x)) * 4 + c] =
                    p.pixels[(static_cast<std::size_t>(sy) * static_cast<std::size_t>(p.width) +
                              static_cast<std::size_t>(sx)) * 4 + c];
        }
    return out;
}

/// The same with a linear filter (each target pixel the mean of the four picture pixels round its
/// centre, by distance; edges clamped).
content::image linear_shown(const content::image& p, int tw, int th) {
    content::image out = rgba_picture(tw, th, {0, 0, 0, 255});
    const auto r = platform::letterbox(tw, th, p.width, p.height);
    const auto at = [&](int x, int y, std::size_t c) {
        x = std::clamp(x, 0, p.width - 1);
        y = std::clamp(y, 0, p.height - 1);
        return static_cast<float>(
            p.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(p.width) +
                      static_cast<std::size_t>(x)) * 4 + c]);
    };
    for (int y = 0; y < th; ++y)
        for (int x = 0; x < tw; ++x) {
            const float u = (static_cast<float>(x) + 0.5f - r.x) / r.w;
            const float v = (static_cast<float>(y) + 0.5f - r.y) / r.h;
            if (u < 0 || v < 0 || u >= 1 || v >= 1)
                continue;
            const float fx = u * static_cast<float>(p.width) - 0.5f;
            const float fy = v * static_cast<float>(p.height) - 0.5f;
            const int x0 = static_cast<int>(std::floor(fx)), y0 = static_cast<int>(std::floor(fy));
            const float ax = fx - static_cast<float>(x0), ay = fy - static_cast<float>(y0);
            for (std::size_t c = 0; c < 3; ++c) {
                const float top = at(x0, y0, c) * (1 - ax) + at(x0 + 1, y0, c) * ax;
                const float bottom = at(x0, y0 + 1, c) * (1 - ax) + at(x0 + 1, y0 + 1, c) * ax;
                out.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(tw) +
                            static_cast<std::size_t>(x)) * 4 + c] =
                    static_cast<std::uint8_t>(std::lround(top * (1 - ay) + bottom * ay));
            }
        }
    return out;
}

} // namespace

TEST_F(gpu_frame, the_picture_is_shown_letterboxed_and_scaled_nearest_or_linear) {
    const int w = 64, h = 40;
    two_plane_renderer r(1, space_of(w, h));
    r.set_palette(0, ramp());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            r.plot({}, {static_cast<color_index>((x * 7 + y * 13) & 0xFF)}, x, y);
    const auto picture = g->make(r.describe_frame());
    ASSERT_FALSE(picture.pixels.empty()) << g->error;
    // Scaled up twice whole, bars above and below, bars at the sides, and an odd size.
    for (const auto& [tw, th] : {std::array{128, 80}, std::array{128, 120}, std::array{200, 80},
                                 std::array{173, 97}}) {
        SCOPED_TRACE(std::to_string(tw) + "x" + std::to_string(th));
        const auto shown = g->show(tw, th, false);
        ASSERT_FALSE(shown.pixels.empty()) << g->error;
        const auto near = test::compare_pictures(shown, nearest_shown(picture, tw, th), 0);
        // (Exact but for pixels whose centres fall on an edge between two of the picture's, or on
        // the bars' edges, which a rasteriser may take either way.)
        EXPECT_GE(near.within(), 0.995) << near.beyond << " pixels differ";
        if (tw == 128 && th == 80) {
            EXPECT_EQ(near.beyond, 0u);
        }
        const auto smooth = g->show(tw, th, true);
        ASSERT_FALSE(smooth.pixels.empty()) << g->error;
        const auto lin = test::compare_pictures(smooth, linear_shown(picture, tw, th), 2);
        EXPECT_GE(lin.within(), 0.995) << lin.beyond << " pixels differ, worst " << lin.worst;
    }
}

TEST_F(gpu_frame, the_overlay_is_drawn_over_the_shown_picture_and_not_into_the_frame) {
    const int w = 320, h = 200;
    two_plane_renderer r(1, space_of(w, h));
    r.set_palette(0, ramp());
    r.clear(0, 255); // (palette entry 255: 255, 0, 127)
    const auto picture = g->make(r.describe_frame());
    ASSERT_FALSE(picture.pixels.empty()) << g->error;
    const auto overlay = platform::overlay_picture({"AB", "fps"});
    ASSERT_EQ(overlay.width, 3 * 8 + 4);
    ASSERT_EQ(overlay.height, 2 * 10 + 4);
    const int top = platform::overlay_top(h, overlay.height);
    EXPECT_EQ(top, h - overlay.height - 2); // (a small picture: at the bottom)
    const auto shown = g->show(w, h, false, overlay, top);
    ASSERT_FALSE(shown.pixels.empty()) << g->error;
    const auto pixel = [&](const content::image& i, int x, int y) {
        const auto* p = &i.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(i.width) +
                                   static_cast<std::size_t>(x)) * 4];
        return std::array<int, 3>{p[0], p[1], p[2]};
    };
    // Outside the box the picture; inside it, darkened by the box; on a letter, white.
    EXPECT_EQ(pixel(shown, 100, 50), pixel(picture, 100, 50));
    const auto box = pixel(shown, 3, top + 1);
    EXPECT_NEAR(box[0], 255 * (255 - platform::box_alpha) / 255, 2);
    // 'A' of the font: its second row is .####... from the left, so pixel 2 of it is set.
    EXPECT_EQ(pixel(shown, 2 + 2 + 2, top + 2 + 1), (std::array<int, 3>{255, 255, 255}));
    // The picture itself is untouched.
    const auto again = g->make(r.describe_frame());
    EXPECT_EQ(again.pixels, picture.pixels);
}

namespace {

/// The meshes of the layer tests: a red square far off, a cube in front of it, a lamp in front of
/// the cube, a lamp hidden behind the square, and a small cube for a second pass.
struct mesh_scene {
    std::vector<games::present::mesh_model> models;
    mesh_scene() {
        models.push_back(test::square(20.3f, {1, 0, 0, 1}));
        models.push_back(test::cube(5, {0.2f, 0.4f, 1, 1}));
        auto lamp = test::square(2.5f, {1, 0.8f, 0.1f, 1});
        lamp.parts[0].lamp = true;
        models.push_back(lamp);
        auto hidden = test::square(2.5f, {0.1f, 1, 0.3f, 1});
        hidden.parts[0].lamp = true;
        models.push_back(hidden);
        models.push_back(test::cube(3, {0.9f, 0.9f, 0.9f, 1}));
    }
    games::present::mesh_source source() const {
        return [this](const games::present::model_ref& ref) -> const games::present::mesh_model* {
            return ref.object >= 0 && static_cast<std::size_t>(ref.object) < models.size()
                       ? &models[static_cast<std::size_t>(ref.object)]
                       : nullptr;
        };
    }
};

games::present::draw_object placed(int model, std::int16_t dx, std::int16_t dy, std::int16_t dz) {
    auto o = test::object_at(dx, dy, dz, test::identity_q15());
    o.model = {"meshes", model};
    return o;
}

/// A frame of 64 x 40 units at `k` pixels a unit: index and colour under the meshes; the meshes'
/// layer of two passes of `painter` (the view, and a small window at the top right as a target's
/// display draws); then over them an index, a colour, and colours laid partly over the lamp's glow.
/// With `mask`, a pass after the painter's that cuts pixels out of the layer on the processor (as
/// a body's fade does).
void draw_mesh_scene(two_plane_renderer& r, mesh_layer& layer,
                     games::present::model_painter& painter, int k, bool mask = false) {
    const int w = 64, h = 40;
    r.set_layers_kept(true);
    r.set_palette(0, ramp());
    r.clear(0, 3);
    r.fill_rect({}, {90}, {0, 0, 32, 40});
    r.draw_sprite({}, 32, 0, rgba_picture(32, 40, {40, 50, 60, 255}));
    std::vector<std::uint8_t> indexed(static_cast<std::size_t>(w) * h, 0);
    layer.start(w * k, h * k);
    games::present::paint_target t;
    t.pixels = indexed.data();
    t.pitch = w;
    t.rgba = layer.pixels();
    t.width = w * k;
    t.height = h * k;
    t.per_unit = k;
    t.layer = &layer;
    painter.begin(test::straight_view(w, h), t);
    painter.draw(placed(0, 7, 400, -5));
    painter.draw(placed(1, -6, 300, 2));
    painter.draw(placed(2, -6, 200, 2)); // (in front of the cube: in sight)
    painter.draw(placed(3, 7, 500, -5)); // (behind the square: hidden)
    painter.end();
    auto corner = test::straight_view(w, h);
    corner.window = {44, 2, 61, 15, 52, 8};
    painter.begin(corner, t);
    painter.draw(placed(4, 0, 150, 0));
    painter.end();
    if (mask)
        layer.add(dots({{10, 10}, {11, 10}, {30 * k, 20 * k}}, {0, 0, 0, 0}));
    r.place_layer({}, 0, 0, w, h, layer);
    r.fill_rect({}, {44}, {2, 2, 6, 6});
    r.draw_sprite({}, 50, 30, rgba_picture(6, 4, {200, 200, 0, 255}));
    r.draw_sprite({}, 20, 15, rgba_picture(10, 8, {0, 255, 255, 77})); // (over the lamp's glow)
}

/// The pixels the GPU may lay a colour on that the processor lays otherwise: the waiting colours
/// and the glows.
std::vector<std::uint32_t> loosely(std::vector<std::uint32_t> blended,
                                   const std::vector<std::uint32_t>& glows) {
    blended.insert(blended.end(), glows.begin(), glows.end());
    return blended;
}

} // namespace

TEST_F(gpu_frame, a_layer_of_meshes_and_glows_is_drawn_in_the_frames_pass_without_a_read_back) {
    // The GPU painter's passes, drawn by the executor in its own command buffer: every pixel but
    // the glows' and the waiting colours' as the software executor makes it (which draws the same
    // meshes on the same device and reads them back, and lays the glows on the processor); the
    // glows within 3 a channel (each disc rounds on its own, three discs); the lamp hidden behind
    // the square has none on either; nothing read back, and the passes left on the layer.
    const mesh_scene scene;
    auto painter =
        games::present::make_gpu_painter(test::computed_trig(), scene.source(), g->painters_gpu());
    for (const int k : {1, 2, 3}) {
        SCOPED_TRACE(k);
        two_plane_renderer r(k, space_of(64, 40));
        mesh_layer layer;
        draw_mesh_scene(r, layer, *painter, k);
        const auto f = r.describe_frame();
        ASSERT_NE(f.meshes, nullptr);
        ASSERT_EQ(f.meshes->passes().size(), 2u);
        ASSERT_TRUE(f.meshes->all_on_gpu());
        const auto glows = test::glow_pixels(f);
        ASSERT_FALSE(glows.empty());
        core::stages_begin();
        const auto made = g->make(f);
        const auto measured = core::stages_end();
        ASSERT_FALSE(made.pixels.empty()) << g->error;
        const auto& sent = g->executor().sent();
        EXPECT_TRUE(sent.layer_drawn);
        EXPECT_GT(sent.draws, 0u);
        // (Two lamps of two triangles each, three discs a triangle.)
        EXPECT_EQ(sent.glow_rings, 2u * 2u * 3u);
        EXPECT_EQ(measured.read_back, 0u);
        EXPECT_EQ(measured.cpu_layers, 0u);
        EXPECT_EQ(sent.rows_of(frame_plane::meshes), 0);
        EXPECT_EQ(f.meshes->passes().size(), 2u) << "the passes are left on the layer";
        core::stages_begin();
        const auto truth = software(f);
        EXPECT_GT(core::stages_end().read_back, 0u);
        const auto d =
            test::compare_frame_pictures(made, truth, loosely(sent.blended_at, glows), 3);
        EXPECT_TRUE(d.ok()) << d.told();
        // (The glows are drawn: without them their pixels would be off by far more.)
        EXPECT_GT(d.blended, 0u);
        std::printf("k %d: %zu pixels of glows and waiting colours, worst channel difference %d\n",
                    k, d.blended, d.worst_blended);
        // Drawn again from the layer on the processor, as the renderer does when it makes the
        // frame whole: the same picture as the software executor's.
        r.set_layers_kept(false);
        EXPECT_TRUE(test::compare_frame_pictures(r.screen_image(), truth, {}, 0).ok());
    }
}

TEST_F(gpu_frame, a_layer_with_a_pass_drawn_on_the_processor_is_drawn_there_and_sent) {
    // A pass the GPU cannot draw (here a mask cutting pixels out, as a body's fade does) has the
    // whole layer drawn on the processor (the GPU's passes read back) and sent as a plane: the
    // picture as the software executor's, the glows too.
    const mesh_scene scene;
    auto painter =
        games::present::make_gpu_painter(test::computed_trig(), scene.source(), g->painters_gpu());
    two_plane_renderer r(2, space_of(64, 40));
    mesh_layer layer;
    draw_mesh_scene(r, layer, *painter, 2, true);
    const auto f = r.describe_frame();
    ASSERT_FALSE(f.meshes->all_on_gpu());
    const auto truth = software(f);
    core::stages_begin();
    const auto made = g->make(f);
    const auto measured = core::stages_end();
    ASSERT_FALSE(made.pixels.empty()) << g->error;
    EXPECT_FALSE(g->executor().sent().layer_drawn);
    EXPECT_GT(g->executor().sent().rows_of(frame_plane::meshes), 0);
    EXPECT_GT(measured.read_back, 0u);
    EXPECT_EQ(measured.cpu_layers, 1u);
    EXPECT_TRUE(f.meshes->passes().empty());
    const auto d = test::compare_frame_pictures(made, truth, g->executor().sent().blended_at);
    EXPECT_TRUE(d.ok()) << d.told();
    // An executor without the painters' GPU draws every layer on the processor.
    auto plain = platform::gpu_frame_executor::create(g->gpu().device(),
                                                      SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM);
    ASSERT_TRUE(plain) << plain.error().message;
    two_plane_renderer again(2, space_of(64, 40));
    mesh_layer other;
    draw_mesh_scene(again, other, *painter, 2);
    const auto f2 = again.describe_frame();
    ASSERT_TRUE(f2.meshes->all_on_gpu());
    const auto truth2 = software(f2);
    const auto made2 = g->make_with(**plain, f2);
    ASSERT_FALSE(made2.pixels.empty()) << g->error;
    EXPECT_FALSE((*plain)->sent().layer_drawn);
    EXPECT_TRUE(test::compare_frame_pictures(made2, truth2, (*plain)->sent().blended_at).ok());
}

TEST_F(gpu_frame, frames_of_meshes_of_other_sizes_and_frames_without_come_one_after_another) {
    // One executor through frames whose layer is drawn by the GPU at 1, 2 and 3 pixels a unit and
    // back, a frame without meshes and one with a layer drawn on the processor between them: the
    // layer's targets follow the size, and every picture is the software executor's but for the
    // glows and waiting colours.
    const mesh_scene scene;
    auto painter =
        games::present::make_gpu_painter(test::computed_trig(), scene.source(), g->painters_gpu());
    int compared = 0;
    for (const int k : {1, 3, 2, 3, 1}) {
        for (const int kind : {0, 1, 2}) {
            SCOPED_TRACE(std::to_string(k) + " " + std::to_string(kind));
            two_plane_renderer r(k, space_of(64, 40));
            mesh_layer layer;
            if (kind == 1) {
                r.set_palette(0, ramp(9));
                r.clear(0, 17);
                r.fill_rect({}, {5}, {1, 1, 30, 30});
            } else {
                draw_mesh_scene(r, layer, *painter, k, kind == 2);
            }
            const auto f = r.describe_frame();
            const auto glows = test::glow_pixels(f);
            const auto truth = software(f);
            const auto made = g->make(f);
            ASSERT_FALSE(made.pixels.empty()) << g->error;
            EXPECT_EQ(g->executor().sent().layer_drawn, kind == 0);
            const auto d = test::compare_frame_pictures(
                made, truth, loosely(g->executor().sent().blended_at, glows), 3);
            EXPECT_TRUE(d.ok()) << d.told();
            ++compared;
        }
    }
    EXPECT_EQ(compared, 15);
}

TEST(gpu_frame_overlay, the_lines_are_a_box_with_the_letters_in_it) {
    const auto none = platform::overlay_picture({});
    EXPECT_TRUE(none.pixels.empty());
    const auto two = platform::overlay_picture({"!", "~ x"});
    EXPECT_EQ(two.width, 3 * 8 + 4);
    EXPECT_EQ(two.height, 24);
    int lit = 0;
    for (std::size_t i = 0; i < two.pixels.size(); i += 4) {
        if (two.pixels[i + 3] == 255)
            ++lit;
        else
            EXPECT_EQ(two.pixels[i + 3], platform::box_alpha);
    }
    EXPECT_GT(lit, 10);
    EXPECT_EQ(platform::overlay_top(1080, 80), 2);
    EXPECT_EQ(platform::overlay_top(200, 80), 118);
}

TEST(gpu_frame_letterbox, a_point_of_the_window_maps_to_the_picture_as_sdls_renderer_maps_it) {
    test::choose_gpu_drivers();
    ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_VIDEO)) << SDL_GetError();
    SDL_Window* window = SDL_CreateWindow("letterbox", 640, 400, SDL_WINDOW_RESIZABLE);
    ASSERT_NE(window, nullptr) << SDL_GetError();
    SDL_Renderer* renderer = SDL_CreateRenderer(window, SDL_SOFTWARE_RENDERER);
    ASSERT_NE(renderer, nullptr) << SDL_GetError();
    for (const auto& [pw, ph] : {std::array{320, 200}, std::array{1920, 1080}, std::array{1280, 720}}) {
        ASSERT_TRUE(SDL_SetRenderLogicalPresentation(renderer, pw, ph,
                                                     SDL_LOGICAL_PRESENTATION_LETTERBOX));
        for (const auto& [ww, wh] : {std::array{640, 400}, std::array{800, 400}, std::array{500, 700},
                                     std::array{1001, 563}}) {
            SDL_SetWindowSize(window, ww, wh);
            SDL_SyncWindow(window);
            // (The renderer takes the new size from the window's event.)
            SDL_PumpEvents();
            int w = 0, h = 0, ow = 0, oh = 0;
            SDL_GetWindowSize(window, &w, &h);
            SDL_GetRenderOutputSize(renderer, &ow, &oh);
            for (const auto& [x, y] : {std::array{0.0f, 0.0f}, std::array{10.5f, 20.25f},
                                       std::array{static_cast<float>(w) - 1, static_cast<float>(h) - 1},
                                       std::array{static_cast<float>(w) / 2, 3.0f}}) {
                float sx = 0, sy = 0, mx = 0, my = 0;
                ASSERT_TRUE(SDL_RenderCoordinatesFromWindow(renderer, x, y, &sx, &sy));
                platform::window_to_picture(x, y, w, h, ow, oh, pw, ph, mx, my);
                EXPECT_FLOAT_EQ(mx, sx) << pw << " in " << w << "x" << h << " at " << x << "," << y;
                EXPECT_FLOAT_EQ(my, sy) << pw << " in " << w << "x" << h << " at " << x << "," << y;
                float bx = 0, by = 0, wx = 0, wy = 0;
                ASSERT_TRUE(SDL_RenderCoordinatesToWindow(renderer, sx, sy, &bx, &by));
                platform::picture_to_window(mx, my, w, h, ow, oh, pw, ph, wx, wy);
                EXPECT_NEAR(wx, bx, 1e-3);
                EXPECT_NEAR(wy, by, 1e-3);
            }
        }
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

namespace {

/// A window asking for the GPU executor (skipped, or failed with STARSPEED_REQUIRE_GPU=1, where
/// there is no GPU).
std::unique_ptr<platform::sdl_platform> executor_window(int w = 64, int h = 40) {
    test::choose_gpu_drivers();
    platform::platform_config config;
    config.gpu = true;
    config.gpu_executor = true;
    config.sound = false;
    config.logical_width = w;
    config.logical_height = h;
    config.scale = 2;
    auto window = platform::sdl_platform::create(config);
    if (!window)
        return nullptr;
    return std::move(*window);
}

frame frame_of(two_plane_renderer& r) {
    return r.describe_frame();
}

} // namespace

TEST(gpu_frame_window, the_window_is_the_gpus_with_an_unconverted_swapchain_and_shows_frames) {
    auto window = executor_window();
    ASSERT_NE(window, nullptr);
    if (!window->gpu()) {
        if (test::gpu_required())
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no GPU: " << window->gpu_trouble();
        GTEST_SKIP() << "no GPU";
    }
    ASSERT_TRUE(window->executor_active()) << window->executor_trouble();
    EXPECT_TRUE(window->executor_trouble().empty());
    two_plane_renderer r(1, space_of(64, 40));
    r.set_palette(0, ramp());
    r.clear(0, 30);
    EXPECT_TRUE(window->present_frame(frame_of(r)));
    // A whole picture through `present` goes through the executor too.
    EXPECT_TRUE(window->present(rgba_picture(64, 40, {1, 2, 3, 255})));
    // The vsync choices are taken by the swapchain.
    EXPECT_TRUE(window->set_vsync(true));
    EXPECT_TRUE(window->vsync_working());
    window->set_vsync(false);
    EXPECT_FALSE(window->vsync_working());
    EXPECT_TRUE(window->present_frame(frame_of(r)));
    // The overlay is drawn over the window.
    window->set_overlay({"frames made by the gpu executor"});
    EXPECT_TRUE(window->present_frame(frame_of(r)));
    EXPECT_TRUE(window->executor_active());
    // A frame the executor cannot take (planes shorter than it says it is): made in software and
    // shown as a whole picture, the executor going on.
    auto cut_short = frame_of(r);
    cut_short.height += 5;
    EXPECT_TRUE(window->present_frame(cut_short));
    EXPECT_TRUE(window->executor_active());
    EXPECT_TRUE(window->present_frame(frame_of(r)));
}

TEST(gpu_frame_window, the_swapchain_holds_the_bytes_as_written_not_converted_to_srgb) {
    // The composition the executor asks for (SDR) is an 8-bit format without sRGB conversion: the
    // bytes the picture holds are the bytes shown, as with the window's texture before.
    test::choose_gpu_drivers();
    ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_VIDEO)) << SDL_GetError();
    auto gpu = platform::sdl_gpu_surface::create();
    if (!gpu) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        if (test::gpu_required())
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no GPU: " << gpu.error().message;
        GTEST_SKIP() << "no GPU";
    }
    SDL_Window* window = SDL_CreateWindow("swapchain", 64, 40, 0);
    ASSERT_NE(window, nullptr);
    ASSERT_TRUE(SDL_ClaimWindowForGPUDevice((*gpu)->device(), window)) << SDL_GetError();
    ASSERT_TRUE(SDL_SetGPUSwapchainParameters((*gpu)->device(), window,
                                              SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                                              SDL_GPU_PRESENTMODE_VSYNC));
    const auto format = SDL_GetGPUSwapchainTextureFormat((*gpu)->device(), window);
    EXPECT_TRUE(format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ||
                format == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM)
        << "format " << static_cast<int>(format);
    SDL_ReleaseWindowFromGPUDevice((*gpu)->device(), window);
    SDL_DestroyWindow(window);
    (*gpu)->shut_down();
    gpu->reset();
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

TEST(gpu_frame_window, the_window_resizes_goes_full_screen_and_back_and_the_pointer_follows) {
    auto window = executor_window(320, 200);
    ASSERT_NE(window, nullptr);
    if (!window->executor_active()) {
        if (test::gpu_required())
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no executor: " << window->executor_trouble();
        GTEST_SKIP() << "no executor";
    }
    two_plane_renderer r(1, space_of(320, 200));
    r.set_palette(0, ramp());
    r.clear(0, 30);
    ASSERT_TRUE(window->present_frame(frame_of(r)));
    for (const auto& [scale, full, percent] :
         {std::array{3, 0, 0}, std::array{1, 0, 0}, std::array{2, 1, 0}, std::array{2, 0, 0},
          std::array{1, 0, 77}}) {
        window->set_window(scale, full != 0, percent);
        std::vector<input::input_event> events;
        EXPECT_TRUE(window->poll(events));
        EXPECT_TRUE(window->present_frame(frame_of(r))) << scale << " " << full;
        EXPECT_TRUE(window->executor_active());
    }
    // The pointer, placed at a pixel of the picture, is reported back at that pixel.
    window->set_window(2, false, 0);
    std::vector<input::input_event> events;
    window->poll(events);
    ASSERT_TRUE(window->present_frame(frame_of(r)));
    window->place_pointer(100, 60);
    // (Where the video driver moves no pointer, no event comes; the mapping is tested above.)
    events.clear();
    window->poll(events);
    for (const auto& e : events)
        if (e.type == input::input_event::kind::pointer) {
            EXPECT_EQ(e.x, 100);
            EXPECT_EQ(e.y, 60);
        }
    // A picture of another size: the window shows that, as `present` would.
    two_plane_renderer big(2, space_of(320, 200));
    big.set_palette(0, ramp());
    big.clear(0, 3);
    EXPECT_TRUE(window->present_frame(frame_of(big)));
}

TEST(gpu_frame_window, a_lost_device_leaves_the_frames_to_software_on_a_renderer_of_the_windows_own) {
    auto window = executor_window();
    ASSERT_NE(window, nullptr);
    if (!window->executor_active()) {
        if (test::gpu_required())
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no executor: " << window->executor_trouble();
        GTEST_SKIP() << "no executor";
    }
    auto had = window->gpu();
    ASSERT_NE(had, nullptr);
    two_plane_renderer r(1, space_of(64, 40));
    r.set_layers_kept(true);
    r.set_palette(0, ramp());
    r.clear(0, 30);
    mesh_layer layer;
    layer.start(64, 40);
    layer.add(dots({{3, 3}, {4, 4}}, {255, 255, 255, 255}));
    r.place_layer({}, 0, 0, 64, 40, layer);
    ASSERT_TRUE(window->present_frame(frame_of(r)));
    // The device is told lost (as SDL tells a renderer's).
    SDL_Event lost{};
    lost.type = SDL_EVENT_RENDER_DEVICE_LOST;
    ASSERT_TRUE(SDL_PushEvent(&lost));
    std::vector<input::input_event> events;
    EXPECT_TRUE(window->poll(events));
    EXPECT_TRUE(had->lost());
    EXPECT_FALSE(window->executor_active());
    EXPECT_FALSE(window->executor_trouble().empty());
    // The frames are made in software and presented on the window's own renderer.
    EXPECT_TRUE(window->present_frame(frame_of(r)));
    EXPECT_TRUE(window->present(rgba_picture(64, 40, {1, 2, 3, 255})));
    window->set_overlay({"x"});
    EXPECT_TRUE(window->present_frame(frame_of(r)));
}

TEST(gpu_frame_window, a_frames_layer_has_its_passes_drawn_when_presented_whatever_becomes_of_it) {
    // A pass the GPU draws holds the device's meshes by number: none may be left on the layer for
    // the renderer to draw when it next makes its frame whole (after the ticks, perhaps after a
    // screen change), neither where the executor refuses the frame nor where the GPU is lost.
    auto window = executor_window();
    ASSERT_NE(window, nullptr);
    if (!window->executor_active()) {
        if (test::gpu_required())
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no executor: " << window->executor_trouble();
        GTEST_SKIP() << "no executor";
    }
    two_plane_renderer r(1, space_of(64, 40));
    int drawn = 0;
    mesh_layer layer;
    const auto lay_layer = [&] {
        r.set_layers_kept(true);
        r.set_palette(0, ramp());
        r.clear(0, 30);
        layer.start(64, 40);
        layer.add({{0, 0, 0, 0},
                   {},
                   [&drawn](const mesh_layer::pass&, std::uint8_t* rgba, int, int,
                            std::vector<float>&) {
                       ++drawn;
                       rgba[0] = 255, rgba[3] = 255;
                   }});
        r.place_layer({}, 0, 0, 64, 40, layer);
    };
    // Drawn by the launcher with the frame (as it does with the readout on), then presented: drawn
    // and counted once.
    lay_layer();
    core::stages_begin();
    const auto f = frame_of(r);
    ASSERT_NE(f.meshes, nullptr);
    render::draw_layer_passes(f);
    EXPECT_TRUE(window->present_frame(f));
    EXPECT_EQ(core::stages_end().cpu_layers, 1u);
    EXPECT_EQ(drawn, 1);
    // A frame the executor refuses (planes shorter than it says): made in software, its passes
    // drawn on the layer itself all the same, so that the next tick's settling draws nothing.
    drawn = 0;
    lay_layer();
    auto cut_short = frame_of(r);
    ASSERT_NE(cut_short.meshes, nullptr);
    cut_short.height += 5;
    EXPECT_TRUE(window->present_frame(cut_short));
    EXPECT_TRUE(window->executor_active());
    EXPECT_TRUE(layer.passes().empty());
    EXPECT_EQ(drawn, 1);
    r.set_layers_kept(false); // (as the launcher's describe_frames(false) settles the frame)
    EXPECT_EQ(drawn, 1);
    // The GPU lost: the frame made in software, its passes drawn on the layer too.
    SDL_Event lost{};
    lost.type = SDL_EVENT_RENDER_DEVICE_LOST;
    ASSERT_TRUE(SDL_PushEvent(&lost));
    std::vector<input::input_event> events;
    EXPECT_TRUE(window->poll(events));
    ASSERT_FALSE(window->executor_active());
    drawn = 0;
    lay_layer();
    EXPECT_TRUE(window->present_frame(frame_of(r)));
    EXPECT_TRUE(layer.passes().empty());
    EXPECT_EQ(drawn, 1);
    r.set_layers_kept(false);
    EXPECT_EQ(drawn, 1);
}

TEST(gpu_frame_window, a_layer_the_executor_draws_on_the_gpu_is_drawn_there_alone) {
    // The GPU painter's passes presented through the executor: drawn in its command buffer, none
    // on the processor and nothing read back; the passes stay on the layer, and the renderer draws
    // them (through the read back) only where it makes that frame whole. After a lost device the
    // frames are made in software, their passes drawn on the layer as before.
    auto window = executor_window();
    ASSERT_NE(window, nullptr);
    if (!window->executor_active()) {
        if (test::gpu_required())
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no executor: " << window->executor_trouble();
        GTEST_SKIP() << "no executor";
    }
    const mesh_scene scene;
    auto painter =
        games::present::make_gpu_painter(test::computed_trig(), scene.source(), window->gpu());
    two_plane_renderer r(1, space_of(64, 40));
    mesh_layer layer;
    for (int n = 0; n < 3; ++n) {
        draw_mesh_scene(r, layer, *painter, 1);
        const auto f = frame_of(r);
        ASSERT_NE(f.meshes, nullptr);
        core::stages_begin();
        EXPECT_TRUE(window->present_frame(f));
        const auto measured = core::stages_end();
        EXPECT_EQ(measured.read_back, 0u);
        EXPECT_EQ(measured.cpu_layers, 0u);
        EXPECT_EQ(f.meshes->passes().size(), 2u);
    }
    // Made whole by the renderer (as the launcher's describe_frames(false) does): drawn then.
    core::stages_begin();
    r.set_layers_kept(false);
    EXPECT_GT(core::stages_end().read_back, 0u);
    // The device lost.
    SDL_Event lost{};
    lost.type = SDL_EVENT_RENDER_DEVICE_LOST;
    ASSERT_TRUE(SDL_PushEvent(&lost));
    std::vector<input::input_event> events;
    EXPECT_TRUE(window->poll(events));
    ASSERT_FALSE(window->executor_active());
    draw_mesh_scene(r, layer, *painter, 1);
    const auto f = frame_of(r);
    ASSERT_NE(f.meshes, nullptr);
    EXPECT_TRUE(window->present_frame(f));
    EXPECT_TRUE(f.meshes->passes().empty());
}

TEST(gpu_frame_window, a_frame_the_executor_cannot_show_even_as_a_picture_gives_it_up_not_the_game) {
    auto window = executor_window();
    ASSERT_NE(window, nullptr);
    if (!window->executor_active()) {
        if (test::gpu_required())
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no executor: " << window->executor_trouble();
        GTEST_SKIP() << "no executor";
    }
    // Wider than the executor's textures may be: refused as a frame, and as the picture made of it
    // in software.
    content::image wide;
    wide.width = 16385;
    wide.height = 1;
    wide.format = content::pixel_format::indexed8;
    wide.pixels.assign(16385, 3);
    wide.pal = content::palette{};
    frame f;
    f.picture = &wide;
    f.width = wide.width;
    f.height = wide.height;
    // (Shown on the window's own renderer, which may refuse a texture so wide too: then this frame
    // alone fails.)
    (void)window->present_frame(f);
    EXPECT_FALSE(window->executor_active());
    EXPECT_NE(window->executor_trouble().find("16385 x 1"), std::string::npos)
        << window->executor_trouble();
    // The GPU is not taken to be lost (the meshes are still drawn on it), and the frames after are
    // made in software and shown on the window's own renderer.
    ASSERT_NE(window->gpu(), nullptr);
    EXPECT_FALSE(window->gpu()->lost());
    two_plane_renderer r(1, space_of(64, 40));
    r.set_palette(0, ramp());
    r.clear(0, 30);
    EXPECT_TRUE(window->present_frame(frame_of(r)));
    EXPECT_TRUE(window->present(rgba_picture(64, 40, {1, 2, 3, 255})));
    EXPECT_FALSE(window->executor_active());
}

TEST(gpu_frame_window, without_the_gpu_asked_for_the_window_is_as_before) {
    test::choose_gpu_drivers();
    platform::platform_config config;
    config.gpu = false;
    config.gpu_executor = true;
    config.sound = false;
    auto window = platform::sdl_platform::create(config);
    ASSERT_TRUE(window) << window.error().message;
    EXPECT_FALSE((*window)->executor_active());
    EXPECT_FALSE((*window)->executor_trouble().empty());
    two_plane_renderer r(1, space_of(64, 40));
    r.set_palette(0, ramp());
    r.clear(0, 30);
    // (A frame is made in software and presented as a picture.)
    EXPECT_TRUE((*window)->present_frame(r.describe_frame()));
}
