// Walking in rooms: the walkable areas (their polygons judged, a point in or out, the straight
// lines that stay in, the shortest way round holes and corners in whole numbers, a target out of
// reach) and a fuzz of random and hostile polygons; actors (their costumes, facings, walks a tick
// at a time, stops, talking the way they face, their scale, their depth among the objects and the
// walk-behinds); the set file's walking keys and their refusals; and small-trade's captain walking
// in the lamp wheel's room through its real screens, and a script's actor.
#include "games/common/campaign/campaign.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_screen.h"
#include "games/wide/room/room_set.h"
#include "games/wide/room/walkable.h"
#include "games/wide/supply/sprite_json.h"
#include "input/recording.h"
#include "temp_root.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace fs = std::filesystem;
using room::walk_point;

const fs::path source = STARSPEED_SOURCE_DIR;
const fs::path example = source / "packs/examples/small-trade";

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

room::walk_map map_of(std::vector<room::walk_area> areas) {
    auto made = room::walk_map::make(std::move(areas));
    EXPECT_TRUE(made) << (made ? "" : made.error().message);
    return made ? std::move(*made) : room::walk_map{};
}

/// A square floor 100 by 100 with a square hole in its middle, 40 by 40.
room::walk_map square_with_hole() {
    return map_of(
        {{{{0, 0}, {100, 0}, {100, 100}, {0, 100}}, {{{30, 30}, {70, 30}, {70, 70}, {30, 70}}}}});
}

/// The length of a way, in sixteenths, from `from`.
std::int64_t length_of(walk_point from, const room::walk_path& way) {
    std::int64_t total = 0;
    for (const auto& p : way.points) {
        total += room::sixteenths(from, p);
        from = p;
    }
    return total;
}

} // namespace

// ---- the walkable areas -------------------------------------------------------------------------

TEST(walkable, a_polygon_is_judged_for_its_corners_its_area_and_its_edges) {
    EXPECT_EQ(room::polygon_fault({{0, 0}, {10, 0}, {0, 10}}), "");
    EXPECT_EQ(room::polygon_fault({{0, 0}, {10, 0}}), "has fewer than 3 corners");
    EXPECT_EQ(room::polygon_fault({{0, 0}, {10, 0}, {10, 0}, {0, 10}}),
              "gives the corner [10, 0] twice in a row");
    EXPECT_EQ(room::polygon_fault({{0, 0}, {5, 5}, {10, 10}}),
              "has no area (its corners are all on one line, or its parts cancel out)");
    // (A bow tie: two edges cross.)
    EXPECT_NE(room::polygon_fault({{0, 0}, {10, 10}, {10, 0}, {0, 20}}).find("cross or touch"),
              std::string::npos);
    // (A corner on another edge, and a spike folded back along itself.)
    EXPECT_NE(room::polygon_fault({{0, 0}, {20, 0}, {20, 20}, {10, 0}, {0, 20}}).find("touch"),
              std::string::npos);
    EXPECT_NE(room::polygon_fault({{0, 0}, {20, 0}, {10, 0}, {10, 10}}).find("folds back"),
              std::string::npos);
    // (A corner on a straight line between its neighbours is no fault.)
    EXPECT_EQ(room::polygon_fault({{0, 0}, {5, 0}, {10, 0}, {10, 10}, {0, 10}}), "");
}

TEST(walkable, roots_and_distances_are_whole_numbers_rounded_down) {
    for (const std::uint64_t v : {0ull, 1ull, 2ull, 3ull, 4ull, 15ull, 16ull, 17ull, 99999ull,
                                  (1ull << 62), (1ull << 62) + 12345, ~0ull}) {
        // (r * r <= v < (r + 1) * (r + 1), by division: no product overflows.)
        const std::uint64_t r = room::whole_root(v);
        if (r > 0) {
            EXPECT_LE(r, v / r) << v;
        }
        EXPECT_LT(v / (r + 1), r + 1) << v;
    }
    EXPECT_EQ(room::sixteenths({0, 0}, {3, 4}), 80);
    EXPECT_EQ(room::sixteenths({0, 0}, {1, 1}), 22); // (22.6...)
    // (The farthest two places of a room are apart, without overflow.)
    EXPECT_EQ(room::sixteenths({-65536, -65536}, {65536, 65536}), 2965820);
}

TEST(walkable, a_point_is_in_an_area_on_its_edges_and_out_of_its_holes) {
    const auto m = square_with_hole();
    EXPECT_EQ(m.area_of({10, 10}), 0);
    EXPECT_EQ(m.area_of({0, 50}), 0) << "the outline's edge";
    EXPECT_EQ(m.area_of({30, 50}), 0) << "a hole's edge";
    EXPECT_EQ(m.area_of({50, 50}), -1) << "inside the hole";
    EXPECT_EQ(m.area_of({101, 50}), -1);
    // A straight line stays in where it crosses no edge and passes no hole: along a hole's edge it
    // does, across the hole it does not.
    EXPECT_TRUE(m.sees(0, {10, 10}, {90, 10}));
    EXPECT_TRUE(m.sees(0, {30, 30}, {30, 70})) << "along the hole's edge";
    EXPECT_FALSE(m.sees(0, {10, 50}, {90, 50}));
    EXPECT_FALSE(m.sees(0, {30, 30}, {70, 70})) << "through the hole, corner to corner";
    // (The corners a way bends at: the hole's four, the outline having none that point in.)
    EXPECT_EQ(m.bends(0), 4u);
}

TEST(walkable, the_shortest_way_goes_round_a_hole_by_its_corners) {
    const auto m = square_with_hole();
    const auto way = m.find({10, 50}, {90, 50});
    EXPECT_TRUE(way.reaches);
    ASSERT_EQ(way.points.size(), 3u);
    // (Over the top or under the bottom are as long: the first corner listed of those as near.)
    EXPECT_EQ(way.points[0], (walk_point{30, 30}));
    EXPECT_EQ(way.points[1], (walk_point{70, 30}));
    EXPECT_EQ(way.points[2], (walk_point{90, 50}));
    // Seen straight: one point. Where it stands: none.
    EXPECT_EQ(m.find({10, 10}, {90, 10}).points, (std::vector<walk_point>{{90, 10}}));
    const auto still = m.find({10, 10}, {10, 10});
    EXPECT_TRUE(still.points.empty());
    EXPECT_TRUE(still.reaches);
    // A target in the hole is taken as its nearest point on the hole's edge, and not reached.
    const auto in_hole = m.find({10, 50}, {35, 50});
    EXPECT_FALSE(in_hole.reaches);
    ASSERT_FALSE(in_hole.points.empty());
    EXPECT_EQ(in_hole.points.back(), (walk_point{30, 50}));
    // A target outside: its nearest point of the outline.
    const auto out = m.find({10, 50}, {10, 150});
    EXPECT_FALSE(out.reaches);
    EXPECT_EQ(out.points.back(), (walk_point{10, 100}));
    // From outside every area: first straight to the nearest point of the nearest one.
    const auto from_out = m.find({-20, 10}, {10, 10});
    ASSERT_EQ(from_out.points.size(), 2u);
    EXPECT_EQ(from_out.points[0], (walk_point{0, 10}));
    EXPECT_TRUE(from_out.reaches);
}

TEST(walkable, a_concave_floor_is_walked_round_its_inner_corners_and_areas_are_not_joined) {
    // A U: two arms joined at the bottom.
    const auto m = map_of(
        {{{{0, 0}, {20, 0}, {20, 80}, {80, 80}, {80, 0}, {100, 0}, {100, 100}, {0, 100}}, {}},
         {{{200, 0}, {220, 0}, {220, 20}, {200, 20}}, {}}});
    EXPECT_EQ(m.bends(0), 2u) << "the two inner corners";
    const auto way = m.find({10, 10}, {90, 10});
    EXPECT_TRUE(way.reaches);
    EXPECT_EQ(way.points, (std::vector<walk_point>{{20, 80}, {80, 80}, {90, 10}}));
    EXPECT_EQ(length_of({10, 10}, way), room::sixteenths({10, 10}, {20, 80}) + 60 * 16 +
                                            room::sixteenths({80, 80}, {90, 10}));
    // Another area is not reached from this one: its target is taken as the nearest point of this.
    const auto apart = m.find({10, 10}, {210, 10});
    EXPECT_FALSE(apart.reaches);
    EXPECT_EQ(m.area_of(apart.points.back()), 0);
}

TEST(walkable, holes_must_lie_inside_their_outline_and_the_corners_are_held_to_their_ceiling) {
    const auto refused = [](std::vector<room::walk_area> areas) {
        auto made = room::walk_map::make(std::move(areas));
        return made ? std::string() : made.error().message;
    };
    const std::vector<walk_point> square{{0, 0}, {100, 0}, {100, 100}, {0, 100}};
    EXPECT_NE(refused({{square, {{{50, 50}, {150, 50}, {150, 60}}}}})
                  .find("walkable[0].holes[0]: is not inside the area's outline"),
              std::string::npos);
    EXPECT_NE(refused({{square, {{{200, 200}, {210, 200}, {210, 210}}}}}).find("not inside"),
              std::string::npos);
    EXPECT_NE(refused({{{{0, 0}, {10, 10}, {10, 0}, {0, 20}}, {}}})
                  .find("walkable[0].outline: has edges that cross"),
              std::string::npos);
    // A hole touching its outline, at a corner or along an edge, or touching or overlapping
    // another hole, is refused: holes stand apart.
    EXPECT_NE(refused({{square, {{{0, 40}, {20, 50}, {0, 60}}}}})
                  .find("walkable[0].holes[0]: is not inside the area's outline, apart from it"),
              std::string::npos);
    EXPECT_NE(refused({{square, {{{0, 50}, {20, 40}, {20, 60}}}}}).find("apart from it"),
              std::string::npos);
    EXPECT_NE(refused({{square,
                        {{{10, 10}, {40, 10}, {40, 40}, {10, 40}},
                         {{30, 30}, {60, 30}, {60, 60}, {30, 60}}}}})
                  .find("walkable[0].holes[1]: overlaps or touches walkable[0].holes[0]"),
              std::string::npos);
    EXPECT_NE(
        refused(
            {{square, {{{10, 10}, {40, 10}, {40, 40}, {10, 40}}, {{40, 20}, {60, 20}, {60, 30}}}}})
            .find("overlaps or touches"),
        std::string::npos)
        << "a corner on the other's edge";
    EXPECT_NE(
        refused(
            {{square, {{{10, 10}, {80, 10}, {80, 80}, {10, 80}}, {{30, 30}, {40, 30}, {40, 40}}}}})
            .find("overlaps or touches"),
        std::string::npos)
        << "one inside the other";
    EXPECT_EQ(
        refused(
            {{square, {{{10, 10}, {40, 10}, {40, 40}, {10, 40}}, {{41, 20}, {60, 20}, {60, 30}}}}}),
        "");
    // (The holes of an area are held to their ceiling, 85.)
    std::vector<room::walk_area> crowded(1);
    crowded[0].outline = {{0, 0}, {10000, 0}, {10000, 100}, {0, 100}};
    for (int i = 0; i < room::walk_ceilings::holes + 1; ++i)
        crowded[0].holes.push_back({{10 + i * 20, 10}, {20 + i * 20, 10}, {15 + i * 20, 20}});
    EXPECT_NE(refused(crowded).find("walkable[0]: more than 85 holes (a technical ceiling)"),
              std::string::npos);
    std::vector<walk_point> many;
    for (int i = 0; i < room::walk_ceilings::corners + 1; ++i)
        many.emplace_back(i, i % 2 == 0 ? 0 : 1);
    many.emplace_back(room::walk_ceilings::corners, 50);
    EXPECT_NE(refused({{many, {}}}).find("more than 256 corners all told"), std::string::npos);
}

TEST(walkable, the_work_of_finding_ways_is_counted_and_held_to_its_ceilings) {
    // Small triangle holes whose bases lie on one line: which corners see which would take more
    // than its ceiling, so the file is refused, naming it.
    room::walk_area line;
    line.outline = {{0, 0}, {100000, 0}, {100000, 1000}, {0, 1000}};
    for (int i = 0; i < 60; ++i)
        line.holes.push_back({{100 + i * 1500, 500}, {800 + i * 1500, 500}, {450 + i * 1500, 300}});
    const auto refused = room::walk_map::make({line});
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find(
                  "walkable[0]: finding which of its corners see which would take more than "
                  "16000000 edge tests (a technical ceiling)"),
              std::string::npos)
        << refused.error().message;
    // Fewer of them are taken, and the count is the same each time.
    line.holes.resize(30);
    const auto made = room::walk_map::make({line});
    ASSERT_TRUE(made) << made.error().message;
    EXPECT_LE(made->build_spent(), room::walk_ceilings::build_work);
    EXPECT_EQ(room::walk_map::make({line})->build_spent(), made->build_spent());
    // A way is given up past the work it may take; the work counted is the same each time.
    room::walk_work all;
    const auto way = made->find({50, 900}, {44000, 100}, all);
    EXPECT_FALSE(way.given_up);
    EXPECT_GT(all.spent, 100u);
    room::walk_work again;
    EXPECT_EQ(made->find({50, 900}, {44000, 100}, again).points, way.points);
    EXPECT_EQ(again.spent, all.spent);
    room::walk_work little;
    little.most = all.spent / 2;
    const auto short_of = made->find({50, 900}, {44000, 100}, little);
    EXPECT_TRUE(short_of.given_up);
    EXPECT_TRUE(short_of.points.empty());
}

TEST(walkable, a_place_outside_is_taken_as_the_nearest_whole_point_in_the_area) {
    // (Random floors, thin slivers and holes among them, each place outside held to the nearest
    // whole point in the area asked of every point one by one; of points as near, the higher
    // up, then the further left.)
    std::mt19937 random(11);
    const auto pick = [&](int low, int high) {
        return std::uniform_int_distribution<int>(low, high)(random);
    };
    int asked = 0;
    for (int round = 0; round < 600; ++round) {
        room::walk_area a;
        for (int i = pick(3, 12); i > 0; --i)
            a.outline.emplace_back(pick(-40, 40), pick(-40, 40));
        if (round % 2 == 0)
            a.holes.push_back({{pick(-10, -2), pick(-10, -2)},
                               {pick(2, 10), pick(-10, -2)},
                               {pick(-4, 4), pick(2, 10)}});
        auto m = room::walk_map::make({a});
        if (!m) {
            a.holes.clear();
            m = room::walk_map::make({a});
        }
        if (!m)
            continue;
        for (int q = 0; q < 20; ++q) {
            const walk_point p{pick(-80, 80), pick(-80, 80)};
            if (m->inside(0, p))
                continue;
            ++asked;
            std::optional<walk_point> best;
            std::int64_t best_d = INT64_MAX;
            for (int y = -41; y <= 41; ++y)
                for (int x = -41; x <= 41; ++x) {
                    if (!m->inside(0, {x, y}))
                        continue;
                    const std::int64_t d = std::int64_t{x - p.first} * (x - p.first) +
                                           std::int64_t{y - p.second} * (y - p.second);
                    if (d < best_d) {
                        best_d = d;
                        best = walk_point{x, y};
                    }
                }
            ASSERT_TRUE(best);
            const auto got = m->nearest_in(0, p);
            ASSERT_EQ(got, *best) << "round " << round << " from " << p.first << ", " << p.second;
        }
    }
    EXPECT_GT(asked, 1000);
    // (A sliver thinner than a unit: its nearest whole point, not a far corner.)
    const auto sliver = map_of({{{{20, 16}, {25, 115}, {24, 102}}, {}}});
    EXPECT_EQ(sliver.nearest_in(0, {24, 52}), (walk_point{22, 56}));
}

TEST(walkable, random_and_hostile_polygons_never_crash_and_every_way_stays_in_its_area) {
    // Star-shaped floors with star-shaped holes (often refused where a hole leaves its floor),
    // and polygons of random corners anywhere a place may be (mostly refused): every map made is
    // asked for ways between random points, each the same when asked again, each point in the
    // area, each leg a straight line that stays in it, and a way that reaches ending at its
    // target.
    std::mt19937 random(20261219);
    const auto pick = [&](int low, int high) {
        return std::uniform_int_distribution<int>(low, high)(random);
    };
    const auto star = [&](int cx, int cy, int r_low, int r_high, int corners) {
        std::vector<walk_point> out;
        for (int i = 0; i < corners; ++i) {
            const double a = 6.283185307179586 * i / corners;
            const int r = pick(r_low, r_high);
            out.emplace_back(cx + static_cast<int>(r * std::cos(a)),
                             cy + static_cast<int>(r * std::sin(a)));
        }
        return out;
    };
    int made = 0, ways = 0, reached = 0;
    for (int round = 0; round < 400; ++round) {
        std::vector<room::walk_area> areas;
        if (round % 4 == 3) {
            // (Hostile: random corners, some on lines, some at the edges of a place's range.)
            std::vector<walk_point> corners;
            const int n = pick(3, 12);
            for (int i = 0; i < n; ++i) {
                const int range = round % 8 == 7 ? 65536 : 50;
                corners.emplace_back(pick(-range, range),
                                     i % 3 == 0 ? corners.empty() ? 0 : corners.back().second
                                                : pick(-range, range));
            }
            areas.push_back({corners, {}});
        } else {
            const int cx = pick(-60000, 60000), cy = pick(-60000, 60000);
            const int big = pick(40, 4000);
            room::walk_area a{star(cx, cy, big / 2, big, pick(3, 40)), {}};
            for (int h = pick(0, 3); h > 0; --h)
                a.holes.push_back(star(cx + pick(-big / 3, big / 3), cy + pick(-big / 3, big / 3),
                                       2, big / 5 + 3, pick(3, 9)));
            areas.push_back(std::move(a));
        }
        auto m = room::walk_map::make(areas);
        if (!m)
            continue;
        ++made;
        int lo_x = 70000, hi_x = -70000, lo_y = 70000, hi_y = -70000;
        for (const auto& [x, y] : areas[0].outline) {
            lo_x = std::min(lo_x, x), hi_x = std::max(hi_x, x);
            lo_y = std::min(lo_y, y), hi_y = std::max(hi_y, y);
        }
        for (int q = 0; q < 12; ++q) {
            const walk_point from{pick(lo_x - 10, hi_x + 10), pick(lo_y - 10, hi_y + 10)};
            const walk_point to{pick(lo_x - 10, hi_x + 10), pick(lo_y - 10, hi_y + 10)};
            const auto way = m->find(from, to);
            const auto again = m->find(from, to);
            ASSERT_EQ(way.points, again.points);
            ASSERT_EQ(way.reaches, again.reaches);
            ++ways;
            walk_point at = from;
            const bool outside = m->area_of(from) < 0;
            const int area = outside ? m->nearest_area(from) : m->area_of(from);
            ASSERT_GE(area, 0);
            for (std::size_t i = 0; i < way.points.size(); ++i) {
                const auto& p = way.points[i];
                ASSERT_TRUE(m->inside(area, p)) << "round " << round << " point " << i;
                if (!(outside && i == 0)) {
                    ASSERT_TRUE(m->sees(area, at, p)) << "round " << round << " leg " << i;
                }
                at = p;
            }
            if (way.reaches) {
                ++reached;
                if (!way.points.empty()) {
                    ASSERT_EQ(way.points.back(), to);
                }
            }
        }
    }
    EXPECT_GT(made, 100);
    EXPECT_GT(ways, 1000);
    EXPECT_GT(reached, 100);
}

TEST(walkable, a_polygons_rows_are_found_from_its_edges_as_its_points_are) {
    // (Random polygons, each row's runs held to the units whose middles are inside, asked one by
    // one; a middle on an edge may go either way.)
    std::mt19937 random(7);
    const auto pick = [&](int low, int high) {
        return std::uniform_int_distribution<int>(low, high)(random);
    };
    int rows = 0;
    for (int round = 0; round < 300; ++round) {
        std::vector<walk_point> corners;
        for (int i = pick(3, 9); i > 0; --i)
            corners.emplace_back(pick(-20, 20), pick(-20, 20));
        if (!room::polygon_fault(corners).empty())
            continue;
        for (int y = -21; y <= 21; ++y) {
            const auto runs = room::polygon_row(corners, y);
            ++rows;
            for (int x = -22; x <= 22; ++x) {
                const bool in_run = std::ranges::any_of(
                    runs, [x](const auto& run) { return x >= run.first && x < run.second; });
                const std::int64_t x2 = 2 * x + 1, y2 = 2 * y + 1;
                const bool holds = room::polygon_holds(corners, x2, y2);
                if (in_run != holds) {
                    // (Only where the middle lies on an edge.)
                    bool on_edge = false;
                    for (std::size_t i = 0, j = corners.size() - 1; i < corners.size(); j = i++) {
                        const std::int64_t ax = 2 * corners[j].first, ay = 2 * corners[j].second;
                        const std::int64_t bx = 2 * corners[i].first, by = 2 * corners[i].second;
                        if ((bx - ax) * (y2 - ay) - (by - ay) * (x2 - ax) == 0 &&
                            std::min(ax, bx) <= x2 && x2 <= std::max(ax, bx) &&
                            std::min(ay, by) <= y2 && y2 <= std::max(ay, by))
                            on_edge = true;
                    }
                    ASSERT_TRUE(on_edge) << "round " << round << " at " << x << ", " << y;
                }
            }
        }
    }
    EXPECT_GT(rows, 1000);
}

// ---- actors -------------------------------------------------------------------------------------

namespace {

/// A costume of 4 x 4 frames, its origin at (2, 3), its head at (2, 0): stand, walk and talk the
/// four straight ways (east mirrored for west), and, with `diagonals`, walk_se and walk_ne
/// (mirrored for sw and nw).
std::shared_ptr<const animation::sprite_sheet> costume(bool diagonals) {
    std::string tags = R"("stand_s": {"from": 0, "to": 0}, "stand_n": {"from": 1, "to": 1},
        "stand_e": {"from": 2, "to": 2, "mirror_as": "stand_w"},
        "walk_s": {"from": 3, "to": 3}, "walk_n": {"from": 4, "to": 4},
        "walk_e": {"from": 5, "to": 5, "mirror_as": "walk_w"},
        "talk_s": {"from": 6, "to": 6}, "talk_e": {"from": 7, "to": 7, "mirror_as": "talk_w"})";
    if (diagonals)
        tags += R"(, "walk_se": {"from": 8, "to": 8, "mirror_as": "walk_sw"},
                   "walk_ne": {"from": 9, "to": 9, "mirror_as": "walk_nw"})";
    std::string frames;
    for (int i = 0; i < 10; ++i)
        frames += (i ? "," : "") + std::string(R"({"cut": [)") + std::to_string(i * 4) +
                  R"(, 0, 4, 4], "origin": [2, 3], "ticks": 5})";
    auto read = supply::read_sprite(R"({"format": 1, "sheet": "c.png", "frames": [)" + frames +
                                        R"(], "tags": {)" + tags +
                                        R"(}, "points": {"head": {"at": [2, 0]}}})",
                                    "sprites/captain.json",
                                    [](const std::string&) -> core::result<content::image> {
                                        content::image i;
                                        i.width = 40, i.height = 4;
                                        i.pixels.assign(160, 9);
                                        i.pal.emplace();
                                        return i;
                                    },
                                    {});
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return std::make_shared<const animation::sprite_sheet>(std::move(*read));
}

/// A room of 200 by 120 on a floor of all of it but a hole (60 to 100 across, 40 to 80 down), with
/// the costumes `captain` (no diagonals) and `mate` (diagonals).
std::unique_ptr<room::director> walking_room(std::optional<room::scale_line> scale = {},
                                             room::camera_record camera = {}) {
    room::room_setup s;
    s.space = {200, 120};
    s.sprite = [plain = costume(false), eight = costume(true)](const std::string& name)
        -> core::result<std::shared_ptr<const animation::sprite_sheet>> {
        if (name == "captain")
            return plain;
        if (name == "mate")
            return eight;
        return core::fail(core::errc::not_found, "sprites/" + name + ".json: no such file");
    };
    auto d = std::make_unique<room::director>(std::move(s));
    room::room_set set;
    set.walks = std::make_shared<const room::walk_map>(
        map_of({{{{0, 0}, {200, 0}, {200, 120}, {0, 120}},
                 {{{60, 40}, {100, 40}, {100, 80}, {60, 80}}}}}));
    set.scale = scale;
    set.camera = camera;
    EXPECT_TRUE(d->take_set(set));
    return d;
}

int actor_in(room::director& d, const std::string& json) {
    auto record = room::read_actor(nlohmann::json::parse(json), "test", "the actor");
    EXPECT_TRUE(record) << (record ? "" : record.error().message);
    auto made = d.add(*record);
    EXPECT_TRUE(made) << (made ? "" : made.error().message);
    return made ? *made : -1;
}

std::string tag_of(const room::director& d, int object) {
    return std::string(d.at(object).figure->tag());
}

} // namespace

TEST(room_actor, an_actor_stands_the_way_it_faces_and_its_costume_must_have_its_tags) {
    auto d = walking_room();
    const int cap = actor_in(*d, R"({"id": "captain", "costume": "captain", "at": [20, 20],
                                     "facing": "w", "player": true})");
    ASSERT_GE(cap, 0);
    EXPECT_TRUE(d->is_actor(cap));
    EXPECT_EQ(d->player(), cap);
    EXPECT_EQ(tag_of(*d, cap), "stand_w");
    EXPECT_TRUE(d->at(cap).figure->body().flipped()) << "west is east mirrored";
    // (A way between two straight ones falls to the one across, where the costume lacks it.)
    d->face(cap, room::facing::ne);
    EXPECT_EQ(tag_of(*d, cap), "stand_e");
    d->face(cap, room::facing::n);
    EXPECT_EQ(tag_of(*d, cap), "stand_n");
    d->face_toward(cap, 20, 100);
    EXPECT_EQ(d->at(cap).faces, room::facing::s);
    // An actor has no states; a second player's actor and a costume without the tags are refused.
    EXPECT_FALSE(d->set_state(cap, "idle"));
    auto second = room::read_actor(
        nlohmann::json::parse(R"({"id": "b", "costume": "captain", "player": true})"), "t", "a");
    ASSERT_TRUE(second);
    const auto refused = d->add(*second);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("the room has a player's actor already"),
              std::string::npos);
    room::room_setup s;
    s.sprite =
        [](const std::string&) -> core::result<std::shared_ptr<const animation::sprite_sheet>> {
        auto read = supply::read_sprite(
            R"({"format": 1, "sheet": "c.png", "frames": [{"cut": [0, 0, 4, 4], "ticks": 1}],
                "tags": {"stand_s": {"from": 0, "to": 0}, "walk_e": {"from": 0, "to": 0}}})",
            "sprites/x.json",
            [](const std::string&) -> core::result<content::image> {
                content::image i;
                i.width = 4, i.height = 4;
                i.pixels.assign(16, 1);
                i.pal.emplace();
                return i;
            },
            {});
        if (!read)
            return std::unexpected(read.error());
        return std::make_shared<const animation::sprite_sheet>(std::move(*read));
    };
    room::director bare(std::move(s));
    auto thin = room::read_actor(nlohmann::json::parse(R"({"id": "c", "costume": "x"})"), "t", "a");
    ASSERT_TRUE(thin);
    const auto lacking = bare.add(*thin);
    ASSERT_FALSE(lacking);
    EXPECT_NE(lacking.error().message.find(
                  "its costume 'x' has not the tags stand_n, stand_e, stand_w, walk_s, walk_n, "
                  "walk_w"),
              std::string::npos)
        << lacking.error().message;
}

TEST(room_actor, the_way_to_face_is_of_four_or_eight_in_whole_numbers) {
    using room::facing;
    using room::facing_toward;
    EXPECT_EQ(facing_toward(10, 0, false, facing::n), facing::e);
    EXPECT_EQ(facing_toward(-10, 3, false, facing::n), facing::w);
    EXPECT_EQ(facing_toward(3, 10, false, facing::n), facing::s);
    EXPECT_EQ(facing_toward(5, 5, false, facing::n), facing::e) << "a tie goes across";
    EXPECT_EQ(facing_toward(0, 0, false, facing::nw), facing::nw);
    EXPECT_EQ(facing_toward(5, 5, true, facing::n), facing::se);
    EXPECT_EQ(facing_toward(-5, -5, true, facing::n), facing::nw);
    EXPECT_EQ(facing_toward(1000, 414, true, facing::n), facing::e);
    EXPECT_EQ(facing_toward(1000, 415, true, facing::n), facing::se);
    EXPECT_EQ(facing_toward(-414, 1000, true, facing::n), facing::s);
}

TEST(room_actor, a_walk_goes_its_speed_a_tick_round_the_hole_and_ends_at_its_place) {
    auto d = walking_room();
    // (70 units a second: 256 256ths, one unit, a tick.)
    const int cap = actor_in(*d, R"({"id": "captain", "costume": "captain", "at": [40, 60],
                                     "speed": 70})");
    auto walk = d->walk(cap, 120, 60, true);
    ASSERT_TRUE(walk) << walk.error().message;
    EXPECT_TRUE(d->moving(cap));
    EXPECT_TRUE(d->walk_up(*walk));
    // Round the hole by its corners (60, 40) and (100, 40): first up and to the right, then
    // across, then down to the place.
    EXPECT_EQ(d->at(cap).path, (std::vector<walk_point>{{60, 40}, {100, 40}, {120, 60}}));
    EXPECT_EQ(d->at(cap).faces, room::facing::e) << "of four ways: across, a tie";
    EXPECT_EQ(tag_of(*d, cap), "walk_e");
    d->step();
    EXPECT_EQ(d->at(cap).fx, 40 * 256 + 181) << "a unit along the line to (60, 40), cut to zero";
    EXPECT_EQ(d->at(cap).fy, 60 * 256 - 181);
    // (The way is 28.28 + 40 + 28.28 units: it arrives in its 97th tick.)
    int ticks = 1;
    while (d->moving(cap) && ticks < 200) {
        d->step();
        ++ticks;
    }
    EXPECT_EQ(ticks, 97);
    EXPECT_EQ(d->at(cap).record.x, 120);
    EXPECT_EQ(d->at(cap).record.y, 60);
    EXPECT_EQ(d->take_walk_end(*walk), room::walk_end::arrived);
    EXPECT_FALSE(d->take_walk_end(*walk)) << "taken once";
    EXPECT_EQ(tag_of(*d, cap), "stand_e");
    // The same walk again is the same at every tick: two rooms side by side.
    auto a = walking_room(), b = walking_room();
    const int ca = actor_in(*a, R"({"id": "c", "costume": "mate", "at": [10, 110], "speed": 123})");
    const int cb = actor_in(*b, R"({"id": "c", "costume": "mate", "at": [10, 110], "speed": 123})");
    ASSERT_TRUE(a->walk(ca, 190, 5, false));
    ASSERT_TRUE(b->walk(cb, 190, 5, false));
    for (int t = 0; t < 300; ++t) {
        a->step();
        b->step();
        ASSERT_EQ(a->at(ca).fx, b->at(cb).fx);
        ASSERT_EQ(a->at(ca).fy, b->at(cb).fy);
        ASSERT_EQ(tag_of(*a, ca), tag_of(*b, cb));
    }
    EXPECT_FALSE(a->moving(ca));
    EXPECT_EQ(a->at(ca).record.x, 190);
    EXPECT_EQ(a->at(ca).record.y, 5);
}

TEST(walkable, a_way_goes_round_the_ground_others_keep_and_not_through_it) {
    const auto m = square_with_hole();
    room::walk_work work;
    const std::vector<std::vector<walk_point>> post{{{40, 5}, {60, 5}, {60, 25}, {40, 25}}};
    EXPECT_FALSE(room::clear_of(post, {10, 15}, {90, 15}));
    EXPECT_TRUE(room::clear_of(post, {10, 5}, {90, 5})) << "along its edge";
    EXPECT_TRUE(room::clear_of(post, {40, 5}, {40, 25})) << "along its side";
    EXPECT_FALSE(room::clear_of(post, {40, 5}, {60, 25})) << "from corner to corner";
    // Over it (nearer than between it and the hole's edge, where both ways are as open).
    const auto round = m.find({10, 10}, {90, 10}, work, post);
    EXPECT_TRUE(round.reaches);
    EXPECT_EQ(round.points, (std::vector<walk_point>{{40, 5}, {60, 5}, {90, 10}}));
    // A place in it: as near as the way comes.
    const auto near = m.find({10, 10}, {45, 15}, work, post);
    EXPECT_FALSE(near.reaches);
    ASSERT_FALSE(near.points.empty());
    EXPECT_EQ(near.points.back(), (walk_point{40, 5}));
    // One that shuts the way above the hole: round by the other side.
    const std::vector<std::vector<walk_point>> shut{{{40, -10}, {60, -10}, {60, 35}, {40, 35}}};
    const auto other = m.find({10, 10}, {90, 10}, work, shut);
    EXPECT_TRUE(other.reaches);
    for (const auto& p : other.points)
        EXPECT_TRUE(p.second >= 70 || p == (walk_point{90, 10})) << p.first << ", " << p.second;
}

TEST(room_actor, a_walk_goes_round_an_actor_that_keeps_its_ground) {
    // How near (across, or three times down) the two come as the captain walks across under the
    // hole, the mate standing in the way, coming to stand in it, or walking the other way.
    enum class mate { stands, comes, meets };
    for (const bool keeps : {false, true})
        for (const auto way : {mate::stands, mate::comes, mate::meets}) {
            auto d = walking_room();
            const int cap = actor_in(*d, R"({"id": "captain", "costume": "captain",
                                             "at": [10, 100], "speed": 70})");
            const int other = actor_in(*d, R"({"id": "mate", "costume": "mate",
                                               "at": [80, 100], "speed": 70})");
            if (keeps) {
                d->keep_ground(other, 18, 6);
                d->keep_ground(cap, 18, 6);
            }
            if (way != mate::stands)
                d->place(other, way == mate::comes ? 80 : 150, way == mate::comes ? 118 : 100);
            auto walk = d->walk(cap, 150, 100, true);
            ASSERT_TRUE(walk);
            if (way != mate::stands) {
                ASSERT_TRUE(d->walk(other, way == mate::comes ? 80 : 10, 100, false));
            }
            bool through = false;
            int ticks = 0;
            for (; ticks < 400 && d->moving(cap); ++ticks) {
                d->step();
                const auto& a = d->at(cap).record;
                const auto& b = d->at(other).record;
                through |= std::abs(a.x - b.x) < 12 && std::abs(a.y - b.y) < 4;
            }
            EXPECT_EQ(through, !keeps) << static_cast<int>(way);
            EXPECT_LT(ticks, 200) << static_cast<int>(way);
            EXPECT_EQ(d->take_walk_end(*walk), room::walk_end::arrived) << static_cast<int>(way);
        }
    // An actor put inside the ground walks out of it, and one hidden keeps none.
    auto d = walking_room();
    const int cap =
        actor_in(*d, R"({"id": "c", "costume": "captain", "at": [84, 101], "speed": 70})");
    const int other = actor_in(*d, R"({"id": "m", "costume": "mate", "at": [80, 100]})");
    d->keep_ground(other, 18, 6);
    ASSERT_TRUE(d->walk(cap, 150, 100, false));
    for (int k = 0; k < 200 && d->moving(cap); ++k)
        d->step();
    EXPECT_EQ(d->at(cap).record.x, 150);
    d->show(other, false);
    ASSERT_TRUE(d->walk(cap, 10, 100, false));
    EXPECT_EQ(d->at(cap).path.size(), 1u);
}

TEST(room_actor,
     the_keys_walk_an_actor_its_speed_along_walls_and_never_round_what_stands_before_it) {
    auto d = walking_room();
    const int cap = actor_in(*d, R"({"id": "captain", "costume": "captain", "at": [10, 60],
                                     "speed": 70})");
    const auto hold = [&](int across, int down, int ticks) {
        for (int t = 0; t < ticks; ++t) {
            d->steer(cap, across, down);
            d->step();
        }
    };
    const auto place = [&] { return walk_point{d->at(cap).record.x, d->at(cap).record.y}; };
    // (A unit a tick, one walk of one tag however long it is held; it stands as it is let go.)
    hold(1, 0, 1);
    const auto walk = d->at(cap).walk;
    const auto begun = d->at(cap).ends;
    hold(1, 0, 19);
    EXPECT_EQ(place(), (walk_point{30, 60}));
    EXPECT_EQ(d->at(cap).walk, walk);
    EXPECT_EQ(d->at(cap).ends, begun) << "its steps are not begun again at every tick";
    d->steer(cap, 0, 0);
    EXPECT_FALSE(d->moving(cap));
    EXPECT_EQ(tag_of(*d, cap), "stand_e");
    // At the hole's side it stands, facing it, and is not led round to the other side.
    hold(1, 0, 60);
    EXPECT_NEAR(place().first, 60, 1);
    EXPECT_EQ(place().second, 60);
    EXPECT_FALSE(d->moving(cap));
    EXPECT_EQ(d->at(cap).faces, room::facing::e);
    // Aslant at the hole's side, it goes up along it.
    hold(1, -1, 10);
    EXPECT_NEAR(place().first, 60, 1);
    EXPECT_LT(place().second, 57);
    EXPECT_EQ(tag_of(*d, cap), "walk_n");
    // A walk to act on something is not stopped by keys that nobody holds.
    ASSERT_TRUE(d->walk(cap, 10, 10, true));
    d->steer(cap, 0, 0);
    EXPECT_TRUE(d->moving(cap));
}

TEST(room_actor, a_costume_with_the_ways_between_walks_them_and_one_without_does_not) {
    auto d = walking_room();
    const int mate = actor_in(*d, R"({"id": "mate", "costume": "mate", "at": [10, 10]})");
    const int cap = actor_in(*d, R"({"id": "captain", "costume": "captain", "at": [110, 10]})");
    ASSERT_TRUE(d->walk(mate, 40, 30, false));
    ASSERT_TRUE(d->walk(cap, 140, 30, false));
    EXPECT_EQ(d->at(mate).faces, room::facing::se);
    EXPECT_EQ(tag_of(*d, mate), "walk_se");
    EXPECT_EQ(d->at(cap).faces, room::facing::e);
    EXPECT_EQ(tag_of(*d, cap), "walk_e");
    ASSERT_TRUE(d->walk(mate, 0, 0, false));
    EXPECT_EQ(tag_of(*d, mate), "walk_nw") << "back up and to the left";
}

TEST(room_actor, a_walk_is_stopped_by_another_by_stop_and_by_a_place_and_out_of_reach_falls_short) {
    auto d = walking_room();
    const int cap = actor_in(*d, R"({"id": "captain", "costume": "captain", "at": [10, 10]})");
    const auto first = d->walk(cap, 190, 10, true);
    ASSERT_TRUE(first);
    d->step();
    const auto second = d->walk(cap, 10, 110, true);
    ASSERT_TRUE(second);
    EXPECT_EQ(d->take_walk_end(*first), room::walk_end::stopped);
    d->step();
    d->stop(cap);
    EXPECT_FALSE(d->moving(cap));
    EXPECT_EQ(d->take_walk_end(*second), room::walk_end::stopped);
    EXPECT_EQ(tag_of(*d, cap), "stand_s");
    const auto third = d->walk(cap, 190, 110, true);
    ASSERT_TRUE(third);
    d->place(cap, 5, 5);
    EXPECT_EQ(d->take_walk_end(*third), room::walk_end::stopped);
    EXPECT_EQ(d->at(cap).fx, 5 * 256);
    // A place in the hole: its nearest point on the hole's edge, short of it.
    const auto short_walk = d->walk(cap, 80, 45, true);
    ASSERT_TRUE(short_walk);
    for (int t = 0; t < 400 && d->moving(cap); ++t)
        d->step();
    EXPECT_EQ(d->take_walk_end(*short_walk), room::walk_end::short_of);
    EXPECT_EQ(d->at(cap).record.x, 80);
    EXPECT_EQ(d->at(cap).record.y, 40);
    // An object is no actor, and a room without walkable areas walks no one.
    room::room_setup s;
    s.sprite = [c = costume(false)](const std::string&)
        -> core::result<std::shared_ptr<const animation::sprite_sheet>> { return c; };
    room::director flat(std::move(s));
    const int lone = actor_in(flat, R"({"id": "c", "costume": "captain"})");
    const auto none = flat.walk(lone, 1, 1, false);
    ASSERT_FALSE(none);
    EXPECT_NE(none.error().message.find("no walkable areas"), std::string::npos);
}

TEST(room_actor, a_walk_of_a_256th_a_tick_ends_whatever_its_way) {
    // (1 unit a second at 66 percent, and 3 at 10 percent: a step of one 256th a tick, which cut
    // along both ways to nothing on a line not straight across or down.)
    for (const auto& [speed, percent] : {std::pair{1, 66}, std::pair{3, 10}, std::pair{1, 1}}) {
        auto d = walking_room(room::scale_line{0, percent, 120, percent});
        const int cap = actor_in(*d, R"({"id": "c", "costume": "captain", "at": [10, 10],
                                         "speed": )" +
                                         std::to_string(speed) + "}");
        EXPECT_EQ(d->scale_of(cap), percent);
        for (const auto& [x, y] : {walk_point{20, 15}, walk_point{12, 13}, walk_point{5, 4},
                                   walk_point{11, 10}, walk_point{10, 12}}) {
            const auto from = d->at(cap).record;
            ASSERT_TRUE(d->walk(cap, x, y, false));
            // (At most a 256th of a unit each way a tick: no more ticks than 256ths across and
            // down together.)
            const std::int64_t most = 256 * (std::abs(x - from.x) + std::abs(y - from.y)) + 2;
            std::int64_t ticks = 0;
            while (d->moving(cap) && ticks <= most) {
                d->step();
                ++ticks;
            }
            ASSERT_FALSE(d->moving(cap)) << speed << " at " << percent << "% to " << x << ", " << y;
            EXPECT_EQ(d->at(cap).record.x, x);
            EXPECT_EQ(d->at(cap).record.y, y);
        }
    }
}

TEST(room_actor, the_work_of_the_ways_found_in_a_tick_is_held_to_its_ceiling) {
    // (A room whose ceiling of work a tick is lowered: the walk past it is refused, naming it,
    // the walk it was on going on; at the next tick the work is counted from nothing.)
    room::room_setup s;
    s.space = {200, 120};
    s.walk_work = 400;
    s.sprite = [c = costume(false)](const std::string&)
        -> core::result<std::shared_ptr<const animation::sprite_sheet>> { return c; };
    room::director d(std::move(s));
    room::room_set set;
    set.walks = std::make_shared<const room::walk_map>(square_with_hole());
    ASSERT_TRUE(d.take_set(set));
    const int cap = actor_in(d, R"({"id": "captain", "costume": "captain", "at": [10, 50]})");
    ASSERT_TRUE(d.walk(cap, 10, 60, false)) << "a short straight walk";
    std::optional<std::string> why;
    for (int i = 0; i < 10 && !why; ++i)
        if (auto walk = d.walk(cap, 90, 50, false); !walk)
            why = walk.error().message;
    ASSERT_TRUE(why);
    EXPECT_NE(why->find("the ways asked for in this tick would take more than 400 edge tests to "
                        "find (a technical ceiling)"),
              std::string::npos)
        << *why;
    EXPECT_TRUE(d.moving(cap)) << "the walk it was on goes on";
    d.step();
    EXPECT_TRUE(d.walk(cap, 10, 60, false));
}

TEST(room_actor, walks_asked_for_in_a_tick_are_held_to_their_ceiling) {
    auto d = walking_room();
    const int cap = actor_in(*d, R"({"id": "captain", "costume": "captain", "at": [10, 10]})");
    for (int i = 0; i < room::walk_ceilings::paths; ++i)
        ASSERT_TRUE(d->walk(cap, 20 + i, 20, false));
    const auto past = d->walk(cap, 10, 10, false);
    ASSERT_FALSE(past);
    EXPECT_NE(past.error().message.find("more than 16 walks asked for in one tick (a technical "
                                        "ceiling)"),
              std::string::npos);
    d->step();
    EXPECT_TRUE(d->walk(cap, 10, 10, false)) << "a new tick";
}

TEST(room_actor, a_costume_with_turning_tags_turns_through_them_and_one_without_at_once) {
    // The captain's costume with two frames of 3 ticks for each quarter turn on the east's side,
    // mirrored for the west's.
    auto turning = std::make_shared<animation::sprite_sheet>(*costume(false));
    const int first = static_cast<int>(turning->frames.size());
    for (int k = 0; k < 8; ++k) {
        turning->frames.push_back(turning->frames.front());
        turning->frames.back().ticks = 3;
    }
    const std::pair<const char*, const char*> quarters[] = {{"turn_s_e", "turn_s_w"},
                                                            {"turn_e_s", "turn_w_s"},
                                                            {"turn_e_n", "turn_w_n"},
                                                            {"turn_n_e", "turn_n_w"}};
    int from = first;
    for (const auto& [east, west] : quarters) {
        animation::sprite_tag tag;
        tag.from = from, tag.to = from + 1;
        tag.name = east;
        turning->tags.push_back(tag);
        tag.name = west;
        tag.mirrored = true;
        turning->tags.push_back(tag);
        from += 2;
    }
    std::ranges::sort(turning->tags, {}, &animation::sprite_tag::name);
    room::room_setup s;
    s.space = {200, 120};
    s.sprite = [turning](const std::string&)
        -> core::result<std::shared_ptr<const animation::sprite_sheet>> { return turning; };
    room::director d(std::move(s));
    room::room_set set;
    set.walks = std::make_shared<const room::walk_map>(
        map_of({{{{0, 0}, {200, 0}, {200, 120}, {0, 120}}, {}}}));
    ASSERT_TRUE(d.take_set(set));
    const int cap =
        actor_in(d, R"({"id": "captain", "costume": "captain", "at": [40, 60], "speed": 70})");
    EXPECT_EQ(tag_of(d, cap), "stand_s");
    const auto after = [&](int ticks) {
        for (int k = 0; k < ticks; ++k)
            d.step();
        return tag_of(d, cap);
    };
    // A quarter turn is six ticks, on the spot, and then it walks.
    ASSERT_TRUE(d.walk(cap, 60, 60, false));
    EXPECT_EQ(d.at(cap).faces, room::facing::e);
    EXPECT_EQ(tag_of(d, cap), "turn_s_e");
    EXPECT_EQ(after(5), "turn_s_e");
    EXPECT_EQ(d.at(cap).record.x, 40);
    EXPECT_EQ(after(1), "walk_e");
    EXPECT_EQ(after(1), "walk_e");
    EXPECT_EQ(d.at(cap).record.x, 41);
    EXPECT_EQ(after(19), "stand_e");
    EXPECT_EQ(d.at(cap).record.x, 60);
    // Half round by the front, and another way asked for in the middle: from where it has come.
    d.face(cap, room::facing::w);
    EXPECT_EQ(tag_of(d, cap), "turn_e_s");
    EXPECT_EQ(after(6), "turn_s_w");
    d.face(cap, room::facing::n);
    EXPECT_EQ(after(5), "turn_s_w");
    EXPECT_EQ(after(1), "turn_w_n");
    EXPECT_EQ(after(6), "stand_n");
    // Turned back while it turns: round again.
    d.face(cap, room::facing::e);
    d.face(cap, room::facing::n);
    EXPECT_EQ(after(6), "turn_e_n");
    EXPECT_EQ(after(6), "stand_n");
    // Words begun as it turns are talked when it has come round, and a played tag ends the turn.
    d.face(cap, room::facing::e);
    room::line words;
    words.object = cap;
    words.text = "Aye.";
    words.tag = d.costume_tag(cap, "talk");
    words.talk_until = d.tick() + 20;
    words.until = d.tick() + 30;
    ASSERT_TRUE(d.say(words));
    EXPECT_EQ(tag_of(d, cap), "turn_n_e");
    EXPECT_EQ(after(6), "talk_e");
    EXPECT_EQ(after(14), "stand_e");
    d.face(cap, room::facing::s);
    ASSERT_TRUE(d.play(cap, "talk_s"));
    EXPECT_EQ(after(12), "talk_s");
    // A hidden actor turns at once, as one without the tags does (the tests above).
    d.show(cap, false);
    ASSERT_TRUE(d.play(cap, "stand_s"));
    d.face(cap, room::facing::e);
    EXPECT_EQ(tag_of(d, cap), "stand_e");
}

TEST(room_actor, an_actor_talks_the_way_it_faces_then_stands_again) {
    auto d = walking_room();
    const int cap = actor_in(*d, R"({"id": "captain", "costume": "captain", "at": [20, 20],
                                     "facing": "e"})");
    EXPECT_EQ(d->costume_tag(cap, "talk"), "talk_e");
    room::line said;
    said.object = cap;
    said.text = "Ten a pull.";
    said.tag = d->costume_tag(cap, "talk");
    said.until = d->tick() + 20;
    said.talk_until = d->tick() + 10;
    ASSERT_TRUE(d->say(said));
    EXPECT_EQ(tag_of(*d, cap), "talk_e");
    // (Turned as it talks: it talks the new way.)
    d->face(cap, room::facing::w);
    EXPECT_EQ(tag_of(*d, cap), "talk_w");
    for (int t = 0; t < 10; ++t)
        d->step();
    EXPECT_EQ(tag_of(*d, cap), "stand_w");
    // (Its words stand over its head: the point (2, 0) of its frame, from its origin (2, 3).)
    EXPECT_EQ(d->speaker_place(cap), (std::pair{20, 17}));
}

TEST(room_actor, an_actor_is_scaled_by_where_it_stands_and_walks_slower_so) {
    // (50 percent at the top, 150 at the bottom.)
    auto d = walking_room(room::scale_line{0, 50, 120, 150});
    const int far = actor_in(*d, R"({"id": "far", "costume": "captain", "at": [10, 0],
                                     "speed": 70})");
    const int near = actor_in(*d, R"({"id": "near", "costume": "captain", "at": [10, 120],
                                      "speed": 70})");
    const int still = actor_in(*d, R"({"id": "fixed", "costume": "captain", "at": [10, 60],
                                       "scaled": false})");
    EXPECT_EQ(d->scale_of(far), 50);
    EXPECT_EQ(d->scale_of(near), 150);
    EXPECT_EQ(d->scale_of(still), 100);
    EXPECT_EQ((room::scale_line{0, 50, 120, 150}.at(61)), 100) << "rounded down";
    // Its frame as drawn (4 by 4, its origin at (2, 3)): half as big, and half again as big.
    EXPECT_EQ(d->bounds(far), (render::rect{9, -2, 2, 2}));
    EXPECT_EQ(d->bounds(near), (render::rect{7, 115, 6, 6}));
    EXPECT_EQ(d->speaker_place(near), (std::pair{10, 120 - 5}));
    // An object is as large everywhere, unless it says it is scaled: then as an actor is.
    for (const bool scaled : {false, true}) {
        const auto crate = room::read_object({{"id", scaled ? "scaled" : "plain"},
                                              {"sprite", "captain"},
                                              {"tag", "stand_s"},
                                              {"name", "a crate"},
                                              {"at", {60, 0}},
                                              {"scaled", scaled}},
                                             "t", "o");
        ASSERT_TRUE(crate) << crate.error().message;
        const auto put = d->add(*crate);
        ASSERT_TRUE(put) << put.error().message;
        EXPECT_EQ(d->bounds(*put)->w, scaled ? 2 : 4);
        d->place(*put, 60, 120);
        EXPECT_EQ(d->bounds(*put)->w, scaled ? 6 : 4);
        EXPECT_EQ(d->hits(*put, 62, 118), scaled) << "pointed at as it is drawn";
    }
    // A step a tick: half a unit far off, a unit and a half near.
    ASSERT_TRUE(d->walk(far, 100, 0, false));
    ASSERT_TRUE(d->walk(near, 100, 120, false));
    d->step();
    EXPECT_EQ(d->at(far).fx, 10 * 256 + 128);
    EXPECT_EQ(d->at(near).fx, 10 * 256 + 384);
}

TEST(room_actor, a_sprite_walks_as_fast_on_the_picture_where_models_walk_on_the_floor) {
    room::camera_record camera;
    camera.down = 20, camera.floor_walks = true;
    for (const bool floor : {false, true}) {
        auto d = walking_room({}, floor ? camera : room::camera_record{});
        const int captain = actor_in(*d, R"({"id": "c", "costume": "captain", "at": [10, 10],
                                             "speed": 70})");
        ASSERT_TRUE(d->walk(captain, 10, 100, false));
        d->step();
        EXPECT_EQ(d->at(captain).fy, 11 * 256);
    }
}

TEST(room_actor, actors_objects_and_walk_behinds_are_drawn_by_their_baselines) {
    room::room_setup s;
    s.space = {100, 100};
    s.sprite = [c = costume(false)](const std::string&)
        -> core::result<std::shared_ptr<const animation::sprite_sheet>> { return c; };
    room::director d(std::move(s));
    room::room_set set;
    set.walk_behinds.push_back({{{0, 0}, {10, 0}, {10, 10}}, 50});
    auto table = room::read_object(
        nlohmann::json::parse(R"({"id": "table", "sprite": "c", "tag": "stand_s", "at": [40, 30],
                                  "baseline": 70})"),
        "t", "o");
    ASSERT_TRUE(table);
    set.objects.push_back(*table);
    ASSERT_TRUE(d.take_set(set));
    const int cap = actor_in(d, R"({"id": "captain", "costume": "c", "at": [40, 40]})");
    const auto order = [&] {
        std::string out;
        for (const auto& item : d.draw_list())
            out += item.behind >= 0 ? "behind " : d.at(item.object).record.id + " ";
        return out;
    };
    // (Its feet at 40: behind the walk-behind (50) and the table (70, its baseline, not its 30).)
    EXPECT_EQ(order(), "captain behind table ");
    d.place(cap, 40, 60);
    EXPECT_EQ(order(), "behind captain table ");
    d.place(cap, 40, 50);
    EXPECT_EQ(order(), "captain behind table ") << "a walk-behind over what stands at its baseline";
    d.place(cap, 40, 90);
    EXPECT_EQ(order(), "behind table captain ");
}

// ---- the set file -------------------------------------------------------------------------------

TEST(room_set_walking, walking_needs_format_2_and_what_is_wrong_is_refused_naming_the_place) {
    const auto refusal = [](const std::string& text) {
        const auto read = room::read_set(text, "rooms/test.json");
        return read ? std::string() : read.error().message;
    };
    const std::string floor =
        R"("walkable": [{"outline": [[0, 0], [100, 0], [100, 100], [0, 100]]}])";
    EXPECT_EQ(refusal(R"({"format": 2, )" + floor + "}"), "");
    for (const auto& [text, want] : std::vector<std::pair<std::string, std::string>>{
             {R"({"format": 1, )" + floor + "}",
              "'walkable' came with the set file's format 2: say \"format\": 2"},
             {R"({"format": 1, "objects": [{"id": "a", "name": "A", "area": {"box": [0, 0, 1, 1]},
                 "walk_to": [1, 1]}]})",
              "objects[0] (a): 'walk_to' came with the set file's format 2"},
             {R"({"format": 1, "actors": []})", "'actors' came with the set file's format 2"},
             {R"({"format": 2, "walkable": []})", "'walkable' must be a list of one or more"},
             {R"({"format": 2, "walkable": [{"holes": []}]})", "walkable[0]: 'outline' is needed"},
             {R"({"format": 2, "walkable": [{"outline": [[0, 0], [1, 1]]}]})",
              "walkable[0].outline: must be a list of 3 to 256 corners"},
             {R"({"format": 2, "walkable": [{"outline": [[0, 0], [9, 9], [9, 0], [0, 15]]}]})",
              "walkable[0].outline: has edges that cross or touch"},
             {R"({"format": 2, "walkable": [{"outline": [[0, 0], [9, 0], [0, 9]],
                 "holes": [[[1, 1], [50, 1], [1, 50]]]}]})",
              "walkable[0].holes[0]: is not inside the area's outline"},
             {R"({"format": 2, "walkable": [{"outline": [[0, 0], [70000, 0], [0, 9]]}]})",
              "walkable[0].outline[1]: a corner must be two whole numbers from -65536 to 65536"},
             {R"({"format": 2, "scale": {"far": [100, 90], "near": [50, 110]}})",
              "'scale' must be {\"far\": [y, percent], \"near\": [y, percent]}"},
             {R"({"format": 2, "scale": {"far": [0, 0], "near": [50, 110]}})",
              "each percent from 1"},
             {R"({"format": 2, "walk_behinds": [{"poly": [[0, 0], [9, 0], [0, 9]]}]})",
              "walk_behinds[0]: 'baseline' is needed"},
             {R"({"format": 2, "walk_behinds": [{"poly": [[0, 0], [9, 9], [9, 0], [0, 15]],
                 "baseline": 3}]})",
              "walk_behinds[0].poly: has edges that cross"},
             {R"({"format": 2, "walk_behinds": [{"poly": [[0, 0], [5000, 0], [0, 5000]],
                 "baseline": 3}]})",
              "walk_behinds[0].poly: the boxes about the walk-behinds come to more than 16777216 "
              "units all told (a technical ceiling)"},
             {R"({"format": 2, "actors": [{"id": "a"}]})", "actors[0] (a): 'costume' is needed"},
             {R"({"format": 2, "actors": [{"id": "a", "costume": "c", "facing": "up"}]})",
              "'facing' must be one of \"s\", \"sw\""},
             {R"({"format": 2, "actors": [{"id": "a", "costume": "c", "speed": 0}]})",
              "'speed' must be a whole number from 1 to 65536"},
             {R"({"format": 2, "actors": [{"id": "a", "costume": "c", "player": true},
                 {"id": "b", "costume": "c", "player": true}]})",
              "actors[1] (b): a room has one player's actor at the most"},
             {R"({"format": 2, "objects": [{"id": "a", "name": "A", "area": {"box": [0, 0, 1, 1]}}],
                 "actors": [{"id": "a", "costume": "c"}]})",
              "actors[0]: there is an object or an actor with the id 'a' already"},
             {R"({"format": 2, "actors": [{"id": "a", "costume": "c", "walk_to": [1, 1]}]})",
              "there is nothing called 'walk_to'"}}) {
        const auto said = refusal(text);
        EXPECT_NE(said.find("rooms/test.json: "), std::string::npos) << text;
        EXPECT_NE(said.find(want), std::string::npos) << text << "\nsaid: " << said;
    }
}

// ---- the captain in the lamp wheel's room -------------------------------------------------------

namespace {

std::pair<int, int> pixels_of(int x, int y) {
    return {x * 2, y * 2};
}

/// A pack (small-trade, or a copy) played as the launcher plays it, by the recording `recording`
/// of small-trade's to its tick `until`, with the seed it says.
struct walk_run {
    long_ebb_tests::long_ebb_run run;
    std::optional<headless_run> walk;
    std::string failure;
    walk_run(const std::string& name, const fs::path& pack, const std::string& recording,
             std::optional<std::uint64_t> until = std::nullopt)
        : run(test_files::temp_root() / ("room_walk_saves_" + name), pack.string()) {
        const auto file = example / "recordings" / recording;
        auto played = input::parse_recording(text_of(file), file.string());
        EXPECT_TRUE(played) << played.error().message;
        if (!played)
            return;
        if (until) {
            std::erase_if(played->steps,
                          [&](const input::recorded_step& s) { return s.tick >= *until; });
            played->end = *until;
        }
        run.request.intro = played->intro;
        EXPECT_TRUE(run.start());
        if (!run.session)
            return;
        run.game->set_room_done([this](const room::screen& s) { failure = s.failure(); });
        run.host->random().seed(played->seed);
        walk.emplace(*run.session, [this] { return run.game->state_hash(); });
        EXPECT_TRUE(walk->play(*played));
    }
    room::screen* room() const {
        return run.session ? dynamic_cast<room::screen*>(run.session->screens().top()) : nullptr;
    }
    std::int64_t variable(const std::string& name) const {
        auto* vars = run.game->mod_variables();
        const auto at = vars ? vars->find(name) : decltype(vars->end()){};
        return vars && at != vars->end() ? at->second : 0;
    }
    void point(int x, int y) {
        const auto [px, py] = pixels_of(x, y);
        walk->feed({input::input_event::kind::pointer, {}, false, px - 2, py - 2});
        walk->run_ticks(1);
        walk->feed({input::input_event::kind::pointer, {}, false, px, py});
        walk->run_ticks(1);
    }
    void click() {
        walk->feed(long_ebb_tests::key("mouse:left", true));
        walk->feed(long_ebb_tests::key("mouse:left", false));
        walk->run_ticks(2);
    }
    /// Runs until `done`, `ticks` at the most.
    template <typename done_t> bool until_done(done_t done, int ticks = 1000) {
        for (int t = 0; t < ticks && !done(); ++t)
            if (!walk->run_ticks(1))
                return false;
        return done();
    }
};

} // namespace

TEST(room_walk_screen, a_click_on_the_floor_walks_the_captain_round_the_wheels_foot) {
    // (The recording to the tick before its first click in the room: entered, the captain at the
    // wheel's lever.)
    walk_run w("floor", example, "walk.input", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr) << w.walk->screen_name();
    auto& d = room->room();
    const int cap = d.find("captain");
    ASSERT_GE(cap, 0);
    EXPECT_EQ(d.player(), cap);
    EXPECT_EQ(d.at(cap).record.x, 404);
    EXPECT_EQ(d.at(cap).record.y, 312);
    EXPECT_EQ(d.at(cap).faces, room::facing::w);
    EXPECT_FALSE(d.pointable(cap)) << "no name: not pointed at";
    // A click on the floor at the left, behind the line of the wheel's front: the way bends at
    // the corner of the floor before the wheel.
    w.point(200, 294);
    EXPECT_EQ(room->pointed(), -1);
    w.click();
    ASSERT_TRUE(d.moving(cap));
    EXPECT_EQ(d.at(cap).path.front(), (walk_point{254, 306}));
    EXPECT_EQ(d.at(cap).path.back(), (walk_point{200, 294}));
    EXPECT_EQ(d.at(cap).faces, room::facing::w);
    EXPECT_EQ(std::string(d.at(cap).figure->tag()), "walk_w");
    // In front of the wheel's foot it is drawn over the wheel.
    const auto order = d.draw_order();
    const auto at_of = [&](int i) { return std::ranges::find(order, i) - order.begin(); };
    EXPECT_GT(at_of(cap), at_of(d.find("wheel")));
    ASSERT_TRUE(w.until_done([&] { return !d.moving(cap); }, 400));
    EXPECT_EQ(d.at(cap).record.x, 200);
    EXPECT_EQ(d.at(cap).record.y, 294);
    EXPECT_EQ(std::string(d.at(cap).figure->tag()), "stand_w");
    EXPECT_LT(d.scale_of(cap), 100) << "further back, smaller";
    EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 0);
}

TEST(room_walk_screen, a_click_on_the_wheel_walks_the_captain_to_its_lever_and_then_pulls_it) {
    walk_run w("wheel", example, "walk.input", 480);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr);
    auto& d = room->room();
    const int cap = d.find("captain"), wheel = d.find("wheel");
    ASSERT_EQ(d.at(cap).record.x, 200) << "the recording's walk to the left has ended";
    w.point(325, 269);
    EXPECT_EQ(room->pointed(), wheel);
    w.click();
    // Not pulled yet: the captain walks to the lever first, and nothing blocks meanwhile.
    EXPECT_TRUE(d.moving(cap));
    EXPECT_EQ(room->pending_act(), wheel);
    EXPECT_FALSE(room->blocked());
    EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 0);
    EXPECT_EQ(d.at(wheel).state, "idle");
    ASSERT_TRUE(w.until_done([&] { return w.variable("mod.small-trade.wheel_pulls") == 1; }, 400));
    EXPECT_FALSE(d.moving(cap));
    EXPECT_EQ(d.at(cap).record.x, 404);
    EXPECT_EQ(d.at(cap).record.y, 312);
    EXPECT_EQ(d.at(cap).faces, room::facing::w) << "the wheel's 'facing'";
    EXPECT_EQ(d.at(wheel).state, "spin");
    EXPECT_TRUE(room->blocked());
    EXPECT_EQ(room->pending_act(), -1);
}

TEST(room_walk_screen, a_click_elsewhere_on_the_way_to_the_wheel_goes_there_instead) {
    walk_run w("redirect", example, "walk.input", 480);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr);
    auto& d = room->room();
    const int cap = d.find("captain");
    w.point(325, 269);
    w.click();
    ASSERT_TRUE(w.walk->run_ticks(20));
    w.point(100, 340);
    w.click();
    EXPECT_EQ(room->pending_act(), -1);
    ASSERT_TRUE(w.until_done([&] { return !d.moving(cap); }, 400));
    EXPECT_EQ(d.at(cap).record.x, 100);
    EXPECT_EQ(d.at(cap).record.y, 340);
    ASSERT_TRUE(w.walk->run_ticks(10));
    EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 0) << "the wheel was never acted on";
}

TEST(room_walk_screen, the_keys_walk_the_captain_to_the_window_and_the_captain_talks_facing_south) {
    walk_run w("window", example, "walk.input", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr);
    auto& d = room->room();
    const int cap = d.find("captain"), window = d.find("window");
    // (The pointer rests on the wheel: Tab goes on to the window, and Return acts on it.)
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:tab"));
    EXPECT_EQ(room->pointed(), window);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    EXPECT_EQ(room->pending_act(), window);
    ASSERT_TRUE(w.until_done([&] { return room->blocked(); }, 400));
    EXPECT_EQ(d.at(cap).record.x, 537);
    EXPECT_EQ(d.at(cap).record.y, 294);
    EXPECT_EQ(d.at(cap).faces, room::facing::n) << "looking out";
    EXPECT_EQ(std::string(d.at(cap).figure->tag()), "stand_n");
    ASSERT_TRUE(w.until_done([&] { return !d.lines().empty(); }, 100));
    EXPECT_EQ(d.lines()[0].object, cap);
    EXPECT_EQ(d.at(cap).faces, room::facing::s);
    EXPECT_EQ(std::string(d.at(cap).figure->tag()), "talk_s");
    // (Its words over its head, the point of its costume, at its scale.)
    const auto [hx, hy] = d.speaker_place(cap);
    EXPECT_EQ(hx, 537);
    EXPECT_LT(hy, 294 - 80);
    ASSERT_TRUE(w.until_done([&] { return d.lines().empty(); }, 400));
    ASSERT_TRUE(w.walk->run_ticks(1));
    EXPECT_EQ(std::string(d.at(cap).figure->tag()), "stand_s");
    EXPECT_FALSE(room->blocked());
}

TEST(room_walk_screen, a_hidden_captain_walks_for_no_click_and_the_wheel_is_pulled_where_it_is) {
    walk_run w("hidden", example, "walk.input", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr);
    auto& d = room->room();
    const int cap = d.find("captain");
    d.place(cap, 200, 330);
    d.show(cap, false);
    w.point(100, 340);
    w.click();
    EXPECT_FALSE(d.moving(cap)) << "a click on the floor walks no hidden actor";
    w.point(325, 269);
    w.click();
    EXPECT_FALSE(d.moving(cap));
    EXPECT_EQ(room->pending_act(), -1);
    EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 1) << "pulled at once, where it stands";
    EXPECT_EQ(d.at(cap).record.x, 200);
}

TEST(room_walk_screen, the_walk_plays_the_same_in_every_replay_and_draws_the_same_pictures) {
    std::vector<std::uint64_t> states;
    std::vector<std::vector<std::uint8_t>> pictures;
    std::vector<std::pair<int, int>> places;
    for (int run = 0; run < 2; ++run) {
        walk_run w("again_" + std::to_string(run), example, "walk.input");
        ASSERT_TRUE(w.walk);
        ASSERT_NE(w.room(), nullptr) << w.walk->screen_name();
        states.push_back(w.walk->state_hash());
        pictures.push_back(w.run.session->draw().pixels);
        const auto& d = w.room()->room();
        const auto& cap = d.at(d.find("captain")).record;
        places.emplace_back(cap.x, cap.y);
        EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 1);
    }
    EXPECT_EQ(states[0], states[1]);
    EXPECT_EQ(pictures[0], pictures[1]);
    EXPECT_EQ(places[0], places[1]);
    EXPECT_EQ(places[0], (std::pair{600, 340})) << "the last click's place, on the floor";
}

TEST(room_walk_screen, a_walk_behind_draws_the_backdrop_over_the_captain_standing_behind_it) {
    // (A copy of small-trade with a walk-behind before the wheel's lever: the backdrop from 300 to
    // 340 across and 240 to 330 down, its baseline at 340; the captain put at 320, 320, behind
    // it. Where the walk-behind is, the picture is as with the captain hidden.)
    const fs::path dir = test_files::temp_root() / "room_walk_behind" / "small-trade";
    fs::remove_all(dir);
    fs::create_directories(dir.parent_path());
    fs::copy(example, dir, fs::copy_options::recursive);
    auto set = text_of(dir / "rooms/lamp_wheel.json");
    const std::string scale = R"("scale": {"far": [290, 92], "near": [354, 108]},)";
    const auto at = set.find(scale);
    ASSERT_NE(at, std::string::npos);
    set.insert(at, R"("walk_behinds": [{"poly": [[300, 240], [340, 240], [340, 330], [300, 330]],
                       "baseline": 340}],
    )");
    std::ofstream(dir / "rooms/lamp_wheel.json", std::ios::binary) << set;
    walk_run w("behind", dir, "walk.input", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr) << w.failure;
    auto& d = room->room();
    ASSERT_EQ(d.walk_behinds().size(), 1u);
    const int cap = d.find("captain");
    d.place(cap, 320, 320);
    const auto with = w.run.session->draw();
    d.show(cap, false);
    const auto without = w.run.session->draw();
    ASSERT_EQ(with.width, without.width);
    const int bpp = with.bytes_per_pixel();
    const auto pixel = [&](const content::image& i, int x, int y) {
        const auto at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(i.width) +
                         static_cast<std::size_t>(x)) *
                        static_cast<std::size_t>(bpp);
        return std::vector<std::uint8_t>(i.pixels.begin() + static_cast<std::ptrdiff_t>(at),
                                         i.pixels.begin() + static_cast<std::ptrdiff_t>(at) + bpp);
    };
    int inside_same = 0, outside_differ = 0;
    for (int y = 0; y < with.height; ++y)
        for (int x = 0; x < with.width; ++x) {
            const bool inside = x >= 602 && x < 678 && y >= 482 && y < 658;
            const bool same = pixel(with, x, y) == pixel(without, x, y);
            if (inside) {
                ASSERT_TRUE(same) << x << ", " << y;
                ++inside_same;
            } else if (!same) {
                ++outside_differ;
            }
        }
    EXPECT_GT(inside_same, 10000);
    EXPECT_GT(outside_differ, 100) << "the captain shows above and beside the walk-behind";
    // Standing in front of its baseline, the captain is drawn over it.
    d.show(cap, true);
    d.place(cap, 320, 345);
    const auto in_front = w.run.session->draw();
    int over = 0;
    for (int y = 482; y < 658; ++y)
        for (int x = 602; x < 678; ++x)
            over += pixel(in_front, x, y) != pixel(without, x, y) ? 1 : 0;
    EXPECT_GT(over, 100);
}

// ---- a script's actor ---------------------------------------------------------------------------

namespace {

/// A copy of small-trade whose wheel's room function runs `body` first.
fs::path script_copy(const std::string& name, const std::string& body) {
    const fs::path dir = test_files::temp_root() / ("room_walk_script_" + name) / "small-trade";
    fs::remove_all(dir);
    fs::create_directories(dir.parent_path());
    fs::copy(example, dir, fs::copy_options::recursive);
    auto script = text_of(dir / "scripts/wheel.lua");
    const std::string opening = "ss.room(\"lamp_wheel\", function(r, args)";
    const auto at = script.find(opening);
    EXPECT_NE(at, std::string::npos);
    script.replace(at, opening.size(), "ss.room(\"lamp_wheel\", function(r, args)\n" + body + "\n");
    std::ofstream(dir / "scripts/wheel.lua", std::ios::binary) << script;
    return dir;
}

} // namespace

TEST(room_walk_script, a_click_whose_walk_is_refused_does_nothing) {
    // (A thread that asks for every walk a tick may have, each tick: the player's clicks then
    // find no walk, and do nothing, neither walking nor acting.)
    const auto pack = script_copy(
        "refused", "local mate = r.actor({id = 'mate', costume = 'captain', at = {100, 330}})\n"
                   "r.thread(function(r) while true do\n"
                   "  for i = 1, 16 do mate:walk_to(100 + i, 330, {wait = false}) end\n"
                   "  r.wait(1)\n"
                   "end end)\n");
    walk_run w("refused", pack, "walk.input", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr) << w.failure;
    auto& d = room->room();
    const int cap = d.find("captain");
    w.point(100, 340);
    w.click();
    EXPECT_FALSE(d.moving(cap));
    w.point(325, 269);
    w.click();
    ASSERT_TRUE(w.walk->run_ticks(5));
    EXPECT_FALSE(d.moving(cap));
    EXPECT_EQ(room->pending_act(), -1);
    EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 0) << "not acted on either";
    EXPECT_EQ(w.walk->screen_name(), "room.lamp_wheel") << w.failure;
}

TEST(room_walk_script, a_key_shared_with_the_act_key_leaves_the_walk_it_began_its_act) {
    const auto pack = script_copy("shared_key", "r.on_key('go', function(r)\n"
                                                "  ss.vars.add('heard', 1)\n"
                                                "end)\n");
    std::ofstream(pack / "scripts/wheel.lua", std::ios::binary | std::ios::app)
        << "\nss.register_action('mod.small-trade.go', {'key:return'}, 'room')\n";
    walk_run w("shared_key", pack, "walk.input", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr) << w.failure;
    // (Tab goes on to the window, and Return sends the captain there to act on it.)
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:tab"));
    const auto heard = w.variable("mod.small-trade.heard");
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
    EXPECT_EQ(room->pending_act(), room->room().find("window"));
    EXPECT_EQ(w.variable("mod.small-trade.heard"), heard);
    ASSERT_TRUE(w.until_done([&] { return room->blocked(); }, 400)) << "the window is acted on";
}

TEST(room_walk_script, the_arrows_walk_the_captain_where_the_set_file_gives_them_to_walking) {
    const auto pack = script_copy("arrows", "");
    const auto set = pack / "rooms/lamp_wheel.json";
    auto text = text_of(set);
    const std::string format = "\"format\": 3,";
    ASSERT_NE(text.find(format), std::string::npos);
    text.replace(text.find(format), format.size(), "\"format\": 6, \"arrows\": \"walk\",");
    std::ofstream(set, std::ios::binary) << text;
    walk_run w("arrows", pack, "walk.input", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr) << w.failure;
    auto& d = room->room();
    const int cap = d.find("captain");
    const int was = d.at(cap).record.x;
    const auto press = [&](const char* code, int ticks) {
        w.walk->feed(long_ebb_tests::key(code, true));
        w.walk->run_ticks(ticks);
        w.walk->feed(long_ebb_tests::key(code, false));
        w.walk->run_ticks(1);
    };
    press("key:right", 40);
    EXPECT_GT(d.at(cap).record.x, was + 40);
    EXPECT_FALSE(d.moving(cap)) << "let go, it stands";
    EXPECT_EQ(room->pointed(), -1) << "the arrows go through no things";
    // An arrow on the way to a thing lets it go.
    press("key:tab", 1);
    ASSERT_GE(room->pointed(), 0);
    ASSERT_TRUE(room->act_on(d.find("wheel")));
    ASSERT_GE(room->pending_act(), 0);
    press("key:right", 3);
    EXPECT_EQ(room->pending_act(), -1);
    EXPECT_FALSE(d.moving(cap));
    // The act key finds the wheel, whose lever is the nearest, then pulls it; while its handler
    // runs, the arrows walk nobody.
    press("key:return", 1);
    EXPECT_EQ(room->pointed(), d.find("wheel"));
    press("key:return", 1);
    ASSERT_TRUE(w.until_done([&] { return room->blocked(); }, 400));
    const auto stood = d.at(cap).record.x;
    press("key:right", 20);
    EXPECT_EQ(d.at(cap).record.x, stood);
    EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 1);
}

namespace {

/// A copy of small-trade whose wheel's room has the keys play the captain.
fs::path played_copy(const std::string& name, const std::string& body = {}) {
    const auto pack = script_copy(name, body);
    const auto set = pack / "rooms/lamp_wheel.json";
    auto text = text_of(set);
    const std::string format = "\"format\": 3,";
    EXPECT_NE(text.find(format), std::string::npos);
    text.replace(text.find(format), format.size(), "\"format\": 7, \"arrows\": \"play\",");
    std::ofstream(set, std::ios::binary) << text;
    return pack;
}

} // namespace

TEST(room_walk_script, a_jump_is_drawn_and_leaves_the_captain_where_it_is) {
    walk_run w("jump", played_copy("jump"), "walk.input", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr) << w.failure;
    auto& d = room->room();
    const int cap = d.find("captain");
    const auto x = d.at(cap).record.x, y = d.at(cap).record.y;
    ASSERT_TRUE(room->pointed() >= 0);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:space"));
    EXPECT_TRUE(d.in_the_air(cap));
    EXPECT_EQ(room->pending_act(), -1) << "the space bar is not the act key here";
    int top = 0, ticks = 0;
    while (d.in_the_air(cap) && ticks < 100) {
        top = std::max(top, d.up_of(cap));
        // (Pressed again in the air, it does nothing.)
        if (++ticks == 10)
            d.jump(cap);
        ASSERT_TRUE(w.walk->run_ticks(1));
        EXPECT_EQ(d.at(cap).record.x, x);
        EXPECT_EQ(d.at(cap).record.y, y);
    }
    EXPECT_GT(top, 0);
    EXPECT_LE(ticks, room::director::jump_ticks);
    EXPECT_EQ(d.up_of(cap), 0);
    // It walks on under a jump as it would have.
    w.walk->feed(long_ebb_tests::key("key:right", true));
    w.walk->run_ticks(5);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:space"));
    const auto before = d.at(cap).record.x;
    w.walk->run_ticks(10);
    EXPECT_TRUE(d.in_the_air(cap));
    EXPECT_GT(d.at(cap).record.x, before);
    w.walk->feed(long_ebb_tests::key("key:right", false));
}

TEST(room_walk_script, the_key_for_the_nearest_thing_walks_up_to_it_and_acts_once) {
    walk_run w("act_near", played_copy("act_near"), "walk.input", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr) << w.failure;
    auto& d = room->room();
    const int cap = d.find("captain"), wheel = d.find("wheel");
    const auto to = d.at(wheel).record.walk_to;
    ASSERT_TRUE(to);
    // Beside the wheel's lever, and not at it: the arrow held does not hinder the way there.
    d.place(cap, to->first - 30, to->second);
    w.walk->feed(long_ebb_tests::key("key:left", true));
    ASSERT_TRUE(w.walk->run_ticks(2));
    ASSERT_EQ(room->near_shown(), wheel);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:e"));
    EXPECT_EQ(room->pending_act(), wheel);
    EXPECT_EQ(room->near_shown(), -1) << "on its way";
    ASSERT_TRUE(w.until_done([&] { return room->blocked(); }, 400));
    w.walk->feed(long_ebb_tests::key("key:left", false));
    EXPECT_EQ(d.at(cap).record.x, to->first);
    EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 1);
    // While its handler runs, neither key does anything.
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:e"));
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:space"));
    EXPECT_FALSE(d.in_the_air(cap));
    EXPECT_EQ(w.variable("mod.small-trade.wheel_pulls"), 1);
}

TEST(room_walk_script, a_room_without_frames_only_names_what_the_key_for_the_nearest_acts_on) {
    // The same moment with nothing shown, with the name alone, and with the frame too.
    std::vector<content::image> drawn;
    std::optional<render::rect> about;
    for (const std::string keys : {"\"walk\"", "\"play\", \"outline\": false", "\"play\""}) {
        const auto name = "near_drawn_" + std::to_string(drawn.size());
        const auto pack = played_copy(name);
        const auto set = pack / "rooms/lamp_wheel.json";
        auto text = text_of(set);
        text.replace(text.find("\"play\""), 6, keys);
        std::ofstream(set, std::ios::binary) << text;
        walk_run w(name, pack, "walk.input", 300);
        ASSERT_TRUE(w.walk);
        auto* const room = w.room();
        ASSERT_NE(room, nullptr) << w.failure;
        w.point(373, 155);
        ASSERT_EQ(room->pointed(), -1);
        const int wheel = room->room().find("wheel");
        EXPECT_EQ(room->near_shown(), drawn.empty() ? -1 : wheel);
        about = room->room().bounds(wheel);
        ASSERT_TRUE(about);
        drawn.push_back(w.run.session->draw(0));
    }
    // Where two of the pictures differ: on the wheel and the ring about it, or elsewhere.
    const auto differ = [&](const content::image& a, const content::image& b) {
        EXPECT_EQ(a.pixels.size(), b.pixels.size());
        const int scale = a.width / 640;
        std::pair<int, int> out;
        for (int y = 0; y < a.height; ++y)
            for (int x = 0; x < a.width; ++x) {
                const auto at = (y * a.width + x) * a.bytes_per_pixel();
                if (std::equal(a.pixels.begin() + at, a.pixels.begin() + at + a.bytes_per_pixel(),
                               b.pixels.begin() + at))
                    continue;
                const int px = x / scale, py = y / scale;
                const bool on = px >= about->x - 1 && px <= about->x + about->w &&
                                py >= about->y - 1 && py <= about->y + about->h;
                ++(on ? out.first : out.second);
            }
        return out;
    };
    const auto named = differ(drawn[0], drawn[1]), framed = differ(drawn[1], drawn[2]);
    EXPECT_EQ(named.first, 0) << "no frame";
    EXPECT_GT(named.second, 0) << "its name";
    EXPECT_GT(framed.first, 0) << "the frame";
    EXPECT_EQ(framed.second, 0) << "and the same name";
}

TEST(room_walk_script, the_key_for_the_nearest_thing_does_nothing_with_nothing_near) {
    walk_run w("act_far",
               played_copy("act_far", "for _, id in ipairs({'wheel', 'window'}) do\n"
                                      "  r.object(id):hide()\nend\n"),
               "walk.input", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr) << w.failure;
    auto& d = room->room();
    for (int i = 0; i < d.count(); ++i)
        if (i != d.find("captain"))
            d.show(i, false);
    EXPECT_EQ(room->near_shown(), -1);
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:e"));
    EXPECT_EQ(room->pending_act(), -1);
    EXPECT_FALSE(d.moving(d.find("captain")));
    EXPECT_FALSE(room->blocked());
}

TEST(room_walk_script, the_arrows_a_script_takes_leave_what_is_pointed_at_and_the_act_key_acts) {
    // (The set file has them walk the captain: the script takes them, reads them and gives them
    // back.)
    const auto pack =
        script_copy("own_arrows", "r.arrows('script')\n"
                                  "r.point('window')\n"
                                  "r.on_key('back', function() r.arrows('room') end)\n"
                                  "r.thread(function()\n"
                                  "  r.object('window').on_click = function() "
                                  "ss.vars.add('acted', 1) end\n"
                                  "  while true do\n"
                                  "  if r.down('ui.left') then ss.vars.add('left', 1) end\n"
                                  "  r.wait(1)\n"
                                  "end end)\n");
    std::ofstream(pack / "scripts/wheel.lua", std::ios::binary | std::ios::app)
        << "\nss.register_action('mod.small-trade.back', {'key:v'}, 'room')\n";
    const auto set = pack / "rooms/lamp_wheel.json";
    auto text = text_of(set);
    const std::string format = "\"format\": 3,";
    ASSERT_NE(text.find(format), std::string::npos);
    text.replace(text.find(format), format.size(), "\"format\": 6, \"arrows\": \"walk\",");
    std::ofstream(set, std::ios::binary) << text;
    walk_run w("own_arrows", pack, "walk.input", 300);
    ASSERT_TRUE(w.walk);
    auto* const room = w.room();
    ASSERT_NE(room, nullptr) << w.failure;
    auto& d = room->room();
    const int window = d.find("window"), cap = d.find("captain");
    // (On the window's sill already, so that it is acted on at once.)
    const auto to = d.at(window).record.walk_to;
    ASSERT_TRUE(to);
    d.place(cap, to->first, to->second);
    EXPECT_EQ(room->pointed(), window) << "as the script pointed";
    const auto held = w.variable("mod.small-trade.left");
    w.walk->feed(long_ebb_tests::key("key:left", true));
    ASSERT_TRUE(w.walk->run_ticks(12));
    w.walk->feed(long_ebb_tests::key("key:left", false));
    ASSERT_TRUE(w.walk->run_ticks(5));
    EXPECT_EQ(w.variable("mod.small-trade.left"), held + 12) << "each tick it was held, no more";
    EXPECT_EQ(d.at(cap).record.x, to->first) << "nobody walks";
    EXPECT_EQ(room->pointed(), window);
    // The pointer over nothing leaves it too, and the act key acts at once.
    w.point(100, 340);
    ASSERT_EQ(d.hit(100, 340), -1);
    EXPECT_EQ(room->pointed(), window);
    for (int times = 1; times <= 2; ++times) {
        ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:return"));
        ASSERT_TRUE(w.walk->run_ticks(2));
        EXPECT_EQ(w.variable("mod.small-trade.acted"), times);
    }
    // Given back, they walk the captain.
    ASSERT_TRUE(long_ebb_tests::press(*w.walk, "key:v"));
    w.walk->feed(long_ebb_tests::key("key:left", true));
    ASSERT_TRUE(w.walk->run_ticks(20));
    EXPECT_NE(d.at(cap).record.x, to->first);
    EXPECT_EQ(room->pointed(), -1);
}

TEST(room_walk_script, a_script_makes_an_actor_walks_it_and_turns_it) {
    const auto pack = script_copy(
        "actor",
        "local mate = r.actor({id = 'mate', costume = 'captain', at = {100, 330}, speed = 140})\n"
        "local went = mate:walk_to(130, 330)\n"
        "local x, y = mate:at()\n"
        "local short = mate:walk_to(130, 100)\n"
        "local sx, sy = mate:at()\n"
        "mate:face(r.object('wheel'))\n"
        "local was = mate:facing()\n"
        "mate:face('n')\n"
        "local turned = mate:facing()\n"
        "mate:walk_to(r.object('window'), {wait = false})\n"
        "r.caption({text = ('%s %d %d %s %d %d %s %s %s %s'):format(tostring(went), x, y, "
        "tostring(short), sx, sy, was, turned, tostring(mate:moving()), "
        "r.player().id), x = 0, y = 0})\n"
        "local ok, why = pcall(function() r.object('wheel'):walk_to(1, 1) end)\n"
        "r.caption({text = tostring(why), x = 0, y = 20})\n"
        "ok, why = pcall(function() mate:walk_to(1) end)\n"
        "r.caption({text = tostring(why), x = 0, y = 40})\n");
    walk_run w("actor", pack, "walk.input", 300);
    ASSERT_TRUE(w.walk);
    ASSERT_TRUE(w.walk->run_ticks(80));
    auto* const room = w.room();
    ASSERT_NE(room, nullptr) << w.failure;
    const auto& d = room->room();
    ASSERT_GE(d.captions().size(), 3u) << w.failure;
    // (The walk to 130, 330 arrives; one to 130, 100, off the floor, falls short at its edge.)
    EXPECT_EQ(d.captions()[0].text, "true 130 330 false 130 290 e n true captain");
    EXPECT_NE(d.captions()[1].text.find("a:walk_to: the object \"wheel\" is no actor"),
              std::string::npos)
        << d.captions()[1].text;
    EXPECT_NE(d.captions()[2].text.find("a:walk_to: a place is two whole numbers (x, y)"),
              std::string::npos)
        << d.captions()[2].text;
    const int mate = d.find("mate");
    ASSERT_GE(mate, 0);
    EXPECT_EQ(d.at(mate).path.back(), (walk_point{537, 294})) << "the window's walk_to";
}

TEST(room_walk_script, a_script_puts_an_actor_in_another_costume_where_it_stands) {
    const auto pack =
        script_copy("dress", "local me = r.player()\n"
                             "local x, y = me:at()\n"
                             "local ok, why = pcall(function() me:dress('nobody') end)\n"
                             "r.caption({text = tostring(why), x = 0, y = 0})\n"
                             "ok, why = pcall(function() r.object('wheel'):dress('keeper') end)\n"
                             "r.caption({text = tostring(why), x = 0, y = 20})\n"
                             "me:walk_to(x + 60, y, {wait = false})\n"
                             "r.wait(5)\n"
                             "me:dress('keeper')\n");
    walk_run w("dress", pack, "walk.input", 300);
    ASSERT_TRUE(w.walk);
    ASSERT_TRUE(w.walk->run_ticks(10));
    auto* const room = w.room();
    ASSERT_NE(room, nullptr) << w.failure;
    const auto& d = room->room();
    ASSERT_GE(d.captions().size(), 2u) << w.failure;
    EXPECT_NE(d.captions()[0].text.find("a:dress: the actor 'captain': its costume 'nobody'"),
              std::string::npos)
        << d.captions()[0].text;
    EXPECT_NE(d.captions()[1].text.find("a:dress: the object \"wheel\" is no actor"),
              std::string::npos)
        << d.captions()[1].text;
    // (The walk it was on goes on in the new costume, from the way it faced.)
    const auto& captain = d.at(d.player());
    EXPECT_EQ(captain.record.sprite, "keeper");
    ASSERT_TRUE(captain.figure);
    EXPECT_EQ(captain.figure->tag(), "walk_e");
    EXPECT_NE(captain.walk, 0);
}
