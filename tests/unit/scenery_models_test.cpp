// The far-off bodies of a system drawn as models: the attitude a body is given (its axes in the
// world, turned about its own axis, seen through the ship's camera), where a model lands in the
// view the pass of the painter makes for it, how it is lit, the disc's fade mask it shares, and the
// pack keys that ask for it.
#include "games/common/combat/wide/wide_math.h"
#include "games/common/flight/flight_math.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/scenery_models.h"
#include "games/common/supply/cockpit_content_json.h"
#include "unit/mesh_scenes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using test::rgba_canvas;

namespace {

/// The camera of a ship that has turned by `heading`, `pitch` and `roll`, as the cockpit makes it.
flight::matrix camera_of(std::uint16_t heading, std::uint16_t pitch, std::uint16_t roll) {
    static const flight::flight_math math(space3d::computed_sine_table());
    const auto neg = [](std::uint16_t n) { return static_cast<std::uint16_t>(0 - n); };
    return flight::matrix_from_angles(math, heading, neg(pitch), neg(roll));
}

/// The pixels (1 to a unit) and the camera of one pass of the painter as the cockpit makes it for a
/// body of `radius_units` that is to look `radius` pixels from a middle (`cx`, `cy`) of a picture
/// of 400 x 300 whose focal length is 400.
struct pass {
    static constexpr int focal = 400;
    int cx = 200, cy = 150;
    rgba_canvas canvas{400, 300, 1};
    present::view3d view;

    pass() {
        view.camera = test::identity_q15();
        view.wide_pixels = true;
        view.shaded = true;
        view.window = {0, 0, 399, 299, cx, cy, 2 * focal};
    }

    /// Draws `model` (one mesh made by `make_mesh_model` with a scale to `radius_units`) straight
    /// ahead at the distance that makes it `radius` pixels across from its middle, with `axes`
    /// seen through `camera` and the light `towards` (world axes), or from the eye.
    void draw(const present::mesh_model& model, int radius_units, int radius,
              const screens::model_axes& axes, const flight::matrix& camera,
              const std::array<double, 3>* towards = nullptr) {
        view.light =
            towards ? screens::light_in_camera(*towards, camera) : space3d::vec3{0, 0, 16384};
        const present::mesh_model* shown = &model;
        auto painter = present::make_software_painter(
            test::computed_trig(), [&shown](const present::model_ref&) { return shown; });
        painter->begin(view, canvas.target());
        present::draw_object o;
        o.model = {"bodies", 0};
        o.z = static_cast<std::int32_t>(-(std::int64_t{focal} * radius_units / radius));
        o.orientation = screens::mesh_orientation(axes, camera);
        painter->draw(o);
        painter->end();
    }
};

/// A ball of radius `radius` (faces of two triangles each, 24 x 12), white, as a glTF model.
present::mesh_model ball(float radius, float scale) {
    formats::gltf_model model;
    formats::gltf_mesh mesh;
    constexpr int around = 24, down = 12;
    constexpr double pi = 3.14159265358979323846;
    for (int j = 0; j <= down; ++j)
        for (int i = 0; i <= around; ++i) {
            const double theta = pi * j / down, phi = 2 * pi * i / around;
            mesh.positions.push_back(
                {static_cast<float>(radius * std::sin(theta) * std::cos(phi)),
                 static_cast<float>(radius * std::cos(theta)),
                 static_cast<float>(radius * std::sin(theta) * std::sin(phi))});
        }
    for (int j = 0; j < down; ++j)
        for (int i = 0; i < around; ++i) {
            const auto a = static_cast<std::uint32_t>(j * (around + 1) + i), b = a + around + 1;
            for (const auto k : {a, a + 1, b, a + 1, b + 1, b})
                mesh.indices.push_back(k);
        }
    mesh.colour = {1, 1, 1, 1};
    model.meshes.push_back(mesh);
    return present::make_mesh_model(model, scale);
}

/// A model of two markers on a ball's skin, one at its +z (red) and one at (0, 0.8, 0) (green),
/// each two small triangles square to each other (one across x and y, one across y and z) so that
/// one faces the camera whichever way the model is turned a quarter at a time, as the glTF files of
/// the bodies have their axes.
present::mesh_model two_markers(float scale) {
    formats::gltf_model model;
    const auto marker = [](std::array<float, 3> at, std::array<float, 4> colour) {
        formats::gltf_mesh m;
        const auto point = [&](float dx, float dy, float dz) {
            m.positions.push_back({at[0] + dx, at[1] + dy, at[2] + dz});
        };
        point(0, 0, 0), point(0.1f, 0, 0), point(0, 0.1f, 0);  // (across x and y)
        point(0, 0, 0), point(0, 0.1f, 0), point(0, 0, -0.1f); // (across y and z)
        m.indices = {0, 1, 2, 3, 4, 5};
        m.colour = colour;
        return m;
    };
    model.meshes.push_back(marker({0, 0, 1}, {1, 0, 0, 1}));
    model.meshes.push_back(marker({0, 0.8f, 0}, {0, 1, 0, 1}));
    return present::make_mesh_model(model, scale);
}

/// The middle (x, y) of the pixels of the canvas that are red (or green) lit or not: more than 40
/// in the colour and under 20 in the others; nothing if there are none.
std::optional<std::pair<double, double>> middle_of(const rgba_canvas& c, bool red) {
    double sx = 0, sy = 0;
    int n = 0;
    for (int y = 0; y < c.height; ++y)
        for (int x = 0; x < c.width; ++x) {
            const auto p = c.at(x, y);
            if (p[3] == 0)
                continue;
            const bool hit =
                red ? p[0] > 40 && p[1] < 20 && p[2] < 20 : p[1] > 40 && p[0] < 20 && p[2] < 20;
            if (hit)
                sx += x, sy += y, ++n;
        }
    if (!n)
        return std::nullopt;
    return std::pair{sx / n, sy / n};
}

/// The model's axes at the world direction (0, 1, 0), +y up, as a ship level at heading 0 sees.
screens::model_axes facing_ship() {
    return screens::axes_of_model({0, 1, 0}, {0, 1, 0});
}

} // namespace

TEST(scenery_models, the_axes_of_a_model_follow_the_ships_view_of_the_body) {
    // A ship level at heading 0 sees a body straight ahead (world +y): its right is world +x, its
    // up world +z, and the way to the ship world -y.
    const auto axes = facing_ship();
    const auto near = [](const std::array<double, 3>& a, const std::array<double, 3>& b) {
        for (std::size_t i = 0; i < 3; ++i)
            EXPECT_NEAR(a[i], b[i], 1e-9);
    };
    near(axes[1], {0, 0, 1});  // y: up
    near(axes[2], {0, -1, 0}); // z: towards the ship
    near(axes[0], {1, 0, 0});  // x: to the ship's right
    // A quarter turn about y takes what faces the ship to its right, and the right to the back.
    const auto quarter = screens::turned_about_y(axes, 32767, 0);
    near(quarter[2], {1, 0, 0});
    near(quarter[0], {0, 1, 0});
    near(quarter[1], {0, 0, 1});
    // An axis seen as pointing at the ship (z) has the ship's up for the model's z.
    const auto polar = screens::axes_of_model({0, 1, 0}, {0, 0, 1});
    near(polar[1], {0, -1, 0});
    near(polar[2], {0, 0, 1});
    // A body straight above the world has the ship's right and up as at the poles.
    const auto above = screens::world_direction({0, 0, 1}, {1, 0, 0});
    near(above, {1, 0, 0});
}

TEST(scenery_models, a_model_faces_the_ship_with_its_z_and_turns_to_the_right) {
    const auto mesh = two_markers(100.0f);
    const auto camera = flight::identity();
    constexpr int radius = 60;
    struct at_angle {
        int sine, cosine;
        double x_from_middle;
    };
    // At the start the +z marker faces the ship: the middle. A quarter turn takes it to the right
    // edge, three quarters to the left edge; the +y marker stays on the top.
    for (const auto& e : {at_angle{0, 32767, 0}, at_angle{32767, 0, radius}, at_angle{0, -32767, 0},
                          at_angle{-32767, 0, -radius}}) {
        pass p;
        p.draw(mesh, 100, radius, screens::turned_about_y(facing_ship(), e.sine, e.cosine), camera);
        const auto z = middle_of(p.canvas, true);
        const auto y = middle_of(p.canvas, false);
        ASSERT_TRUE(z && y) << e.sine << " " << e.cosine;
        EXPECT_NEAR(z->first - p.cx, e.x_from_middle, 4) << e.sine << " " << e.cosine;
        EXPECT_NEAR(y->first - p.cx, 0, 4);
        EXPECT_NEAR(p.cy - y->second, 0.833 * radius, 4) << "the +y marker is at the top";
    }
}

TEST(scenery_models, is_round_and_as_wide_as_the_disc_at_any_size_and_place_in_the_view) {
    const auto mesh = ball(1.0f, 100.0f);
    const auto camera = flight::identity();
    struct place {
        int radius, x, y;
    };
    for (const auto& e : {place{10, 200, 150}, place{40, 200, 150}, place{120, 200, 150},
                          place{40, 90, 60}, place{10, 350, 250}}) {
        {
            const int radius = e.radius;
            pass p;
            p.cx = e.x, p.cy = e.y;
            p.view.window.centre_x = p.cx, p.view.window.centre_y = p.cy;
            p.draw(mesh, 100, radius, facing_ship(), camera);
            int x0 = 1 << 20, x1 = -1, y0 = 1 << 20, y1 = -1;
            for (int y = 0; y < p.canvas.height; ++y)
                for (int x = 0; x < p.canvas.width; ++x)
                    if (p.canvas.drawn(x, y))
                        x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y),
                        y1 = std::max(y1, y);
            ASSERT_GE(x1, 0) << radius;
            // (Round to a pixel across and up, and the disc's size: the middle's pixel and the
            // ones each side of it, radius a side.)
            // (A ball seen from near is a little wider than its radius says: by the tangent cone,
            // 1 / sqrt(1 - (r / d)^2) with r / d the radius over the picture's focal length.)
            const double tolerance = 2 + 0.1 * radius;
            EXPECT_NEAR(x1 - x0 + 1, 2 * radius, tolerance) << radius;
            EXPECT_NEAR(y1 - y0 + 1, 2 * radius, tolerance) << radius;
            EXPECT_NEAR((x0 + x1 + 1) / 2.0, p.cx, 1.5) << radius;
            EXPECT_NEAR((y0 + y1 + 1) / 2.0, p.cy, 1.5) << radius;
        }
    }
}

namespace {

/// The brightness of the part of the ball in the canvas whose pixels are `left`, `right`, `top` or
/// `bottom` of its middle by a quarter of its radius or more (the mean of the red).
double mean_of_side(const pass& p, int radius, char side) {
    double sum = 0;
    int n = 0;
    for (int y = 0; y < p.canvas.height; ++y)
        for (int x = 0; x < p.canvas.width; ++x) {
            const auto c = p.canvas.at(x, y);
            if (!c[3])
                continue;
            const int dx = x - p.cx, dy = y - p.cy;
            const bool in = side == 'l'   ? dx < -radius / 4
                            : side == 'r' ? dx > radius / 4
                            : side == 't' ? dy < -radius / 4
                                          : dy > radius / 4;
            if (in)
                sum += c[0], ++n;
        }
    return n ? sum / n : 0;
}

} // namespace

TEST(scenery_models, is_lit_from_its_sun_whatever_the_ship_does) {
    const auto mesh = ball(1.0f, 100.0f);
    constexpr int radius = 80;
    const std::array<int, 3> direction{0, 1000, 0};
    // The sun is to the left of the world as a level ship sees it.
    const auto light = screens::world_direction(direction, {-1, 0, 0});
    {
        pass p;
        p.draw(mesh, 100, radius, facing_ship(), flight::identity(), &light);
        EXPECT_GT(mean_of_side(p, radius, 'l'), mean_of_side(p, radius, 'r') + 40);
        EXPECT_NEAR(mean_of_side(p, radius, 't'), mean_of_side(p, radius, 'b'), 12);
    }
    {
        // Rolled a quarter turn the same world light is above or below it, not at its side.
        pass p;
        p.draw(mesh, 100, radius, facing_ship(), camera_of(0, 0, 0x4000), &light);
        EXPECT_NEAR(mean_of_side(p, radius, 'l'), mean_of_side(p, radius, 'r'), 12);
        EXPECT_GT(std::abs(mean_of_side(p, radius, 't') - mean_of_side(p, radius, 'b')), 40);
    }
    {
        // Lit from the eye: the middle is brighter than the limb, at any attitude.
        pass p;
        p.draw(mesh, 100, radius, facing_ship(), camera_of(0x1000, 0x0800, 0x4000));
        const auto middle = p.canvas.at(p.cx, p.cy)[0],
                   limb = p.canvas.at(p.cx + radius - 4, p.cy)[0];
        EXPECT_GT(middle, limb + 30);
    }
}

TEST(scenery_models, the_disc_and_the_model_share_one_fade_mask) {
    // Every 4 x 4 cell of the view shows sixteen pixels at the full level, none at nought, and a
    // level adds pixels to a level below it and takes none away.
    for (int fade = 0; fade <= screens::cockpit_compositor::fade_full; ++fade) {
        int shown = 0;
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x) {
                const bool here = screens::cockpit_compositor::fade_shows(x + 8, y + 12, fade);
                shown += here;
                if (fade > 0)
                    EXPECT_TRUE(!screens::cockpit_compositor::fade_shows(x, y, fade - 1) || here);
            }
        EXPECT_EQ(shown, fade);
    }
}

TEST(scenery_models, a_light_in_the_cameras_axes_follows_the_ship_and_has_a_set_length) {
    const auto left = screens::world_direction({0, 1000, 0}, {-1, 0, 0});
    const auto level = screens::light_in_camera(left, flight::identity());
    EXPECT_NEAR(level[0], -16384, 8);
    EXPECT_NEAR(level[1], 0, 8);
    EXPECT_NEAR(level[2], 0, 8);
    // A ship that has turned a quarter to its left (heading) sees the same world direction ahead
    // of it (or behind, by the sign): never at its side.
    const auto turned = screens::light_in_camera(left, camera_of(0x4000, 0, 0));
    EXPECT_NEAR(turned[0], 0, 8);
    EXPECT_GT(std::abs(turned[2]), 16000);
}

TEST(scenery_models, a_mesh_stands_off_only_where_it_can_be_as_wide_as_its_disc_and_in_range) {
    using screens::scenery_mesh_distance;
    // A model of 100 that is to look 20 pixels across a picture plane 400 away stands 2,000 off.
    EXPECT_EQ(scenery_mesh_distance(100, 20, 400), 2000);
    // Its nearest is twice its radius, which is half the picture plane in pixels across: a disc
    // of that radius is as wide as it gets, and a wider one is the disc's alone.
    EXPECT_EQ(scenery_mesh_distance(100, 200, 400), 200);
    EXPECT_EQ(scenery_mesh_distance(100, 201, 400), 0);
    EXPECT_EQ(scenery_mesh_distance(100, 250, 400), 0);
    // The far end is the painter's 65535 depths, the model's radius too.
    EXPECT_EQ(scenery_mesh_distance(100, 1, 650), 65000);
    EXPECT_EQ(scenery_mesh_distance(100, 1, 656), 0);
    // Nothing to stand for: no radius, no pixels, no plane.
    EXPECT_EQ(scenery_mesh_distance(0, 20, 400), 0);
    EXPECT_EQ(scenery_mesh_distance(100, 0, 400), 0);
    EXPECT_EQ(scenery_mesh_distance(100, 20, 0), 0);
}

TEST(scenery_models, the_sun_is_a_mesh_only_where_the_world_over_it_is_one_too) {
    using screens::choose_scenery_meshes;
    using screens::scenery_mesh_body;
    const scenery_mesh_body near_world{true, true, 100, 20}, near_sun{true, true, 100, 10};
    auto choice = choose_scenery_meshes(near_world, near_sun, 800);
    EXPECT_TRUE(choice.world);
    EXPECT_TRUE(choice.sun);
    // A world 2 pixels across at 1,400 stands 70,000 off: a disc. Its sun, which would stand,
    // is a disc with it.
    const scenery_mesh_body far_world{true, true, 100, 2}, big_sun{true, true, 100, 3};
    choice = choose_scenery_meshes(far_world, big_sun, 1400);
    EXPECT_FALSE(choice.world);
    EXPECT_FALSE(choice.sun);
    // A world that is seen but has no mesh is a disc, and its sun is one with it; a world behind
    // the ship is not drawn at all and leaves its sun free.
    choice = choose_scenery_meshes({true, false, 100, 20}, near_sun, 800);
    EXPECT_FALSE(choice.world);
    EXPECT_FALSE(choice.sun);
    choice = choose_scenery_meshes({false, true, 100, 20}, near_sun, 800);
    EXPECT_FALSE(choice.world);
    EXPECT_TRUE(choice.sun) << "nothing of the world to be over";
    // A sun that cannot stand is a disc and the world still a mesh (the world is over it).
    choice = choose_scenery_meshes(near_world, {true, true, 100, 1}, 1400);
    EXPECT_TRUE(choice.world);
    EXPECT_FALSE(choice.sun);
    // A sun behind the ship or without a mesh is not a mesh.
    choice = choose_scenery_meshes(near_world, {false, true, 100, 10}, 800);
    EXPECT_FALSE(choice.sun);
    choice = choose_scenery_meshes(near_world, {true, false, 100, 10}, 800);
    EXPECT_FALSE(choice.sun);
    EXPECT_TRUE(choice.world);
}

TEST(scenery_models, a_systems_name_in_capitals_is_read_as_the_name_in_lower_case) {
    const auto read = [](const std::string& body) {
        return supply::read_cockpit_content_json(
            R"({"scenery": {"folder": "s", "sun": {"folder": "t", "body_radius": 9,
                "offset_degrees": 10, "offsets": )" +
                body + R"(}, "models": {"set": "b", "places": )" + R"({"Lectern": {"model": "m"},
                "HARBOUR": {"model": "n"}}}}})",
            "content/cockpit.json");
    };
    const auto ok = read(R"({"Lectern": 20, "margin": 30})");
    ASSERT_TRUE(ok) << ok.error().message;
    const auto& places = ok->scenery.models.places;
    EXPECT_EQ(places.count("lectern"), 1u) << "the name a game looks for";
    EXPECT_EQ(places.count("harbour"), 1u);
    EXPECT_EQ(places.count("Lectern"), 0u);
    EXPECT_EQ(ok->scenery.sun.offsets.count("lectern"), 1u);
    EXPECT_EQ(ok->scenery.sun.offsets.at("lectern"), 20);
    // Two spellings of one name are one system named twice: refused, naming the key.
    const auto twice = supply::read_cockpit_content_json(
        R"({"scenery": {"folder": "s", "models": {"set": "b", "places": {
            "lectern": {"model": "m"}, "Lectern": {"model": "n"}}}}})",
        "content/cockpit.json");
    ASSERT_FALSE(twice);
    EXPECT_NE(twice.error().message.find("'places'"), std::string::npos) << twice.error().message;
    EXPECT_NE(twice.error().message.find("lectern"), std::string::npos);
    EXPECT_NE(twice.error().message.find("twice"), std::string::npos);
    const auto offsets_twice = read(R"({"margin": 30, "MARGIN": 31})");
    ASSERT_FALSE(offsets_twice);
    EXPECT_NE(offsets_twice.error().message.find("twice"), std::string::npos);
}

TEST(scenery_models, the_pack_file_reads_the_models_and_refuses_what_does_not_fit) {
    const auto with = [](const std::string& models) {
        return supply::read_cockpit_content_json(
            R"({"scenery": {"folder": "s", "models": )" + models + "}}", "content/cockpit.json");
    };
    const auto read = with(R"({"set": "bodies", "places": {
        "lectern": {"model": "lectern", "sun": "lectern_sun", "axis": [202, 909, 364],
                    "light": [-979, 0, 206], "turn_seconds": 240},
        "harbour": {"model": "ark", "turned": 12124}}})");
    ASSERT_TRUE(read) << read.error().message;
    const auto& m = read->scenery.models;
    EXPECT_TRUE(m.present);
    EXPECT_EQ(m.set, "bodies");
    ASSERT_EQ(m.places.size(), 2u);
    const auto& lectern = m.places.at("lectern");
    EXPECT_EQ(lectern.model, "lectern");
    EXPECT_EQ(lectern.sun, "lectern_sun");
    EXPECT_EQ(lectern.axis, (std::array<int, 3>{202, 909, 364}));
    EXPECT_EQ(lectern.light, (std::array<int, 3>{-979, 0, 206}));
    EXPECT_FALSE(lectern.lit_from_eye);
    EXPECT_EQ(lectern.turn_seconds, 240);
    const auto& harbour = m.places.at("harbour");
    EXPECT_TRUE(harbour.lit_from_eye);
    EXPECT_EQ(harbour.axis, (std::array<int, 3>{0, 1, 0}));
    EXPECT_EQ(harbour.turned, 12124);
    EXPECT_EQ(harbour.world_radar_colour, -1) << "(left out: the radar's own)";
    EXPECT_EQ(harbour.sun_radar_colour, -1);
    // (The colours of the world's and the sun's dots on the radar.)
    const auto coloured = with(R"({"set": "b", "places": {"x": {"model": "m",
        "world_radar_colour": 0, "sun_radar_colour": 255}}})");
    ASSERT_TRUE(coloured) << coloured.error().message;
    EXPECT_EQ(coloured->scenery.models.places.at("x").world_radar_colour, 0);
    EXPECT_EQ(coloured->scenery.models.places.at("x").sun_radar_colour, 255);
    // (The eye may be asked for by name.)
    const auto eye = with(R"({"set": "b", "places": {"x": {"model": "m", "light": "eye"}}})");
    ASSERT_TRUE(eye) << eye.error().message;
    EXPECT_TRUE(eye->scenery.models.places.at("x").lit_from_eye);
    // Absent: nothing.
    const auto plain =
        supply::read_cockpit_content_json(R"({"scenery": {"folder": "s"}})", "c.json");
    ASSERT_TRUE(plain);
    EXPECT_FALSE(plain->scenery.models.present);

    const auto fails = [&](const std::string& models, const std::string& expect) {
        const auto r = with(models);
        ASSERT_FALSE(r) << models;
        EXPECT_NE(r.error().message.find(expect), std::string::npos) << r.error().message;
        EXPECT_NE(r.error().message.find("content/cockpit.json"), std::string::npos);
    };
    fails(R"({"places": {"a": {"model": "m"}}})", "'scenery' 'models': 'set' is needed");
    fails(R"({"set": "b"})", "'scenery' 'models': 'places' is needed");
    fails(R"({"set": "b", "places": {}})", "'scenery' 'models' 'places': must be an object");
    fails(R"({"set": "../b", "places": {"a": {"model": "m"}}})", "'scenery' 'models' 'set'");
    fails(R"({"set": "b", "places": {"a": {}}})",
          "'scenery' 'models' 'places' 'a': 'model' is needed");
    fails(R"({"set": "b", "places": {"a": {"model": "m", "spin": 1}}})",
          "'scenery' 'models' 'places' 'a': 'spin' is not a key here");
    fails(R"({"set": "b", "places": {"a": {"model": 3}}})",
          "'scenery' 'models' 'places' 'a' 'model': must be a plain name");
    fails(R"({"set": "b", "places": {"a": {"model": "m", "axis": [0, 0, 0]}}})",
          "'axis': must not be all zero");
    fails(R"({"set": "b", "places": {"a": {"model": "m", "axis": [1, 2]}}})",
          "'axis': must be a list of 3");
    fails(R"({"set": "b", "places": {"a": {"model": "m", "light": "sun"}}})",
          "'light': must be \"eye\" or a list of 3");
    fails(R"({"set": "b", "places": {"a": {"model": "m", "light": [0, 0, 0]}}})",
          "'light': must not be all zero");
    fails(R"({"set": "b", "places": {"a": {"model": "m", "turn_seconds": 86401}}})",
          "'turn_seconds': must be a whole number from 0 to 86400");
    fails(R"({"set": "b", "places": {"a": {"model": "m", "turned": 65536}}})",
          "'turned': must be a whole number from 0 to 65535");
    fails(R"({"set": "b", "places": {"a": {"model": "m", "world_radar_colour": 256}}})",
          "'world_radar_colour': must be a whole number from 0 to 255");
    fails(R"({"set": "b", "places": {"a": {"model": "m", "sun_radar_colour": -1}}})",
          "'sun_radar_colour': must be a whole number from 0 to 255");
}

TEST(scenery_models, the_pack_file_reads_the_bodies_in_space_and_refuses_what_does_not_fit) {
    const auto with = [](const std::string& bodies, const std::string& extra = "") {
        return supply::read_cockpit_content_json(
            R"({"scenery": {"folder": "s", "directions": [[0, 1000, 0]],
                "distances": {"body_radius": 5000, "resting": 50000, "arrival": 90000,
                              "departure": 90000},
                "world": {"body_radius": 5000},
                "sun": {"folder": "t", "body_radius": 1700, "offset_degrees": 25},
                "models": {"set": "b", "places": {"a": {"model": "m"}}}, "bodies": )" +
                bodies + extra + "}}",
            "content/cockpit.json");
    };
    const auto read = with(R"({"world_distance": 25000, "sun_distance": 1000000})");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(read->scenery.bodies.present);
    EXPECT_EQ(read->scenery.bodies.world_distance, 25000);
    EXPECT_EQ(read->scenery.bodies.sun_distance, 1000000);
    const auto none =
        supply::read_cockpit_content_json(R"({"scenery": {"folder": "s"}})", "c.json");
    ASSERT_TRUE(none);
    EXPECT_FALSE(none->scenery.bodies.present);

    const auto fails = [&](const std::string& bodies, const std::string& expect) {
        const auto r = with(bodies);
        ASSERT_FALSE(r) << bodies;
        EXPECT_NE(r.error().message.find(expect), std::string::npos) << r.error().message;
        EXPECT_NE(r.error().message.find("content/cockpit.json"), std::string::npos);
    };
    fails(R"({"sun_distance": 9})", "'scenery' 'bodies': 'world_distance' is needed");
    fails(R"({"world_distance": 9})", "'scenery' 'bodies': 'sun_distance' is needed");
    fails(R"({"world_distance": 0, "sun_distance": 9})", "'world_distance'");
    fails(R"({"world_distance": 9, "sun_distance": 4000001})", "'sun_distance'");
    fails(R"({"world_distance": 9, "sun_distance": 8})", "'sun_distance'");
    fails(R"({"world_distance": 9, "sun_distance": 10, "x": 1})", "'scenery' 'bodies'");
    // A sun that would be too large to keep ships out of.
    fails(R"({"world_distance": 1, "sun_distance": 4000000})", "sun larger");
    // Without models there is nothing to draw.
    const auto bare = supply::read_cockpit_content_json(
        R"({"scenery": {"folder": "s", "directions": [[0, 1000, 0]],
            "distances": {"body_radius": 5000, "resting": 50000, "arrival": 90000,
                          "departure": 90000},
            "bodies": {"world_distance": 9, "sun_distance": 10}}})",
        "content/cockpit.json");
    ASSERT_FALSE(bare);
    EXPECT_NE(bare.error().message.find("needs 'models'"), std::string::npos)
        << bare.error().message;
}

TEST(scenery_models, a_second_body_must_stand_within_the_fights_space) {
    const auto with = [](int world_distance, const std::string& place) {
        return supply::read_cockpit_content_json(
            R"({"scenery": {"folder": "s", "directions": [[0, 1000, 0]],
                "distances": {"body_radius": 5000, "resting": 50000, "arrival": 90000,
                              "departure": 90000},
                "world": {"body_radius": 5000},
                "models": {"set": "b", "places": {"a": {"model": "m"}}},
                "second": {"folder": "b", "places": {"harbour": {"model": "ark",
                           "body_radius": 1000, "place": )" +
                place + R"(}}},
                "bodies": {"world_distance": )" +
                std::to_string(world_distance) + R"(, "sun_distance": 4000000}}})",
            "content/cockpit.json");
    };
    // The place scaled by 4,000,000 / 50,000 is 16,000,000 units out: beyond the space.
    const auto far = with(4000000, "[200000, 0, 1000]");
    ASSERT_FALSE(far);
    EXPECT_NE(far.error().message.find("outside the fight's space"), std::string::npos)
        << far.error().message;
    EXPECT_NE(far.error().message.find("harbour"), std::string::npos);
    // The same place at a nearer world, and a small place at a far one, are read.
    EXPECT_TRUE(with(25000, "[200000, 0, 1000]"));
    EXPECT_TRUE(with(3000000, "[2600, -1600, 30000]"));
}

TEST(scenery_models, the_pack_file_reads_a_second_body_and_refuses_what_does_not_fit) {
    const auto with = [](const std::string& second, const std::string& extra = "") {
        return supply::read_cockpit_content_json(
            R"({"scenery": {"folder": "s", "directions": [[0, 1000, 0]],
                "distances": {"body_radius": 5000, "resting": 50000, "arrival": 90000,
                              "departure": 90000},
                "models": {"set": "b", "places": {"a": {"model": "m"}}}, "second": )" +
                second + extra + "}}",
            "content/cockpit.json");
    };
    const auto read = with(R"({"folder": "bodies", "places": {"harbour": {
        "picture": "harbour_ark", "model": "ark", "body_radius": 1000, "place": [2600, -1600, 30000],
        "axis": [100, 960, 260], "light": [-865, 0, 503], "turn_seconds": 0, "turned": 12124}}})");
    ASSERT_TRUE(read) << read.error().message;
    const auto& s = read->scenery.second;
    EXPECT_TRUE(s.present);
    EXPECT_EQ(s.folder, "bodies");
    ASSERT_EQ(s.places.size(), 1u);
    const auto& ark = s.places.at("harbour");
    EXPECT_EQ(ark.picture, "harbour_ark");
    EXPECT_EQ(ark.model, "ark");
    EXPECT_EQ(ark.body_radius, 1000);
    EXPECT_EQ(ark.at, (std::array<int, 3>{2600, -1600, 30000}));
    EXPECT_EQ(ark.axis, (std::array<int, 3>{100, 960, 260}));
    EXPECT_EQ(ark.light, (std::array<int, 3>{-865, 0, 503}));
    EXPECT_FALSE(ark.lit_from_eye);
    EXPECT_EQ(ark.turned, 12124);
    // (A name in capitals is read as the name in lower case; the picture and the rest are
    // optional.)
    const auto minimal = with(
        R"({"folder": "b", "places": {"HARBOUR": {"model": "ark", "body_radius": 7, "place": [0, 0, 1]}}})");
    ASSERT_TRUE(minimal) << minimal.error().message;
    EXPECT_EQ(minimal->scenery.second.places.count("harbour"), 1u);
    EXPECT_TRUE(minimal->scenery.second.places.at("harbour").lit_from_eye);
    // Absent: none.
    const auto none =
        supply::read_cockpit_content_json(R"({"scenery": {"folder": "s"}})", "c.json");
    ASSERT_TRUE(none);
    EXPECT_FALSE(none->scenery.second.present);

    const auto fails = [&](const std::string& second, const std::string& expect) {
        const auto r = with(second);
        ASSERT_FALSE(r) << second;
        EXPECT_NE(r.error().message.find(expect), std::string::npos) << r.error().message;
        EXPECT_NE(r.error().message.find("content/cockpit.json"), std::string::npos);
    };
    const std::string at = R"("model": "ark", "body_radius": 1000, "place": [1, 2, 3])";
    const auto one = [](const std::string& body) {
        return R"({"folder": "b", "places": {"a": {)" + body + "}}}";
    };
    fails(R"({"places": {}})", "'scenery' 'second': 'folder' is needed");
    fails(R"({"folder": "b"})", "'scenery' 'second': 'places' is needed");
    fails(R"({"folder": "b", "places": {}})", "'places': must be an object");
    fails(R"({"folder": "../b", "places": {"a": {)" + at + "}}}", "'scenery' 'second' 'folder'");
    fails(one(R"("body_radius": 1000, "place": [1, 2, 3])"), "'a': 'model' is needed");
    fails(one(R"("model": "m", "place": [1, 2, 3])"), "'a': 'body_radius' is needed");
    fails(one(R"("model": "m", "body_radius": 5)"), "'a': 'place' is needed");
    fails(one(at + R"(, "spin": 1)"), "'a': 'spin' is not a key here");
    fails(one(R"("model": "m", "body_radius": 0, "place": [1, 2, 3])"), "'body_radius'");
    fails(one(R"("model": "m", "body_radius": 16777217, "place": [1, 2, 3])"), "'body_radius'");
    fails(one(R"("model": "m", "body_radius": 5, "place": [1, 2])"),
          "'place': must be a list of 3");
    fails(one(R"("model": "m", "body_radius": 5, "place": [16777217, 0, 1])"), "'place'");
    // (It is not behind the resting ship; it may lie beyond the world's place.)
    fails(one(R"("model": "m", "body_radius": 5, "place": [0, 0, 50000])"), "'towards'");
    for (const char* beyond : {"[0, 0, 0]", "[-40000, 3000, -30000]"}) {
        const auto read =
            with(one(std::string(R"("model": "m", "body_radius": 5, "place": )") + beyond));
        ASSERT_TRUE(read) << beyond << ": " << read.error().message;
    }
    EXPECT_EQ(with(one(R"("model": "m", "body_radius": 5, "place": [-40000, 3000, -30000])"))
                  ->scenery.second.places.at("a")
                  .at,
              (std::array<int, 3>{-40000, 3000, -30000}));
    fails(one(at + R"(, "axis": [0, 0, 0])"), "'axis': must not be all zero");
    fails(one(at + R"(, "light": "sun")"), "'light': must be \"eye\" or a list of 3");
    fails(one(at + R"(, "turn_seconds": 86401)"), "'turn_seconds'");
    fails(one(at + R"(, "turned": 65536)"), "'turned'");
    fails(R"({"folder": "b", "places": {"a": {)" + at + R"(}, "A": {)" + at + "}}}", "twice");
    // It needs the models and the distances that place it.
    const std::string place_a = R"("second": {"folder": "b", "places": {"a": {"model": "m",
        "body_radius": 5, "place": [0, 0, 1]}}})";
    const std::string distances =
        R"("distances": {"body_radius": 5000, "resting": 50000, "arrival": 90000, "departure": 90000},)";
    const std::string models = R"("models": {"set": "b", "places": {"a": {"model": "m"}}},)";
    for (const auto& without : {R"({"scenery": {"folder": "s", "directions": [[0, 1000, 0]],)" +
                                    distances + place_a + "}}",
                                R"({"scenery": {"folder": "s", )" + models + place_a + "}}"}) {
        const auto r = supply::read_cockpit_content_json(without, "content/cockpit.json");
        ASSERT_FALSE(r) << without;
        EXPECT_NE(r.error().message.find("'scenery' 'second': needs"), std::string::npos)
            << r.error().message;
    }
    // In the fight's space it must be a body a keep-out sphere can have.
    const auto huge = with(
        R"({"folder": "b", "places": {"a": {"model": "m", "body_radius": 9000000, "place": [0, 0, 1]}}})",
        R"(, "bodies": {"world_distance": 25000, "sun_distance": 1000000})");
    ASSERT_FALSE(huge);
    EXPECT_NE(huge.error().message.find("8388607"), std::string::npos) << huge.error().message;
}

TEST(scenery_models, the_masses_of_the_bodies_for_gravity_are_read_and_kept_in_range) {
    const auto with = [](const std::string& bodies, const std::string& place = "") {
        return supply::read_cockpit_content_json(
            R"({"scenery": {"folder": "s", "directions": [[0, 1000, 0]],
                "distances": {"body_radius": 5000, "resting": 50000, "arrival": 90000,
                              "departure": 90000},
                "world": {"body_radius": 5000},
                "sun": {"folder": "t", "body_radius": 1700, "offset_degrees": 25},
                "models": {"set": "b", "places": {"a": {"model": "m"}}},
                "second": {"folder": "b", "places": {"harbour": {"model": "ark",
                           "body_radius": 1000, "place": [0, 0, 1])" +
                place + R"(}}},
                "bodies": )" +
                bodies + "}}",
            "content/cockpit.json");
    };
    const auto read = with(
        R"({"world_distance": 25000, "sun_distance": 1000000, "world_mass": 5000000, "sun_mass": 2000000000})",
        R"(, "body_mass": 2000000)");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->scenery.bodies.world_mass, 5000000);
    EXPECT_EQ(read->scenery.bodies.sun_mass, 2000000000);
    EXPECT_EQ(read->scenery.second.places.at("harbour").body_mass, 2000000);
    const auto none = with(R"({"world_distance": 25000, "sun_distance": 1000000})");
    ASSERT_TRUE(none);
    EXPECT_EQ(none->scenery.bodies.world_mass, 0);
    EXPECT_EQ(none->scenery.bodies.sun_mass, 0);
    EXPECT_EQ(none->scenery.second.places.at("harbour").body_mass, 0);
    EXPECT_TRUE(with(R"({"world_distance": 1, "sun_distance": 1, "world_mass": 2147483647})"));
    for (const char* bad : {R"("world_mass": 2147483648)", R"("world_mass": -1)",
                            R"("sun_mass": 2147483648)", R"("sun_mass": 1.5)"}) {
        const auto r = with(std::string(R"({"world_distance": 1, "sun_distance": 1, )") + bad + "}");
        EXPECT_FALSE(r) << bad;
    }
    EXPECT_FALSE(
        with(R"({"world_distance": 1, "sun_distance": 1})", R"(, "body_mass": 2147483648)"));
}

TEST(scenery_models, a_place_may_give_its_own_masses_of_world_and_sun_for_gravity) {
    const auto with = [](const std::string& place) {
        return supply::read_cockpit_content_json(
            R"({"scenery": {"folder": "s", "directions": [[0, 1000, 0]],
                "distances": {"body_radius": 5000, "resting": 50000, "arrival": 90000,
                              "departure": 90000},
                "world": {"body_radius": 5000},
                "sun": {"folder": "t", "body_radius": 1700, "offset_degrees": 25},
                "models": {"set": "b", "places": {"a": {"model": "m")" +
                place + R"(}, "b": {"model": "m"}}},
                "bodies": {"world_distance": 25000, "sun_distance": 1000000,
                           "world_mass": 5000000, "sun_mass": 2000000000}}})",
            "content/cockpit.json");
    };
    const auto read = with(R"(, "world_mass": 7000000, "sun_mass": 0)");
    ASSERT_TRUE(read) << read.error().message;
    const auto& places = read->scenery.models.places;
    EXPECT_EQ(places.at("a").world_mass, 7000000);
    EXPECT_EQ(places.at("a").sun_mass, 0) << "(0 is a sun that pulls nothing)";
    EXPECT_EQ(places.at("b").world_mass, -1) << "(left out: the shared mass)";
    EXPECT_EQ(places.at("b").sun_mass, -1);
    EXPECT_TRUE(with(R"(, "world_mass": 2147483647)"));
    for (const char* bad : {R"(, "world_mass": 2147483648)", R"(, "world_mass": -1)",
                            R"(, "sun_mass": 2147483648)", R"(, "sun_mass": 1.5)"})
        EXPECT_FALSE(with(bad)) << bad;
}

TEST(scenery_models, the_pack_file_reads_the_sky_and_refuses_what_does_not_fit) {
    const auto with = [](const std::string& sky) {
        return supply::read_cockpit_content_json(
            R"({"scenery": {"folder": "s", "directions": [[0, 1000, 0]],
                "distances": {"body_radius": 5000, "resting": 50000, "arrival": 90000,
                              "departure": 90000},
                "world": {"body_radius": 5000},
                "sun": {"folder": "t", "body_radius": 1700, "offset_degrees": 25},
                "models": {"set": "b", "places": {"a": {"model": "m"}}},
                "bodies": {"world_distance": 25000, "sun_distance": 1000000},
                "sky": )" +
                sky + "}}",
            "content/cockpit.json");
    };
    const auto read = with(R"({"places": {"Harbour": {
        "world": {"radius": 153000000, "mass": 685810546875, "mass_shift": 14, "radar_colour": 12},
        "sun": {"radius": 15300000000}}, "slag": {"world": {"radius": 100000000}}}})");
    ASSERT_TRUE(read) << read.error().message;
    const auto& sky = read->scenery.sky;
    EXPECT_TRUE(sky.present);
    ASSERT_EQ(sky.places.size(), 2u);
    const auto& harbour = sky.places.at("harbour");
    EXPECT_TRUE(harbour.has_world);
    EXPECT_TRUE(harbour.has_sun);
    EXPECT_EQ(harbour.world.radius, 153000000);
    EXPECT_EQ(harbour.world.mass, 685810546875u);
    EXPECT_EQ(harbour.world.mass_shift, 14);
    EXPECT_EQ(harbour.world.radar_colour, 12);
    EXPECT_EQ(harbour.sun.radius, 15300000000ll);
    EXPECT_EQ(harbour.sun.mass, 0u) << "(left out: it pulls nothing)";
    EXPECT_EQ(harbour.sun.radar_colour, -1) << "(left out: the picture's)";
    EXPECT_FALSE(sky.places.at("slag").has_sun);
    // Absent: none.
    const auto without =
        supply::read_cockpit_content_json(R"({"scenery": {"folder": "s"}})", "c.json");
    ASSERT_TRUE(without);
    EXPECT_FALSE(without->scenery.sky.present);

    const auto fails = [&](const std::string& body, const std::string& expect) {
        const auto r = with(body);
        ASSERT_FALSE(r) << body;
        EXPECT_NE(r.error().message.find(expect), std::string::npos) << r.error().message;
    };
    const auto one = [](const std::string& body) { return R"({"places": {"a": {)" + body + "}}}"; };
    fails(R"({})", "'scenery' 'sky': 'places' is needed");
    fails(R"({"places": {}})", "must be an object of 1 to 64 systems");
    fails(one(R"("moon": {"radius": 5})"), "'moon' is not a key here");
    fails(one(""), "needs a 'world' or a 'sun'");
    fails(one(R"("world": {})"), "'radius' is needed");
    fails(one(R"("world": {"radius": 0})"), "'radius'");
    fails(one(R"("world": {"radius": 1099511627777})"), "'radius'");
    fails(one(R"("world": {"radius": 153000000, "mass": 281474976710657})"), "'mass'");
    fails(one(R"("world": {"radius": 153000000, "mass": -1})"), "'mass'");
    fails(one(R"("world": {"radius": 153000000, "mass_shift": 25})"), "'mass_shift'");
    fails(one(R"("world": {"radius": 153000000, "radar_colour": 256})"), "'radar_colour'");
    fails(one(R"("world": {"radius": 153000000, "size": 1})"), "'size' is not a key here");
    // (A world of 500,000,000,000 units across its radius would stand five times as far off.)
    fails(one(R"("world": {"radius": 500000000000})"), "farther than 2^40");
    fails(R"({"places": {"a": {"world": {"radius": 1000}}, "A": {"world": {"radius": 1000}}}})",
          "twice");
    // It needs what places it: the bodies.
    const auto no_bodies = supply::read_cockpit_content_json(
        R"({"scenery": {"folder": "s", "sky": {"places": {"a": {"world": {"radius": 1000}}}}}})",
        "c.json");
    ASSERT_FALSE(no_bodies);
    EXPECT_NE(no_bodies.error().message.find("needs 'bodies'"), std::string::npos);
}

namespace {

/// The attitude of a body as the real numbers give it (the attitude this was once worked out as,
/// in floating point), the reference of `scenery_facing`.
std::array<std::int32_t, 9> facing_in_reals(const std::array<int, 3>& towards,
                                            const std::array<int, 3>& axis, int sine, int cosine) {
    const auto axes = screens::turned_about_y(screens::axes_of_model(towards, axis), sine, cosine);
    const auto q30 = [](double v) {
        return static_cast<std::int32_t>(std::lround(std::clamp(v, -1.0, 1.0) * 1073741824.0));
    };
    combat::wide::mat m{};
    for (std::size_t i = 0; i < 3; ++i) {
        m[3 * i] = q30(-axes[0][i]);
        m[3 * i + 1] = q30(axes[2][i]);
        m[3 * i + 2] = q30(axes[1][i]);
    }
    return combat::wide::orthonormal(m);
}

} // namespace

TEST(scenery_models, the_attitude_of_a_body_is_worked_out_in_whole_numbers_to_what_the_reals_give) {
    int worst = 0, cases = 0;
    const std::array<std::array<int, 3>, 7> directions{{{0, 1, 0},
                                                        {1, 0, 0},
                                                        {-3, 7, 2},
                                                        {5, -2, 9},
                                                        {120, 4000, -300},
                                                        {-17, -23, 1},
                                                        {0, 0, 1}}};
    const std::array<std::array<int, 3>, 6> axes{
        {{0, 1, 0}, {1, 0, 0}, {0, 0, 1}, {3, 5, -2}, {-1, 2, 7}, {0, 0, -1}}};
    const std::array<std::pair<int, int>, 5> turns{
        {{0, 32767}, {32767, 0}, {0, -32767}, {-32767, 0}, {23170, 23170}}};
    for (const auto& d : directions)
        for (const auto& a : axes)
            for (const auto& [sine, cosine] : turns) {
                const auto whole = screens::scenery_facing(d, a, sine, cosine);
                const auto reals = facing_in_reals(d, a, sine, cosine);
                for (std::size_t i = 0; i < 9; ++i)
                    worst = std::max(worst, std::abs(whole[i] - reals[i]));
                for (std::size_t i = 0; i < 9; ++i)
                    if (std::abs(whole[i] - reals[i]) > 4096) {
                        ADD_FAILURE()
                            << d[0] << "," << d[1] << "," << d[2] << " axis " << a[0] << "," << a[1]
                            << "," << a[2] << " turn " << sine << "," << cosine << " at " << i
                            << ": " << whole[i] << " vs " << reals[i];
                        break;
                    }
                ++cases;
            }
    EXPECT_GT(cases, 100);
    // (A Q30 unit is a billionth: the two agree to a few thousandths of a millionth.)
    EXPECT_LE(worst, 1 << 12) << "the largest difference, in Q30 units";
    // The same call gives the same attitude, and it is a rotation.
    const auto once = screens::scenery_facing({-3, 7, 2}, {3, 5, -2}, 23170, 23170);
    EXPECT_EQ(once, screens::scenery_facing({-3, 7, 2}, {3, 5, -2}, 23170, 23170));
}
