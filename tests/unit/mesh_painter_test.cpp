// The painters of new models: where a mesh lands (as the original places a model), the software
// painter's exact pixels, its depth test and light, the bracket around what it draws, and a GPU
// that is lost handing its frame to the software painter.
#include "render/two_plane_renderer.h"
#include "unit/mesh_scenes.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <string>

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
    auto painter = present::make_software_painter(test::computed_trig(), always(shown));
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
                if (inside)
                    EXPECT_EQ(canvas.at(x, y), (std::array<std::uint8_t, 4>{255, 0, 0, 255}));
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
        auto painter = present::make_software_painter(test::computed_trig(), always(shown));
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

TEST(mesh_painter, software_draws_only_inside_the_views_window) {
    auto view = test::straight_view(64, 40);
    view.window.left = 30, view.window.right = 40, view.window.top = 10, view.window.bottom = 15;
    rgba_canvas canvas(64, 40, 2);
    paint(canvas, test::square(200, {0, 0, 1, 1}), view, 0, 300, 0);
    for (int y = 0; y < canvas.height; ++y)
        for (int x = 0; x < canvas.width; ++x)
            EXPECT_EQ(canvas.drawn(x, y), x >= 60 && x < 82 && y >= 20 && y < 32) << x << "," << y;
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

TEST(mesh_painter, software_paints_inside_the_targets_bracket) {
    const present::mesh_model* shown = nullptr;
    auto painter = present::make_software_painter(test::computed_trig(), always(shown));
    test::expect_bracket_encloses_mesh(*painter, shown);
}

TEST(mesh_painter, a_lost_gpu_hands_the_frame_to_the_software_painter) {
    const auto view = test::straight_view(64, 40);
    const auto model = test::cube(15, {0.2f, 0.4f, 0.6f, 1});
    rgba_canvas soft(64, 40, 2);
    paint(soft, model, view, 3, 250, 4);
    lost_gpu gpu;
    const present::mesh_model* shown = &model;
    auto painter = present::make_gpu_painter(test::computed_trig(), always(shown), gpu);
    rgba_canvas hard(64, 40, 2);
    painter->begin(view, hard.target());
    painter->draw(test::object_at(3, 250, 4, test::identity_q15()));
    painter->end();
    EXPECT_TRUE(gpu.lost());
    EXPECT_EQ(hard.rgba, soft.rgba);
    // A presentation with a lost GPU makes software painters from then on, and draws on two
    // planes at its pixels to a unit.
    auto drawing = present::make_truecolour_presentation(3, always(shown));
    EXPECT_TRUE(drawing->wants_gpu());
    EXPECT_FALSE(present::make_original_presentation()->wants_gpu());
    drawing->use_gpu(&gpu);
    EXPECT_EQ(drawing->pixels_per_unit({}), 3);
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
    EXPECT_EQ(part.points[1].x, 10);
    EXPECT_EQ(part.points[2].y, 10);
    EXPECT_EQ(part.texture, -1);
    EXPECT_TRUE(model.textures.empty());
    EXPECT_EQ(part.colour[2], 1);
    for (const auto& p : part.points) // facing +z, the way the triangle winds
        EXPECT_FLOAT_EQ(p.nz, 1);
}
