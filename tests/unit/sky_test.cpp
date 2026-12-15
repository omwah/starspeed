// The sky of stars and the dust near the ship: the whole view is covered at any heading, the stars
// turn with whatever is far off and not with the ship's movement, and the dust has the parallax of
// near things.
#include "games/common/flight/attitude.h"
#include "games/common/flight/flight_math.h"
#include "games/common/flight/projection.h"
#include "games/common/flight/sky.h"
#include "games/common/screens/cockpit_compositor.h"
#include "render/two_plane_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;

namespace {

/// A sine table like the game's, computed rather than read from its program file.
const flight::flight_math& math() {
    static const flight::flight_math table = [] {
        std::vector<std::uint8_t> bytes;
        for (std::size_t i = 0; i < flight::flight_math::table_entries; ++i) {
            const auto v = static_cast<std::int16_t>(std::lround(
                32767.0 * std::sin(2.0 * std::numbers::pi * static_cast<double>(i) / 256.0)));
            bytes.push_back(static_cast<std::uint8_t>(v & 0xFF));
            bytes.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
        }
        return flight::flight_math(bytes);
    }();
    return table;
}

/// A dense sky with a band across it.
flight::sky dense_sky() {
    flight::sky s;
    s.scatter({.stars = 1536, .seed = 7, .bright = 4, .band = 10, .levels = 5});
    return s;
}

flight::matrix camera_at(unsigned heading, unsigned pitch, unsigned roll) {
    return flight::matrix_from_angles(math(), static_cast<std::uint16_t>(heading),
                                      static_cast<std::uint16_t>(pitch),
                                      static_cast<std::uint16_t>(roll));
}

/// 256 headings, pitches and rolls that are the same on every run.
std::vector<std::array<unsigned, 3>> headings() {
    std::vector<std::array<unsigned, 3>> out;
    std::uint32_t state = 12345;
    const auto next = [&] {
        state = state * 1664525u + 1013904223u;
        return (state >> 8) & 0xFFFFu;
    };
    for (int i = 0; i < 256; ++i) {
        const unsigned heading = next();
        // (Pitch within a quarter turn either way, as a ship's is.)
        const unsigned pitch = (next() % 0x8000u + 0xC000u) & 0xFFFFu;
        out.push_back({heading, pitch, next()});
    }
    return out;
}

/// Whether every cell of a grid of 8 x 4 over a view `w` x `h` holds a star at every heading, and
/// no band of a fifth of the width at either side is empty.
void expect_covered(const flight::sky& sky, int w, int h, int focal) {
    for (const auto& [heading, pitch, roll] : headings()) {
        std::vector<flight::sky::mark> marks;
        sky.project(camera_at(heading, pitch, roll), focal, marks);
        std::array<int, 32> cells{};
        int left = 0, right = 0;
        for (const auto& m : marks) {
            const int x = (w - 1) / 2 + m.x, y = (h - 1) / 2 + m.y;
            if (x < 0 || x >= w || y < 0 || y >= h)
                continue;
            ++cells[static_cast<std::size_t>(y * 4 / h * 8 + x * 8 / w)];
            left += x < w / 5, right += x >= w - w / 5;
        }
        for (int c = 0; c < 32; ++c)
            EXPECT_GT(cells[static_cast<std::size_t>(c)], 0)
                << "cell " << c << " at " << heading << " " << pitch << " " << roll;
        EXPECT_GT(left, 0);
        EXPECT_GT(right, 0);
    }
}

} // namespace

TEST(sky, the_cockpits_view_is_covered_at_every_heading) {
    expect_covered(dense_sky(), 832, 330, 832);
}

TEST(sky, the_crafts_view_is_covered_at_every_heading) {
    expect_covered(dense_sky(), 960, 330, 960);
}

TEST(sky, a_sky_is_the_same_each_time_and_of_its_own_seed) {
    const auto a = dense_sky(), b = dense_sky();
    ASSERT_EQ(a.size(), 1536 + 153);
    for (int i = 0; i < a.size(); ++i) {
        const auto k = static_cast<std::size_t>(i);
        EXPECT_EQ(a.stars()[k].x, b.stars()[k].x);
        EXPECT_EQ(a.stars()[k].z, b.stars()[k].z);
    }
    flight::sky other;
    other.scatter({.stars = 1536, .seed = 8, .bright = 4, .band = 10, .levels = 5});
    EXPECT_NE(a.stars()[10].x, other.stars()[10].x);
    // Most are dim, a few are bright, and the plus is a few of them.
    int plus = 0, dim = 0;
    for (const auto& s : a.stars()) {
        plus += s.plus;
        dim += s.level <= 1;
    }
    EXPECT_GT(plus, 10);
    EXPECT_LT(plus, 90);
    EXPECT_GT(dim, 512);
}

TEST(sky, a_turn_moves_a_star_as_it_moves_a_far_object_in_the_same_direction) {
    const auto sky = dense_sky();
    for (const int focal : {832, 960}) {
        std::vector<flight::sky::mark> one, two;
        sky.project(camera_at(0x1000, 0, 0), focal, one);
        sky.project(camera_at(0x1400, 0, 0), focal, two);
        const auto near_to = [](const std::vector<flight::sky::mark>& marks, int x, int y) {
            return std::ranges::any_of(marks, [&](const auto& m) {
                return std::abs(m.x - x) <= 1 && std::abs(m.y - y) <= 1;
            });
        };
        int matched = 0;
        for (const auto& s : sky.stars()) {
            // An object in the star's direction.
            const auto far = [&](unsigned heading) {
                return flight::project_point(camera_at(heading, 0, 0), s.x, s.y, s.z, 0, 0, focal);
            };
            const auto a = far(0x1000), b = far(0x1400);
            if (!a.in_front || !b.in_front || std::abs(a.x) > 400 || std::abs(a.y) > 150 ||
                std::abs(b.x) > 400 || std::abs(b.y) > 150)
                continue;
            // The star went where the far object went, within a pixel.
            EXPECT_TRUE(near_to(one, a.x, a.y));
            EXPECT_TRUE(near_to(two, b.x, b.y));
            ++matched;
        }
        EXPECT_GT(matched, 20);
    }
}

TEST(sky, after_a_full_turn_the_sky_is_as_it_was) {
    const auto sky = dense_sky();
    std::vector<flight::sky::mark> first, last;
    sky.project(camera_at(0x0400, 0x0100, 0), 832, first);
    unsigned heading = 0x0400;
    for (int i = 0; i < 64; ++i)
        heading = (heading + 0x0400) & 0xFFFF;
    sky.project(camera_at(heading, 0x0100, 0), 832, last);
    ASSERT_EQ(first.size(), last.size());
    for (std::size_t i = 0; i < first.size(); ++i)
        EXPECT_TRUE(first[i].x == last[i].x && first[i].y == last[i].y);
}

TEST(sky, no_sky_has_no_stars_and_a_sky_draws_points_until_the_drive_streaks_it) {
    flight::sky none;
    none.scatter({.stars = 0});
    std::vector<flight::sky::mark> marks;
    none.project(camera_at(0, 0, 0), 832, marks);
    EXPECT_TRUE(marks.empty());

    const auto sky = dense_sky();
    sky.project(camera_at(0x3000, 0x0200, 0), 832, marks);
    ASSERT_GT(marks.size(), 50u);
    const std::array<std::uint8_t, 5> colours{200, 201, 202, 203, 204};
    screens::cockpit_layout layout;
    layout.space = {960, 540, core::layout_space::pixel_shape::square};
    const auto drawn = [&](int drawn_out) {
        screens::cockpit_compositor c(layout);
        c.clear();
        c.sky_stars(marks, colours, 64, 12, 832, 330, drawn_out);
        return std::ranges::count_if(c.picture(), [](std::uint8_t b) { return b >= 200; });
    };
    // At sublight a star is a point (a plus has four arms more): no streak.
    const auto points = drawn(0);
    const auto plus = std::ranges::count_if(marks, [](const auto& m) { return m.plus; });
    EXPECT_LE(points, static_cast<long>(marks.size()) + 4 * plus);
    // Drawn out, more of the picture is lit, the more the further.
    EXPECT_LT(points, drawn(1500));
    EXPECT_LT(drawn(1500), drawn(4500));
    EXPECT_EQ(drawn(0), points);
}

TEST(sky, a_streak_runs_away_from_the_point_the_ship_goes_toward_not_the_middle) {
    // One star, 100 pixels right of the middle of the view, drawn out by half the way to a point.
    const std::array<std::uint8_t, 5> colours{200, 201, 202, 203, 204};
    screens::cockpit_layout layout;
    layout.space = {960, 540, core::layout_space::pixel_shape::square};
    const std::vector<flight::sky::mark> marks{{100, 0, 2, false}};
    const auto lit = [&](int from_x, int from_y) {
        screens::cockpit_compositor c(layout);
        c.clear();
        c.sky_stars(marks, colours, 0, 0, 801, 401, 5000, from_x, from_y);
        std::vector<std::pair<int, int>> at;
        for (int y = 0; y < 401; ++y)
            for (int x = 0; x < 801; ++x)
                if (c.picture()[static_cast<std::size_t>(y * layout.space.width + x)] >= 200)
                    at.emplace_back(x - 400, y - 200);
        return at;
    };
    const auto middle = lit(0, 0);
    ASSERT_GT(middle.size(), 10u);
    EXPECT_TRUE(std::ranges::all_of(middle, [](const auto& p) { return p.second == 0; }))
        << "from the middle the streak is along the star's own line";
    const auto sideways = lit(100, -80);
    ASSERT_GT(sideways.size(), 10u);
    EXPECT_TRUE(std::ranges::any_of(sideways, [](const auto& p) { return p.second < -20; }))
        << "from a point above, the streak leans up toward it";
}

TEST(dust, specks_stand_still_with_the_ship_and_stream_past_when_it_flies) {
    flight::dust dust;
    dust.scatter({.count = 192, .seed = 3, .box = 512, .near = 40, .trail = 100, .levels = 3});
    const auto camera = camera_at(0, 0, 0);
    std::vector<flight::dust::speck> still, moving;
    dust.advance(0, 0, 0);
    dust.project(camera, 960, still);
    ASSERT_GT(still.size(), 5u);
    for (const auto& s : still)
        EXPECT_TRUE(s.tx == s.x && s.ty == s.y);
    // Flying along the line of sight at the craft's speed (31 units a frame).
    const int fx = camera[2] * 31 / 32767, fy = camera[8] * 31 / 32767, fz = camera[5] * 31 / 32767;
    ASSERT_GT(std::abs(fx) + std::abs(fy) + std::abs(fz), 20);
    dust.advance(fx, fy, fz);
    dust.project(camera, 960, moving);
    int fast = 0;
    for (const auto& s : moving) {
        EXPECT_LE(std::max(std::abs(s.tx - s.x), std::abs(s.ty - s.y)),
                  flight::dust::longest_trail);
        // The trail starts nearer the middle than the speck: it flows out of the point flown
        // toward.
        EXPECT_LE(s.tx * s.tx + s.ty * s.ty, s.x * s.x + s.y * s.y + 4);
        fast += std::max(std::abs(s.tx - s.x), std::abs(s.ty - s.y)) >= 3;
    }
    EXPECT_GE(fast, 5);
}

TEST(dust, a_speck_that_leaves_the_cube_comes_in_at_the_other_side_and_none_is_near) {
    flight::dust dust;
    dust.scatter({.count = 100, .seed = 9, .box = 128, .near = 20, .trail = 0, .levels = 3});
    for (int i = 0; i < 50; ++i)
        dust.advance(37, -11, 5);
    for (const auto& p : dust.specks()) {
        EXPECT_GE(p.x, -128);
        EXPECT_LT(p.x, 128);
        EXPECT_GE(p.z, -128);
        EXPECT_LT(p.z, 128);
    }
    std::vector<flight::dust::speck> out;
    dust.project(camera_at(0x2000, 0, 0), 832, out);
    for (const auto& s : out)
        EXPECT_LT(std::abs(s.x), 5000);
}

// In a view whose models are drawn for square pixels the stars, their streaks and the dust are
// where a thing in their direction is drawn, not a quarter nearer the middle row.
TEST(sky, in_square_pixels_a_star_and_a_speck_are_where_a_thing_in_their_direction_is_drawn) {
    constexpr int focal = 832;
    // (A point as far up as another is across is as far off the middle.)
    const auto level = camera_at(0, 0, 0);
    const auto across = flight::project_point_wide(level, 1000, 4000, 0, 0, 0, focal, true);
    const auto up = flight::project_point_wide(level, 0, 4000, 1000, 0, 0, focal, true);
    EXPECT_NEAR(-up.y, across.x, 1);
    EXPECT_NEAR(-flight::project_point(level, 0, 4000, 1000, 0, 0, focal, true).y, across.x, 2);
    EXPECT_NEAR(-flight::project_point_wide(level, 0, 4000, 1000, 0, 0, focal).y, across.x * 3 / 4,
                2)
        << "the original games' pixels, as before";

    const auto camera = camera_at(0x1000, 0x0300, 0x0200);
    const auto drawn_at = [&](const auto& things, int x, int y) {
        return std::ranges::any_of(things, [&](const auto& s) {
            const auto p = flight::project_point_wide(camera, s.x, s.y, s.z, 0, 0, focal, true);
            // (The narrow projection rounds at each step: some units at this focal length.)
            return p.in_front && std::abs(p.x - x) <= 5 && std::abs(p.y - y) <= 5;
        });
    };
    const auto sky = dense_sky();
    std::vector<flight::sky::mark> marks;
    sky.project(camera, focal, marks, nullptr, true);
    int seen = 0;
    for (const auto& m : marks) {
        if (std::abs(m.x) > 416 || std::abs(m.y) > 165)
            continue;
        ++seen;
        EXPECT_TRUE(drawn_at(sky.stars(), m.x, m.y)) << m.x << ", " << m.y;
    }
    EXPECT_GT(seen, 50);

    flight::dust dust;
    dust.scatter({.count = 200, .seed = 3, .box = 512, .near = 32, .trail = 0, .levels = 5});
    std::vector<flight::dust::speck> specks;
    dust.project(camera, focal, specks, true);
    ASSERT_GT(specks.size(), 5u);
    for (const auto& k : specks)
        EXPECT_TRUE(drawn_at(dust.specks(), k.x, k.y)) << k.x << ", " << k.y;

    // With the whole of the way drawn, every line starts where the way ahead is drawn.
    const flight::sky::streak way{300, 4000, 900, 10000};
    const auto ahead = flight::project_point_wide(level, way.x, way.y, way.z, 0, 0, focal, true);
    marks.clear();
    sky.project(level, focal, marks, &way, true);
    int near = 0;
    for (const auto& m : marks) {
        if (std::abs(m.x - ahead.x) > 120 || std::abs(m.y - ahead.y) > 120)
            continue;
        ++near;
        EXPECT_NEAR(m.tx, ahead.x, 12);
        EXPECT_NEAR(m.ty, ahead.y, 12);
    }
    EXPECT_GT(near, 0);
}

TEST(sky, the_strokes_told_for_a_gpu_leave_out_streaks_wholly_off_the_view) {
    // Drawn out by half the way from the middle: a star in the view, one far right whose streak
    // ends right of the view too, and one whose streak runs into the view. The middle one and the
    // one that reaches in are strokes; the one wholly off is not.
    const std::array<std::uint8_t, 5> colours{200, 201, 202, 203, 204};
    screens::cockpit_layout layout;
    layout.space = {960, 540, core::layout_space::pixel_shape::square};
    const std::vector<flight::sky::mark> marks{
        {0, 0, 2, false}, {2000, 0, 2, false}, {600, 10, 2, false}};
    screens::cockpit_compositor c(layout);
    c.clear();
    render::two_plane_renderer r(1, layout.space);
    r.set_layers_kept(true);
    r.clear(0, 0);
    c.begin_world(64, 12, 832, 330);
    c.sky_stars(marks, colours, 64, 12, 832, 330, 5000);
    c.end_world();
    c.show(r);
    const auto f = r.describe_frame();
    ASSERT_NE(f.world, nullptr);
    ASSERT_EQ(f.world->strokes.strokes.size(), 2u);
    for (const auto& s : f.world->strokes.strokes)
        EXPECT_LT(std::min(s.x0, s.x1), 64.0f + 832.0f);
}

namespace {

/// `n` 256ths of a unit as units.
double units(std::int64_t n) {
    return static_cast<double>(n) / 256.0;
}

} // namespace

// The pack games' fights place a star at its finer place rounded to the nearest unit: as the view
// turns steadily, by a small part of a unit a step, every star is within half a unit of where it
// truly is, steps as far as its true place does to within a unit, and its finer place (what the
// GPU's strokes are drawn at) is the true place exactly. The original's whole-number projection,
// which the original games keep, steps by several units at a long focal length and is off by
// more than a unit; with it the place is `project_point`'s, as it always was.
TEST(sky, placed_to_the_nearest_unit_a_star_steps_with_its_true_place_as_the_view_turns) {
    const auto sky = dense_sky();
    for (const int focal : {832, 2304}) {
        std::vector<flight::sky::mark> before;
        double most_off = 0, most_off_original = 0, most_step = 0, most_step_original = 0;
        std::vector<flight::sky::mark> before_original;
        int compared = 0;
        for (int k = 0; k <= 400; ++k) {
            // (A turn of 3 of the 65536ths of a turn a step: about a tenth of a unit at 832.)
            const auto camera = camera_at(0x1000 + 3 * static_cast<unsigned>(k), 0x0100, 0x0040);
            std::vector<flight::sky::mark> marks, original;
            sky.project(camera, focal, marks, nullptr, false, true);
            sky.project(camera, focal, original);
            ASSERT_EQ(marks.size(), original.size()) << "the same stars are in front either way";
            for (std::size_t i = 0; i < marks.size(); ++i) {
                const auto& m = marks[i];
                const auto& o = original[i];
                ASSERT_EQ(m.index, o.index);
                const auto& s = sky.stars()[static_cast<std::size_t>(m.index)];
                const auto truly = flight::project_point_fine(camera, s.x, s.y, s.z, focal);
                ASSERT_TRUE(truly.in_front);
                // The original's place is `project_point`'s.
                const auto whole = flight::project_point(camera, s.x, s.y, s.z, 0, 0, focal);
                ASSERT_TRUE(o.x == whole.x && o.y == whole.y) << "star " << m.index;
                EXPECT_EQ(std::int64_t{m.x} * 256 + m.fx, truly.x);
                EXPECT_EQ(std::int64_t{m.y} * 256 + m.fy, truly.y);
                EXPECT_EQ(std::int64_t{o.x} * 256 + o.fx, truly.x);
                const double off = std::max(std::abs(units(std::int64_t{m.x} * 256 - truly.x)),
                                            std::abs(units(std::int64_t{m.y} * 256 - truly.y)));
                most_off = std::max(most_off, off);
                most_off_original =
                    std::max({most_off_original, std::abs(units(std::int64_t{o.x} * 256 - truly.x)),
                              std::abs(units(std::int64_t{o.y} * 256 - truly.y))});
            }
            // Star by star, the step drawn against the true step.
            const auto steps = [&](const std::vector<flight::sky::mark>& now,
                                   const std::vector<flight::sky::mark>& was, double& most) {
                std::size_t j = 0;
                for (const auto& m : now) {
                    while (j < was.size() && was[j].index < m.index)
                        ++j;
                    if (j == was.size() || was[j].index != m.index)
                        continue;
                    const auto& w = was[j];
                    const std::int64_t true_x = std::int64_t{m.x} * 256 + m.fx -
                                                (std::int64_t{w.x} * 256 + w.fx),
                                       true_y = std::int64_t{m.y} * 256 + m.fy -
                                                (std::int64_t{w.y} * 256 + w.fy);
                    most = std::max({most, std::abs(m.x - w.x - units(true_x)),
                                     std::abs(m.y - w.y - units(true_y))});
                    ++compared;
                }
            };
            if (k > 0) {
                steps(marks, before, most_step);
                steps(original, before_original, most_step_original);
            }
            before = std::move(marks), before_original = std::move(original);
        }
        EXPECT_GT(compared, 100000) << focal;
        EXPECT_LE(most_off, 0.5) << focal;
        EXPECT_LT(most_step, 1.0) << focal;
        EXPECT_GT(most_off_original, 1.0) << focal << ": the original's place is coarser";
        EXPECT_GE(most_step_original, 2.0) << focal << ": and steps by several units";
    }
}

// So the dust: each speck within half a unit of its finer place, from an eye a part of a unit
// past where the specks were last moved about, and stepping with it; its trail, its brightness and
// its finer place are as they were.
TEST(dust, placed_to_the_nearest_unit_a_speck_is_where_its_finer_place_is) {
    flight::dust dust;
    dust.scatter({.count = 400, .seed = 3, .box = 512, .near = 32, .trail = 100, .levels = 5});
    dust.advance(3, 11, -2);
    const std::array<std::int32_t, 3> beyond{37, -90, 200};
    for (const int focal : {832, 2304}) {
        std::vector<flight::dust::speck> before;
        double most_off = 0, most_off_original = 0, most_step = 0;
        int compared = 0;
        for (int k = 0; k <= 200; ++k) {
            const auto camera = camera_at(0x0800 + 3 * static_cast<unsigned>(k), 0x0080, 0);
            std::vector<flight::dust::speck> specks, original;
            dust.project(camera, focal, specks, false, beyond, {}, true);
            dust.project(camera, focal, original, false, beyond);
            ASSERT_EQ(specks.size(), original.size());
            ASSERT_GT(specks.size(), 20u);
            for (std::size_t i = 0; i < specks.size(); ++i) {
                const auto& s = specks[i];
                const auto& o = original[i];
                ASSERT_EQ(s.index, o.index);
                const auto& p = dust.specks()[static_cast<std::size_t>(s.index)];
                const auto truly =
                    flight::project_point_fine(camera, std::int64_t{p.x} * 256 - beyond[0],
                                               std::int64_t{p.y} * 256 - beyond[1],
                                               std::int64_t{p.z} * 256 - beyond[2], focal);
                ASSERT_TRUE(truly.in_front);
                EXPECT_EQ(std::int64_t{s.x} * 256 + s.fx, truly.x);
                EXPECT_EQ(std::int64_t{s.y} * 256 + s.fy, truly.y);
                EXPECT_EQ(std::int64_t{o.x} * 256 + o.fx, truly.x) << "the finer place as before";
                EXPECT_TRUE(s.tx - s.x == o.tx - o.x && s.ty - s.y == o.ty - o.y)
                    << "the trail as before";
                EXPECT_EQ(s.level, o.level);
                most_off = std::max({most_off, std::abs(units(std::int64_t{s.x} * 256 - truly.x)),
                                     std::abs(units(std::int64_t{s.y} * 256 - truly.y))});
                most_off_original =
                    std::max({most_off_original, std::abs(units(std::int64_t{o.x} * 256 - truly.x)),
                              std::abs(units(std::int64_t{o.y} * 256 - truly.y))});
            }
            if (k > 0) {
                std::size_t j = 0;
                for (const auto& s : specks) {
                    while (j < before.size() && before[j].index < s.index)
                        ++j;
                    if (j == before.size() || before[j].index != s.index)
                        continue;
                    const auto& w = before[j];
                    most_step = std::max({most_step,
                                          std::abs(s.x - w.x -
                                                   units(std::int64_t{s.x} * 256 + s.fx -
                                                         (std::int64_t{w.x} * 256 + w.fx))),
                                          std::abs(s.y - w.y -
                                                   units(std::int64_t{s.y} * 256 + s.fy -
                                                         (std::int64_t{w.y} * 256 + w.fy)))});
                    ++compared;
                }
            }
            before = std::move(specks);
        }
        EXPECT_GT(compared, 2000) << focal;
        EXPECT_LE(most_off, 0.5) << focal;
        EXPECT_LT(most_step, 1.0) << focal;
        EXPECT_GT(most_off_original, 2.0) << focal << ": the original's rounds the depth";
    }
}
