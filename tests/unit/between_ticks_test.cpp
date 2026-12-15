// What a picture drawn between the ticks keeps that one at a tick does not: the parts of a unit of
// every place a wide fight's look gives (so that a body drawn between its whole units does not
// step from one to the next), a mesh placed by them, and the dust seen from an eye drawn where the
// specks were not last moved to. At a tick nothing changes: the parts are 0, a mesh with none is
// placed exactly as before, and dust with no shift is seen as it is.
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/flight/sky.h"
#include "games/common/present/mesh_painter.h"
#include "games/common/screens/fight_view_wide.h"
#include "unit/mesh_scenes.h"
#include "wide_fight_toys.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace toys = starspeed::test::toys;

/// A ship of the toy kind at `at` (fine units).
void place(combat::wide_fight& f, int index, combat::wide::vec at) {
    auto& w = f.world_ref();
    auto& b = w.bodies[static_cast<std::size_t>(index)];
    b.set_state(0x205);
    b.model = 0x100;
    b.at = b.previous = at;
    w.count = std::max(w.count, index + 1);
}

const screens::seen_wide* find(const std::vector<screens::seen_wide>& seen, int index) {
    for (const auto& s : seen)
        if (!s.sky && !s.scenery && s.index == index)
            return &s;
    return nullptr;
}

} // namespace

TEST(between_ticks, a_look_keeps_the_parts_of_a_unit_only_where_it_is_asked_for) {
    toys::rig r;
    combat::wide_fight f(r.env(), {});
    auto& ship = f.world_ref().bodies[0];
    ship.set_state(0x105);
    ship.model = 1;
    ship.at = ship.previous = {37, -1000, 5}; // (fine units: parts of a unit)
    // Ahead, by whole units and a part of one on every axis, the part below the eye's on z.
    place(f, 2, {300 * 256 + 37 + 64, 1800 * 256 - 1000 + 200, -40 * 256 + 5 - 3});
    const auto plain = screens::look_from_wide(f, 0, false, {}, false);
    const auto fine = screens::look_from_wide(f, 0, false, {}, false, true);
    const auto* a = find(plain, 2);
    const auto* b = find(fine, 2);
    ASSERT_TRUE(a && b);
    // The whole units are the same either way; the parts are only in the look that asked.
    EXPECT_EQ(a->x, b->x);
    EXPECT_EQ(a->y, b->y);
    EXPECT_EQ(a->z, b->z);
    EXPECT_EQ(a->part, (std::array<std::int32_t, 3>{0, 0, 0}));
    const auto eye = f.world_ref().view_eye_at(0);
    const auto& at = f.world_ref().bodies[2].at;
    // Whole units and their parts give the offset exactly (the parts 0 to under 1).
    for (std::size_t k = 0; k < 3; ++k) {
        const std::int64_t offset = k == 0   ? std::int64_t{at.x} - eye.x
                                    : k == 1 ? std::int64_t{at.y} - eye.y
                                             : std::int64_t{at.z} - eye.z;
        const int whole = k == 0 ? b->x : k == 1 ? b->y : b->z;
        EXPECT_GE(b->part[k], 0);
        EXPECT_LT(b->part[k], 256);
        EXPECT_EQ(std::int64_t{whole} * 256 + b->part[k], offset) << k;
    }
    EXPECT_EQ(b->part[2], 253) << "below the eye by 3 fine units: a unit less 3/256";
}

TEST(between_ticks,
     a_mesh_with_parts_of_a_unit_is_placed_that_much_further_and_one_without_as_before) {
    const auto view = test::straight_view(320, 200);
    auto whole = test::object_at(10, 400, -5, test::identity_q15());
    const auto before = present::place_mesh(view, whole, 320, 200, 2);
    auto parted = whole;
    parted.part = {0, 0, 0};
    const auto same = present::place_mesh(view, parted, 320, 200, 2);
    EXPECT_EQ(before.clip, same.clip) << "no parts: the placement is the whole numbers' exactly";
    EXPECT_EQ(before.centre, same.centre);
    // A half unit across: half way between the whole places at x and x + 1.
    parted.part = {0.5f, 0, 0};
    auto next = whole;
    next.x = whole.x + 1;
    const auto half = present::place_mesh(view, parted, 320, 200, 2);
    const auto one = present::place_mesh(view, next, 320, 200, 2);
    const auto p0 = before.project({0, 0, 0}), ph = half.project({0, 0, 0}),
               p1 = one.project({0, 0, 0});
    ASSERT_TRUE(p0 && ph && p1);
    EXPECT_GT((*p1)[0], (*p0)[0]);
    EXPECT_NEAR((*ph)[0], ((*p0)[0] + (*p1)[0]) / 2, 1e-6);
    EXPECT_NEAR((*ph)[1], (*p0)[1], 1e-6);
    // Moved by a sixteenth of a unit at a time, a mesh moves on the picture evenly, where whole
    // units would leave it standing and then jump.
    double last = (*p0)[0];
    for (int k = 1; k <= 16; ++k) {
        parted.part = {static_cast<float>(k) / 16, 0, 0};
        const auto at = present::place_mesh(view, parted, 320, 200, 2).project({0, 0, 0});
        ASSERT_TRUE(at);
        EXPECT_NEAR((*at)[0] - last, ((*p1)[0] - (*p0)[0]) / 16, 1e-6) << k;
        last = (*at)[0];
    }
}

TEST(between_ticks, dust_seen_from_a_shifted_eye_moves_as_the_eye_would_and_stays_where_it_is) {
    games::flight::dust dust;
    games::flight::dust::options o;
    o.count = 200;
    o.box = 512;
    o.near = 32;
    dust.scatter(o);
    const auto specks_before = dust.specks();
    const auto camera = games::flight::identity();
    std::vector<games::flight::dust::speck> plain, unshifted, shifted, moved;
    dust.project(camera, 256, plain);
    dust.project(camera, 256, unshifted, false, {}, {0, 0, 0});
    ASSERT_EQ(plain.size(), unshifted.size());
    for (std::size_t i = 0; i < plain.size(); ++i)
        EXPECT_TRUE(plain[i].x == unshifted[i].x && plain[i].y == unshifted[i].y &&
                    plain[i].level == unshifted[i].level);
    // Seen 30 units back along y is what the dust shows once the eye has moved 30 units back.
    // With the finer places too: the eye 30 units and 100 256ths back, the specks seen shifted by
    // the whole units and placed finer by what is left from the shifted place (100 256ths) are
    // the specks moved by the eye's whole units and placed finer by the same part: the shift and
    // the finer offset never count the same move twice.
    const std::array<std::int32_t, 3> part{0, -100, 0};
    dust.project(camera, 256, shifted, false, part, {0, 30, 0});
    auto copy = dust;
    copy.advance(0, -30, 0);
    copy.project(camera, 256, moved, false, part);
    ASSERT_EQ(shifted.size(), moved.size());
    for (std::size_t i = 0; i < shifted.size(); ++i)
        EXPECT_TRUE(shifted[i].x == moved[i].x && shifted[i].y == moved[i].y &&
                    shifted[i].fx == moved[i].fx && shifted[i].fy == moved[i].fy)
            << i;
    // The specks themselves are where they were.
    ASSERT_EQ(dust.specks().size(), specks_before.size());
    for (std::size_t i = 0; i < specks_before.size(); ++i)
        EXPECT_TRUE(dust.specks()[i].x == specks_before[i].x &&
                    dust.specks()[i].y == specks_before[i].y &&
                    dust.specks()[i].z == specks_before[i].z);
}
