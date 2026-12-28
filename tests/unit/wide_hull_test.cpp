// A body of scenery with hit boxes of its own (the ark's hull) and a docking place. A solid body
// without boxes keeps ships out of its sphere as before; with them it keeps them out of the boxes
// (bumped at a box, passed through a gap the sphere would have shut) and a docking place on it
// says when the ship has docked.
#include "games/wide/combat/wide_math.h"
#include "games/wide/combat/wide_world.h"
#include "games/wide/supply/cockpit_content_json.h"
#include "games/wide/supply/hit_boxes_json.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace wide = starspeed::games::combat::wide;

namespace {

struct rig {
    weapon_stats weapons{std::vector<std::uint8_t>{0x90, 0x01, 100, 0, 0, 0, 0, 0, 2, 0, 0, 1, 0, 0,
                                                   100, 100, 200, 0}};
    hit_boxes boxes{hit_boxes::lists{}};
    core::msc_lcg rng{1};
    environment env;
    rig() : env{nullptr, nullptr, &boxes, &rng, 2, 4, 4, &weapons, false, {}, {}, {}} {
        env.shape.objects = 64;
    }
    rig(const rig&) = delete;
    rig& operator=(const rig&) = delete;
};

/// A fight with thrust, room for scenery and a tug whose shape is a cube of 20 units' half side.
fight_world numbers() {
    fight_world n;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0;
    n.thrust_accel = 96;
    n.scenery_bodies = 2;
    return n;
}

hit_box box(int x, int y, int z, int dx, int dy, int dz) {
    return hit_box{static_cast<std::int16_t>(x),  static_cast<std::int16_t>(y),
                   static_cast<std::int16_t>(z),  static_cast<std::int16_t>(dx),
                   static_cast<std::int16_t>(dy), static_cast<std::int16_t>(dz)};
}

struct sortie {
    rig r;
    wide::wide_world w;
    explicit sortie(int top = 72) : w(r.env, numbers()) {
        wide::spawn_player(w);
        w.bodies[0].at = {0, 0, 0};
        w.bodies[0].top_speed = top;
        w.bodies[0].radius = 20;
    }
    /// A body whose sphere is `radius` units, `ahead` units ahead, with hit boxes and a dock if
    /// given.
    int body(int radius, int ahead, std::vector<hit_box> hull = {},
             std::optional<wide::dock_spec> dock = {}, int unit = 1) {
        wide::scenery_spec spec;
        spec.hull_unit = unit;
        spec.at = {0, ahead * 256, 0};
        spec.radius = radius;
        spec.model = 4;
        spec.hull = std::move(hull);
        if (dock)
            spec.ports = {*dock};
        return w.add_scenery(spec);
    }
    void frame(int throttle) {
        w.events.clear();
        w.player_throttle = throttle;
        frame_input in;
        w.step(in, nullptr);
    }
    int count_of(event::kind what) const {
        return static_cast<int>(
            std::ranges::count_if(w.events, [&](const event& e) { return e.what == what; }));
    }
    std::int64_t gap_to(int index) const {
        const auto& a = w.bodies[0].at;
        const auto& b = w.bodies[static_cast<std::size_t>(index)].at;
        return wide::length(
            {std::int64_t{a.x} - b.x, std::int64_t{a.y} - b.y, std::int64_t{a.z} - b.z});
    }
};

/// The block of the tests: 200 units each way about the body's middle.
std::vector<hit_box> block() {
    return {box(-100, -100, -100, 200, 200, 200)};
}

/// Two blocks with a gap of 120 units between them, along the way the tug flies.
std::vector<hit_box> gate() {
    return {box(-400, -100, -100, 340, 200, 200), box(60, -100, -100, 340, 200, 200)};
}

wide::dock_spec dock_before_the_block() {
    wide::dock_spec dock;
    dock.at = {0, -300, 0}; // in front of the block's face, in the body's frame
    dock.tolerance = 20, dock.approach = 60, dock.speed = 2, dock.lined = 2048, dock.hold = 3;
    return dock;
}

} // namespace

TEST(wide_hull, a_body_with_no_boxes_and_no_dock_is_the_sphere_it_was) {
    sortie plain, given;
    ASSERT_GE(plain.body(1000, 5000), 2);
    ASSERT_GE(given.body(1000, 5000, {}, std::nullopt), 2);
    for (int f = 0; f < 400; ++f)
        plain.frame(72), given.frame(72);
    EXPECT_EQ(plain.w.hash(), given.w.hash());
    // (It stopped at the sphere, not near a hull's face.)
    EXPECT_GE(plain.gap_to(2), 1000 * 256);
}

TEST(wide_hull, the_tug_is_stopped_by_a_box_of_the_hull_and_not_by_the_sphere_round_it) {
    sortie s;
    const int ark = s.body(1000, 6000, block());
    ASSERT_GE(ark, 2);
    std::int64_t nearest = std::int64_t{1} << 40;
    for (int f = 0; f < 1500; ++f) {
        s.frame(72);
        nearest = std::min(nearest, s.gap_to(ark));
        // Never inside the block: its face is 100 units from the middle and the tug's cube 20.
        ASSERT_GE(s.gap_to(ark), (100 + 20) * 256 - 2) << "inside the hull at frame " << f;
    }
    EXPECT_LT(nearest, (100 + 20) * 256 + 4 * 256) << "it came to the face";
    // (The sphere would have kept it 1000 units off.)
    EXPECT_LT(nearest, 1000 * 256);
}

TEST(wide_hull, a_body_of_scenery_may_have_as_many_as_128_boxes_and_the_last_is_as_solid) {
    // The block is the last of 128 boxes, the others off to one side.
    std::vector<hit_box> many(wide::scenery_spec::most_hull_boxes - 1,
                              box(700, 700, 700, 10, 10, 10));
    many.push_back(block().front());
    ASSERT_EQ(many.size(), 128u);
    sortie s;
    const int ark = s.body(1000, 6000, many);
    ASSERT_GE(ark, 2);
    for (int f = 0; f < 1500; ++f)
        s.frame(72);
    EXPECT_GE(s.gap_to(ark), (100 + 20) * 256 - 2);
    EXPECT_LT(s.gap_to(ark), (100 + 60) * 256);
    // A list of more is refused, with the number it may have.
    std::string list = "[";
    for (int i = 0; i < 129; ++i)
        list += std::string(i ? "," : "") + R"({"from": [0, 0, 0], "size": [1, 1, 1]})";
    const auto read = supply::read_hit_box_list(nlohmann::json::parse(list + "]"),
                                                "content/cockpit.json", "'hull'");
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find("has more than 128 boxes"), std::string::npos)
        << read.error().message;
}

TEST(wide_hull, boxes_in_units_of_sixteen_are_a_body_sixteen_times_as_large) {
    // A block of 200 by 200 by 200 in units of 16 is 3,200 units across: the tug stops at its face
    // 1,600 units from its middle (and not at the 100 a block of units would have).
    sortie s;
    const int station = s.body(40000, 30000, block(), std::nullopt, 16);
    ASSERT_GE(station, 2);
    std::int64_t nearest = std::int64_t{1} << 40;
    for (int f = 0; f < 4000; ++f) {
        s.frame(72);
        nearest = std::min(nearest, s.gap_to(station));
        ASSERT_GE(s.gap_to(station), (1600 + 20) * 256 - 2) << "inside the hull at frame " << f;
    }
    EXPECT_LT(nearest, (1600 + 20) * 256 + 4 * 256) << "it came to the face";
    // The same boxes with no unit are the small block: the tug flies on to 100 units of its middle.
    sortie small;
    const int block_one = small.body(40000, 30000, block());
    for (int f = 0; f < 4000; ++f)
        small.frame(72);
    EXPECT_LT(small.gap_to(block_one), (100 + 40) * 256);
}

TEST(wide_hull, a_unit_of_one_is_the_hull_as_it_was_and_a_unit_out_of_range_is_refused) {
    sortie plain, one;
    ASSERT_GE(plain.body(1000, 6000, block()), 2);
    ASSERT_GE(one.body(1000, 6000, block(), std::nullopt, 1), 2);
    for (int f = 0; f < 400; ++f)
        plain.frame(72), one.frame(72);
    EXPECT_EQ(plain.w.hash(), one.w.hash());
    sortie s;
    wide::scenery_spec spec;
    spec.radius = 100;
    spec.hull = block();
    spec.hull_unit = 0;
    EXPECT_EQ(s.w.add_scenery(spec), -1);
    spec.hull_unit = 65;
    EXPECT_EQ(s.w.add_scenery(spec), -1);
    spec.hull_unit = 64;
    EXPECT_GE(s.w.add_scenery(spec), 0);
    // Boxes a unit makes pass what the contact maths holds (2^18 units from the middle) are
    // refused.
    spec.hull = {box(-20000, 0, 0, 40000, 10, 10)};
    spec.hull_unit = 16;
    EXPECT_EQ(s.w.add_scenery(spec), -1);
}

TEST(wide_hull, the_tug_goes_through_a_gap_the_sphere_would_have_shut) {
    sortie s;
    ASSERT_GE(s.body(1000, 6000, gate()), 2);
    bool passed = false;
    for (int f = 0; f < 2500 && !passed; ++f) {
        s.frame(72);
        passed = s.w.bodies[0].at.y > (6000 + 150) * 256;
    }
    EXPECT_TRUE(passed) << "the tug did not come through the gap";
    // The sphere alone keeps it out.
    sortie sphere;
    ASSERT_GE(sphere.body(1000, 6000), 2);
    for (int f = 0; f < 2500; ++f)
        sphere.frame(72);
    EXPECT_LT(sphere.w.bodies[0].at.y, (6000 - 1000) * 256 + 1);
    // A tug that is off the gap's line meets a block.
    sortie off;
    ASSERT_GE(off.body(1000, 6000, gate()), 2);
    off.w.bodies[0].at = {-200 * 256, 0, 0};
    for (int f = 0; f < 2500; ++f)
        off.frame(72);
    EXPECT_LT(off.w.bodies[0].at.y, (6000 - 100) * 256);
}

TEST(wide_hull, a_turned_body_carries_its_boxes_with_it) {
    // A beam 600 along the body's own x and 30 along y: with the body as it is, it lies across the
    // tug's way and stops it at its face, 15 + 20 units from its middle.
    sortie s;
    const int ark = s.body(1000, 6000, {box(-300, -15, -20, 600, 30, 40)});
    ASSERT_GE(ark, 2);
    for (int f = 0; f < 1500; ++f)
        s.frame(72);
    EXPECT_LT(s.w.bodies[0].at.y, (6000 - 15) * 256);
    EXPECT_GE(s.w.bodies[0].at.y, (6000 - 15 - 20 - 2) * 256);
    // Turned a quarter about its up, the beam lies along the tug's way and the tug meets its end,
    // 300 + 20 units off.
    sortie t;
    const int turned = t.body(1000, 6000, {box(-300, -15, -20, 600, 30, 40)});
    t.w.bodies[static_cast<std::size_t>(turned)].set_angles(wide::angle{1} << 30, 0, 0);
    for (int f = 0; f < 3000; ++f)
        t.frame(72);
    // (The beam's width is along x now, 15 each side of the tug's line; the tug is stopped by the
    // beam's narrow end: 300 units from the middle.)
    EXPECT_LT(t.w.bodies[0].at.y, (6000 - 300) * 256 + 1);
    EXPECT_GE(t.w.bodies[0].at.y, (6000 - 300 - 20 - 2) * 256);
}

TEST(wide_hull, a_ship_at_the_dock_that_is_slow_lined_up_and_held_docks_once_until_it_leaves) {
    sortie s;
    const int ark = s.body(1000, 6000, block(), dock_before_the_block());
    ASSERT_GE(ark, 2);
    s.w.bodies[0].at = {0, (6000 - 300) * 256, 0};
    EXPECT_FALSE(s.w.is_docked(ark));
    int said = 0;
    for (int f = 0; f < 2; ++f) {
        s.frame(0);
        said += s.count_of(event::kind::docked);
    }
    EXPECT_FALSE(s.w.is_docked(ark)) << "not yet held for three frames";
    EXPECT_EQ(said, 0);
    for (int f = 0; f < 30; ++f) {
        s.frame(0);
        for (const auto& e : s.w.events)
            if (e.what == event::kind::docked) {
                ++said;
                EXPECT_EQ(e.value, ark);
            }
    }
    EXPECT_TRUE(s.w.is_docked(ark));
    EXPECT_EQ(said, 1) << "said once, not every frame";
    // Leaving past twice the tolerance undocks; coming back docks again.
    s.w.bodies[0].at = {0, (6000 - 300 - 100) * 256, 0};
    s.frame(0);
    EXPECT_FALSE(s.w.is_docked(ark));
    s.w.bodies[0].at = {0, (6000 - 300) * 256, 0};
    for (int f = 0; f < 10; ++f) {
        s.frame(0);
        said += s.count_of(event::kind::docked);
    }
    EXPECT_EQ(said, 2);
}

TEST(wide_hull, the_approach_to_a_dock_and_the_leaving_of_it_are_told_once_each) {
    sortie s;
    const int ark = s.body(1000, 6000, block(), dock_before_the_block());
    const auto mark = s.w.dock_place_of(ark);
    ASSERT_TRUE(mark.has_value());
    EXPECT_EQ(mark->at.y, std::int64_t{6000 - 300} * 256);
    EXPECT_FALSE(s.w.dock_place_of(0).has_value());
    const auto put = [&](int y) {
        s.w.bodies[0].at = {0, y * 256, 0};
        s.w.bodies[0].previous = s.w.bodies[0].at;
    };
    std::vector<event::kind> told;
    const auto frames = [&](int n) {
        for (int f = 0; f < n; ++f) {
            s.frame(0);
            for (const auto& e : s.w.events)
                if (e.what == event::kind::dock_approach || e.what == event::kind::docked ||
                    e.what == event::kind::undocked) {
                    EXPECT_EQ(e.value, ark);
                    told.push_back(e.what);
                }
        }
    };
    // Far off: nothing. Within the approach (60 units) but not at the mark: the approach, once.
    put(6000 - 300 - 200);
    frames(3);
    EXPECT_TRUE(told.empty());
    put(6000 - 300 - 50);
    frames(5);
    EXPECT_EQ(told, std::vector<event::kind>{event::kind::dock_approach});
    // At the mark, held: docked once. Out past twice the tolerance (40) but within twice the
    // approach (120): left once, and no second approach.
    put(6000 - 300);
    frames(10);
    put(6000 - 300 - 100);
    frames(5);
    EXPECT_EQ(told, (std::vector<event::kind>{event::kind::dock_approach, event::kind::docked,
                                              event::kind::undocked}));
    // Out past twice the approach and in again: the approach is told again.
    put(6000 - 300 - 200);
    frames(2);
    put(6000 - 300 - 30);
    frames(2);
    EXPECT_EQ(told.back(), event::kind::dock_approach);
    EXPECT_EQ(std::ranges::count(told, event::kind::dock_approach), 2);
}

TEST(wide_hull, a_ship_that_is_fast_off_the_mark_or_turned_away_has_not_docked) {
    const auto tried = [](auto&& arrange) {
        sortie s;
        const int ark = s.body(1000, 6000, block(), dock_before_the_block());
        s.w.bodies[0].at = {0, (6000 - 300) * 256, 0};
        arrange(s);
        bool docked = false;
        for (int f = 0; f < 12; ++f) {
            s.frame(0);
            docked = docked || s.w.is_docked(ark);
        }
        return docked;
    };
    EXPECT_TRUE(tried([](sortie&) {}));
    EXPECT_FALSE(tried([](sortie& s) { s.w.bodies[0].at.x += 30 * 256; }));      // off the mark
    EXPECT_FALSE(tried([](sortie& s) { s.w.bodies[0].drift = {0, 20000, 0}; })); // fast
    EXPECT_FALSE(
        tried([](sortie& s) { s.w.bodies[0].set_angles(wide::angle{1} << 30, 0, 0); })); // turned
    EXPECT_FALSE(
        tried([](sortie& s) { s.w.bodies[0].set_angles(0, 0, wide::angle{1} << 29); })); // rolled
}

TEST(wide_hull, the_final_approach_goes_through_the_hull_to_a_mark_inside_it) {
    wide::dock_spec dock;
    dock.at = {0, -80, 0}; // inside the block, whose face is at -100
    dock.tolerance = 10, dock.approach = 100, dock.speed = 2, dock.lined = 2048, dock.hold = 3;
    sortie open;
    const int ark = open.body(1000, 6000, block(), dock);
    open.w.bodies[0].at = {0, (6000 - 80) * 256, 0};
    for (int f = 0; f < 12; ++f)
        open.frame(0);
    EXPECT_TRUE(open.w.is_docked(ark));
    EXPECT_LT(open.gap_to(ark), 100 * 256) << "inside the block, not pushed out";
    // The same block with no room round the mark (an approach as small as the tolerance): a ship
    // 50 units off the mark, inside the block, is put out of it; with room it stays where it is.
    dock.approach = 10;
    sortie shut, kept;
    const int shut_ark = shut.body(1000, 6000, block(), dock);
    dock.approach = 100;
    const int kept_ark = kept.body(1000, 6000, block(), dock);
    shut.w.bodies[0].at = kept.w.bodies[0].at = {0, (6000 - 30) * 256, 0};
    for (int f = 0; f < 4; ++f)
        shut.frame(0), kept.frame(0);
    EXPECT_GE(shut.gap_to(shut_ark), (100 + 20) * 256 - 2);
    EXPECT_LT(kept.gap_to(kept_ark), 100 * 256);
}

TEST(wide_hull, a_dock_or_hull_the_pack_made_wrong_is_refused_and_a_dock_is_hashed_only_if_given) {
    sortie s;
    wide::scenery_spec spec;
    spec.radius = 100;
    wide::dock_spec bad;
    bad.tolerance = 0;
    spec.ports = {bad};
    EXPECT_EQ(s.w.add_scenery(spec), -1);
    bad = {};
    bad.approach = 1; // under the default tolerance of 20
    spec.ports = {bad};
    EXPECT_EQ(s.w.add_scenery(spec), -1);
    spec.ports.clear();
    spec.hull.assign(wide::scenery_spec::most_hull_boxes + 1, box(0, 0, 0, 1, 1, 1));
    EXPECT_EQ(s.w.add_scenery(spec), -1);
    // A dock changes the hash only through its own words: it is the same fight otherwise.
    sortie with, without;
    ASSERT_GE(with.body(1000, 6000, {}, wide::dock_spec{}), 2);
    ASSERT_GE(without.body(1000, 6000), 2);
    for (int f = 0; f < 5; ++f)
        with.frame(30), without.frame(30);
    EXPECT_EQ(with.w.bodies[0].at, without.w.bodies[0].at);
    EXPECT_NE(with.w.hash(), without.w.hash());
}

TEST(wide_hull, the_same_flight_twice_comes_out_alike) {
    const auto flown = [] {
        sortie s;
        s.body(1000, 6000,
               {box(-100, -100, -100, 200, 200, 200), box(-300, -20, -20, 600, 40, 40)});
        for (int f = 0; f < 600; ++f)
            s.frame(72);
        return s.w.hash();
    };
    EXPECT_EQ(flown(), flown());
}

TEST(wide_hull, the_packs_hull_and_dock_keys_are_read_and_checked_and_left_out_means_the_sphere) {
    const auto with = [](const std::string& place_keys) {
        return supply::read_cockpit_content_json(
            R"({"scenery": {"directions": [[0, 1000, 0]], "world": {"body_radius": 5000},
                "models": {"set": "b", "places": {"a": {"model": "m"}}},
                "second": {"place_distance": 50000, "places": {"harbour": {"model": "ark",
                           "body_radius": 1000, "place": [2600, -1600, 30000])" +
                place_keys + "}}}}}",
            "content/cockpit.json");
    };
    const auto bare = with("");
    ASSERT_TRUE(bare) << bare.error().message;
    EXPECT_TRUE(bare->scenery.second.places.at("harbour").hull.empty());
    EXPECT_TRUE(bare->scenery.second.places.at("harbour").ports.empty());
    const auto given = with(R"(, "hull": [{"from": [-10, -20, -5], "size": [20, 40, 10],
            "turn": [0, 0, 8192]}], "dock": {"at": [0, -300, 40], "tolerance": 25, "hold": 9})");
    ASSERT_TRUE(given) << given.error().message;
    const auto& ark = given->scenery.second.places.at("harbour");
    ASSERT_EQ(ark.hull.size(), 1u);
    EXPECT_EQ(ark.hull[0].roll, 8192);
    ASSERT_EQ(ark.ports.size(), 1u);
    EXPECT_EQ(ark.ports[0].at, (std::array<int, 3>{0, -300, 40}));
    EXPECT_EQ(ark.ports[0].tolerance, 25);
    EXPECT_EQ(ark.ports[0].hold, 9);
    EXPECT_EQ(ark.ports[0].approach, 80); // (the default)
    EXPECT_FALSE(with(R"(, "dock": {"tolerance": 25})")) << "'at' is needed";
    EXPECT_FALSE(with(R"(, "dock": {"at": [0, 0, 0], "tolerance": 50, "approach": 10})"));
    EXPECT_FALSE(with(R"(, "dock": {"at": [0, 0, 0], "speed": 256})"));
    EXPECT_FALSE(with(R"(, "dock": {"at": [0, 0, 0], "colour": 1})"));
    EXPECT_FALSE(with(R"(, "hull": [{"from": [0, 0, 0]}])"));
}

TEST(wide_hull, a_hull_unit_and_a_docked_word_are_read_and_checked) {
    const auto with = [](const std::string& place_keys) {
        return supply::read_cockpit_content_json(
            R"({"scenery": {"directions": [[0, 1000, 0]], "world": {"body_radius": 5000},
                "models": {"set": "b", "places": {"a": {"model": "m"}}},
                "second": {"place_distance": 50000, "places": {"harbour": {"model": "ark",
                           "body_radius": 1000, "place": [2600, -1600, 30000])" +
                place_keys + "}}}}}",
            "content/cockpit.json");
    };
    const auto bare = with("");
    ASSERT_TRUE(bare) << bare.error().message;
    EXPECT_EQ(bare->scenery.second.places.at("harbour").hull_unit, 1);
    const auto given = with(R"(, "hull_unit": 16, "hull": [{"from": [-100, -20, -5],
            "size": [200, 40, 10]}], "dock": {"at": [0, -300, 40], "docked": "Docked."})");
    ASSERT_TRUE(given) << given.error().message;
    const auto& place = given->scenery.second.places.at("harbour");
    EXPECT_EQ(place.hull_unit, 16);
    ASSERT_EQ(place.ports.size(), 1u);
    EXPECT_EQ(place.ports[0].docked, "Docked.");
    EXPECT_TRUE(bare->scenery.second.places.at("harbour").ports.empty());
    EXPECT_FALSE(with(R"(, "hull_unit": 0)"));
    EXPECT_FALSE(with(R"(, "hull_unit": 65)"));
    EXPECT_FALSE(with(R"(, "hull_unit": 1.5)"));
    // Boxes that pass the contact maths' reach once the unit is applied are refused.
    EXPECT_FALSE(
        with(R"(, "hull_unit": 16, "hull": [{"from": [-20000, 0, 0], "size": [40000, 1, 1]}])"));
    EXPECT_TRUE(
        with(R"(, "hull_unit": 16, "hull": [{"from": [-16000, 0, 0], "size": [32000, 1, 1]}])"));
    EXPECT_FALSE(with(R"(, "dock": {"at": [0, 0, 0], "docked": 5})"));
}

// ---- what a hull does to a ship that runs into it ---------------------------------------------

namespace {

/// A tug of 512 mass units coasting at a block with a port whose mark is just inside its near
/// face, with the rules a ram goes by: 80 points at a speed of 330 for a reduced mass of 441.
struct bumping {
    rig r;
    wide::wide_world w;
    int ark = -1;
    static fight_world numbers_of() {
        auto n = numbers();
        n.damage_ref = 80, n.damage_ref_speed = 330, n.damage_ref_mass = 441;
        n.damage_cap = 120, n.damage_floor_speed = 220, n.damage_by_energy = 1;
        n.player_mass = 512, n.bump_rest_frames = 10;
        return n;
    }
    explicit bumping(int bump_speed, int percent = 100, bool ported = true)
        : w(r.env, numbers_of()) {
        wide::spawn_player(w);
        w.bodies[0].at = {0, 0, 0};
        w.bodies[0].top_speed = 200;
        w.bodies[0].radius = 20;
        w.damage_unit = 1;
        wide::scenery_spec spec;
        spec.at = {0, 1000 * 256, 0};
        spec.radius = 200;
        spec.model = 4;
        spec.hull = block();
        if (ported) {
            auto dock = dock_before_the_block();
            dock.at = {0, -90, 0};
            dock.approach = 120;
            spec.ports = {dock};
        }
        spec.bump_speed = bump_speed;
        spec.bump_percent = percent;
        ark = w.add_scenery(spec);
    }
    void coast(int speed) {
        w.bodies[0].drift = {0, 1 << 16, 0};
        const int unit = (1 << 16) / w.velocity_in_speed_units(0)[1];
        w.bodies[0].drift = {0, speed * unit, 0};
    }
    /// Frames of flight; the damage points of the blows struck in them, and how many there were.
    std::pair<int, int> fly(int frames, int push = 0) {
        int points = 0, blows = 0;
        for (int f = 0; f < frames; ++f) {
            if (push != 0)
                coast(push);
            w.events.clear();
            frame_input in;
            w.step(in, nullptr);
            for (const auto& e : w.events)
                if (e.what == event::kind::player_struck)
                    points += e.value, ++blows;
        }
        return {points, blows};
    }
    /// How far ahead of where it began the tug is, in units.
    int ahead() const { return w.bodies[0].at.y / 256; }
};

} // namespace

TEST(wide_hull, a_slow_ship_passes_the_hull_near_a_port_and_is_not_hurt) {
    bumping b(26);
    b.coast(20);
    const auto [points, blows] = b.fly(400);
    EXPECT_EQ(blows, 0);
    EXPECT_GT(b.ahead(), 1000 - 100) << "it went into the block, as the final approach lets it";
}

TEST(wide_hull, a_fast_ship_is_stopped_at_the_hull_beside_a_port_and_struck_once) {
    bumping b(26);
    b.coast(64);
    const auto [points, blows] = b.fly(200);
    EXPECT_EQ(blows, 1);
    EXPECT_EQ(points, 3);
    EXPECT_LT(b.ahead(), 900) << "the face of the block is 900 units ahead";
}

TEST(wide_hull, the_blow_is_as_hard_as_the_speed_and_the_percent_make_it) {
    const auto struck = [](int speed, int percent) {
        bumping b(26, percent);
        b.coast(speed);
        return b.fly(speed < 40 ? 500 : 200);
    };
    EXPECT_EQ(struck(26, 100), (std::pair<int, int>{1, 1}));
    EXPECT_EQ(struck(26, 300), (std::pair<int, int>{2, 1}));
    EXPECT_EQ(struck(64, 300), (std::pair<int, int>{10, 1}));
    EXPECT_EQ(struck(180, 100), (std::pair<int, int>{28, 1})) << "no floor of a ram's applies";
}

TEST(wide_hull, pushing_on_the_hull_is_one_blow_until_the_ship_has_been_clear_of_it) {
    bumping b(26);
    EXPECT_EQ(b.fly(150, 64).second, 1) << "pushed at it in every frame";
    b.w.bodies[0].drift = {0, 0, 0};
    b.w.bodies[0].at = {0, 700 * 256, 0};
    EXPECT_EQ(b.fly(11).second, 0);
    EXPECT_EQ(b.fly(100, 64).second, 1) << "clear for the rest's frames: a new blow";
}

TEST(wide_hull, a_body_with_no_port_or_no_bump_speed_never_hurts) {
    for (auto [speed, ported] : {std::pair{0, true}, std::pair{26, false}}) {
        bumping b(speed, 100, ported);
        b.coast(180);
        EXPECT_EQ(b.fly(200).second, 0) << speed << ' ' << ported;
    }
    bumping plain(0), unasked(0, 300);
    plain.coast(64), unasked.coast(64);
    plain.fly(200), unasked.fly(200);
    EXPECT_EQ(plain.w.hash(), unasked.w.hash());
}

TEST(wide_hull, a_blow_is_told_to_the_screen_as_a_ram_is) {
    bumping b(26);
    b.coast(64);
    bool rammed = false, bumped = false, felt = false;
    for (int f = 0; f < 200; ++f) {
        b.w.events.clear();
        frame_input in;
        b.w.step(in, nullptr);
        for (const auto& e : b.w.events) {
            rammed = rammed || e.what == event::kind::rammed;
            bumped = bumped || e.what == event::kind::bumped;
            felt = felt || (e.what == event::kind::impact && (e.value & 0xA00) == 0xA00);
        }
    }
    EXPECT_TRUE(rammed);
    EXPECT_TRUE(bumped);
    EXPECT_TRUE(felt);
}
