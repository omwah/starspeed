// The painters of new models: where a mesh lands (as the original places a model), the software
// painter's exact pixels, its depth test and light, the bracket around what it draws, and a GPU
// that is lost handing its frame to the software painter.
#include "games/dos16/present/original_presentation.h"
#include "games/wide/present/ball_picture.h"
#include "render/two_plane_renderer.h"
#include "unit/mesh_scenes.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using test::rgba_canvas;

namespace {

/// A lookup that finds `model` for every name.
present::mesh_source always(const present::mesh_model*& model) {
    return [&model](const present::model_ref&) { return model; };
}

/// Draws `model` at (dx, dy, dz) unturned with a fresh software painter.
void paint(rgba_canvas& canvas, const present::mesh_model& model, const present::view3d& view,
           std::int16_t dx, std::int16_t dy, std::int16_t dz) {
    const present::mesh_model* shown = &model;
    auto painter = present::make_software_painter(always(shown));
    painter->begin(view, canvas.target());
    painter->draw(test::object_at(dx, dy, dz, test::identity_q15()));
    painter->end();
}

/// A GPU that has been lost: it takes nothing and draws nothing.
class lost_gpu final : public render::gpu_surface {
public:
    std::string name() const override { return "gone"; }
    bool lost() const override { return gone; }
    core::result<int> upload_mesh(std::span<const render::gpu_vertex>,
                                  std::span<const std::uint32_t>) override {
        gone = true;
        return core::fail(core::errc::io, "lost");
    }
    core::result<int> upload_texture(const content::image&) override {
        gone = true;
        return core::fail(core::errc::io, "lost");
    }
    void release_mesh(int) override {}
    void release_texture(int) override {}
    core::result<content::image> draw_layer(int, int, const render::rect&,
                                            std::span<const render::gpu_draw>) override {
        gone = true;
        return core::fail(core::errc::io, "lost");
    }
    bool gone = false;
};

/// A GPU that keeps what it is given and draws nothing (a clear layer), noting what it is asked.
class recording_gpu final : public render::gpu_surface {
public:
    std::string name() const override { return "notes"; }
    bool lost() const override { return false; }
    int depth_bits() const override { return bits; }
    int bits = 32;
    core::result<int> upload_mesh(std::span<const render::gpu_vertex> points,
                                  std::span<const std::uint32_t> indices) override {
        meshes[next] = {points.size(), indices.size()};
        return next++;
    }
    core::result<int> upload_texture(const content::image& rgba) override {
        if (rgba.width > 100)
            return core::fail(core::errc::invalid, "too large"); // (refused; the device goes on)
        textures.insert(next);
        return next++;
    }
    void release_mesh(int mesh) override { meshes.erase(mesh); }
    void release_texture(int texture) override { textures.erase(texture); }
    core::result<content::image> draw_layer(int width, int height, const render::rect&,
                                            std::span<const render::gpu_draw> draws) override {
        last_draws.assign(draws.begin(), draws.end());
        content::image layer;
        layer.width = width, layer.height = height;
        layer.format = content::pixel_format::rgba8;
        layer.pixels.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4,
                            0);
        return layer;
    }
    std::map<int, std::pair<std::size_t, std::size_t>> meshes; ///< points and indices of each
    std::set<int> textures;
    std::vector<render::gpu_draw> last_draws;
    int next = 1;
};

/// Draws whatever `shown` is with `painter`, once.
void draw_once(present::model_painter& painter) {
    rgba_canvas canvas(64, 40, 1);
    painter.begin(test::straight_view(64, 40), canvas.target());
    painter.draw(test::object_at(0, 300, 0, test::identity_q15()));
    painter.end();
}

} // namespace

TEST(mesh_painter, places_a_point_as_the_originals_whole_number_projection_does) {
    const auto view = test::straight_view(320, 200);
    for (const std::int16_t dy : {200, 1000, 9000})
        for (const std::int16_t dx : {-300, 0, 77})
            for (const std::int16_t dz : {-50, 0, 140}) {
                const auto place = present::place_mesh(
                    view, test::object_at(dx, dy, dz, test::identity_q15()), 320, 200, 1);
                const auto at = place.project({0, 0, 0});
                ASSERT_TRUE(at);
                const auto whole = flight::project_point(flight::identity(), dx, dy, dz, 160, 100);
                EXPECT_NEAR((*at)[0], whole.x, 1.0) << dx << "," << dy << "," << dz;
                EXPECT_NEAR((*at)[1], whole.y, 1.0) << dx << "," << dy << "," << dz;
                // And the clip matrix says the same.
                const auto& m = place.clip;
                const double w = m[15], cx = m[12] / w, cy = m[13] / w;
                EXPECT_NEAR((cx + 1) * 160, (*at)[0], 1e-3);
                EXPECT_NEAR((1 - cy) * 100, (*at)[1], 1e-3);
            }
    // Behind the camera, or nearer than the original draws: nowhere.
    const auto behind =
        present::place_mesh(view, test::object_at(0, -100, 0, test::identity_q15()), 320, 200, 1);
    EXPECT_FALSE(behind.project({0, 0, 0}));
}

TEST(mesh_painter, a_views_focal_length_sets_plain_perspective_at_any_angle_off_axis) {
    // A thing 4000 units off, 0, 30 and 60 degrees from the view's axis, lands `focal / 2 *
    // tan(angle)` from the middle (the picture is flat: x over depth, not the angle), through the
    // mesh placement and the target bracket alike; with the original's 256 the same thing lands
    // where it always did.
    for (const int focal : {256, 832}) {
        auto view = test::straight_view(832, 330);
        view.window.focal = focal;
        const double pi = std::acos(-1.0);
        for (const double angle : {0.0, 30.0, 60.0}) {
            const double a = angle * pi / 180;
            const auto dx = static_cast<std::int16_t>(std::lround(4000 * std::sin(a)));
            const auto dy = static_cast<std::int16_t>(std::lround(4000 * std::cos(a)));
            const auto place = present::place_mesh(
                view, test::object_at(dx, dy, 0, test::identity_q15()), 832, 330, 1);
            const auto at = place.project({0, 0, 0});
            ASSERT_TRUE(at);
            const double middle = view.window.centre_x;
            EXPECT_NEAR((*at)[0] - middle, focal / 2.0 * std::tan(a), 2.0)
                << focal << " at " << angle;
            const auto whole = flight::project_point(
                flight::identity(), dx, dy, 0, view.window.centre_x, view.window.centre_y, focal);
            EXPECT_NEAR(whole.x - middle, focal / 2.0 * std::tan(a), 4.0)
                << focal << " at " << angle;
        }
    }
}

TEST(mesh_painter, software_covers_the_pixels_whose_centres_the_mesh_covers) {
    for (const int k : {1, 2, 3}) {
        const auto view = test::straight_view(64, 40);
        rgba_canvas canvas(64, 40, k);
        const auto model = test::square(20.3f, {1, 0, 0, 1});
        paint(canvas, model, view, 7, 400, -5);
        const auto place =
            present::place_mesh(view, test::object_at(7, 400, -5, test::identity_q15()),
                                canvas.width, canvas.height, k);
        const auto low = place.project({-20.3f, -20.3f, 0}),
                   high = place.project({20.3f, 20.3f, 0});
        ASSERT_TRUE(low && high);
        const double left = (*low)[0], right = (*high)[0], top = (*high)[1], bottom = (*low)[1];
        ASSERT_LT(left, right);
        ASSERT_LT(top, bottom);
        int drawn = 0;
        for (int y = 0; y < canvas.height; ++y)
            for (int x = 0; x < canvas.width; ++x) {
                const bool inside =
                    x + 0.5 > left && x + 0.5 < right && y + 0.5 > top && y + 0.5 < bottom;
                ASSERT_EQ(canvas.drawn(x, y), inside) << "k " << k << " at " << x << "," << y;
                drawn += inside;
                if (inside) {
                    EXPECT_EQ(canvas.at(x, y), (std::array<std::uint8_t, 4>{255, 0, 0, 255}));
                }
            }
        EXPECT_GT(drawn, 20 * k * k);
    }
}

TEST(mesh_painter, software_keeps_the_nearer_surface_whichever_comes_first) {
    const auto view = test::straight_view(64, 40);
    const auto near_one = test::square(10, {1, 0, 0, 1}), far_one = test::square(30, {0, 1, 0, 1});
    for (const bool near_first : {true, false}) {
        rgba_canvas canvas(64, 40, 1);
        const present::mesh_model* shown = nullptr;
        auto painter = present::make_software_painter(always(shown));
        painter->begin(view, canvas.target());
        for (int n = 0; n < 2; ++n) {
            const bool near_now = (n == 0) == near_first;
            shown = near_now ? &near_one : &far_one;
            painter->draw(test::object_at(0, near_now ? 300 : 600, 0, test::identity_q15()));
        }
        painter->end();
        EXPECT_EQ(canvas.at(32, 20)[0], 255) << near_first; // the near one, in the middle
        EXPECT_EQ(canvas.at(32, 20)[1], 0);
        EXPECT_TRUE(canvas.drawn(32 + 5, 20)); // the far one, beyond the near one's edge
        EXPECT_EQ(canvas.at(32 + 5, 20)[1], 255);
    }
}

TEST(mesh_painter, software_draws_the_part_of_a_triangle_that_is_in_front_of_the_camera) {
    const auto view = test::straight_view(64, 40);
    // One big triangle reaching from behind the camera to well in front of it (whichever of the
    // model's axes the depth runs along), and a copy wholly behind it.
    present::mesh_model across;
    across.parts.push_back(
        test::solid({{-60, -200, -200}, {60, -200, -200}, {0, 200, 200}}, {0, 1, 2}, {1, 0, 0, 1}));
    rgba_canvas canvas(64, 40, 1);
    paint(canvas, across, view, 0, 100, 0);
    int covered = 0;
    for (int y = 0; y < canvas.height; ++y)
        for (int x = 0; x < canvas.width; ++x)
            covered += canvas.drawn(x, y) ? 1 : 0;
    EXPECT_GT(covered, 30) << "the part in front is drawn, not the whole triangle left out";
    rgba_canvas none(64, 40, 1);
    paint(none, across, view, 0, -400, 0);
    for (int y = 0; y < none.height; ++y)
        for (int x = 0; x < none.width; ++x)
            EXPECT_FALSE(none.drawn(x, y)) << "a triangle wholly behind the camera is left out";
}

TEST(mesh_painter, software_draws_only_inside_the_views_window) {
    auto view = test::straight_view(64, 40);
    view.window.left = 30, view.window.right = 40, view.window.top = 10, view.window.bottom = 15;
    rgba_canvas canvas(64, 40, 2);
    paint(canvas, test::square(200, {0, 0, 1, 1}), view, 0, 300, 0);
    for (int y = 0; y < canvas.height; ++y)
        for (int x = 0; x < canvas.width; ++x)
            EXPECT_EQ(canvas.drawn(x, y), x >= 60 && x < 82 && y >= 20 && y < 32) << x << "," << y;
}

namespace {

/// The width and height in pixels of what was drawn on the canvas.
std::pair<int, int> drawn_size(const rgba_canvas& canvas) {
    int x0 = canvas.width, y0 = canvas.height, x1 = -1, y1 = -1;
    for (int y = 0; y < canvas.height; ++y)
        for (int x = 0; x < canvas.width; ++x)
            if (canvas.drawn(x, y))
                x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y),
                y1 = std::max(y1, y);
    return {x1 - x0 + 1, y1 - y0 + 1};
}

} // namespace

TEST(mesh_painter, a_square_is_a_quarter_lower_than_wide_unless_the_pixels_are_square) {
    // The original games' pixels are taller than wide and the view's up axis is a quarter shorter;
    // a view for square pixels draws a square as high as it is wide.
    auto view = test::straight_view(200, 120);
    view.window.focal = 200;
    rgba_canvas tall(200, 120, 1);
    paint(tall, test::square(120, {1, 0, 0, 1}), view, 0, 300, 0);
    const auto [tall_w, tall_h] = drawn_size(tall);
    ASSERT_GT(tall_w, 40);
    EXPECT_NEAR(static_cast<double>(tall_h) / tall_w, 0.75, 0.03);
    view.wide_pixels = true;
    rgba_canvas square(200, 120, 1);
    paint(square, test::square(120, {1, 0, 0, 1}), view, 0, 300, 0);
    const auto [square_w, square_h] = drawn_size(square);
    EXPECT_EQ(square_w, tall_w) << "the width is the same";
    EXPECT_NEAR(static_cast<double>(square_h) / square_w, 1.0, 0.03);
}

TEST(mesh_painter, software_lights_a_face_by_the_games_light) {
    auto view = test::straight_view(64, 40);
    view.shaded = true;
    view.light = {0, 0, 100}; // towards +z: the square faces it
    rgba_canvas facing(64, 40, 1);
    paint(facing, test::square(20, {1, 1, 1, 1}), view, 0, 300, 0);
    EXPECT_EQ(facing.at(32, 20)[0], 255);
    view.light = {100, 0, 0}; // across it: only the light every face has
    rgba_canvas across(64, 40, 1);
    paint(across, test::square(20, {1, 1, 1, 1}), view, 0, 300, 0);
    EXPECT_EQ(across.at(32, 20)[0], std::lround(0.35f * 255));
    view.shaded = false; // unshaded: the colour as it is
    rgba_canvas plain(64, 40, 1);
    paint(plain, test::square(20, {0.5f, 1, 1, 1}), view, 0, 300, 0);
    EXPECT_EQ(plain.at(32, 20)[0], 128);
}

TEST(mesh_painter, a_colour_run_steps_with_the_light) {
    // A run of five: the first entry turned from the light, then four steps as the face turns to
    // it, each written as it stands (not times the light).
    auto model = test::square(20, {1, 1, 1, 1});
    model.parts[0].run = {{10, 0, 0}, {20, 1, 0}, {30, 2, 0}, {40, 3, 0}, {50, 4, 0}};
    auto view = test::straight_view(64, 40);
    view.shaded = true;
    // (The square faces +z; a light at the angle a from it in the x-z plane is cos a towards it.)
    const auto red_at = [&](int x, int z) {
        view.light = {static_cast<std::int16_t>(x), 0, static_cast<std::int16_t>(z)};
        rgba_canvas canvas(64, 40, 1);
        paint(canvas, model, view, 0, 300, 0);
        return std::pair<int, int>{canvas.at(32, 20)[0], canvas.at(32, 20)[1]};
    };
    EXPECT_EQ(red_at(0, 1000), (std::pair{50, 4})) << "straight at the light";
    EXPECT_EQ(red_at(600, 800), (std::pair{50, 4})) << "0.8: the last step";
    EXPECT_EQ(red_at(700, 714), (std::pair{40, 3})) << "0.71";
    EXPECT_EQ(red_at(800, 600), (std::pair{40, 3})) << "0.6";
    EXPECT_EQ(red_at(917, 400), (std::pair{30, 2})) << "0.4";
    EXPECT_EQ(red_at(980, 200), (std::pair{20, 1})) << "0.2";
    EXPECT_EQ(red_at(1000, 10), (std::pair{20, 1})) << "barely lit";
    EXPECT_EQ(red_at(1000, 0), (std::pair{10, 0})) << "edge on: the night's colour";
    EXPECT_EQ(red_at(600, -800), (std::pair{10, 0})) << "turned away";
    // A run of two is night and day; a run of one shows its colour however it is lit.
    model.parts[0].run = {{10, 0, 0}, {50, 4, 0}};
    EXPECT_EQ(red_at(980, 200).first, 50);
    EXPECT_EQ(red_at(600, -800).first, 10);
    model.parts[0].run = {{77, 0, 0}};
    EXPECT_EQ(red_at(0, 1000).first, 77);
    EXPECT_EQ(red_at(600, -800).first, 77);
    // Where the view is not lit the base colour shows, as without a run.
    model.parts[0].run = {{10, 0, 0}, {50, 4, 0}};
    view.shaded = false;
    rgba_canvas plain(64, 40, 1);
    paint(plain, model, view, 0, 300, 0);
    EXPECT_EQ(plain.at(32, 20)[0], 255);
    // And a model without one is lit as before.
    view.shaded = true;
    model.parts[0].run.clear();
    EXPECT_EQ(red_at(1000, 0).first, std::lround(0.35f * 255));
}

TEST(mesh_painter, a_models_colour_run_comes_from_its_file) {
    formats::gltf_model file;
    formats::gltf_mesh mesh;
    mesh.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    mesh.indices = {0, 1, 2};
    mesh.run = {{1, 2, 3}, {4, 5, 6}};
    file.meshes.push_back(mesh);
    const auto model = present::make_mesh_model(file);
    ASSERT_EQ(model.parts.size(), 1u);
    EXPECT_EQ(model.parts[0].run, mesh.run);
}

TEST(mesh_painter, a_lamp_is_unshaded_and_has_a_soft_glow_of_its_colour_about_it) {
    auto view = test::straight_view(64, 40);
    view.shaded = true;
    view.light = {100, 0, 0}; // across the lamp: a lit face would be dim
    auto lamp = test::square(10, {1, 0.5f, 0, 1});
    lamp.parts[0].lamp = true;
    lamp.parts[0].glow = {1, 0.5f, 0};
    auto plain = test::square(10, {1, 0.5f, 0, 1});
    rgba_canvas glowing(64, 40, 1), unlit(64, 40, 1);
    for (auto* canvas : {&glowing, &unlit})
        for (std::size_t i = 0; i < canvas->rgba.size(); i += 4) { // (a ground of blue)
            canvas->rgba[i] = 0, canvas->rgba[i + 1] = 0;
            canvas->rgba[i + 2] = 200, canvas->rgba[i + 3] = 255;
        }
    paint(glowing, lamp, view, 0, 300, 0);
    paint(unlit, plain, view, 0, 300, 0);
    // The lamp shows its colour however the light falls; a plain face is dimmed by it.
    EXPECT_EQ(glowing.at(32, 20)[0], 255);
    EXPECT_EQ(unlit.at(32, 20)[0], std::lround(0.35f * 255));
    // Past the lamp's edge the glow is its red over the ground, less the farther out.
    int reddened = 0;
    for (int x = 0; x < 64; ++x)
        if (std::abs(x - 32) > 6 && glowing.at(x, 20)[0] > 0)
            ++reddened;
    EXPECT_GT(reddened, 2);
    EXPECT_GT(glowing.at(32 + 7, 20)[0], glowing.at(32 + 11, 20)[0]);
    EXPECT_LT(glowing.at(32 + 7, 20)[0], 200) << "a glow, not the lamp's own colour";
    EXPECT_EQ(glowing.at(32 + 29, 20)[0], 0) << "it does not spread across the picture";
    EXPECT_EQ(unlit.at(32 + 7, 20)[0], 0) << "a face that is not a lamp has none";
}

TEST(mesh_painter, a_lamp_behind_a_nearer_surface_has_no_glow) {
    const auto view = test::straight_view(64, 40);
    auto lamp = test::square(10, {1, 0.5f, 0, 1});
    lamp.parts[0].lamp = true;
    auto cover = test::square(30, {0, 0, 1, 1});
    const present::mesh_model* shown = &lamp;
    auto painter = present::make_software_painter(always(shown));
    rgba_canvas seen(64, 40, 1), hidden(64, 40, 1);
    painter->begin(view, seen.target());
    painter->draw(test::object_at(0, 400, 0, test::identity_q15()));
    painter->end();
    painter->begin(view, hidden.target());
    painter->draw(test::object_at(0, 400, 0, test::identity_q15())); // (the lamp, far)
    shown = &cover;
    painter->draw(test::object_at(0, 300, 0, test::identity_q15())); // (the cover, nearer)
    painter->end();
    EXPECT_GT(seen.at(32 + 8, 20)[3], 0) << "seen, it glows past its edge";
    EXPECT_EQ(hidden.at(32, 20)[2], 255);
    EXPECT_EQ(hidden.at(32, 20)[0], 0);
}

TEST(mesh_painter, software_paints_inside_the_targets_bracket) {
    const present::mesh_model* shown = nullptr;
    auto painter = present::make_software_painter(always(shown));
    test::expect_bracket_encloses_mesh(*painter, shown);
}

TEST(mesh_painter, a_lost_gpu_hands_the_frame_to_the_software_painter) {
    const auto view = test::straight_view(64, 40);
    const auto model = test::cube(15, {0.2f, 0.4f, 0.6f, 1});
    rgba_canvas soft(64, 40, 2);
    paint(soft, model, view, 3, 250, 4);
    const auto gpu = std::make_shared<lost_gpu>();
    const present::mesh_model* shown = &model;
    auto painter = present::make_gpu_painter(always(shown), gpu);
    rgba_canvas hard(64, 40, 2);
    painter->begin(view, hard.target());
    painter->draw(test::object_at(3, 250, 4, test::identity_q15()));
    painter->end();
    EXPECT_TRUE(gpu->lost());
    EXPECT_EQ(hard.rgba, soft.rgba);
    // A presentation with a lost GPU makes software painters from then on, and draws on two
    // planes at its pixels to a unit.
    auto drawing = present::make_truecolour_presentation(3, always(shown));
    EXPECT_TRUE(drawing->wants_gpu());
    EXPECT_FALSE(present::make_original_presentation()->wants_gpu());
    drawing->use_gpu(gpu);
    EXPECT_EQ(drawing->pixels_per_unit({}), 3);
    EXPECT_EQ(present::make_truecolour_presentation(99, always(shown))->pixels_per_unit({}),
              render::two_plane_renderer::max_pixels_per_unit);
    auto r = drawing->make_renderer();
    EXPECT_EQ(r->screen_image().width, 960);
    EXPECT_NE(dynamic_cast<render::two_plane_renderer*>(r.get()), nullptr);
    rgba_canvas again(64, 40, 2);
    auto next = drawing->make_painter(test::computed_trig());
    next->begin(view, again.target());
    next->draw(test::object_at(3, 250, 4, test::identity_q15()));
    next->end();
    EXPECT_EQ(again.rgba, soft.rgba);
}

TEST(mesh_painter, a_glTF_model_becomes_parts_with_normals_and_scaled_points) {
    formats::gltf_model gltf;
    formats::gltf_mesh mesh;
    mesh.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    mesh.indices = {0, 1, 2};
    mesh.colour = {0.5f, 0.25f, 1, 1};
    mesh.texture = 0;
    gltf.meshes.push_back(mesh);
    gltf.images.push_back({1, 2, 3}); // not a picture: left out
    const auto model = present::make_mesh_model(gltf, 10);
    ASSERT_EQ(model.parts.size(), 1u);
    const auto& part = model.parts[0];
    EXPECT_EQ(part.points[1].x, -10); // (turned half a turn about the up axis: see below)
    EXPECT_EQ(part.points[2].y, 10);
    EXPECT_EQ(part.texture, -1);
    EXPECT_TRUE(model.textures.empty());
    EXPECT_EQ(part.colour[2], 1);
    for (const auto& p : part.points) // facing glTF's +z, which is the game's -z
        EXPECT_FLOAT_EQ(p.nz, -1);
}

TEST(mesh_painter, a_meshs_nose_is_nearer_the_camera_when_its_heading_turns_it_towards_it) {
    // A model with its nose (glTF's +z) at 10 and its tail at -10.
    formats::gltf_model gltf;
    formats::gltf_mesh mesh;
    mesh.positions = {{0, 0, 10}, {1, 0, -10}, {-1, 0, -10}};
    mesh.indices = {0, 1, 2};
    gltf.meshes.push_back(mesh);
    const auto model = present::make_mesh_model(gltf);
    const auto& nose = model.parts[0].points[0];
    const auto& tail = model.parts[0].points[1];
    const auto view = test::straight_view(320, 200);
    const auto trig = test::computed_trig();
    // The depth of a point of the mesh for a thing 500 ahead, as the fights hand it over, with
    // the heading the fight gives it: 0 flies away from the camera, half a turn towards it.
    const auto depth_of = [&](std::uint16_t heading, const render::gpu_vertex& at) {
        const auto place = present::place_mesh(
            view, test::object_at(0, 500, 0, space3d::object_orientation(trig, heading, 0, 0)), 320,
            200, 1);
        const auto seen = place.project({at.x, at.y, at.z});
        return seen ? (*seen)[2] : -1.0;
    };
    EXPECT_GT(depth_of(0, nose), depth_of(0, tail)) << "flying away: the tail is the nearer";
    EXPECT_LT(depth_of(0x8000, nose), depth_of(0x8000, tail)) << "flying in: the nose is nearer";
}

TEST(mesh_painter, another_model_in_the_place_of_one_uploaded_is_uploaded_anew) {
    const auto gpu = std::make_shared<recording_gpu>();
    const present::mesh_model* shown = nullptr;
    auto painter = present::make_gpu_painter(always(shown), gpu);
    std::optional<present::mesh_model> slot;
    slot.emplace(test::square(10, {1, 0, 0, 1}));
    shown = &*slot;
    draw_once(*painter);
    ASSERT_EQ(gpu->last_draws.size(), 1u);
    // Freed, and a model of three parts (one with a picture it does not have) made at its address.
    slot.reset();
    slot.emplace(test::cube(5, {0, 1, 0, 1}));
    slot->parts.push_back(test::square(3, {0, 0, 1, 1}).parts[0]);
    slot->parts.push_back(test::square(4, {1, 1, 0, 1}).parts[0]);
    slot->parts[2].texture = 7;
    ASSERT_EQ(&*slot, shown);
    draw_once(*painter);
    ASSERT_EQ(gpu->last_draws.size(), 3u);
    for (const auto& d : gpu->last_draws)
        EXPECT_TRUE(gpu->meshes.contains(d.mesh)) << d.mesh;
    EXPECT_EQ(gpu->meshes.size(), 3u); // (the square's copy let go)
    EXPECT_EQ(gpu->meshes[gpu->last_draws[0].mesh], (std::pair<std::size_t, std::size_t>{8, 36}));
    EXPECT_EQ(gpu->last_draws[2].texture, -1);
    // The same model again: nothing uploaded anew.
    const int next = gpu->next;
    draw_once(*painter);
    EXPECT_EQ(gpu->next, next);
    painter.reset();
    EXPECT_TRUE(gpu->meshes.empty());
}

TEST(mesh_painter, a_painter_made_before_the_gpu_was_given_draws_on_it_once_it_is) {
    // (A fight asked for on the command line is made before the window opens the GPU.)
    const auto model = test::square(10, {1, 0, 0, 1});
    const present::mesh_model* shown = &model;
    for (const bool framed : {false, true}) {
        auto drawing = framed ? present::make_framed_presentation(64, 40, always(shown))
                              : present::make_truecolour_presentation(1, always(shown));
        auto painter = drawing->make_painter(test::computed_trig());
        auto unasked = drawing->make_painter(test::computed_trig());
        EXPECT_TRUE(painter->has_model({}));
        // Before the GPU: the software painter, as a presentation without one draws.
        rgba_canvas soft(64, 40, 1), before(64, 40, 1);
        auto software = present::make_software_painter(always(shown));
        for (auto* p : {software.get(), painter.get()}) {
            auto& canvas = p == software.get() ? soft : before;
            p->begin(test::straight_view(64, 40), canvas.target());
            p->draw(test::object_at(0, 300, 0, test::identity_q15()));
            p->end();
        }
        EXPECT_EQ(before.rgba, soft.rgba);
        // Given the GPU, the next picture is drawn on it, by both painters made before.
        const auto gpu = std::make_shared<recording_gpu>();
        drawing->use_gpu(gpu);
        draw_once(*painter);
        EXPECT_EQ(gpu->last_draws.size(), 1u) << framed;
        gpu->last_draws.clear();
        draw_once(*unasked);
        EXPECT_EQ(gpu->last_draws.size(), 1u) << framed;
    }
    // Never given one: software all along.
    auto drawing = present::make_truecolour_presentation(1, always(shown));
    auto painter = drawing->make_painter(test::computed_trig());
    rgba_canvas canvas(64, 40, 1);
    painter->begin(test::straight_view(64, 40), canvas.target());
    painter->draw(test::object_at(0, 300, 0, test::identity_q15()));
    painter->end();
    EXPECT_EQ(canvas.at(32, 20), (std::array<std::uint8_t, 4>{255, 0, 0, 255}));
}

TEST(mesh_painter, a_refused_picture_leaves_the_device_and_the_rest_of_the_model) {
    const auto gpu = std::make_shared<recording_gpu>();
    auto model = test::square(10, {1, 0, 0, 1});
    content::image wide;
    wide.width = 200, wide.height = 1, wide.format = content::pixel_format::rgba8;
    wide.pixels.assign(200 * 4, 255);
    model.textures.push_back(wide);
    model.parts[0].texture = 0;
    const present::mesh_model* shown = &model;
    auto painter = present::make_gpu_painter(always(shown), gpu);
    draw_once(*painter);
    ASSERT_EQ(gpu->last_draws.size(), 1u);
    EXPECT_EQ(gpu->last_draws[0].texture, -1);
    EXPECT_FALSE(gpu->lost());
}

TEST(mesh_painter, both_painters_leave_out_a_part_that_is_not_whole_triangles_of_its_points) {
    for (const bool past_the_points : {false, true}) {
        auto model = test::square(20, {1, 0, 0, 1});
        if (past_the_points)
            model.parts[0].indices[4] = 9;
        else
            model.parts[0].indices.push_back(0);
        const present::mesh_model* shown = &model;
        rgba_canvas canvas(64, 40, 1);
        paint(canvas, model, test::straight_view(64, 40), 0, 300, 0);
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 64; ++x)
                ASSERT_FALSE(canvas.drawn(x, y)) << x << "," << y;
        const auto gpu = std::make_shared<recording_gpu>();
        auto painter = present::make_gpu_painter(always(shown), gpu);
        draw_once(*painter);
        EXPECT_TRUE(gpu->meshes.empty());
        for (const auto& d : gpu->last_draws)
            EXPECT_EQ(d.mesh, -1);
    }
}

TEST(mesh_painter, keeps_what_it_uploads_and_without_a_gpu_paints_in_software) {
    const auto gpu = std::make_shared<recording_gpu>();
    const auto model = test::square(10, {1, 0, 0, 1});
    const present::mesh_model* shown = &model;
    auto painter = present::make_gpu_painter(always(shown), gpu);
    draw_once(*painter);
    EXPECT_EQ(gpu->meshes.size(), 1u);
    // Without a GPU at all: the software painter.
    auto soft = present::make_gpu_painter(always(shown), nullptr);
    rgba_canvas canvas(64, 40, 1);
    soft->begin(test::straight_view(64, 40), canvas.target());
    soft->draw(test::object_at(0, 300, 0, test::identity_q15()));
    soft->end();
    EXPECT_TRUE(canvas.drawn(32, 20));
}

TEST(mesh_painter,
     an_objects_size_scales_its_points_about_its_middle_and_a_light_of_its_own_is_used) {
    const auto view = test::straight_view(320, 200);
    auto object = test::object_at(40, 600, 10, test::identity_q15());
    const auto plain = present::place_mesh(view, object, 320, 200, 1);
    object.size = 50.0f;
    const auto large = present::place_mesh(view, object, 320, 200, 1);
    // (The middle stays; a point 2 units off the middle is 50 times as far from it.)
    const auto m0 = plain.project({0, 0, 0}), m1 = large.project({0, 0, 0});
    ASSERT_TRUE(m0);
    ASSERT_TRUE(m1);
    EXPECT_NEAR((*m0)[0], (*m1)[0], 1e-6);
    EXPECT_NEAR((*m0)[1], (*m1)[1], 1e-6);
    const auto p0 = plain.project({2, 0, 0}), p1 = large.project({2, 0, 0});
    ASSERT_TRUE(p0);
    ASSERT_TRUE(p1);
    EXPECT_NEAR(((*p1)[0] - (*m1)[0]) / ((*p0)[0] - (*m0)[0]), 50.0, 0.5);
    // A size is not given by default.
    EXPECT_EQ(present::draw_object{}.size, 1.0f);

    // A light of the object's own (camera space) takes the place of the view's.
    auto lit = test::straight_view(320, 200);
    lit.shaded = true;
    lit.light = {0, 0, 16384};
    auto thing = test::object_at(0, 600, 0, test::identity_q15());
    const auto view_light = present::place_mesh(lit, thing, 320, 200, 1).light;
    thing.light = space3d::vec3{16384, 0, 0};
    const auto own = present::place_mesh(lit, thing, 320, 200, 1).light;
    EXPECT_NE(view_light, own);
    EXPECT_NEAR(std::abs(own[0]) + std::abs(own[1]) + std::abs(own[2]), 1.0, 1e-5);
    EXPECT_NEAR(std::abs(own[0]), 1.0, 1e-5);
}

namespace {

/// What a flat triangle leaves on a canvas and in a depth buffer that held something already.
struct triangle_result {
    std::vector<std::uint8_t> rgba;
    std::vector<float> depth;
    friend bool operator==(const triangle_result&, const triangle_result&) = default;
};

/// Paints `corners` on a canvas of `w` x `h` pixels (a colour and a depth under it, from `seed`)
/// with the given scan, inside `cut`.
triangle_result paint_triangle(const std::array<present::screen_point, 3>& corners, int w, int h,
                               const render::rect& cut, std::uint32_t seed,
                               present::triangle_scan scan, std::size_t* covered = nullptr) {
    rgba_canvas canvas(w, h, 1);
    std::mt19937 rng(seed);
    std::vector<float> depth(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (auto& d : depth)
        d = rng() % 3 ? static_cast<float>(rng() % 1000) / 1000.0f : 1.0f;
    for (auto& byte : canvas.rgba)
        byte = static_cast<std::uint8_t>(rng());
    const auto before = canvas.rgba;
    present::fill_triangle(corners[0], corners[1], corners[2], {200, 100, 50}, canvas.target(), cut,
                           depth, scan);
    if (covered)
        for (std::size_t i = 0; i < before.size(); ++i)
            if (before[i] != canvas.rgba[i]) {
                ++*covered;
                break;
            }
    return {canvas.rgba, depth};
}

} // namespace

TEST(mesh_painter, a_triangle_scanned_by_rows_draws_the_pixels_and_depths_of_the_whole_box) {
    std::mt19937 rng(2024);
    const int w = 40, h = 30;
    const auto unit = [&rng] { return static_cast<double>(rng() % 100001) / 100000.0; };
    const auto depth_of = [&unit] { return unit(); };
    std::size_t drawn = 0, tried = 0;
    // Each kind of corner: anywhere near the canvas, on pixel centres and corners (where a test
    // is exactly zero and the top-left rule decides), nearly or exactly level edges, slivers,
    // corners far out of the canvas, and a mixture of near and far.
    for (int kind = 0; kind < 6; ++kind)
        for (int n = 0; n < 3000; ++n) {
            std::array<present::screen_point, 3> p{};
            for (auto& q : p) {
                switch (kind) {
                case 0:
                    q = {unit() * 60 - 10, unit() * 50 - 10, depth_of()};
                    break;
                case 1: // (whole and half units: edges through centres)
                    q = {std::floor(unit() * 44 - 2) + (rng() % 2) * 0.5,
                         std::floor(unit() * 34 - 2) + (rng() % 2) * 0.5, depth_of()};
                    break;
                case 2: // (levels within a hair)
                    q = {unit() * 40, 12.5 + static_cast<double>(rng() % 3) * 1e-7 * unit(),
                         depth_of()};
                    break;
                case 3: // (far out)
                    q = {(unit() - 0.5) * 2e9, (unit() - 0.5) * 2e9, depth_of()};
                    break;
                case 4: // (one far, the others near)
                    q = {unit() * 40, unit() * 30, depth_of()};
                    break;
                default: // (near levels with the corners far along them)
                    q = {(unit() - 0.5) * 2e9, 14.25 + (unit() - 0.5) * 3e-5 * (rng() % 2),
                         depth_of()};
                    break;
                }
            }
            if (kind == 4) {
                p[0].x = (unit() - 0.5) * 1e9;
                p[0].y = (unit() - 0.5) * 1e9;
            }
            if (kind == 2 && n % 3 == 0)
                p[1].y = p[0].y, p[2].y = p[0].y; // (all level: no area)
            const int cut_x = static_cast<int>(rng() % 6), cut_y = static_cast<int>(rng() % 6);
            const render::rect cut{cut_x, cut_y, w - cut_x - static_cast<int>(rng() % 8),
                                   h - cut_y - static_cast<int>(rng() % 8)};
            const auto seed = static_cast<std::uint32_t>(rng());
            const auto whole =
                paint_triangle(p, w, h, cut, seed, present::triangle_scan::whole_box, &drawn);
            const auto rows = paint_triangle(p, w, h, cut, seed, present::triangle_scan::by_rows);
            ++tried;
            ASSERT_TRUE(rows == whole)
                << "kind " << kind << " triangle " << n << ": (" << p[0].x << ", " << p[0].y
                << ") (" << p[1].x << ", " << p[1].y << ") (" << p[2].x << ", " << p[2].y << ")";
        }
    // (The triangles did draw: the test is not made of ones that miss the canvas.)
    EXPECT_GT(drawn, tried / 4);
}

TEST(mesh_painter, a_triangle_on_a_pixel_grid_keeps_its_top_and_left_edges_by_rows_too) {
    // Two triangles that make a square, on whole numbers: each pixel is drawn by exactly one of
    // them, whichever scan is used, and the rows scan draws the same ones.
    for (const auto scan : {present::triangle_scan::whole_box, present::triangle_scan::by_rows}) {
        rgba_canvas canvas(12, 12, 1);
        std::vector<float> depth(144, 0.0f);
        const present::screen_point a{2, 2, 0.5}, b{9, 2, 0.5}, c{9, 9, 0.5}, d{2, 9, 0.5};
        present::fill_triangle(a, b, c, {10, 20, 30}, canvas.target(), {0, 0, 12, 12}, depth, scan);
        present::fill_triangle(a, c, d, {10, 20, 30}, canvas.target(), {0, 0, 12, 12}, depth, scan);
        int count = 0;
        for (int y = 0; y < 12; ++y)
            for (int x = 0; x < 12; ++x)
                if (canvas.at(x, y)[3] == 255)
                    ++count;
        EXPECT_EQ(count, 49);
    }
}

// ------------------------------------------------------------------------------- faces over faces

namespace {

/// A hull (a square of side 2 * `hull` facing +z, blue), a window on it (a black square of side
/// 2 * `window`, `out` in front of it) and a lamp on the window (yellow, of side `window`, `out`
/// in front of the window), each a part.
present::mesh_model hull_with_window(float hull, float window, float out) {
    present::mesh_model m;
    const auto plate = [](float half, float z, std::array<float, 4> colour) {
        return test::solid({{-half, -half, z}, {half, -half, z}, {half, half, z}, {-half, half, z}},
                           {0, 1, 2, 0, 2, 3}, colour);
    };
    m.parts.push_back(plate(hull, 0, {0, 0, 1, 1}));
    m.parts.push_back(plate(window, out, {0, 0, 0, 1}));
    m.parts.push_back(plate(window / 2, 2 * out, {1, 1, 0, 1}));
    m.parts.back().lamp = true;
    return m;
}

/// The pixels of `canvas` of the colour `rgb`.
int pixels_of(const rgba_canvas& canvas, std::array<std::uint8_t, 3> rgb) {
    int n = 0;
    for (int y = 0; y < canvas.height; ++y)
        for (int x = 0; x < canvas.width; ++x) {
            const auto p = canvas.at(x, y);
            n += p[3] != 0 && p[0] == rgb[0] && p[1] == rgb[1] && p[2] == rgb[2] ? 1 : 0;
        }
    return n;
}

} // namespace

TEST(mesh_painter, raise_decals_lifts_each_face_a_layer_above_the_faces_it_lies_just_over) {
    auto model = hull_with_window(10, 4, 0.01f);
    // A face far in front of the hull, and one facing the other way just behind it: neither lies
    // over it.
    model.parts.push_back(
        test::solid({{-2, -2, 5}, {2, -2, 5}, {2, 2, 5}}, {0, 1, 2}, {1, 0, 0, 1}));
    model.parts.push_back(
        test::solid({{-2, -2, -0.01f}, {2, 2, -0.01f}, {2, -2, -0.01f}}, {0, 1, 2}, {0, 1, 0, 1}));
    auto unchanged = model;
    present::raise_decals(unchanged, 0);
    for (const auto& part : unchanged.parts)
        EXPECT_EQ(part.raised, 0) << "a gap of 0 raises nothing";
    present::raise_decals(model, 0.05);
    ASSERT_EQ(model.parts.size(), 5u);
    EXPECT_EQ(model.parts[0].raised, 0); // the hull
    EXPECT_EQ(model.parts[1].raised, 1); // the window, on the hull
    EXPECT_EQ(model.parts[2].raised, 2); // the lamp, on the window
    EXPECT_TRUE(model.parts[2].lamp);
    EXPECT_EQ(model.parts[3].raised, 0); // too far in front
    EXPECT_EQ(model.parts[4].raised, 0); // facing away
    // Nothing moves.
    EXPECT_EQ(model.parts[1].points[0].z, 0.01f);
}

TEST(mesh_painter, raise_decals_splits_a_part_whose_faces_lie_on_different_layers) {
    present::mesh_model model;
    model.parts.push_back(test::solid({{-10, -10, 0}, {10, -10, 0}, {10, 10, 0}, {-10, 10, 0}},
                                      {0, 1, 2, 0, 2, 3}, {0, 0, 1, 1}));
    // One part: a square on the hull and a square well away from it, side by side.
    model.parts.push_back(test::solid({{-2, -2, 0.01f},
                                       {2, -2, 0.01f},
                                       {2, 2, 0.01f},
                                       {-2, 2, 0.01f},
                                       {20, 20, 0},
                                       {24, 20, 0},
                                       {24, 24, 0},
                                       {20, 24, 0}},
                                      {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7}, {1, 0, 0, 1}));
    present::raise_decals(model, 0.05);
    ASSERT_EQ(model.parts.size(), 3u);
    EXPECT_EQ(model.parts[1].raised, 0);
    EXPECT_EQ(model.parts[2].raised, 1);
    for (const std::size_t p : {1u, 2u}) {
        EXPECT_EQ(model.parts[p].indices.size(), 6u);
        EXPECT_EQ(model.parts[p].points.size(), 4u) << "each keeps only its own points";
        EXPECT_EQ(model.parts[p].colour, (std::array<float, 4>{1, 0, 0, 1}));
    }
    EXPECT_EQ(model.parts[2].points[0].z, 0.01f);
}

TEST(mesh_painter, a_window_far_off_is_drawn_whole_raised_or_not) {
    // A window a unit in front of a hull, 30,000 units off: the depth tells them apart there to a
    // few thousandths of a unit, so the window is whole unraised, and raised. (With the depth kept
    // from 0 near to 1 far it stepped by tens of units there, and unraised the hull showed through
    // the window in places.)
    const auto view = test::straight_view(160, 100);
    auto flat = hull_with_window(3000, 1500, 1);
    flat.parts.pop_back();
    auto raised = flat;
    present::raise_decals(raised, 2);
    ASSERT_EQ(raised.parts[1].raised, 1);
    rgba_canvas plain(160, 100, 1), raised_view(160, 100, 1), alone(160, 100, 1);
    paint(plain, flat, view, 0, 30000, 0);
    paint(raised_view, raised, view, 0, 30000, 0);
    // (The window's whole size: the window alone.)
    present::mesh_model window;
    window.parts.push_back(flat.parts[1]);
    paint(alone, window, view, 0, 30000, 0);
    const int whole = pixels_of(alone, {0, 0, 0});
    ASSERT_GT(whole, 100);
    EXPECT_EQ(pixels_of(plain, {0, 0, 0}), whole) << "unraised, none of the hull shows through";
    EXPECT_EQ(pixels_of(raised_view, {0, 0, 0}), whole);
    EXPECT_EQ(pixels_of(raised_view, {0, 0, 0}) + pixels_of(raised_view, {0, 0, 255}),
              pixels_of(plain, {0, 0, 0}) + pixels_of(plain, {0, 0, 255}));
}

TEST(mesh_painter, the_gpu_draws_a_raised_part_nearer_by_the_same_depth_as_software) {
    const auto view = test::straight_view(64, 40);
    auto model = hull_with_window(10, 4, 0.01f);
    present::raise_decals(model, 0.05);
    const auto gpu = std::make_shared<recording_gpu>();
    const present::mesh_model* shown = &model;
    auto painter = present::make_gpu_painter(always(shown), gpu);
    rgba_canvas canvas(64, 40, 1);
    painter->begin(view, canvas.target());
    painter->draw(test::object_at(0, 300, 0, test::identity_q15()));
    painter->end();
    ASSERT_EQ(gpu->last_draws.size(), 3u);
    const auto& hull = gpu->last_draws[0].clip;
    for (std::size_t p = 0; p < 3; ++p)
        for (std::size_t c = 0; c < 4; ++c) {
            const auto& draw = gpu->last_draws[p];
            for (std::size_t r = 0; r < 4; ++r)
                EXPECT_EQ(draw.clip[c * 4 + r], hull[c * 4 + r]) << "part " << p;
            // (The vertex shader takes what of it is turned to the eye nearer by this.)
            EXPECT_EQ(draw.raise,
                      static_cast<float>(static_cast<double>(p) * present::raised_depth));
        }
    // The eye 300 units ahead of the model's face, in the model's own space.
    for (const std::size_t p : {1u, 2u}) {
        const auto& eye = gpu->last_draws[p].eye;
        EXPECT_NEAR(eye[0], 0, 0.1);
        EXPECT_NEAR(eye[1], 0, 0.1);
        EXPECT_NEAR(eye[2], 300, 0.1);
    }
}

namespace {

/// `model` drawn straight ahead `away` units off (past what 16 bits hold) on `canvas`.
void paint_far(rgba_canvas& canvas, const present::mesh_model& model, const present::view3d& view,
               std::int32_t away) {
    const present::mesh_model* shown = &model;
    auto painter = present::make_software_painter(always(shown));
    painter->begin(view, canvas.target());
    auto o = test::object_at(0, 0, 0, test::identity_q15());
    o.z = -away;
    painter->draw(o);
    painter->end();
}

} // namespace

TEST(mesh_painter, a_raise_is_just_enough_and_a_surface_a_little_nearer_still_hides_a_raised_face) {
    // A window a unit in front of a hull, raised, at 30,000 and 60,000 units (the farthest a
    // body is drawn at): it shows whole; and a plate in front of it, nearer by more than the
    // raise (54 and 216 units there) but well inside what eight steps a layer raised (214 and 858
    // units), hides it wherever it covers it.
    const auto view = test::straight_view(160, 100);
    for (const auto& [away, plate_out] : {std::pair{30000, 150.0f}, std::pair{60000, 600.0f}}) {
        SCOPED_TRACE(away);
        const float k = static_cast<float>(away) / 30000.0f;
        auto model = hull_with_window(12000 * k, 6000 * k, 1);
        model.parts.pop_back();
        present::raise_decals(model, 2);
        ASSERT_EQ(model.parts[1].raised, 1);
        present::mesh_model window;
        window.parts.push_back(model.parts[1]);
        window.parts[0].raised = 0;
        rgba_canvas whole(160, 100, 1), alone(160, 100, 1), covered(160, 100, 1),
            plate_alone(160, 100, 1);
        paint_far(whole, model, view, away);
        paint_far(alone, window, view, away);
        EXPECT_EQ(pixels_of(whole, {0, 0, 0}), pixels_of(alone, {0, 0, 0})) << "the window whole";
        auto with_plate = model;
        with_plate.parts.push_back(test::solid({{-4000 * k, -4000 * k, plate_out},
                                                {4000 * k, -4000 * k, plate_out},
                                                {4000 * k, 4000 * k, plate_out},
                                                {-4000 * k, 4000 * k, plate_out}},
                                               {0, 1, 2, 0, 2, 3}, {1, 0, 0, 1}));
        present::mesh_model plate;
        plate.parts.push_back(with_plate.parts.back());
        paint_far(covered, with_plate, view, away);
        paint_far(plate_alone, plate, view, away);
        ASSERT_GT(pixels_of(plate_alone, {255, 0, 0}), 100);
        EXPECT_EQ(pixels_of(covered, {255, 0, 0}), pixels_of(plate_alone, {255, 0, 0}))
            << "the plate hides the raised window wherever it covers it";
    }
}

TEST(mesh_painter, a_raised_face_turned_away_does_not_show_through_what_is_before_it) {
    // A lamp on the far side of a body 100 units through, 60,000 units off, where a layer raises by
    // 216 units: turned away, it is hidden by the near side. (Turned to the eye it is raised, as a
    // face on the near side is; it was raised either way, and the lamps of the far side of the
    // ark's ring showed on its near side.)
    const auto view = test::straight_view(160, 100);
    const auto body = [](float lamp_turned) {
        present::mesh_model m;
        const auto plate = [](float half, float z, std::array<float, 4> colour) {
            return test::solid(
                {{-half, -half, z}, {half, -half, z}, {half, half, z}, {-half, half, z}},
                {0, 1, 2, 0, 2, 3}, colour);
        };
        m.parts.push_back(plate(20000, 100, {0, 0, 1, 1}));
        m.parts.push_back(plate(8000, 0, {1, 1, 0, 1}));
        for (auto& p : m.parts[1].points)
            p.nz = lamp_turned;
        m.parts[1].raised = 1;
        return m;
    };
    rgba_canvas away(160, 100, 1), toward(160, 100, 1);
    paint_far(away, body(-1), view, 60000);
    paint_far(toward, body(1), view, 60000);
    EXPECT_GT(pixels_of(away, {0, 0, 255}), 100);
    EXPECT_EQ(pixels_of(away, {255, 255, 0}), 0);
    EXPECT_GT(pixels_of(toward, {255, 255, 0}), 100);
}

TEST(mesh_painter, a_body_drawn_nearer_and_smaller_is_hidden_by_what_is_nearer_than_it_truly_is) {
    // A body 100,000 units off drawn as the same picture at 60,000 (`draw_object::nearer`), and a
    // ship 80,000 units off, truly in front of it: the ship is whole, whichever is drawn first; and
    // one 120,000 units off is hidden. (By the depths of where they are drawn the body hid both.)
    const auto view = test::straight_view(160, 100);
    const auto body = test::square(12000, {0, 0, 1, 1}), ship = test::square(4000, {1, 0, 0, 1});
    for (const bool ship_first : {false, true})
        for (const auto& [ship_away, seen] : {std::pair{80000, true}, std::pair{120000, false}}) {
            SCOPED_TRACE(ship_away);
            SCOPED_TRACE(ship_first ? "the ship first" : "the body first");
            auto far_body = test::object_at(0, 0, 0, test::identity_q15());
            far_body.z = -60000;
            far_body.nearer = 0.6;
            far_body.mesh = &body;
            auto a_ship = test::object_at(0, 0, 0, test::identity_q15());
            a_ship.z = -ship_away;
            a_ship.mesh = &ship;
            const auto draw_both = [&](present::model_painter& painter, rgba_canvas& canvas) {
                painter.begin(view, canvas.target());
                painter.draw(ship_first ? a_ship : far_body);
                painter.draw(ship_first ? far_body : a_ship);
                painter.end();
            };
            rgba_canvas both(160, 100, 1), alone(160, 100, 1), noted(160, 100, 1);
            auto painter = present::make_software_painter({});
            draw_both(*painter, both);
            painter->begin(view, alone.target());
            painter->draw(a_ship);
            painter->end();
            ASSERT_GT(pixels_of(alone, {255, 0, 0}), 20);
            EXPECT_EQ(pixels_of(both, {255, 0, 0}), seen ? pixels_of(alone, {255, 0, 0}) : 0);
            // The GPU's clip matrices say the same; but not where its depth is of 16 bits, which
            // holds nothing so far off: there each keeps the depth of where it is drawn.
            for (const int bits : {32, 16}) {
                const auto gpu = std::make_shared<recording_gpu>();
                gpu->bits = bits;
                auto on_gpu = present::make_gpu_painter({}, gpu);
                draw_both(*on_gpu, noted);
                ASSERT_EQ(gpu->last_draws.size(), 2u);
                const auto depth = [&](std::size_t d) {
                    return gpu->last_draws[d].clip[14] / gpu->last_draws[d].clip[15];
                };
                const float of_ship = depth(ship_first ? 0 : 1),
                            of_body = depth(ship_first ? 1 : 0);
                EXPECT_EQ(of_ship > of_body, bits == 32 && seen) << bits;
            }
        }
}

TEST(mesh_painter, a_glow_lies_on_what_is_about_its_lamp_and_not_on_what_is_in_front_of_it) {
    // A lamp on a wall, and a ship well in front of the wall beside the lamp, drawn first: the glow
    // is on the wall, face on and turned well away from the eye, and not on the ship. (Laid with no
    // look at the depths, it tinted the ship.)
    const auto view = test::straight_view(160, 100);
    const auto wall = [](bool lamp) {
        present::mesh_model m = test::square(60, {0, 0, 1, 1});
        if (lamp) {
            m.parts.push_back(test::solid({{-6, -6, 1}, {6, -6, 1}, {6, 6, 1}, {-6, 6, 1}},
                                          {0, 1, 2, 0, 2, 3}, {1, 1, 0, 1}));
            m.parts.back().lamp = true;
            present::glow_each_lamp(m);
        }
        return m;
    };
    // (Beside the lamp, nearer: a strip up the picture.)
    const auto ship = test::solid({{4, -30, 0}, {14, -30, 0}, {14, 30, 0}, {4, 30, 0}},
                                  {0, 1, 2, 0, 2, 3}, {1, 0, 0, 1});
    present::mesh_model ship_model;
    ship_model.parts.push_back(ship);
    const auto lit = wall(true), dark = wall(false);
    for (const std::uint16_t turn : {0x0000, 0x2000}) {
        SCOPED_TRACE(turn);
        const auto turned = space3d::object_orientation(test::computed_trig(), 0, turn, 0);
        const auto drawn = [&](const present::mesh_model& a, bool with_ship) {
            rgba_canvas canvas(160, 100, 2);
            auto painter = present::make_software_painter({});
            painter->begin(view, canvas.target());
            auto s = test::object_at(0, 150, 0, test::identity_q15());
            s.mesh = &ship_model;
            if (with_ship)
                painter->draw(s);
            auto w = test::object_at(0, 300, 0, turned);
            w.mesh = &a;
            painter->draw(w);
            painter->end();
            return canvas;
        };
        const auto glowing = drawn(lit, false), unlit = drawn(dark, false),
                   with_ship = drawn(lit, true);
        int glow = 0, below = 0, red = 0;
        for (int y = 0; y < glowing.height; ++y)
            for (int x = 0; x < glowing.width; ++x) {
                const bool tinted = glowing.at(x, y) != unlit.at(x, y) && glowing.at(x, y)[2] != 0;
                glow += tinted ? 1 : 0;
                if (with_ship.at(x, y) == std::array<std::uint8_t, 4>{255, 0, 0, 255}) {
                    ++red;
                    below += tinted ? 1 : 0;
                }
            }
        EXPECT_GT(glow, 50) << "the wall is lit about the lamp";
        EXPECT_GT(red, 100);
        EXPECT_GT(below, 5) << "the ship stands where the glow reaches";
        // The ship is all of its own colour.
        rgba_canvas alone(160, 100, 2);
        auto painter = present::make_software_painter({});
        painter->begin(view, alone.target());
        auto s = test::object_at(0, 150, 0, test::identity_q15());
        s.mesh = &ship_model;
        painter->draw(s);
        painter->end();
        EXPECT_EQ(red, pixels_of(alone, {255, 0, 0}));
    }
}

TEST(mesh_painter, a_face_a_unit_in_front_of_another_far_off_hides_it_without_a_raise) {
    // A plate a unit in front of a larger one (neither raised), at 30,000 and 60,000 units: it
    // shows whole, whichever is drawn first, in software; and the depths the GPU works out from
    // its clip matrix in floats tell the two apart, the nearer greater. (With the depth kept from
    // 0 near to 1 far, its steps out there were 27 and 108 units long: the two took the same
    // depths, and the plate behind showed through the one in front in stripes that moved as the
    // eye did.)
    const auto view = test::straight_view(160, 100);
    const auto plate = [](float half, float z, std::array<float, 4> colour) {
        return test::solid({{-half, -half, z}, {half, -half, z}, {half, half, z}, {-half, half, z}},
                           {0, 1, 2, 0, 2, 3}, colour);
    };
    for (const std::int32_t away : {30000, 60000}) {
        SCOPED_TRACE(away);
        const float k = static_cast<float>(away) / 30000.0f;
        for (const bool front_first : {false, true}) {
            SCOPED_TRACE(front_first ? "the nearer drawn first" : "the farther drawn first");
            present::mesh_model model, front;
            model.parts.push_back(plate(12000 * k, 0, {0, 0, 1, 1}));
            model.parts.push_back(plate(6000 * k, 1, {1, 0, 0, 1}));
            if (front_first)
                std::swap(model.parts[0], model.parts[1]);
            front.parts.push_back(plate(6000 * k, 1, {1, 0, 0, 1}));
            rgba_canvas both(160, 100, 1), alone(160, 100, 1);
            paint_far(both, model, view, away);
            paint_far(alone, front, view, away);
            ASSERT_GT(pixels_of(alone, {255, 0, 0}), 100);
            EXPECT_EQ(pixels_of(both, {255, 0, 0}), pixels_of(alone, {255, 0, 0}));
        }
        // The GPU's depth, z over w of the clip matrix times a point, in floats as the GPU works.
        auto o = test::object_at(0, 0, 0, test::identity_q15());
        o.z = -away;
        const auto place = present::place_mesh(view, o, 160, 100, 1);
        const auto& m = place.clip;
        const auto depth = [&](float x, float y, float z) {
            const float cz = m[2] * x + m[6] * y + m[10] * z + m[14];
            const float cw = m[3] * x + m[7] * y + m[11] * z + m[15];
            return cz / cw;
        };
        for (const float at : {0.0f, 2000.0f * k, -3000.0f * k}) {
            const float behind = depth(at, at / 2, 0), in_front = depth(at, at / 2, 1);
            EXPECT_GT(in_front, behind) << at;
            EXPECT_GT(behind, 0.0f);
            EXPECT_LT(in_front, 1.0f);
        }
    }
}

TEST(mesh_painter, a_mesh_however_far_off_is_within_the_gpus_depth_as_it_is_drawn_in_software) {
    // A ship 70,000 to 2,000,000 units off: in software it is drawn; the depth the GPU works out
    // from its clip matrix (z over w, in floats) lies between 0 and 1, so the GPU keeps it too, and
    // it is the software painter's depth, near / z. (The GPU once had a far plane at a depth of
    // 2^31, 65,538 units at this zoom, and drew nothing beyond it: a tug seen from 70,000 to 90,000
    // units off in The Long Ebb's first scene was drawn in software only.)
    const auto view = test::straight_view(160, 100);
    for (const std::int32_t away : {70000, 90000, 300000, 2000000}) {
        SCOPED_TRACE(away);
        // (A triangle as large on the picture whatever its distance.)
        const float half = static_cast<float>(away) / 20.0f;
        const auto plate = test::solid({{-half, -half, 0}, {half, -half, 0}, {half, half, 0}},
                                       {0, 1, 2}, {1, 0, 0, 1});
        present::mesh_model model;
        model.parts.push_back(plate);
        rgba_canvas canvas(160, 100, 1);
        paint_far(canvas, model, view, away);
        EXPECT_GT(pixels_of(canvas, {255, 0, 0}), 0);
        auto o = test::object_at(0, 0, 0, test::identity_q15());
        o.z = -away;
        const auto place = present::place_mesh(view, o, 160, 100, 1);
        const auto& m = place.clip;
        for (const auto& p : plate.points) {
            const float cz = m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14];
            const float cw = m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15];
            EXPECT_GT(cz / cw, 0.0f);
            EXPECT_LE(cz / cw, 1.0f);
            const double z = place.on_picture(place.camera_of({p.x, p.y, p.z}))[2];
            EXPECT_NEAR(cz / cw, 65536.0 / z, 1e-7);
        }
    }
}

TEST(mesh_painter, a_face_drawn_twice_in_one_place_keeps_the_one_drawn_first_as_on_the_gpu) {
    // A face seen from both sides is two faces in one place, turned each way (the ark's frames
    // have them): their pixels take the same depths, and the one drawn first stays at every pixel,
    // as the GPU keeps it (a depth equal to the one kept does not pass). The depth was tested
    // before it was rounded to the float it is kept in, so the second passed wherever the first
    // had been rounded down: half its pixels, in stripes that moved as the eye did.
    std::mt19937 rng(77);
    const auto unit = [&rng] { return static_cast<double>(rng() % 100001) / 100000.0; };
    for (int n = 0; n < 200; ++n) {
        rgba_canvas canvas(40, 30, 1);
        std::vector<float> depth(40 * 30, -std::numeric_limits<float>::infinity());
        std::array<present::screen_point, 3> p{};
        for (auto& q : p)
            q = {unit() * 50 - 5, unit() * 40 - 5, 1e-5 + unit() * 1e-4};
        present::fill_triangle(p[0], p[1], p[2], {200, 0, 0}, canvas.target(), {0, 0, 40, 30},
                               depth);
        // (The second the other way round, as the face's back is.)
        present::fill_triangle(p[0], p[2], p[1], {0, 0, 200}, canvas.target(), {0, 0, 40, 30},
                               depth);
        ASSERT_EQ(pixels_of(canvas, {0, 0, 200}), 0) << "triangle " << n;
    }
    // And a plate with its back, far off and up close, through the painter.
    const auto view = test::straight_view(160, 100);
    present::mesh_model model;
    model.parts.push_back(test::solid({{-4000, -4000, 0}, {4000, -4000, 0}, {4000, 4000, 0}},
                                      {0, 1, 2}, {1, 0, 0, 1}));
    model.parts.push_back(test::solid({{-4000, -4000, 0}, {4000, -4000, 0}, {4000, 4000, 0}},
                                      {0, 2, 1}, {0, 0, 1, 1}));
    for (const std::int32_t away : {3000, 30000}) {
        rgba_canvas canvas(160, 100, 1);
        paint_far(canvas, model, view, away);
        EXPECT_GT(pixels_of(canvas, {255, 0, 0}), 100) << away;
        EXPECT_EQ(pixels_of(canvas, {0, 0, 255}), 0) << away;
    }
}

TEST(mesh_painter, a_gpu_whose_depth_is_16_bits_raises_nothing) {
    const auto view = test::straight_view(64, 40);
    auto model = hull_with_window(10, 4, 0.01f);
    present::raise_decals(model, 0.05);
    ASSERT_EQ(model.parts[1].raised, 1);
    const auto gpu = std::make_shared<recording_gpu>();
    gpu->bits = 16;
    const present::mesh_model* shown = &model;
    auto painter = present::make_gpu_painter(always(shown), gpu);
    rgba_canvas canvas(64, 40, 1);
    painter->begin(view, canvas.target());
    painter->draw(test::object_at(0, 300, 0, test::identity_q15()));
    painter->end();
    ASSERT_EQ(gpu->last_draws.size(), 3u);
    for (std::size_t p = 1; p < 3; ++p)
        EXPECT_EQ(gpu->last_draws[p].clip, gpu->last_draws[0].clip) << p;
}

TEST(mesh_painter, a_face_over_another_is_found_however_little_of_it_the_other_covers) {
    // A large window over a small plate of hull: no point spread inside the window falls on the
    // plate, but the two cover each other, so the window is raised; and a window that only meets
    // the plate at an edge is not.
    present::mesh_model model;
    model.parts.push_back(test::solid({{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}},
                                      {0, 1, 2, 0, 2, 3}, {0, 0, 1, 1}));
    model.parts.push_back(test::solid({{-40, -40, 0.01f}, {40, -40, 0.01f}, {0.5f, 40, 0.01f}},
                                      {0, 1, 2}, {0, 0, 0, 1}));
    model.parts.push_back(
        test::solid({{1, 0, 0.01f}, {3, 0, 0.01f}, {1, 1, 0.01f}}, {0, 1, 2}, {1, 0, 0, 1}));
    present::raise_decals(model, 0.05);
    ASSERT_EQ(model.parts.size(), 3u);
    EXPECT_EQ(model.parts[1].raised, 1);
    EXPECT_EQ(model.parts[2].raised, 0) << "touching at an edge is not lying over";
}

TEST(mesh_painter, raise_decals_tries_pairs_as_the_faces_near_each_other_grow_not_all_of_them) {
    // A hull of 100,352 triangles (a grid of 224 by 224 squares) with a window over every
    // seventh square: every window raised, and the pairs tried a few dozen a face.
    present::mesh_model model;
    model.parts.emplace_back();
    model.parts.emplace_back();
    auto& hull = model.parts[0];
    auto& windows = model.parts[1];
    hull.colour = {0, 0, 1, 1};
    windows.colour = {0, 0, 0, 1};
    constexpr int side = 224;
    for (int y = 0; y <= side; ++y)
        for (int x = 0; x <= side; ++x) {
            render::gpu_vertex v;
            v.x = static_cast<float>(x), v.y = static_cast<float>(y);
            hull.points.push_back(v);
        }
    const auto at = [&](int x, int y) { return static_cast<std::uint32_t>(y * (side + 1) + x); };
    std::size_t window_count = 0;
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
            for (const auto i : {at(x, y), at(x + 1, y), at(x + 1, y + 1), at(x, y),
                                 at(x + 1, y + 1), at(x, y + 1)})
                hull.indices.push_back(i);
            if ((x + y) % 7 != 0)
                continue;
            const auto first = static_cast<std::uint32_t>(windows.points.size());
            for (const auto& [dx, dy] : {std::pair{0.2f, 0.2f}, std::pair{0.8f, 0.2f},
                                         std::pair{0.8f, 0.8f}, std::pair{0.2f, 0.8f}}) {
                render::gpu_vertex v;
                v.x = static_cast<float>(x) + dx, v.y = static_cast<float>(y) + dy, v.z = 0.01f;
                windows.points.push_back(v);
            }
            for (const auto i : {0u, 1u, 2u, 0u, 2u, 3u})
                windows.indices.push_back(first + i);
            ++window_count;
        }
    const std::size_t faces = hull.indices.size() / 3 + windows.indices.size() / 3;
    ASSERT_GE(hull.indices.size() / 3, 100000u);
    const auto tried = present::raise_decals(model, 0.05);
    EXPECT_LT(tried, faces * 40) << "pairs tried";
    ASSERT_EQ(model.parts.size(), 2u);
    EXPECT_EQ(model.parts[1].raised, 1);
    EXPECT_EQ(model.parts[1].indices.size() / 3, window_count * 2);
}

TEST(mesh_painter, a_lamp_whose_triangles_lie_on_different_layers_is_raised_whole) {
    // A lamp of two triangles that meet: one over the hull, one off it. Taken as one lamp first,
    // it is raised whole, one part and one lamp; taken by its triangles, it is split.
    const auto make = [] {
        present::mesh_model model;
        model.parts.push_back(test::solid({{0, 0, 0}, {4, 0, 0}, {4, 4, 0}, {0, 4, 0}},
                                          {0, 1, 2, 0, 2, 3}, {0, 0, 1, 1}));
        // (The first triangle over the hull, the second off it, meeting it at its edge only.)
        model.parts.push_back(
            test::solid({{2, 2, 0.01f}, {4, 2, 0.01f}, {4, 4, 0.01f}, {9, 2, 0.01f}, {9, 4, 0.01f}},
                        {0, 1, 2, 1, 3, 4}, {1, 1, 0, 1}));
        model.parts[1].lamp = true;
        return model;
    };
    auto whole = make();
    present::glow_each_lamp(whole);
    present::raise_decals(whole, 0.05);
    ASSERT_EQ(whole.parts.size(), 2u);
    EXPECT_EQ(whole.parts[1].raised, 1);
    ASSERT_EQ(whole.parts[1].lamps.size(), 1u);
    EXPECT_EQ(whole.parts[1].lamps[0].triangles, (std::vector<std::uint32_t>{0, 3}));
    auto apart = make();
    present::raise_decals(apart, 0.05);
    EXPECT_EQ(apart.parts.size(), 3u);
}

// ------------------------------------------------------------------------------- the lamps' glows

TEST(mesh_painter, a_glow_disc_is_as_it_always_was_unless_the_look_says) {
    const render::glow_look plain{};
    for (const int size : {1, 2, 3, 7, 40, 333})
        for (std::size_t ring = 0; ring < render::glow_weight.size(); ++ring) {
            const auto [radius, weight] = render::glow_disc(size, ring, plain);
            EXPECT_EQ(radius, std::max(1, size * render::glow_reach[ring] / 4));
            EXPECT_EQ(weight, render::glow_weight[ring]);
        }
    // Half as strong and half as far; held to 5 pixels past a lamp of 20; none at all.
    EXPECT_EQ(render::glow_disc(40, 0, {50, 50, 0}), (std::array<int, 2>{45, 11}));
    EXPECT_EQ(render::glow_disc(20, 0, {100, 100, 5}), (std::array<int, 2>{25, 22}));
    EXPECT_EQ(render::glow_disc(20, 2, {100, 100, 5}), (std::array<int, 2>{20, 60}));
    EXPECT_EQ(render::glow_disc(20, 1, {0, 100, 0})[1], 0);
}

TEST(mesh_painter, glow_each_lamp_takes_the_triangles_that_meet_as_one_lamp) {
    present::mesh_model model;
    model.parts.push_back(test::solid(
        {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {5, 5, 0}, {6, 5, 0}, {6, 6, 0}, {1, 1, 0}},
        {0, 1, 2, 4, 5, 6, 0, 2, 3, 2, 6, 7}, {1, 1, 0, 1}));
    model.parts[0].lamp = true;
    model.parts.push_back(test::square(3, {0, 0, 1, 1}).parts[0]); // (not a lamp: no lamps)
    present::glow_each_lamp(model);
    // The first, third and fourth triangles meet (the last at the point (1, 1, 0), a corner of
    // the first, given again as a point of its own); the second meets the fourth at (6, 6, 0).
    ASSERT_EQ(model.parts[0].lamps.size(), 1u);
    EXPECT_EQ(model.parts[0].lamps[0].triangles, (std::vector<std::uint32_t>{0, 3, 6, 9}));
    EXPECT_EQ(model.parts[0].lamps[0].lo, (std::array<float, 3>{0, 0, 0}));
    EXPECT_EQ(model.parts[0].lamps[0].hi, (std::array<float, 3>{6, 6, 0}));
    EXPECT_TRUE(model.parts[1].lamps.empty());
    present::mesh_model two;
    two.parts.push_back(
        test::solid({{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {5, 5, 0}, {6, 5, 0}, {6, 6, 0}},
                    {0, 1, 2, 3, 4, 5}, {1, 1, 0, 1}));
    two.parts[0].lamp = true;
    present::glow_each_lamp(two);
    ASSERT_EQ(two.parts[0].lamps.size(), 2u);
    EXPECT_EQ(two.parts[0].lamps[0].triangles, (std::vector<std::uint32_t>{0}));
    EXPECT_EQ(two.parts[0].lamps[1].triangles, (std::vector<std::uint32_t>{3}));
}

TEST(mesh_painter, a_lamp_by_itself_is_a_round_ball_from_every_side) {
    const auto ball = present::make_lamp_ball({10, -20, 30}, 5, {1, 0.5f, 0.25f});
    ASSERT_EQ(ball.parts.size(), 1u);
    const auto& part = ball.parts[0];
    EXPECT_TRUE(part.lamp);
    EXPECT_EQ(part.lamps.size(), 1u) << "one glow";
    EXPECT_EQ(part.colour, (std::array<float, 4>{1, 0.5f, 0.25f, 1}));
    for (const auto& p : part.points)
        EXPECT_NEAR(std::hypot(p.x - 10, p.y + 20, p.z - 30), 5, 1e-4);
    // Seen along each axis its edge is a circle: whichever way across, a corner reaches nearly as
    // far as the ball does (a diamond's edge reaches 0.71 of it halfway between its corners).
    for (int axis = 0; axis < 3; ++axis)
        for (int step = 0; step < 72; ++step) {
            const double a = step * std::numbers::pi / 36;
            double most = 0;
            for (const auto& p : part.points) {
                const std::array<double, 3> at{p.x - 10, p.y + 20, p.z - 30};
                most =
                    std::max(most, at[static_cast<std::size_t>((axis + 1) % 3)] * std::cos(a) +
                                       at[static_cast<std::size_t>((axis + 2) % 3)] * std::sin(a));
            }
            EXPECT_GT(most, 0.98 * 5) << "axis " << axis << ", step " << step;
        }
}

TEST(mesh_painter, a_lamp_glows_once_at_its_middle_where_it_is_taken_as_one) {
    // A lamp of two triangles straight ahead: a glow at each triangle's middle, or one at the
    // lamp's middle as large as the lamp, as the model says; and none at a strength of 0.
    const auto view = test::straight_view(64, 40);
    const auto glows_of = [&](const present::mesh_model& model) {
        const auto gpu = std::make_shared<recording_gpu>();
        const present::mesh_model* shown = &model;
        auto painter = present::make_gpu_painter(always(shown), gpu);
        render::mesh_layer layer;
        layer.start(64, 40);
        rgba_canvas canvas(64, 40, 1);
        auto target = canvas.target();
        target.rgba = layer.pixels();
        target.layer = &layer;
        painter->begin(view, target);
        painter->draw(test::object_at(0, 300, 0, test::identity_q15()));
        painter->end();
        EXPECT_EQ(layer.passes().size(), 1u);
        return layer.passes().empty() ? std::vector<render::gpu_glow>{} : layer.passes()[0].glows;
    };
    auto lamp = test::square(10, {1, 1, 0, 1});
    lamp.parts[0].lamp = true;
    const auto each = glows_of(lamp);
    ASSERT_EQ(each.size(), 2u);
    EXPECT_NE(each[0].x, each[1].x);
    EXPECT_EQ(each[0].look, render::glow_look{});
    lamp.glows = {60, 70, 12};
    present::glow_each_lamp(lamp);
    const auto one = glows_of(lamp);
    ASSERT_EQ(one.size(), 1u);
    EXPECT_LE(std::abs(one[0].x - 32), 1);
    EXPECT_LE(std::abs(one[0].y - 20), 1);
    EXPECT_GE(one[0].size, 2);
    EXPECT_EQ(one[0].look, (render::glow_look{60, 70, 12}));
    lamp.glows.strength = 0;
    EXPECT_TRUE(glows_of(lamp).empty());
}

TEST(mesh_painter, a_lamp_taken_as_one_glows_about_its_middle_in_software_too) {
    // The software painter's glow of a lamp taken as one is even about the lamp's middle, and
    // weaker and nearer where the model's look says.
    const auto view = test::straight_view(64, 40);
    auto lamp = test::square(20, {1, 1, 0, 1});
    lamp.parts[0].lamp = true;
    present::glow_each_lamp(lamp);
    rgba_canvas whole(64, 40, 1), soft(64, 40, 1);
    paint(whole, lamp, view, 0, 300, 0);
    // (How far the lamp reaches to the right of the middle.)
    int w = 0;
    while (32 + w + 1 < 64 &&
           whole.at(32 + w + 1, 20) == std::array<std::uint8_t, 4>{255, 255, 0, 255})
        ++w;
    ASSERT_GE(w, 3);
    for (const int d : {w + 2, w + 4}) {
        EXPECT_EQ(whole.at(32 + d, 20), whole.at(32 - d, 20)) << d;
        EXPECT_GT(whole.at(32 + d, 20)[0], 0) << d;
    }
    lamp.glows = {40, 60, 2};
    paint(soft, lamp, view, 0, 300, 0);
    EXPECT_LT(soft.at(32 + w + 2, 20)[0], whole.at(32 + w + 2, 20)[0]);
    EXPECT_EQ(soft.at(32 + 2 * w + 4, 20)[3], 0) << "held to two pixels past the lamp";
    EXPECT_GT(whole.at(32 + 2 * w + 4, 20)[3], 0);
}

namespace {

/// A lamp of `quads` (each four corners, in the x-y plane, facing +z), yellow, one part.
present::mesh_model lamp_of_quads(const std::vector<std::array<std::array<float, 2>, 4>>& quads) {
    present::mesh_model model;
    model.parts.emplace_back();
    auto& part = model.parts[0];
    part.colour = {1, 1, 0, 1};
    part.lamp = true;
    for (const auto& q : quads) {
        const auto first = static_cast<std::uint32_t>(part.points.size());
        for (const auto& c : q) {
            render::gpu_vertex v;
            v.x = c[0], v.y = c[1];
            part.points.push_back(v);
        }
        for (const auto i : {0u, 1u, 2u, 0u, 2u, 3u})
            part.indices.push_back(first + i);
    }
    return model;
}

/// A ring of eight quads about the middle, from radius `inner` to `outer`; with `arc`, only the
/// five of its upper half.
present::mesh_model ring_lamp(float inner, float outer, bool arc) {
    std::vector<std::array<std::array<float, 2>, 4>> quads;
    const auto at = [](float r, int k) {
        const double a = 2 * 3.14159265358979 * k / 8;
        return std::array<float, 2>{static_cast<float>(r * std::cos(a)),
                                    static_cast<float>(r * std::sin(a))};
    };
    for (int k = 0; k < (arc ? 4 : 8); ++k)
        quads.push_back({at(inner, k), at(outer, k), at(outer, k + 1), at(inner, k + 1)});
    return lamp_of_quads(quads);
}

} // namespace

namespace {

/// Two lamps of one part and one colour, each 12 units wide, 20 to the left and to the right.
present::mesh_model pair_of_lamps() {
    const auto at = [](float x) {
        return std::array<std::array<float, 2>, 4>{
            {{x - 6, -6}, {x + 6, -6}, {x + 6, 6}, {x - 6, 6}}};
    };
    return lamp_of_quads({at(-20), at(20)});
}

/// The lamps `out`, a bit each, at `level` per cent and the rest full on.
present::lamp_levels lamps_at(std::uint32_t out, int level = 0) {
    present::lamp_levels lamps;
    for (std::size_t n = 0; n < lamps.down.size(); ++n)
        if ((out >> n) & 1)
            lamps.down[n] = static_cast<std::uint8_t>(100 - level);
    return lamps;
}

/// Draws `model`, 300 units off, with the lamps `out` at `level`.
void paint_with_out(present::model_painter& painter, rgba_canvas& canvas,
                    const present::view3d& view, std::uint32_t out, int level = 0) {
    auto object = test::object_at(0, 300, 0, test::identity_q15());
    object.lamps = lamps_at(out, level);
    painter.begin(view, canvas.target());
    painter.draw(object);
    painter.end();
}

} // namespace

TEST(mesh_painter, the_glass_of_a_lamp_is_the_nearest_no_farther_off_than_it_is_across) {
    // Lamp 0 just off the left glass, lamps 1 and 4 off the right one, lamp 2 far from both (a
    // flood with no glass on the model), and lamp 3 nearer to the left one than it is across but
    // nearer still to the right one.
    auto model = pair_of_lamps();
    present::glow_each_lamp(model);
    const std::vector<present::lamp_place> lamps{
        {{-20, 0, 5}, 0}, {{20, 0, 5}, 1}, {{0, 90, 0}, 2}, {{1, 0, 0}, 3}, {{20, 8, 0}, 4}};
    present::find_glass(model, lamps);
    ASSERT_EQ(model.parts.size(), 2u) << "a part for each glass";
    EXPECT_EQ(model.parts[0].lit_by, 0b00001u);
    EXPECT_EQ(model.parts[1].lit_by, 0b11010u);
    for (const auto& part : model.parts) {
        EXPECT_TRUE(part.lamp);
        EXPECT_EQ(part.indices.size(), 6u);
        EXPECT_EQ(part.lamps.size(), 1u) << "it keeps its glow";
    }
    // With no lamp near, nothing changes.
    auto plain = pair_of_lamps();
    present::find_glass(plain, std::vector<present::lamp_place>{{{0, 90, 0}, 0}});
    ASSERT_EQ(plain.parts.size(), 1u);
    EXPECT_EQ(plain.parts[0].lit_by, 0u);
}

TEST(mesh_painter, a_glass_whose_faces_are_raised_differently_is_one_glass) {
    // Half of the glass lies over a plate and is raised, a part of its own: both halves are the
    // lamp's.
    present::mesh_model model;
    model.parts.push_back(test::solid({{0, -20, 0}, {40, -20, 0}, {40, 20, 0}, {0, 20, 0}},
                                      {0, 1, 2, 0, 2, 3}, {0, 0, 1, 1}));
    model.parts.push_back(test::solid(
        {{-6, -6, 0.01f}, {-1, -6, 0.01f}, {-1, 6, 0.01f}, {6, -6, 0.01f}, {6, 6, 0.01f}},
        {0, 1, 2, 1, 3, 4}, {1, 1, 0, 1}));
    model.parts[1].points[1].x = model.parts[1].points[2].x = -0.5f;
    model.parts[1].lamp = true;
    for (auto& part : model.parts)
        for (auto& point : part.points)
            point.nz = 1;
    present::raise_decals(model, 0.05);
    ASSERT_EQ(model.parts.size(), 3u);
    present::find_glass(model, std::vector<present::lamp_place>{{{-6, 0, 2}, 0}});
    ASSERT_EQ(model.parts.size(), 3u);
    EXPECT_EQ(model.parts[0].lit_by, 0u);
    EXPECT_EQ(model.parts[1].lit_by, 1u);
    EXPECT_EQ(model.parts[2].lit_by, 1u);
}

TEST(mesh_painter, the_glass_of_a_lamp_is_dark_while_it_is_out_and_as_it_was_while_it_is_lit) {
    auto view = test::straight_view(64, 40);
    view.shaded = true;
    view.light = {0, 0, 1000};
    const auto before = pair_of_lamps();
    auto model = before;
    present::find_glass(model, std::vector<present::lamp_place>{{{-20, 0, 5}, 0}, {{20, 0, 5}, 1}});
    const auto painted = [&](const present::mesh_model& of, std::uint32_t out) {
        const present::mesh_model* shown = &of;
        rgba_canvas canvas(64, 40, 1);
        paint_with_out(*present::make_software_painter(always(shown)), canvas, view, out);
        return canvas;
    };
    const auto lit = painted(model, 0);
    EXPECT_EQ(lit.rgba, painted(before, 0).rgba);
    EXPECT_EQ(lit.rgba, painted(before, 3).rgba) << "a model whose glass was not looked for";
    // (The pixel of the right glass's middle, from the picture's own.)
    const auto place =
        present::place_mesh(view, test::object_at(0, 300, 0, test::identity_q15()), 64, 40, 1);
    const auto middle = place.project({20, 0, 0});
    ASSERT_TRUE(middle);
    const int off = static_cast<int>((*middle)[0]) - 32;
    ASSERT_GT(off, 0);
    const std::array<std::uint8_t, 4> bright{255, 255, 0, 255};
    ASSERT_EQ(lit.at(32 - off, 20), bright);
    ASSERT_EQ(lit.at(32 + off, 20), bright);
    const auto left_out = painted(model, 1);
    EXPECT_EQ(left_out.at(32 + off, 20), bright) << "the other stays lit";
    EXPECT_LE(left_out.at(32 - off, 20)[0], 64) << "dark";
    EXPECT_GT(left_out.at(32 - off, 20)[0], 0) << "of its own colour";
    EXPECT_EQ(left_out.at(32 - off, 20)[3], 255) << "and still there";
    const auto count = [](const rgba_canvas& c, int from, int to) {
        int n = 0;
        for (int y = 0; y < 40; ++y)
            for (int x = from; x < to; ++x)
                n += c.at(x, y)[3] != 0;
        return n;
    };
    EXPECT_LT(count(left_out, 0, 32), count(lit, 0, 32)) << "with no glow about it";
    // What the GPU is given: the dark glass is a surface like the hull's, with no glow.
    const auto gpu = std::make_shared<recording_gpu>();
    const present::mesh_model* shown = &model;
    auto painter = present::make_gpu_painter(always(shown), gpu);
    const auto glows = [&](std::uint32_t out) {
        render::mesh_layer layer;
        layer.start(64, 40);
        rgba_canvas canvas(64, 40, 1);
        auto target = canvas.target();
        target.rgba = layer.pixels();
        target.layer = &layer;
        auto object = test::object_at(0, 300, 0, test::identity_q15());
        object.lamps = lamps_at(out);
        painter->begin(view, target);
        painter->draw(object);
        painter->end();
        EXPECT_EQ(layer.passes().size(), 1u);
        const auto& pass = layer.passes().front();
        EXPECT_EQ(pass.draws.size(), 2u);
        for (std::size_t n = 0; n < pass.draws.size(); ++n) {
            const bool dark = (out >> n) & 1;
            EXPECT_EQ(pass.draws[n].colour[0] < 0.5f, dark) << n;
            EXPECT_EQ(pass.draws[n].light != (std::array<float, 4>{0, 0, 0, 1}), dark) << n;
        }
        return pass.glows.size();
    };
    const auto all = glows(0);
    EXPECT_EQ(glows(1), all / 2);
    EXPECT_EQ(glows(3), 0u);
    EXPECT_EQ(glows(0), all) << "lit again";
}

TEST(mesh_painter, the_glass_of_a_lamp_dims_evenly_with_its_level) {
    // The left glass from out to full, with the light on it, beside it and behind it: brighter with
    // every level and never by a jump, from what it is out to what it is lit, and so is its glow.
    auto view = test::straight_view(64, 40);
    view.shaded = true;
    auto model = pair_of_lamps();
    present::glow_each_lamp(model);
    present::find_glass(model,
                        std::vector<present::lamp_place>{{{-20, 0, 5}, 0}, {{-20, 0, 6}, 1}});
    const auto place =
        present::place_mesh(view, test::object_at(0, 300, 0, test::identity_q15()), 64, 40, 1);
    const auto middle = place.project({-20, 0, 0});
    ASSERT_TRUE(middle);
    const int x = static_cast<int>((*middle)[0]);
    const present::mesh_model* shown = &model;
    for (const std::int16_t light : {1000, -1000}) {
        SCOPED_TRACE(light);
        view.light = {0, 0, light};
        const auto painted = [&](std::uint32_t lamps, int level) {
            rgba_canvas canvas(64, 40, 1);
            paint_with_out(*present::make_software_painter(always(shown)), canvas, view, lamps,
                           level);
            return canvas;
        };
        int before = painted(3, 0).at(x, 20)[0];
        EXPECT_LE(before, 64);
        for (int level = 1; level <= 100; ++level) {
            const int now = painted(3, level).at(x, 20)[0];
            EXPECT_GE(now, before) << level;
            EXPECT_LE(now - before, 6) << level;
            before = now;
        }
        EXPECT_EQ(painted(3, 100).rgba, painted(0, 0).rgba) << "full on, as it was";
        // (Shared by two lamps: as the brighter.)
        EXPECT_EQ(painted(1, 30).rgba, painted(0, 0).rgba);
        // The GPU is given the same glass, and a glow that grows with it in its colour.
        const auto gpu = std::make_shared<recording_gpu>();
        auto painter = present::make_gpu_painter(always(shown), gpu);
        int glow = 0;
        for (const int level : {0, 5, 10, 40, 70, 100}) {
            SCOPED_TRACE(level);
            render::mesh_layer layer;
            layer.start(64, 40);
            rgba_canvas canvas(64, 40, 1);
            auto target = canvas.target();
            target.rgba = layer.pixels();
            target.layer = &layer;
            auto object = test::object_at(0, 300, 0, test::identity_q15());
            object.lamps = lamps_at(3, level);
            painter->begin(view, target);
            painter->draw(object);
            painter->end();
            ASSERT_EQ(layer.passes().size(), 1u);
            const auto& pass = layer.passes().front();
            ASSERT_EQ(pass.draws.size(), 2u);
            const auto& glass = pass.draws[0];
            if (level >= 10) {
                EXPECT_NEAR(glass.colour[0] * 255, painted(3, level).at(x, 20)[0], 1);
            } else {
                EXPECT_FLOAT_EQ(glass.own_light, static_cast<float>(level) / 10);
            }
            ASSERT_EQ(pass.glows.size(), level > 10 ? 2u : 1u);
            if (level > 10) {
                EXPECT_GT(pass.glows[0].look.strength, glow);
                EXPECT_NEAR(pass.glows[0].colour[0], glass.colour[0] * 255, 1);
                glow = pass.glows[0].look.strength;
            }
        }
        EXPECT_EQ(glow, model.glows.strength);
    }
}

TEST(mesh_painter, a_lamp_whose_middle_is_off_it_glows_where_it_is_in_sight) {
    // A ring, an arc and an L: the middle of the box about each is not on the lamp (the picture
    // there is not its colour), yet each glows, in software and for the GPU, looked for at points
    // on its own faces.
    const auto view = test::straight_view(64, 40);
    const std::vector<std::pair<const char*, present::mesh_model>> lamps{
        {"ring", ring_lamp(10, 14, false)},
        {"arc", ring_lamp(10, 14, true)},
        {"L", lamp_of_quads({{{{-14, -14}, {-8, -14}, {-8, 14}, {-14, 14}}},
                             {{{-8, -14}, {14, -14}, {14, -8}, {-8, -8}}}})}};
    for (auto [name, lamp] : lamps) {
        SCOPED_TRACE(name);
        present::glow_each_lamp(lamp);
        ASSERT_EQ(lamp.parts[0].lamps.size(), 1u);
        rgba_canvas glowing(64, 40, 1), unlit(64, 40, 1);
        paint(glowing, lamp, view, 0, 300, 0);
        auto dark = lamp;
        dark.glows.strength = 0;
        paint(unlit, dark, view, 0, 300, 0);
        int glow = 0;
        for (std::size_t i = 0; i < glowing.rgba.size(); i += 4)
            glow += glowing.rgba[i + 3] != unlit.rgba[i + 3] ? 1 : 0;
        EXPECT_GT(glow, 20) << "it glows";
        // (For the GPU: its sights are on the lamp.)
        const auto gpu = std::make_shared<recording_gpu>();
        const present::mesh_model* shown = &lamp;
        auto painter = present::make_gpu_painter(always(shown), gpu);
        render::mesh_layer layer;
        layer.start(64, 40);
        rgba_canvas canvas(64, 40, 1);
        auto target = canvas.target();
        target.rgba = layer.pixels();
        target.layer = &layer;
        painter->begin(view, target);
        painter->draw(test::object_at(0, 300, 0, test::identity_q15()));
        painter->end();
        ASSERT_EQ(layer.passes().size(), 1u);
        ASSERT_EQ(layer.passes()[0].glows.size(), 1u);
        const auto& g = layer.passes()[0].glows[0];
        EXPECT_TRUE(g.own_sights);
        int on_lamp = 0;
        for (const auto& [sx, sy] : g.sights)
            on_lamp += unlit.at(sx, sy) == std::array<std::uint8_t, 4>{255, 255, 0, 255} ? 1 : 0;
        EXPECT_GT(on_lamp, 0);
        EXPECT_NE(unlit.at(g.x, g.y), (std::array<std::uint8_t, 4>{255, 255, 0, 255}))
            << "the box's middle is off the lamp";
    }
}

TEST(mesh_painter, a_glow_of_a_lamp_projected_huge_is_held_to_what_a_disc_can_reach) {
    const render::glow_look wide{100, 400, 0};
    for (std::size_t ring = 0; ring < render::glow_weight.size(); ++ring) {
        const auto [radius, weight] =
            render::glow_disc(std::numeric_limits<int>::max(), ring, wide);
        EXPECT_EQ(radius, render::most_glow_radius);
        EXPECT_EQ(weight, render::glow_weight[ring]);
    }
    EXPECT_EQ(render::glow_disc(std::numeric_limits<int>::max(), 0, {100, 100, 30})[0],
              render::most_glow_radius);
    EXPECT_EQ(render::glow_disc(1000000, 2, {100, 100, 0})[0], 1000000);
}

namespace {

/// `m` in real numbers, each element exactly its Q15 value's.
space3d::real_mat3 real_of(const space3d::mat3& m) {
    space3d::real_mat3 out{};
    for (std::size_t r = 0; r < 3; ++r)
        for (std::size_t c = 0; c < 3; ++c)
            out[r][c] = m[r][c] / 32768.0;
    return out;
}

/// A turn by `turns` of a whole turn about the up axis, as a camera (the layout of
/// `space3d::rotation_zyx` with the first angle alone).
space3d::real_mat3 real_yaw(double turns) {
    const double a = 2 * std::acos(-1.0) * turns, s = std::sin(a), c = std::cos(a);
    return {{{c, 0, -s}, {0, 1, 0}, {s, 0, c}}};
}

/// `m` rounded to Q15, as a game of files' attitude was rounded before it was given unrounded.
space3d::mat3 q15_of(const space3d::real_mat3& m) {
    space3d::mat3 out{};
    for (std::size_t r = 0; r < 3; ++r)
        for (std::size_t c = 0; c < 3; ++c)
            out[r][c] = static_cast<std::int16_t>(
                std::clamp<long>(std::lround(m[r][c] * 32768.0), -32767, 32767));
    return out;
}

} // namespace

TEST(mesh_painter, a_real_camera_and_turn_place_a_mesh_where_their_q15_twins_do) {
    // The same rotations given unrounded (each the Q15 matrix's own value) place every corner of a
    // cube within a fortieth of a unit of where the Q15 arithmetic puts it (which drops the low
    // bits of its halvings and its products), light it the same way, and are taken only where
    // given.
    const auto& trig = test::computed_trig();
    for (const std::uint16_t heading : {0x0000, 0x1234, 0x9ABC})
        for (const std::uint16_t look : {0x0000, 0x0700, 0xF200}) {
            auto view = test::straight_view(320, 200);
            view.camera = space3d::rotation_zyx(trig, look, 0x0300, 0);
            view.shaded = true;
            auto object = test::object_at(40, 900, -30,
                                          space3d::object_orientation(trig, heading, 0x0200, 0));
            const auto q15 = present::place_mesh(view, object, 320, 200, 1);
            auto real_view = view;
            real_view.real_camera = real_of(view.camera);
            auto real_object = object;
            real_object.real_orientation = real_of(object.orientation);
            const auto real = present::place_mesh(real_view, real_object, 320, 200, 1);
            for (const float x : {-50.f, 50.f})
                for (const float y : {-50.f, 50.f})
                    for (const float z : {-50.f, 50.f}) {
                        const auto a = q15.project({x, y, z}), b = real.project({x, y, z});
                        ASSERT_TRUE(a && b);
                        EXPECT_NEAR((*a)[0], (*b)[0], 0.025) << heading << " " << look;
                        EXPECT_NEAR((*a)[1], (*b)[1], 0.025) << heading << " " << look;
                        EXPECT_NEAR((*a)[2] / (*b)[2], 1.0, 1e-3);
                    }
            for (std::size_t c = 0; c < 3; ++c)
                EXPECT_NEAR(q15.light[c], real.light[c], 1e-3);
            // (Only the one given: the camera alone, the turn taken from its Q15.)
            auto camera_only = real_view;
            const auto half = present::place_mesh(camera_only, object, 320, 200, 1);
            const auto a = half.project({50, 50, 50}), b = real.project({50, 50, 50});
            ASSERT_TRUE(a && b);
            EXPECT_NEAR((*a)[0], (*b)[0], 1e-9);
        }
}

TEST(mesh_painter, a_large_mesh_far_off_turns_smoothly_by_its_real_turn) {
    // A body 20,000 units across, 60,000 off, turned a 2^20th of a turn at a time about the up
    // axis: a point on its rim (its nose) moves across the picture at every step when the turn is
    // given unrounded; rounded to Q15 (as a game of files' attitudes were) it stands still for
    // steps and then jumps.
    auto view = test::straight_view(1920, 1080);
    view.window.focal = 1600;
    present::draw_object o;
    o.model = {"meshes", 0};
    o.z = -60000;
    o.size = 1.0f;
    std::vector<double> real_x, q15_x;
    for (int step = 0; step < 32; ++step) {
        const auto turn = real_yaw(0.01 + step / 1048576.0);
        o.orientation = q15_of(turn);
        o.real_orientation.reset();
        const auto rounded = present::place_mesh(view, o, 1920, 1080, 1).project({0, 0, 10000});
        o.real_orientation = turn;
        const auto real = present::place_mesh(view, o, 1920, 1080, 1).project({0, 0, 10000});
        ASSERT_TRUE(rounded && real);
        q15_x.push_back((*rounded)[0]);
        real_x.push_back((*real)[0]);
    }
    int still = 0;
    for (std::size_t i = 1; i < real_x.size(); ++i) {
        EXPECT_GT((real_x[i] - real_x[i - 1]) * (real_x[1] - real_x[0]), 0.0) << i;
        // (Each step the same, to a part in a thousand.)
        EXPECT_NEAR(real_x[i] - real_x[i - 1], real_x[1] - real_x[0],
                    1e-3 * (real_x[1] - real_x[0]));
        still += q15_x[i] == q15_x[i - 1] ? 1 : 0;
    }
    EXPECT_GT(still, 4) << "the Q15 turn steps (the test shows nothing otherwise)";
}

namespace {

/// The picture of a layer of `samples` samples a pixel that a fresh software painter draws a plate
/// on, its long sides a little off upright, with a lamp before it.
content::image plate_of(int samples) {
    present::mesh_model plate;
    plate.parts.push_back(test::solid({{-22, -60, 0}, {18, -60, 0}, {26, 60, 0}, {-14, 60, 0}},
                                      {0, 1, 2, 0, 2, 3}, {1, 0.5f, 0, 1}));
    auto lamp = test::square(2.5f, {1, 0.8f, 0.1f, 1});
    lamp.parts[0].lamp = true;
    const present::mesh_model* shown = &plate;
    auto painter = present::make_software_painter(always(shown));
    render::mesh_layer layer;
    layer.start(128, 80, samples);
    rgba_canvas canvas(64, 40, 2);
    auto target = canvas.target();
    target.rgba = layer.pixels();
    target.layer = &layer;
    painter->begin(test::straight_view(64, 40), target);
    painter->draw(test::object_at(0, 300, 0, test::identity_q15()));
    shown = &lamp;
    painter->draw(test::object_at(3, 200, 0, test::identity_q15()));
    painter->end();
    return layer.picture();
}

/// The mean square of the difference of two layers laid over black, a channel.
double error_of(const content::image& a, const content::image& b) {
    double sum = 0;
    for (std::size_t i = 0; i < a.pixels.size(); i += 4)
        for (std::size_t ch = 0; ch < 3; ++ch) {
            const double d =
                (a.pixels[i + ch] * a.pixels[i + 3] - b.pixels[i + ch] * b.pixels[i + 3]) / 255.0;
            sum += d * d;
        }
    return sum / static_cast<double>(a.pixels.size() / 4 * 3);
}

} // namespace

TEST(mesh_painter, a_layer_of_several_samples_smooths_the_edges_and_leaves_the_rest) {
    // Of one sample the layer is what the painter draws at once: every pixel wholly drawn or not.
    const auto once = plate_of(1);
    for (std::size_t i = 3; i < once.pixels.size(); i += 4)
        ASSERT_TRUE(once.pixels[i] == 0 || once.pixels[i] == 255);
    EXPECT_EQ(plate_of(0).pixels, once.pixels) << "0, the setting's off, is one";
    const auto finely = plate_of(256);
    const double off = error_of(once, finely);
    for (const int samples : {4, 8}) {
        SCOPED_TRACE(samples);
        const auto smooth = plate_of(samples);
        // The alphas are the shares of the samples, and along the slanting edges each is met.
        std::set<int> alphas, shares;
        for (int k = 0; k <= samples; ++k)
            shares.insert((k * 255 + samples / 2) / samples);
        for (std::size_t i = 3; i < smooth.pixels.size(); i += 4)
            alphas.insert(smooth.pixels[i]);
        EXPECT_EQ(alphas, shares);
        // A pixel partly covered by the plate alone has the plate's colour, not one mixed with the
        // clear layer's black (the lowest rows, well off the lamp).
        const auto* inside = &smooth.pixels[(70 * 128 + 60) * 4];
        ASSERT_EQ(inside[3], 255);
        int part = 0;
        for (std::size_t i = 60 * 128; i < 80 * 128; ++i) {
            const auto* at = &smooth.pixels[i * 4];
            if (at[3] == 0)
                continue;
            part += at[3] < 255;
            for (std::size_t ch = 0; ch < 3; ++ch)
                EXPECT_EQ(at[ch], inside[ch]) << i;
        }
        EXPECT_GT(part, 0);
        // Nearer the picture of very many samples, by far.
        EXPECT_LT(error_of(smooth, finely), off / (samples == 4 ? 4 : 8));
        EXPECT_EQ(plate_of(samples).pixels, smooth.pixels) << "the same each time, on any threads";
    }
}

TEST(mesh_painter, a_bounded_model_draws_the_same_pixels_wherever_it_stands) {
    const auto view = test::straight_view(64, 40);
    const auto plain = test::cube(40, {1, 0, 0, 1});
    auto bounded = plain;
    present::bound_mesh(bounded);
    ASSERT_TRUE(bounded.box);
    std::mt19937 random(7);
    std::uniform_int_distribution<int> across(-700, 700), away(-200, 900);
    for (int n = 0; n < 400; ++n) {
        const auto dx = static_cast<std::int16_t>(across(random));
        const auto dy = static_cast<std::int16_t>(away(random));
        const auto dz = static_cast<std::int16_t>(across(random));
        rgba_canvas one(64, 40, 2), other(64, 40, 2);
        paint(one, plain, view, dx, dy, dz);
        paint(other, bounded, view, dx, dy, dz);
        ASSERT_EQ(one.rgba, other.rgba) << dx << "," << dy << "," << dz;
    }
}

TEST(mesh_painter, a_model_wholly_outside_the_picture_is_not_given_to_the_gpu) {
    auto model = test::cube(20, {1, 0, 0, 1});
    present::bound_mesh(model);
    const present::mesh_model* shown = &model;
    const auto gpu = std::make_shared<recording_gpu>();
    const auto painter = present::make_gpu_painter(always(shown), gpu);
    rgba_canvas canvas(64, 40, 1);
    const auto drawn_at = [&](std::int16_t dx, std::int16_t dy) {
        gpu->last_draws.clear();
        painter->begin(test::straight_view(64, 40), canvas.target());
        painter->draw(test::object_at(dx, dy, 0, test::identity_q15()));
        painter->end();
        return !gpu->last_draws.empty();
    };
    EXPECT_TRUE(drawn_at(0, 300));
    EXPECT_FALSE(drawn_at(2000, 300)); // off to the side
    EXPECT_FALSE(drawn_at(0, -300));   // behind the eye
}

TEST(mesh_painter, a_closed_model_leaves_out_the_faces_turned_away) {
    const auto view = test::straight_view(64, 40);
    // A square facing +z, seen from behind (the eye looks along -z at dy, so it is turned to face
    // the camera's axis first): an open model shows from both sides, a closed one from its front.
    auto plate = test::square(20, {1, 0, 0, 1});
    present::bound_mesh(plate);
    auto marked = plate;
    marked.closed = true;
    const auto drawn = [&](const present::mesh_model& model, const present::draw_object& object) {
        const present::mesh_model* shown = &model;
        auto painter = present::make_software_painter(always(shown));
        rgba_canvas canvas(64, 40, 1);
        painter->begin(view, canvas.target());
        painter->draw(object);
        painter->end();
        int pixels = 0;
        for (int y = 0; y < canvas.height; ++y)
            for (int x = 0; x < canvas.width; ++x)
                pixels += canvas.drawn(x, y);
        return std::pair{pixels, canvas.rgba};
    };
    // (Unturned, the square faces one way; half a turn about its x axis, the other.)
    int fronts = 0;
    for (const double turn : {1.0, -1.0}) {
        auto object = test::object_at(0, 300, 0, test::identity_q15());
        object.real_orientation =
            games::space3d::real_mat3{{{1, 0, 0}, {0, turn, 0}, {0, 0, turn}}};
        const auto open = drawn(plate, object), closed = drawn(marked, object);
        EXPECT_GT(open.first, 20) << turn;
        EXPECT_TRUE(closed.first == 0 || closed.second == open.second) << turn;
        fronts += closed.first > 0;
    }
    EXPECT_EQ(fronts, 1);
    // A cube is the same picture either way, from every side.
    auto box = test::cube(30, {0, 1, 0, 1});
    present::bound_mesh(box);
    auto whole = box;
    whole.closed = true;
    for (const int dx : {-90, 0, 60})
        for (const int dz : {-70, 0, 50}) {
            const auto object =
                test::object_at(static_cast<std::int16_t>(dx), 300, static_cast<std::int16_t>(dz),
                                test::identity_q15());
            const auto open = drawn(box, object), closed = drawn(whole, object);
            EXPECT_GT(open.first, 20);
            EXPECT_EQ(closed.second, open.second) << dx << "," << dz;
        }
    // With the eye inside it, its faces show from within.
    const auto inside = test::object_at(0, 0, 0, test::identity_q15());
    EXPECT_EQ(drawn(whole, inside).second, drawn(box, inside).second);
}

namespace {

/// A part with a colour run whose points all lie in one place, with these normals.
present::mesh_model::part meeting_of(const std::vector<std::array<float, 3>>& normals) {
    present::mesh_model::part part;
    part.run = {{10, 10, 10}, {200, 200, 200}};
    for (const auto& n : normals) {
        render::gpu_vertex p;
        p.nx = n[0], p.ny = n[1], p.nz = n[2];
        part.points.push_back(p);
    }
    return part;
}

} // namespace

TEST(mesh_painter, light_is_evened_by_the_way_of_the_normals_whatever_their_length) {
    present::mesh_model model;
    model.parts.push_back(meeting_of({{1, 0, 0}, {0.8f, 0.6f, 0}, {0, 0, 1}}));
    auto small = model;
    for (auto& p : small.parts[0].points)
        p.nx *= 0.01f, p.ny *= 0.01f, p.nz *= 0.01f;
    present::light_evenly(model), present::light_evenly(small);
    for (std::size_t i = 0; i < 3; ++i) {
        const auto &a = model.parts[0].points[i], &b = small.parts[0].points[i];
        EXPECT_NEAR(a.nx, b.nx, 1e-5);
        EXPECT_NEAR(a.ny, b.ny, 1e-5);
        EXPECT_NEAR(a.nz, b.nz, 1e-5);
        EXPECT_NEAR(std::hypot(b.nx, b.ny, b.nz), 1, 1e-5);
    }
    EXPECT_NEAR(model.parts[0].points[0].ny, 0.3162, 1e-3) << "between the two that are near";
    EXPECT_NEAR(model.parts[0].points[2].nz, 1, 1e-5) << "one that turns away stays";
}

TEST(mesh_painter, a_part_with_no_colour_run_is_not_lit_evenly) {
    present::mesh_model model;
    model.parts.push_back(meeting_of({{1, 0, 0}, {0.8f, 0.6f, 0}}));
    model.parts.push_back(model.parts[0]);
    model.parts[1].run.clear();
    present::light_evenly(model);
    EXPECT_TRUE(model.parts[0].smooth);
    EXPECT_FALSE(model.parts[1].smooth);
    EXPECT_EQ(model.parts[1].points[0].nx, 1);
}

TEST(mesh_painter, very_many_points_in_one_place_are_evened_and_what_is_no_number_does_no_harm) {
    // (Each with each, these would take minutes.)
    std::vector<std::array<float, 3>> normals;
    for (int i = 0; i < 200000; ++i) {
        const double z = 1 - 2 * (i + 0.5) / 200000, r = std::sqrt(1 - z * z), a = i * 2.399963;
        normals.push_back({static_cast<float>(r * std::cos(a)), static_cast<float>(r * std::sin(a)),
                           static_cast<float>(z)});
    }
    present::mesh_model model;
    model.parts.push_back(meeting_of(normals));
    present::light_evenly(model);
    for (std::size_t i = 0; i < normals.size(); i += 997) {
        const auto& p = model.parts[0].points[i];
        EXPECT_GT(p.nx * normals[i][0] + p.ny * normals[i][1] + p.nz * normals[i][2], 0.98);
    }
    const float none = std::numeric_limits<float>::quiet_NaN();
    present::mesh_model bad;
    bad.parts.push_back(meeting_of({{1, 0, 0}, {none, 0, 0}, {0, 0, 0}, {1, 0, 0}}));
    bad.parts[0].points[3].x = none;
    bad.parts[0].indices = {0, 1, 2, 1, 2, 3};
    present::light_evenly(bad);
    EXPECT_EQ(bad.parts[0].points[0].nx, 1);
    auto view = test::straight_view(64, 40);
    view.shaded = true;
    const present::mesh_model* shown = &bad;
    auto painter = present::make_software_painter(always(shown));
    rgba_canvas canvas(64, 40, 1);
    painter->begin(view, canvas.target());
    painter->draw(test::object_at(0, 260, 0, test::identity_q15()));
    painter->end();
}

TEST(mesh_painter, a_world_lit_evenly_has_no_bands_and_a_lamp_on_it_stays) {
    auto made = present::make_ball_model(test::face_picture(64), 60);
    ASSERT_TRUE(made) << made.error().message;
    // The ball's own triangles as a mesh of flat faces with a run, one of them a lamp.
    present::mesh_model world;
    auto& ground = world.parts.emplace_back();
    ground.run = {{10, 10, 10}, {60, 60, 60}, {110, 110, 110}, {160, 160, 160}, {210, 210, 210}};
    const auto& from = made->parts[0];
    for (std::size_t t = 0; t < from.indices.size(); t += 3) {
        std::array<float, 3> n{};
        for (std::size_t c = 0; c < 3; ++c) {
            const auto& p = from.points[from.indices[t + c]];
            n[0] += p.nx / 3, n[1] += p.ny / 3, n[2] += p.nz / 3;
        }
        for (std::size_t c = 0; c < 3; ++c) {
            auto p = from.points[from.indices[t + c]];
            p.nx = n[0], p.ny = n[1], p.nz = n[2];
            ground.indices.push_back(static_cast<std::uint32_t>(ground.points.size()));
            ground.points.push_back(p);
        }
    }
    auto lamp = ground;
    lamp.lamp = true;
    lamp.points.resize(3), lamp.indices.resize(3);
    world.parts.push_back(lamp);
    auto even = world;
    present::light_evenly(even);
    EXPECT_FALSE(even.parts[1].smooth);
    EXPECT_EQ(even.parts[1].points[0].nx, world.parts[1].points[0].nx);
    world.parts.pop_back(), even.parts.pop_back();
    auto view = test::straight_view(160, 100);
    view.shaded = true;
    view.light = {1000, 0, 300};
    const auto greys = [&](const present::mesh_model& m) {
        const present::mesh_model* shown = &m;
        auto painter = present::make_software_painter(always(shown));
        rgba_canvas canvas(160, 100, 2);
        painter->begin(view, canvas.target());
        painter->draw(test::object_at(0, 260, 0, test::identity_q15()));
        painter->end();
        std::set<int> found;
        for (std::size_t i = 0; i < canvas.rgba.size(); i += 4)
            found.insert(canvas.rgba[i]);
        return found.size();
    };
    EXPECT_LE(greys(world), 6u);
    EXPECT_GT(greys(even), 120u);
}

TEST(mesh_painter, a_ball_picture_of_another_form_is_refused_and_small_copies_are_made) {
    auto picture = test::face_picture(64);
    const auto levels = present::ball_levels(picture);
    ASSERT_TRUE(levels) << levels.error().message;
    ASSERT_EQ(levels->size(), 2u);
    EXPECT_EQ(present::ball_side_of((*levels)[0]), 64);
    EXPECT_EQ(present::ball_side_of((*levels)[1]), 32);
    EXPECT_EQ(present::ball_colour((*levels)[1], 0, -1, 0, 3),
              (std::array<std::uint8_t, 3>{120, 90, 200}));
    for (auto* wrong : {&picture.width, &picture.height}) {
        --*wrong;
        EXPECT_FALSE(present::make_ball_model(picture, 10));
        ++*wrong;
    }
}

TEST(mesh_painter,
     a_balls_picture_in_full_colour_keeps_its_colours_and_its_smaller_copies_mix_them) {
    auto picture = test::full_face_picture(64);
    // (Of the first four pixels one is another colour, and clear, which a ball is nowhere.)
    picture.pixels[0] = 80, picture.pixels[1] = 10, picture.pixels[2] = 0, picture.pixels[3] = 0;
    const auto levels = present::ball_levels(picture);
    ASSERT_TRUE(levels) << levels.error().message;
    ASSERT_EQ(levels->size(), 2u);
    for (const std::size_t n : {0u, 1u}) {
        EXPECT_TRUE(present::ball_in_colour((*levels)[n]));
        EXPECT_EQ(present::ball_side_of((*levels)[n]), n == 0 ? 64 : 32);
        EXPECT_EQ(present::ball_full_colour((*levels)[n], 0, -1, 0),
                  (std::array<std::uint8_t, 3>{120, 210, 200}));
    }
    const auto& mixed = (*levels)[1].pixels;
    EXPECT_EQ(std::vector<int>(mixed.begin(), mixed.begin() + 4),
              (std::vector<int>{20, 160, 150, 255}));
    // A grey picture has no palette either, and is of its greys.
    auto grey = test::face_picture(32);
    grey.pal.reset();
    const auto greys = present::ball_levels(grey);
    ASSERT_TRUE(greys) << greys.error().message;
    EXPECT_EQ(present::ball_full_colour(greys->front(), 0, -1, 0),
              (std::array<std::uint8_t, 3>{31, 31, 31}));
    EXPECT_FALSE(present::ball_in_colour(present::ball_levels(test::face_picture(16))->front()));
}

TEST(mesh_painter, a_ball_in_full_colour_is_lit_from_its_night_to_its_own_colours) {
    // (Green runs from 0 to 210 over the tones, red and blue do not change: a picture of the
    // brightest alone, black at night, has the same green everywhere.)
    const auto tones = present::make_ball_model(test::face_picture(64), 60);
    const auto black = present::make_ball_model(test::full_face_picture(64), 60, 0);
    const auto pale = present::make_ball_model(test::full_face_picture(64), 60, 0.5f);
    ASSERT_TRUE(tones && black && pale);
    auto view = test::straight_view(64, 40);
    const auto painted = [&](const present::mesh_model& ball) {
        const present::mesh_model* shown = &ball;
        auto painter = present::make_software_painter(always(shown));
        rgba_canvas canvas(64, 40, 4);
        painter->begin(view, canvas.target());
        painter->draw(test::object_at(0, 300, 0, test::identity_q15()));
        painter->end();
        return canvas;
    };
    for (const bool lit : {false, true}) {
        view.shaded = lit;
        view.light = {1000, 0, 300};
        const auto a = painted(*tones), b = painted(*black), c = painted(*pale);
        int drawn = 0, darkest = 255, brightest = 0;
        for (int y = 0; y < a.height; ++y)
            for (int x = 0; x < a.width; ++x) {
                ASSERT_EQ(a.drawn(x, y), b.drawn(x, y));
                if (!a.drawn(x, y))
                    continue;
                ++drawn;
                EXPECT_NEAR(a.at(x, y)[1], b.at(x, y)[1], 1);
                EXPECT_NEAR(c.at(x, y)[1], 105 + b.at(x, y)[1] / 2, 1);
                darkest = std::min<int>(darkest, b.at(x, y)[1]);
                brightest = std::max<int>(brightest, b.at(x, y)[1]);
            }
        EXPECT_GT(drawn, 1000);
        EXPECT_EQ(brightest, 210);
        EXPECT_EQ(darkest, lit ? 0 : 210);
    }
}

TEST(mesh_painter, a_ball_is_a_disc_showing_the_face_of_its_cube_turned_to_the_eye) {
    const auto ball = present::make_ball_model(test::face_picture(64), 60);
    ASSERT_TRUE(ball) << ball.error().message;
    const auto view = test::straight_view(64, 40);
    const auto face_under = [&](const std::array<double, 3>& turn) {
        const present::mesh_model* shown = &*ball;
        auto painter = present::make_software_painter(always(shown));
        rgba_canvas canvas(64, 40, 2);
        auto object = test::object_at(0, 300, 0, test::identity_q15());
        object.real_orientation =
            games::space3d::real_mat3{{{turn[0], 0, 0}, {0, turn[1], 0}, {0, 0, turn[2]}}};
        painter->begin(view, canvas.target());
        painter->draw(object);
        painter->end();
        // (A disc, or an ellipse as the picture's pixels have it: about pi / 4 of its box.)
        int count = 0, left = canvas.width, right = 0, top = canvas.height, bottom = 0;
        for (int y = 0; y < canvas.height; ++y)
            for (int x = 0; x < canvas.width; ++x)
                if (canvas.drawn(x, y)) {
                    ++count;
                    left = std::min(left, x), right = std::max(right, x);
                    top = std::min(top, y), bottom = std::max(bottom, y);
                }
        EXPECT_GT(count, 100);
        EXPECT_NEAR(count, 0.785 * (right - left + 1) * (bottom - top + 1), 0.05 * count);
        return canvas.at((left + right) / 2, (top + bottom) / 2)[0] / 40;
    };
    const int unturned = face_under({1, 1, 1});
    // (Of the three half turns, two bring the opposite face round and one leaves this one.)
    int opposite = 0, same = 0;
    for (const auto& turn : {std::array<double, 3>{-1, -1, 1}, std::array<double, 3>{1, -1, -1},
                             std::array<double, 3>{-1, 1, -1}}) {
        const int face = face_under(turn);
        opposite += face == (unturned ^ 1);
        same += face == unturned;
    }
    EXPECT_EQ(opposite, 2);
    EXPECT_EQ(same, 1);
}

TEST(mesh_painter, a_coarser_form_is_drawn_while_the_model_is_small_and_left_a_little_later) {
    auto model = test::square(20, {1, 0, 0, 1});
    present::bound_mesh(model);
    for (const float under : {60.0F, 20.0F}) {
        auto coarse = test::square(20, under > 30 ? std::array<float, 4>{0, 1, 0, 1}
                                                  : std::array<float, 4>{0, 0, 1, 1});
        present::bound_mesh(coarse);
        model.levels.push_back({std::move(coarse), under});
    }
    EXPECT_EQ(present::detail_of(model, 61, 0), 0u);
    EXPECT_EQ(present::detail_of(model, 59, 0), 1u);
    EXPECT_EQ(present::detail_of(model, 68, 1), 1u); // within the margin of its limit
    EXPECT_EQ(present::detail_of(model, 70, 1), 0u);
    EXPECT_EQ(present::detail_of(model, 68, 0), 0u);
    EXPECT_EQ(present::detail_of(model, 5, 0), 2u);
    EXPECT_EQ(present::detail_of(model, 22, 2), 2u);
    EXPECT_EQ(present::detail_of(model, 24, 2), 1u);
    EXPECT_EQ(present::detail_of(model, 500, 2), 0u);

    const present::mesh_model* shown = &model;
    const auto painter = present::make_software_painter(always(shown));
    const auto view = test::straight_view(64, 40);
    // (The same painter, frame after frame: which of red, green and blue is seen at each depth.)
    const auto seen = [&](std::int16_t dy) {
        rgba_canvas canvas(64, 40, 2);
        painter->begin(view, canvas.target());
        painter->draw(test::object_at(0, dy, 0, test::identity_q15()));
        painter->end();
        const auto colour = canvas.at(canvas.width / 2, canvas.height / 2);
        return colour[0] ? 0 : colour[1] ? 1 : colour[2] ? 2 : -1;
    };
    const present::mesh_placement at =
        present::place_mesh(view, test::object_at(0, 1000, 0, test::identity_q15()), 128, 80, 2);
    const double of_a_thousand = present::radius_on_picture(model, at);
    const auto depth_of = [&](double radius) {
        return static_cast<std::int16_t>(1000 * of_a_thousand / radius);
    };
    EXPECT_EQ(seen(depth_of(80)), 0);
    EXPECT_EQ(seen(depth_of(50)), 1);
    EXPECT_EQ(seen(depth_of(65)), 1);
    EXPECT_EQ(seen(depth_of(80)), 0);
    EXPECT_EQ(seen(depth_of(65)), 0);
    EXPECT_EQ(seen(depth_of(10)), 2);
}

TEST(mesh_painter, the_depths_of_a_picture_say_what_is_behind_its_meshes) {
    const auto near_one = test::square(10, {1, 0, 0, 1}), far_one = test::square(30, {0, 1, 0, 1});
    const auto gpu = std::make_shared<recording_gpu>();
    const present::mesh_model* shown = nullptr;
    const auto software = present::make_software_painter(always(shown));
    const auto on_gpu = present::make_gpu_painter(always(shown), gpu);
    for (auto* painter : {software.get(), on_gpu.get()}) {
        auto view = test::straight_view(64, 40);
        rgba_canvas canvas(64, 40, 2);
        auto target = canvas.target();
        render::mesh_layer layer;
        target.layer = &layer;
        const auto draw = [&] {
            painter->begin(view, target);
            shown = &near_one;
            painter->draw(test::object_at(0, 300, 0, test::identity_q15()));
            shown = &far_one;
            painter->draw(test::object_at(0, 600, 0, test::identity_q15()));
            painter->end();
        };
        draw();
        EXPECT_FALSE(painter->take_depths()) << "not asked for";
        view.keep_depths = true;
        draw();
        const auto kept = painter->take_depths();
        ASSERT_TRUE(kept);
        EXPECT_FALSE(painter->take_depths()) << "taken";
        ASSERT_EQ(kept->width(), 128);
        ASSERT_EQ(kept->per_unit(), 2);
        std::vector<float> all;
        kept->over({0, 0, 128, 80}, all);
        ASSERT_EQ(all.size(), 128u * 80u);
        const auto between = [&](float depth, double nearer, double farther) {
            return depth < kept->at(nearer) && depth > kept->at(farther);
        };
        EXPECT_TRUE(between(all[40 * 128 + 64], 297, 303)) << "the near one in the middle";
        EXPECT_TRUE(between(all[40 * 128 + 64 + 10], 595, 605)) << "the far one beyond its edge";
        EXPECT_LT(all[2 * 128 + 2], kept->at(1e9)) << "nothing in the corner";
        // A part of the picture has the depths the whole has there.
        std::vector<float> part;
        kept->over({51, 33, 30, 15}, part);
        ASSERT_EQ(part.size(), 30u * 15u);
        for (std::size_t y = 0; y < 15; ++y)
            for (std::size_t x = 0; x < 30; ++x) {
                const float whole = all[(y + 33) * 128 + x + 51];
                if (std::isfinite(whole))
                    EXPECT_NEAR(part[y * 30 + x] / whole, 1, 1e-4) << x << ", " << y;
                else
                    EXPECT_EQ(part[y * 30 + x], whole) << x << ", " << y;
            }
    }
}
