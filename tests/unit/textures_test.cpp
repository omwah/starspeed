// Patterns and markings on models: the smaller copies made of a picture, the files that say who
// wears what, the laying of them on a model's faces, and the software painter's drawing of them.
#include "games/wide/present/surface_looks.h"
#include "games/wide/supply/lighting_json.h"
#include "games/wide/supply/textures_json.h"
#include "render/pattern.h"
#include "unit/mesh_scenes.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <gtest/gtest.h>
#include <limits>
#include <memory>
#include <set>
#include <string>

using namespace starspeed;
using namespace starspeed::games;
using render::pattern;
using test::rgba_canvas;

namespace {

/// An RGBA picture, its pixels as `at` has them.
content::image picture(int w, int h,
                       const std::function<std::array<std::uint8_t, 4>(int, int)>& at) {
    content::image out;
    out.width = w, out.height = h;
    out.format = content::pixel_format::rgba8;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (const auto byte : at(x, y))
                out.pixels.push_back(byte);
    return out;
}
std::array<std::uint8_t, 4> grey(int v) {
    const auto b = static_cast<std::uint8_t>(v);
    return {b, b, b, 255};
}
/// Squares of `side` pixels, `low` and `high` by turns.
std::shared_ptr<const pattern> chequer(int low, int high, int side = 8, int faces = 1) {
    auto made = render::make_pattern(
        picture(64, 64 * faces,
                [&](int x, int y) { return grey((x / side + y / side) % 2 ? high : low); }),
        pattern::kind::detail);
    EXPECT_TRUE(made) << made.error().message;
    return std::make_shared<const pattern>(std::move(*made));
}
/// A marking all of one colour, clear in its right half.
std::shared_ptr<const pattern> half_mark(std::array<std::uint8_t, 3> c) {
    auto made = render::make_pattern(picture(32, 32,
                                             [&](int x, int) {
                                                 return std::array<std::uint8_t, 4>{
                                                     c[0], c[1], c[2],
                                                     static_cast<std::uint8_t>(x < 16 ? 255 : 0)};
                                             }),
                                     pattern::kind::mark);
    EXPECT_TRUE(made) << made.error().message;
    return std::make_shared<const pattern>(std::move(*made));
}

/// A cube as a model's file gives one, each face with points and a normal of its own.
present::mesh_model faced_cube(float half) {
    auto m = test::cube(half, {0.5f, 0.5f, 0.5f, 1});
    auto& part = m.parts[0];
    part.material = "hull";
    std::vector<render::gpu_vertex> points;
    std::vector<std::uint32_t> indices;
    for (std::size_t t = 0; t < part.indices.size(); t += 3) {
        std::array<std::array<float, 3>, 3> p{};
        for (std::size_t n = 0; n < 3; ++n) {
            const auto& v = part.points[part.indices[t + n]];
            p[n] = {v.x, v.y, v.z};
        }
        // (The face's axis is the one all its corners agree on.)
        std::array<float, 3> normal{};
        for (std::size_t k = 0; k < 3; ++k)
            if (p[0][k] == p[1][k] && p[1][k] == p[2][k])
                normal[k] = p[0][k] > 0 ? 1.0f : -1.0f;
        for (std::size_t n = 0; n < 3; ++n) {
            render::gpu_vertex v;
            v.x = p[n][0], v.y = p[n][1], v.z = p[n][2];
            v.nx = normal[0], v.ny = normal[1], v.nz = normal[2];
            indices.push_back(static_cast<std::uint32_t>(points.size()));
            points.push_back(v);
        }
    }
    part.points = std::move(points);
    part.indices = std::move(indices);
    return m;
}

present::texture_source one(std::shared_ptr<const pattern> p, float size = 1) {
    return [p, size](const std::string&) { return present::found_texture{p, size}; };
}
present::model_dress all_of(const std::string& texture, std::optional<int> strength = {}) {
    present::model_dress d;
    supply::texture_look look;
    look.texture = texture;
    look.strength = strength;
    d.parts.emplace(supply::all_parts, look);
    return d;
}

/// `model` before the software painter, a little turned, at `away` units.
rgba_canvas drawn(const present::mesh_model& model, int away = 300,
                  present::surface_detail shown = present::surface_detail::on, bool shaded = true,
                  double turn = 0.5) {
    auto view = test::straight_view(320, 200);
    view.shaded = shaded;
    view.light = {300, 400, 1000};
    const present::mesh_model* at = &model;
    auto painter = present::make_software_painter(
        [&at](const present::model_ref&) { return at; },
        std::make_shared<const present::surface_detail>(shown));
    rgba_canvas canvas(320, 200, 2);
    auto object = test::object_at(0, static_cast<std::int16_t>(away), 0, test::identity_q15());
    object.real_orientation = space3d::real_mat3{
        {{std::cos(turn), 0, std::sin(turn)}, {0, 1, 0}, {-std::sin(turn), 0, std::cos(turn)}}};
    painter->begin(view, canvas.target());
    painter->draw(object);
    painter->end();
    return canvas;
}
int pixels_apart(const rgba_canvas& a, const rgba_canvas& b) {
    int n = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4)
        n += !std::equal(a.rgba.begin() + static_cast<std::ptrdiff_t>(i),
                         a.rgba.begin() + static_cast<std::ptrdiff_t>(i + 4),
                         b.rgba.begin() + static_cast<std::ptrdiff_t>(i));
    return n;
}

std::string looks_failure(const std::string& text) {
    const auto read = supply::read_model_looks_json(text, "content/model_looks.json");
    return read ? std::string() : read.error().message;
}
std::string list_failure(const std::string& text) {
    const auto read = supply::read_textures_json(text, "textures/textures.json");
    return read ? std::string() : read.error().message;
}
bool says(const std::string& text, const std::string& what) {
    return text.find(what) != std::string::npos;
}

} // namespace

TEST(textures, a_detail_pattern_is_balanced_and_its_smallest_copy_changes_nothing) {
    const auto made = render::make_pattern(
        picture(64, 32, [](int x, int y) { return grey((x * 7 + y * 13) % 90 + 100); }),
        pattern::kind::detail);
    ASSERT_TRUE(made) << made.error().message;
    ASSERT_EQ(made->levels.size(), 7u) << "64, 32, 16, 8, 4, 2 and 1 wide";
    for (const auto& level : made->levels) {
        double sum = 0;
        for (const auto v : level.pixels)
            sum += v;
        EXPECT_NEAR(sum / static_cast<double>(level.pixels.size()), 128, 0.6) << level.width;
    }
    EXPECT_EQ(made->levels.back().pixels, (std::vector<std::uint8_t>{128}));
    EXPECT_EQ(render::sample(*made, 0.3f, 0.7f, 6)[0], 0.0f);
    EXPECT_EQ(render::sample(*made, 0.3f, 0.7f, 99)[0], 0.0f);
}

TEST(textures, a_picture_of_other_sides_is_refused_and_six_squares_are_round) {
    const auto refusal = [](int w, int h, pattern::kind what = pattern::kind::detail) {
        const auto made =
            render::make_pattern(picture(w, h, [](int, int) { return grey(128); }), what);
        return made ? std::string() : made.error().message;
    };
    EXPECT_EQ(refusal(16, 1024), "");
    for (const auto& [w, h] : {std::pair{8, 8}, {48, 64}, {2048, 16}, {64, 0}})
        EXPECT_TRUE(says(refusal(w, h), "Each side must be 16, 32, 64")) << w << " x " << h;
    EXPECT_TRUE(says(refusal(64, 384, pattern::kind::mark), "64 x 384"));
    const auto round = render::make_pattern(
        picture(16, 96, [](int, int y) { return grey(y < 16 ? 228 : 108); }),
        pattern::kind::detail);
    ASSERT_TRUE(round) << round.error().message;
    EXPECT_TRUE(round->round);
    // (The first square is the right's; a way of any length finds it.)
    EXPECT_GT(render::sample_round(*round, 5, 1, -2, 0)[0], 0.7f);
    EXPECT_LT(render::sample_round(*round, -5, 1, -2, 0)[0], -0.1f);
    EXPECT_LT(render::sample_round(*round, 0, 0.1f, 0, 0)[0], -0.1f);
}

TEST(textures, a_surface_without_a_pattern_has_the_colour_it_had) {
    render::surface flat;
    flat.colour = {0.31f, 0.62f, 0.87f, 1};
    render::surface run = flat;
    run.run = {{10, 12, 30}, {60, 40, 30}, {120, 90, 70}, {200, 180, 160}};
    for (const auto* of : {&flat, &run})
        for (const bool lit : {false, true})
            for (double towards = -1; towards <= 1; towards += 0.05)
                EXPECT_EQ(render::patterned_colour(*of, lit, towards, 0, {}),
                          render::face_colour(*of, lit, towards))
                    << of->run.size() << " " << lit << " " << towards;
}

TEST(textures, a_pattern_keeps_a_run_to_its_colours_and_leaves_its_night_alone) {
    render::surface of;
    of.run = {{10, 10, 30}, {60, 40, 30}, {120, 90, 70}, {200, 180, 160}};
    const auto night = render::face_colour(of, true, -0.5);
    EXPECT_EQ(render::patterned_colour(of, true, -0.5, 0.9f, {}), night);
    EXPECT_EQ(render::patterned_colour(of, true, 0.99, 0.9f, {}),
              (std::array<std::uint8_t, 3>{200, 180, 160}))
        << "no brighter than the last";
    EXPECT_EQ(render::patterned_colour(of, true, 0.5, 0.5f, {}),
              (std::array<std::uint8_t, 3>{160, 135, 115}))
        << "half way to the next";
    of.run = {{0, 0, 0}, {40, 40, 40}, {80, 80, 80}, {120, 120, 120}, {160, 160, 160}};
    EXPECT_EQ(render::patterned_colour(of, true, 0.5, 1.5f, {}),
              (std::array<std::uint8_t, 3>{160, 160, 160}))
        << "past the next, to the last";
    EXPECT_EQ(render::patterned_colour(of, true, 0.99, -2.5f, {}),
              (std::array<std::uint8_t, 3>{60, 60, 60}))
        << "two and a half back";
    // A night colour that is brighter (a lamp lit at night) is not shown by day.
    of.run[0] = {250, 250, 100};
    EXPECT_EQ(render::lowest_on_run(of), 1.0f);
    EXPECT_EQ(render::patterned_colour(of, true, 0.05, -0.9f, {}),
              (std::array<std::uint8_t, 3>{40, 40, 40}));
}

TEST(textures, the_list_is_read_and_what_is_wrong_is_refused) {
    const auto read = supply::read_textures_json(
        R"({"textures": {"plate": {"kind": "detail", "title": "Plate", "size": 16,
            "tags": ["metal"]}, "seven": {"kind": "mark"}}})",
        "textures/textures.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->at("plate").size, 16);
    EXPECT_EQ(read->at("seven").kind, pattern::kind::mark);
    EXPECT_TRUE(says(list_failure("{}"), "one key, 'textures'"));
    EXPECT_TRUE(says(list_failure(R"({"textures": {"Plate": {"kind": "detail"}}})"),
                     "1 to 64 small letters"));
    EXPECT_TRUE(says(list_failure(R"({"textures": {"p": {}}})"), "must give 'kind'"));
    EXPECT_TRUE(says(list_failure(R"({"textures": {"p": {"kind": "bump"}}})"), "\"detail\""));
    EXPECT_TRUE(says(list_failure(R"({"textures": {"p": {"kind": "mark", "size": 0}}})"),
                     "from 0.0001"));
    EXPECT_TRUE(says(list_failure(R"({"textures": {"p": {"kind": "mark", "scale": 2}}})"),
                     "'scale' is not known"));
    std::string many = R"({"textures": {)";
    for (int n = 0; n < 129; ++n)
        many += (n ? ", \"p" : "\"p") + std::to_string(n) + R"(": {"kind": "detail"})";
    EXPECT_TRUE(says(list_failure(many + "}}"), "128 at most"));
}

TEST(textures, what_models_wear_is_read_and_what_is_wrong_is_refused) {
    const auto read = supply::read_model_looks_json(
        R"({"parts": {"tug": {"all": {"texture": "plate"}, "glass": {"shine": 70, "texture": null},
                              "tank": {"shine": 40}},
                      "tow": {"tank": {"shine": 5}}},
            "marks": {"tug": [{"texture": "seven", "at": [6, 4, 2], "facing": "left",
                               "size": [6, 3], "turn": 90, "parts": ["tank"]}]},
            "areas": {"tug": [{"part": "tank", "min": [0, 0, 0], "max": [1, 2, 3],
                               "texture": "plate", "strength": 30}]},
            "same_as": {"tow": "tug"}})",
        "content/model_looks.json");
    ASSERT_TRUE(read) << read.error().message;
    const auto& tug = read->parts.at("tug");
    EXPECT_EQ(tug.at("all").texture->texture, "plate");
    ASSERT_TRUE(tug.at("glass").texture) << "bare, which is said";
    EXPECT_EQ(tug.at("glass").texture->texture, "");
    EXPECT_EQ(tug.at("glass").shine, 70);
    EXPECT_FALSE(tug.at("tank").texture);
    EXPECT_EQ(read->marks.at("tug")[0].facing, (std::array<float, 3>{-1, 0, 0}));
    EXPECT_EQ(read->areas.at("tug")[0].look.strength, 30);
    // The other wears the same and keeps its own shine.
    const auto& tow = read->parts.at("tow");
    EXPECT_EQ(tow.at("all").texture->texture, "plate");
    EXPECT_EQ(tow.at("tank").shine, 5);
    EXPECT_EQ(tow.at("glass").shine, 0);
    EXPECT_EQ(read->marks.at("tow"), read->marks.at("tug"));

    const auto part = [](const std::string& look) {
        return looks_failure(R"({"parts": {"tug": {"tank": )" + look + "}}}");
    };
    EXPECT_EQ(part(R"({"texture": "plate", "size": 4, "turn": 45, "shift": [0.5, 0],
                       "lay": "file"})"),
              "");
    EXPECT_TRUE(says(part("{}"), "'shine', 'texture' or both"));
    EXPECT_TRUE(says(part(R"({"shine": 4, "size": 4})"), "Give 'texture' too"));
    EXPECT_TRUE(says(part(R"({"texture": null, "strength": 4})"), "Give 'texture' too"));
    EXPECT_TRUE(
        says(part(R"({"texture": "plate", "strength": 401})"), "from 0 (not at all) to 400"));
    EXPECT_TRUE(says(part(R"({"texture": "plate", "lay": "box"})"), "\"faces\""));
    EXPECT_TRUE(says(looks_failure(R"({"parts": {"tug": {"all": {"shine": 4}}}})"),
                     "'all' stands for every part"));
    const auto mark = [](const std::string& more) {
        return looks_failure(R"({"marks": {"tug": [{"texture": "seven", "at": [1, 2, 3])" + more +
                             "}]}}");
    };
    EXPECT_EQ(mark(R"(, "facing": [1, 0, 0.5], "size": [1, 1])"), "");
    EXPECT_TRUE(says(mark(""), "must give 'texture', 'at', 'facing' and 'size'"));
    EXPECT_TRUE(says(mark(R"(, "facing": "sideways", "size": [1, 1])"), "\"astern\""));
    EXPECT_TRUE(says(mark(R"(, "facing": [0, 0, 0], "size": [1, 1])"), "not all zero"));
    EXPECT_TRUE(says(looks_failure(R"({"areas": {"tug": [{"part": "tank", "min": [0, 5, 0],
                                       "max": [1, 2, 3], "texture": null}]}})"),
                     "no greater than"));
    EXPECT_TRUE(says(looks_failure(R"({"same_as": {"tow": "tug"}})"), "has no textures"));
    EXPECT_TRUE(says(looks_failure(R"({"wear": {}})"), "'wear' is not known"));
}

TEST(textures, a_pattern_is_laid_along_the_hull_and_goes_on_from_face_to_face) {
    auto model = faced_cube(4);
    const auto p = chequer(100, 156);
    present::dress_model(model, all_of("p"), 1, one(p, 2));
    ASSERT_EQ(model.parts.size(), 1u);
    const auto& part = model.parts[0];
    EXPECT_EQ(part.pattern, 0);
    EXPECT_FLOAT_EQ(part.strength, 0.15f);
    for (std::size_t t = 0; t < part.indices.size(); t += 3) {
        const auto* v = &part.points[part.indices[t]];
        if (std::abs(v->nz) > 0.5f)
            continue;
        for (std::size_t n = 0; n < 3; ++n) {
            const auto& c = part.points[part.indices[t + n]];
            EXPECT_FLOAT_EQ(c.s, -c.z / 2) << "along the length, two units a repeat";
        }
    }
    // The same in a model listed at twice the scale: the size is in the file's units.
    auto twice = faced_cube(8);
    present::dress_model(twice, all_of("p"), 2, one(p, 2));
    ASSERT_EQ(twice.parts[0].points.size(), part.points.size());
    for (std::size_t i = 0; i < part.points.size(); ++i) {
        EXPECT_FLOAT_EQ(twice.parts[0].points[i].s, part.points[i].s);
        EXPECT_FLOAT_EQ(twice.parts[0].points[i].t, part.points[i].t);
    }
}

TEST(textures, lamps_and_bare_parts_wear_nothing_and_no_point_is_moved) {
    auto model = faced_cube(4);
    model.parts.push_back(model.parts[0]);
    model.parts.push_back(model.parts[0]);
    model.parts[1].lamp = true, model.parts[1].material = "lamp";
    model.parts[2].material = "glass";
    const auto before = model;
    auto dress = all_of("p");
    dress.parts.emplace("glass", supply::texture_look{});
    present::dress_model(model, dress, 1, one(chequer(100, 156)));
    ASSERT_EQ(model.parts.size(), 3u);
    EXPECT_GE(model.parts[0].pattern, 0);
    EXPECT_LT(model.parts[1].pattern, 0);
    EXPECT_LT(model.parts[2].pattern, 0);
    for (std::size_t p = 0; p < 3; ++p) {
        ASSERT_EQ(model.parts[p].indices.size(), before.parts[p].indices.size());
        for (std::size_t i = 0; i < before.parts[p].indices.size(); ++i) {
            const auto& a = model.parts[p].points[model.parts[p].indices[i]];
            const auto& b = before.parts[p].points[before.parts[p].indices[i]];
            EXPECT_EQ(std::tie(a.x, a.y, a.z), std::tie(b.x, b.y, b.z));
        }
    }
    // A texture that cannot be had leaves the model as it was.
    auto plain = before;
    present::dress_model(plain, all_of("p"), 1, [](const std::string&) {
        return present::found_texture{};
    });
    EXPECT_EQ(pixels_apart(drawn(plain), drawn(before)), 0);
}

TEST(textures, a_marking_falls_on_the_side_it_looks_from_and_is_upright) {
    auto model = faced_cube(4);
    present::model_dress dress;
    dress.marks.push_back({"m", {4, 1, 0}, {1, 0, 0}, {2, 2}, 0, {}});
    dress.marks.push_back({"m", {40, 1, 0}, {1, 0, 0}, {2, 2}, 0, {}});
    const auto done = present::dress_model(model, dress, 1, one(half_mark({255, 0, 0})));
    ASSERT_EQ(done.marked.size(), 2u);
    EXPECT_GT(done.marked[0], 0u);
    EXPECT_EQ(done.marked[1], 0u) << "far off the model";
    bool found = false;
    for (const auto& part : model.parts) {
        if (part.mark < 0)
            continue;
        for (const auto& v : part.points) {
            found = true;
            EXPECT_FLOAT_EQ(v.nx, 1);
            // (Looked at from the right, ahead is to the right; -z is ahead.)
            EXPECT_FLOAT_EQ(v.u, (-v.z - 1) / 2 + 0.5f);
            EXPECT_FLOAT_EQ(v.v, -v.y / 2 + 0.5f);
        }
    }
    EXPECT_TRUE(found);
}

TEST(textures, two_markings_on_one_face_are_both_drawn_and_leave_no_gap) {
    const auto plain = faced_cube(40);
    auto model = plain;
    present::model_dress dress;
    // (The side seen: astern, towards the eye.)
    for (const float x : {-20.0f, 20.0f})
        dress.marks.push_back({"m", {x, -40, 0}, {0, -1, 0}, {16, 16}, 0, {}});
    const auto done = present::dress_model(model, dress, 1, one(half_mark({255, 0, 0})));
    EXPECT_GT(done.marked[0], 0u);
    EXPECT_GT(done.marked[1], 0u);
    const auto a = drawn(plain, 200, present::surface_detail::on, false, 0);
    const auto b = drawn(model, 200, present::surface_detail::on, false, 0);
    int left = 0, right = 0;
    for (int y = 0; y < a.height; ++y)
        for (int x = 0; x < a.width; ++x) {
            ASSERT_EQ(a.drawn(x, y), b.drawn(x, y)) << x << "," << y;
            const auto c = b.at(x, y);
            (x < a.width / 2 ? left : right) += c[0] > 200 && c[1] < 60;
        }
    EXPECT_GT(left, 100);
    EXPECT_NEAR(left, right, left / 10);
}

TEST(textures, a_marking_and_an_area_leave_the_faces_in_the_files_order) {
    // A plate: a side to the eye, and the other in the same place.
    auto plate = test::square(40, {0.5f, 0.5f, 0.5f, 1});
    auto& part = plate.parts[0];
    part.material = "hull";
    for (auto& p : part.points)
        p.nz = 1;
    const auto points = part.points.size(), indices = part.indices.size();
    for (std::size_t n = 0; n < points; ++n) {
        auto p = part.points[n];
        p.nz = -1;
        part.points.push_back(p);
    }
    for (std::size_t n = 0; n < indices; n += 3)
        for (const std::size_t k : {0u, 2u, 1u})
            part.indices.push_back(part.indices[n + k] + static_cast<std::uint32_t>(points));
    const auto corners = [](const present::mesh_model& m) {
        std::vector<std::array<float, 4>> out;
        for (const auto& of : m.parts)
            for (const auto i : of.indices)
                out.push_back({of.points[i].x, of.points[i].y, of.points[i].z, of.points[i].nz});
        return out;
    };
    auto model = plate;
    present::model_dress dress;
    dress.marks.push_back({"m", {0, 0, 0}, {0, -1, 0}, {40, 40}, 0, {}});
    present::dress_model(model, dress, 1, one(half_mark({255, 0, 0})));
    ASSERT_EQ(model.parts.size(), 2u);
    EXPECT_GE(model.parts[0].mark, 0);
    EXPECT_EQ(corners(model), corners(plate));
    using present::surface_detail;
    EXPECT_EQ(drawn(model, 200, surface_detail::off).rgba,
              drawn(plate, 200, surface_detail::off).rgba);
    EXPECT_GT(pixels_apart(drawn(model, 200), drawn(plate, 200)), 500) << "the marking is seen";
    // And a cube with a marking on its last faces, and an area of its first.
    const auto cube = faced_cube(40);
    model = cube;
    dress.marks[0].at = {0, -40, 0};
    supply::model_area area;
    area.part = "hull", area.min = {-50, -50, -50}, area.max = {50, 0, 50};
    dress.areas.push_back(area);
    present::dress_model(model, dress, 1, one(half_mark({255, 0, 0})));
    EXPECT_GT(model.parts.size(), 1u);
    EXPECT_EQ(corners(model), corners(cube));
}

TEST(textures, a_pattern_laid_as_the_file_has_it_keeps_the_files_places_under_a_marking) {
    auto model = faced_cube(40);
    for (auto& p : model.parts[0].points)
        p.u = p.x / 10 + 3, p.v = p.y / 10 - 7;
    auto dress = all_of("p");
    dress.parts.begin()->second.lay = supply::texture_look::way::file;
    for (const float x : {-20.0f, 20.0f}) // (two, so that faces are cut)
        dress.marks.push_back({"m", {x, -40, 0}, {0, -1, 0}, {16, 16}, 0, {}});
    present::dress_model(model, dress, 1, [](const std::string& name) {
        return present::found_texture{name == "m" ? half_mark({255, 0, 0}) : chequer(28, 228), 1};
    });
    int marked = 0;
    for (const auto& part : model.parts) {
        EXPECT_GE(part.pattern, 0);
        marked += part.mark >= 0;
        for (const auto& p : part.points) {
            EXPECT_NEAR(p.s, p.x / 10 + 3, 1e-4);
            EXPECT_NEAR(p.t, p.y / 10 - 7, 1e-4);
        }
    }
    EXPECT_GT(marked, 1);
}

TEST(textures, markings_over_each_other_cut_no_face_and_touching_ones_few) {
    const auto faces = [](const present::mesh_model& m) {
        std::size_t n = 0;
        for (const auto& part : m.parts)
            n += part.indices.size() / 3;
        return n;
    };
    const auto plain = faced_cube(40);
    auto model = plain;
    present::model_dress dress;
    for (const float x : {-4.0f, 0.0f, 4.0f})
        dress.marks.push_back({"m", {x, -40, 0}, {0, -1, 0}, {16, 16}, 0, {}});
    auto done = present::dress_model(model, dress, 1, one(half_mark({255, 0, 0})));
    EXPECT_EQ(faces(model), faces(plain));
    EXPECT_GT(done.shown[0], 0u);
    EXPECT_GT(done.marked[1], 0u);
    EXPECT_EQ(done.shown[1], 0u) << "hidden by the first";
    // (Edge to edge they are cut apart as far as is worth it.)
    model = plain;
    dress.marks.clear();
    for (const float x : {-8.0f, 8.0f})
        dress.marks.push_back({"m", {x, -40, 0}, {0, -1, 0}, {16, 16}, 0, {}});
    done = present::dress_model(model, dress, 1, one(half_mark({255, 0, 0})));
    EXPECT_GT(done.shown[0], 0u);
    EXPECT_GT(done.shown[1], 0u);
    EXPECT_LT(faces(model), 300u);
    // (However many there are, a bound is kept to.)
    model = plain;
    dress.marks.clear();
    for (int n = 0; n < 16; ++n)
        dress.marks.push_back(
            {"m",
             {static_cast<float>(n % 4) * 2 - 3, -40, static_cast<float>(n / 4) * 2 - 3},
             {0, -1, 0},
             {2, 2},
             0,
             {}});
    present::dress_model(model, dress, 1, one(half_mark({255, 0, 0})));
    EXPECT_LE(faces(model), faces(plain) + 1026);
}

TEST(textures, an_area_has_faces_of_a_part_look_otherwise) {
    auto model = faced_cube(4);
    auto dress = all_of("p");
    dress.areas.push_back({"hull", {3.9f, -5, -5}, {5, 5, 5}, {}});
    const auto done = present::dress_model(model, dress, 1, one(chequer(100, 156)));
    EXPECT_EQ(done.areas, (std::vector<std::size_t>{2})) << "the two triangles of the right side";
    ASSERT_EQ(model.parts.size(), 2u);
    for (const auto& part : model.parts)
        EXPECT_EQ(part.pattern < 0, part.indices.size() == 6);
}

TEST(textures, software_draws_a_pattern_only_where_it_is_asked_to_and_moves_no_edge) {
    const auto plain = faced_cube(40);
    auto model = plain;
    present::dress_model(model, all_of("p", 40), 1, one(chequer(60, 196), 20));
    using present::surface_detail;
    const auto without = drawn(plain);
    EXPECT_EQ(pixels_apart(drawn(model, 300, surface_detail::off), without), 0);
    EXPECT_EQ(pixels_apart(drawn(model, 300, surface_detail::automatic), without), 0)
        << "without a card nothing is asked of the processor unless the player does";
    const auto with = drawn(model);
    EXPECT_GT(pixels_apart(with, without), 1000);
    double a = 0, b = 0;
    int n = 0;
    for (int y = 0; y < with.height; ++y)
        for (int x = 0; x < with.width; ++x) {
            ASSERT_EQ(with.drawn(x, y), without.drawn(x, y));
            if (with.drawn(x, y))
                a += with.at(x, y)[0], b += without.at(x, y)[0], ++n;
        }
    EXPECT_NEAR(a / n, b / n, b / n * 0.03) << "no lighter or darker on the whole";
    EXPECT_EQ(with.rgba, drawn(model).rgba);
}

TEST(textures, a_model_far_off_shows_no_pattern) {
    const auto plain = faced_cube(40);
    auto model = plain;
    present::dress_model(model, all_of("p", 40), 1, one(chequer(60, 196), 20));
    int before = 1 << 30;
    for (const int away : {300, 1500, 4000}) {
        const int apart = pixels_apart(drawn(model, away), drawn(plain, away));
        EXPECT_LE(apart, before) << away;
        before = apart;
    }
    EXPECT_EQ(before, 0);
    EXPECT_EQ(present::pattern_share(40, false), 0);
    EXPECT_EQ(present::pattern_share(60, false), 1);
    EXPECT_EQ(present::pattern_share(40, true), 1);
}

TEST(textures, a_pattern_that_repeats_finely_settles_to_the_plain_colour) {
    // (A repeat of a fiftieth of the cube, its squares smaller than a pixel: no speckle.)
    const auto plain = faced_cube(40);
    auto model = plain;
    present::dress_model(model, all_of("p", 100), 1, one(chequer(28, 228), 0.4f));
    const auto a = drawn(model, 300), b = drawn(plain, 300);
    int most = 0;
    for (std::size_t i = 0; i < a.rgba.size(); ++i)
        most = std::max(most, std::abs(int{a.rgba[i]} - int{b.rgba[i]}));
    EXPECT_LE(most, 12);
}

TEST(textures, an_evenly_lit_run_has_no_steps_and_ends_where_the_steps_do) {
    render::surface of;
    of.run = {{10, 10, 30}, {60, 40, 30}, {120, 90, 70}, {160, 130, 110}, {200, 180, 160}};
    const auto stepped = [&](double t) { return render::face_colour(of, true, t)[0]; };
    std::set<int> colours, steps;
    of.smooth = false;
    for (int t = -10; t <= 1000; ++t)
        steps.insert(stepped(t / 1000.0));
    EXPECT_EQ(steps.size(), 5u);
    of.smooth = true;
    EXPECT_EQ(render::face_colour(of, true, -0.2), render::face_colour(of, true, -1));
    int last = 10;
    for (int t = -200; t <= 1000; ++t) {
        const auto c = render::face_colour(of, true, t / 1000.0);
        EXPECT_EQ(render::patterned_colour(of, true, t / 1000.0, 0, {}), c) << t;
        EXPECT_GE(c[0], last) << t;
        EXPECT_LE(c[0], last + 2) << t << ": no step";
        last = c[0];
        colours.insert(last);
    }
    EXPECT_EQ(*colours.begin(), 10);
    EXPECT_EQ(*colours.rbegin(), 200);
    EXPECT_GT(colours.size(), 180u);
    // The middle of a step's stretch has the step's colour.
    EXPECT_EQ(render::face_colour(of, true, 0.375)[0], 120);
}

TEST(textures, what_is_no_number_is_the_night_and_reads_nothing_past_the_run) {
    render::surface of;
    of.run = {{10, 10, 30}, {60, 40, 30}, {120, 90, 70}};
    const std::array<std::uint8_t, 3> night{10, 10, 30}, full{120, 90, 70};
    const double none = std::nan(""), most = std::numeric_limits<double>::infinity();
    for (const bool smooth : {true, false}) {
        of.smooth = smooth;
        EXPECT_EQ(render::face_colour(of, true, none), night);
        EXPECT_EQ(render::face_colour(of, true, most), full);
        EXPECT_EQ(render::face_colour(of, true, -most), night);
        EXPECT_EQ(render::patterned_colour(of, true, none, 0.5f, {}), night);
        EXPECT_EQ(render::patterned_colour(of, true, 1, std::nanf(""), {}), full);
    }
}

TEST(textures, an_even_face_with_no_pattern_has_the_colours_it_has_with_one_that_shows_nothing) {
    render::surface of;
    of.run = {{10, 10, 30}, {60, 40, 30}, {120, 90, 70}, {160, 130, 110}, {200, 180, 160}};
    of.smooth = true;
    // (Turned past the night at one corner and past the full light at another, at three depths.)
    std::array<present::laid_corner, 3> corners;
    corners[0].nearness = 1, corners[0].towards = -0.4;
    corners[1].nearness = 0.5, corners[1].towards = 1.1;
    corners[2].nearness = 0.7, corners[2].towards = 0.6;
    const auto nothing = chequer(128, 128);
    const auto painted = [&](const pattern* wears) {
        present::laid_paint paint;
        paint.of = &of, paint.pattern = wears, paint.lit = true;
        paint.towards = 0.5, paint.from_corners = true;
        rgba_canvas canvas(160, 100, 1);
        std::vector<float> depth(std::size_t{160} * 100, 0.0f);
        present::fill_laid_triangle({5, 5, 1}, {150, 20, 0.5f}, {60, 95, 0.7f}, corners, paint,
                                    canvas.target(), {0, 0, 160, 100}, depth);
        return canvas.rgba;
    };
    const auto quick = painted(nullptr), full = painted(nothing.get());
    std::set<int> reds;
    for (std::size_t i = 0; i < quick.size(); ++i) {
        ASSERT_NEAR(quick[i], full[i], 1) << i;
        if (i % 4 == 0)
            reds.insert(quick[i]);
    }
    EXPECT_GT(reds.size(), 100u);
}

TEST(textures, a_strength_past_100_goes_farther_on_a_run_and_no_farther_on_a_plain_colour) {
    auto ball = present::make_ball_model(test::face_picture(64), 60);
    ASSERT_TRUE(ball) << ball.error().message;
    const auto round = one(chequer(28, 228, 8, 6));
    auto once = *ball, thrice = *ball;
    present::dress_model(once, all_of("p", 100), 1, round);
    present::dress_model(thrice, all_of("p", 300), 1, round);
    EXPECT_FLOAT_EQ(once.parts[0].strength, 1);
    EXPECT_FLOAT_EQ(thrice.parts[0].strength, 3);
    auto plain = test::cube(45, {0.5f, 0.5f, 0.5f, 1});
    present::dress_model(plain, all_of("p", 300), 1, one(chequer(28, 228)));
    EXPECT_FLOAT_EQ(plain.parts[0].strength, 1);
}

TEST(textures, a_ball_wears_a_round_pattern_on_its_lit_side_alone) {
    auto ball = present::make_ball_model(test::face_picture(64), 60);
    ASSERT_TRUE(ball) << ball.error().message;
    auto model = *ball;
    present::dress_model(model, all_of("p", 100), 1, one(chequer(28, 228, 8, 6)));
    ASSERT_GE(model.parts[0].pattern, 0);
    const auto a = drawn(model), b = drawn(*ball);
    EXPECT_GT(pixels_apart(a, b), 1000);
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) {
        if (b.rgba[i + 1] == 0) { // (the night's tone)
            ASSERT_EQ(a.rgba[i + 1], 0);
        }
    }
    // A sun's fades towards its edge and not towards a night.
    auto look = all_of("p", 100);
    look.parts.begin()->second.lay = supply::texture_look::way::sun;
    auto sun = *ball;
    present::dress_model(sun, look, 1, one(chequer(28, 228, 8, 6)));
    EXPECT_GT(pixels_apart(drawn(sun), a), 1000);
    // One laid on faces is not a ball's.
    auto other = *ball;
    present::dress_model(other, all_of("p", 100), 1, one(chequer(28, 228)));
    EXPECT_LT(other.parts[0].pattern, 0);
}
