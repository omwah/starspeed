// The free eye of a wide fight: a place outside every ship and a full attitude that the view looks
// from instead of the ship's eye. What is held here is that it changes what is drawn and nothing of
// the fight: the hash is the same with it and without it, the ship (or craft) the eye is the view
// of is drawn from outside without a flash of its own being counted down, the ray makes the same
// two draws of chance, and the geometry is what it says (the eye looks at what it was aimed at, and
// places itself along a body's own axes).
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/flight/projection.h"
#include "games/common/screens/fight_view_wide.h"
#include "wide_fight_toys.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace toys = starspeed::test::toys;

constexpr std::int32_t fine = 256;

/// Puts a ship of the toy kind into the table at `index`, `x`, `y`, `z` whole units from the
/// origin.
void place(wide_fight& f, int index, std::int32_t x, std::int32_t y, std::int32_t z) {
    auto& w = f.world_ref();
    auto& b = w.bodies[static_cast<std::size_t>(index)];
    b.set_state(0x205);
    b.model = 0x100;
    b.at = {x * fine, y * fine, z * fine};
    b.previous = b.at;
    w.count = std::max(w.count, index + 1);
}

/// The player's ship as a fight makes it (a bare fight has none yet).
void equip(wide_fight& f) {
    auto& ship = f.world_ref().bodies[0];
    ship.set_state(0x105);
    ship.model = 1;
}

/// The player's ship 2,000 units behind its place, looking at it.
wide::free_eye behind_the_ship(const wide_fight& f) {
    return f.world_ref().eye_beside(0, {0, -2000, 300}, {0, 0, 0}).value();
}

/// The flash of every body of the table.
std::vector<std::uint8_t> flashes(const wide_fight& f) {
    std::vector<std::uint8_t> out;
    for (int i = 0; i < f.world_ref().count; ++i)
        out.push_back(f.world_ref().bodies[static_cast<std::size_t>(i)].flash);
    return out;
}

/// Where the body `to` is in the view of `eye` of `f`, in a picture of 320 by 200 (the last column
/// 319, the last row 199).
flight::screen_point shown(const wide_fight& f, int eye, int to) {
    const auto d = f.view_from_eye(eye, to);
    return flight::project_point_wide(f.view_projection(eye), d[0], d[1], d[2], 159, 99);
}

/// The index of every thing in a list of what is seen.
std::vector<int> indexes(const std::vector<screens::seen_wide>& seen) {
    std::vector<int> out;
    for (const auto& s : seen)
        if (!s.sky && !s.scenery)
            out.push_back(s.index);
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace

TEST(wide_free_eye, an_eye_aimed_at_a_place_has_it_in_the_middle_and_a_roll_turns_the_picture) {
    toys::rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 300, 0, 100); // off to the side of the line of sight
    const wide::vec at{-4000 * fine, -2500 * fine, 700 * fine};
    const wide::vec target = f.world_ref().bodies[2].at;
    for (const wide::angle roll : {0u, 0x10000000u, 0xC0000000u}) {
        f.set_free_eye(wide::wide_world::aimed_eye(0, at, target, roll));
        const auto middle = shown(f, 0, 2);
        EXPECT_TRUE(middle.in_front) << roll;
        EXPECT_NEAR(middle.x, 159, 1) << "what it is aimed at is in the middle, rolled or not";
        EXPECT_NEAR(middle.y, 99, 1);
    }
    // A thing off the line of sight is on another side of the picture for each roll.
    place(f, 3, 300, 3000, 100);
    std::vector<std::array<int, 2>> where;
    for (const wide::angle roll : {0u, 0x40000000u, 0x80000000u, 0xC0000000u}) {
        f.set_free_eye(wide::wide_world::aimed_eye(0, at, target, roll));
        const auto p = shown(f, 0, 3);
        ASSERT_TRUE(p.in_front);
        where.push_back({p.x, p.y});
    }
    for (std::size_t a = 0; a < where.size(); ++a)
        for (std::size_t b = a + 1; b < where.size(); ++b)
            EXPECT_NE(where[a], where[b]) << a << " " << b;
    // Aimed straight up or down, or at its own place, it still has an attitude.
    f.set_free_eye(wide::wide_world::aimed_eye(0, at, {at.x, at.y, at.z + 90000 * fine}));
    EXPECT_NE(f.view_projection(0), f.projection(0));
    EXPECT_EQ(wide::wide_world::aimed_eye(0, at, at).facing, wide::from_angles(0, 0, 0));
    // A place across the whole world is looked at as a place across a room.
    const wide::vec far_off{2000000000, 0, 0}, far_back{-2000000000, 0, 0};
    const auto across = wide::wide_world::aimed_eye(0, far_back, far_off);
    EXPECT_NEAR(across.facing[1], wide::one, 1 << 12) << "its nose is along +x";
    EXPECT_NEAR(across.facing[4], 0, 1 << 12);
}

TEST(wide_free_eye, an_eye_beside_a_ship_is_placed_along_the_ships_own_axes) {
    toys::rig r;
    wide_fight f(r.env(), {});
    auto& ship = f.world_ref().bodies[0];
    ship.at = {500 * fine, 200 * fine, 50 * fine};
    ship.set_angles(0x40000000u, 0, 0); // faces east
    // 1,000 units astern of an east-facing ship is 1,000 units west of it.
    const auto placed = f.world_ref().eye_beside(0, {0, -1000, 0}, {0, 0, 0});
    ASSERT_TRUE(placed);
    const auto eye = *placed;
    EXPECT_EQ(eye.viewer, 0);
    EXPECT_NEAR(eye.at.x, (500 - 1000) * fine, 2);
    EXPECT_NEAR(eye.at.y, 200 * fine, 2);
    EXPECT_NEAR(eye.at.z, 50 * fine, 2);
    // It looks east, at the ship.
    f.set_free_eye(eye);
    const auto middle = shown(f, 0, 0);
    EXPECT_TRUE(middle.in_front);
    EXPECT_NEAR(middle.x, 159, 1);
    EXPECT_NEAR(middle.y, 99, 1);
    EXPECT_NEAR(eye.facing[1], wide::one, 1 << 12) << "its nose is toward +x";
    // A body that is not in the table gives no eye (not one that is placed at the world's origin).
    EXPECT_FALSE(f.world_ref().eye_beside(-1, {0, 0, 0}, {0, 1, 0}));
    EXPECT_FALSE(f.world_ref().eye_beside(f.world_ref().capacity(), {0, 0, 0}, {0, 1, 0}));
    EXPECT_TRUE(f.world_ref().eye_beside(f.world_ref().capacity() - 1, {0, 0, 0}, {0, 1, 0}));
}

TEST(wide_free_eye, the_view_of_the_body_it_is_of_is_from_the_eye_and_every_other_view_is_not) {
    toys::rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 1000, 400, 0);
    place(f, 3, -300, 900, 0);
    const auto before = f.hash();
    const auto own_view = f.view_projection(0);
    const auto other_view = f.view_projection(3);
    const auto other_from = f.view_from_eye(3, 2);
    wide::view_window window;
    window.yaw = 0x4000;
    f.set_view_window(window);
    f.set_free_eye(behind_the_ship(f));
    EXPECT_EQ(f.hash(), before) << "a view is no part of the fight";
    EXPECT_TRUE(f.eye_is_free(0));
    EXPECT_FALSE(f.eye_is_free(3));
    EXPECT_TRUE(f.view_is_moved(0));
    // From the eye: 2,000 behind and 300 above the ship, so the ship is 2,000 ahead and 300 below.
    const auto d = f.view_from_eye(0, 0);
    EXPECT_EQ(d[0], 0);
    EXPECT_EQ(d[1], 2000);
    EXPECT_EQ(d[2], -300);
    EXPECT_NE(f.view_projection(0), own_view);
    EXPECT_NE(f.view_camera(0), f.camera(0));
    // (It wins over the window the ship looks out of.)
    EXPECT_EQ(f.world_ref().view_eye_at(0), f.free_eye()->at);
    EXPECT_EQ(f.world_ref().view_facing(0), f.free_eye()->facing);
    // The readings stay the ship's own.
    EXPECT_EQ(f.from_eye(0, 2), (std::array<std::int32_t, 3>{1000, 400, 0}));
    EXPECT_EQ(f.projection(0), own_view);
    // Another body's view is its own.
    EXPECT_EQ(f.view_projection(3), other_view);
    EXPECT_EQ(f.view_from_eye(3, 2), other_from);
    // A copy of the fight looks from the same place; the eye can be taken away.
    const auto copy = f.clone();
    EXPECT_EQ(copy->wide()->view_projection(0), f.view_projection(0));
    f.clear_free_eye();
    EXPECT_FALSE(f.eye_is_free(0));
    EXPECT_TRUE(f.view_is_moved(0)) << "the window is still there";
    f.clear_view_window();
    EXPECT_EQ(f.view_projection(0), own_view);
    EXPECT_EQ(f.hash(), before);
}

TEST(wide_free_eye, the_eye_may_be_the_view_of_a_craft_and_then_the_ships_view_is_not_moved) {
    toys::rig r;
    wide_fight f(r.env(), {});
    equip(f);
    place(f, 2, 1000, 400, 0);
    place(f, 3, -300, 900, 0);
    f.set_free_eye(f.world_ref().eye_beside(3, {0, -1500, 200}, {0, 0, 0}).value());
    EXPECT_TRUE(f.eye_is_free(3));
    EXPECT_FALSE(f.eye_is_free(0));
    EXPECT_EQ(f.view_projection(0), f.projection(0));
    const auto middle = shown(f, 3, 3);
    EXPECT_NEAR(middle.x, 159, 1);
    EXPECT_NEAR(middle.y, 99, 1);
    // The craft is drawn from outside; the ship, which the craft views as it always did, is too.
    const auto seen = screens::look_from_wide(f, 3);
    EXPECT_EQ(indexes(seen), (std::vector<int>{0, 2, 3}));
    f.clear_free_eye();
    EXPECT_EQ(indexes(screens::look_from_wide(f, 3)), (std::vector<int>{0, 2}));
}

TEST(wide_free_eye, a_blow_felt_by_the_ship_is_felt_in_the_axes_of_the_eye) {
    toys::rig r;
    wide_fight f(r.env(), {});
    const std::array<std::int32_t, 3> right{100, 0, 0}, ahead{0, 100, 0};
    const auto near = [](const std::array<std::int32_t, 3>& a,
                         const std::array<std::int32_t, 3>& b) {
        for (std::size_t i = 0; i < 3; ++i)
            if (std::abs(a[i] - b[i]) > 1)
                return false;
        return true;
    };
    // An eye that looks along the ship's own nose feels what the ship does.
    f.set_free_eye(f.world_ref().eye_beside(0, {0, -2000, 0}, {0, 0, 0}).value());
    EXPECT_TRUE(near(f.in_view(right), right));
    EXPECT_TRUE(near(f.in_view(ahead), ahead));
    // One that looks to the ship's right has what is on the ship's right ahead of it.
    f.set_free_eye(f.world_ref().eye_beside(0, {-2000, 0, 0}, {0, 0, 0}).value());
    EXPECT_TRUE(near(f.in_view(right), ahead)) << "the eye looks along the ship's right";
    EXPECT_TRUE(near(f.in_view(ahead), {-100, 0, 0})) << "what is ahead of the ship is to its left";
}

TEST(wide_free_eye,
     a_view_from_outside_draws_the_ship_and_changes_nothing_of_what_is_counted_down) {
    toys::rig plain_rig, outside_rig;
    wide_fight plain(plain_rig.env(), {}), outside(outside_rig.env(), {});
    for (auto* f : {&plain, &outside}) {
        equip(*f);
        place(*f, 2, 100, 1500, 0);
        place(*f, 3, -200, 1700, 40);
        place(*f, 4, 0, 2500, 0);
        auto& w = f->world_ref();
        w.bodies[0].flash = 5; // (a blow on the ship, which nothing counts down from its own eye)
        w.bodies[2].flash = 3;
        w.bodies[3].flash = static_cast<std::uint8_t>(-2);
    }
    outside.set_free_eye(behind_the_ship(outside));
    ASSERT_EQ(plain.hash(), outside.hash());

    const auto from_inside = screens::look_from_wide(plain, 0);
    const auto from_outside = screens::look_from_wide(outside, 0);
    EXPECT_EQ(indexes(from_inside), (std::vector<int>{2, 3, 4}));
    EXPECT_EQ(indexes(from_outside), (std::vector<int>{0, 2, 3, 4})) << "the tug is in the list";
    // (The turret, which is part of the ship, is never in it.)
    for (const auto& s : from_outside)
        EXPECT_NE(s.index, 1);
    // Frame after frame: the same bodies are counted down, and the ship's own flash is not.
    for (int frame = 0; frame < 8; ++frame) {
        EXPECT_EQ(flashes(plain), flashes(outside)) << frame;
        EXPECT_EQ(plain.hash(), outside.hash()) << frame;
        EXPECT_EQ(outside.world_ref().bodies[0].flash, 5) << frame;
        (void)screens::look_from_wide(plain, 0);
        (void)screens::look_from_wide(outside, 0);
    }
    EXPECT_EQ(flashes(plain)[2], 0) << "the hit ship's flash has run down";
    EXPECT_EQ(plain.hash(), outside.hash());
}

TEST(wide_free_eye, the_ship_is_drawn_from_the_views_own_count_of_a_blow_on_it) {
    toys::rig r;
    wide_fight f(r.env(), {});
    equip(f);
    place(f, 2, 100, 1500, 0);
    f.world_ref().bodies[0].flash = 9; // (never shown: it is the ship's own, held for good)
    f.set_free_eye(behind_the_ship(f));
    const auto tug_in = [](const std::vector<screens::seen_wide>& seen) {
        for (const auto& s : seen)
            if (!s.sky && !s.scenery && s.index == 0)
                return s;
        ADD_FAILURE() << "the ship is not in the view";
        return screens::seen_wide{};
    };
    const auto first = screens::look_from_wide(f, 0);
    EXPECT_EQ(tug_in(first).how, screens::seen_object::as::ship);
    EXPECT_FALSE(tug_in(first).lit) << "the ship's own flash is not the view's";
    EXPECT_EQ(tug_in(first).model, 1);
    // A blow on the hull is drawn bright for as many frames as it is told, then no more.
    f.show_viewer_flash(3);
    for (int frame = 0; frame < 3; ++frame)
        EXPECT_TRUE(tug_in(screens::look_from_wide(f, 0)).lit) << frame;
    EXPECT_FALSE(tug_in(screens::look_from_wide(f, 0)).lit);
    EXPECT_EQ(f.viewer_flash(), 0);
    // A blow on the shield is drawn as the shield's boxes, then the ship again.
    f.show_viewer_flash(-2);
    for (int frame = 0; frame < 2; ++frame)
        EXPECT_EQ(tug_in(screens::look_from_wide(f, 0)).how, screens::seen_object::as::shield)
            << frame;
    EXPECT_EQ(tug_in(screens::look_from_wide(f, 0)).how, screens::seen_object::as::ship);
    EXPECT_EQ(f.world_ref().bodies[0].flash, 9) << "the ship's own flash was never touched";
    // The count goes with the eye.
    f.show_viewer_flash(4);
    f.clear_free_eye();
    EXPECT_EQ(f.viewer_flash(), 0);
}

TEST(wide_free_eye, a_ship_being_destroyed_is_left_out_not_moved_on) {
    toys::rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 100, 1500, 0);
    auto& ship = f.world_ref().bodies[0];
    ship.set_state(0x8000); // (a blast: its next picture is counted by looking at it)
    ship.cooldown = 3;
    ship.model = 1;
    f.set_free_eye(behind_the_ship(f));
    const auto seen = screens::look_from_wide(f, 0);
    EXPECT_EQ(indexes(seen), (std::vector<int>{2}));
    EXPECT_EQ(f.world_ref().bodies[0].cooldown, 3);
    EXPECT_EQ(f.world_ref().bodies[0].model, 1);
}

TEST(wide_free_eye, a_beam_on_the_ship_goes_to_the_ship_from_outside_and_spreads_from_within) {
    toys::rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 300, 1500, 0);
    f.world_ref().beams = {{2, 0}};
    const auto inside = screens::beams_wide(f, f.view_projection(0), 0, 319, 199);
    ASSERT_EQ(inside.size(), 1u);
    EXPECT_EQ(inside[0].at[1], (std::array<std::int16_t, 2>{149, 199}));
    EXPECT_EQ(inside[0].at[2], (std::array<std::int16_t, 2>{169, 199}));
    f.set_free_eye(behind_the_ship(f));
    const auto outside = screens::beams_wide(f, f.view_projection(0), 0, 319, 199);
    ASSERT_EQ(outside.size(), 1u);
    const auto ship = shown(f, 0, 0);
    ASSERT_TRUE(ship.in_front);
    EXPECT_EQ(outside[0].at[1][0], ship.x);
    EXPECT_EQ(outside[0].at[1][1], ship.y);
    EXPECT_LT(outside[0].at[2][1], outside[0].at[1][1]) << "the second corner is raised";
    const auto from = shown(f, 0, 2);
    EXPECT_EQ(outside[0].at[0][0], from.x);
    EXPECT_EQ(outside[0].at[0][1], from.y);
}

TEST(wide_free_eye, a_ray_draws_the_same_two_numbers_of_chance_from_inside_and_from_outside) {
    toys::rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 300, 1500, 0);
    f.world_ref().ray = 2;
    // What is asked of the chance, and the numbers it gives, for each of the four edges.
    for (int edge = 0; edge < 4; ++edge) {
        struct asked {
            std::vector<int> limits;
            int edge;
        };
        const auto run = [&](bool from_outside) {
            if (from_outside)
                f.set_free_eye(behind_the_ship(f));
            else
                f.clear_free_eye();
            asked a{{}, edge};
            const auto shape =
                screens::ray_shape_wide(f, f.view_projection(0), 0, 2, 319, 199, [&a](int n) {
                    a.limits.push_back(n);
                    return n == 4 ? a.edge : n / 3;
                });
            return std::pair{a.limits, shape};
        };
        const auto [inside_limits, inside] = run(false);
        const auto [outside_limits, outside] = run(true);
        // Two draws, the edge and the place along it, of the same sizes.
        EXPECT_EQ(inside_limits.size(), 2u) << edge;
        EXPECT_EQ(outside_limits, inside_limits) << edge;
        // From outside the ray goes to the ship and starts where it does from inside.
        const auto gun = shown(f, 0, 2);
        EXPECT_EQ(outside.at[0], (std::array<std::int16_t, 2>{gun.x, gun.y})) << edge;
        EXPECT_EQ(outside.colour, 0x10);
        const auto ship = shown(f, 0, 0);
        EXPECT_EQ(outside.at[1][0], ship.x) << edge;
        EXPECT_EQ(outside.at[1][1], ship.y) << edge;
        // The shape from inside: the edge the chance picked (0 right, 1 bottom, 2 left, 3 top) at
        // the place it picked along it (a third of the edge's length here), 6 pixels wide.
        const std::array<std::array<std::int16_t, 2>, 4> from_edge{
            {{319, 66}, {106, 199}, {0, 66}, {106, 0}}};
        const auto& edge_at = from_edge[static_cast<std::size_t>(edge)];
        const bool along_x = edge == 1 || edge == 3;
        EXPECT_EQ(inside.at[1], edge_at) << edge;
        EXPECT_EQ(inside.at[2], along_x ? (std::array<std::int16_t, 2>{112, edge_at[1]})
                                        : (std::array<std::int16_t, 2>{edge_at[0], 72}))
            << edge;
        // From outside it is as wide, across the way the same edge's would run.
        EXPECT_EQ(outside.at[2],
                  along_x ? (std::array<std::int16_t, 2>{static_cast<std::int16_t>(ship.x + 6),
                                                         static_cast<std::int16_t>(ship.y)})
                          : (std::array<std::int16_t, 2>{static_cast<std::int16_t>(ship.x),
                                                         static_cast<std::int16_t>(ship.y + 6)}))
            << edge;
        EXPECT_NE(outside.at[2], outside.at[1]) << edge;
    }
}
