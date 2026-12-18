// The burn of a ship's drive, made as a mesh in the ship's model space: each glow's flame lies
// behind its point and about it, as long as the level says, white hot at the throat (a lamp) and
// darker to its tail; it flickers through its phases in turn and is the same mesh for the same
// level and phase; a glow that is not the throttle's burns whole at any level, and none burns at a
// level of 0.
#include "games/common/screens/drive_burn.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <vector>

using namespace starspeed::games;
using screens::cinematic_glow;

namespace {

const std::vector<cinematic_glow> glows{{{-151, -490, 26}, 48, 173, true},
                                        {{50, -490, 26}, 48, 173, true}};
const std::vector<std::array<std::uint8_t, 3>> cyan{{{138, 221, 224}}, {{138, 221, 224}}};

/// How far behind the glow's point (along the ship, in the model's +z) the burn reaches at most.
double reach(const present::mesh_model& m, const cinematic_glow& g) {
    double most = 0;
    for (const auto& part : m.parts)
        for (const auto& p : part.points)
            if (std::abs(p.x - g.at.x) <= 2.0 * g.radius)
                most = std::max(most, static_cast<double>(p.z) + g.at.y);
    return most;
}

bool same(const present::mesh_model& a, const present::mesh_model& b) {
    if (a.parts.size() != b.parts.size())
        return false;
    for (std::size_t i = 0; i < a.parts.size(); ++i) {
        const auto &p = a.parts[i], &q = b.parts[i];
        if (p.indices != q.indices || p.colour != q.colour || p.lamp != q.lamp ||
            p.points.size() != q.points.size())
            return false;
        for (std::size_t k = 0; k < p.points.size(); ++k)
            if (p.points[k].x != q.points[k].x || p.points[k].y != q.points[k].y ||
                p.points[k].z != q.points[k].z)
                return false;
    }
    return true;
}

} // namespace

TEST(drive_burn, each_flame_lies_behind_its_glow_and_about_it) {
    const auto m = screens::drive_burn(glows, 100, 0, cyan);
    // (Four bands of each flame: the throat and the band out of the bell are lamps.)
    ASSERT_EQ(m.parts.size(), 12u);
    std::size_t lamps = 0;
    for (const auto& part : m.parts) {
        lamps += part.lamp ? 1 : 0;
        ASSERT_FALSE(part.indices.empty());
        ASSERT_EQ(part.indices.size() % 3, 0u);
        for (const auto i : part.indices)
            ASSERT_LT(i, part.points.size());
        // Each point is by one of the glows: behind it (the model's +z is astern), and no farther
        // across than its radius and a little.
        for (const auto& p : part.points) {
            bool near_one = false;
            for (const auto& g : glows) {
                const double across = std::hypot(p.x - g.at.x, p.y - g.at.z);
                const double back = p.z + g.at.y; // (the model's z is the ship's -y)
                near_one = near_one || (across <= 1.0 * g.radius && back >= -0.01);
            }
            EXPECT_TRUE(near_one) << p.x << " " << p.y << " " << p.z;
        }
    }
    EXPECT_EQ(lamps, 4u);
    // The throat is white hot, the tail dark: brighter at the bell than at the end.
    const auto light = [](const present::mesh_model::part& p) {
        return p.colour[0] + p.colour[1] + p.colour[2];
    };
    EXPECT_GT(light(m.parts[0]), light(m.parts[3]));
    EXPECT_GT(light(m.parts[3]), light(m.parts[5]));
}

TEST(drive_burn, it_is_longer_and_brighter_as_the_level_rises) {
    const auto low = screens::drive_burn(glows, 20, 0, cyan);
    const auto full = screens::drive_burn(glows, 100, 0, cyan);
    EXPECT_NEAR(reach(full, glows[0]), screens::drive_burn_length(48, 100), 1.0);
    EXPECT_NEAR(reach(low, glows[0]), screens::drive_burn_length(48, 20), 1.0);
    EXPECT_GT(screens::drive_burn_length(48, 100), 3 * screens::drive_burn_length(48, 20) / 2);
    EXPECT_EQ(screens::drive_burn_length(48, 100), 48 * 12);
    const auto light = [](const present::mesh_model& m, std::size_t band) {
        return m.parts[band].colour[0] + m.parts[band].colour[1] + m.parts[band].colour[2];
    };
    for (std::size_t band = 0; band < 6; ++band)
        EXPECT_GT(light(full, band), light(low, band)) << band;
}

TEST(drive_burn, it_flickers_through_its_phases_and_is_the_same_each_time) {
    EXPECT_EQ(screens::drive_burn_phase(0), 0);
    EXPECT_EQ(screens::drive_burn_phase(screens::drive_burn_ticks_a_phase), 1);
    EXPECT_EQ(
        screens::drive_burn_phase(screens::drive_burn_ticks_a_phase * screens::drive_burn_phases),
        0);
    for (int phase = 0; phase < screens::drive_burn_phases; ++phase) {
        EXPECT_TRUE(same(screens::drive_burn(glows, 70, phase, cyan),
                         screens::drive_burn(glows, 70, phase, cyan)));
        EXPECT_FALSE(same(screens::drive_burn(glows, 70, phase, cyan),
                          screens::drive_burn(glows, 70, (phase + 1) % 4, cyan)));
    }
}

TEST(drive_burn, a_glow_not_the_throttles_burns_whole_and_none_burns_at_nothing) {
    auto whole = glows;
    for (auto& g : whole)
        g.throttle = false;
    EXPECT_TRUE(
        same(screens::drive_burn(whole, 5, 1, cyan), screens::drive_burn(glows, 100, 1, cyan)));
    EXPECT_TRUE(screens::drive_burn(glows, 0, 0, cyan).parts.empty());
    // (A glow with no colour given is white.)
    const auto white = screens::drive_burn(glows, 100, 0, {});
    ASSERT_FALSE(white.parts.empty());
    EXPECT_FLOAT_EQ(white.parts[3].colour[0], white.parts[3].colour[2]);
}
