// The system's bodies as a pack's cockpit record gives them, before they are placed: the keys of
// `scenery` that say where the world and its sun lie, the keys of the flat discs the bodies were
// once drawn as (passed over, so that an older record still loads), and the whole-number rule that
// puts the sun beside the world in the sky.
#include "games/common/screens/scenery_sun.h"
#include "games/common/supply/cockpit_content_json.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <string>

namespace {

using namespace starspeed;
using namespace starspeed::games;

} // namespace

TEST(scenery_keys, the_pack_file_reads_the_directions_and_refuses_what_does_not_fit) {
    const auto read = supply::read_cockpit_content_json(
        R"({"scenery": {"directions": [[1, 2, 3], [-4, 5, 0]]}})", "content/cockpit.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->scenery.directions.size(), 2u);
    EXPECT_EQ(read->scenery.directions[1], (std::array<int, 3>{-4, 5, 0}));
    // Absent: none.
    const auto plain = supply::read_cockpit_content_json(R"({"scenery": {}})", "c.json");
    ASSERT_TRUE(plain);
    EXPECT_TRUE(plain->scenery.directions.empty());

    const auto fails = [](const std::string& body, const std::string& expect) {
        const auto r = supply::read_cockpit_content_json(R"({"scenery": {)" + body + "}}",
                                                         "content/cockpit.json");
        ASSERT_FALSE(r) << body;
        EXPECT_NE(r.error().message.find(expect), std::string::npos) << r.error().message;
    };
    fails(R"("directions": [])", "'scenery' 'directions': must be a list of 1 to 16");
    fails(R"("directions": [[0, 0, 0]])", "'scenery' 'directions' 0: must not be all zero");
    fails(R"("directions": [[1, 2]])", "'scenery' 'directions' 0: must be a list of 3");
    fails(R"("directions": [[1, 2, 40000]])",
          "'scenery' 'directions' 0 2: must be a whole number from -32768 to 32767");
    fails(R"("spin": 1)", "'scenery': 'spin' is not a key here");
}

TEST(scenery_keys, the_keys_of_the_flat_discs_are_passed_over_and_an_old_record_still_loads) {
    // A record as packs wrote it for the discs, every key of them given and given wrong: it loads,
    // and is read as the same record without them.
    const std::string old_keys = R"({"scenery": {"folder": "bodies", "radius": 84, "dx": 250,
        "dy": -30, "directions": [[300, 1000, -40]],
        "distances": {"body_radius": 7000, "resting": 50000, "arrival": 400000,
                      "departure": 400000, "anything": "else"},
        "fade": true,
        "world": {"folder": "bodies", "body_radius": 5000, "light": [3, 4]},
        "sun": {"folder": "suns", "body_radius": 1700, "offset_degrees": 25},
        "models": {"set": "b", "places": {"harbour": {"model": "m", "sun": "s"}}},
        "second": {"folder": "bodies", "places": {"harbour": {"picture": "harbour_ark",
                   "model": "ark", "body_radius": 1000, "place": [2600, -1600, 3000]}}},
        "bodies": {"world_distance": 25000, "sun_distance": 1000000}}})";
    const std::string new_keys = R"({"scenery": {"directions": [[300, 1000, -40]],
        "world": {"body_radius": 5000},
        "sun": {"body_radius": 1700, "offset_degrees": 25},
        "models": {"set": "b", "places": {"harbour": {"model": "m", "sun": "s"}}},
        "second": {"places": {"harbour": {"model": "ark", "body_radius": 1000,
                   "place": [2600, -1600, 3000]}}},
        "bodies": {"world_distance": 25000, "sun_distance": 1000000}}})";
    const auto old_read = supply::read_cockpit_content_json(old_keys, "content/cockpit.json");
    const auto new_read = supply::read_cockpit_content_json(new_keys, "content/cockpit.json");
    ASSERT_TRUE(old_read) << old_read.error().message;
    ASSERT_TRUE(new_read) << new_read.error().message;
    const auto& a = old_read->scenery;
    const auto& b = new_read->scenery;
    EXPECT_EQ(a.directions, b.directions);
    EXPECT_EQ(a.world_radius, 5000) << "(the distances' body_radius is passed over)";
    EXPECT_EQ(a.sun_side, (std::array<int, 2>{-1, 0})) << "(the world's light is passed over)";
    EXPECT_EQ(a.sun_side, b.sun_side);
    EXPECT_EQ(a.sun.body_radius, b.sun.body_radius);
    EXPECT_EQ(a.sun.offset_degrees, b.sun.offset_degrees);
    EXPECT_EQ(a.second.place_distance, 0) << "(the distances' resting is passed over)";
    ASSERT_EQ(a.second.places.size(), 1u);
    EXPECT_EQ(a.second.places.at("harbour").model, "ark");
    EXPECT_EQ(a.second.places.at("harbour").at, b.second.places.at("harbour").at);
    EXPECT_TRUE(a.bodies.present);
    // (A key of the discs is passed over where it was a key; anywhere else it is still unknown.)
    const auto misplaced = supply::read_cockpit_content_json(
        R"({"scenery": {"models": {"set": "b", "folder": "x", "places": {"a": {"model": "m"}}}}})",
        "content/cockpit.json");
    ASSERT_FALSE(misplaced);
    EXPECT_NE(misplaced.error().message.find("'scenery' 'models': 'folder' is not a key here"),
              std::string::npos)
        << misplaced.error().message;
}

TEST(scenery_keys, the_pack_file_reads_the_world_and_the_sun) {
    const auto read = supply::read_cockpit_content_json(
        R"({"scenery": {
            "world": {"body_radius": 5000, "sun_side": [-3, 4]},
            "sun": {"body_radius": 1700, "offset_degrees": 25, "offsets": {"anvil": 21},
                    "turn_seconds": 900}}})",
        "content/cockpit.json");
    ASSERT_TRUE(read) << read.error().message;
    const auto& s = read->scenery;
    EXPECT_EQ(s.world_radius, 5000);
    EXPECT_EQ(s.sun_side, (std::array<int, 2>{-3, 4}));
    EXPECT_TRUE(s.sun.present);
    EXPECT_EQ(s.sun.body_radius, 1700);
    EXPECT_EQ(s.sun.offset_degrees, 25);
    EXPECT_EQ(s.sun.offsets.at("anvil"), 21);
    EXPECT_EQ(s.sun.turn_seconds, 900);
    // Absent: no sun, and one would stand to the left.
    const auto plain = supply::read_cockpit_content_json(R"({"scenery": {}})", "c.json");
    ASSERT_TRUE(plain);
    EXPECT_FALSE(plain->scenery.sun.present);
    EXPECT_EQ(plain->scenery.world_radius, 0);
    EXPECT_EQ(plain->scenery.sun_side, (std::array<int, 2>{-1, 0}));
}

TEST(scenery_keys, the_pack_file_refuses_a_bad_world_or_sun) {
    const auto fails = [](const std::string& body, const std::string& expect) {
        const auto r = supply::read_cockpit_content_json(R"({"scenery": {)" + body + "}}",
                                                         "content/cockpit.json");
        ASSERT_FALSE(r) << body;
        EXPECT_NE(r.error().message.find(expect), std::string::npos) << r.error().message;
    };
    const std::string sun = R"("sun": {"body_radius": 9, "offset_degrees": 25)";
    fails(R"("world": 1)", "'scenery' 'world': must be an object");
    fails(R"("world": {"colour": 1})", "'scenery' 'world': 'colour' is not a key here");
    fails(R"("world": {"body_radius": 0})", "'scenery' 'world' 'body_radius': must be a whole");
    fails(R"("world": {"sun_side": [0, 0]})",
          "'scenery' 'world' 'sun_side': must not be both zero");
    fails(R"("world": {"sun_side": [1]})", "'scenery' 'world' 'sun_side': must be a list of 2");
    fails(R"("world": {"sun_side": [1, 40000]})",
          "'scenery' 'world' 'sun_side' 1: must be a whole");
    fails(R"("sun": 3)", "'scenery' 'sun': must be an object");
    fails(R"("sun": {"offset_degrees": 5})", "'scenery' 'sun': 'body_radius' is needed");
    fails(R"("sun": {"body_radius": 9})", "'scenery' 'sun': 'offset_degrees' is needed");
    fails(R"("sun": {"body_radius": 0, "offset_degrees": 5})",
          "'scenery' 'sun' 'body_radius': must be a whole");
    fails(R"("sun": {"body_radius": 99999999, "offset_degrees": 5})",
          "'scenery' 'sun' 'body_radius': must be a whole");
    fails(R"("sun": {"body_radius": 9, "offset_degrees": 0})",
          "'scenery' 'sun' 'offset_degrees': must be a whole number from 1 to 89");
    fails(R"("sun": {"body_radius": 9, "offset_degrees": 90})",
          "'scenery' 'sun' 'offset_degrees': must be a whole number from 1 to 89");
    fails(sun + R"(, "offsets": 1})", "'scenery' 'sun' 'offsets': must be an object");
    fails(sun + R"(, "offsets": {"anvil": 0}})",
          "'scenery' 'sun' 'offsets' 'anvil': must be a whole");
    fails(sun + R"(, "offsets": {"an vil": 5}})",
          "'scenery' 'sun' 'offsets' 'an vil': must be a plain");
    fails(sun + R"(, "turn_seconds": 86401})", "'scenery' 'sun' 'turn_seconds': must be a whole");
    fails(sun + R"(, "colour": 1})", "'scenery' 'sun': 'colour' is not a key here");
}

// The sun's direction is worked out in whole numbers: the same on every machine.

namespace {

/// The reference: the rule in long double, the world's direction `d` and the side `light`.
std::array<long double, 3> reference_sun(std::array<int, 3> d, std::array<int, 2> light,
                                         int degrees) {
    using ld = long double;
    const ld pi = 3.14159265358979323846264338327950288L;
    const auto unit = [](std::array<ld, 3> v) {
        const ld n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        return std::array<ld, 3>{v[0] / n, v[1] / n, v[2] / n};
    };
    const auto cross = [](std::array<ld, 3> a, std::array<ld, 3> b) {
        return std::array<ld, 3>{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
                                 a[0] * b[1] - a[1] * b[0]};
    };
    const auto dh = unit({static_cast<ld>(d[0]), static_cast<ld>(d[1]), static_cast<ld>(d[2])});
    auto right = cross(dh, {0, 0, 1});
    right = (right[0] == 0 && right[1] == 0) ? std::array<ld, 3>{1, 0, 0} : unit(right);
    const auto above = unit(cross(right, dh));
    const ld ln =
        std::sqrt(static_cast<ld>(light[0]) * light[0] + static_cast<ld>(light[1]) * light[1]);
    std::array<ld, 3> s{};
    for (std::size_t i = 0; i < 3; ++i) {
        const ld side = (light[0] * right[i] + light[1] * above[i]) / ln;
        s[i] = std::cos(degrees * pi / 180) * dh[i] + std::sin(degrees * pi / 180) * side;
    }
    const ld most = std::max({std::abs(s[0]), std::abs(s[1]), std::abs(s[2])});
    return {s[0] * 30000 / most, s[1] * 30000 / most, s[2] * 30000 / most};
}

/// How far in pixels (of a 832 wide window: focal 832) two directions' projections are apart, at
/// most: both scaled by their depth, in front of the ship.
double pixels_apart(const std::array<std::int32_t, 3>& a, const std::array<long double, 3>& b) {
    const auto at = [](double x, double y, double z) {
        return std::array<double, 2>{416.0 * x / y, 416.0 * z / y};
    };
    const auto p = at(a[0], a[1], a[2]);
    const auto q =
        at(static_cast<double>(b[0]), static_cast<double>(b[1]), static_cast<double>(b[2]));
    return std::max(std::abs(p[0] - q[0]), std::abs(p[1] - q[1]));
}

} // namespace

TEST(scenery_sun, the_suns_direction_is_the_same_on_every_run) {
    // The pack's eight directions with the light from the left, 25 degrees (21 at the fifth):
    // the whole numbers are fixed here.
    struct row {
        std::array<int, 3> world;
        int degrees;
        std::array<std::int32_t, 3> sun;
    };
    for (const row& r : {row{{300, 1000, -40}, 25, {-4385, 30000, -1053}},
                         row{{-60, 1000, -80}, 25, {-16291, 30000, -2469}},
                         row{{-340, 1000, -30}, 21, {-24982, 30000, -1035}},
                         row{{120, 1000, 100}, 25, {-9901, 30000, 2840}},
                         row{{380, 1000, 60}, 25, {-2217, 30000, 1529}}}) {
        const auto got = screens::sun_direction(r.world, {-1, 0}, r.degrees);
        EXPECT_EQ(got, r.sun) << r.world[0];
        // (And the real numbers' answer is within a unit of 30000.)
        const auto want = reference_sun(r.world, {-1, 0}, r.degrees);
        for (std::size_t i = 0; i < 3; ++i)
            EXPECT_NEAR(got[i], static_cast<double>(want[i]), 1.0) << r.world[0] << " " << i;
    }
    // (Whole numbers for one, so that a change of the rule is seen.)
    EXPECT_EQ(screens::sun_direction({0, 1, 0}, {-1, 0}, 30),
              (std::array<std::int32_t, 3>{-17320, 30000, 0}));
    EXPECT_EQ(screens::sun_direction({0, 1, 0}, {0, 1}, 45),
              (std::array<std::int32_t, 3>{0, 30000, 30000}));
}

TEST(scenery_sun, the_integer_rule_agrees_with_the_reference_over_a_sweep) {
    // Every offset and a sweep of directions in front of the ship (and the four sides); the error
    // is counted in pixels of a 832 wide window, and must stay under a tenth of one.
    double worst = 0;
    int n = 0;
    for (const auto& light : {std::array<int, 2>{-1, 0}, std::array<int, 2>{1, 0},
                              std::array<int, 2>{0, 1}, std::array<int, 2>{-7, -3}})
        for (int degrees = 1; degrees <= 30; degrees += 1)
            for (int yaw = -60; yaw <= 60; yaw += 6)
                for (int rise = -30; rise <= 30; rise += 6) {
                    const std::array<int, 3> d{
                        static_cast<int>(std::lround(1000 * std::tan(yaw * 0.0174533))), 1000,
                        static_cast<int>(std::lround(1000 * std::tan(rise * 0.0174533)))};
                    const auto got = screens::sun_direction(d, light, degrees);
                    const auto want = reference_sun(d, light, degrees);
                    if (got[1] < std::abs(got[0]) || 4 * got[1] < 3 * std::abs(got[2]))
                        continue; // (outside the 90 by 67 degrees of the window: not seen)
                    worst = std::max(worst, pixels_apart(got, want));
                    ++n;
                }
    EXPECT_GT(n, 1000);
    RecordProperty("worst_pixels", std::to_string(worst));
    EXPECT_LT(worst, 0.1);
    // Straight up and down, and a direction of the largest size.
    for (const auto& d : {std::array<int, 3>{0, 0, 1}, std::array<int, 3>{0, 0, -32768},
                          std::array<int, 3>{32767, 32767, 32767}}) {
        const auto got = screens::sun_direction(d, {-1, 0}, 25);
        const auto want = reference_sun(d, {-1, 0}, 25);
        for (std::size_t i = 0; i < 3; ++i)
            EXPECT_NEAR(got[i], static_cast<double>(want[i]), 2.0) << i;
    }
}

TEST(scenery_sun, the_sine_and_cosine_tables_are_the_angles_to_a_32768th) {
    for (int degrees = 0; degrees <= 90; ++degrees) {
        EXPECT_NEAR(screens::sun_sine(degrees),
                    std::sin(degrees * 3.14159265358979323846 / 180) * 32768, 0.5);
        EXPECT_EQ(screens::sun_cosine(degrees), screens::sun_sine(90 - degrees));
    }
    EXPECT_EQ(screens::sun_sine(-5), 0);
    EXPECT_EQ(screens::sun_sine(200), 32768);
}
