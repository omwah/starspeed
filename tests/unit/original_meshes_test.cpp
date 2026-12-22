// The original models told to the GPU (object_renderer::trace, present/original_meshes.h), with no
// GPU: what is traced is what is drawn, the triangles made of it cover what the original fills,
// the order is kept by depth, the switch is read as documented, and wherever no GPU draws (none,
// or a layer drawn on the processor) the original's own picture is what is laid on.
#include "formats/original/model.h"
#include "games/common/present/mesh_painter.h"
#include "games/common/present/original_meshes.h"
#include "games/common/present/original_presentation.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/space3d/object_renderer.h"
#include "render/frame.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <vector>

namespace {

using namespace starspeed;
using games::space3d::traced_primitive;

// A catalog with one object: a triangle facing the camera, drawn with colour number 2.
std::vector<std::uint8_t> triangle_object() {
    std::vector<std::uint8_t> d;
    auto w16 = [&](int v) {
        d.push_back(static_cast<std::uint8_t>(v)), d.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    auto w32 = [&](std::int32_t v) { w16(v & 0xFFFF), w16((v >> 16) & 0xFFFF); };
    w16(1), w16(4);
    w16(0x8001), w16(8);
    w16(50), w16(1), w16(3), w16(1);
    w16(0), w16(0), w16(32), w32(-1000);
    d.push_back(3), d.push_back(0), d.push_back(1), d.push_back(2);
    w16(100), w16(0), w16(0);
    w16(0), w16(100), w16(0);
    w16(-100), w16(-100), w16(0);
    w16(3);
    w16(0 | 1 << 8), w16(1 | 2 << 8), w16(2 | 0 << 8);
    w16(static_cast<int>(d.size()) + 2);
    d.push_back(3), d.push_back(0), d.push_back(1), d.push_back(2), d.push_back(2);
    d.push_back(0xFF);
    return d;
}

struct scene {
    games::space3d::trig_tables made = games::space3d::computed_trig_tables();
    games::space3d::trig trig{made.tables, made.octants};
    formats::model_catalog catalog;
    games::space3d::mat3 identity{{{32767, 0, 0}, {0, 32767, 0}, {0, 0, 32767}}};
    std::array<std::uint8_t, 256> colours{};
    games::space3d::view_window window{0, 0, 319, 199, 159, 99};
    std::vector<std::int16_t> animation = std::vector<std::int16_t>(32);

    scene() {
        auto parsed = formats::parse_model_catalog(triangle_object());
        EXPECT_TRUE(parsed);
        catalog = std::move(*parsed);
        catalog.name = "triangle";
        colours[2] = 0x20;
    }
    games::space3d::object_renderer renderer(bool shaded) const {
        games::space3d::object_renderer r(trig);
        r.set_view(identity, 0x80, true);
        r.set_window(window);
        r.set_colours(colours);
        r.set_shading(shaded);
        return r;
    }
    games::present::view3d view() const {
        games::present::view3d v;
        v.camera = identity;
        v.zoom = 0x80;
        v.wide_pixels = true;
        v.window = window;
        v.colours = &colours;
        return v;
    }
};

TEST(object_renderer_trace, tells_the_polygon_draw_fills_in_the_colour_it_fills_it_in) {
    const scene s;
    for (const bool shaded : {false, true})
        for (const bool lit : {false, true}) {
            auto r = s.renderer(shaded);
            r.set_lit(lit);
            std::vector<std::uint8_t> picture(320 * 200, 0);
            r.draw({picture.data(), 320}, s.catalog.objects[0], 0, 0, -400, s.identity,
                   s.animation);
            std::vector<traced_primitive> traced;
            r.trace(s.catalog.objects[0], 0, 0, -400, s.identity, s.animation, traced);
            ASSERT_EQ(traced.size(), 1u);
            EXPECT_EQ(traced[0].what, traced_primitive::kind::polygon);
            EXPECT_EQ(traced[0].at.size(), 6u) << "three edges, two ends each";
            for (const auto& end : traced[0].at)
                EXPECT_GE(end[2], 65536) << "in front of the eye";
            const auto drawn =
                std::find_if(picture.begin(), picture.end(), [](std::uint8_t v) { return v != 0; });
            ASSERT_NE(drawn, picture.end());
            EXPECT_EQ(traced[0].colour, *drawn) << "shaded " << shaded << " lit " << lit;
            if (lit) {
                EXPECT_EQ(traced[0].colour, 0x10);
            }
        }
}

TEST(object_renderer_trace, tells_nothing_where_draw_draws_nothing) {
    const scene s;
    auto r = s.renderer(false);
    std::vector<traced_primitive> traced;
    r.trace(s.catalog.objects[0], 0, 0, 400, s.identity, s.animation, traced);
    EXPECT_TRUE(traced.empty()) << "behind the camera";
    // (Turned away: the face is not in sight.)
    const auto away = games::space3d::rotation_zyx(s.trig, 0x8000, 0, 0);
    r.trace(s.catalog.objects[0], 0, 0, -400, away, s.animation, traced);
    std::vector<std::uint8_t> picture(320 * 200, 0);
    r.draw({picture.data(), 320}, s.catalog.objects[0], 0, 0, -400, away, s.animation);
    EXPECT_EQ(traced.empty(),
              std::all_of(picture.begin(), picture.end(), [](std::uint8_t v) { return v == 0; }));
}

TEST(original_meshes, triangles_cover_what_the_original_fills) {
    const scene s;
    auto r = s.renderer(false);
    std::vector<std::uint8_t> picture(320 * 200, 0);
    r.draw({picture.data(), 320}, s.catalog.objects[0], 0, 0, -400, s.identity, s.animation);
    std::vector<traced_primitive> traced;
    r.trace(s.catalog.objects[0], 0, 0, -400, s.identity, s.animation, traced);
    games::present::traced_mesh mesh;
    games::present::add_traced(traced, s.window, mesh);
    EXPECT_EQ(mesh.primitives, 1);
    ASSERT_FALSE(mesh.indices.empty());
    EXPECT_EQ(mesh.indices.size() % 3, 0u);
    for (const auto& p : mesh.points) {
        EXPECT_GE(p.x, 0.0f);
        EXPECT_LE(p.x, 320.0f);
        EXPECT_GE(p.y, 0.0f);
        EXPECT_LE(p.y, 200.0f);
        EXPECT_EQ(p.z, 0.0f) << "the first in the drawing order";
        EXPECT_FLOAT_EQ(p.u, (0x20 + 0.5f) / 256.0f) << "its index on the ramp";
    }
    // Pixels whose middle the triangles cover, against those the original filled.
    const auto inside = [&](double x, double y) {
        for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
            const auto& a = mesh.points[mesh.indices[t]];
            const auto& b = mesh.points[mesh.indices[t + 1]];
            const auto& c = mesh.points[mesh.indices[t + 2]];
            const auto side = [&](const auto& p, const auto& q) {
                return (q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x);
            };
            const double d1 = side(a, b), d2 = side(b, c), d3 = side(c, a);
            if ((d1 >= 0 && d2 >= 0 && d3 >= 0) || (d1 <= 0 && d2 <= 0 && d3 <= 0))
                return true;
        }
        return false;
    };
    std::size_t both = 0, either = 0;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 320; ++x) {
            const bool original = picture[static_cast<std::size_t>(y * 320 + x)] != 0;
            const bool ours = inside(x + 0.5, y + 0.5);
            both += original && ours;
            either += original || ours;
        }
    ASSERT_GT(either, 100u);
    EXPECT_GE(static_cast<double>(both) / static_cast<double>(either), 0.9);
}

TEST(original_meshes, later_primitives_are_nearer) {
    const auto m = games::present::traced_clip(320, 200, 3);
    const auto depth = [&](float order) { return m[10] * order + m[14]; };
    for (int n = 0; n < 3; ++n) {
        EXPECT_GT(depth(static_cast<float>(n)), 0.0f);
        EXPECT_LT(depth(static_cast<float>(n)), 1.0f);
        EXPECT_LT(depth(static_cast<float>(n)), depth(static_cast<float>(n + 1)))
            << "the GPU keeps the greater depth";
    }
    // x across from -1 to 1, y down the picture from 1 to -1.
    EXPECT_FLOAT_EQ(m[0] * 0 + m[12], -1.0f);
    EXPECT_FLOAT_EQ(m[0] * 320 + m[12], 1.0f);
    EXPECT_FLOAT_EQ(m[5] * 0 + m[13], 1.0f);
    EXPECT_FLOAT_EQ(m[5] * 200 + m[13], -1.0f);
}

TEST(original_meshes, the_switch_is_read_as_documented) {
    using games::present::original_models_asked;
    for (const char* off :
         {static_cast<const char*>(nullptr), "", "0", "false", "no", "off", "OFF", "False", "No"}) {
        const auto c = original_models_asked(off);
        EXPECT_EQ(c.per_unit, 0) << (off ? off : "(unset)");
        EXPECT_TRUE(c.warning.empty()) << (off ? off : "(unset)");
    }
    for (const char* on : {"1", "on", "ON", "true", "True", "yes", "YES"}) {
        const auto c = original_models_asked(on);
        EXPECT_EQ(c.per_unit, 4) << on;
        EXPECT_TRUE(c.warning.empty()) << on;
    }
    EXPECT_EQ(original_models_asked("2").per_unit, 2);
    EXPECT_EQ(original_models_asked("3").per_unit, 3);
    EXPECT_EQ(original_models_asked("16").per_unit, 16);
    for (const char* other : {"17", "2x", "maybe", "-3", " 3"}) {
        const auto c = original_models_asked(other);
        EXPECT_EQ(c.per_unit, 0) << other << ": not understood is off";
        EXPECT_FALSE(c.warning.empty()) << other << ": and said so";
    }
}

TEST(original_meshes,
     the_mode_is_only_for_an_original_game_in_a_window_with_the_executor_not_recording) {
    using games::present::original_models_wanted;
    const games::present::original_models_choice asked{3, {}};
    EXPECT_EQ(original_models_wanted(asked, true, false, false, false, false), 3);
    EXPECT_EQ(original_models_wanted(asked, false, false, false, false, false), 0) << "no executor";
    EXPECT_EQ(original_models_wanted(asked, true, true, false, false, false), 0) << "software";
    EXPECT_EQ(original_models_wanted(asked, true, false, true, false, false), 0) << "a pack game";
    EXPECT_EQ(original_models_wanted(asked, true, false, false, true, false), 0)
        << "no window (a replay, a walk, a shot)";
    EXPECT_EQ(original_models_wanted(asked, true, false, false, false, true), 0) << "recording";
    EXPECT_EQ(original_models_wanted({}, true, false, false, false, false), 0) << "not asked";
}

TEST(original_meshes, the_original_presentation_takes_the_mode_and_draws_so_only_when_told) {
    auto drawing = games::present::make_original_presentation();
    // (Not taken: the original games' presentation as it always was.)
    EXPECT_FALSE(drawing->take_original_meshes(0));
    EXPECT_FALSE(drawing->draws_meshes());
    EXPECT_NE(dynamic_cast<render::indexed_renderer*>(drawing->make_renderer().get()), nullptr);
    ASSERT_TRUE(drawing->take_original_meshes(3));
    // Taken, not yet in use: a pixel a unit, no meshes, nothing over them.
    auto r = drawing->make_renderer();
    auto* planes = dynamic_cast<render::two_plane_renderer*>(r.get());
    ASSERT_NE(planes, nullptr);
    EXPECT_EQ(planes->pixels_per_unit(), 1);
    EXPECT_EQ(drawing->pixels_per_unit({320, 200}), 1);
    EXPECT_FALSE(drawing->draws_meshes());
    EXPECT_FALSE(drawing->cockpit_over_meshes());
    EXPECT_FALSE(drawing->wants_gpu());
    drawing->use_original_meshes(true);
    EXPECT_EQ(drawing->pixels_per_unit({320, 200}), 3);
    EXPECT_TRUE(drawing->draws_meshes());
    EXPECT_TRUE(drawing->cockpit_over_meshes());
    planes->begin_frame({320, 200});
    EXPECT_EQ(planes->pixels_per_unit(), 3) << "the renderer made before follows";
    drawing->use_original_meshes(false);
    EXPECT_EQ(drawing->pixels_per_unit({320, 200}), 1);
    EXPECT_FALSE(drawing->draws_meshes());
}

TEST(original_meshes, a_pack_games_presentation_does_not_take_the_mode) {
    auto drawing = games::present::make_truecolour_presentation(2, {});
    EXPECT_FALSE(drawing->take_original_meshes(4));
    EXPECT_FALSE(drawing->cockpit_over_meshes());
}

TEST(original_meshes, the_presentation_draws_meshes_at_its_pixels_a_unit_and_wants_no_gpu) {
    auto drawing = games::present::make_original_mesh_presentation(3);
    EXPECT_TRUE(drawing->draws_meshes());
    EXPECT_FALSE(drawing->wants_gpu());
    EXPECT_EQ(drawing->pixels_per_unit({320, 200}), 3);
    auto r = drawing->make_renderer();
    auto* planes = dynamic_cast<render::two_plane_renderer*>(r.get());
    ASSERT_NE(planes, nullptr);
    EXPECT_EQ(planes->pixels_per_unit(), 3);
    EXPECT_FALSE(planes->soft_text());
}

TEST(original_meshes, without_a_gpu_the_painter_draws_as_the_original_painter) {
    const scene s;
    for (const bool with_layer : {false, true}) {
        auto drawing = games::present::make_original_mesh_presentation(2);
        auto painter = drawing->make_painter(s.trig);
        auto original = games::present::make_original_presentation()->make_painter(s.trig);
        std::vector<std::uint8_t> ours(320 * 200, 0), theirs(320 * 200, 0);
        render::mesh_layer layer;
        layer.start(640, 400);
        games::present::paint_target target{ours.data(), 320};
        if (with_layer) {
            target.rgba = layer.pixels();
            target.width = 640, target.height = 400, target.per_unit = 2;
            target.layer = &layer;
        }
        auto model = games::present::object_of(s.catalog, 0);
        model.z = -400;
        model.orientation = s.identity;
        model.animation = s.animation;
        painter->begin(s.view(), target);
        painter->draw(model);
        painter->end();
        original->begin(s.view(), {theirs.data(), 320});
        original->draw(model);
        original->end();
        EXPECT_EQ(ours, theirs);
        EXPECT_TRUE(layer.passes().empty());
    }
}

TEST(original_meshes, a_pack_games_painter_draws_a_model_with_no_mesh_by_the_presentation_below) {
    const scene s;
    auto model = games::present::object_of(s.catalog, 0);
    model.z = -400;
    model.orientation = s.identity;
    model.animation = s.animation;
    std::vector<std::uint8_t> theirs(320 * 200, 0);
    auto original = games::present::make_original_presentation()->make_painter(s.trig);
    original->begin(s.view(), {theirs.data(), 320});
    original->draw(model);
    original->end();
    ASSERT_NE(theirs, std::vector<std::uint8_t>(320 * 200, 0));
    for (const bool below : {true, false}) {
        auto drawing = games::present::make_truecolour_presentation(
            2, {}, nullptr,
            below ? std::shared_ptr<games::present::presentation>(
                        games::present::make_original_presentation())
                  : nullptr);
        auto painter = drawing->make_painter(s.trig);
        std::vector<std::uint8_t> ours(320 * 200, 0);
        std::vector<std::uint8_t> rgba(640 * 400 * 4, 0);
        games::present::paint_target target{ours.data(), 320, rgba.data(), 640, 400, 2};
        painter->begin(s.view(), target);
        painter->draw(model);
        painter->end();
        EXPECT_EQ(ours, below ? theirs : std::vector<std::uint8_t>(320 * 200, 0)) << below;
        EXPECT_EQ(rgba, std::vector<std::uint8_t>(640 * 400 * 4, 0));
    }
}

TEST(original_meshes, a_layer_of_indices_is_laid_on_in_its_palette) {
    render::mesh_layer layer;
    layer.start(4, 2);
    render::mesh_layer::pass indices;
    indices.indices = true;
    indices.paint = [](const render::mesh_layer::pass&, std::uint8_t* rgba, int, int,
                       std::vector<float>&) {
        rgba[0] = 7, rgba[3] = 255;             // pixel 0: index 7
        rgba[4 * 5] = 0, rgba[4 * 5 + 3] = 255; // pixel 5: index 0
    };
    render::mesh_layer::pass colours;
    colours.paint = [](const render::mesh_layer::pass&, std::uint8_t* rgba, int, int,
                       std::vector<float>&) {
        rgba[4 * 2] = 9, rgba[4 * 2 + 1] = 8, rgba[4 * 2 + 2] = 7, rgba[4 * 2 + 3] = 255;
    };
    layer.add(indices);
    layer.add(colours);
    content::palette pal;
    pal.colors[7] = {70, 71, 72};
    pal.colors[0] = {1, 2, 3};
    layer.set_palette(pal);
    content::image copy;
    layer.paint_into(copy);
    const auto& picture = layer.picture();
    for (const content::image* p : {static_cast<const content::image*>(&copy), &picture}) {
        const auto& px = p->pixels;
        EXPECT_EQ((std::array<int, 4>{px[0], px[1], px[2], px[3]}),
                  (std::array<int, 4>{70, 71, 72, 255}));
        EXPECT_EQ((std::array<int, 4>{px[20], px[21], px[22], px[23]}),
                  (std::array<int, 4>{1, 2, 3, 255}));
        EXPECT_EQ((std::array<int, 4>{px[8], px[9], px[10], px[11]}),
                  (std::array<int, 4>{9, 8, 7, 255}));
        EXPECT_EQ(px[4 + 3], 0) << "a pixel no pass drew stays clear";
    }
}

TEST(original_meshes, a_renderer_gives_the_layer_the_palette_it_is_put_in_under) {
    for (const bool kept : {false, true}) {
        render::two_plane_renderer r(2, {8, 4});
        r.set_layers_kept(kept);
        r.begin_frame({8, 4});
        const content::rgb colour{10, 20, 30};
        r.set_palette(5, std::span<const content::rgb>(&colour, 1));
        render::mesh_layer layer;
        layer.start(16, 8);
        r.place_layer({}, 0, 0, 8, 4, layer);
        // (Kept, the renderer holds the layer; the one given back is the one it held before.)
        const auto& held = kept ? *r.describe_frame().meshes : layer;
        EXPECT_EQ(held.palette().colors[5].r, 10) << "kept " << kept;
        EXPECT_EQ(held.palette().colors[5].b, 30) << "kept " << kept;
    }
}

} // namespace
