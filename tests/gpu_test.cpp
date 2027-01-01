// The GPU path: a Vulkan device through SDL, the mesh painter's shaders, and what it draws read
// back. Without a device the tests are skipped with a message, unless STARSPEED_REQUIRE_GPU=1.
//
// On Linux they run on SDL's `offscreen` video driver (under `dummy` there is no device) and, if
// VK_ICD_FILENAMES is not set already, on lavapipe where it is installed; on Windows on the
// `windows` driver (it has no headless surface).
#include "games/wide/present/surface_looks.h"
#include "gpu_frame_check.h"
#include "gpu_fresh_targets.h"
#include "platform/gpu.h"
#include "platform/gpu_layer.h"
#include "platform/sdl_gpu.h"
#include "platform/sdl_platform.h"
#include "render/pattern.h"
#include "unit/mesh_scenes.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using test::rgba_canvas;

namespace {

void set_variable(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

/// Sets the video driver (and on Linux the Vulkan driver) the GPU tests run on.
void choose_drivers() {
#ifdef _WIN32
    set_variable("SDL_VIDEODRIVER", "windows");
#else
    set_variable("SDL_VIDEODRIVER", "offscreen");
    const char* lavapipe = "/usr/share/vulkan/icd.d/lvp_icd.json";
    if (!std::getenv("VK_ICD_FILENAMES") && std::filesystem::exists(lavapipe))
        set_variable("VK_ICD_FILENAMES", lavapipe);
#endif
}

bool gpu_required() {
    const char* required = std::getenv("STARSPEED_REQUIRE_GPU");
    return required && std::string(required) == "1";
}

/// A lookup that finds `model` for every name.
present::mesh_source always(const present::mesh_model*& model) {
    return [&model](const present::model_ref&) { return model; };
}

class gpu : public ::testing::Test {
protected:
    void SetUp() override {
        choose_drivers();
        auto opened = platform::open_gpu();
        if (!opened) {
            if (gpu_required())
                FAIL() << "STARSPEED_REQUIRE_GPU=1 and no GPU: " << opened.error().message;
            GTEST_SKIP() << "no GPU (" << opened.error().message
                         << "); set STARSPEED_REQUIRE_GPU=1 to fail instead";
        }
        device = std::move(*opened);
    }

    /// Draws `model` at (dx, dy, dz), turned so, with the GPU painter (or, with `software`, the
    /// software one) on `canvas`.
    void paint(rgba_canvas& canvas, const present::mesh_model& model, const present::view3d& view,
               std::int16_t dx, std::int16_t dy, std::int16_t dz, bool software = false) {
        const present::mesh_model* shown = &model;
        auto painter = software ? present::make_software_painter(always(shown))
                                : present::make_gpu_painter(always(shown), device);
        painter->begin(view, canvas.target());
        painter->draw(test::object_at(dx, dy, dz, test::identity_q15()));
        painter->end();
    }

    std::shared_ptr<render::gpu_surface> device;
};

} // namespace

TEST_F(gpu, opens_a_device_and_reads_back_a_clear_layer) {
    EXPECT_FALSE(device->name().empty());
    EXPECT_FALSE(device->lost());
    const auto layer = device->draw_layer(40, 30, {0, 0, 40, 30}, {});
    ASSERT_TRUE(layer) << layer.error().message;
    EXPECT_EQ(layer->width, 40);
    EXPECT_EQ(layer->height, 30);
    ASSERT_EQ(layer->pixels.size(), 40u * 30u * 4u);
    for (const auto byte : layer->pixels)
        ASSERT_EQ(byte, 0);
    EXPECT_FALSE(device->upload_mesh({}, {}));
    EXPECT_FALSE(device->draw_layer(0, 10, {}, {}));
}

TEST_F(gpu, covers_the_same_pixels_as_the_software_painter) {
    for (const int k : {1, 2}) {
        const auto view = test::straight_view(64, 40);
        const auto model = test::square(20.3f, {1, 0, 0, 1});
        rgba_canvas soft(64, 40, k), hard(64, 40, k);
        paint(soft, model, view, 7, 400, -5, true);
        paint(hard, model, view, 7, 400, -5);
        int drawn = 0;
        for (int y = 0; y < soft.height; ++y)
            for (int x = 0; x < soft.width; ++x) {
                EXPECT_EQ(hard.drawn(x, y), soft.drawn(x, y))
                    << "k " << k << " at " << x << "," << y;
                drawn += hard.drawn(x, y);
            }
        EXPECT_GT(drawn, 20 * k * k);
        EXPECT_EQ(hard.at(32 * k, 20 * k), (std::array<std::uint8_t, 4>{255, 0, 0, 255}));
    }
}

TEST_F(gpu, the_targets_bracket_encloses_a_mesh_the_gpu_draws) {
    const present::mesh_model* shown = nullptr;
    auto painter = present::make_gpu_painter(always(shown), device);
    test::expect_bracket_encloses_mesh(*painter, shown);
    EXPECT_FALSE(device->lost());
}

TEST_F(gpu, leaves_out_the_faces_the_software_painter_leaves_out) {
    const auto view = test::straight_view(64, 40);
    auto plate = test::square(20, {1, 0, 0, 1});
    present::bound_mesh(plate);
    plate.closed = true;
    auto box = test::cube(30, {0, 1, 0, 1});
    present::bound_mesh(box);
    auto whole = box;
    whole.closed = true;
    const auto drawn = [&](const present::mesh_model& model, double turn, bool software) {
        const present::mesh_model* shown = &model;
        auto painter = software ? present::make_software_painter(always(shown))
                                : present::make_gpu_painter(always(shown), device);
        rgba_canvas canvas(64, 40, 1);
        auto object = test::object_at(10, 300, 7, test::identity_q15());
        object.real_orientation = games::space3d::real_mat3{
            {{1, 0, 0}, {0, 0.8 * turn, 0.6 * turn}, {0, -0.6 * turn, 0.8 * turn}}};
        painter->begin(view, canvas.target());
        painter->draw(object);
        painter->end();
        int pixels = 0;
        for (int y = 0; y < canvas.height; ++y)
            for (int x = 0; x < canvas.width; ++x)
                pixels += canvas.drawn(x, y);
        return pixels;
    };
    int fronts = 0;
    for (const double turn : {1.0, -1.0}) {
        const int soft = drawn(plate, turn, true), hard = drawn(plate, turn, false);
        EXPECT_EQ(soft > 0, hard > 0) << turn;
        fronts += hard > 0;
        EXPECT_GT(drawn(box, turn, false), 20);
        EXPECT_EQ(drawn(whole, turn, false), drawn(box, turn, false)) << turn;
    }
    EXPECT_EQ(fronts, 1);
}

TEST_F(gpu, draws_a_ball_as_the_software_painter_does) {
    for (const bool in_colour : {false, true})
        for (const bool lit : {false, true}) {
            SCOPED_TRACE(std::string(in_colour ? "in full colour" : "of tones") +
                         (lit ? ", lit" : ""));
            auto view = test::straight_view(64, 40);
            view.shaded = lit;
            view.light = {1000, 300, 300};
            const auto ball = in_colour
                                  ? present::make_ball_model(test::full_face_picture(64), 60, 0.2f)
                                  : present::make_ball_model(test::face_picture(64), 60);
            ASSERT_TRUE(ball) << ball.error().message;
            const present::mesh_model* shown = &*ball;
            rgba_canvas soft(64, 40, 4), hard(64, 40, 4);
            auto object = test::object_at(20, 260, 10, test::identity_q15());
            object.real_orientation =
                games::space3d::real_mat3{{{0.8, 0.6, 0}, {-0.48, 0.64, 0.6}, {0.36, -0.48, 0.8}}};
            for (auto* canvas : {&soft, &hard}) {
                auto painter = canvas == &soft ? present::make_software_painter(always(shown))
                                               : present::make_gpu_painter(always(shown), device);
                painter->begin(view, canvas->target());
                painter->draw(object);
                painter->end();
            }
            const auto apart = [&](int x, int y) {
                int most = 0;
                for (std::size_t c = 0; c < 4; ++c)
                    most = std::max(most, std::abs(soft.at(x, y)[c] - hard.at(x, y)[c]));
                return most;
            };
            int drawn = 0, other = 0;
            for (int y = 0; y < soft.height; ++y)
                for (int x = 0; x < soft.width; ++x) {
                    drawn += soft.drawn(x, y);
                    other += soft.drawn(x, y) != hard.drawn(x, y) || apart(x, y) > (lit ? 2 : 0);
                }
            EXPECT_GT(drawn, 1000);
            // (The GPU's ball is of flat triangles, so its rim and the borders of its faces may
            // differ by a pixel.)
            EXPECT_LT(other, drawn / 20);
            EXPECT_FALSE(device->lost());
        }
}

TEST_F(gpu, keeps_the_nearer_surface_whichever_comes_first) {
    const auto view = test::straight_view(64, 40);
    const auto near_one = test::square(10, {1, 0, 0, 1}), far_one = test::square(30, {0, 1, 0, 1});
    for (const bool near_first : {true, false}) {
        rgba_canvas canvas(64, 40, 1);
        const present::mesh_model* shown = nullptr;
        auto painter = present::make_gpu_painter(always(shown), device);
        painter->begin(view, canvas.target());
        for (int n = 0; n < 2; ++n) {
            const bool near_now = (n == 0) == near_first;
            shown = near_now ? &near_one : &far_one;
            painter->draw(test::object_at(0, near_now ? 300 : 600, 0, test::identity_q15()));
        }
        painter->end();
        EXPECT_EQ(canvas.at(32, 20), (std::array<std::uint8_t, 4>{255, 0, 0, 255})) << near_first;
        EXPECT_EQ(canvas.at(37, 20), (std::array<std::uint8_t, 4>{0, 255, 0, 255})) << near_first;
    }
}

TEST_F(gpu, paints_a_mesh_with_its_picture_and_the_games_light) {
    auto view = test::straight_view(64, 40);
    auto model = test::square(60, {1, 1, 1, 1});
    content::image checks;
    checks.width = checks.height = 2;
    checks.format = content::pixel_format::rgba8;
    checks.pixels = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 0, 255};
    model.textures.push_back(checks);
    model.parts[0].texture = 0;
    rgba_canvas canvas(64, 40, 1);
    paint(canvas, model, view, 0, 300, 0);
    // The picture's top left is the square's top left, as the screen shows it.
    EXPECT_EQ(canvas.at(20, 10), (std::array<std::uint8_t, 4>{255, 0, 0, 255}));
    EXPECT_EQ(canvas.at(44, 10), (std::array<std::uint8_t, 4>{0, 255, 0, 255}));
    EXPECT_EQ(canvas.at(20, 30), (std::array<std::uint8_t, 4>{0, 0, 255, 255}));
    EXPECT_EQ(canvas.at(44, 30), (std::array<std::uint8_t, 4>{255, 255, 0, 255}));
    // Lit across: only the light every face has.
    view.shaded = true;
    view.light = {100, 0, 0};
    rgba_canvas dim(64, 40, 1);
    paint(dim, test::square(20, {1, 1, 1, 1}), view, 0, 300, 0);
    EXPECT_NEAR(dim.at(32, 20)[0], 0.35 * 255, 1.5);
    view.light = {0, 0, 100};
    rgba_canvas bright(64, 40, 1);
    paint(bright, test::square(20, {1, 1, 1, 1}), view, 0, 300, 0);
    EXPECT_EQ(bright.at(32, 20)[0], 255);
}

TEST_F(gpu, gpu_and_software_agree_on_a_colour_run) {
    auto view = test::straight_view(64, 40);
    view.shaded = true;
    auto model = test::square(20, {1, 1, 1, 1});
    model.parts[0].run = {{10, 0, 200}, {20, 1, 0}, {30, 2, 0}, {40, 3, 0}, {50, 4, 0}};
    // (Lights that are not on a step's edge: 1, 0.8, 0.6, 0.4, 0.2 towards, and turned away.)
    for (const auto& light : {std::array{0, 1000}, std::array{590, 810}, std::array{790, 610},
                              std::array{910, 410}, std::array{975, 210}, std::array{600, -800}}) {
        view.light = {static_cast<std::int16_t>(light[0]), 0, static_cast<std::int16_t>(light[1])};
        rgba_canvas soft(64, 40, 1), hard(64, 40, 1);
        paint(soft, model, view, 0, 300, 0, true);
        paint(hard, model, view, 0, 300, 0);
        EXPECT_EQ(hard.at(32, 20), soft.at(32, 20)) << light[0] << " " << light[1];
        EXPECT_EQ(hard.at(20, 12), soft.at(20, 12)) << light[0] << " " << light[1];
    }
    EXPECT_FALSE(device->lost());
    // A run of one shows its colour however it is lit, and a part without a run is lit as before.
    model.parts[0].run = {{77, 66, 55}};
    view.light = {1000, 0, 0};
    rgba_canvas one(64, 40, 1);
    paint(one, model, view, 0, 300, 0);
    EXPECT_EQ(one.at(32, 20), (std::array<std::uint8_t, 4>{77, 66, 55, 255}));
    model.parts[0].run.clear();
    rgba_canvas none(64, 40, 1);
    paint(none, model, view, 0, 300, 0);
    EXPECT_NEAR(none.at(32, 20)[0], 0.35 * 255, 1.5);
}

TEST_F(gpu, the_sun_throws_a_near_plates_shadow_on_a_far_one) {
    // A small plate in front of a large one, the sun beyond the eye's right shoulder: the small
    // one's shadow falls to the left of it on the large one, which is lit on the other side.
    auto view = test::straight_view(320, 200);
    view.shaded = true;
    view.light = {0, 0, 1000};
    const auto plate = [](float half) {
        auto model = test::square(half, {1, 1, 1, 1});
        model.box = {{-half, -half, -1}, {half, half, 1}};
        return model;
    };
    const auto near = plate(20), far = plate(90);
    const present::mesh_model* shown = &near;
    const auto draw = [&](rgba_canvas& canvas) {
        auto painter = present::make_gpu_painter(always(shown), device);
        painter->begin(view, canvas.target());
        for (const auto& [model, distance] : {std::pair{&near, 200}, std::pair{&far, 260}}) {
            shown = model;
            auto object = test::object_at(0, static_cast<std::int16_t>(distance), 0,
                                          test::identity_q15());
            object.sunlit = true;
            painter->draw(object);
        }
        painter->end();
    };
    rgba_canvas unlit(320, 200, 1);
    draw(unlit);
    EXPECT_EQ(unlit.at(132, 100), unlit.at(188, 100)) << "no sun: nothing is shaded";
    EXPECT_GT(unlit.at(132, 100)[0], 150);
    render::sun_light sun;
    sun.toward = {0.7071, 0.0, 0.7071};
    view.sun = sun;
    rgba_canvas lit(320, 200, 1);
    draw(lit);
    EXPECT_FALSE(device->lost());
    EXPECT_NEAR(lit.at(132, 100)[0], sun.ambient * 255, 3) << "in the near plate's shadow";
    EXPECT_GT(lit.at(188, 100)[0], 150) << "facing the sun";
}

TEST_F(gpu, what_a_picture_cuts_out_of_a_mesh_is_not_there_and_throws_no_shadow) {
    // As above, the near plate painted red in its upper half and cut away in its lower.
    auto view = test::straight_view(320, 200);
    view.shaded = true;
    view.light = {0, 0, 1000};
    const auto plate = [](float half) {
        auto model = test::square(half, {1, 1, 1, 1});
        model.box = {{-half, -half, -1}, {half, half, 1}};
        return model;
    };
    auto near = plate(20);
    auto far = plate(90);
    content::image half;
    half.width = 1, half.height = 2;
    half.format = content::pixel_format::rgba8;
    half.pixels = {255, 0, 0, 200, 255, 0, 0, 100};
    near.textures.push_back(half);
    near.parts[0].texture = 0;
    near.parts[0].cutoff = 0.5f;
    const present::mesh_model* shown = &near;
    const auto draw = [&](rgba_canvas& canvas) {
        auto painter = present::make_gpu_painter(always(shown), device);
        painter->begin(view, canvas.target());
        for (const auto& [model, distance] : {std::pair{&near, 200}, std::pair{&far, 260}}) {
            shown = model;
            auto object =
                test::object_at(0, static_cast<std::int16_t>(distance), 0, test::identity_q15());
            object.sunlit = true;
            painter->draw(object);
        }
        painter->end();
    };
    const std::array<std::uint8_t, 4> red{255, 0, 0, 255};
    rgba_canvas unlit(320, 200, 1);
    draw(unlit);
    EXPECT_EQ(unlit.at(160, 90), red) << "what is left of it is solid";
    EXPECT_EQ(unlit.at(160, 110), unlit.at(188, 110)) << "the far plate shows through the rest";
    render::sun_light sun;
    sun.toward = {0.7071, 0.0, 0.7071};
    view.sun = sun;
    rgba_canvas lit(320, 200, 1);
    draw(lit);
    EXPECT_FALSE(device->lost());
    EXPECT_EQ(lit.at(160, 90)[1], 0);
    EXPECT_EQ(lit.at(160, 110), lit.at(188, 110));
    EXPECT_NEAR(lit.at(132, 96)[0], sun.ambient * 255, 3) << "in the shadow of what is left";
    EXPECT_GT(lit.at(132, 104)[0], 150) << "the sun falls through the hole";
    // With a marking the shaders are others, and cut the same.
    auto lined = std::make_shared<render::pattern>();
    content::image grey;
    grey.width = grey.height = 1;
    grey.format = content::pixel_format::indexed8;
    grey.pixels = {render::middle_grey};
    lined->levels.push_back(grey);
    near.patterns.push_back(lined);
    near.parts[0].pattern = 0;
    near.parts[0].strength = 0.5f;
    view.sun.reset();
    rgba_canvas patterned(320, 200, 1);
    draw(patterned);
    EXPECT_EQ(patterned.at(160, 90), red);
    EXPECT_EQ(patterned.at(160, 110), patterned.at(188, 110));
    view.sun = sun;
    rgba_canvas both(320, 200, 1);
    draw(both);
    EXPECT_EQ(both.at(160, 90)[1], 0);
    EXPECT_EQ(both.at(160, 110), both.at(188, 110));
    EXPECT_FALSE(device->lost());
}

namespace {

/// The device, passed through, keeping the draws of the last layer laid over a target.
class capturing final : public render::gpu_surface {
public:
    explicit capturing(std::shared_ptr<render::gpu_surface> d) : d_(std::move(d)) {}
    std::string name() const override { return d_->name(); }
    bool lost() const override { return d_->lost(); }
    core::result<int> upload_mesh(std::span<const render::gpu_vertex> points,
                                  std::span<const std::uint32_t> indices) override {
        return d_->upload_mesh(points, indices);
    }
    core::result<int> upload_texture(const content::image& rgba) override {
        return d_->upload_texture(rgba);
    }
    void release_mesh(int mesh) override { d_->release_mesh(mesh); }
    void release_texture(int texture) override { d_->release_texture(texture); }
    core::result<content::image> draw_layer(int width, int height, const render::rect& scissor,
                                            std::span<const render::gpu_draw> draws) override {
        return d_->draw_layer(width, height, scissor, draws);
    }
    core::result<void> draw_layer_over(int width, int height, const render::rect& scissor,
                                       std::span<const render::gpu_draw> draws,
                                       std::uint8_t* target) override {
        draws_.assign(draws.begin(), draws.end());
        cut_ = scissor;
        return d_->draw_layer_over(width, height, scissor, draws, target);
    }
    std::vector<render::gpu_draw> draws_;
    render::rect cut_{};

private:
    std::shared_ptr<render::gpu_surface> d_;
};

} // namespace

TEST_F(gpu, a_narrow_cone_lights_what_it_points_at_as_fully_as_a_lamp_all_round) {
    auto view = test::straight_view(320, 200);
    view.shaded = true;
    view.light = {0, 0, 1000};
    auto plate = test::square(90, {0.4f, 0.4f, 0.4f, 1});
    plate.box = {{-90, -90, -1}, {90, 90, 1}};
    for (auto& point : plate.parts[0].points)
        point.nz = 1;
    const present::mesh_model* shown = &plate;
    const auto draw = [&](rgba_canvas& canvas) {
        auto painter = present::make_gpu_painter(always(shown), device);
        painter->begin(view, canvas.target());
        auto object = test::object_at(0, 260, 0, test::identity_q15());
        object.sunlit = true;
        painter->draw(object);
        painter->end();
    };
    // (Far enough off the plate that half a pixel is a small part of the cone.)
    render::lamp white;
    white.at = {0, 0, -160};
    white.reach = 300;
    view.lamps = {white};
    rgba_canvas round(320, 200, 1);
    draw(round);
    view.lamps[0].facing = {0, 0, -1};
    view.lamps[0].cone_cos = 0.9848f; // 10 degrees
    rgba_canvas narrow(320, 200, 1);
    draw(narrow);
    EXPECT_NEAR(narrow.at(160, 100)[0], round.at(160, 100)[0], 3) << "on the cone's axis";
    EXPECT_LT(narrow.at(132, 100)[0], round.at(132, 100)[0]) << "outside the cone";
}

TEST_F(gpu, shadow_maps_are_drawn_once_a_picture_and_hold_only_what_falls_on_them) {
    auto view = test::straight_view(320, 200);
    view.shaded = true;
    view.light = {0, 0, 1000};
    auto plate = test::square(90, {1, 1, 1, 1});
    plate.box = {{-90, -90, -1}, {90, 90, 1}};
    const present::mesh_model* shown = &plate;
    render::sun_light sun;
    sun.toward = {0.0, 0.0, 1.0};
    view.sun = sun;
    auto through = std::make_shared<capturing>(device);
    rgba_canvas canvas(320, 200, 1);
    auto painter = present::make_gpu_painter(always(shown), through);
    painter->begin(view, canvas.target());
    // Two plates far apart, one of them out of the picture: it falls in the map of everything
    // and not in that of the craft looked at.
    for (const std::int16_t across : {0, 30000}) {
        auto object = test::object_at(across, 260, 0, test::identity_q15());
        object.sunlit = true;
        painter->draw(object);
    }
    const auto before = device->shadows_drawn();
    painter->end();
    const auto once = device->shadows_drawn();
    ASSERT_FALSE(through->draws_.empty());
    const auto pass = through->draws_.front().sun;
    ASSERT_TRUE(pass);
    ASSERT_EQ(pass->casters.size(), 2u);
    EXPECT_NE(pass->casters[1].maps, pass->casters[0].maps);
    const auto maps = once.maps - before.maps;
    EXPECT_GE(maps, 1u);
    EXPECT_LT(once.casters - before.casters, 2 * maps) << "the far plate is left out of a map";
    // The same picture drawn again, in a command buffer of its own (as each sample of it is
    // where the layer is not drawn whole): the maps are not drawn again.
    ASSERT_TRUE(device->draw_layer(320, 200, through->cut_, through->draws_));
    EXPECT_EQ(device->shadows_drawn().maps, once.maps);
}

TEST_F(gpu, without_room_for_shadow_maps_the_lamps_and_the_sun_still_light) {
    auto view = test::straight_view(320, 200);
    view.shaded = true;
    view.light = {0, 0, 1000};
    auto plate = test::square(90, {0.4f, 0.4f, 0.4f, 1});
    plate.box = {{-90, -90, -1}, {90, 90, 1}};
    for (auto& point : plate.parts[0].points)
        point.nz = 1;
    const present::mesh_model* shown = &plate;
    render::sun_light sun;
    sun.toward = {0.7071, 0.0, 0.7071};
    view.sun = sun;
    render::lamp red;
    red.at = {-60, 0, -230};
    red.colour = {1, 0, 0};
    red.reach = 80;
    view.lamps = {red};
    const auto draw = [&](rgba_canvas& canvas) {
        auto painter = present::make_gpu_painter(always(shown), device);
        painter->begin(view, canvas.target());
        auto object = test::object_at(0, 260, 0, test::identity_q15());
        object.sunlit = true;
        painter->draw(object);
        painter->end();
    };
    rgba_canvas with(320, 200, 1);
    draw(with);
    device->refuse_shadow_maps(1);
    const auto before = device->shadows_drawn();
    rgba_canvas without(320, 200, 1);
    draw(without);
    draw(without);
    EXPECT_FALSE(device->lost());
    EXPECT_EQ(device->shadows_drawn().maps, before.maps);
    // (A lone plate throws no shadow on itself: lit the same with maps and without.)
    for (const int x : {132, 188})
        EXPECT_NEAR(without.at(x, 100)[0], with.at(x, 100)[0], 3) << x;
    EXPECT_GT(without.at(132, 100)[0], without.at(188, 100)[0] + 20) << "the lamp";
}

TEST_F(gpu, a_lamp_lights_the_side_turned_to_it_up_to_its_reach_without_a_sun) {
    auto view = test::straight_view(320, 200);
    view.shaded = true;
    view.light = {0, 0, 1000};
    auto plate = test::square(90, {0.4f, 0.4f, 0.4f, 1});
    plate.box = {{-90, -90, -1}, {90, 90, 1}};
    for (auto& point : plate.parts[0].points)
        point.nz = 1;
    const present::mesh_model* shown = &plate;
    const auto draw = [&](rgba_canvas& canvas) {
        auto painter = present::make_gpu_painter(always(shown), device);
        painter->begin(view, canvas.target());
        auto object = test::object_at(0, 260, 0, test::identity_q15());
        object.sunlit = true;
        painter->draw(object);
        painter->end();
    };
    rgba_canvas unlit(320, 200, 1);
    draw(unlit);
    // A red lamp 30 in front of the plate, left of its middle (the objects' axes: the eye looks
    // along -z).
    render::lamp red;
    red.at = {-60, 0, -230};
    red.colour = {1, 0, 0};
    red.reach = 80;
    view.lamps = {red};
    rgba_canvas lit(320, 200, 1);
    draw(lit);
    EXPECT_FALSE(device->lost());
    EXPECT_GT(lit.at(132, 100)[0], unlit.at(132, 100)[0] + 20) << "near the lamp";
    EXPECT_EQ(lit.at(188, 100), unlit.at(188, 100)) << "out of its reach";
    // Behind the plate it lights nothing that is seen.
    view.lamps[0].at = {-60, 0, -290};
    rgba_canvas behind(320, 200, 1);
    draw(behind);
    EXPECT_EQ(behind.at(132, 100), unlit.at(132, 100));
}

TEST_F(gpu, a_coloured_lamp_tints_a_hull_and_one_that_is_dark_takes_no_others_place) {
    auto view = test::straight_view(320, 200);
    view.shaded = true;
    view.light = {0, 0, 1000};
    auto plate = test::square(90, {0.4f, 0.4f, 0.4f, 1});
    plate.box = {{-90, -90, -1}, {90, 90, 1}};
    for (auto& point : plate.parts[0].points)
        point.nz = 1;
    const present::mesh_model* shown = &plate;
    // What the middle of the plate gains by `lamps`, each channel.
    const auto gained = [&](const std::vector<render::lamp>& lamps) {
        std::array<int, 3> out{};
        for (const bool lit : {false, true}) {
            view.lamps = lit ? lamps : std::vector<render::lamp>{};
            rgba_canvas canvas(320, 200, 1);
            auto painter = present::make_gpu_painter(always(shown), device);
            painter->begin(view, canvas.target());
            auto object = test::object_at(0, 260, 0, test::identity_q15());
            object.sunlit = true;
            painter->draw(object);
            painter->end();
            for (std::size_t c = 0; c < 3; ++c)
                out[c] += (lit ? 1 : -1) * int{canvas.at(160, 100)[c]};
        }
        return out;
    };
    const auto lamp = [](const std::array<float, 3>& colour) {
        render::lamp out;
        out.at = {0, 0, -160};
        out.reach = 300;
        out.colour = colour;
        return out;
    };
    const auto white = gained({lamp({1, 1, 1})}), red = gained({lamp({1, 0, 0})});
    EXPECT_GT(red[1], 0) << "not in its one colour alone";
    EXPECT_GT(red[0], 2 * red[1]);
    EXPECT_LT(red[0], white[0]) << "less than a white one";
    // As many dark ones as light a picture, before the one that shines.
    std::vector<render::lamp> many(render::most_lamps, lamp({0, 0, 0}));
    many.push_back(lamp({1, 0, 0}));
    EXPECT_EQ(gained(many), red);
    EXPECT_FALSE(device->lost());
}

TEST_F(gpu, a_part_that_shines_glints_where_it_mirrors_the_light_to_the_eye) {
    auto view = test::straight_view(320, 200);
    view.shaded = true;
    view.light = {0, 0, 1000};
    const auto plate = [](float shine) {
        auto model = test::square(90, {0.4f, 0.4f, 0.4f, 1});
        model.box = {{-90, -90, -1}, {90, 90, 1}};
        for (auto& point : model.parts[0].points)
            point.nz = 1;
        model.parts[0].shine = shine;
        return model;
    };
    const auto draw = [&](const present::mesh_model& model) {
        rgba_canvas canvas(320, 200, 1);
        const present::mesh_model* shown = &model;
        auto painter = present::make_gpu_painter(always(shown), device);
        painter->begin(view, canvas.target());
        auto object = test::object_at(0, 260, 0, test::identity_q15());
        object.sunlit = true;
        painter->draw(object);
        painter->end();
        return canvas;
    };
    const auto dull = plate(0), bright = plate(0.8f);
    auto lamp_part = bright;
    lamp_part.parts[0].lamp = true;
    // The sun behind the eye: the plate's middle mirrors it to the eye, its sides do not.
    render::sun_light sun;
    sun.toward = {0, 0, 1};
    view.sun = sun;
    const auto without = draw(bright);
    EXPECT_EQ(without.rgba, draw(dull).rgba) << "a view with no shine";
    view.shine = 1;
    const auto lit = draw(bright);
    EXPECT_NEAR(lit.at(160, 100)[0], 0.4 * 255 + 0.8 * 0.6 * 255, 4) << "the glint";
    EXPECT_EQ(draw(dull).rgba, without.rgba) << "a dull part";
    EXPECT_EQ(draw(lamp_part).at(160, 100)[0], 102) << "a lamp has no glint";
    // The sun to one side: the middle mirrors it past the eye.
    view.sun->toward = {0.7071, 0.0, 0.7071};
    EXPECT_EQ(draw(bright).at(160, 100), draw(dull).at(160, 100));
    // A lamp without a sun, beside the eye: its glint is on the plate half way to it.
    view.sun.reset();
    render::lamp lamp;
    lamp.reach = 900;
    lamp.colour = {1, 0, 0};
    view.lamps = {lamp};
    const auto by_lamp = draw(bright), by_lamp_dull = draw(dull);
    EXPECT_GT(by_lamp.at(160, 100)[0], by_lamp_dull.at(160, 100)[0] + 30);
    const auto brought = [&](std::size_t c) {
        return by_lamp.at(160, 100)[c] - by_lamp_dull.at(160, 100)[c];
    };
    EXPECT_GT(brought(0), 2 * brought(1)) << "in the lamp's colour";
    // On a colour run the glint is the run's last colour.
    view.lamps.clear();
    view.sun = sun;
    view.sun->turned = 0.5f;
    auto stepped = plate(1);
    stepped.parts[0].run = {{10, 0, 0}, {20, 0, 0}, {30, 0, 0}, {40, 0, 0}, {50, 60, 70}};
    view.shine = 2;
    const auto run = draw(stepped).at(160, 100);
    EXPECT_NEAR(run[0], 50, 1);
    EXPECT_NEAR(run[1], 60, 1);
    EXPECT_NEAR(run[2], 70, 1);
}

TEST_F(gpu, the_strongest_cones_throw_shadows_where_the_view_asks_for_them) {
    // A small plate half way between a cone lamp at the eye's left and a large plate behind.
    auto view = test::straight_view(320, 200);
    view.shaded = true;
    view.light = {0, 0, 1000};
    const auto plate = [](float half) {
        auto model = test::square(half, {0.4f, 0.4f, 0.4f, 1});
        model.box = {{-half, -half, -1}, {half, half, 1}};
        for (auto& point : model.parts[0].points)
            point.nz = 1;
        return model;
    };
    const auto small = plate(10), large = plate(120);
    const auto draw = [&] {
        rgba_canvas canvas(320, 200, 1);
        const present::mesh_model* shown = &small;
        auto painter = present::make_gpu_painter(always(shown), device);
        painter->begin(view, canvas.target());
        for (const auto& [model, x, away] :
             {std::tuple{&small, -40, 130}, std::tuple{&large, 0, 260}}) {
            shown = model;
            auto object = test::object_at(static_cast<std::int16_t>(x),
                                          static_cast<std::int16_t>(away), 0, test::identity_q15());
            object.sunlit = true;
            painter->draw(object);
        }
        painter->end();
        return canvas;
    };
    render::lamp cone;
    cone.at = {-80, 0, 0};
    cone.reach = 900;
    cone.facing = {0.2941f, 0, -0.9558f}; // (at the small plate's middle)
    cone.cone_cos = 0.8f;
    view.lamps = {cone};
    const auto open = draw();
    view.lamp_shadows = 2;
    const auto before = device->shadows_drawn();
    const auto shaded = draw();
    EXPECT_EQ(device->shadows_drawn().maps - before.maps, 1u) << "one lamp, and no sun";
    // The shadow falls on the large plate at its middle, where the eye sees past the small one.
    ASSERT_GT(open.at(160, 100)[0], 80);
    EXPECT_NEAR(shaded.at(160, 100)[0], 0.4 * 255, 40);
    EXPECT_LT(shaded.at(160, 100)[0] + 15, open.at(160, 100)[0]) << "in the shadow";
    EXPECT_NEAR(shaded.at(160, 60)[0], open.at(160, 60)[0], 1) << "beside it";
    // What is nearer to the lamp than its housing throws none.
    view.lamps[0].clear = 200;
    EXPECT_NEAR(draw().at(160, 100)[0], open.at(160, 100)[0], 1);
    view.lamps[0].clear = 0;
    // A lamp all round throws none, and no map is drawn for it.
    view.lamps[0].cone_cos = -2;
    const auto all_round = device->shadows_drawn();
    draw();
    EXPECT_EQ(device->shadows_drawn().maps, all_round.maps);
    // Three cones as strong: two maps, and the shadows of neither whole.
    view.lamps[0].cone_cos = 0.8f;
    view.lamps = {view.lamps[0], view.lamps[0], view.lamps[0]};
    const auto three = device->shadows_drawn();
    draw();
    EXPECT_EQ(device->shadows_drawn().maps - three.maps, 2u);
    // Without room for the maps the lamps light on.
    view.lamps = {cone};
    device->refuse_shadow_maps(1);
    EXPECT_NEAR(draw().at(160, 100)[0], open.at(160, 100)[0], 1);
    EXPECT_FALSE(device->lost());
}

TEST_F(gpu, a_flat_plate_throws_no_shadow_on_itself_however_soft_the_edges_are) {
    auto view = test::straight_view(320, 200);
    view.shaded = true;
    view.light = {0, 0, 1000};
    auto plate = test::square(400, {0.4f, 0.4f, 0.4f, 1});
    plate.box = {{-400, -400, -1}, {400, 400, 1}};
    for (auto& point : plate.parts[0].points)
        point.nz = 1;
    const present::mesh_model* shown = &plate;
    const auto draw = [&] {
        rgba_canvas canvas(320, 200, 1);
        auto painter = present::make_gpu_painter(always(shown), device);
        painter->begin(view, canvas.target());
        auto object = test::object_at(0, 260, 0, test::identity_q15());
        object.sunlit = true;
        painter->draw(object);
        painter->end();
        return canvas;
    };
    constexpr double degree = 3.14159265358979 / 180;
    for (const float soft : {0.0f, 1.0f, 2.0f}) {
        // A cone lamp over the plate, upright and tilted; the sun is behind the plate.
        render::sun_light sun;
        sun.toward = {0, 0, -1};
        sun.soft = soft;
        view.sun = sun;
        for (const double height : {200.0, 60.0, 20.0, 6.0})
            for (const double tilt : {0.0, 45.0, 75.0})
                for (const double cone : {58.0, 20.0}) {
                    render::lamp lamp;
                    lamp.at = {-100, 0, -260 + height};
                    lamp.reach = 900;
                    lamp.strength = 2;
                    lamp.facing = {static_cast<float>(std::sin(tilt * degree)), 0,
                                   static_cast<float>(-std::cos(tilt * degree))};
                    lamp.cone_cos = static_cast<float>(std::cos(cone * degree));
                    view.lamps = {lamp};
                    view.lamp_shadows = 0;
                    const auto open = draw();
                    view.lamp_shadows = 2;
                    const auto shaded = draw();
                    int darker = 0;
                    for (int y = 0; y < 200; ++y)
                        for (int x = 0; x < 320; ++x)
                            darker += open.at(x, y)[0] > shaded.at(x, y)[0] + 2;
                    EXPECT_EQ(darker, 0) << "soft " << soft << ", height " << height << ", tilt "
                                         << tilt << ", cone " << cone;
                }
        // The sun, from straight on to grazing.
        view.lamps.clear();
        view.lamp_shadows = 0;
        view.sun->map_size = 2048;
        for (const double off : {0.0, 30.0, 60.0, 75.0, 85.0}) {
            view.sun->toward = {std::sin(off * degree), 0, std::cos(off * degree)};
            const auto lit = draw();
            int least = 255, most = 0;
            for (int y = 0; y < 200; ++y)
                for (int x = 0; x < 320; ++x) {
                    least = std::min<int>(least, lit.at(x, y)[0]);
                    most = std::max<int>(most, lit.at(x, y)[0]);
                }
            EXPECT_LE(most - least, 1) << "soft " << soft << ", the sun " << off << " degrees off";
        }
    }
}

TEST_F(gpu, the_lamps_shadows_are_as_soft_without_a_sun_as_with_one) {
    auto view = test::straight_view(320, 200);
    view.shaded = true;
    view.light = {0, 0, -1000}; // (behind the plates, as the sun: the lamp alone lights them)
    const auto plate = [](float half) {
        auto model = test::square(half, {0.4f, 0.4f, 0.4f, 1});
        model.box = {{-half, -half, -1}, {half, half, 1}};
        for (auto& point : model.parts[0].points)
            point.nz = 1;
        return model;
    };
    const auto small = plate(10), large = plate(120);
    render::lamp cone;
    cone.at = {-80, 0, 0};
    cone.reach = 900;
    cone.facing = {0.2941f, 0, -0.9558f};
    cone.cone_cos = 0.5f;
    view.lamps = {cone};
    view.lamp_shadows = 2;
    // The pixels along the shadow's edge that are neither wholly in it nor out of it.
    const auto edge = [&] {
        rgba_canvas canvas(1280, 800, 4);
        const present::mesh_model* shown = &small;
        auto painter = present::make_gpu_painter(always(shown), device);
        painter->begin(view, canvas.target());
        for (const auto& [model, x, away] :
             {std::tuple{&small, -40, 130}, std::tuple{&large, 0, 260}}) {
            shown = model;
            auto object = test::object_at(static_cast<std::int16_t>(x),
                                          static_cast<std::int16_t>(away), 0, test::identity_q15());
            object.sunlit = true;
            painter->draw(object);
        }
        painter->end();
        const int dark = canvas.at(640, 400)[0], light = canvas.at(740, 400)[0];
        EXPECT_GT(light, dark + 20);
        int between = 0;
        for (int x = 640; x < 740; ++x)
            between += canvas.at(x, 400)[0] > dark + 5 && canvas.at(x, 400)[0] < light - 5;
        return between;
    };
    const int sharp = edge();
    view.lamp_soft = 2;
    const int soft = edge();
    EXPECT_GT(soft, sharp + 1);
    render::sun_light sun;
    sun.toward = {0, 0, -1};
    sun.soft = 2;
    view.sun = sun;
    EXPECT_NEAR(edge(), soft, 1);
}

namespace {

/// A wall, and particles of each shape before it, behind it and beside it over nothing, with a second
/// pass in a corner whose depths are its own.
struct walled_particles {
    enum class part { all, no_particles, no_meshes, first_pass, second_pass };

    present::view3d view = test::straight_view(64, 40);
    present::mesh_model wall = test::square(6, {0, 0, 1, 1});

    walled_particles() {
        for (int i = 0; i < 24; ++i) {
            present::view_particle p;
            p.at = p.tail = {-20.0 + i * 1.7, -9.0 + (i * 7) % 18, i % 3 == 0 ? -150.0 : -80.0};
            p.shape = static_cast<render::particle_shape>(i % 3);
            if (p.shape == render::particle_shape::streak)
                p.tail[0] -= 4, p.tail[1] += 2;
            p.radius = 0.5f + 0.2f * static_cast<float>(i % 7);
            p.rgba = {255, static_cast<std::uint8_t>(i * 10), 0,
                      static_cast<std::uint8_t>(80 + i * 7)};
            view.particles.push_back(p);
        }
    }

    /// The layer's picture, drawn by `device`, or by the software painter where it is null.
    content::image draw(const std::shared_ptr<render::gpu_surface>& device, int samples,
                        part drawn = part::all) const {
        render::mesh_layer layer;
        layer.start(64 * 4, 40 * 4, samples);
        rgba_canvas canvas(64, 40, 4);
        auto target = canvas.target();
        target.rgba = layer.pixels();
        target.layer = &layer;
        const present::mesh_model* shown = &wall;
        auto painter = device ? present::make_gpu_painter(always(shown), device)
                              : present::make_software_painter(always(shown));
        const auto object = test::object_at(0, 100, 0, test::identity_q15());
        auto first = view;
        if (drawn == part::no_particles || drawn == part::second_pass)
            first.particles.clear();
        painter->begin(first, target);
        if (drawn != part::no_meshes && drawn != part::second_pass)
            painter->draw(object);
        painter->end();
        auto corner = test::straight_view(64, 40);
        corner.window = {0, 30, 9, 39, 5, 35};
        painter->begin(corner, target);
        if (drawn != part::no_meshes && drawn != part::first_pass)
            painter->draw(object);
        painter->end();
        return layer.picture();
    }
};

/// An edge pixel may round to the other side: a layer with fewer channels off than this is right.
constexpr std::size_t channels_allowed = 30;

/// How many channels of the pixel `at` differ. (Colours are told by what they come to over black: a
/// nearly clear one's own rounds.)
std::size_t channels_off(const content::image& drawn, const content::image& truth, std::size_t at) {
    const auto* a = &drawn.pixels[at * 4];
    const auto* b = &truth.pixels[at * 4];
    std::size_t off = std::abs(a[3] - b[3]) > 4;
    for (std::size_t c = 0; c < 3; ++c)
        off += std::abs(a[c] * a[3] - b[c] * b[3]) > 5 * 255;
    return off;
}

std::size_t channels_off(const content::image& drawn, const content::image& truth) {
    std::size_t off = 0;
    for (std::size_t at = 0; at < truth.pixels.size() / 4; ++at)
        off += channels_off(drawn, truth, at);
    return off;
}

/// What is told where `drawn`, the last layer `device` drew of `scene`, is not the software
/// painter's `truth`: where the wrong pixels are, how many of them hold what the layer has without
/// one of its parts, and which step is at fault. The layer is read again undrawn (right then: the
/// read back was wrong, not the drawing), its particles' own picture is compared with that of the
/// layer drawn again (the same then: they were laid over wrongly, or the meshes were wrong), and it
/// is drawn again on this device and on another, and by the software painter (other than `truth`
/// then: that was wrong). Last, other pictures are drawn on fresh textures for `fresh_seconds`
/// (none where 0).
std::string told_of_layer(const walled_particles& scene, int samples,
                          const std::shared_ptr<render::gpu_surface>& device,
                          const content::image& drawn, const content::image& truth,
                          double fresh_seconds = test::fresh_targets_seconds) {
    using part = walled_particles::part;
    const int linked = SDL_GetVersion();
    std::string out = "on " + device->name() + ", " + device->driver_version() + ", SDL " +
                      std::to_string(SDL_VERSIONNUM_MAJOR(linked)) + "." +
                      std::to_string(SDL_VERSIONNUM_MINOR(linked)) + "." +
                      std::to_string(SDL_VERSIONNUM_MICRO(linked)) +
                      (device->lost() ? ", the device lost" : "") + "\n  " +
                      test::told_difference(drawn, truth);
    std::vector<std::size_t> wrong;
    for (std::size_t at = 0; at < truth.pixels.size() / 4; ++at)
        if (channels_off(drawn, truth, at) > 0)
            wrong.push_back(at);
    out += "\n  of " + std::to_string(wrong.size()) + " pixels wrong beyond rounding, as many hold";
    const auto count = [&](const char* what, const content::image& other) {
        const auto held = std::ranges::count_if(
            wrong, [&](std::size_t at) { return channels_off(drawn, other, at) == 0; });
        out += std::string(" ") + what + ": " + std::to_string(held) + ";";
    };
    auto nothing = truth;
    std::ranges::fill(nothing.pixels, std::uint8_t{0});
    count("nothing", nothing);
    count("the layer without its particles", scene.draw(nullptr, samples, part::no_particles));
    count("without its meshes", scene.draw(nullptr, samples, part::no_meshes));
    count("the first pass alone", scene.draw(nullptr, samples, part::first_pass));
    count("the second pass alone", scene.draw(nullptr, samples, part::second_pass));
    // (A mark for each square of eight by eight pixels.)
    constexpr int side = 8;
    const int across = truth.width / side, down = truth.height / side;
    std::vector<int> squares(static_cast<std::size_t>(across * down));
    for (const auto at : wrong) {
        const int x = static_cast<int>(at) % truth.width, y = static_cast<int>(at) / truth.width;
        ++squares[static_cast<std::size_t>(y / side * across + x / side)];
    }
    out += "\n  where (a square is 8 x 8 pixels; . none wrong, 1 to 9 tenths of it, # all):";
    for (std::size_t n = 0; n < squares.size(); ++n) {
        if (n % static_cast<std::size_t>(across) == 0)
            out += "\n    ";
        const int tenths = std::clamp(squares[n] * 10 / (side * side), 1, 9);
        out += squares[n] == 0             ? '.'
               : squares[n] == side * side ? '#'
                                           : static_cast<char>('0' + tenths);
    }
    auto* surface = platform::sdl_surface_of(*device);
    std::string error;
    const auto held = [&](bool particles) {
        const auto* with = surface ? surface->layers_drawn_with() : nullptr;
        auto* cmd = with ? SDL_AcquireGPUCommandBuffer(surface->device()) : nullptr;
        return cmd ? test::read_texture(surface->device(), cmd,
                                        particles ? with->particles() : with->texture(),
                                        truth.width, truth.height, error)
                   : content::image{};
    };
    const auto told = [&](const content::image& p) {
        if (p.pixels.size() != truth.pixels.size())
            return "no picture (" + error + ")";
        const auto off = channels_off(p, truth);
        return off < channels_allowed     ? std::string("right")
               : p.pixels == drawn.pixels ? "the same wrong picture"
                                          : std::to_string(off) + " channels off";
    };
    out += "\n  " + test::told_blocks(drawn, truth);
    if (surface)
        out += "\n  " + test::told_of_laid(*surface, truth);
    out += "\n  read again: " + told(held(false));
    const auto particles = held(true);
    out += "\n  drawn again: " + told(scene.draw(device, samples));
    out += "\n  the particles' own picture, against that of the layer drawn again: " +
           test::told_difference(particles, held(true));
    if (auto other = platform::open_gpu())
        out += "\n  drawn by the device opened anew: " + told(scene.draw(*other, samples));
    else
        out += "\n  the device could not be opened anew: " + other.error().message;
    out += "\n  painted in software again: " +
           test::told_difference(scene.draw(nullptr, samples), truth);
    if (surface && fresh_seconds > 0)
        out += "\n  " + test::fresh_targets::run(surface->device(), fresh_seconds).told();
    return out;
}

} // namespace

TEST_F(gpu, draws_particles_once_over_the_layer_as_the_software_painter_does) {
    // On the GPU and in software alike, with one sample a pixel and with four.
    const walled_particles scene;
    for (const int samples : {1, 4}) {
        SCOPED_TRACE(samples);
        const auto drawn = scene.draw(device, samples), truth = scene.draw(nullptr, samples);
        EXPECT_FALSE(device->lost());
        ASSERT_EQ(drawn.pixels.size(), truth.pixels.size());
        std::size_t covered = 0, partly = 0;
        for (std::size_t i = 0; i < truth.pixels.size(); i += 4) {
            covered += truth.pixels[i] > 0;
            partly += truth.pixels[i + 3] > 0 && truth.pixels[i + 3] < 255;
        }
        EXPECT_GT(covered, 1000u);
        EXPECT_GT(partly, 500u);
        EXPECT_LT(channels_off(drawn, truth), channels_allowed)
            << told_of_layer(scene, samples, device, drawn, truth);
    }
}

TEST_F(gpu, draws_glass_once_over_the_layer_as_the_software_painter_does) {
    // A cube of glass about a small wall, turned, with particles before and behind; and the same
    // where there are no particles. With one sample a pixel and with four.
    const auto wall = test::square(4, {0.2f, 0.7f, 0.3f, 1});
    auto cube = test::cube(9, {0.4f, 0.6f, 0.8f, 1});
    cube.parts[0].material = "pane";
    present::bound_mesh(cube);
    present::glaze(cube, "pane", 0.3f, 0.8f);
    const auto on = std::make_shared<const present::surface_detail>(present::surface_detail::on);
    const auto off = std::make_shared<const present::surface_detail>(present::surface_detail::off);
    const walled_particles scene;
    const auto draw = [&](bool card, int samples, bool particles,
                          const present::detail_choice& glass) {
        const present::mesh_source source = [&](const present::model_ref& ref) {
            return ref.object == 1 ? &cube : &wall;
        };
        render::mesh_layer layer;
        layer.start(64 * 4, 40 * 4, samples);
        rgba_canvas canvas(64, 40, 4);
        auto target = canvas.target();
        target.rgba = layer.pixels();
        target.layer = &layer;
        auto painter = card ? present::make_gpu_painter(source, device, nullptr, glass)
                            : present::make_software_painter(source, nullptr, glass);
        auto view = scene.view;
        view.shaded = true;
        view.light = {300, 400, 1000};
        if (!particles)
            view.particles.clear();
        painter->begin(view, target);
        painter->draw(test::object_at(0, 100, 0, test::identity_q15()));
        auto object = test::object_at(0, 100, 0, test::identity_q15());
        object.model.object = 1;
        const double c = std::cos(0.6), s = std::sin(0.6);
        object.real_orientation = games::space3d::real_mat3{{{c, 0, s}, {0, 1, 0}, {-s, 0, c}}};
        painter->draw(object);
        painter->end();
        return layer.picture();
    };
    for (const int samples : {1, 4})
        for (const bool particles : {false, true}) {
            SCOPED_TRACE(std::to_string(samples) + (particles ? " with particles" : ""));
            const auto drawn = draw(true, samples, particles, on);
            const auto truth = draw(false, samples, particles, on);
            const auto bare = draw(false, samples, particles, off);
            EXPECT_FALSE(device->lost());
            EXPECT_GT(channels_off(bare, truth), 5000u) << "the glass shows";
            EXPECT_LT(channels_off(drawn, truth), channels_allowed)
                << test::told_difference(drawn, truth);
            EXPECT_LT(channels_off(draw(true, samples, particles, off), bare), channels_allowed);
        }
}

TEST_F(gpu, a_layer_drawn_wrongly_is_told_with_the_step_that_went_wrong) {
    // What the test above says, for faults made here: a picture wrong only as it was read, a layer
    // spoilt on the device after it was drawn, and a picture of the software painter's that is wrong.
    using part = walled_particles::part;
    const walled_particles scene;
    const auto truth = scene.draw(nullptr, 1);
    const auto has = [](const std::string& text, const char* some) {
        return text.find(some) != std::string::npos;
    };
    const auto first = scene.draw(device, 1);
    ASSERT_LT(channels_off(first, truth), channels_allowed)
        << told_of_layer(scene, 1, device, first, truth);
    const auto bare = scene.draw(nullptr, 1, part::no_particles);
    std::size_t wrong = 0;
    for (std::size_t at = 0; at < truth.pixels.size() / 4; ++at)
        wrong += channels_off(bare, truth, at) > 0;
    const auto read_wrong = told_of_layer(scene, 1, device, bare, truth, 0);
    EXPECT_TRUE(has(read_wrong, ("without its particles: " + std::to_string(wrong) + ";").c_str()))
        << read_wrong;
    EXPECT_TRUE(has(read_wrong, "read again: right\n  drawn again: right\n")) << read_wrong;
    EXPECT_TRUE(has(read_wrong, "of the layer drawn again: the same\n")) << read_wrong;
    EXPECT_TRUE(has(read_wrong, "the layer read again: right; the particles' box, ")) << read_wrong;
    EXPECT_TRUE(has(read_wrong, "of the picture they were laid on: right\n")) << read_wrong;
    EXPECT_TRUE(has(read_wrong, "painted in software again: the same")) << read_wrong;

    auto* surface = platform::sdl_surface_of(*device);
    ASSERT_NE(surface, nullptr);
    ASSERT_NE(surface->layers_drawn_with(), nullptr);
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(surface->device());
    ASSERT_NE(cmd, nullptr) << SDL_GetError();
    SDL_GPUColorTargetInfo clear{};
    clear.texture = surface->layers_drawn_with()->texture();
    clear.load_op = SDL_GPU_LOADOP_CLEAR;
    clear.store_op = SDL_GPU_STOREOP_STORE;
    SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &clear, 1, nullptr));
    ASSERT_TRUE(SDL_SubmitGPUCommandBuffer(cmd)) << SDL_GetError();
    auto nothing = truth;
    std::ranges::fill(nothing.pixels, std::uint8_t{0});
    const auto spoilt = told_of_layer(scene, 1, device, nothing, truth, 0);
    EXPECT_TRUE(has(spoilt, "read again: the same wrong picture\n  drawn again: right\n")) << spoilt;
    EXPECT_TRUE(has(spoilt, "of the picture they were laid on: right\n")) << spoilt;

    const auto painted_wrong = told_of_layer(scene, 1, device, truth, bare, 0);
    EXPECT_FALSE(has(painted_wrong, "painted in software again: the same")) << painted_wrong;
}

TEST_F(gpu, the_blocks_of_a_picture_that_wrong_pixels_lie_in_are_told) {
    content::image wanted;
    wanted.width = 16, wanted.height = 8;
    wanted.format = content::pixel_format::rgba8;
    for (int at = 0; at < 16 * 8; ++at)
        wanted.pixels.insert(wanted.pixels.end(), {255, 0, 0, 255});
    EXPECT_EQ(test::told_blocks(wanted, wanted), "blocks: no pixel wrong beyond rounding");
    auto got = wanted;
    const auto put = [&got](int x, int y, std::array<std::uint8_t, 4> c) {
        std::ranges::copy(c, got.pixels.begin() + (y * 16 + x) * 4);
    };
    for (int y = 4; y < 8; ++y)
        for (int x = 8; x < 12; ++x)
            put(x, y, {255, 15, 0, 240});
    put(13, 6, {0, 0, 0, 0});
    const auto told = test::told_blocks(got, wanted);
    EXPECT_NE(told.find("blocks: 17 wrong pixels in 2 blocks of 4 x 4, 1 of them wrong all over; "
                        "16 hold the wanted colour turned by four bits\n  the pair at 8,4 "),
              std::string::npos)
        << told;
    EXPECT_NE(
        told.find("f0000fff f0000fff f0000fff f0000fff ff0000ff 00000000 ff0000ff ff0000ff  | "
                  "ff0000ff"),
        std::string::npos)
        << told;
}

TEST_F(gpu, pictures_drawn_on_fresh_textures_are_counted_by_the_way_they_are_drawn_and_read) {
    // What a failed test says last. How many are wrong is not judged here, for a device that hands
    // some over wrongly now and then is what it is for: STARSPEED_GPU_FRESH_TARGETS=600 draws for
    // so many seconds, prints what came of it, and fails where any was wrong.
    const char* asked = std::getenv("STARSPEED_GPU_FRESH_TARGETS");
    const double seconds = asked ? std::strtod(asked, nullptr) : 0;
    auto* surface = platform::sdl_surface_of(*device);
    ASSERT_NE(surface, nullptr);
    const auto fresh = test::fresh_targets::run(surface->device(), seconds);
    std::printf("on %s, %s: %s\n", device->name().c_str(), device->driver_version().c_str(),
                fresh.told().c_str());
    EXPECT_EQ(fresh.error, "");
    EXPECT_GE(fresh.rounds, 1u);
    if (asked) {
        EXPECT_EQ(fresh.all_wrong(), 0u);
    }
}

TEST_F(gpu, what_is_drawn_on_a_new_target_settled_first_is_never_wrong) {
    // The program's targets are cleared once when they are made (`platform::settle_targets`), for a
    // driver whose first drawing on a new texture comes out wrong now and then (one in ten and
    // more, where it does). The other ways are drawn in turn with it, so that the memory is let go
    // of and taken anew as it was there, and are counted in what is told and not judged.
    auto* surface = platform::sdl_surface_of(*device);
    ASSERT_NE(surface, nullptr);
    const auto fresh = test::fresh_targets::run(surface->device(), 0, 200);
    EXPECT_EQ(fresh.error, "");
    EXPECT_EQ(fresh.wrong[test::fresh_targets::settled], 0u)
        << "on " << device->name() << ", " << device->driver_version() << ": " << fresh.told();
}

TEST_F(gpu, the_layer_laid_from_the_read_back_memory_is_the_layer_read_back_and_copied) {
    // A textured, lit square over a canvas that holds pixels already, odd sizes, two pixels a unit
    // too: the painter's layer laid over from where the device read it back, against the layer
    // read back as a picture and copied over as the painter did it before.
    auto model = test::square(37, {1, 1, 1, 1});
    content::image checks;
    checks.width = checks.height = 2;
    checks.format = content::pixel_format::rgba8;
    checks.pixels = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 0, 255};
    model.textures.push_back(checks);
    model.parts[0].texture = 0;
    for (const int k : {1, 2}) {
        auto view = test::straight_view(67, 41);
        view.shaded = true;
        view.light = {40, 30, 100};
        rgba_canvas canvas(67, 41, k);
        for (std::size_t i = 0; i < canvas.rgba.size(); ++i)
            canvas.rgba[i] = static_cast<std::uint8_t>(i * 7 + 3);
        const auto before = canvas.rgba;
        auto through = std::make_shared<capturing>(device);
        const present::mesh_model* shown = &model;
        auto painter = present::make_gpu_painter(always(shown), through);
        painter->begin(view, canvas.target());
        painter->draw(test::object_at(3, 250, -4, test::identity_q15()));
        painter->end();
        ASSERT_FALSE(through->draws_.empty());
        const auto layer = device->draw_layer(canvas.width, canvas.height, through->cut_, through->draws_);
        ASSERT_TRUE(layer) << layer.error().message;
        auto expected = before;
        int drawn = 0;
        for (std::size_t i = 0; i < expected.size() / 4; ++i) {
            const auto* from = &layer->pixels[i * 4];
            if (from[3] == 0)
                continue;
            ++drawn;
            auto* to = &expected[i * 4];
            to[0] = from[0], to[1] = from[1], to[2] = from[2], to[3] = 255;
        }
        EXPECT_GT(drawn, 100 * k * k);
        EXPECT_EQ(canvas.rgba, expected) << "k " << k;
    }
}

TEST_F(gpu, a_window_asking_for_the_gpu_gets_it_and_presents) {
    device.reset(); // (the platform opens its own)
    platform::platform_config config;
    config.gpu = true;
    config.sound = false;
    auto window = platform::sdl_platform::create(config);
    ASSERT_TRUE(window) << window.error().message;
    ASSERT_NE((*window)->gpu(), nullptr);
    EXPECT_FALSE((*window)->gpu()->lost());
    content::image frame;
    frame.width = 64;
    frame.height = 40;
    frame.format = content::pixel_format::rgba8;
    frame.pixels.assign(64 * 40 * 4, 128);
    EXPECT_TRUE((*window)->present(frame));
    const auto layer = (*window)->gpu()->draw_layer(8, 8, {0, 0, 8, 8}, {});
    EXPECT_TRUE(layer);
}

TEST_F(gpu, a_lost_device_leaves_the_window_presenting_and_the_meshes_to_software) {
    device.reset(); // (the platform opens its own)
    platform::platform_config config;
    config.gpu = true;
    config.sound = false;
    auto window = platform::sdl_platform::create(config);
    ASSERT_TRUE(window) << window.error().message;
    auto had = (*window)->gpu();
    ASSERT_NE(had, nullptr);
    // The window's renderer is told its device is gone.
    SDL_Event lost{};
    lost.type = SDL_EVENT_RENDER_DEVICE_LOST;
    ASSERT_TRUE(SDL_PushEvent(&lost));
    std::vector<input::input_event> events;
    EXPECT_TRUE((*window)->poll(events));
    EXPECT_TRUE(had->lost());
    EXPECT_FALSE(had->draw_layer(8, 8, {0, 0, 8, 8}, {}));
    content::image frame;
    frame.width = 64;
    frame.height = 40;
    frame.format = content::pixel_format::rgba8;
    frame.pixels.assign(64 * 40 * 4, 128);
    EXPECT_TRUE((*window)->present(frame));
    // A presentation given that GPU paints in software, as the software painter does.
    const auto model = test::square(20.3f, {1, 0, 0, 1});
    const present::mesh_model* shown = &model;
    auto drawing = present::make_truecolour_presentation(1, always(shown));
    drawing->use_gpu(had);
    auto painter = drawing->make_painter(test::computed_trig());
    rgba_canvas canvas(64, 40, 1), soft(64, 40, 1);
    painter->begin(test::straight_view(64, 40), canvas.target());
    painter->draw(test::object_at(7, 400, -5, test::identity_q15()));
    painter->end();
    paint(soft, model, test::straight_view(64, 40), 7, 400, -5, true);
    EXPECT_EQ(canvas.rgba, soft.rgba);
}

TEST_F(gpu, refuses_a_picture_too_large_and_goes_on) {
    content::image wide;
    wide.width = 40000;
    wide.height = 1;
    wide.format = content::pixel_format::rgba8;
    wide.pixels.assign(40000u * 4u, 255);
    EXPECT_FALSE(device->upload_texture(wide));
    EXPECT_FALSE(device->lost());
    const auto layer = device->draw_layer(8, 8, {0, 0, 8, 8}, {});
    EXPECT_TRUE(layer) << (layer ? "" : layer.error().message);
}

TEST_F(gpu, a_painter_may_outlive_the_window_that_had_its_gpu) {
    device.reset(); // (the platform opens its own)
    const auto model = test::square(20.3f, {1, 0, 0, 1});
    const present::mesh_model* shown = &model;
    std::unique_ptr<present::model_painter> painter;
    {
        platform::platform_config config;
        config.gpu = true;
        config.sound = false;
        auto window = platform::sdl_platform::create(config);
        ASSERT_TRUE(window) << window.error().message;
        painter = present::make_gpu_painter(always(shown), (*window)->gpu());
        rgba_canvas canvas(64, 40, 1);
        painter->begin(test::straight_view(64, 40), canvas.target());
        painter->draw(test::object_at(7, 400, -5, test::identity_q15()));
        painter->end();
        EXPECT_TRUE(canvas.drawn(32, 20));
    }
    // The window is gone, and its GPU shut down: the painter draws in software, then goes.
    rgba_canvas canvas(64, 40, 1), soft(64, 40, 1);
    painter->begin(test::straight_view(64, 40), canvas.target());
    painter->draw(test::object_at(7, 400, -5, test::identity_q15()));
    painter->end();
    paint(soft, model, test::straight_view(64, 40), 7, 400, -5, true);
    EXPECT_EQ(canvas.rgba, soft.rgba);
    painter.reset();
}

TEST_F(gpu, a_plate_a_little_in_front_of_another_far_off_shows_whole_without_a_raise) {
    // As the software painter's test: a plate in front of a larger one, neither raised, at 30,000
    // and 60,000 units, shows whole on the GPU whichever is drawn first; and so does one a tenth
    // of a unit in front at 30,000. (With the depth kept from 0 near to 1 far, its steps out there
    // were 27 and 108 units long, and the plate behind showed through.)
    const auto view = test::straight_view(160, 100);
    const auto red = [](const rgba_canvas& c) {
        int n = 0;
        for (int y = 0; y < c.height; ++y)
            for (int x = 0; x < c.width; ++x) {
                const auto p = c.at(x, y);
                n += p[3] != 0 && p[0] == 255 && p[1] == 0 && p[2] == 0 ? 1 : 0;
            }
        return n;
    };
    const auto plate = [](float half, float z, std::array<float, 4> colour) {
        return test::solid({{-half, -half, z}, {half, -half, z}, {half, half, z}, {-half, half, z}},
                           {0, 1, 2, 0, 2, 3}, colour);
    };
    for (const auto& [away, out] :
         {std::pair{30000, 1.0f}, std::pair{60000, 1.0f}, std::pair{30000, 0.1f}}) {
        SCOPED_TRACE(std::to_string(away) + " " + std::to_string(out));
        const float k = static_cast<float>(away) / 30000.0f;
        for (const bool front_first : {false, true}) {
            SCOPED_TRACE(front_first ? "the nearer drawn first" : "the farther drawn first");
            present::mesh_model model, front;
            model.parts.push_back(plate(12000 * k, 0, {0, 0, 1, 1}));
            model.parts.push_back(plate(6000 * k, out, {1, 0, 0, 1}));
            if (front_first)
                std::swap(model.parts[0], model.parts[1]);
            front.parts.push_back(plate(6000 * k, out, {1, 0, 0, 1}));
            rgba_canvas both(160, 100, 1), alone(160, 100, 1);
            for (const auto& [canvas, shown] : {std::pair{&both, &model}, {&alone, &front}}) {
                const present::mesh_model* drawn = shown;
                auto painter = present::make_gpu_painter(always(drawn), device);
                painter->begin(view, canvas->target());
                auto o = test::object_at(0, 0, 0, test::identity_q15());
                o.z = -away;
                painter->draw(o);
                painter->end();
            }
            ASSERT_GT(red(alone), 100);
            EXPECT_EQ(red(both), red(alone));
        }
    }
}

TEST_F(gpu, a_raised_window_far_off_shows_whole_and_a_nearer_plate_still_hides_it) {
    // As the software painter's test: a window a unit in front of a hull at 30,000 and 60,000
    // units, raised, shows whole on the GPU, and a plate nearer by a little more than the raise
    // hides it where it covers it.
    const auto view = test::straight_view(160, 100);
    const auto paint_far = [&](rgba_canvas& canvas, const present::mesh_model& model,
                               std::int32_t away) {
        const present::mesh_model* shown = &model;
        auto painter = present::make_gpu_painter(always(shown), device);
        painter->begin(view, canvas.target());
        auto o = test::object_at(0, 0, 0, test::identity_q15());
        o.z = -away;
        painter->draw(o);
        painter->end();
    };
    const auto count = [](const rgba_canvas& c, std::array<std::uint8_t, 3> rgb) {
        int n = 0;
        for (int y = 0; y < c.height; ++y)
            for (int x = 0; x < c.width; ++x) {
                const auto p = c.at(x, y);
                n += p[3] != 0 && p[0] == rgb[0] && p[1] == rgb[1] && p[2] == rgb[2] ? 1 : 0;
            }
        return n;
    };
    const auto plate = [](float half, float z, std::array<float, 4> colour) {
        return test::solid({{-half, -half, z}, {half, -half, z}, {half, half, z}, {-half, half, z}},
                           {0, 1, 2, 0, 2, 3}, colour);
    };
    for (const auto& [away, plate_out] : {std::pair{30000, 150.0f}, std::pair{60000, 600.0f}}) {
        SCOPED_TRACE(away);
        const float k = static_cast<float>(away) / 30000.0f;
        present::mesh_model model;
        model.parts.push_back(plate(12000 * k, 0, {0, 0, 1, 1}));
        model.parts.push_back(plate(6000 * k, 1, {0, 0, 0, 1}));
        auto flat = model;
        present::raise_decals(model, 2);
        ASSERT_EQ(model.parts[1].raised, 1);
        present::mesh_model window;
        window.parts.push_back(plate(6000 * k, 1, {0, 0, 0, 1}));
        rgba_canvas whole(160, 100, 1), alone(160, 100, 1), unraised(160, 100, 1),
            covered(160, 100, 1), cover(160, 100, 1);
        paint_far(whole, model, away);
        paint_far(alone, window, away);
        paint_far(unraised, flat, away);
        EXPECT_EQ(count(whole, {0, 0, 0}), count(alone, {0, 0, 0})) << "the window whole";
        // (Unraised, the GPU's depth may or may not tell them apart there: lavapipe's does.)
        EXPECT_LE(count(unraised, {0, 0, 0}), count(alone, {0, 0, 0}));
        auto with_plate = model;
        with_plate.parts.push_back(plate(4000 * k, plate_out, {1, 0, 0, 1}));
        present::mesh_model only;
        only.parts.push_back(with_plate.parts.back());
        paint_far(covered, with_plate, away);
        paint_far(cover, only, away);
        ASSERT_GT(count(cover, {255, 0, 0}), 100);
        EXPECT_EQ(count(covered, {255, 0, 0}), count(cover, {255, 0, 0}));
    }
}

TEST_F(gpu, a_far_body_and_a_far_sides_lamp_are_hidden_as_in_software) {
    // A body 100,000 units off drawn at 60,000 (`draw_object::nearer`) with a raised lamp on its
    // far side, turned away, and a raised window on its near side; and a ship 80,000 units off. The
    // ship is whole, the window shows, the lamp does not; and the picture is the software
    // painter's.
    const auto view = test::straight_view(160, 100);
    const auto plate = [](float half, float z, std::array<float, 4> colour) {
        return test::solid({{-half, -half, z}, {half, -half, z}, {half, half, z}, {-half, half, z}},
                           {0, 1, 2, 0, 2, 3}, colour);
    };
    present::mesh_model body, ship;
    body.parts.push_back(plate(14000, 100, {0, 0, 1, 1}));
    body.parts.push_back(plate(10000, 0, {1, 1, 0, 1}));
    for (auto& p : body.parts[1].points)
        p.nz = -1;
    body.parts[1].raised = 1;
    body.parts.push_back(plate(8000, 100, {0, 1, 0, 1}));
    body.parts[2].raised = 1;
    ship.parts.push_back(plate(3000, 0, {1, 0, 0, 1}));
    rgba_canvas on_gpu(160, 100, 1), in_software(160, 100, 1);
    for (const bool software : {false, true}) {
        auto painter =
            software ? present::make_software_painter({}) : present::make_gpu_painter({}, device);
        auto& canvas = software ? in_software : on_gpu;
        painter->begin(view, canvas.target());
        auto o = test::object_at(0, 0, 0, test::identity_q15());
        o.z = -80000;
        o.mesh = &ship;
        painter->draw(o);
        o.z = -60000;
        o.nearer = 0.6;
        o.mesh = &body;
        painter->draw(o);
        painter->end();
    }
    EXPECT_EQ(on_gpu.rgba, in_software.rgba);
    std::map<std::array<std::uint8_t, 4>, int> of;
    for (int y = 0; y < on_gpu.height; ++y)
        for (int x = 0; x < on_gpu.width; ++x)
            ++of[on_gpu.at(x, y)];
    EXPECT_EQ(on_gpu.at(80, 50), (std::array<std::uint8_t, 4>{255, 0, 0, 255}));
    EXPECT_GT((of[{0, 255, 0, 255}]), 50);
    EXPECT_GT((of[{0, 0, 255, 255}]), 50);
    EXPECT_EQ((of[{255, 255, 0, 255}]), 0);
}

namespace {

/// A pattern of 64 pixels a side, `faces` squares, of soft waves; or, as a marking, a red square
/// with a clear border.
std::shared_ptr<const render::pattern> waves(render::pattern::kind what, int faces = 1) {
    content::image rgba;
    rgba.width = 64, rgba.height = 64 * faces;
    rgba.format = content::pixel_format::rgba8;
    for (int y = 0; y < rgba.height; ++y)
        for (int x = 0; x < rgba.width; ++x) {
            if (what == render::pattern::kind::mark) {
                const bool in = x >= 8 && x < 56 && y >= 8 && y < 56;
                rgba.pixels.insert(rgba.pixels.end(), {255, 0, 0, std::uint8_t(in ? 255 : 0)});
                continue;
            }
            const double wave = std::sin(x * 6.2831853 / 32) * std::cos(y * 6.2831853 / 32);
            const auto v = static_cast<std::uint8_t>(128 + 100 * wave);
            rgba.pixels.insert(rgba.pixels.end(), {v, v, v, 255});
        }
    auto made = render::make_pattern(rgba, what);
    EXPECT_TRUE(made) << made.error().message;
    return std::make_shared<const render::pattern>(std::move(*made));
}

/// `model` with the pattern all over it, `size` units a repeat, and a marking on its near side.
present::mesh_model dressed(present::mesh_model model, float size, int strength, bool marked) {
    const bool ball = model.ball.has_value();
    present::model_dress dress;
    games::supply::texture_look look;
    look.texture = "waves", look.strength = strength;
    dress.parts.emplace(games::supply::all_parts, look);
    if (marked)
        dress.marks.push_back({"mark", {0, 0, 0}, {0, -1, 0}, {40, 40}, 0, {}});
    using kind = render::pattern::kind;
    const auto pattern = waves(kind::detail, ball ? 6 : 1), mark = waves(kind::mark);
    present::dress_model(model, dress, 1, [&](const std::string& name) {
        return present::found_texture{name == "mark" ? mark : pattern, size};
    });
    return model;
}

/// How far two pictures lie apart: the mean and the most of a channel over what is drawn in both.
std::pair<double, int> apart(const rgba_canvas& a, const rgba_canvas& b) {
    double sum = 0;
    int most = 0, n = 0;
    for (int y = 0; y < a.height; ++y)
        for (int x = 0; x < a.width; ++x)
            if (a.drawn(x, y) && b.drawn(x, y))
                for (std::size_t ch = 0; ch < 3; ++ch) {
                    const int d = std::abs(int{a.at(x, y)[ch]} - int{b.at(x, y)[ch]});
                    sum += d, most = std::max(most, d), ++n;
                }
    return {n ? sum / n : 0, most};
}

} // namespace

TEST_F(gpu, draws_patterns_and_markings_as_the_software_painter_does) {
    auto view = test::straight_view(160, 100);
    view.shaded = true;
    view.light = {300, 200, 1000};
    auto plain = test::square(60, {0.5f, 0.6f, 0.4f, 1});
    for (auto& p : plain.parts[0].points)
        p.nz = 1;
    auto stepped = plain;
    stepped.parts[0].run = {{10, 10, 30}, {60, 40, 30}, {120, 90, 70}, {200, 180, 160}};
    const auto ball = present::make_ball_model(test::face_picture(64), 60);
    ASSERT_TRUE(ball) << ball.error().message;
    const auto coloured = present::make_ball_model(test::full_face_picture(64), 60, 0.2f);
    ASSERT_TRUE(coloured) << coloured.error().message;
    auto even = stepped;
    even.parts[0].smooth = true;
    const std::vector<const present::mesh_model*> models{&plain, &stepped, &even, &*ball,
                                                         &*coloured};
    for (const auto* model : models) {
        SCOPED_TRACE(model == &plain     ? "plain"
                     : model == &stepped ? "run"
                     : model == &even    ? "run, lit evenly"
                     : model == &*ball   ? "ball"
                                         : "ball in full colour");
        const auto worn = dressed(*model, 40, 60, !model->ball);
        const auto choice =
            std::make_shared<const present::surface_detail>(present::surface_detail::on);
        const auto draw = [&](const present::mesh_model& m, bool software) {
            const present::mesh_model* shown = &m;
            auto painter = software ? present::make_software_painter(always(shown), choice)
                                    : present::make_gpu_painter(always(shown), device);
            rgba_canvas canvas(160, 100, 3);
            painter->begin(view, canvas.target());
            painter->draw(test::object_at(0, 260, 0, test::identity_q15()));
            painter->end();
            return canvas;
        };
        const auto hard = draw(worn, false), soft = draw(worn, true), bare = draw(*model, false);
        EXPECT_GT(apart(hard, bare).first, model->ball ? 1 : 4) << "it is drawn";
        EXPECT_LT(apart(hard, soft).first, apart(hard, bare).first / 4)
            << "and as the processor draws it";
    }
    EXPECT_FALSE(device->lost());
}

TEST_F(gpu, lights_a_world_evenly_as_the_software_painter_does) {
    const auto ball = present::make_ball_model(test::face_picture(64), 60);
    ASSERT_TRUE(ball) << ball.error().message;
    auto mesh = *ball;
    mesh.ball.reset(), mesh.textures.clear();
    mesh.parts[0].run = {{10, 10, 30}, {60, 40, 30}, {120, 90, 70}, {200, 180, 160}};
    present::light_evenly(mesh);
    auto view = test::straight_view(160, 100);
    view.shaded = true;
    view.light = {900, 200, 300};
    for (const auto* model : {&*ball, &std::as_const(mesh)}) {
        SCOPED_TRACE(model->ball ? "ball" : "mesh");
        const auto draw = [&](bool software) {
            const present::mesh_model* shown = model;
            auto painter = software ? present::make_software_painter(always(shown))
                                    : present::make_gpu_painter(always(shown), device);
            rgba_canvas canvas(160, 100, 3);
            painter->begin(view, canvas.target());
            painter->draw(test::object_at(0, 260, 0, test::identity_q15()));
            painter->end();
            return canvas;
        };
        const auto hard = draw(false), soft = draw(true);
        EXPECT_LT(apart(hard, soft).first, 0.2) << "the same but at the edge";
        std::set<std::array<int, 3>> colours;
        for (std::size_t i = 0; i < hard.rgba.size(); i += 4)
            colours.insert({hard.rgba[i], hard.rgba[i + 1], hard.rgba[i + 2]});
        EXPECT_GT(colours.size(), 60u) << "no bands";
    }
    EXPECT_FALSE(device->lost());
}

TEST_F(gpu, draws_round_patterns_as_the_software_painter_does_lit_or_not) {
    const auto plain = test::cube(45, {0.5f, 0.5f, 0.5f, 1});
    const auto ball = present::make_ball_model(test::face_picture(64), 60);
    ASSERT_TRUE(ball) << ball.error().message;
    using way = games::supply::texture_look::way;
    const auto pattern = waves(render::pattern::kind::detail, 6);
    for (const auto* model : {&plain, &*ball})
        for (const auto lay : {way::round, way::sun})
            for (const bool shaded : {true, false}) {
                SCOPED_TRACE(std::string(model->ball ? "ball" : "cube") +
                             (lay == way::sun ? ", a sun" : "") + (shaded ? ", lit" : ", not lit"));
                auto view = test::straight_view(160, 100);
                view.shaded = shaded;
                view.light = {300, 200, 1000};
                auto worn = *model;
                present::model_dress dress;
                games::supply::texture_look look;
                look.texture = "waves", look.lay = lay;
                look.strength = shaded ? 300 : 100; // (over one colour of the run, and over three)
                dress.parts.emplace(games::supply::all_parts, look);
                present::dress_model(worn, dress, 1, [&](const std::string&) {
                    return present::found_texture{pattern, 1};
                });
                ASSERT_GE(worn.parts[0].pattern, 0);
                const auto choice =
                    std::make_shared<const present::surface_detail>(present::surface_detail::on);
                const auto draw = [&](const present::mesh_model& m, bool software) {
                    const present::mesh_model* shown = &m;
                    auto painter = software ? present::make_software_painter(always(shown), choice)
                                            : present::make_gpu_painter(always(shown), device);
                    rgba_canvas canvas(160, 100, 3);
                    painter->begin(view, canvas.target());
                    painter->draw(test::object_at(0, 260, 0, test::identity_q15()));
                    painter->end();
                    return canvas;
                };
                const auto hard = draw(worn, false), soft = draw(worn, true),
                           bare = draw(*model, false);
                EXPECT_GT(apart(hard, bare).first, 1) << "it is drawn";
                EXPECT_LT(apart(hard, soft).first, apart(hard, bare).first / 4)
                    << "and as the processor draws it";
            }
    EXPECT_FALSE(device->lost());
}

TEST_F(gpu, a_world_lit_evenly_has_no_bands_under_the_sun_and_takes_a_shadow) {
    const auto ball = present::make_ball_model(test::face_picture(64), 60);
    ASSERT_TRUE(ball) << ball.error().message;
    auto world = *ball;
    world.ball.reset(), world.textures.clear();
    world.parts[0].run = {{10, 10, 30}, {60, 40, 30}, {120, 90, 70}, {200, 180, 160}};
    present::light_evenly(world);
    auto plate = test::square(10, {1, 1, 1, 1});
    plate.box = {{-10, -10, -1}, {10, 10, 1}};
    auto view = test::straight_view(320, 200);
    view.shaded = true;
    const present::mesh_model* shown = &world;
    const auto draw = [&](bool with_plate) {
        auto painter = present::make_gpu_painter(always(shown), device);
        rgba_canvas canvas(320, 200, 1);
        painter->begin(view, canvas.target());
        for (const auto* model : {&std::as_const(world), &std::as_const(plate)}) {
            if (model == &plate && !with_plate)
                continue;
            shown = model;
            auto object = test::object_at(0, model == &plate ? 182 : 260, 0, test::identity_q15());
            object.sunlit = true;
            painter->draw(object);
        }
        painter->end();
        return canvas;
    };
    render::sun_light sun;
    sun.toward = {0.7071, 0.0, 0.7071};
    sun.turned = 1;
    view.light = {1000, 0, 1000};
    const auto plain = draw(false);
    view.sun = sun;
    const auto lit = draw(false), shaded = draw(true);
    EXPECT_FALSE(device->lost());
    EXPECT_LT(apart(lit, plain).first, 0.5) << "nothing is in its way: as without shadow maps";
    std::set<int> reds;
    for (std::size_t i = 0; i < lit.rgba.size(); i += 4)
        reds.insert(lit.rgba[i]);
    EXPECT_GT(reds.size(), 60u) << "no bands";
    // (The plate is before the world, the sun to the right: its shadow lies left of it.)
    int darker = 0, night = 0;
    for (int y = 60; y < 140; ++y)
        for (int x = 90; x < 230; ++x) {
            const bool dark = lit.at(x, y)[0] > 100 && shaded.at(x, y)[0] < 60;
            darker += dark;
            night += dark && shaded.at(x, y)[0] == 10;
        }
    EXPECT_GT(darker, 40) << "the plate's shadow";
    EXPECT_GT(night, darker / 2) << "which is the run's night";
}

TEST_F(gpu, a_strength_past_100_goes_no_farther_where_the_plain_colour_is_drawn) {
    auto cube = test::cube(45, {0.5f, 0.5f, 0.5f, 1});
    cube.parts[0].run = {{10, 10, 30}, {60, 40, 30}, {120, 90, 70}, {200, 180, 160}};
    const auto pattern = waves(render::pattern::kind::detail);
    const auto choice =
        std::make_shared<const present::surface_detail>(present::surface_detail::on);
    const auto draw = [&](int strength, bool shaded, bool software) {
        auto model = cube;
        present::model_dress dress;
        games::supply::texture_look look;
        look.texture = "waves", look.size = 40, look.strength = strength;
        dress.parts.emplace(games::supply::all_parts, look);
        present::dress_model(model, dress, 1, [&](const std::string&) {
            return present::found_texture{pattern, 1};
        });
        auto view = test::straight_view(160, 100);
        view.shaded = shaded;
        view.light = {300, 200, 1000};
        const present::mesh_model* shown = &model;
        auto painter = software ? present::make_software_painter(always(shown), choice)
                                : present::make_gpu_painter(always(shown), device);
        rgba_canvas canvas(160, 100, 1);
        painter->begin(view, canvas.target());
        painter->draw(test::object_at(0, 260, 0, test::identity_q15()));
        painter->end();
        return canvas;
    };
    for (const bool software : {true, false}) {
        SCOPED_TRACE(software ? "software" : "graphics card");
        EXPECT_EQ(apart(draw(300, false, software), draw(100, false, software)).first, 0);
        EXPECT_GT(apart(draw(300, true, software), draw(100, true, software)).first, 1);
    }
}

TEST_F(gpu, a_ball_that_is_a_sun_is_lit_from_the_eye_by_both_painters) {
    auto sun = present::make_ball_model(test::face_picture(64), 60);
    ASSERT_TRUE(sun) << sun.error().message;
    const auto world = *sun;
    present::model_dress dress;
    games::supply::texture_look look;
    look.texture = "waves", look.lay = games::supply::texture_look::way::sun;
    dress.parts.emplace(games::supply::all_parts, look);
    const auto pattern = waves(render::pattern::kind::detail, 6);
    present::dress_model(*sun, dress, 1,
                         [&](const std::string&) { return present::found_texture{pattern, 1}; });
    // (The details are off: the light alone. One light lies to the side, the other is the eye's,
    // which is at the middle of the view's axes.)
    const auto object = test::object_at(0, 260, 0, test::identity_q15());
    using way = decltype(present::view3d::light);
    const way to_eye{static_cast<std::int16_t>(-object.x), static_cast<std::int16_t>(-object.y),
                     static_cast<std::int16_t>(-object.z)};
    const way aside{1000, 0, 0};
    const auto off = std::make_shared<const present::surface_detail>(present::surface_detail::off);
    const auto draw = [&](const present::mesh_model& m, const way& light, bool software) {
        const present::mesh_model* shown = &m;
        auto painter = software ? present::make_software_painter(always(shown), off)
                                : present::make_gpu_painter(always(shown), device, off);
        auto view = test::straight_view(160, 100);
        view.shaded = true;
        view.light = light;
        rgba_canvas canvas(160, 100, 3);
        painter->begin(view, canvas.target());
        painter->draw(object);
        painter->end();
        return canvas;
    };
    for (const bool software : {true, false}) {
        SCOPED_TRACE(software ? "software" : "graphics card");
        const auto from_eye = draw(world, to_eye, software);
        EXPECT_LT(apart(draw(*sun, aside, software), from_eye).first, 0.2);
        EXPECT_GT(apart(draw(world, aside, software), from_eye).first, 1) << "a world is not";
    }
}

TEST_F(gpu, a_body_in_the_sun_keeps_its_pattern) {
    auto view = test::straight_view(160, 100);
    view.shaded = true;
    view.light = {0, 0, 1000};
    render::sun_light sun;
    sun.toward = {0.0, 0.3, 0.95};
    view.sun = sun;
    auto plain = test::square(60, {0.5f, 0.6f, 0.4f, 1});
    for (auto& p : plain.parts[0].points)
        p.nz = 1;
    present::bound_mesh(plain);
    const auto worn = dressed(plain, 40, 60, true);
    const auto draw = [&](const present::mesh_model& m, present::surface_detail shown_detail) {
        const present::mesh_model* shown = &m;
        auto painter = present::make_gpu_painter(
            always(shown), device, std::make_shared<const present::surface_detail>(shown_detail));
        rgba_canvas canvas(160, 100, 3);
        painter->begin(view, canvas.target());
        auto object = test::object_at(0, 130, 0, test::identity_q15());
        object.sunlit = true;
        painter->draw(object);
        painter->end();
        return canvas;
    };
    using present::surface_detail;
    const auto bare = draw(plain, surface_detail::on);
    const auto with = draw(worn, surface_detail::automatic);
    EXPECT_GT(apart(with, bare).first, 4);
    const auto middle = with.at(240, 150);
    EXPECT_GT(middle[0], 120) << "the marking, lit";
    EXPECT_LT(middle[1], 20);
    EXPECT_EQ(draw(worn, surface_detail::off).rgba, bare.rgba) << "off, it is as it was";
    EXPECT_FALSE(device->lost());
}

TEST_F(gpu, a_lost_device_leaves_out_the_patterns_nobody_asked_for) {
    device.reset(); // (the platform opens its own)
    platform::platform_config config;
    config.gpu = true;
    config.sound = false;
    auto window = platform::sdl_platform::create(config);
    ASSERT_TRUE(window) << window.error().message;
    auto had = (*window)->gpu();
    ASSERT_NE(had, nullptr);
    const auto model = test::square(20.3f, {1, 0, 0, 1});
    const auto worn = dressed(model, 10, 60, false);
    const auto draw = [&](const present::mesh_model& m) {
        const present::mesh_model* shown = &m;
        auto painter = present::make_gpu_painter(always(shown), had);
        rgba_canvas canvas(320, 200, 1);
        painter->begin(test::straight_view(320, 200), canvas.target());
        painter->draw(test::object_at(0, 60, 0, test::identity_q15()));
        painter->end();
        return canvas;
    };
    EXPECT_NE(draw(worn).rgba, draw(model).rgba);
    SDL_Event lost{};
    lost.type = SDL_EVENT_RENDER_DEVICE_LOST;
    ASSERT_TRUE(SDL_PushEvent(&lost));
    std::vector<input::input_event> events;
    EXPECT_TRUE((*window)->poll(events));
    ASSERT_TRUE(had->lost());
    // (The processor draws from here on.)
    EXPECT_EQ(draw(worn).rgba, draw(model).rgba);
}

TEST_F(gpu, a_turning_ship_far_off_flickers_no_more_for_its_pattern) {
    const auto view = test::straight_view(160, 100);
    const auto plain = test::cube(45, {0.5f, 0.5f, 0.5f, 1});
    // (Many small repeats: what would shimmer without the smaller copies.)
    const auto worn = dressed(plain, 3, 40, false);
    const auto changes = [&](const present::mesh_model& m) {
        const present::mesh_model* shown = &m;
        auto painter = present::make_gpu_painter(always(shown), device);
        std::vector<std::uint8_t> before;
        double sum = 0;
        for (int step = 0; step < 12; ++step) {
            const double turn = 0.4 + step * 0.004;
            rgba_canvas canvas(160, 100, 3);
            auto object = test::object_at(0, 400, 0, test::identity_q15());
            object.real_orientation =
                games::space3d::real_mat3{{{std::cos(turn), 0, std::sin(turn)},
                                           {0, 1, 0},
                                           {-std::sin(turn), 0, std::cos(turn)}}};
            painter->begin(view, canvas.target());
            painter->draw(object);
            painter->end();
            for (std::size_t i = 0; i < before.size(); ++i)
                sum += std::abs(int{canvas.rgba[i]} - int{before[i]});
            before = canvas.rgba;
        }
        return sum / static_cast<double>(before.size());
    };
    EXPECT_LT(changes(worn), changes(plain) + 0.25);
}

TEST_F(gpu, the_glass_of_a_lamp_that_is_out_is_dark_and_takes_the_light_as_a_hull_does) {
    auto view = test::straight_view(320, 200);
    view.shaded = true;
    view.light = {0, 0, 1000};
    auto glass = test::square(40, {1, 0.2f, 0.2f, 1});
    glass.parts[0].lamp = true;
    glass.box = {{-40, -40, -1}, {40, 40, 1}};
    for (auto& point : glass.parts[0].points)
        point.nz = 1;
    present::find_glass(glass, std::vector<present::lamp_place>{{{0, 0, 10}, 0}});
    ASSERT_EQ(glass.parts[0].lit_by, 1u);
    const present::mesh_model* shown = &glass;
    // The red in the glass's middle, drawn on the card or by the processor.
    const auto red = [&](bool on_card, int down) {
        auto painter = on_card ? present::make_gpu_painter(always(shown), device)
                               : present::make_software_painter(always(shown));
        rgba_canvas canvas(320, 200, 1);
        auto object = test::object_at(0, 260, 0, test::identity_q15());
        object.sunlit = true;
        object.lamps.down[0] = static_cast<std::uint8_t>(down);
        painter->begin(view, canvas.target());
        painter->draw(object);
        painter->end();
        return int{canvas.at(160, 100)[0]};
    };
    for (const bool on_card : {true, false}) {
        SCOPED_TRACE(on_card ? "card" : "processor");
        EXPECT_EQ(red(on_card, 0), 255);
        EXPECT_LE(red(on_card, 100), 64);
        EXPECT_GT(red(on_card, 100), 0);
        EXPECT_EQ(red(on_card, 0), 255) << "lit again";
    }
    // With a sun: full where it is lit, and in shade darker than facing the sun where it is out.
    render::sun_light sun;
    sun.toward = {0, 0, 1};
    view.sun = sun;
    EXPECT_EQ(red(true, 0), 255);
    const int facing = red(true, 100);
    EXPECT_LE(facing, 64);
    view.sun->toward = {0, 0, -1};
    EXPECT_EQ(red(true, 0), 255);
    EXPECT_LT(red(true, 100), facing);
    // Turned up from out, in the sun, in shade and by a lamp of another's: with no jump.
    for (const double toward : {1.0, -1.0})
        for (const bool lamp : {false, true}) {
            SCOPED_TRACE(toward);
            view.sun->toward = {0, 0, toward};
            view.lamps.clear();
            if (lamp) {
                render::lamp near;
                near.at = {0, 0, -200};
                near.reach = 200;
                view.lamps = {near};
            }
            int before = red(true, 100);
            for (int down = 99; down >= 0; --down) {
                const int now = red(true, down);
                EXPECT_LE(std::abs(now - before), 8) << down;
                before = now;
            }
            EXPECT_EQ(before, 255);
        }
    // And as the processor has it where no sun is.
    view.sun.reset();
    view.lamps.clear();
    for (const int down : {97, 93, 90, 60, 30})
        EXPECT_NEAR(red(true, down), red(false, down), 2) << down;
    EXPECT_FALSE(device->lost());
}
