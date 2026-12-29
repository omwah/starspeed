// See-through glass: what a pack's looks say of it, the panes a model's glass comes to, and the
// software painter's drawing of them, once over the finished layer.
#include "core/work_pool.h"
#include "games/wide/present/mesh_painter.h"
#include "games/wide/supply/lighting_json.h"
#include "render/panes.h"
#include "render/particles.h"
#include "unit/mesh_scenes.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;

namespace {

present::detail_choice shown(bool on) {
    return std::make_shared<const present::surface_detail>(on ? present::surface_detail::on
                                                              : present::surface_detail::off);
}

/// A square of glass of the material "pane".
present::mesh_model pane(float half, std::array<float, 4> colour, float cover, float shine = 0) {
    auto m = test::square(half, colour);
    m.parts[0].material = "pane";
    present::bound_mesh(m);
    present::glaze(m, "pane", cover, shine);
    return m;
}

using rgba = std::array<int, 4>;
rgba pixel(const content::image& i, int x, int y) {
    const auto* p = &i.pixels[static_cast<std::size_t>(y * i.width + x) * 4];
    return {p[0], p[1], p[2], p[3]};
}

/// A blue wall 100 units off and `glass` `ahead` units off, on a layer of 256 x 160 pixels.
content::image drawn(const present::mesh_model& glass, std::int16_t ahead, int samples, bool on) {
    const auto wall = test::square(6, {0, 0, 1, 1});
    auto painter = present::make_software_painter(
        [&](const present::model_ref& ref) { return ref.object == 1 ? &glass : &wall; }, nullptr,
        shown(on));
    render::mesh_layer layer;
    layer.start(64 * 4, 40 * 4, samples);
    test::rgba_canvas canvas(64, 40, 4);
    auto target = canvas.target();
    target.rgba = layer.pixels();
    target.layer = &layer;
    painter->begin(test::straight_view(64, 40), target);
    painter->draw(test::object_at(0, 100, 0, test::identity_q15()));
    auto object = test::object_at(0, ahead, 0, test::identity_q15());
    object.model.object = 1;
    painter->draw(object);
    painter->end();
    return layer.picture();
}

std::string failure(const std::string& text) {
    const auto read = supply::read_model_looks_json(text, "content/model_looks.json");
    return read ? std::string() : read.error().message;
}

} // namespace

TEST(glass, the_looks_say_which_parts_are_glass_and_what_is_wrong_is_refused) {
    const auto read = supply::read_model_looks_json(
        R"({"parts": {"dome": {"pane": {"glass": 7, "shine": 75}, "rib": {"shine": 5}}}})",
        "content/model_looks.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->parts.at("dome").at("pane").glass, 7);
    EXPECT_EQ(read->parts.at("dome").at("pane").shine, 75);
    EXPECT_EQ(read->parts.at("dome").at("rib").glass, 0);
    const auto refused = [](const std::string& look, const std::string& part = "pane") {
        return failure(R"({"parts": {"dome": {")" + part + "\": " + look + "}}}");
    };
    for (const char* const wrong : {"0", "91", "7.5", "\"clear\"", "-3"})
        EXPECT_NE(
            refused(std::string(R"({"glass": )") + wrong + "}")
                .find("a whole number from 1 (all but clear) to 90 in per cent, for example 7."),
            std::string::npos)
            << wrong;
    EXPECT_NE(refused(R"({"glass": 7, "texture": "plate"})").find("wears no texture"),
              std::string::npos);
    EXPECT_EQ(refused(R"({"glass": 7, "texture": null})"), "");
    EXPECT_NE(refused(R"({"glass": 7})", "all").find("Give 'glass' to each part"),
              std::string::npos);
}

TEST(glass, a_part_made_glass_is_no_part_of_the_solid_model_and_a_lamp_stays_one) {
    auto m = test::square(5, {1, 1, 1, 1});
    m.parts.push_back(m.parts[0]), m.parts.push_back(m.parts[0]);
    m.parts[0].material = "rib", m.parts[1].material = m.parts[2].material = "pane";
    m.parts[2].lamp = true;
    present::glaze(m, "pane", 0.25f, 0.5f);
    ASSERT_EQ(m.parts.size(), 2u);
    EXPECT_EQ(m.parts[0].material, "rib");
    EXPECT_TRUE(m.parts[1].lamp);
    ASSERT_EQ(m.panes.size(), 1u);
    EXPECT_FLOAT_EQ(m.panes[0].glass, 0.25f);
    EXPECT_FLOAT_EQ(m.panes[0].shine, 0.5f);
}

TEST(glass, a_model_all_of_glass_reaches_as_far_as_it_did_before_it_was_made_glass) {
    // (A mesh a list has drawn as a ball is given a ball of that radius: 0 would be none at all.)
    auto m = test::square(5, {1, 1, 1, 1});
    m.parts[0].material = "pane";
    const float solid = present::reach_of(m);
    EXPECT_GT(solid, 5.0f);
    present::glaze(m, "pane", 0.25f, 0);
    ASSERT_TRUE(m.parts.empty());
    EXPECT_FLOAT_EQ(present::reach_of(m), solid);
}

TEST(glass, the_nearer_of_two_panes_is_laid_over_the_further_whichever_the_model_has_first) {
    // One model of two panes, a red one before a green one twenty units further off.
    auto both = test::square(5, {1, 0, 0, 1});
    both.parts.push_back(both.parts[0]);
    both.parts[1].colour = {0, 1, 0, 1};
    for (auto& p : both.parts[1].points)
        p.z -= 20;
    for (auto& part : both.parts)
        part.material = "pane";
    auto other_way = both;
    std::swap(other_way.parts[0], other_way.parts[1]);
    for (auto* m : {&both, &other_way}) {
        present::bound_mesh(*m);
        present::glaze(*m, "pane", 0.5f, 0);
        ASSERT_EQ(m->panes.size(), 2u);
        const auto seen = pixel(drawn(*m, 60, 1, true), 128, 80);
        EXPECT_NEAR(seen[0], 128, 3) << "the red is the nearer: half of what is seen";
        EXPECT_NEAR(seen[1], 64, 3) << "and the green half of the rest";
        EXPECT_NEAR(seen[2], 64, 3);
    }
}

TEST(glass, covers_more_along_its_face_than_straight_on) {
    EXPECT_FLOAT_EQ(present::glass_cover(0.07f, 1), 0.07f);
    float before = 0.07f;
    for (float facing = 0.9f; facing > 0; facing -= 0.1f) {
        const float now = present::glass_cover(0.07f, facing);
        EXPECT_GT(now, before);
        before = now;
    }
    EXPECT_LT(present::glass_cover(0.07f, 0), 0.5f);
    EXPECT_LE(present::glass_cover(0.9f, 0), 1.0f);
}

TEST(glass, tints_what_is_behind_it_and_the_sky_and_is_hidden_by_what_is_before_it) {
    const auto glass = pane(40, {1, 0, 0, 1}, 0.5f);
    for (const int samples : {1, 4}) {
        SCOPED_TRACE(samples);
        const auto before = drawn(glass, 80, samples, true);
        const auto over = pixel(before, 128, 80);
        EXPECT_NEAR(over[0], 128, 2);
        EXPECT_NEAR(over[2], 127, 2);
        EXPECT_EQ(over[3], 255) << "the wall stays solid";
        // Beside the wall, over nothing: half clear, for the sky to show through.
        const auto beside = pixel(before, 128 + 80, 80);
        EXPECT_NEAR(beside[0], 255, 2);
        EXPECT_NEAR(beside[3], 128, 2);
        // Behind it: seen beside the wall alone.
        const auto behind = drawn(glass, 120, samples, true);
        EXPECT_EQ(pixel(behind, 128, 80), (rgba{0, 0, 255, 255}));
        EXPECT_GT(pixel(behind, 128 + 70, 80)[3], 100);
        // Turned off, there is no glass at all.
        const auto off = drawn(glass, 80, samples, false);
        EXPECT_EQ(pixel(off, 128, 80), (rgba{0, 0, 255, 255}));
        EXPECT_EQ(pixel(off, 128 + 80, 80)[3], 0);
    }
}

TEST(glass, the_sun_glints_on_a_pane_that_throws_it_at_the_eye) {
    const auto view = test::straight_view(64, 40);
    const auto object = test::object_at(0, 100, 0, test::identity_q15());
    const auto place = present::place_mesh(view, object, 256, 160, 4);
    const auto shown_as = [&](float shine, std::array<float, 3> light, float share = 1) {
        const auto m = pane(5, {0.2f, 0.4f, 0.6f, 1}, 0.1f, shine);
        std::vector<render::gpu_pane> out;
        present::add_panes(m, place, light, share, {0, 0, 256, 160}, out);
        EXPECT_EQ(out.size(), 2u);
        return out.empty() ? std::array<std::uint8_t, 4>{} : out[0].rgba;
    };
    // (The square faces the eye: the sun behind the eye is thrown back at it.)
    const auto dull = shown_as(0, {0, 0, 1}), bright = shown_as(1, {0, 0, 1});
    EXPECT_GT(bright[3], dull[3] + 60);
    EXPECT_GT(bright[0], 150);
    EXPECT_EQ(shown_as(1, {0, 0, -1}), shown_as(0, {0, 0, -1})) << "from behind the pane: none";
    EXPECT_EQ(shown_as(1, {0, 0, 1}, 0)[3], dull[3]) << "where no sun reaches: none";
    EXPECT_EQ(shown_as(1, {})[2], 153) << "unlit, its own colour";
}

TEST(glass, panes_side_by_side_leave_no_pixel_between_them_and_share_none) {
    // A rectangle cut into a fan and a grid of triangles whose corners lie between the pixels.
    std::vector<render::gpu_pane> panes;
    const auto corner = [](int i, int j) {
        const bool inside = i > 0 && i < 9 && j > 0 && j < 7;
        return std::array<float, 3>{
            10.0f + static_cast<float>(i) * 20 +
                (inside ? static_cast<float>((i * 7 + j * 5) % 9) * 0.77f : 0),
            10.0f + static_cast<float>(j) * 20 +
                (inside ? static_cast<float>((i * 5 + j * 3) % 7) * 0.93f : 0),
            0.5f};
    };
    for (int i = 0; i < 9; ++i)
        for (int j = 0; j < 7; ++j) {
            const auto a = corner(i, j), b = corner(i + 1, j), c = corner(i + 1, j + 1),
                       d = corner(i, j + 1);
            panes.push_back({{a, b, c}, {200, 100, 50, 60}});
            // (The other way round, so that the side they share is told from its other end.)
            panes.push_back({{d, c, a}, {200, 100, 50, 60}});
        }
    const auto painted = [&](int threads, std::span<const float> depth = {}) {
        core::set_work_threads(threads);
        std::vector<std::uint8_t> on(200 * 160 * 4, 0);
        render::paint_panes(panes, {0, 0, 200, 160}, depth, on.data(), 200, 160);
        core::set_work_threads(0);
        return on;
    };
    const auto one = painted(1);
    for (int y = 0; y < 160; ++y)
        for (int x = 0; x < 200; ++x) {
            const bool inside = x >= 10 && x < 190 && y >= 10 && y < 150;
            ASSERT_EQ(one[static_cast<std::size_t>(y * 200 + x) * 4 + 3], inside ? 60 : 0)
                << x << ", " << y;
        }
    EXPECT_EQ(one, painted(2));
    EXPECT_EQ(one, painted(7));
    const auto box = render::panes_box(panes, {0, 0, 200, 160});
    EXPECT_EQ((std::array<int, 4>{box.x, box.y, box.w, box.h}),
              (std::array<int, 4>{10, 10, 180, 140}));
    const std::vector<float> nearer(200 * 160, 0.6f), farther(200 * 160, 0.4f);
    EXPECT_EQ(painted(1, nearer), std::vector<std::uint8_t>(one.size(), 0));
    EXPECT_EQ(painted(1, farther), one);
}

TEST(glass, a_pane_the_eye_is_inside_of_is_cut_and_one_outside_the_picture_is_left_out) {
    const auto view = test::straight_view(64, 40);
    auto m = pane(50, {1, 1, 1, 1}, 0.2f);
    // (Laid along the way the eye looks, from behind it to before it, below it.)
    for (auto& p : m.panes[0].points)
        p.z = p.y, p.y = -3;
    present::bound_mesh(m);
    // (A mesh all of glass has no box of its own.)
    m.box = present::mesh_model::mesh_box{{-50, -3, -50}, {50, -3, 50}, 71};
    std::vector<render::gpu_pane> out;
    present::add_panes(
        m, present::place_mesh(view, test::object_at(0, 0, 0, test::identity_q15()), 256, 160, 4),
        {}, 1, {0, 0, 256, 160}, out);
    EXPECT_FALSE(out.empty());
    for (const auto& p : out)
        for (const auto& corner : p.corners)
            EXPECT_LE(corner[2], 1.0f);
    out.clear();
    const auto beside = pane(5, {1, 1, 1, 1}, 0.2f);
    present::add_panes(
        beside,
        present::place_mesh(view, test::object_at(300, 100, 0, test::identity_q15()), 256, 160, 4),
        {}, 1, {0, 0, 256, 160}, out);
    EXPECT_TRUE(out.empty());
}
