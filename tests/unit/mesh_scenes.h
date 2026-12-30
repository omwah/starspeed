#pragma once
/// Meshes and views the painters' tests draw: a cube, a square facing the camera, a straight-ahead
/// view through the identity camera, and a picture to paint on.

#include "games/common/flight/projection.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/space3d/trig.h"
#include "games/wide/present/mesh_painter.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <utility>
#include <vector>

namespace starspeed::test {

/// A ball's picture of `side` pixels, one ground to a face in the order the faces come: ground f's
/// tone t is the colour (40 f, 30 t, 200).
inline content::image face_picture(int side) {
    content::image picture;
    picture.width = side;
    picture.height = 6 * side;
    picture.format = content::pixel_format::indexed8;
    picture.pal = content::palette{};
    for (std::size_t i = 0; i < 48; ++i)
        picture.pal->colors[i] = {static_cast<std::uint8_t>(40 * (i / 8)),
                                  static_cast<std::uint8_t>(30 * (i % 8)), 200};
    for (std::size_t face = 0; face < 6; ++face)
        picture.pixels.insert(picture.pixels.end(), static_cast<std::size_t>(side * side),
                              static_cast<std::uint8_t>(face * 8 + 7));
    return picture;
}

/// The same in full colour: face f is of the colour (40 f, 210, 200), which is `face_picture`'s
/// brightest tone.
inline content::image full_face_picture(int side) {
    const auto tones = face_picture(side);
    content::image picture;
    picture.width = tones.width, picture.height = tones.height;
    picture.format = content::pixel_format::rgba8;
    for (const auto entry : tones.pixels) {
        const auto& c = tones.pal->colors[entry];
        picture.pixels.insert(picture.pixels.end(), {c.r, c.g, c.b, 255});
    }
    return picture;
}

/// The angle tables worked out in code (meshes need none; original models do).
inline const games::space3d::trig& computed_trig() {
    static const auto tables = games::space3d::computed_trig_tables();
    static const games::space3d::trig t(tables.tables, tables.octants);
    return t;
}

/// The identity in Q15.
inline games::space3d::mat3 identity_q15() {
    games::space3d::mat3 m{};
    for (std::size_t i = 0; i < 3; ++i)
        m[i][i] = 32767;
    return m;
}

/// A view through the identity camera (x right, y up, looking along -z) at the original's zoom,
/// on a window `w` x `h` units with its centre in the middle.
inline games::present::view3d straight_view(int w, int h) {
    games::present::view3d v;
    v.camera = identity_q15();
    v.zoom = 0x80;
    v.window = {0, 0, w - 1, h - 1, w / 2, h / 2};
    v.shaded = false;
    return v;
}

/// A part of one colour, from its corners and triangles.
inline games::present::mesh_model::part solid(std::vector<std::array<float, 3>> corners,
                                              std::vector<std::uint32_t> triangles,
                                              std::array<float, 4> colour) {
    games::present::mesh_model::part p;
    for (const auto& c : corners) {
        render::gpu_vertex v;
        v.x = c[0], v.y = c[1], v.z = c[2];
        p.points.push_back(v);
    }
    p.indices = std::move(triangles);
    p.colour = colour;
    return p;
}

/// A square of side 2 * `half` in the x-y plane about the origin, facing +z, of one colour.
inline games::present::mesh_model square(float half, std::array<float, 4> colour) {
    games::present::mesh_model m;
    m.parts.push_back(
        solid({{-half, -half, 0}, {half, -half, 0}, {half, half, 0}, {-half, half, 0}},
              {0, 1, 2, 0, 2, 3}, colour));
    m.parts[0].points[0].u = 0, m.parts[0].points[0].v = 1;
    m.parts[0].points[1].u = 1, m.parts[0].points[1].v = 1;
    m.parts[0].points[2].u = 1, m.parts[0].points[2].v = 0;
    m.parts[0].points[3].u = 0, m.parts[0].points[3].v = 0;
    return m;
}

/// A cube of side 2 * `half` about the origin, of one colour.
inline games::present::mesh_model cube(float half, std::array<float, 4> colour) {
    games::present::mesh_model m;
    std::vector<std::array<float, 3>> corners;
    for (int i = 0; i < 8; ++i)
        corners.push_back({i & 1 ? half : -half, i & 2 ? half : -half, i & 4 ? half : -half});
    m.parts.push_back(solid(corners, {0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1,
                                      2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3},
                            colour));
    return m;
}

/// An RGBA picture to paint meshes on, clear, with the target that points at it.
struct rgba_canvas {
    int width, height, per_unit;
    std::vector<std::uint8_t> rgba;
    std::vector<std::uint8_t> indexed;

    rgba_canvas(int units_w, int units_h, int k)
        : width(units_w * k), height(units_h * k), per_unit(k),
          rgba(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, 0),
          indexed(static_cast<std::size_t>(units_w) * static_cast<std::size_t>(units_h), 0) {}

    games::present::paint_target target() {
        games::present::paint_target t;
        t.pixels = indexed.data();
        t.pitch = width / per_unit;
        t.rgba = rgba.data();
        t.width = width;
        t.height = height;
        t.per_unit = per_unit;
        return t;
    }
    /// The pixel's red, green, blue and alpha.
    std::array<std::uint8_t, 4> at(int x, int y) const {
        const auto* p = &rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                               static_cast<std::size_t>(x)) *
                              4];
        return {p[0], p[1], p[2], p[3]};
    }
    /// Whether anything was drawn at the pixel.
    bool drawn(int x, int y) const { return at(x, y)[3] != 0; }
};

/// A thing at (dx, dy, dz) from the camera in the game's axes (dy ahead, dz up), as the fights
/// hand it to a painter.
inline games::present::draw_object object_at(std::int16_t dx, std::int16_t dy, std::int16_t dz,
                                             const games::space3d::mat3& orientation) {
    games::present::draw_object o;
    o.model = {"meshes", 0};
    o.x = dx;
    o.y = dz;
    o.z = static_cast<std::int16_t>(-dy);
    o.orientation = orientation;
    return o;
}

/// Draws a small cube with `painter` at many places and turns, each time checking that the
/// target's bracket (17 x 11 units about where the game's whole-number projection puts the
/// thing) encloses every pixel drawn, and that something was drawn. The cube is as large as a
/// thing far off that the bracket still fits: a fiftieth of its distance across.
inline void expect_bracket_encloses_mesh(games::present::model_painter& painter,
                                         const games::present::mesh_model*& shown) {
    const auto view = straight_view(320, 200);
    int cases = 0;
    // (A painter may keep what it has seen of a model: each lives as long as the painter.)
    std::vector<games::present::mesh_model> boxes;
    for (const int dy : {300, 700, 1500, 4000})
        boxes.push_back(cube(static_cast<float>(dy) / 100, {1, 0.5f, 0.25f, 1}));
    for (std::size_t far = 0; far < boxes.size(); ++far)
        for (const std::int16_t dx : {-260, -35, 0, 150})
            for (const std::int16_t dz : {-170, 0, 90})
                for (const std::uint16_t turn : {0, 0x1234, 0x9000}) {
                    const std::int16_t dy = std::array<std::int16_t, 4>{300, 700, 1500, 4000}[far];
                    shown = &boxes[far];
                    rgba_canvas canvas(320, 200, 1);
                    const auto o = games::space3d::object_orientation(
                        computed_trig(), turn, static_cast<std::uint16_t>(turn * 3),
                        static_cast<std::uint16_t>(turn / 2));
                    painter.begin(view, canvas.target());
                    painter.draw(object_at(dx, dy, dz, o));
                    painter.end();
                    const auto at =
                        games::flight::project_point(games::flight::identity(), dx, dy, dz,
                                                     view.window.centre_x, view.window.centre_y);
                    ASSERT_TRUE(at.in_front);
                    const int left = at.x - 8, top = at.y - 5, right = left + 16, bottom = top + 10;
                    int drawn = 0;
                    for (int y = 0; y < canvas.height; ++y)
                        for (int x = 0; x < canvas.width; ++x)
                            if (canvas.drawn(x, y)) {
                                ++drawn;
                                EXPECT_TRUE(x >= left && x <= right && y >= top && y <= bottom)
                                    << "drawn at " << x << "," << y << ", outside the bracket "
                                    << left << "," << top << " to " << right << "," << bottom
                                    << " (thing at " << dx << "," << dy << "," << dz << ")";
                            }
                    // (Unless the bracket is off the picture, the thing is seen in it.)
                    if (left >= 0 && right < 320 && top >= 0 && bottom < 200) {
                        EXPECT_GT(drawn, 0)
                            << "nothing drawn of the thing at " << dx << "," << dy << "," << dz;
                    }
                    ++cases;
                }
    EXPECT_EQ(cases, 144);
}

} // namespace starspeed::test
