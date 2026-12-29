// The particles of a scene: worked out from where their emitters were, the same however a moment is
// reached; and drawn by the processor once over a finished layer, hidden by what is nearer.
#include "core/work_pool.h"
#include "games/wide/present/particles.h"
#include "games/wide/supply/lighting_json.h"
#include "render/particles.h"
#include "unit/mesh_scenes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using present::particle_sources;

namespace {

supply::particle_effects kinds() {
    const auto read = supply::read_particles_json(
        R"({"puffs": {"shape": "puff", "colours": [[200, 0, 0], [0, 200, 0]], "size": [4, 20],
                      "life": 1, "speed": [100, 200], "spread": 20, "rate": 50},
            "sparks": {"shape": "streak", "colours": [[255, 255, 0]], "size": [1, 1], "life": 0.5,
                       "length": 30, "speed": [400, 500], "spread": 180, "rate": 100, "gusts": 5,
                       "burst": 40}})",
        "content/particles.json");
    EXPECT_TRUE(read) << read.error().message;
    return read ? *read : supply::particle_effects{};
}

particle_sources::moment moving(std::int64_t tick, float level = 100) {
    const auto t = static_cast<double>(tick);
    return {{10 * t, 0.05 * t * t, 3}, {0, -1, 0}, level};
}

bool same(const std::vector<present::view_particle>& a,
          const std::vector<present::view_particle>& b) {
    return std::ranges::equal(a, b, [](const auto& p, const auto& q) {
        return p.at == q.at && p.tail == q.tail && p.radius == q.radius && p.rgba == q.rgba &&
               p.rank == q.rank;
    });
}

render::gpu_particle mark(float x, float y, float radius, float depth,
                          std::array<std::uint8_t, 4> rgba) {
    render::gpu_particle p;
    p.from = p.to = {x, y};
    p.radius = radius, p.depth = depth, p.rgba = rgba;
    return p;
}

present::view_particle at(double x, double y, double ahead, float radius,
                          std::array<std::uint8_t, 4> rgba) {
    present::view_particle p;
    p.at = p.tail = {x, y, -ahead};
    p.radius = radius, p.rgba = rgba;
    return p;
}

} // namespace

TEST(particles, are_the_same_at_a_moment_however_it_is_reached) {
    const auto effects = kinds();
    const particle_sources::vec eye{5, 6, 7};
    // Looked at between the ticks and let go of as it goes, or told of all at once.
    particle_sources watched(effects, 70), told(effects, 70);
    for (std::int64_t t = 0; t <= 400; ++t) {
        for (auto* s : {&watched, &told}) {
            s->note("ship/a", "puffs", t, moving(t));
            s->note("ship/b", "sparks", t, moving(t, 60));
            if (t == 390)
                s->burst("sparks", t, moving(t), {700, 0, 0});
        }
        watched.forget_before(t);
        if (t % 3 == 0)
            watched.at(static_cast<double>(t) - 0.4, eye, 1);
    }
    const auto one = watched.at(399.25, eye, 1), other = told.at(399.25, eye, 1);
    EXPECT_GT(one.size(), 60u);
    EXPECT_TRUE(same(one, other));
    // Each flies straight at the speed it left with: a moment on, those still there have all gone
    // as far as their own velocity says, in equal steps.
    const auto a = told.at(396, eye, 1), b = told.at(397, eye, 1), c = told.at(398, eye, 1);
    std::size_t followed = 0;
    for (const auto& p : a) {
        const auto same_one = [&p](const auto& q) {
            return q.rank == p.rank && q.steady == p.steady;
        };
        const auto q = std::ranges::find_if(b, same_one), r = std::ranges::find_if(c, same_one);
        if (q == b.end() || r == c.end())
            continue;
        ++followed;
        for (std::size_t k = 0; k < 3; ++k)
            EXPECT_NEAR(q->at[k] - p.at[k], r->at[k] - q->at[k], 1e-6);
    }
    EXPECT_GT(followed, 40u);
}

TEST(particles, they_leave_from_anywhere_on_a_nozzle_and_as_many_as_from_one_place) {
    const auto effects = kinds();
    supply::model_emitter e;
    e.facing = {0, -1, 0};
    EXPECT_EQ(starspeed::games::present::nozzle_edges(e), (std::array<std::array<double, 3>, 2>{}));
    const auto given = [&](bool square) {
        particle_sources s(effects, 70);
        const auto edges = starspeed::games::present::nozzle_edges(e);
        for (int t = 0; t <= 140; ++t)
            s.note("ship/a", "puffs", t, {{0, 0, 0}, {0, -1, 0}, 100, edges[0], edges[1], square});
        return s.at(140, {}, 1);
    };
    const auto point = given(false);
    e.nozzle = {20, 5};
    const auto edges = starspeed::games::present::nozzle_edges(e);
    EXPECT_NEAR(std::abs(edges[0][0]), 20, 1e-6) << "to the side";
    EXPECT_NEAR(std::abs(edges[1][2]), 5, 1e-6) << "up";
    for (const bool square : {false, true}) {
        const auto spread = given(square);
        ASSERT_EQ(spread.size(), point.size());
        std::array<int, 4> quarters{};
        int corners = 0;
        for (const auto& p : spread) { // (In the painters' axes: right, up, and behind.)
            const auto from =
                std::ranges::find_if(point, [&](const auto& q) { return q.rank == p.rank; });
            ASSERT_NE(from, point.end());
            const double x = (p.at[0] - from->at[0]) / 20, z = (p.at[1] - from->at[1]) / 5;
            EXPECT_NEAR(p.at[2], from->at[2], 1e-6);
            EXPECT_LE(std::abs(x), 1 + 1e-6);
            EXPECT_LE(std::abs(z), 1 + 1e-6);
            corners += std::hypot(x, z) > 1 + 1e-6;
            ++quarters[(x > 0 ? 1U : 0U) + (z > 0 ? 2U : 0U)];
        }
        EXPECT_EQ(corners > 0, square);
        for (const int count : quarters)
            EXPECT_GT(count, static_cast<int>(spread.size()) / 10);
    }
    // One that faces straight up has a nozzle too.
    e.facing = {0, 0, 1};
    const auto over = starspeed::games::present::nozzle_edges(e);
    EXPECT_NEAR(std::abs(over[0][0]), 20, 1e-6);
    EXPECT_NEAR(std::abs(over[1][1]), 5, 1e-6);
}

TEST(particles, a_steady_emitter_begins_as_if_it_had_been_running_and_one_put_elsewhere_too) {
    const auto effects = kinds();
    particle_sources s(effects, 70);
    const auto count = [&](double now) { return s.at(now, {}, 1).size(); };
    s.note("ship/a", "puffs", 0, moving(0));
    s.note("ship/a", "puffs", 1, moving(1));
    const auto begun = count(1);
    EXPECT_NEAR(static_cast<double>(begun), 50, 20);
    // The trail lies behind it, along the way it goes.
    double farthest = 0;
    for (const auto& p : s.at(1, {}, 1))
        farthest = std::max(farthest, 10 - p.at[0]);
    EXPECT_LT(farthest, 120) << "flown along with the ship";
    // Put somewhere else: what it gave off stays, and it runs there too.
    auto far = moving(2);
    far.at = {100000, 0, 0};
    s.note("ship/a", "puffs", 2, far, true);
    s.note("ship/a", "puffs", 3, far);
    const auto both = s.at(3, {}, 1);
    EXPECT_GT(std::ranges::count_if(both, [](const auto& p) { return p.at[0] > 90000; }), 25);
    EXPECT_GT(std::ranges::count_if(both, [](const auto& p) { return p.at[0] < 10000; }), 25);
    // One turned on later has given nothing off before.
    particle_sources later(effects, 70);
    for (std::int64_t t = 0; t < 20; ++t)
        later.note("ship/a", "puffs", t, moving(t, 0));
    EXPECT_TRUE(later.at(19, {}, 1).empty());
    later.note("ship/a", "puffs", 20, moving(20, 100));
    EXPECT_LT(later.at(20, {}, 1).size(), 4u);
    // As many more as the density asks for.
    particle_sources still(effects, 70);
    for (std::int64_t t = 0; t < 100; ++t)
        still.note("ship/a", "puffs", t, {{0, 0, 0}, {0, 1, 0}, 100});
    EXPECT_TRUE(still.at(99, {}, 0).empty());
    EXPECT_GT(still.at(99, {}, 2).size(), still.at(99, {}, 1).size() * 3 / 2);
}

TEST(particles, one_that_stops_and_starts_never_has_more_than_one_that_runs) {
    const auto effects = kinds();
    particle_sources runs(effects, 70), blinks(effects, 70), jumps(effects, 70);
    for (std::int64_t t = 0; t < 400; ++t) {
        runs.note("ship/a", "puffs", t, moving(t));
        if (t % 4 != 3)
            blinks.note("ship/a", "puffs", t, moving(t));
        auto far = moving(t);
        far.at[0] += static_cast<double>(t % 2) * 100000;
        jumps.note("ship/a", "puffs", t, far, true);
        for (auto* s : {&runs, &blinks, &jumps})
            s->forget_before(t);
        EXPECT_LE(blinks.kept(), 1u);
        EXPECT_LE(jumps.kept(), 1u);
    }
    const auto always = runs.at(399, {}, 1).size(), mostly = blinks.at(399, {}, 1).size();
    EXPECT_LT(mostly, always);
    EXPECT_GT(mostly, always / 3) << "told of three ticks in four";
    EXPECT_TRUE(jumps.at(399, {}, 1).empty()) << "nowhere for as long as a tick";
}

TEST(particles, no_more_are_worked_out_than_are_asked_for) {
    const auto effects = kinds();
    particle_sources s(effects, 70);
    for (std::int64_t t = 0; t < 80; ++t)
        for (int i = 0; i < 60; ++i)
            s.note("ship/" + std::to_string(i), "puffs", t, moving(t));
    for (int i = 0; i < 64; ++i)
        s.burst("sparks", 78, moving(78), {});
    EXPECT_GT(s.at(81, {}, 1, 100000).size(), 5000u);
    const auto held = s.at(81, {}, 1, 2000);
    EXPECT_LT(held.size(), 2200u);
    EXPECT_GT(std::ranges::count_if(held, [](const auto& p) { return p.steady; }), 300);
    EXPECT_GT(std::ranges::count_if(held, [](const auto& p) { return !p.steady; }), 1000);
}

TEST(particles, marks_keep_to_their_limits_and_the_steady_ones_go_first) {
    auto view = test::straight_view(320, 200);
    test::rgba_canvas canvas(320, 200, 4);
    for (int i = 0; i < 3000; ++i) {
        auto p = at((i % 100) - 50, (i / 100) - 15, 200, 0.4f, {255, 255, 255, 255});
        p.steady = i % 10 != 0;
        p.rank = static_cast<float>(i % 997) / 997;
        p.rgba[0] = p.steady ? 255 : 0;
        view.particles.push_back(p);
    }
    const auto marks = present::particle_marks(view, canvas.target(), 1000);
    EXPECT_EQ(marks.size(), 1000u);
    EXPECT_EQ(std::ranges::count_if(marks, [](const auto& m) { return m.rgba[0] == 0; }), 300);
    EXPECT_EQ(present::particle_marks(view, canvas.target(), 5000).size(), 3000u);
    EXPECT_EQ(present::particle_marks(view, canvas.target(), 300).size(), 300u);
    // Large ones are held by how much of the picture they cover, not by their number.
    view.particles.clear();
    for (int i = 0; i < 900; ++i)
        view.particles.push_back(at(0, 0, 200, 8, {255, 255, 255, 255}));
    const auto large = present::particle_marks(view, canvas.target(), 1000);
    double covered = 0;
    for (const auto& m : large)
        covered += 4.0 * m.radius * m.radius;
    EXPECT_GT(large.size(), 50u);
    EXPECT_LT(covered, 0.76 * canvas.width * canvas.height);
    // One right at the eye, or behind it, is left out; one very small is fainter, not smaller.
    view.particles = {at(0, 0, 5, 40, {255, 255, 255, 255}), at(0, 0, -50, 4, {255, 255, 255, 255}),
                      at(0, 0, 8000, 4, {255, 255, 255, 255})};
    const auto left = present::particle_marks(view, canvas.target(), 1000);
    ASSERT_EQ(left.size(), 1u);
    EXPECT_FLOAT_EQ(left[0].radius, 0.5f);
    EXPECT_LT(left[0].rgba[3], 255);
}

TEST(particles, the_processors_bytes_are_the_same_with_any_number_of_threads) {
    std::vector<render::gpu_particle> marks;
    for (int i = 0; i < 400; ++i) {
        auto p = mark(static_cast<float>((i * 37) % 300), static_cast<float>((i * 53) % 220),
                      1.0f + static_cast<float>(i % 9), 0.5f, {200, 100, 50, 130});
        p.to = {p.from[0] + static_cast<float>(i % 40), p.from[1] - static_cast<float>(i % 23)};
        p.shape = static_cast<render::particle_shape>(i % 3);
        marks.push_back(p);
    }
    const auto painted = [&](int threads) {
        core::set_work_threads(threads);
        std::vector<std::uint8_t> on(300 * 220 * 4, 0), layer(300 * 220 * 4, 90);
        render::paint_particles(marks, {5, 5, 280, 200}, {}, on.data(), 300, 220);
        render::lay_particles(on.data(), layer.data(), 300, 220,
                              render::particles_box(marks, {5, 5, 280, 200}));
        EXPECT_EQ(on, std::vector<std::uint8_t>(on.size(), 0)) << "left clear for the next";
        core::set_work_threads(0);
        EXPECT_EQ(on[0], 0) << "outside the scissor";
        return layer;
    };
    const auto one = painted(1);
    EXPECT_NE(one, std::vector<std::uint8_t>(300 * 220 * 4, 90));
    EXPECT_EQ(one, painted(2));
    EXPECT_EQ(one, painted(7));
}

TEST(particles, a_hull_hides_what_is_behind_it_and_one_may_be_half_clear_over_nothing) {
    auto view = test::straight_view(64, 40);
    const auto wall = test::square(6, {0, 0, 1, 1});
    const present::mesh_source source = [&wall](const present::model_ref&) { return &wall; };
    // (`second`: a second pass, of a small window in the corner with nothing in it but the wall.)
    const auto picture = [&](std::vector<present::view_particle> shown, int samples,
                             bool second = false) {
        view.particles = std::move(shown);
        render::mesh_layer layer;
        layer.start(64 * 4, 40 * 4, samples);
        test::rgba_canvas canvas(64, 40, 4);
        auto target = canvas.target();
        target.rgba = layer.pixels();
        target.layer = &layer;
        auto painter = present::make_software_painter(source);
        painter->begin(view, target);
        painter->draw(test::object_at(0, 100, 0, test::identity_q15()));
        painter->end();
        if (second) {
            auto corner = test::straight_view(64, 40);
            corner.window = {0, 30, 9, 39, 5, 35};
            painter->begin(corner, target);
            painter->draw(test::object_at(0, 100, 0, test::identity_q15()));
            painter->end();
        }
        return layer.picture();
    };
    const auto pixel = [](const content::image& i, int x, int y) {
        const auto* p = &i.pixels[static_cast<std::size_t>(y * i.width + x) * 4];
        return std::array<int, 4>{p[0], p[1], p[2], p[3]};
    };
    for (const int samples : {1, 4}) {
        SCOPED_TRACE(samples);
        const auto bare = picture({}, samples);
        ASSERT_EQ(pixel(bare, 128, 80), (std::array<int, 4>{0, 0, 255, 255}));
        ASSERT_EQ(pixel(bare, 20, 20)[3], 0);
        const auto behind = picture({at(0, 0, 150, 3, {255, 0, 0, 255})}, samples);
        EXPECT_EQ(behind.pixels, bare.pixels) << "behind the wall";
        EXPECT_EQ(picture({at(0, 0, 150, 3, {255, 0, 0, 255})}, samples, true).pixels,
                  picture({}, samples, true).pixels)
            << "a later pass has depths of its own";
        const auto before = picture({at(0, 0, 80, 1, {255, 0, 0, 128})}, samples);
        const auto over = pixel(before, 128, 80);
        EXPECT_NEAR(over[0], 128, 1);
        EXPECT_NEAR(over[2], 127, 1);
        EXPECT_EQ(over[3], 255);
        // Beside the wall there is only the sky, which the layer is laid over by its alpha.
        const auto beside = picture({at(-18, 0, 80, 1.5, {255, 0, 0, 128})}, samples);
        const auto marks =
            present::particle_marks(view, test::rgba_canvas(64, 40, 4).target(), 1000);
        ASSERT_EQ(marks.size(), 1u);
        const auto half =
            pixel(beside, static_cast<int>(marks[0].from[0]), static_cast<int>(marks[0].from[1]));
        EXPECT_EQ(half, (std::array<int, 4>{255, 0, 0, 128}));
    }
}

TEST(particles, the_kinds_are_read_and_what_is_wrong_is_refused) {
    const auto failure = [](const std::string& keys) {
        const auto read =
            supply::read_particles_json("{\"x\": {" + keys + "}}", "content/particles.json");
        return read ? std::string() : read.error().message;
    };
    const std::string whole =
        R"("shape": "dot", "colours": [[1, 2, 3]], "size": [1, 2], "life": 2)";
    EXPECT_EQ(failure(whole + R"(, "rate": 16)"), "");
    EXPECT_EQ(failure(whole + R"(, "burst": 16)"), "");
    EXPECT_NE(failure(whole).find("give 'rate'"), std::string::npos);
    EXPECT_NE(failure(R"("shape": "dot", "rate": 1)").find("must give 'shape', 'colours'"),
              std::string::npos);
    EXPECT_NE(failure(whole + R"(, "rate": 16, "length": 4)").find("for a \"streak\" alone"),
              std::string::npos);
    EXPECT_NE(failure(whole + R"(, "rate": 200, "life": 8)").find("comes to 1600 particles"),
              std::string::npos);
    EXPECT_NE(failure(whole + R"(, "rate": 16, "wind": 4)").find("'wind' is not known"),
              std::string::npos);
    for (const char* refused :
         {R"("shape": "square")", R"("colours": [])", R"("colours": [[1, 2]])", R"("size": 4)",
          R"("life": 0)", R"("speed": [30, 20])", R"("spread": 181)", R"("rate": 0)",
          R"("gusts": 0)", R"("burst": 0.5)", R"("strength": 0)"})
        EXPECT_NE(failure(refused).find("is not accepted. Give "), std::string::npos) << refused;
}

TEST(particles, a_models_emitters_are_read_and_what_is_wrong_is_refused) {
    const auto read = supply::read_model_looks_json(
        R"({"emitters": {"tug": [{"id": "valve", "effect": "vapour", "at": [-90, -200, 80],
            "facing": [-1, 0, 0], "from_damage": 40}]}})",
        "content/model_looks.json");
    ASSERT_TRUE(read) << read.error().message;
    const auto& valve = read->emitters.at("tug").at(0);
    EXPECT_EQ(valve.effect, "vapour");
    const auto shorter = supply::read_model_looks_json(
        R"({"emitters": {"tug": [{"id": "a", "effect": "e", "at": [0, 0, 0],
            "facing": [0, 0.0000004, 0]}]}})",
        "content/model_looks.json");
    ASSERT_TRUE(shorter) << shorter.error().message;
    EXPECT_EQ(shorter->emitters.at("tug").at(0).facing, (std::array<float, 3>{0, 1, 0}));
    EXPECT_EQ(valve.from_damage, 40);
    EXPECT_FALSE(valve.drive);
    const auto failure = [](const std::string& emitter) {
        const auto result = supply::read_model_looks_json(
            R"({"emitters": {"tug": [)" + emitter + "]}}", "content/model_looks.json");
        return result ? std::string() : result.error().message;
    };
    const std::string whole = R"("id": "a", "effect": "e", "at": [0, 0, 0], "facing": [0, 1, 0])";
    EXPECT_EQ(failure("{" + whole + R"(, "drive": true})"), "");
    EXPECT_NE(failure("{" + whole + R"(, "drive": true, "from_damage": 1})").find("cannot both"),
              std::string::npos);
    EXPECT_EQ(failure("{" + whole + R"(, "nozzle": 30})"), "");
    EXPECT_EQ(failure("{" + whole + R"(, "nozzle": [7, 20]})"), "");
    for (const char* size : {"0", "-4", "[4]", "[4, 0]", "[4, 5, 6]", "\"wide\"", "20000"})
        EXPECT_NE(failure("{" + whole + R"(, "nozzle": )" + size + "}")
                      .find("the radius of a round one, for example 30"),
                  std::string::npos)
            << size;
    EXPECT_NE(failure("{" + whole + "}, {" + whole + "}").find("this 'id'"), std::string::npos);
    EXPECT_NE(failure(R"({"id": "a"})").find("must give 'effect', 'at' and 'facing'"),
              std::string::npos);
    EXPECT_NE(failure("{" + whole + R"(, "rate": 4})").find("'rate' is not known"),
              std::string::npos);
    for (const char* refused : {R"("facing": [0, 0, 0])", R"("at": 4)", R"("drive": 1)",
                                R"("from_damage": 101)", R"("effect": 3)"})
        EXPECT_NE(
            failure(std::string(R"({"id": "a", )") + refused + "}").find("is not accepted. Give "),
            std::string::npos)
            << refused;
}

TEST(particles, one_whose_body_has_just_come_gave_nothing_off_before) {
    const auto all = kinds();
    particle_sources running(all, 13), made(all, 13);
    for (std::int64_t t = 0; t < 3; ++t) {
        running.note("a", "puffs", t, {{0, 0, 0}, {0, -1, 0}, 100}, false, 4);
        if (t == 0)
            made.begin("a", "puffs", t, {{0, 0, 0}, {0, -1, 0}, 100}, 4);
        else
            made.note("a", "puffs", t, {{0, 0, 0}, {0, -1, 0}, 100}, false, 4);
    }
    const auto before = running.at(2, {}, 2).size(), after = made.at(2, {}, 2).size();
    EXPECT_GT(after, 0u);
    EXPECT_GT(before, 3 * after);
    EXPECT_TRUE(running.at(2, {}, 2, 1000, 4).empty()) << "left out with its body";
    EXPECT_EQ(running.at(2, {}, 2, 1000, 5).size(), before);
}
