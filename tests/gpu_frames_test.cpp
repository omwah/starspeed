// The GPU executor of a frame told in its layers: its picture against the software executor's
// (byte for byte on every pixel but those the GPU's blending lays a waiting colour on, which are
// within 2 a channel), what it sends the device from one frame to the next (only the rows that
// changed, the palettes only when they change), the picture shown letterboxed and scaled on a
// target as SDL's renderer shows it, the overlay, the pointer's mapping, and the window made the
// GPU's own: its swapchain's format, resizing, full screen, and a lost device leaving the frames to
// software. Without a device the tests are skipped with a message, unless STARSPEED_REQUIRE_GPU=1.
#include "content/convert.h"
#include "core/frame_stages.h"
#include "games/common/screens/controls_test.h"
#include "games/common/screens/sprite_draw.h"
#include "games/common/ui/ui.h"
#include "games/wide/present/particles.h"
#include "games/wide/room/live_speaker.h"
#include "games/wide/room/room_particles.h"
#include "gpu_frame_check.h"
#include "gpu_fresh_targets.h"
#include "platform/gpu.h"
#include "platform/letterbox.h"
#include "platform/overlay_text.h"
#include "platform/sdl_platform.h"
#include "platform/texture_frame.h"
#include "platform/window_size.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "unit/full_colour_room.h"
#include "unit/mesh_scenes.h"
#include "wide/formats/png_read.h"

#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <optional>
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

TEST_F(gpu_frame, a_picture_made_wrongly_is_told_with_the_step_that_went_wrong) {
    // The messages the comparisons of whole runs give, for faults made here: a picture wrong only as
    // it was read, one spoilt on the device after it was made, and one wrong every time.
    two_plane_renderer r(1, space_of(40, 25));
    r.set_palette(0, ramp());
    r.clear(0, 5);
    const auto before = software(r.describe_frame());
    r.fill_rect({}, {200}, {12, 6, 7, 3});
    const auto f = r.describe_frame();
    const auto truth = software(f);
    const auto told = [&](const content::image& made, const content::image& wanted) {
        const auto wrong_in = [&](const content::image& p) {
            return test::compare_frame_pictures(p, wanted, {}).wrong;
        };
        return g->made_wrongly(f, made, wanted, before, wrong_in(made), wrong_in);
    };
    const auto has = [](const std::string& text, const char* part) {
        return text.find(part) != std::string::npos;
    };
    ASSERT_EQ(g->make(f).pixels, truth.pixels) << g->error;
    const auto read_wrong = told(before, truth);
    EXPECT_TRUE(has(read_wrong, "of 21 wrong pixels, 21 hold what the picture before")) << read_wrong;
    EXPECT_TRUE(has(read_wrong, " 6: 12-18 (7) 7: 12-18 (7) 8: 12-18 (7)\n")) << read_wrong;
    EXPECT_TRUE(has(read_wrong, "read again: right")) << read_wrong;

    ASSERT_EQ(g->make(f).pixels, truth.pixels) << g->error;
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(g->gpu().device());
    ASSERT_NE(cmd, nullptr) << SDL_GetError();
    SDL_GPUColorTargetInfo clear{};
    clear.texture = g->executor().picture();
    clear.load_op = SDL_GPU_LOADOP_CLEAR;
    clear.store_op = SDL_GPU_STOREOP_STORE;
    SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &clear, 1, nullptr));
    ASSERT_TRUE(SDL_SubmitGPUCommandBuffer(cmd)) << SDL_GetError();
    auto black = truth;
    std::ranges::fill(black.pixels, std::uint8_t{0});
    const auto spoilt = told(black, truth);
    EXPECT_TRUE(has(spoilt, "read again: 1000 wrong pixels, the same ones")) << spoilt;
    EXPECT_TRUE(has(spoilt, "made again of what the device holds: right")) << spoilt;

    const auto always = told(g->make(f), before);
    EXPECT_TRUE(has(always, "made again of what the device holds: 21 wrong")) << always;
    EXPECT_TRUE(has(always, "all of it sent anew: 21 wrong pixels, the same ones")) << always;
}

TEST(gpu_offscreen, its_pictures_are_the_software_executors_frame_after_frame) {
    test::choose_gpu_drivers();
    auto gpu = platform::open_gpu();
    if (!gpu) {
        if (test::gpu_required())
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no GPU: " << gpu.error().message;
        GTEST_SKIP() << "no GPU (" << gpu.error().message << ")";
    }
    auto made = platform::make_offscreen_executor(*gpu);
    ASSERT_TRUE(made) << made.error().message;
    auto& executor = **made;
    EXPECT_FALSE(executor.picture()); // (no frame yet)
    for (const int shift : {0, 40, 90}) {
        two_plane_renderer r(2, space_of(37, 23));
        r.set_palette(0, ramp(shift));
        r.clear(0, 5);
        r.fill_rect({}, {200}, {3 + shift / 10, 2, 10, 6});
        r.draw_sprite({}, 8, 4, rgba_picture(9, 5, {10, 200, 30, 255}));
        const auto f = r.describe_frame();
        const auto presented = executor.present(f);
        ASSERT_TRUE(presented) << presented.error().message;
        // (One more before it is read: the frame before is waited for.)
        ASSERT_TRUE(executor.present(f));
        const auto picture = executor.picture();
        ASSERT_TRUE(picture) << picture.error().message;
        EXPECT_EQ(picture->pixels, software(f).pixels) << shift;
    }
    EXPECT_TRUE(executor.finish());
}

TEST_F(gpu_frame, sprites_flipped_scaled_remapped_and_a_talking_speaker_come_out_as_in_software) {
    namespace anim = games::animation;
    // A sprite of three frames, 6 x 5, each its own colours with a clear corner; a mouth of two.
    const auto frames_of = [](int n, int w, int h, int first) {
        auto sheet = std::make_shared<anim::sprite_sheet>();
        for (int k = 0; k < n; ++k) {
            anim::sprite_frame f;
            f.w = w, f.h = h, f.origin_x = w / 2, f.origin_y = h - 1, f.ticks = 2 + k;
            f.picture.width = w, f.picture.height = h;
            for (int i = 0; i < w * h; ++i)
                f.picture.pixels.push_back(
                    i == 0 ? 0 : static_cast<std::uint8_t>(first + k * 7 + i % 5));
            sheet->frames.push_back(std::move(f));
        }
        return sheet;
    };
    const auto tag = [](std::string name, int from, int to, anim::sprite_direction way) {
        anim::sprite_tag t;
        t.name = std::move(name), t.from = from, t.to = to, t.direction = way;
        return t;
    };
    auto mouth = frames_of(2, 3, 2, 120);
    mouth->tags = {tag("idle", 0, 0, anim::sprite_direction::forward),
                   tag("talk", 0, 1, anim::sprite_direction::pingpong)};
    auto body = frames_of(3, 6, 5, 30);
    body->tags = {tag("idle", 0, 0, anim::sprite_direction::forward),
                  tag("talk", 1, 2, anim::sprite_direction::forward)};
    body->points = {{"m", {{0, 2, 3, 2}}}};
    body->layers = {{"lips", "mouth", "m", {}, mouth}};
    auto speaker = std::make_shared<anim::sprite_speaker>();
    speaker->sheet = body;
    speaker->at_x = 10, speaker->at_y = 12;
    speaker->least = 5, speaker->per_letter = 1, speaker->most = 40;
    auto remap = games::screens::sprite_dye::none();
    for (int i = 0; i < 256; ++i)
        remap.table[static_cast<std::size_t>(i)] = static_cast<color_index>(255 - i);
    for (const int k : {1, 2, 3}) {
        SCOPED_TRACE(k);
        two_plane_renderer r(k, space_of(48, 30));
        r.set_palette(0, ramp());
        games::screens::sprite_speaker_view talker(speaker);
        talker.speak(12);
        for (int tick = 0; tick < 24; ++tick) {
            r.clear(0, 5);
            r.draw_sprite({}, 30, 2, rgba_picture(9, 5, {10, 200, 30, 255}));
            games::screens::draw_sprite_frame(r, {}, 6, 8, *body, tick % 3, tick % 2 == 1);
            games::screens::draw_sprite_frame(r, {}, 36, 20, *body, 2, true, &remap);
            games::screens::draw_sprite_frame(r, {}, 20, 26, *body, 1, false, nullptr, {5, 3});
            talker.draw(r, {}, 20, 4, {k == 1 ? 1 : 3, 2});
            expect_same(r, "tick " + std::to_string(tick));
            talker.step();
        }
    }
}

TEST_F(gpu_frame, a_talks_speaker_that_is_a_3d_model_comes_out_as_in_software) {
    const auto models =
        std::filesystem::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-outpost/models";
    games::room::figure_store store(
        [&](const std::string& name) -> core::result<core::byte_vector> {
            std::ifstream in(models / name, std::ios::binary);
            if (!in)
                return core::fail(core::errc::not_found, name);
            return core::byte_vector{std::istreambuf_iterator<char>(in), {}};
        });
    auto made = games::room::read_model_speaker(
        R"({"kind": "sprite", "sprite": "ships:officer", "expression": "happy"})", "officer.json",
        store);
    ASSERT_TRUE(made) << made.error().message;
    const auto speaker = std::make_shared<const games::animation::sprite_speaker>(std::move(*made));
    for (const bool entries : {false, true})
        for (const int k : {1, 2, 3}) {
            SCOPED_TRACE(k);
            two_plane_renderer r(k, space_of(90, 70));
            r.set_palette(0, ramp());
            games::screens::sprite_speaker_view talker(speaker);
            talker.speak("Good morning! All doors are shut.");
            games::screens::speaker_stage stage;
            stage.area = {8, 5, 70, 60};
            stage.across = 70;
            stage.in_entries = entries;
            for (int tick = 0; tick < 24; tick += 4) {
                r.clear(0, 5);
                talker.draw(r, {}, 8, 5, {}, &stage);
                expect_same(r, (entries ? "entries, tick " : "tick ") + std::to_string(tick));
                for (int i = 0; i < 4; ++i)
                    talker.step();
            }
        }
}

TEST_F(gpu_frame, a_sprite_in_full_colour_with_a_soft_shadow_comes_out_as_in_software) {
    // (A solid middle, edges that thin out and a black shadow of a quarter and less, dyed or not,
    // turned about and at other scales, over a floor of the palette and over one in full colour.)
    games::animation::sprite_sheet sheet;
    games::animation::sprite_frame f;
    f.w = 12, f.h = 10, f.origin_x = 6, f.origin_y = 8, f.part_x = 1, f.part_y = 2;
    f.picture.width = 10, f.picture.height = 7;
    f.picture.format = content::pixel_format::rgba8;
    f.dye_mask.width = 10, f.dye_mask.height = 7;
    for (int y = 0; y < 7; ++y)
        for (int x = 0; x < 10; ++x) {
            const bool solid = x > 2 && x < 7 && y < 5;
            const int a = solid ? 255 : y >= 5 ? 64 - 6 * std::abs(x - 5) : 25 * x;
            for (const int v : {solid ? 40 * x % 256 : 0, solid ? 200 : 0, solid ? 30 * y : 0, a})
                f.picture.pixels.push_back(static_cast<std::uint8_t>(v));
            f.dye_mask.pixels.push_back(static_cast<std::uint8_t>(solid && x < 5 ? 40 + y : 0));
        }
    sheet.frames.push_back(f);
    auto dye = games::screens::sprite_dye::none();
    for (int i = 40; i < 50; ++i)
        dye.table[static_cast<std::size_t>(i)] = static_cast<color_index>(i + 100);
    for (const int k : {1, 2}) {
        SCOPED_TRACE(k);
        two_plane_renderer r(k, space_of(60, 40));
        r.set_palette(0, ramp());
        r.clear(0, 90);
        r.draw_sprite({}, 0, 20, rgba_picture(60, 20, {90, 120, 60, 255}));
        games::screens::sprite_pictures kept;
        for (int row = 0; row < 2; ++row) {
            const int y = 14 + 20 * row;
            games::screens::draw_sprite_frame(r, {}, 8, y, sheet, 0, false, nullptr, {}, &kept);
            games::screens::draw_sprite_frame(r, {}, 24, y, sheet, 0, true, &dye, {}, &kept);
            games::screens::draw_sprite_frame(r, {}, 28, y, sheet, 0, false, &dye, {3, 2}, &kept);
        }
        expect_same(r, "full colour");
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
            const int what = pick(14);
            const rect area{pick(w) - 1, pick(h) - 1, 1 + pick(8), 1 + pick(6)};
            const auto c = static_cast<color_index>(pick(256));
            const auto shade = colour();
            // (A third of the words and shapes are in colours of their own.)
            const ink drawn = shade[1] % 3 == 0 ? ink(content::rgb{shade[0], c, shade[2]}) : ink(c);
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
                r.fill_rect({}, {drawn}, area);
                break;
            case 2:
                r.line({}, {drawn}, area.x, area.y, area.x + area.w, area.y + area.h);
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
                r.replace_color({}, area, drawn, static_cast<color_index>(c + 1));
                break;
            case 8:
                if (pick(6) == 0) {
                    const content::rgb one{c, 3, 4};
                    r.set_palette(c, std::span<const content::rgb>(&one, 1));
                }
                break;
            case 9:
                if (pick(40) == 0)
                    r.clear(0, drawn);
                break;
            case 10: {
                // The screen shaken, whatever it holds by then.
                const int dx = pick(7) - 3, dy = pick(7) - 3;
                if (pick(3) == 0)
                    r.shift_screen(w, h, dx, dy);
                break;
            }
            case 11: {
                view v;
                v.origin_x = area.x, v.origin_y = area.y;
                v.max_x = area.w, v.max_y = area.h;
                if (!r.keep_effect(v, {drawn}, 1, 1, 1, 1, false))
                    r.plot(v, {drawn}, 1, 1);
                break;
            }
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

TEST_F(gpu_frame, a_shaken_frame_keeps_its_layers_and_comes_out_as_the_software_executor_makes_it) {
    const int w = 30, h = 20, k = 3;
    for (const auto& [dx, dy] : std::vector<std::pair<int, int>>{{3, -2}, {-4, 0}, {0, 5}}) {
        SCOPED_TRACE(std::to_string(dx) + "," + std::to_string(dy));
        two_plane_renderer r(k, space_of(w, h));
        r.set_layers_kept(true);
        r.set_palette(0, ramp());
        r.clear(0, 0);
        // The world's brushes: a row of units, its stroke from the first's middle to the last's.
        world_brushes world;
        world.units = {0, 0, w, h};
        world.open.assign(static_cast<std::size_t>(w * h), 1);
        world.colours.assign(static_cast<std::size_t>(w * h), 0);
        for (int x = 4; x <= 20; ++x)
            world.colours[static_cast<std::size_t>(8 * w + x)] = 77;
        world.strokes.add({0, 0, w, h}, {4.5f, 8.5f, 20.5f, 8.5f, 77});
        r.keep_world(world);
        mesh_layer layer;
        layer.start(w * k, h * k);
        layer.add(dots({{10, 10}, {11, 10}, {w * k - 2, h * k - 2}, {1, 1}}, {200, 100, 50, 255}));
        r.place_layer({}, 0, 0, w, h, layer);
        ASSERT_TRUE(r.keep_effect({}, {99}, 6, 12, 6, 12, false));
        r.fill_rect({}, {5}, {0, 15, w, 3});
        r.shift_screen(w, h, dx, dy);
        r.fill_rect({}, {6}, {2, 2, 3, 3}); // (drawn after: not moved)
        const auto f = r.describe_frame();
        ASSERT_NE(f.meshes, nullptr) << "nothing was drawn early";
        ASSERT_NE(f.world, nullptr);
        ASSERT_NE(f.effects, nullptr);
        expect_same(r, "shaken");
    }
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

/// Where the picture `p` lands on a target `tw` x `th`, in the shape `shape` (its own where 0).
platform::shown_rect placed(const content::image& p, int tw, int th, platform::picture_size shape) {
    return platform::letterbox(tw, th, shape.width > 0 ? shape.width : p.width,
                               shape.height > 0 ? shape.height : p.height);
}

/// The picture `p` (W x H) shown on a target `tw` x `th` as SDL's renderer shows it with letterbox
/// presentation and the nearest pixel: black bars, the picture's pixel under each target pixel's
/// centre (placed in the shape `shape`, its own where 0, and stretched to it).
content::image nearest_shown(const content::image& p, int tw, int th,
                             platform::picture_size shape = {}) {
    content::image out = rgba_picture(tw, th, {0, 0, 0, 255});
    const auto r = placed(p, tw, th, shape);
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

/// How a target `shown` differs from the picture `p` shown on it at the nearest pixel.
struct nearest_difference {
    std::size_t ties = 0;  ///< target pixels whose centre lies on an edge between two pixels of `p`
    std::size_t wrong = 0; ///< pixels that are not the one under their centre (nor, of a tie,
                           ///< either of the two the edge is between)
    int first_x = 0, first_y = 0; ///< the first of them
};

/// Compares `shown` with `p` at the nearest pixel, exactly: a target pixel shows the picture's
/// pixel under its centre and no other. Only where the centre lies on an edge between two of the
/// picture's pixels (to a thousandth of one), or on the edge of the bars, may it be either of the
/// two: there the device's own rounding of the place decides,
/// and devices differ (lavapipe and Intel's GPUs do).
nearest_difference compare_nearest(const content::image& shown, const content::image& p) {
    nearest_difference d;
    const auto r = placed(p, shown.width, shown.height, {});
    // (The one or two of the picture's columns or rows the target's pixel `at` may show, and
    // whether there are two; one outside the picture is the bars.)
    struct choice {
        int from, to;
    };
    const auto choose = [](int at, float start, float length, int across) {
        const double place = (at + 0.5 - double{start}) * across / double{length};
        const double edge = std::round(place);
        if (std::fabs(place - edge) < 0.001)
            return choice{static_cast<int>(edge) - 1, static_cast<int>(edge)};
        const int one = static_cast<int>(std::floor(place));
        return choice{one, one};
    };
    for (int y = 0; y < shown.height; ++y) {
        const auto rows = choose(y, r.y, r.h, p.height);
        for (int x = 0; x < shown.width; ++x) {
            const auto columns = choose(x, r.x, r.w, p.width);
            const auto* got =
                &shown.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(shown.width) +
                               static_cast<std::size_t>(x)) *
                              4];
            bool right = false;
            for (int sy = rows.from; sy <= rows.to; ++sy)
                for (int sx = columns.from; sx <= columns.to; ++sx) {
                    static constexpr std::array<std::uint8_t, 4> bar{0, 0, 0, 255};
                    const bool in = sx >= 0 && sy >= 0 && sx < p.width && sy < p.height;
                    const auto* wanted = in ? &p.pixels[(static_cast<std::size_t>(sy) *
                                                             static_cast<std::size_t>(p.width) +
                                                         static_cast<std::size_t>(sx)) *
                                                        4]
                                            : bar.data();
                    right = right || std::memcmp(got, wanted, 4) == 0;
                }
            d.ties += rows.from != rows.to || columns.from != columns.to ? 1 : 0;
            if (!right && d.wrong++ == 0) {
                d.first_x = x;
                d.first_y = y;
            }
        }
    }
    return d;
}

/// The same with a linear filter (each target pixel the mean of the four picture pixels round its
/// centre, by distance; edges clamped); or, with `sharp`, sharp-bilinear (the place on the
/// picture moved to its pixel's centre but within the seam a whole-number scale leaves, as
/// sharp.frag does).
content::image linear_shown(const content::image& p, int tw, int th,
                            platform::picture_size shape = {}, bool sharp = false) {
    content::image out = rgba_picture(tw, th, {0, 0, 0, 255});
    const auto r = placed(p, tw, th, shape);
    const float pre_x = platform::sharp_prescale(r.w, p.width);
    const float pre_y = platform::sharp_prescale(r.h, p.height);
    const auto seam = [](float texel, float prescale) {
        const float floored = std::floor(texel);
        const float centre = texel - floored - 0.5f;
        const float region = 0.5f - 0.5f / prescale;
        return floored + (centre - std::clamp(centre, -region, region)) * prescale + 0.5f;
    };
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
            float tx = u * static_cast<float>(p.width), ty = v * static_cast<float>(p.height);
            if (sharp) {
                tx = seam(tx, pre_x);
                ty = seam(ty, pre_y);
            }
            const float fx = tx - 0.5f;
            const float fy = ty - 0.5f;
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
        const auto shown = g->show(tw, th, platform::picture_scaling::nearest);
        ASSERT_FALSE(shown.pixels.empty()) << g->error;
        const auto near = compare_nearest(shown, picture);
        EXPECT_EQ(near.wrong, 0u) << "the first at " << near.first_x << "," << near.first_y;
        if (tw == 128 && th == 80) {
            EXPECT_EQ(near.ties, 0u);
        }
        const auto smooth = g->show(tw, th, platform::picture_scaling::linear);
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
    const auto shown = g->show(w, h, platform::picture_scaling::nearest, overlay, top);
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

/// A picture of 320 x 200 palette indices as the original games' renderer tells it: every pixel
/// another index, so that a pixel taken from the wrong place shows.
frame original_frame(indexed_renderer& r, int shift = 0) {
    r.begin_frame(space_of(320, 200));
    r.set_palette(0, ramp(shift));
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 320; ++x)
            r.plot({}, {static_cast<color_index>((x * 7 + y * 13 + shift) & 0xFF)}, x, y);
    return r.describe_frame();
}

/// The picture `p` as the window's renderer shows it on the default path (SDL's software renderer,
/// as the launcher sets it: letterboxed in the logical size `shape`, its own where 0, the texture
/// stretched over it, the nearest pixel), on a window `w` x `h`; read back as RGBA.
content::image renderer_shown(const content::image& p, int w, int h,
                              platform::picture_size shape = {}) {
    content::image out;
    SDL_Window* window = SDL_CreateWindow("default path", w, h, 0);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, SDL_SOFTWARE_RENDERER) : nullptr;
    SDL_Texture* texture = renderer
                               ? SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                                                   SDL_TEXTUREACCESS_STREAMING, p.width, p.height)
                               : nullptr;
    if (texture && SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST) &&
        SDL_SetRenderLogicalPresentation(renderer, shape.width > 0 ? shape.width : p.width,
                                         shape.height > 0 ? shape.height : p.height,
                                         SDL_LOGICAL_PRESENTATION_LETTERBOX) &&
        platform::write_frame(texture, p)) {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        SDL_RenderTexture(renderer, texture, nullptr, nullptr);
        // (Read in the window's own pixels, the bars too: with the logical size it reads only
        // what lies inside them.)
        SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
        if (SDL_Surface* read = SDL_RenderReadPixels(renderer, nullptr)) {
            if (SDL_Surface* rgba = SDL_ConvertSurface(read, SDL_PIXELFORMAT_RGBA32)) {
                out = rgba_picture(rgba->w, rgba->h, {0, 0, 0, 255});
                for (int y = 0; y < rgba->h; ++y)
                    std::memcpy(&out.pixels[static_cast<std::size_t>(y) *
                                            static_cast<std::size_t>(rgba->w) * 4],
                                static_cast<const std::uint8_t*>(rgba->pixels) +
                                    static_cast<std::size_t>(y) *
                                        static_cast<std::size_t>(rgba->pitch),
                                static_cast<std::size_t>(rgba->w) * 4);
                SDL_DestroySurface(rgba);
            }
            SDL_DestroySurface(read);
        }
    }
    if (texture)
        SDL_DestroyTexture(texture);
    if (renderer)
        SDL_DestroyRenderer(renderer);
    if (window)
        SDL_DestroyWindow(window);
    return out;
}

/// How many pixels of two pictures of a size are the same in every channel.
std::size_t same_pixels(const content::image& a, const content::image& b) {
    std::size_t same = 0;
    for (std::size_t i = 0; i + 3 < a.pixels.size() && i + 3 < b.pixels.size(); i += 4)
        same += std::memcmp(&a.pixels[i], &b.pixels[i], 4) == 0 ? 1 : 0;
    return same;
}

} // namespace

TEST_F(gpu_frame, an_original_picture_shown_at_nearest_is_the_default_paths_picture) {
    // The original games' 320 x 200 picture of indices: made with its palette looked up on the
    // GPU, byte for byte the picture the default path shows (nothing is blended), and shown on the
    // window as the window's own renderer shows it there.
    indexed_renderer r;
    const auto f = original_frame(r);
    ASSERT_NE(f.picture, nullptr);
    ASSERT_EQ(f.picture->format, content::pixel_format::indexed8);
    const auto made = g->make(f);
    ASSERT_FALSE(made.pixels.empty()) << g->error;
    EXPECT_TRUE(g->executor().sent().palettes);
    EXPECT_EQ(g->executor().sent().blends, 0u);
    const auto truth = content::to_rgba(*f.picture);
    ASSERT_TRUE(truth) << truth.error().message;
    const auto d = test::compare_frame_pictures(made, *truth, {});
    EXPECT_TRUE(d.ok()) << d.told();
    // Whole multiples (the launcher's windows), a shape with bars, and odd sizes.
    for (const auto& [asked_w, asked_h] :
         {std::array{320, 200}, std::array{960, 600}, std::array{640, 400}, std::array{1280, 800},
          std::array{1001, 563}, std::array{500, 700}}) {
        SCOPED_TRACE(std::to_string(asked_w) + "x" + std::to_string(asked_h));
        // (The video driver may make a window of another size than asked: the executor shows the
        // picture on a target of the size the window's renderer had.)
        const auto default_path = renderer_shown(*truth, asked_w, asked_h);
        ASSERT_GT(default_path.width, 0) << SDL_GetError();
        const int w = default_path.width, h = default_path.height;
        SCOPED_TRACE("made " + std::to_string(w) + "x" + std::to_string(h));
        const auto shown = g->show(w, h, platform::picture_scaling::nearest);
        ASSERT_FALSE(shown.pixels.empty()) << g->error;
        const auto same = test::compare_pictures(shown, default_path, 0);
        ASSERT_TRUE(same.same_size);
        // (Whole multiples of the picture, and its shape with bars at a whole multiple, are the
        // same pixel for pixel. Between multiples SDL's software renderer steps through the
        // picture its own way, not from each pixel's centre: there the executor is held to the
        // centre's pixel, as SDL's GPU renderer takes it.)
        const auto r = platform::letterbox(w, h, 320, 200);
        if (r.w == std::floor(r.w / 320.0f) * 320.0f && r.h == std::floor(r.h / 200.0f) * 200.0f) {
            EXPECT_EQ(same.beyond, 0u) << "worst " << same.worst;
        } else {
            // (At 1001 x 563 the picture is 900 wide from a half pixel, and one column in 45 has
            // its centres on an edge between two of the picture's: either of the two is right.)
            const auto centre = compare_nearest(shown, *truth);
            EXPECT_EQ(centre.wrong, 0u)
                << "the first at " << centre.first_x << "," << centre.first_y;
            EXPECT_LT(centre.ties, static_cast<std::size_t>(w) * static_cast<std::size_t>(h) / 20);
        }
    }
}

TEST_F(gpu_frame, sharp_bilinear_takes_whole_pixels_and_blends_only_the_seams_between_them) {
    indexed_renderer r;
    const auto f = original_frame(r, 5);
    const auto picture = g->make(f);
    ASSERT_FALSE(picture.pixels.empty()) << g->error;
    // At a whole multiple it is the nearest pixel.
    for (const auto& [w, h] : {std::array{960, 600}, std::array{640, 400}}) {
        const auto sharp = g->show(w, h, platform::picture_scaling::sharp);
        ASSERT_FALSE(sharp.pixels.empty()) << g->error;
        const auto near = test::compare_pictures(sharp, nearest_shown(picture, w, h), 0);
        EXPECT_EQ(near.beyond, 0u) << w << "x" << h << ": worst " << near.worst;
    }
    // Between multiples, as the reference works it out; most pixels the nearest one's, where the
    // linear filter blends almost all of them.
    for (const auto& [w, h] :
         {std::array{1000, 625}, std::array{1001, 563}, std::array{700, 500}}) {
        SCOPED_TRACE(std::to_string(w) + "x" + std::to_string(h));
        const auto sharp = g->show(w, h, platform::picture_scaling::sharp);
        ASSERT_FALSE(sharp.pixels.empty()) << g->error;
        const auto d = test::compare_pictures(sharp, linear_shown(picture, w, h, {}, true), 2);
        EXPECT_GE(d.within(), 0.995) << d.beyond << " pixels differ, worst " << d.worst;
        const auto linear = g->show(w, h, platform::picture_scaling::linear);
        const auto nearest = nearest_shown(picture, w, h);
        const auto pixels = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
        const auto sharp_same = same_pixels(sharp, nearest);
        EXPECT_GT(sharp_same, pixels / 4);
        EXPECT_LT(same_pixels(linear, nearest) * 2, sharp_same);
    }
}

TEST_F(gpu_frame, an_original_picture_with_its_aspect_corrected_is_shown_four_by_three) {
    indexed_renderer r;
    const auto f = original_frame(r, 9);
    const auto picture = g->make(f);
    ASSERT_FALSE(picture.pixels.empty()) << g->error;
    const auto shape = platform::shown_shape(320, 200, true);
    ASSERT_EQ(shape, (platform::picture_size{320, 240}));
    const auto pixel = [](const content::image& i, int x, int y) {
        const auto* p = &i.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(i.width) +
                                   static_cast<std::size_t>(x)) *
                                  4];
        return std::array<int, 3>{p[0], p[1], p[2]};
    };
    // A window of that shape is filled, each of the picture's rows 3.6 of the window's tall, as
    // the window's renderer shows it in that logical size.
    {
        const auto shown = g->show(960, 720, platform::picture_scaling::nearest, {}, 2, shape);
        ASSERT_FALSE(shown.pixels.empty()) << g->error;
        const auto d = test::compare_pictures(shown, nearest_shown(picture, 960, 720, shape), 0);
        EXPECT_GE(d.within(), 0.995) << d.beyond << " pixels differ";
        const auto default_path = renderer_shown(picture, 960, 720, shape);
        ASSERT_EQ(default_path.width, 960) << SDL_GetError();
        const auto same = test::compare_pictures(shown, default_path, 0);
        EXPECT_GE(same.within(), 0.99) << same.beyond << " pixels differ";
        EXPECT_EQ(pixel(shown, 0, 0), pixel(picture, 0, 0));
        EXPECT_EQ(pixel(shown, 959, 719), pixel(picture, 319, 199));
        EXPECT_EQ(pixel(shown, 0, 3), pixel(picture, 0, 0));
        EXPECT_EQ(pixel(shown, 0, 4), pixel(picture, 0, 1));
        // Sharp-bilinear in that shape: whole pixels across, seams blended down.
        const auto sharp = g->show(960, 720, platform::picture_scaling::sharp, {}, 2, shape);
        const auto s =
            test::compare_pictures(sharp, linear_shown(picture, 960, 720, shape, true), 2);
        EXPECT_GE(s.within(), 0.995) << s.beyond << " pixels differ, worst " << s.worst;
    }
    // On a window of the picture's own shape: bars at the sides, the picture 800 wide.
    {
        const auto shown = g->show(960, 600, platform::picture_scaling::nearest, {}, 2, shape);
        ASSERT_FALSE(shown.pixels.empty()) << g->error;
        EXPECT_EQ(pixel(shown, 40, 300), (std::array<int, 3>{0, 0, 0}));
        EXPECT_EQ(pixel(shown, 919, 300), (std::array<int, 3>{0, 0, 0}));
        EXPECT_EQ(pixel(shown, 80, 0), pixel(picture, 0, 0));
        EXPECT_EQ(pixel(shown, 879, 599), pixel(picture, 319, 199));
        // Its own shape (the aspect not corrected) fills it.
        const auto own = g->show(960, 600, platform::picture_scaling::nearest);
        EXPECT_EQ(pixel(own, 0, 300), pixel(picture, 0, 100));
    }
    // A picture of any other size keeps its shape.
    EXPECT_EQ(platform::shown_shape(1920, 1080, true), (platform::picture_size{1920, 1080}));
    EXPECT_EQ(platform::shown_shape(640, 400, true), (platform::picture_size{640, 400}));
    // (But not where it is the 320 x 200 game's own, two pixels a unit.)
    EXPECT_EQ(platform::shown_shape(640, 400, true, {320, 200}),
              (platform::picture_size{640, 480}));
    EXPECT_EQ(platform::shown_shape(1600, 1000, true, {320, 200}),
              (platform::picture_size{1600, 1200}));
    EXPECT_EQ(platform::shown_shape(1600, 1000, false, {320, 200}),
              (platform::picture_size{1600, 1000}));
    EXPECT_EQ(platform::shown_shape(640, 480, true, {320, 200}),
              (platform::picture_size{640, 480}));
    EXPECT_EQ(platform::shown_shape(320, 200, false), (platform::picture_size{320, 200}));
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
/// a body's fade does). The layer is of `samples` samples a pixel.
void draw_mesh_scene(two_plane_renderer& r, mesh_layer& layer,
                     games::present::model_painter& painter, int k, bool mask = false,
                     int samples = 1) {
    const int w = 64, h = 40;
    r.set_layers_kept(true);
    r.set_palette(0, ramp());
    r.clear(0, 3);
    r.fill_rect({}, {90}, {0, 0, 32, 40});
    r.draw_sprite({}, 32, 0, rgba_picture(32, 40, {40, 50, 60, 255}));
    std::vector<std::uint8_t> indexed(static_cast<std::size_t>(w) * h, 0);
    layer.start(w * k, h * k, samples);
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
    auto painter = games::present::make_gpu_painter(scene.source(), g->painters_gpu());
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

TEST_F(gpu_frame, a_layer_of_several_samples_is_drawn_and_averaged_on_the_gpu_as_in_software) {
    // The layer smoothed by 4 and 8 samples a pixel: made by the executor in its own command
    // buffer, by the painters' GPU with one picture read back, by that a sample at a time, and by
    // the software painter. The meshes are the same in all the GPU's, the glows within 3 a channel,
    // and so is all of it of the software painter's.
    const mesh_scene scene;
    auto painter = games::present::make_gpu_painter(scene.source(), g->painters_gpu());
    auto in_software = games::present::make_software_painter(scene.source());
    for (const int k : {1, 2})
        for (const int samples : {4, 8}) {
            SCOPED_TRACE(k);
            SCOPED_TRACE(samples);
            two_plane_renderer r(k, space_of(64, 40)), soft(k, space_of(64, 40));
            mesh_layer layer, soft_layer;
            draw_mesh_scene(r, layer, *painter, k, false, samples);
            draw_mesh_scene(soft, soft_layer, *in_software, k, false, samples);
            const auto f = r.describe_frame();
            ASSERT_NE(f.meshes, nullptr);
            ASSERT_EQ(f.meshes->passes().size(), 2u * static_cast<std::size_t>(samples));
            ASSERT_TRUE(f.meshes->all_on_gpu());
            const auto glows = test::glow_pixels(f);
            core::stages_begin();
            const auto made = g->make(f);
            EXPECT_EQ(core::stages_end().read_back, 0u);
            ASSERT_FALSE(made.pixels.empty()) << g->error;
            const auto& sent = g->executor().sent();
            EXPECT_TRUE(sent.layer_drawn);
            const auto loose = loosely(sent.blended_at, glows);
            core::stages_begin();
            const auto read = software(f);
            EXPECT_EQ(core::stages_end().read_back, 64u * 40u * 4u * static_cast<unsigned>(k * k))
                << "one picture of the layer, whatever the samples";
            const auto d = test::compare_frame_pictures(made, read, loose, 3);
            EXPECT_TRUE(d.ok()) << d.told();
            // (The software painter's: a device may round a lit face's colour its own way.)
            const auto painted = software(soft.describe_frame());
            ASSERT_EQ(painted.pixels.size(), made.pixels.size());
            int worst = 0;
            for (std::size_t i = 0; i < made.pixels.size(); ++i)
                worst = std::max(worst, std::abs(int{made.pixels[i]} - int{painted.pixels[i]}));
            EXPECT_LE(worst, 3);
            // A device that cannot add the samples up: each is read back, and the mean made here.
            layer.draw_whole_with([](const mesh_layer&, std::uint8_t*) { return false; });
            const auto each = test::compare_frame_pictures(made, software(f), loose, 3);
            EXPECT_TRUE(each.ok()) << each.told();
            // (And it is smoothed: a layer of one sample is another picture.)
            two_plane_renderer plain(k, space_of(64, 40));
            mesh_layer plain_layer;
            draw_mesh_scene(plain, plain_layer, *painter, k);
            EXPECT_FALSE(
                test::compare_frame_pictures(made, software(plain.describe_frame()), loose, 3)
                    .ok());
        }
}

TEST_F(gpu_frame, a_rooms_particles_are_drawn_by_the_card_and_send_no_rows_of_the_picture) {
    // Marks with no mesh under them (games/wide/room/room_particles.h), put in between what is
    // behind them and what is in front: as in software, and as they move only they are sent.
    const int w = 96, h = 60, k = 2;
    const rect reach{10, 5, 60, 40};
    const auto marks = [](int at) {
        std::vector<gpu_particle> out;
        for (int i = 0; i < 12; ++i) {
            gpu_particle p;
            p.from = p.to = {static_cast<float>(8 + 8 * i + at), static_cast<float>(12 + 5 * i)};
            p.radius = 2.5f + static_cast<float>(i % 3) * 3;
            p.shape = static_cast<particle_shape>(i % 3 == 1 ? 0 : i % 3);
            p.rgba = {230, 220, 200, static_cast<std::uint8_t>(80 + 10 * i)};
            out.push_back(p);
        }
        return out;
    };
    two_plane_renderer r(k, space_of(w, h));
    r.set_layers_kept(true);
    mesh_layer layer;
    const auto draw = [&](int at) {
        r.set_palette(0, ramp());
        r.clear(0, 3);
        r.draw_sprite({}, 0, 0, rgba_picture(w, h, {40, 50, 60, 255}));
        // (Two depth lines: the farther is drawn at once, the nearer kept for the card.)
        games::room::put_marks(layer, reach, k, marks(3));
        r.place_layer({}, reach.x, reach.y, reach.w, reach.h, layer);
        r.fill_rect({}, {9}, {30, 0, 6, h});
        games::room::put_marks(layer, reach, k, marks(at));
        r.place_layer({}, reach.x, reach.y, reach.w, reach.h, layer);
        r.fill_rect({}, {17}, {50, 0, 6, h});
    };
    for (int at = 0; at < 3; ++at) {
        SCOPED_TRACE(at);
        draw(at);
        const auto f = r.describe_frame();
        const auto made = g->make(f), painted = software(f);
        ASSERT_FALSE(made.pixels.empty()) << g->error;
        ASSERT_EQ(made.pixels.size(), painted.pixels.size());
        int most = 0;
        for (std::size_t i = 0; i < made.pixels.size(); ++i)
            most = std::max(most, std::abs(int{made.pixels[i]} - int{painted.pixels[i]}));
        EXPECT_LE(most, 3);
        EXPECT_TRUE(g->executor().sent().layer_drawn);
        EXPECT_EQ(g->executor().sent().particles, 12u);
        for (std::size_t p = 0; at > 0 && p < platform::frame_plane_count; ++p)
            EXPECT_EQ(g->executor().sent().rows[p], 0) << "plane " << p;
    }
}

TEST_F(gpu_frame, a_room_over_a_backdrop_in_full_colour_comes_out_in_the_pictures_own_colours) {
    for (const int k : {1, 2, 3}) {
        SCOPED_TRACE(k);
        test_rooms::full_colour_room room(k, true);
        two_plane_renderer r(k, test_rooms::room_space);
        r.set_layers_kept(true);
        room.draw(r, 2);
        const auto f = r.describe_frame();
        const auto made = g->make(f);
        ASSERT_FALSE(made.pixels.empty()) << g->error;
        EXPECT_EQ(test::told_difference(made, software(f)), "the same");
        int wrong = 0;
        for (int y = 0; y < made.height; ++y)
            for (int x = 0; x < made.width; ++x) {
                const auto wanted = test_rooms::room_colour_at(x / k, y / k);
                const auto* at = &made.pixels[static_cast<std::size_t>(y * made.width + x) * 4];
                wrong += !std::equal(wanted.begin(), wanted.end(), at);
            }
        EXPECT_EQ(wrong, 0);
    }
    // (With particles over it, drawn by the card: as in software, to what the blending rounds.)
    test_rooms::full_colour_room room(2, true, true);
    two_plane_renderer r(2, test_rooms::room_space);
    r.set_layers_kept(true);
    room.draw(r, 60);
    const auto f = r.describe_frame();
    const auto made = g->make(f);
    ASSERT_FALSE(made.pixels.empty()) << g->error;
    EXPECT_GT(g->executor().sent().particles, 0u);
    EXPECT_LE(test::compare_pictures(made, software(f), 3).worst, 3);
}

TEST_F(gpu_frame, particles_are_drawn_once_over_the_meshes_and_half_clear_over_what_is_under) {
    // Particles over a square and over the frame under it, one half hidden behind the square: made
    // by the executor in its own command buffer, by the painters' read back, and by the software
    // painter, with one sample a pixel and four.
    mesh_scene scene;
    scene.models.resize(1);
    auto painter = games::present::make_gpu_painter(scene.source(), g->painters_gpu());
    auto in_software = games::present::make_software_painter(scene.source());
    const int w = 64, h = 40, k = 4;
    const auto pixel = [](const content::image& picture, int x, int y) {
        const auto* p = &picture.pixels[static_cast<std::size_t>(y * picture.width + x) * 4];
        return std::array<int, 3>{p[0], p[1], p[2]};
    };
    auto view = test::straight_view(w, h);
    const auto speck = [&view](double x, double ahead, std::uint8_t clear) {
        games::present::view_particle p;
        p.at = p.tail = {x, 0, -ahead};
        p.radius = 3;
        p.rgba = {250, 240, 10, clear};
        view.particles.push_back(p);
    };
    const auto draw = [&](two_plane_renderer& r, mesh_layer& layer,
                          games::present::model_painter& with, int samples) {
        r.set_layers_kept(true);
        r.set_palette(0, ramp());
        r.clear(0, 3);
        r.draw_sprite({}, 0, 0, rgba_picture(w, h, {40, 50, 60, 255}));
        std::vector<std::uint8_t> indexed(static_cast<std::size_t>(w) * h, 0);
        layer.start(w * k, h * k, samples);
        games::present::paint_target t;
        t.pixels = indexed.data();
        t.pitch = w;
        t.rgba = layer.pixels();
        t.width = w * k;
        t.height = h * k;
        t.per_unit = k;
        t.layer = &layer;
        with.begin(view, t);
        with.draw(placed(0, 0, 400, 0));
        with.end();
        auto corner = test::straight_view(w, h);
        corner.window = {44, 2, 61, 15, 52, 8};
        with.begin(corner, t);
        with.draw(placed(0, 0, 400, 0));
        with.end();
        r.place_layer({}, 0, 0, w, h, layer);
    };
    for (const int samples : {1, 4}) {
        SCOPED_TRACE(samples);
        view.particles.clear();
        const auto frame_of = [&](games::present::model_painter& with, bool executor) {
            two_plane_renderer r(k, space_of(w, h));
            mesh_layer layer;
            draw(r, layer, with, samples);
            const auto f = r.describe_frame();
            return executor ? g->make(f) : software(f);
        };
        const auto bare = frame_of(*painter, true);
        ASSERT_FALSE(bare.pixels.empty()) << g->error;
        EXPECT_EQ(g->executor().sent().particles, 0u);
        speck(0, 200, 128);   // (over the square)
        speck(-42, 200, 128); // (over the frame alone)
        speck(20, 600, 255);  // (behind the square's edge)
        const auto made = frame_of(*painter, true);
        EXPECT_TRUE(g->executor().sent().layer_drawn);
        EXPECT_EQ(g->executor().sent().particles, 3u);
        const auto read = frame_of(*painter, false), painted = frame_of(*in_software, false);
        ASSERT_EQ(made.pixels.size(), painted.pixels.size());
        std::size_t changed = 0, off = 0, off_read = 0;
        for (std::size_t i = 0; i < made.pixels.size(); ++i) {
            changed += made.pixels[i] != bare.pixels[i];
            off += std::abs(int{made.pixels[i]} - int{painted.pixels[i]}) > 4;
            off_read += std::abs(int{made.pixels[i]} - int{read.pixels[i]}) > 3;
        }
        EXPECT_GT(changed, 300u);
        EXPECT_LT(off, 20u);
        // (Right the second time: something was lost while the painters' GPU made what it draws
        // particles with, at the first layer that has any.)
        EXPECT_EQ(off_read, 0u)
            << "on " << g->gpu().name() << ", " << g->gpu().driver_version()
            << "\n  read back: " << test::told_difference(read, made)
            << "\n  drawn and read back again: "
            << test::told_difference(frame_of(*painter, false), made) << "\n  "
            << test::told_blocks(read, made) << "\n  "
            << test::fresh_targets::run(g->gpu().device(), test::fresh_targets_seconds).told();
        const auto over_square = pixel(made, w * k / 2, h * k / 2);
        EXPECT_NEAR(over_square[0], 252, 4);
        EXPECT_NEAR(over_square[1], 120, 4);
        // (The frame's own colour, half through it.)
        const auto marks = [&] {
            games::present::paint_target t;
            t.width = w * k, t.height = h * k, t.per_unit = k;
            return games::present::particle_marks(view, t, 1000);
        }();
        bool seen = false;
        for (const auto& m : marks)
            if (m.from[0] < 60) {
                const auto half =
                    pixel(made, static_cast<int>(m.from[0]), static_cast<int>(m.from[1]));
                EXPECT_NEAR(half[0], (250 + 40) / 2, 3);
                EXPECT_NEAR(half[1], (240 + 50) / 2, 3);
                seen = true;
            }
        EXPECT_TRUE(seen);
    }
}

TEST(gpu_layer, the_first_particles_keep_the_layer_wherever_the_device_puts_what_they_need) {
    // SDL's Vulkan device moves its textures together in memory when it needs more of it and has
    // holes in what it has, at the next submission, one of its own included; with a layer half
    // recorded, what was drawn of it was lost with SDL before 3.4.24. So: the memory filled a
    // texture further each time, holes left in it, and a layer with particles drawn for the first
    // time and again: twice the same picture, wherever the memory runs out.
    test::choose_gpu_drivers();
    mesh_scene scene;
    scene.models.resize(1);
    const int w = 64, h = 40, k = 16;
    auto view = test::straight_view(w, h);
    games::present::view_particle speck;
    speck.at = speck.tail = {0, 0, -200};
    speck.radius = 3;
    speck.rgba = {250, 240, 10, 128};
    view.particles.push_back(speck);
    // (SDL takes 64 MB at a time for textures of this size: it runs out at some number of these.)
    for (int filled = 10; filled < 27; ++filled) {
        auto gpu = platform::open_gpu();
        if (!gpu) {
            if (test::gpu_required())
                FAIL() << "STARSPEED_REQUIRE_GPU=1 and no GPU: " << gpu.error().message;
            GTEST_SKIP() << "no GPU (" << gpu.error().message << ")";
        }
        SDL_GPUDevice* const device = platform::sdl_surface_of(**gpu)->device();
        std::vector<SDL_GPUTexture*> held;
        const auto hold = [&](int width, int height) {
            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
            info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
            info.width = static_cast<std::uint32_t>(width);
            info.height = static_cast<std::uint32_t>(height);
            info.layer_count_or_depth = 1;
            info.num_levels = 1;
            held.push_back(SDL_CreateGPUTexture(device, &info));
        };
        // (Two holes too small for a picture of the layer, of 2.5 MB, with textures kept between.)
        for (int n = 0; n < 4; ++n)
            hold(w * k, 544);
        for (int n = 0; n < filled; ++n)
            hold(w * k, h * k);
        SDL_WaitForGPUIdle(device);
        for (const std::size_t n : {0u, 2u})
            SDL_ReleaseGPUTexture(device, std::exchange(held[n], nullptr));
        const auto drawn = [&] {
            auto painter = games::present::make_gpu_painter(scene.source(), *gpu);
            mesh_layer layer;
            layer.start(w * k, h * k);
            std::vector<std::uint8_t> indexed(static_cast<std::size_t>(w) * h, 0);
            games::present::paint_target t;
            t.pixels = indexed.data();
            t.pitch = w;
            t.rgba = layer.pixels();
            t.width = w * k, t.height = h * k, t.per_unit = k;
            t.layer = &layer;
            painter->begin(view, t);
            painter->draw(placed(0, 0, 400, 0));
            painter->end();
            return layer.picture();
        };
        const auto first = drawn();
        // (Read again before it is drawn again, and kept: what is right is known only then.)
        auto& surface = *platform::sdl_surface_of(**gpu);
        const auto* with = surface.layers_drawn_with();
        ASSERT_NE(with, nullptr);
        std::string error;
        const auto holds = [&](SDL_GPUTexture* texture) {
            auto* cmd = texture ? SDL_AcquireGPUCommandBuffer(device) : nullptr;
            return cmd ? test::read_texture(device, cmd, texture, first.width, first.height, error)
                       : content::image{};
        };
        const auto layer_held = holds(with->texture()), laid_held = holds(with->laid());
        const auto box = with->particles_box();
        const auto again = drawn();
        const auto in_box = [&](const content::image& p) {
            if (p.pixels.size() != again.pixels.size())
                return "not read (" + error + ")";
            std::size_t off = 0;
            for (int y = box.y; y < box.y + box.h; ++y)
                for (int x = box.x; x < box.x + box.w; ++x)
                    off += test::pixel_off(p, again, static_cast<std::size_t>(y * p.width + x));
            return std::to_string(off) + " pixels wrong";
        };
        EXPECT_EQ(test::told_difference(first, again), "the same")
            << "with " << filled << " textures of the layer's size in the device's memory, on "
            << (*gpu)->name() << ", " << (*gpu)->driver_version()
            << "\n  the particles' box: " << box.x << "," << box.y << " of " << box.w << " x "
            << box.h << "; in it, the layer read again: " << in_box(layer_held)
            << ", the picture the particles were laid on: " << in_box(laid_held) << "\n  "
            << test::told_blocks(first, again) << "\n  "
            << test::fresh_targets::run(device, test::fresh_targets_seconds).told();
        for (auto* texture : held)
            if (texture)
                SDL_ReleaseGPUTexture(device, texture);
    }
}

TEST_F(gpu_frame, a_lamps_glow_is_not_laid_on_what_stands_in_front_of_it) {
    // A lamp in sight and a square half as far off beside it, where the glow reaches: the square is
    // all of its own colour, made by the executor and through the painters' read back, one sample a
    // pixel and four, whichever is drawn first; and behind it the lamp does glow.
    mesh_scene scene;
    scene.models.clear();
    scene.models.push_back(test::square(10, {1, 1, 0, 1}));
    scene.models[0].parts[0].lamp = true;
    games::present::glow_each_lamp(scene.models[0]);
    scene.models.push_back(test::square(3, {1, 0, 0, 1}));
    auto painter = games::present::make_gpu_painter(scene.source(), g->painters_gpu());
    const int w = 64, h = 40, k = 4;
    for (const int samples : {1, 4})
        for (const bool lamp_first : {true, false}) {
            int alone = 0;
            for (const int shown : {0, 1}) { // (the square alone, and with the lamp)
                SCOPED_TRACE(samples);
                SCOPED_TRACE(shown);
                two_plane_renderer r(k, space_of(w, h));
                mesh_layer layer;
                r.set_layers_kept(true);
                r.set_palette(0, ramp());
                r.clear(0, 3);
                std::vector<std::uint8_t> indexed(static_cast<std::size_t>(w) * h, 0);
                layer.start(w * k, h * k, samples);
                games::present::paint_target t;
                t.pixels = indexed.data();
                t.pitch = w;
                t.rgba = layer.pixels();
                t.width = w * k, t.height = h * k, t.per_unit = k;
                t.layer = &layer;
                painter->begin(test::straight_view(w, h), t);
                if (shown && lamp_first)
                    painter->draw(placed(0, 0, 300, 0));
                painter->draw(placed(1, 9, 150, 0));
                if (shown && !lamp_first)
                    painter->draw(placed(0, 0, 300, 0));
                painter->end();
                r.place_layer({}, 0, 0, w, h, layer);
                const auto f = r.describe_frame();
                const auto made = g->make(f), read = software(f);
                ASSERT_FALSE(made.pixels.empty()) << g->error;
                for (const auto* of : {&made, &read}) {
                    int red = 0, tinted = 0, glow = 0;
                    for (std::size_t p = 0; p + 3 < of->pixels.size(); p += 4) {
                        const int a = of->pixels[p], b = of->pixels[p + 1];
                        red += a == 255 && b == 0 ? 1 : 0;
                        tinted += a == 255 && b > 0 && b < 200 ? 1 : 0;
                        glow += a > 20 && a < 200 && b > 20 ? 1 : 0;
                    }
                    EXPECT_GT(red, 50);
                    // (Of several samples the square's own edges are mixed with what is behind.)
                    if (samples == 1) {
                        EXPECT_EQ(tinted, 0);
                        EXPECT_EQ(glow > 50, shown == 1) << glow;
                    }
                    if (!shown)
                        alone = red;
                    EXPECT_EQ(red, alone) << "as many pixels wholly the square's as with no lamp";
                }
            }
        }
}

TEST_F(gpu_frame, a_layer_with_a_pass_drawn_on_the_processor_is_drawn_there_and_sent) {
    // A pass the GPU cannot draw (here a mask cutting pixels out, as a body's fade does) has the
    // whole layer drawn on the processor (the GPU's passes read back) and sent as a plane: the
    // picture as the software executor's, the glows too.
    const mesh_scene scene;
    auto painter = games::present::make_gpu_painter(scene.source(), g->painters_gpu());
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
    auto painter = games::present::make_gpu_painter(scene.source(), g->painters_gpu());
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

namespace {

/// The world's brushes of a window of `r`'s screen (`units`), every unit of it open: `strokes`
/// drawn by a GPU, and the colours the processor paints, each stroke's units in its colour (strokes
/// on the units' middles, along a row or a column).
void keep_world_strokes(two_plane_renderer& r, const rect& units,
                        const std::vector<brush_stroke>& strokes) {
    world_brushes w;
    w.units = units;
    w.open.assign(static_cast<std::size_t>(units.w * units.h), 1);
    w.colours.assign(static_cast<std::size_t>(units.w * units.h), 0);
    for (const auto& s : strokes) {
        w.strokes.add(units, s);
        const int x0 = static_cast<int>(std::floor(std::min(s.x0, s.x1)));
        const int x1 = static_cast<int>(std::floor(std::max(s.x0, s.x1)));
        const int y0 = static_cast<int>(std::floor(std::min(s.y0, s.y1)));
        const int y1 = static_cast<int>(std::floor(std::max(s.y0, s.y1)));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                if (x >= units.x && y >= units.y && x < units.x + units.w && y < units.y + units.h)
                    w.colours[static_cast<std::size_t>((y - units.y) * units.w + (x - units.x))] =
                        static_cast<std::uint8_t>(s.colour);
    }
    r.keep_world(w);
}

/// The summed light (red + green + blue) of each column of a picture's row `y`, and their middle.
double middle_of_row(const content::image& p, int y, double& light) {
    double sum = 0, at = 0;
    for (int x = 0; x < p.width; ++x) {
        const auto* c = &p.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(p.width) +
                                   static_cast<std::size_t>(x)) *
                                  4];
        const double l =
            static_cast<double>(c[0]) + static_cast<double>(c[1]) + static_cast<double>(c[2]);
        sum += l;
        at += l * (x + 0.5);
    }
    light = sum;
    return sum > 0 ? at / sum : -1;
}

} // namespace

TEST_F(gpu_frame,
       the_worlds_brushes_on_the_units_middles_come_out_as_the_software_executor_paints) {
    // Dots, a plus, rows and columns of the world's brushes on the units' middles, under a layer of
    // meshes and the over planes (a HUD's box over a star, letters waiting over another): byte for
    // byte the software executor's picture, but for the waiting colours, at 1, 2 and 3 pixels a
    // unit; the strokes alone sent (no plane's rows after the first frame).
    for (const int k : {1, 2, 3}) {
        SCOPED_TRACE(k);
        const int w = 48, h = 30;
        two_plane_renderer r(k, space_of(w, h));
        r.set_layers_kept(true);
        r.set_palette(0, ramp());
        const rect window{4, 3, 36, 22};
        const auto draw = [&](int moved) {
            r.clear(0, 0);
            r.fill_rect({}, {77}, {0, 26, w, 4}); // (a panel under the view)
            keep_world_strokes(r, window,
                               {{10.5f + moved, 6.5f, 10.5f + moved, 6.5f, 200},
                                {20.5f, 10.5f, 20.5f, 10.5f, 201},
                                {19.5f, 10.5f, 19.5f, 10.5f, 202},
                                {21.5f, 10.5f, 21.5f, 10.5f, 202},
                                {20.5f, 9.5f, 20.5f, 9.5f, 202},
                                {20.5f, 11.5f, 20.5f, 11.5f, 202},
                                {6.5f, 18.5f, 16.5f, 18.5f, 203},
                                {30.5f, 4.5f, 30.5f, 20.5f, 204},
                                {38.5f, 12.5f, 41.5f, 12.5f, 205}}); // (cut to the window)
            ASSERT_NE(r.describe_frame().world, nullptr);
            mesh_layer layer;
            layer.start(w * k, h * k);
            layer.add(dots({{20 * k, 10 * k}, {31 * k, 15 * k}}, {255, 0, 0, 255}));
            r.place_layer({}, 0, 0, w, h, layer);
            r.fill_rect({}, {9}, {29, 7, 3, 2});
            r.draw_sprite({}, 5, 17, rgba_picture(4, 3, {0, 255, 255, 90}));
        };
        draw(0);
        expect_same(r, "first");
        EXPECT_TRUE(g->executor().sent().world);
        EXPECT_EQ(g->executor().sent().world_strokes, 9u);
        draw(3);
        expect_same(r, "a star moved");
        const auto& sent = g->executor().sent();
        // (The star moved by its stroke alone: no row of the under planes is sent again.)
        EXPECT_EQ(sent.rows_of(frame_plane::under_index), 0);
        EXPECT_EQ(sent.rows_of(frame_plane::under_marks), 0);
        EXPECT_EQ(sent.rows_of(frame_plane::under_colour), 0);
        EXPECT_LE(sent.bytes, 9u * sizeof(brush_stroke) + 2048u);
    }
}

TEST_F(gpu_frame, a_star_finer_than_a_unit_covers_the_pixels_its_fraction_puts_it_on) {
    // One star, a dot of the world's brushes, at a quarter of a unit more each time across a unit,
    // at 4 pixels a unit: its light moves by a pixel each time, all of it kept; each picture is
    // another; and at the unit's middle it is the software executor's picture.
    const int k = 4, w = 20, h = 8;
    std::vector<content::image> made;
    double first_light = 0;
    for (int quarter = 0; quarter <= 4; ++quarter) {
        SCOPED_TRACE(quarter);
        two_plane_renderer r(k, space_of(w, h));
        r.set_layers_kept(true);
        r.set_palette(0, ramp());
        const content::rgb black{0, 0, 0};
        r.set_palette(0, std::span<const content::rgb>(&black, 1));
        r.clear(0, 0);
        const float x = 8.5f + 0.25f * static_cast<float>(quarter);
        keep_world_strokes(r, {0, 0, w, h}, {{x, 4.5f, x, 4.5f, 255}});
        const auto f = r.describe_frame();
        const auto picture = g->make(f);
        ASSERT_FALSE(picture.pixels.empty()) << g->error;
        if (quarter == 0 || quarter == 4) {
            // (Its units: at 8 and at 9.)
            EXPECT_TRUE(test::compare_frame_pictures(picture, software(f), {}).ok());
        }
        double light = 0;
        const double middle = middle_of_row(picture, 4 * k + 1, light);
        EXPECT_NEAR(middle, x * k, 0.05);
        if (quarter == 0)
            first_light = light;
        EXPECT_NEAR(light, first_light, first_light * 0.02);
        for (const auto& before : made)
            EXPECT_NE(before.pixels, picture.pixels);
        made.push_back(picture);
    }
}

TEST_F(gpu_frame, a_stars_streak_is_drawn_along_its_line_at_the_pictures_pixels) {
    // A streak from one place to another, slanting: every pixel well inside its line is lit in
    // its colour, none farther than half a unit and a pixel from it, both ends lit.
    const int k = 3, w = 40, h = 24;
    two_plane_renderer r(k, space_of(w, h));
    r.set_layers_kept(true);
    r.set_palette(0, ramp());
    const content::rgb black{0, 0, 0};
    r.set_palette(0, std::span<const content::rgb>(&black, 1));
    r.clear(0, 0);
    const brush_stroke streak{5.5f, 5.25f, 30.75f, 15.5f, 180};
    keep_world_strokes(r, {0, 0, w, h}, {streak});
    const auto picture = g->make(r.describe_frame());
    ASSERT_FALSE(picture.pixels.empty()) << g->error;
    const auto shade = ramp()[180];
    const double ax = streak.x0 * k, ay = streak.y0 * k, bx = streak.x1 * k, by = streak.y1 * k;
    const double length = std::hypot(bx - ax, by - ay);
    int inside = 0, lit_inside = 0, stray = 0;
    for (int y = 0; y < h * k; ++y)
        for (int x = 0; x < w * k; ++x) {
            const double px = x + 0.5 - ax, py = y + 0.5 - ay;
            const double along = (px * (bx - ax) + py * (by - ay)) / length;
            const double across = std::abs(px * (by - ay) - py * (bx - ax)) / length;
            const auto* c = &picture.pixels[(static_cast<std::size_t>(y) * (w * k) + x) * 4];
            const bool lit = c[0] != 0 || c[1] != 0 || c[2] != 0;
            if (along > 0 && along < length && across < 0.5 * k - 0.6) {
                ++inside;
                lit_inside += c[0] == shade.r && c[1] == shade.g && c[2] == shade.b ? 1 : 0;
            }
            if (lit && (across > 0.5 * k + 1.0 || along < -0.5 * k - 1.0 ||
                        along > length + 0.5 * k + 1.0))
                ++stray;
        }
    EXPECT_GT(inside, 100);
    EXPECT_EQ(lit_inside, inside);
    EXPECT_EQ(stray, 0);
}

TEST_F(gpu_frame, a_long_slanting_streak_reaches_only_the_pixels_about_its_line) {
    // The pixels the GPU runs a stroke's shader on, counted (every one drawn opaque): for a long
    // streak across the view, the rectangle along and across it, not the square about its ends.
    const int k = 2, w = 160, h = 100;
    two_plane_renderer r(k, space_of(w, h));
    r.set_layers_kept(true);
    r.set_palette(0, ramp());
    const content::rgb black{0, 0, 0};
    r.set_palette(0, std::span<const content::rgb>(&black, 1));
    r.clear(0, 0);
    const brush_stroke streak{3.5f, 4.25f, 150.75f, 92.5f, 180};
    keep_world_strokes(r, {0, 0, w, h}, {streak});
    g->executor().show_stroke_area(true);
    const auto picture = g->make(r.describe_frame());
    g->executor().show_stroke_area(false);
    ASSERT_FALSE(picture.pixels.empty()) << g->error;
    std::size_t reached = 0;
    for (std::size_t i = 0; i < picture.pixels.size(); i += 4)
        reached +=
            picture.pixels[i] != 0 || picture.pixels[i + 1] != 0 || picture.pixels[i + 2] != 0 ? 1
                                                                                               : 0;
    const double length = std::hypot(streak.x1 - streak.x0, streak.y1 - streak.y0) * k;
    // (Its rectangle: as long as the streak and a unit more, as wide as a unit, a pixel more on
    // each side; the square about its ends is some 80 times that here.)
    const double rectangle = (length + k + 2.0) * (k + 2.0);
    const double square = (std::abs(streak.x1 - streak.x0) * k + k + 2.0) *
                          (std::abs(streak.y1 - streak.y0) * k + k + 2.0);
    std::printf("a streak %.0f pixels long reaches %zu pixels (its rectangle %.0f, the square "
                "about its ends %.0f)\n",
                length, reached, rectangle, square);
    EXPECT_GT(static_cast<double>(reached), 0.9 * length * k);
    EXPECT_LT(static_cast<double>(reached), 1.1 * rectangle + 16.0);
    EXPECT_LT(static_cast<double>(reached), square / 20.0);
}

TEST_F(gpu_frame, the_effects_lie_over_the_meshes_and_under_what_is_drawn_after_them) {
    // Effects' dots and rows kept over a layer of meshes (at the units' middles) and a HUD's box
    // and waiting letters over them: the software executor's picture but for the waiting colours;
    // then the same moved by half a unit, drawn there by the GPU, the HUD still over them.
    for (const int k : {1, 2, 3}) {
        SCOPED_TRACE(k);
        const int w = 40, h = 25;
        for (const int shift : {0, 128}) {
            two_plane_renderer r(k, space_of(w, h));
            r.set_layers_kept(true);
            r.set_palette(0, ramp());
            r.clear(0, 3);
            mesh_layer layer;
            layer.start(w * k, h * k);
            std::vector<std::array<int, 2>> at;
            for (int y = 0; y < h * k; y += 2)
                for (int x = 0; x < w * k; x += 3)
                    at.push_back({x, y});
            layer.add(dots(at, {255, 0, 0, 255}));
            r.place_layer({}, 0, 0, w, h, layer);
            view v;
            v.origin_x = 2, v.origin_y = 2, v.max_x = 30, v.max_y = 18, v.clip_lines = true;
            int kept = 0;
            for (int y = 4; y < 9; ++y)
                for (int x = 6; x < 14; ++x)
                    kept += r.keep_effect(v, {140}, x, y, x, y, false, shift, shift) ? 1 : 0;
            kept += r.keep_effect(v, {141}, 3, 12, 20, 12, true, shift, 0) ? 1 : 0;
            kept += r.keep_effect(v, {142}, 25, 1, 25, 16, true, 0, shift) ? 1 : 0;
            EXPECT_EQ(kept, 8 * 5 + 2);
            // (Each row of dots one stroke.)
            r.fill_rect({}, {9}, {9, 7, 4, 4});
            r.draw_sprite({}, 20, 12, rgba_picture(8, 3, {0, 255, 255, 90}));
            // (Once something else is over the layer, an effect is drawn at once.)
            EXPECT_FALSE(r.keep_effect(v, {143}, 1, 1, 1, 1, false));
            const auto f = r.describe_frame();
            ASSERT_NE(f.effects, nullptr);
            EXPECT_EQ(f.effects->strokes.strokes.size(), 5u + 2u);
            if (shift == 0) {
                expect_same(r, "effects");
                EXPECT_EQ(g->executor().sent().effect_strokes, 7u);
                continue;
            }
            const auto truth = software(f);
            const auto made = g->make(f);
            ASSERT_FALSE(made.pixels.empty()) << g->error;
            const auto d = test::compare_frame_pictures(
                made, truth, g->executor().sent().blended_at, 2, test::brush_pixels(f));
            EXPECT_TRUE(d.ok()) << d.told();
            EXPECT_GT(d.brushed_differ, 0u);
            // (The HUD's box over the dots is the HUD's, wherever the dots are.)
            for (int y = 8 * k; y < 10 * k; ++y)
                for (int x = 10 * k; x < 12 * k; ++x) {
                    const auto i = (static_cast<std::size_t>(y) * (w * k) + x) * 4;
                    EXPECT_EQ(made.pixels[i], ramp()[9].r);
                }
        }
    }
}

TEST_F(gpu_frame, a_stroke_in_a_colour_of_its_own_comes_out_as_one_in_an_entry_of_that_colour) {
    // The world's brushes and the effects over a layer, between the units' middles, where the GPU
    // alone draws them so: the same picture to the byte, and none of it read back.
    const int k = 3, w = 40, h = 25;
    const auto picture = [&](bool own) {
        const auto in = [own](color_index entry) { return own ? ink(ramp()[entry]) : ink(entry); };
        two_plane_renderer r(k, space_of(w, h));
        r.set_layers_kept(true);
        r.set_palette(0, ramp());
        r.clear(0, 0);
        keep_world_strokes(
            r, {0, 0, w, h},
            {{5.5f, 5.25f, 30.75f, 15.5f, static_cast<std::uint32_t>(in(180).number())}});
        mesh_layer layer;
        layer.start(w * k, h * k);
        layer.add(dots({{4, 4}, {50, 30}}, {255, 0, 0, 255}));
        r.place_layer({}, 0, 0, w, h, layer);
        view v;
        v.max_x = w - 1, v.max_y = h - 1, v.clip_lines = true;
        EXPECT_TRUE(r.keep_effect(v, {in(140)}, 3, 20, 30, 8, true, 77, 128));
        EXPECT_TRUE(r.keep_effect(v, {in(0)}, 12, 12, 12, 12, false, 128, 0));
        core::stages_begin();
        auto made = g->make(r.describe_frame());
        EXPECT_EQ(core::stages_end().read_back, 0u);
        EXPECT_EQ(g->executor().sent().effect_strokes, 2u);
        return made;
    };
    const auto entries = picture(false), own = picture(true);
    ASSERT_FALSE(entries.pixels.empty()) << g->error;
    EXPECT_EQ(entries.pixels, own.pixels);
}

TEST_F(gpu_frame, the_controls_page_of_small_trade_comes_out_as_in_software_in_both_skins) {
    const auto pack = std::filesystem::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-trade";
    const auto read = [&](const std::string& path) -> std::optional<std::vector<std::uint8_t>> {
        std::ifstream in(pack / path, std::ios::binary);
        if (!in)
            return std::nullopt;
        return std::vector<std::uint8_t>{std::istreambuf_iterator<char>(in),
                                         std::istreambuf_iterator<char>()};
    };
    const auto picture_of = [&](std::string_view name) -> std::shared_ptr<const content::image> {
        const auto bytes = read("pictures/" + std::string(name) + ".png");
        if (!bytes)
            return nullptr;
        auto image = formats::decode_png(*bytes);
        if (!image)
            return nullptr;
        return std::make_shared<const content::image>(std::move(*image));
    };
    content::font font;
    font.first_char = 32, font.glyph_count = 95, font.height = 10, font.fixed_width = 6;
    font.glyphs.assign(95, std::vector<std::uint8_t>(10, 0xF8));
    // (With the colours of its skins in entries of the page's palette, and as they are.)
    for (const bool own : {false, true}) {
        auto setup = games::screens::read_controls_test(read, picture_of, nullptr, {}, own);
        ASSERT_TRUE(setup) << setup.error().message;
        games::screens::controls_test_screen screen(std::move(*setup));
        const auto bindings = games::ui::default_bindings();
        input::input_state in(bindings);
        const games::ui::theme colours;
        two_plane_renderer r(2, screen.layout());
        const auto press = [&](const char* code) {
            games::ui::screen_context ctx{r, in, font, colours};
            in.handle({input::input_event::kind::button, code, true, 0, 0});
            static_cast<void>(screen.update(ctx));
            in.end_tick();
            in.handle({input::input_event::kind::button, code, false, 0, 0});
        };
        for (int skin = 0; skin < 2; ++skin) {
            games::ui::screen_context ctx{r, in, font, colours};
            screen.draw(ctx);
            expect_same(r, "skin " + std::to_string(skin) + (own ? ", own colours" : ", entries"));
            press("key:up");
            press("key:right");
        }
    }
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

TEST(gpu_frame_letterbox, a_point_maps_to_a_picture_shown_four_by_three_as_sdls_renderer_maps_it) {
    // The window's renderer shows the corrected picture in a logical size of 320 x 240 and is told
    // the pointer in those units; the executor's mapping is that, in the picture's pixels.
    test::choose_gpu_drivers();
    ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_VIDEO)) << SDL_GetError();
    SDL_Window* window = SDL_CreateWindow("letterbox", 960, 720, SDL_WINDOW_RESIZABLE);
    ASSERT_NE(window, nullptr) << SDL_GetError();
    SDL_Renderer* renderer = SDL_CreateRenderer(window, SDL_SOFTWARE_RENDERER);
    ASSERT_NE(renderer, nullptr) << SDL_GetError();
    ASSERT_TRUE(
        SDL_SetRenderLogicalPresentation(renderer, 320, 240, SDL_LOGICAL_PRESENTATION_LETTERBOX));
    for (const auto& [ww, wh] : {std::array{960, 720}, std::array{960, 600}, std::array{500, 700},
                                 std::array{1001, 563}}) {
        SDL_SetWindowSize(window, ww, wh);
        SDL_SyncWindow(window);
        SDL_PumpEvents();
        int w = 0, h = 0, ow = 0, oh = 0;
        SDL_GetWindowSize(window, &w, &h);
        SDL_GetRenderOutputSize(renderer, &ow, &oh);
        for (const auto& [x, y] : {std::array{0.0f, 0.0f}, std::array{10.5f, 20.25f},
                                   std::array{static_cast<float>(w) - 1, static_cast<float>(h) - 1},
                                   std::array{static_cast<float>(w) / 2, 3.0f}}) {
            float sx = 0, sy = 0, mx = 0, my = 0;
            ASSERT_TRUE(SDL_RenderCoordinatesFromWindow(renderer, x, y, &sx, &sy));
            platform::window_to_picture(x, y, w, h, ow, oh, 320, 200, mx, my, 320, 240);
            EXPECT_NEAR(mx, sx, 1e-3) << w << "x" << h << " at " << x << "," << y;
            EXPECT_NEAR(my, sy * 200.0f / 240.0f, 1e-3) << w << "x" << h << " at " << x << "," << y;
            float wx = 0, wy = 0;
            platform::picture_to_window(mx, my, w, h, ow, oh, 320, 200, wx, wy, 320, 240);
            EXPECT_NEAR(wx, x, 1e-2);
            EXPECT_NEAR(wy, y, 1e-2);
        }
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    // The whole number sharp-bilinear scales up by first: the largest that fits, at least 1.
    EXPECT_EQ(platform::sharp_prescale(960.0f, 320), 3.0f);
    EXPECT_EQ(platform::sharp_prescale(959.0f, 320), 2.0f);
    EXPECT_EQ(platform::sharp_prescale(100.0f, 320), 1.0f);
    EXPECT_EQ(platform::sharp_prescale(720.0f, 200), 3.0f);
}

namespace {

/// A window asking for the GPU executor (skipped, or failed with STARSPEED_REQUIRE_GPU=1, where
/// there is no GPU).
std::unique_ptr<platform::sdl_platform> executor_window(int w = 64, int h = 40,
                                                        bool four_by_three = false) {
    test::choose_gpu_drivers();
    platform::platform_config config;
    config.four_by_three = four_by_three;
    config.gpu = true;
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

/// The one window there is (the platform's).
SDL_Window* the_window() {
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    SDL_Window* const one = windows && count == 1 ? windows[0] : nullptr;
    SDL_free(windows);
    return one;
}

/// The pointer at pixel (`x`, `y`) of a picture `picture_w` x `picture_h` shown in the shape
/// `shape` (its own where 0) is told there by the window's `poll`, through whichever path shows
/// it (the executor's mapping, or the window's renderer's). The pointer is placed there first;
/// then, as the video drivers the tests run on move no real pointer, the window is sent the
/// motion a pointer over the middle of that pixel makes (at the window's point the picture's
/// pixel is shown at), and exactly one pointer event must come of it, at that pixel.
void expect_pointer_back(platform::sdl_platform& window, int x, int y, int picture_w, int picture_h,
                         platform::picture_size shape = {}) {
    window.place_pointer(x, y);
    std::vector<input::input_event> events;
    window.poll(events);
    for (const auto& e : events) // (a driver that moves the pointer tells it here)
        if (e.type == input::input_event::kind::pointer) {
            EXPECT_EQ(e.x, x);
            EXPECT_EQ(e.y, y);
        }
    SDL_Window* const shown = the_window();
    ASSERT_NE(shown, nullptr);
    SDL_SyncWindow(shown);
    events.clear();
    window.poll(events); // (the window's size taken in, by the renderer too)
    int w = 0, h = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(shown, &w, &h);
    SDL_GetWindowSizeInPixels(shown, &pw, &ph);
    float wx = 0, wy = 0;
    platform::picture_to_window(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, w, h,
                                pw, ph, picture_w, picture_h, wx, wy, shape.width, shape.height);
    SDL_Event motion{};
    motion.type = SDL_EVENT_MOUSE_MOTION;
    motion.motion.windowID = SDL_GetWindowID(shown);
    motion.motion.x = wx;
    motion.motion.y = wy;
    ASSERT_TRUE(SDL_PushEvent(&motion)) << SDL_GetError();
    events.clear();
    window.poll(events);
    int told = 0;
    for (const auto& e : events)
        if (e.type == input::input_event::kind::pointer) {
            ++told;
            EXPECT_EQ(e.x, x) << "window " << w << "x" << h << " at " << wx << "," << wy;
            EXPECT_EQ(e.y, y) << "window " << w << "x" << h << " at " << wx << "," << wy;
        }
    EXPECT_EQ(told, 1) << "the motion must be told as a pointer event";
}

} // namespace

TEST(gpu_frame_window, the_window_is_the_gpus_with_an_unconverted_swapchain_and_shows_frames) {
    auto window = executor_window();
    ASSERT_NE(window, nullptr);
    if (!window->executor_active()) {
        if (test::gpu_required())
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no GPU: " << window->gpu_trouble()
                   << window->executor_trouble();
        GTEST_SKIP() << "no GPU";
    }
    ASSERT_NE(window->gpu(), nullptr);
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
    expect_pointer_back(*window, 100, 60, 320, 200);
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
    EXPECT_EQ(window->gpu(), nullptr);
    EXPECT_TRUE(window->gpu_lost());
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
    auto painter = games::present::make_gpu_painter(scene.source(), window->gpu());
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
    const auto had = window->gpu();
    ASSERT_NE(had, nullptr);
    (void)window->present_frame(f);
    EXPECT_FALSE(window->executor_active());
    EXPECT_NE(window->executor_trouble().find("16385 x 1"), std::string::npos)
        << window->executor_trouble();
    // The GPU is let go with it (nothing is drawn on it without the executor), though its device
    // did not fail: whoever held it finds it lost and draws on the processor, and the frames after
    // are made in software and shown on the window's own renderer.
    EXPECT_EQ(window->gpu(), nullptr);
    EXPECT_TRUE(had->lost());
    EXPECT_FALSE(window->gpu_lost());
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
    config.sound = false;
    auto window = platform::sdl_platform::create(config);
    ASSERT_TRUE(window) << window.error().message;
    EXPECT_FALSE((*window)->executor_active());
    EXPECT_TRUE((*window)->executor_trouble().empty());
    EXPECT_EQ((*window)->gpu(), nullptr);
    two_plane_renderer r(1, space_of(64, 40));
    r.set_palette(0, ramp());
    r.clear(0, 30);
    // (A frame is made in software and presented as a picture.)
    EXPECT_TRUE((*window)->present_frame(r.describe_frame()));
}

namespace {

/// The one window there is (the platform's).
} // namespace

TEST(gpu_frame_window,
     an_original_games_pictures_go_through_the_executor_in_every_scaling_and_shape) {
    // The original games' window: 320 x 200 pictures of indices.
    auto window = executor_window(320, 200);
    ASSERT_NE(window, nullptr);
    if (!window->executor_active()) {
        if (test::gpu_required())
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no executor: " << window->executor_trouble();
        GTEST_SKIP() << "no executor";
    }
    indexed_renderer r;
    // (Its stages are measured as a pack game's are: the rows compared and sent, the picture
    // composed and shown; no window texture is written.)
    core::stages_begin();
    ASSERT_TRUE(window->present_frame(original_frame(r)));
    const auto stages = core::stages_end();
    EXPECT_GT(stages.at(core::stage::frame_compare), 0u);
    EXPECT_GT(stages.at(core::stage::frame_compose), 0u);
    EXPECT_GT(stages.at(core::stage::frame_present), 0u);
    EXPECT_EQ(stages.at(core::stage::upload), 0u);
    EXPECT_GE(stages.uploaded, 320u * 200u);
    // The same picture again sends none of its rows (nor the palette).
    core::stages_begin();
    ASSERT_TRUE(window->present_frame(original_frame(r)));
    EXPECT_EQ(core::stages_end().uploaded, 0u);
    // Every scaling, each shape, resized, full screen and back, with the readout over it.
    window->set_overlay({"frames made by the gpu executor"});
    for (const auto scaling : {platform::picture_scaling::nearest, platform::picture_scaling::sharp,
                               platform::picture_scaling::linear}) {
        window->set_scaling(scaling);
        for (const bool four_by_three : {false, true}) {
            window->set_aspect(four_by_three);
            for (const auto& [scale, full] :
                 {std::array{3, 0}, std::array{2, 1}, std::array{1, 0}}) {
                window->set_window(scale, full != 0, 0);
                std::vector<input::input_event> events;
                EXPECT_TRUE(window->poll(events));
                EXPECT_TRUE(window->present_frame(original_frame(r, scale)));
                EXPECT_TRUE(window->executor_active()) << window->executor_trouble();
            }
        }
    }
    // The largest window is a multiple of the shape shown: 320 x 240 with the aspect corrected.
    window->set_aspect(false);
    const int square = window->largest_scale();
    window->set_aspect(true);
    EXPECT_LE(window->largest_scale(), square);
    // The pointer is told in the picture's pixels in either shape.
    for (const bool four_by_three : {true, false}) {
        window->set_aspect(four_by_three);
        window->set_window(2, false, 0);
        std::vector<input::input_event> events;
        window->poll(events);
        ASSERT_TRUE(window->present_frame(original_frame(r)));
        expect_pointer_back(*window, 100, 60, 320, 200,
                            platform::shown_shape(320, 200, four_by_three));
    }
    // A whole picture through `present` goes through the executor too.
    EXPECT_TRUE(window->present(*original_frame(r).picture));
    EXPECT_TRUE(window->executor_active());
}

TEST(gpu_frame_window, an_original_games_window_is_sized_to_the_shape_it_shows) {
    auto window = executor_window(320, 200, true);
    ASSERT_NE(window, nullptr);
    if (!window->executor_active()) {
        if (test::gpu_required())
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no executor: " << window->executor_trouble();
        GTEST_SKIP() << "no executor";
    }
    SDL_Window* const shown = the_window();
    ASSERT_NE(shown, nullptr);
    const auto size = [shown] {
        SDL_SyncWindow(shown);
        int w = 0, h = 0;
        SDL_GetWindowSize(shown, &w, &h);
        return std::array{w, h};
    };
    // Made at twice the shape (`executor_window`'s scale): 640 x 480; then 320 x 200 three times,
    // and 320 x 240 three times.
    EXPECT_EQ(size(), (std::array{640, 480}));
    window->set_aspect(false);
    window->set_window(3, false, 0);
    EXPECT_EQ(size(), (std::array{960, 600}));
    window->set_aspect(true);
    window->set_window(3, false, 0);
    EXPECT_EQ(size(), (std::array{960, 720}));
    indexed_renderer r;
    EXPECT_TRUE(window->present_frame(original_frame(r)));
}

TEST(gpu_frame_window,
     an_original_games_lost_device_leaves_its_pictures_to_the_windows_own_renderer) {
    auto window = executor_window(320, 200, true);
    ASSERT_NE(window, nullptr);
    if (!window->executor_active()) {
        if (test::gpu_required())
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no executor: " << window->executor_trouble();
        GTEST_SKIP() << "no executor";
    }
    auto had = window->gpu();
    ASSERT_NE(had, nullptr);
    indexed_renderer r;
    window->set_scaling(platform::picture_scaling::sharp);
    ASSERT_TRUE(window->present_frame(original_frame(r)));
    SDL_Event lost{};
    lost.type = SDL_EVENT_RENDER_DEVICE_LOST;
    ASSERT_TRUE(SDL_PushEvent(&lost));
    std::vector<input::input_event> events;
    EXPECT_TRUE(window->poll(events));
    EXPECT_TRUE(had->lost());
    EXPECT_FALSE(window->executor_active());
    EXPECT_FALSE(window->executor_trouble().empty());
    // The pictures are shown by the window's own renderer from then on, the scaling and the shape
    // kept, and the pointer still told in the picture's pixels.
    core::stages_begin();
    EXPECT_TRUE(window->present_frame(original_frame(r)));
    EXPECT_GT(core::stages_end().at(core::stage::present), 0u);
    window->set_scaling(platform::picture_scaling::linear);
    window->set_aspect(false);
    EXPECT_TRUE(window->present(*original_frame(r, 3).picture));
    window->set_aspect(true);
    window->set_overlay({"x"});
    EXPECT_TRUE(window->present_frame(original_frame(r)));
    expect_pointer_back(*window, 10, 190, 320, 200, platform::shown_shape(320, 200, true));
}

TEST(gpu_frame_window, without_the_executor_the_windows_renderer_takes_the_scaling_and_the_shape) {
    // The original games' default path: no GPU, the window's own renderer.
    test::choose_gpu_drivers();
    platform::platform_config config;
    config.sound = false;
    config.scale = 2;
    config.four_by_three = true;
    config.scaling = platform::picture_scaling::sharp;
    auto window = platform::sdl_platform::create(config);
    ASSERT_TRUE(window) << window.error().message;
    EXPECT_FALSE((*window)->executor_active());
    indexed_renderer r;
    for (const auto scaling : {platform::picture_scaling::sharp, platform::picture_scaling::linear,
                               platform::picture_scaling::nearest}) {
        (*window)->set_scaling(scaling);
        for (const bool four_by_three : {true, false}) {
            (*window)->set_aspect(four_by_three);
            (*window)->set_window(2, false, 0);
            std::vector<input::input_event> events;
            EXPECT_TRUE((*window)->poll(events));
            EXPECT_TRUE((*window)->present(*original_frame(r).picture));
            expect_pointer_back(**window, 300, 7, 320, 200,
                                platform::shown_shape(320, 200, four_by_three));
        }
    }
}

TEST(gpu_frame_window, a_saved_scale_too_large_for_the_display_in_the_shape_shown_is_held_to_it) {
    // A scale saved for square pixels may make a window taller than the display in the shape 4:3
    // (on 1920 x 1080, five times 320 x 240 is 1200 high): the window made, and the window sized
    // after the aspect is changed (as the settings do it), are held to the largest that fits in
    // the shape shown. (The test drivers' display is 1024 x 768, where the largest scale is 3 in
    // either shape, so here the saved scale is one more than that; that a scale may fit square
    // and not 4:3 is `fitting_scale`'s test, on 1920 x 1080.)
    test::choose_gpu_drivers();
    ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_VIDEO)) << SDL_GetError();
    SDL_Rect room{};
    ASSERT_TRUE(SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &room)) << SDL_GetError();
    const int square_fits = std::min(room.w / 320, room.h / 200);
    const int saved = square_fits + 1;
    const int square = platform::fitting_scale(saved, 320, 200, room.w, room.h);
    const int tall = platform::fitting_scale(saved, 320, 240, room.w, room.h);
    ASSERT_LT(square, saved);
    ASSERT_LT(tall, saved);
    for (const bool with_executor : {false, true}) {
        SCOPED_TRACE(with_executor ? "the executor" : "the window's renderer");
        platform::platform_config config;
        config.sound = false;
        config.gpu = with_executor;
        config.scale = saved;
        config.four_by_three = true;
        auto window = platform::sdl_platform::create(config);
        ASSERT_TRUE(window) << window.error().message;
        if (with_executor && !(*window)->executor_active()) {
            if (test::gpu_required())
                FAIL() << "STARSPEED_REQUIRE_GPU=1 and no executor: "
                       << (*window)->executor_trouble();
            continue;
        }
        SDL_Window* const shown = the_window();
        ASSERT_NE(shown, nullptr);
        const auto size = [shown] {
            SDL_SyncWindow(shown);
            int w = 0, h = 0;
            SDL_GetWindowSize(shown, &w, &h);
            return std::array{w, h};
        };
        // Made: the shape at the largest scale that fits.
        EXPECT_EQ(size(), (std::array{320 * tall, 240 * tall}));
        EXPECT_EQ((*window)->largest_scale(), tall);
        // Square pixels at the saved scale, then 4:3 again at it.
        (*window)->set_aspect(false);
        (*window)->set_window(saved, false, 0);
        EXPECT_EQ(size(), (std::array{320 * square, 200 * square}));
        EXPECT_EQ((*window)->largest_scale(), square);
        (*window)->set_aspect(true);
        (*window)->set_window(saved, false, 0);
        EXPECT_EQ(size(), (std::array{320 * tall, 240 * tall}));
        indexed_renderer r;
        const auto f = original_frame(r);
        EXPECT_TRUE(with_executor ? (*window)->present_frame(f) : (*window)->present(*f.picture));
        expect_pointer_back(**window, 160, 100, 320, 200, platform::shown_shape(320, 200, true));
    }
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

// (The offscreen driver has one window system fewer than a display. To try these on a display:
// SDL_VIDEO_DRIVER=wayland or x11. A switch that ends the display's connection stops the run.)
TEST(gpu_executor_window, the_executor_is_taken_and_given_back_while_the_window_is_open) {
    test::choose_gpu_drivers();
    platform::platform_config config;
    config.sound = false;
    config.scale = 2;
    auto made = platform::sdl_platform::create(config);
    ASSERT_TRUE(made) << made.error().message;
    auto& window = **made;
    EXPECT_FALSE(window.executor_active());
    EXPECT_EQ(window.gpu(), nullptr);
    EXPECT_EQ(window.shown_size(), (platform::picture_size{640, 400}));
    window.set_aspect(true);
    window.set_window(2, false, 0);
    SDL_SyncWindow(the_window());
    EXPECT_EQ(window.shown_size(), (platform::picture_size{640, 480}));
    indexed_renderer plain;
    ASSERT_TRUE(window.present(*original_frame(plain).picture));
    ASSERT_TRUE(window.present_again());
    for (int round = 0; round < 3; ++round) {
        SCOPED_TRACE(round);
        if (!window.use_executor(true)) {
            // (Left as it was: the window's own renderer still shows the picture.)
            EXPECT_FALSE(window.executor_trouble().empty());
            EXPECT_TRUE(window.present(*original_frame(plain).picture));
            if (test::gpu_required())
                FAIL() << "STARSPEED_REQUIRE_GPU=1 and no executor: " << window.executor_trouble();
            GTEST_SKIP() << "no GPU (" << window.executor_trouble() << ")";
        }
        EXPECT_TRUE(window.executor_active());
        const std::shared_ptr<render::gpu_surface> held = window.gpu();
        ASSERT_NE(held, nullptr);
        // A larger picture of the same game, shown 4:3 as the 320 x 200 one is.
        two_plane_renderer r(3, {320, 200});
        r.set_layers_kept(true);
        r.begin_frame({320, 200});
        r.fill_rect({}, {5, render::color_op::replace}, {0, 0, 320, 200});
        EXPECT_TRUE(window.present_frame(frame_of(r)));
        EXPECT_TRUE(window.present_again());
        EXPECT_TRUE(window.executor_active());
        expect_pointer_back(window, 900, 590, 960, 600,
                            platform::shown_shape(960, 600, true, {320, 200}));
        EXPECT_TRUE(window.use_executor(false));
        EXPECT_FALSE(window.executor_active());
        EXPECT_EQ(window.gpu(), nullptr) << "closed with the executor";
        EXPECT_TRUE(held->lost()) << "one who holds it finds it lost";
        EXPECT_TRUE(window.present(*original_frame(plain).picture));
        EXPECT_TRUE(window.present_again());
        expect_pointer_back(window, 160, 100, 320, 200, platform::shown_shape(320, 200, true));
    }
}

TEST(gpu_executor_window, a_window_that_began_as_the_gpus_is_given_back_and_taken_again) {
    test::choose_gpu_drivers();
    platform::platform_config config;
    config.sound = false;
    config.gpu = true;
    auto made = platform::sdl_platform::create(config);
    ASSERT_TRUE(made) << made.error().message;
    auto& window = **made;
    if (!window.executor_active()) {
        if (test::gpu_required())
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no executor: " << window.executor_trouble();
        GTEST_SKIP() << "no GPU (" << window.executor_trouble() << ")";
    }
    indexed_renderer plain;
    for (int round = 0; round < 2; ++round) {
        SCOPED_TRACE(round);
        ASSERT_TRUE(window.use_executor(false));
        EXPECT_TRUE(window.present(*original_frame(plain).picture));
        ASSERT_TRUE(window.use_executor(true)) << window.executor_trouble();
        EXPECT_TRUE(window.present(*original_frame(plain).picture));
    }
}

TEST(gpu_executor_window, a_window_drawn_with_opengl_is_taken_or_refused_and_goes_on) {
    // On Wayland a window that has had an OpenGL renderer cannot become the GPU's (to try it
    // ends the display's connection): it is refused there, and taken elsewhere.
    test::choose_gpu_drivers();
    ASSERT_TRUE(SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengl,software"));
    platform::platform_config config;
    config.sound = false;
    auto made = platform::sdl_platform::create(config);
    SDL_ResetHint(SDL_HINT_RENDER_DRIVER);
    ASSERT_TRUE(made) << made.error().message;
    auto& window = **made;
    indexed_renderer plain;
    ASSERT_TRUE(window.present(*original_frame(plain).picture));
    if (!window.use_executor(true)) {
        EXPECT_FALSE(window.executor_trouble().empty());
        EXPECT_FALSE(window.executor_active());
    }
    EXPECT_TRUE(window.present(*original_frame(plain).picture));
    EXPECT_TRUE(window.present_again());
}
