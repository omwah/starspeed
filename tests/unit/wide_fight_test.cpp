// The wide fight behind the interface and what is seen of it: the table read as copies, the camera
// from the attitude, the things in view at any distance, the beams, and a fight run through
// `fight_sim` alone.
#include "games/common/flight/projection.h"
#include "games/common/flight/sky.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/space3d/trig.h"
#include "games/dos16/space3d/object_renderer.h"
#include "games/wide/combat/wide_fight.h"
#include "games/wide/screens/fight_view_wide.h"
#include "games/wide/screens/real_turns.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;

namespace {
// A collision table where every model is one 100-unit box around its centre.
constexpr std::uint16_t box_base = 0x100, box_pointers = box_base + 0x888;

std::vector<std::uint8_t> box_table() {
    std::vector<std::uint8_t> d(0x8B2, 0);
    auto put = [&](std::uint16_t addr, int v) {
        const std::size_t at = addr - box_base;
        d[at] = static_cast<std::uint8_t>(v);
        d[at + 1] = static_cast<std::uint8_t>(v >> 8);
    };
    const std::uint16_t box = box_base, pointers = box_base + 0x98,
                        species_pointers = box_base + 0x144;
    const int values[6] = {-50, -50, -50, 100, 100, 100};
    for (int i = 0; i < 6; ++i)
        put(static_cast<std::uint16_t>(box + 2 * i), values[i]);
    put(box + 12, -0x8000);
    for (int m = 0; m < 128; ++m) {
        if (pointers + 2 * m < box_base + 0x8B2)
            put(static_cast<std::uint16_t>(pointers + 2 * m), box);
    }
    for (int m = 0; m < 16; ++m)
        put(static_cast<std::uint16_t>(species_pointers + 2 * m), box);
    put(box_pointers, pointers);
    put(box_pointers + 4 + 2 * 2, species_pointers);
    return d;
}

std::vector<std::uint8_t> weapon_table() {
    return {0x90,          0x01, 100, 0, 0, 0, /*parts*/ 0, 0, 2, 0, /*guidance*/ 0, 1, 0, 0,
            /*speed*/ 100, 100,  200, 0};
}

/// Three ships that fly toward the player's and turn after it, as simple as one can be, for the
/// wide world.
class toy_species final : public wide_enemy_species {
public:
    int number() const override { return 2; }
    void spawn_wide(wide::wide_world& w, int, int) const override {
        for (int k = 0; k < 3; ++k) {
            const int n = w.allocate();
            if (n < 0)
                return;
            auto& b = w.bodies[static_cast<std::size_t>(n)];
            b.set_state(0x205);
            b.model = 0x100;
            b.at = {(k * 400 - 400) * 256, 1500 * 256, k * 50 * 256};
            b.previous = b.at;
            b.hull = 100, b.radius = 40, b.speed = 20, b.top_speed = 40, b.turn_rate = 2048;
            b.set_angles(0x80000000u, 0, 0);
        }
    }
    void think_wide(wide::wide_world& w, int index, const senses&) const override {
        auto& b = w.bodies[static_cast<std::size_t>(index)];
        const auto a = w.aim_at(index, 0);
        b.want_yaw = a.yaw_error;
        b.want_pitch = a.pitch_error;
    }
};

/// What a fight is made of: the tables and a fresh generator for each world.
struct rig {
    weapon_stats weapons{weapon_table()};
    flight::flight_math math{space3d::computed_sine_table()};
    space3d::trig trig{space3d::computed_trig_tables().tables,
                       space3d::computed_trig_tables().octants};
    hit_boxes boxes{box_table(), box_base, box_pointers};
    core::msc_lcg rng{7};
    environment env() { return {&math, &trig, &boxes, &rng, 2, 4, 4, &weapons, false, {}, {}, {}}; }
};

constexpr std::int32_t fine = 256;

/// How far the original's camera is from the rotation itself: its sine table has a word for each
/// 8 units of angle, taken in the middle of the step, so even the level camera is 13 off.
constexpr int table_error = 24;

/// Puts a ship of the toy kind into the table at `index`, `units` away along each axis.
void place(wide_fight& f, int index, std::int32_t x, std::int32_t y, std::int32_t z) {
    auto& w = f.world_ref();
    auto& b = w.bodies[static_cast<std::size_t>(index)];
    b.set_state(0x205);
    b.model = 0x100;
    b.at = {x * fine, y * fine, z * fine};
    b.previous = b.at;
    w.count = std::max(w.count, index + 1);
}

fight_setup practice_setup() {
    fight_setup s;
    s.level = 1;
    s.system_number = 3;
    s.eye = {0, 12, 3};
    return s;
}

/// The largest difference between the elements of two matrices.
template <class A, class B> int largest_difference(const A& a, const B& b) {
    int most = 0;
    for (std::size_t i = 0; i < 9; ++i) {
        const int x = a[i], y = b[i];
        most = std::max(most, x < y ? y - x : x - y);
    }
    return most;
}
int largest_difference(const space3d::mat3& a, const space3d::mat3& b) {
    int most = 0;
    for (std::size_t r = 0; r < 3; ++r)
        for (std::size_t c = 0; c < 3; ++c)
            most = std::max(most, std::abs(a[r][c] - b[r][c]));
    return most;
}

struct pose_angles {
    std::uint16_t heading, pitch, roll;
};
const std::vector<pose_angles> poses = {{0, 0, 0},
                                        {0x1234, 0x0A00, 0x0500},
                                        {0xC000, 0xF800, 0x2000},
                                        {0x4000, 0x0000, 0xE000},
                                        {0x9ABC, 0x3000, 0x1000},
                                        {0x0123, 0xD000, 0xF123}};
} // namespace

TEST(wide_fight, the_camera_of_a_pose_from_16_bit_angles_is_what_the_screen_makes_of_them) {
    rig r;
    for (const auto& p : poses) {
        const auto facing = wide::from_angles(static_cast<std::uint32_t>(p.heading) << 16,
                                              static_cast<std::uint32_t>(p.pitch) << 16,
                                              static_cast<std::uint32_t>(p.roll) << 16);
        const auto view = space3d::rotation_zyx(r.trig, p.heading,
                                                static_cast<std::uint16_t>(0 - p.pitch), p.roll);
        EXPECT_LE(largest_difference(camera_of(facing), view), table_error)
            << p.heading << " " << p.pitch << " " << p.roll;
        const auto thing = space3d::object_orientation(
            r.trig, static_cast<std::uint16_t>(0 - p.heading), p.pitch, p.roll);
        EXPECT_LE(largest_difference(orientation_of(facing), thing), table_error);
        const auto project =
            flight::matrix_from_angles(r.math, p.heading, static_cast<std::uint16_t>(0 - p.pitch),
                                       static_cast<std::uint16_t>(0 - p.roll));
        EXPECT_LE(largest_difference(projection_of(facing), project), 8);
        const auto flown = flight::matrix_from_angles(r.math, p.heading, p.pitch, p.roll);
        EXPECT_LE(largest_difference(flown_of(facing), flown), 8);
    }
}

TEST(wide_fight, a_craft_that_pitched_over_backwards_has_the_camera_the_screen_turns_about) {
    rig r;
    // The screen looks out of such a craft turned about and rolled the other way round.
    for (const std::uint16_t pitch : {0x5000, 0x6800, 0x9800, 0xB000}) {
        wide_fight f(r.env(), {});
        const std::uint16_t heading = 0x2345, roll = 0x0700;
        f.world_ref().bodies[0].set_angles(static_cast<std::uint32_t>(heading) << 16,
                                           static_cast<std::uint32_t>(pitch) << 16,
                                           static_cast<std::uint32_t>(roll) << 16);
        const auto view =
            space3d::rotation_zyx(r.trig, static_cast<std::uint16_t>(heading + 0x8000),
                                  static_cast<std::uint16_t>(0 - (0x8000 - pitch)),
                                  static_cast<std::uint16_t>(0x8000 - roll));
        EXPECT_LE(largest_difference(f.camera(0), view), table_error) << pitch;
    }
}

namespace {
/// The largest difference between a Q15 matrix and a real one times 32768.
double real_difference(const space3d::real_mat3& real, const space3d::mat3& q15) {
    double most = 0;
    for (std::size_t r = 0; r < 3; ++r)
        for (std::size_t c = 0; c < 3; ++c)
            most = std::max(most, std::abs(real[r][c] * 32768.0 - q15[r][c]));
    return most;
}
} // namespace

TEST(wide_fight, the_real_camera_of_a_pose_is_its_q15_camera_unrounded) {
    // The packs' painters of meshes take the attitudes unrounded: the same matrices as the Q15
    // ones made of them, within the half a step their rounding takes (and the one that holds 1.0
    // to 32767); the 16-bit angles' twins are the original's rotations but for its tables' error.
    rig r;
    for (const auto& p : poses) {
        const auto facing = wide::from_angles(static_cast<std::uint32_t>(p.heading) << 16,
                                              static_cast<std::uint32_t>(p.pitch) << 16,
                                              static_cast<std::uint32_t>(p.roll) << 16);
        EXPECT_LE(real_difference(screens::real_camera_of(facing), camera_of(facing)), 1.0);
        EXPECT_LE(real_difference(screens::real_orientation_of(facing), orientation_of(facing)),
                  1.0);
        const auto view = space3d::rotation_zyx(r.trig, p.heading, p.pitch, p.roll);
        EXPECT_LE(real_difference(screens::real_rotation_zyx(p.heading, p.pitch, p.roll), view),
                  table_error)
            << p.heading << " " << p.pitch << " " << p.roll;
        const auto thing = space3d::object_orientation(r.trig, p.heading, p.pitch, p.roll);
        EXPECT_LE(
            real_difference(screens::real_object_orientation(p.heading, p.pitch, p.roll), thing),
            table_error);
    }
    // The view's camera, a craft pitched over backwards (turned about) and a window's turn too.
    for (const std::uint16_t pitch : {0x0800, 0x6800, 0xB000}) {
        wide_fight f(r.env(), {});
        f.world_ref().bodies[0].set_angles(0x23450000u, static_cast<std::uint32_t>(pitch) << 16,
                                           0x07000000u);
        EXPECT_LE(real_difference(screens::real_view_camera(f, 0), f.view_camera(0)), 1.0) << pitch;
        wide::view_window window;
        window.yaw = 0x2000, window.pitch = 0x0400;
        f.set_view_window(window);
        EXPECT_LE(real_difference(screens::real_view_camera(f, 0), f.view_camera(0)), 1.0) << pitch;
    }
}

TEST(wide_fight, the_table_is_read_as_copies_with_16_bit_angles_and_whole_units) {
    rig r;
    wide_fight f(r.env(), {});
    place(f, 3, 100000, -250000, 7);
    auto& b = f.world_ref().bodies[3];
    b.at.z = -1; // one fine unit below the origin plane: its whole unit is -1, not 0
    b.previous = {5 * fine + 3, 0, 0};
    b.set_angles(0x12340000u, 0x0A000000u, 0xF0000000u);
    b.speed = 70000, b.top_speed = 90000, b.hull = 123456, b.radius = 321, b.target = 2;
    b.flash = 3, b.light = 5, b.weapons = 4, b.kind = 9, b.launch_type = 2;
    const auto s = f.at(3);
    EXPECT_EQ(s.x, 100000);
    EXPECT_EQ(s.y, -250000);
    EXPECT_EQ(s.z, -1);
    EXPECT_EQ(s.previous_x, 5);
    EXPECT_EQ(s.heading, 0x1234);
    EXPECT_EQ(s.pitch, 0x0A00);
    EXPECT_EQ(s.roll, 0xF000);
    EXPECT_EQ(s.speed, 70000);
    EXPECT_EQ(s.top_speed, 90000);
    EXPECT_EQ(s.hull, 123456);
    EXPECT_EQ(s.radius, 321);
    EXPECT_EQ(s.target, 2);
    EXPECT_EQ(s.state(), 0x205);
    EXPECT_EQ(s.flash, 3);
    EXPECT_EQ(s.light, 5);
    EXPECT_EQ(s.launch_type, 2);
    EXPECT_EQ(f.count(), 4);
    EXPECT_EQ(f.capacity(), f.world_ref().capacity());
}

TEST(wide_fight, the_offset_from_the_eye_to_a_ship_at_the_far_end_of_the_world_does_not_wrap) {
    rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 0, 0, 0);
    // The ship's place is 1.5 * 2^30 fine units out one way and the eye's the other: further apart
    // than 32 bits can say.
    f.world_ref().bodies[0].at = {-1'600'000'000, 0, 0};
    f.world_ref().bodies[2].at = {1'600'000'000, 0, 0};
    EXPECT_EQ(f.from_eye(0, 2)[0], 3'200'000'000ll / fine > 0x7FFFFFFF
                                       ? 0x7FFFFFFF
                                       : static_cast<int>(3'200'000'000ll / fine));
    EXPECT_GT(f.from_eye(0, 2)[0], 0);
    EXPECT_EQ(f.from_eye(0, 0)[0], 0);
    EXPECT_LT(f.from_eye(2, 0)[0], 0);
}

TEST(wide_fight, speeds_are_not_cut_to_16_bits_and_the_viewpoint_goes_where_it_is_sent) {
    rig r;
    wide_fight f(r.env(), {});
    f.set_speed(0, 70000);
    f.set_top_speed(0, 80000);
    EXPECT_EQ(f.at(0).speed, 70000);
    EXPECT_EQ(f.at(0).top_speed, 80000);
    f.set_viewpoint(1);
    EXPECT_EQ(f.viewpoint(), 1);
    EXPECT_EQ(f.world_ref().viewpoint, 1);
    ASSERT_NE(f.wide(), nullptr);
    EXPECT_EQ(f.dos(), nullptr);
}

TEST(wide_fight, a_copy_is_independent_of_the_fight_it_was_made_from) {
    rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 400, 0, 0);
    const auto copy = f.clone();
    ASSERT_NE(copy->wide(), nullptr);
    EXPECT_EQ(copy->hash(), f.hash());
    f.set_speed(2, 99);
    f.world_ref().bodies[2].at.x += 1000 * fine;
    EXPECT_EQ(copy->at(2).speed, 0);
    EXPECT_EQ(copy->at(2).x, 400);
    EXPECT_EQ(f.at(2).x, 1400);
    copy->set_speed(0, 12);
    EXPECT_EQ(f.at(0).speed, 0);
}

TEST(wide_fight, a_ship_100000_units_off_is_seen_where_it_is_and_one_at_40000_is_projected_wide) {
    rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 20000, 100000, 0);
    place(f, 3, -4000, 40000, 3000);
    place(f, 4, 0, 40000, 0);
    f.world_ref().bodies[4].model = 0x80; // a part that is only a place to be hit
    place(f, 5, 0, 70000, 0);
    f.world_ref().bodies[5].set_state(0); // an empty place
    const auto seen = screens::look_from_wide(f, 0);
    ASSERT_EQ(seen.size(), 2u);
    // Farthest first.
    EXPECT_EQ(seen[0].index, 2);
    EXPECT_EQ(seen[0].x, 20000 - f.world_ref().eye_at(0).x / fine);
    EXPECT_EQ(seen[0].y, 100000 - f.world_ref().eye_at(0).y / fine);
    EXPECT_EQ(seen[1].index, 3);
    EXPECT_EQ(seen[1].z, 3000 - f.world_ref().eye_at(0).z / fine);
    // Nothing wraps: the far ship lies ahead of a level camera and is in front of it.
    const auto camera = f.projection(0);
    const auto far = flight::project_point_wide(camera, seen[0].x, seen[0].y, seen[0].z, 160, 100);
    EXPECT_TRUE(far.in_front);
    EXPECT_GT(far.x, 160);
    const auto near_one =
        flight::project_point_wide(camera, seen[1].x, seen[1].y, seen[1].z, 160, 100);
    EXPECT_TRUE(near_one.in_front);
    EXPECT_LT(near_one.x, 160);
    EXPECT_LT(near_one.y, 100); // above the middle
}

TEST(wide_fight, ships_as_far_as_each_other_keep_the_tables_order_and_the_flash_runs_down) {
    rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 1000, 0, 0);
    place(f, 3, -1000, 0, 0);
    place(f, 4, 0, 2000, 0);
    auto& w = f.world_ref();
    w.bodies[4].flash = 2;
    w.bodies[3].flash = static_cast<std::uint8_t>(-1); // a struck shield
    const auto seen = screens::look_from_wide(f, 0, false);
    ASSERT_EQ(seen.size(), 3u);
    EXPECT_EQ(seen[0].index, 4);
    EXPECT_EQ(seen[1].index, 2);
    EXPECT_EQ(seen[2].index, 3);
    EXPECT_TRUE(seen[0].lit);
    EXPECT_EQ(seen[0].how, screens::seen_object::as::ship);
    EXPECT_EQ(w.bodies[4].flash, 1);
    EXPECT_EQ(seen[2].how, screens::seen_object::as::shield);
    EXPECT_FALSE(seen[2].lit);
    EXPECT_EQ(w.bodies[3].flash, 0);
    // The ships of the owner that is tipped are drawn nose down by that much, those of another not.
    place(f, 5, 500, 500, 0);
    w.bodies[5].set_state(0x305);
    const auto tipped = screens::look_from_wide(f, 0, false, {2, 0x0400});
    const auto level = screens::look_from_wide(f, 0, false);
    const auto find = [](const std::vector<screens::seen_wide>& v, int index) {
        return *std::find_if(v.begin(), v.end(),
                             [index](const screens::seen_wide& s) { return s.index == index; });
    };
    EXPECT_EQ(find(tipped, 5).orientation, find(level, 5).orientation);
    // Tipped is a pitch of the ship about its own right axis (nose down by that much), not a roll
    // or a turn of the world.
    const auto nose_down = wide::turned(w.bodies[2].facing, 0, 0x0400u << 16, 0);
    EXPECT_EQ(find(tipped, 2).orientation, orientation_of(nose_down));
    const auto rolled = wide::turned(w.bodies[2].facing, 0, 0, 0x0400u << 16);
    EXPECT_NE(find(tipped, 2).orientation, orientation_of(rolled));
}

TEST(wide_fight, an_explosion_seen_from_far_is_drawn_as_if_the_scene_were_smaller) {
    screens::seen_wide item;
    item.how = screens::seen_object::as::explosion;
    item.radius = 0x100;
    item.x = 4000, item.y = -8000, item.z = 400000;
    screens::shrink_explosion_wide(item);
    EXPECT_EQ(item.x, 1000);
    EXPECT_EQ(item.y, -2000);
    EXPECT_EQ(item.z, 100000);
}

TEST(wide_fight, the_beams_run_from_the_shooter_to_the_target_and_spread_on_what_is_flown) {
    rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 3000, 90000, 0);
    place(f, 3, -300, 1500, 0);
    f.world_ref().beams = {{2, 3}, {3, 0}};
    const auto camera = f.projection(0);
    const auto beams = screens::beams_wide(f, camera, 0, 319, 199);
    ASSERT_EQ(beams.size(), 2u);
    EXPECT_EQ(beams[0].colour, 0x0D);
    const auto from = flight::project_point_wide(camera, f.from_eye(0, 2)[0], f.from_eye(0, 2)[1],
                                                 f.from_eye(0, 2)[2], 159, 99);
    EXPECT_EQ(beams[0].at[0][0], from.x);
    EXPECT_EQ(beams[0].at[0][1], from.y);
    const auto target = flight::project_point_wide(camera, f.from_eye(0, 3)[0], f.from_eye(0, 3)[1],
                                                   f.from_eye(0, 3)[2], 159, 99);
    EXPECT_EQ(beams[0].at[1][0], target.x);
    // The second corner is raised above the target.
    EXPECT_LT(beams[0].at[2][1], beams[0].at[1][1]);
    // On what is flown the beam spreads to the foot of the view.
    EXPECT_EQ(beams[1].at[1], (std::array<std::int16_t, 2>{149, 199}));
    EXPECT_EQ(beams[1].at[2], (std::array<std::int16_t, 2>{169, 199}));
}

TEST(wide_fight, a_ray_runs_from_the_part_to_a_place_on_one_of_the_edges) {
    rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 0, 5000, 0);
    f.world_ref().ray = 2;
    ASSERT_TRUE(f.ray().has_value());
    EXPECT_FALSE(f.ray_struck());
    const auto shape = screens::ray_shape_wide(f, f.projection(0), 0, 2, 319, 199,
                                               [](int n) { return n == 4 ? 1 : n / 2; });
    EXPECT_EQ(shape.colour, 0x10);
    EXPECT_EQ(shape.at[0][0], 159);
    EXPECT_EQ(shape.at[1][1], 199);
    EXPECT_EQ(shape.at[2][0], shape.at[1][0] + 6);
    f.world_ref().ray = wide::wide_world::ray_struck;
    EXPECT_TRUE(f.ray_struck());
}

TEST(wide_fight, the_target_is_shown_four_radii_away_whatever_its_size) {
    rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 0, 500, 0);
    auto& b = f.world_ref().bodies[2];
    b.radius = 100, b.category = 5, b.flash = 1, b.light = 0x05;
    const auto small = screens::show_target_wide(f, 2, 0x1234);
    EXPECT_EQ(small.model, 0x100);
    EXPECT_EQ(small.heading, 0x1234);
    EXPECT_TRUE(small.lit);
    EXPECT_LT(small.y, 0);
    EXPECT_LT(small.z, 0);
    EXPECT_EQ(small.animation[1], 1);
    EXPECT_EQ(small.animation[2], 0);
    EXPECT_EQ(small.animation[3], 1);
    // A body whose four radii do not fit 16 bits is shown as far, not wrapped.
    b.radius = 30000;
    const auto big = screens::show_target_wide(f, 2, 0);
    EXPECT_LT(big.y, small.y);
    EXPECT_LT(big.z, small.z);
    EXPECT_EQ(big.y, -32768) << "held at the end of the 16-bit numbers, not wrapped";
    EXPECT_EQ(big.z, -32768);
    // A carrier keeps its side to the eye.
    b.category = 6;
    EXPECT_EQ(screens::show_target_wide(f, 2, 0x1234).heading, 0x8000);
}

TEST(wide_fight, the_craft_looked_out_of_has_its_angles_and_a_matrix_that_agrees_with_them) {
    rig r;
    wide_fight f(r.env(), {});
    auto& b = f.world_ref().bodies[0];
    b.set_angles(0x2468u << 16, 0x0C00u << 16, 0xFA00u << 16);
    const auto look = f.look(0);
    EXPECT_EQ(look.heading, 0x2468);
    EXPECT_EQ(look.pitch, 0x0C00);
    EXPECT_EQ(look.roll, 0xFA00);
    EXPECT_LE(largest_difference(look.orientation,
                                 flight::matrix_from_angles(r.math, 0x2468, 0x0C00, 0xFA00)),
              table_error);
    EXPECT_LE(largest_difference(
                  f.camera(0), space3d::rotation_zyx(
                                   r.trig, 0x2468, static_cast<std::uint16_t>(0 - 0x0C00), 0xFA00)),
              table_error);
    EXPECT_LE(largest_difference(
                  f.projection(0),
                  flight::matrix_from_angles(r.math, 0x2468, static_cast<std::uint16_t>(0 - 0x0C00),
                                             static_cast<std::uint16_t>(0 - 0xFA00))),
              8);
}

TEST(wide_fight, a_turn_of_the_controls_goes_the_way_flight_turn_goes) {
    rig r;
    // Which way each of the controls' turns moves the angles in the original's flight.
    flight::attitude a;
    a.orientation = flight::matrix_from_angles(r.math, 0, 0, 0);
    flight::turn_rates yaw;
    yaw.yaw = 0x100;
    flight::turn(a, r.math, yaw);
    EXPECT_EQ(a.heading, 0x100);
    flight::turn_rates roll;
    roll.roll = 0x100;
    flight::turn(a, r.math, roll);
    EXPECT_EQ(static_cast<std::int16_t>(a.roll), -0x100);
}

TEST(wide_fight, a_turn_of_the_controls_turns_the_craft_as_flight_turn_turns_it) {
    rig r;
    // Yaw, pitch and roll, each one way and the other, from three attitudes (not a heading of
    // 0xC000, where `flight::turn` itself flips): the craft the wide world turns ends where the
    // original's turn leaves it, so that a sign turned about anywhere fails here.
    const std::vector<pose_angles> from = {
        {0x1234, 0x0A00, 0x0500}, {0x5000, 0xFA00, 0x1000}, {0x9ABC, 0x0400, 0xF000}};
    constexpr int amount = 0x180;
    for (const auto& p : from)
        for (int axis = 0; axis < 3; ++axis)
            for (const int sign : {1, -1}) {
                flight::turn_rates rates;
                const auto asked = static_cast<std::uint16_t>(sign * amount);
                (axis == 0 ? rates.yaw : axis == 1 ? rates.pitch : rates.roll) = asked;
                flight::attitude a;
                a.heading = p.heading, a.pitch = p.pitch, a.roll = p.roll;
                a.orientation = flight::matrix_from_angles(r.math, p.heading, p.pitch, p.roll);
                const auto before = a.orientation;
                flight::turn(a, r.math, rates);

                wide_fight f(r.env(), {});
                f.begin({}, nullptr);
                f.face(0, p.heading, p.pitch, p.roll);
                const auto start = f.look(0).orientation;
                f.steer_flown(rates);
                f.step({}, nullptr);
                const auto end = f.look(0).orientation;
                // (What the turn changed, which leaves out most of how far the original's sine
                // table is from the true rotation: what is left is a few units of Q15, 8 at most,
                // against the thousand a turned sign would make.)
                int worst = 0;
                for (std::size_t i = 0; i < 9; ++i)
                    worst = std::max(
                        worst, std::abs((end[i] - start[i]) - (a.orientation[i] - before[i])));
                EXPECT_LE(worst, 8) << "axis " << axis << " sign " << sign << " from " << p.heading
                                    << " " << p.pitch << " " << p.roll;
            }
}

TEST(wide_fight, a_wide_fight_runs_through_the_interface_alone_and_is_the_same_every_time) {
    rig r;
    const toy_species toy;
    const auto run = [&](int frames) {
        rig fresh;
        std::unique_ptr<fight_sim> sim = std::make_unique<wide_fight>(fresh.env(), fight_world{});
        sim->begin(practice_setup(), &toy);
        std::vector<std::uint64_t> hashes;
        frame_input in;
        in.power = true;
        for (int f = 0; f < frames; ++f) {
            if (f == 0)
                sim->set_speed(0, 40);
            if (f % 7 == 0)
                sim->face(0, static_cast<std::uint16_t>(f * 37), static_cast<std::uint16_t>(f * 5),
                          0);
            sim->step(in, &toy);
            sim->clear_events();
            hashes.push_back(sim->hash());
        }
        return hashes;
    };
    const auto first = run(200), second = run(200);
    EXPECT_EQ(first, second);
    EXPECT_NE(first.front(), first.back());
    rig a;
    wide_fight sim(a.env(), {});
    sim.begin(practice_setup(), &toy);
    EXPECT_GE(sim.count(), 5);
    EXPECT_EQ(sim.at(2).owner, 2);
    EXPECT_EQ(sim.at(2).category, 5);
    // The ships are where the species put them, exactly (no wrap, whole units).
    EXPECT_EQ(sim.at(2).y, 1500);
    EXPECT_EQ(sim.aim(2, 0).dy, -1500);
}

TEST(wide_fight, a_copy_taken_in_the_middle_of_a_wide_fight_stays_where_it_was) {
    rig r;
    const toy_species toy;
    wide_fight sim(r.env(), {});
    sim.begin(practice_setup(), &toy);
    frame_input in;
    sim.set_speed(0, 40);
    for (int f = 0; f < 40; ++f) {
        sim.step(in, &toy);
        sim.clear_events();
    }
    const auto copy = sim.clone();
    const auto before = copy->hash();
    EXPECT_EQ(before, sim.hash());
    for (int f = 0; f < 40; ++f) {
        sim.step(in, &toy);
        sim.clear_events();
    }
    EXPECT_NE(sim.hash(), before);
    EXPECT_EQ(copy->hash(), before);
}

TEST(wide_fight, a_body_of_scenery_is_seen_with_the_ships_far_to_near_at_any_distance) {
    rig r;
    fight_world numbers;
    numbers.scenery_bodies = 2;
    wide_fight f(r.env(), numbers);
    wide::spawn_player(f.world_ref());
    place(f, 2, 0, 3000, 0);
    wide::scenery_spec near_one, far_one;
    near_one.at = {0, 20000 * 256, 0}, near_one.radius = 5000, near_one.model = 7;
    far_one.at = {100000 * 256, 900000 * 256, 0}, far_one.radius = 68000, far_one.model = 9;
    ASSERT_GE(f.world_ref().add_scenery(near_one), 0);
    ASSERT_GE(f.world_ref().add_scenery(far_one), 0);
    const auto seen = screens::look_from_wide(f, 0);
    // The sun, the world, the ship: farthest first, whatever each is.
    ASSERT_EQ(seen.size(), 3u);
    EXPECT_TRUE(seen[0].scenery);
    EXPECT_EQ(seen[0].model, 9);
    EXPECT_EQ(seen[0].radius, 68000);
    EXPECT_EQ(seen[0].y, 900000 - f.world_ref().eye_at(0).y / fine);
    EXPECT_TRUE(seen[1].scenery);
    EXPECT_EQ(seen[1].model, 7);
    EXPECT_FALSE(seen[2].scenery);
    // What the target key finds is the ship.
    EXPECT_EQ(f.next_target(-1, {}, 2), 2);
}

TEST(wide_fight, a_body_of_the_sky_is_seen_behind_everything_by_its_direction_and_angular_size) {
    rig r;
    fight_world numbers;
    numbers.sky_bodies = 2;
    wide_fight f(r.env(), numbers);
    wide::spawn_player(f.world_ref());
    place(f, 2, 0, 3000, 0);
    wide::sky_spec world, sun;
    world.at = {0, 765000000, 0}, world.radius = 153000000, world.model = 7;
    sun.at = {-90000000000ll, 200000000000ll, 60000000000ll}, sun.radius = 15300000000ll;
    sun.model = 9;
    ASSERT_GE(f.world_ref().add_sky(world), 0);
    ASSERT_GE(f.world_ref().add_sky(sun), 0);
    const auto seen = screens::look_from_wide(f, 0);
    // The sun, the world, the ship: farthest first.
    ASSERT_EQ(seen.size(), 3u);
    EXPECT_TRUE(seen[0].sky);
    EXPECT_FALSE(seen[0].scenery);
    EXPECT_EQ(seen[0].model, 9);
    EXPECT_EQ(seen[0].index, 1);
    EXPECT_TRUE(seen[1].sky);
    EXPECT_EQ(seen[1].model, 7);
    EXPECT_FALSE(seen[2].sky);
    // Each stands within the painter's reach, the nearer of the two nearer, and looks as large as
    // it truly does (its radius over its distance) and where it truly is (its direction).
    const auto length = [](const screens::seen_wide& s) {
        return std::sqrt(double(s.x) * s.x + double(s.y) * s.y + double(s.z) * s.z);
    };
    EXPECT_LE(length(seen[0]), 60000.5);
    EXPECT_LT(length(seen[1]), length(seen[0]));
    EXPECT_NEAR(seen[1].radius / length(seen[1]), 153000000.0 / 765000000.0, 0.0005);
    const double sun_off = std::sqrt(90e9 * 90e9 + 200e9 * 200e9 + 60e9 * 60e9);
    EXPECT_NEAR(seen[0].radius / length(seen[0]), 15.3e9 / sun_off, 0.0005);
    EXPECT_NEAR(seen[0].x / length(seen[0]), -90e9 / sun_off, 0.0005);
    EXPECT_NEAR(seen[0].y / length(seen[0]), 200e9 / sun_off, 0.0005);
    EXPECT_NEAR(seen[0].z / length(seen[0]), 60e9 / sun_off, 0.0005);
    // A ship that has flown 3 million units toward the world sees it larger by the share it is
    // nearer, and the ship's own place shows no parallax beyond that.
    f.world_ref().bodies[0].at.y = 3000000 * 256;
    const auto flown = screens::look_from_wide(f, 0);
    ASSERT_EQ(flown.size(), 3u);
    EXPECT_NEAR(flown[1].radius / length(flown[1]), 153000000.0 / 762000000.0, 0.0005);
    // A body too small to draw is left out.
    f.world_ref().clear_sky();
    sun.radius = 1;
    ASSERT_GE(f.world_ref().add_sky(sun), 0);
    EXPECT_EQ(screens::look_from_wide(f, 0).size(), 1u);
}

// ---- a window to look out of -----------------------------------------------------------------

namespace {
/// Looks 90 degrees right from a place 10 units to the right of the ship's centre, 20 ahead and 5
/// above it.
wide::view_window right_window() {
    wide::view_window w;
    w.offset = {10, 20, 5};
    w.yaw = 0x4000;
    return w;
}
} // namespace

TEST(wide_fight, a_window_turns_the_view_and_moves_the_eye_and_nothing_else) {
    rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 1000, 0, 0); // dead to the ship's right
    place(f, 3, 0, 1000, 0); // dead ahead
    const auto before = f.hash();
    f.set_view_window(right_window());
    EXPECT_EQ(f.hash(), before) << "a view is no part of the fight";
    // The view: the camera looks right, from the window's place.
    const auto camera = f.view_projection(0);
    const auto d = f.view_from_eye(0, 2);
    EXPECT_EQ(d[0], 1000 - 10);
    EXPECT_EQ(d[1], -20);
    EXPECT_EQ(d[2], -5);
    const auto right = flight::project_point_wide(camera, d[0], d[1], d[2], 160, 100);
    EXPECT_TRUE(right.in_front);
    EXPECT_NEAR(right.x, 160, 2);
    EXPECT_NEAR(right.y, 100, 2);
    // What is ahead of the ship is to the left of that view, and out of the picture.
    const auto ahead = f.view_from_eye(0, 3);
    const auto seen = flight::project_point_wide(camera, ahead[0], ahead[1], ahead[2], 160, 100);
    EXPECT_FALSE(seen.in_front);
    // The readings stay the ship's: the radar, the compass and the bracket go from the ship's own
    // eye and camera.
    const auto from = f.from_eye(0, 2);
    EXPECT_EQ(from[0], 1000);
    EXPECT_EQ(from[1], 0);
    const auto straight = f.from_eye(0, 3);
    const auto own = flight::project_point_wide(f.projection(0), straight[0], straight[1],
                                                straight[2], 160, 100);
    EXPECT_TRUE(own.in_front);
    EXPECT_NEAR(own.x, 160, 2) << "what is ahead is in the middle of the ship's own view";
    rig other;
    wide_fight plain(other.env(), {});
    EXPECT_EQ(f.camera(0), plain.camera(0));
}

TEST(wide_fight, without_a_window_the_view_is_the_ships_own_and_a_clone_keeps_the_window) {
    rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 700, 300, -40);
    f.world_ref().bodies[0].set_angles(0x12340000u, 0x01000000u, 0x00500000u);
    for (const int eye : {0, 2}) {
        EXPECT_EQ(f.view_from_eye(eye, 2 - eye), f.from_eye(eye, 2 - eye));
        EXPECT_EQ(f.view_projection(eye), f.projection(eye));
        EXPECT_EQ(f.view_camera(eye), f.camera(eye));
    }
    f.set_view_window(right_window());
    const auto copy = f.clone();
    EXPECT_EQ(copy->wide()->view_projection(0), f.view_projection(0));
    EXPECT_NE(f.view_projection(0), f.projection(0));
    // Another body's view is not changed by the ship's window.
    EXPECT_EQ(f.view_projection(2), f.projection(2));
    f.clear_view_window();
    EXPECT_EQ(f.view_projection(0), f.projection(0));
}

TEST(wide_fight, a_window_turns_with_the_ship_and_one_looking_up_has_up_above_it) {
    rig r;
    wide_fight f(r.env(), {});
    place(f, 2, 0, 5000, 0);
    // The ship faces east: its right window looks south, and the target to the north is behind it.
    f.world_ref().bodies[0].set_angles(0x40000000u, 0, 0);
    f.set_view_window(right_window());
    const auto north = f.view_from_eye(0, 2);
    EXPECT_FALSE(
        flight::project_point_wide(f.view_projection(0), north[0], north[1], north[2], 160, 100)
            .in_front);
    // A window that looks up has what is above the ship in the middle of the view.
    wide::view_window up;
    up.pitch = 0x4000;
    f.set_view_window(up);
    f.world_ref().bodies[0].set_angles(0, 0, 0);
    place(f, 3, 0, 0, 5000);
    const auto above = f.view_from_eye(0, 3);
    const auto seen =
        flight::project_point_wide(f.view_projection(0), above[0], above[1], above[2], 160, 100);
    EXPECT_TRUE(seen.in_front);
    EXPECT_NEAR(seen.x, 160, 2);
    EXPECT_NEAR(seen.y, 100, 2);
}

// ---- what moves in the window of the view -----------------------------------------------------

namespace {
/// The windows of the tug's cabin, as the Long Ebb's layout turns them: ahead, left, right, astern.
constexpr std::array<std::uint16_t, 4> window_yaws{0, 0xC000, 0x4000, 0x8000};

/// Where a body 2,000 units out along the way the window looks (and a little to its right and
/// above) shows on the view of the ship after the ship has been turned from rest by `heading`,
/// `pitch` and `roll` (whole 32-bit angles).
std::array<int, 2> seen_after(std::uint16_t yaw, std::uint32_t heading, std::uint32_t pitch,
                              std::uint32_t roll) {
    rig r;
    wide_fight f(r.env(), {});
    wide::view_window w;
    w.yaw = yaw;
    f.set_view_window(w);
    // The way the window looks in the ship's axes: (sin yaw, cos yaw, 0), and its right.
    const int look_x = yaw == 0x4000 ? 1 : yaw == 0xC000 ? -1 : 0;
    const int look_y = yaw == 0 ? 1 : yaw == 0x8000 ? -1 : 0;
    const int right_x = look_y, right_y = -look_x;
    place(f, 2, 2000 * look_x + 300 * right_x, 2000 * look_y + 300 * right_y, 300);
    f.world_ref().bodies[0].set_angles(heading, pitch, roll);
    const auto d = f.view_from_eye(0, 2);
    const auto p = flight::project_point_wide(f.view_projection(0), d[0], d[1], d[2], 0, 0);
    EXPECT_TRUE(p.in_front);
    return {p.x, p.y};
}
} // namespace

TEST(wide_fight, a_turn_of_the_ship_sweeps_the_sky_the_same_way_out_of_every_window) {
    // A turn to the right is a turn about the ship's up, which is up in every window: the sky goes
    // left in all of them (out of the aft window the ship's right is that window's left); a nose
    // that goes up sends the sky ahead down and the sky astern up.
    for (const auto yaw : window_yaws) {
        const auto still = seen_after(yaw, 0, 0, 0);
        const auto turned = seen_after(yaw, 0x02000000u, 0, 0);
        EXPECT_LT(turned[0], still[0]) << "yaw right, window " << yaw;
        EXPECT_EQ(turned[1], still[1]) << "yaw right, window " << yaw;
    }
    const auto still_ahead = seen_after(window_yaws[0], 0, 0, 0);
    EXPECT_GT(seen_after(window_yaws[0], 0, 0x02000000u, 0)[1], still_ahead[1])
        << "the nose up sends the sky ahead down";
    const auto still_astern = seen_after(window_yaws[3], 0, 0, 0);
    EXPECT_LT(seen_after(window_yaws[3], 0, 0x02000000u, 0)[1], still_astern[1])
        << "and the sky astern up (the tail goes down)";
}

TEST(wide_fight, a_roll_of_the_ship_turns_the_sky_against_it_in_front_and_with_it_behind) {
    // Rolling is turning about the nose: seen along the nose the sky goes round one way, seen
    // from the other side (the aft window) it goes the other way round.
    const auto fore0 = seen_after(window_yaws[0], 0, 0, 0);
    const auto fore = seen_after(window_yaws[0], 0, 0, 0x02000000u);
    const auto aft0 = seen_after(window_yaws[3], 0, 0, 0);
    const auto aft = seen_after(window_yaws[3], 0, 0, 0x02000000u);
    // (The bodies are above and to the right of each view's middle.)
    EXPECT_NE(fore[1], fore0[1]);
    EXPECT_NE(aft[1], aft0[1]);
    EXPECT_EQ(fore[1] < fore0[1], !(aft[1] < aft0[1]))
        << "a roll lifts what is at one side of the fore view and lowers what is at the aft view's";
}

TEST(wide_fight, a_ships_axes_are_given_in_the_windows_by_its_turn) {
    rig r;
    wide_fight f(r.env(), {});
    const std::array<std::int32_t, 3> right{100, 0, 0}, ahead{0, 100, 0}, up{0, 0, 100};
    EXPECT_EQ(f.in_view(right), right) << "without a window the axes are the ship's";
    wide::view_window w;
    w.yaw = 0x8000;
    f.set_view_window(w);
    const auto near = [](const std::array<std::int32_t, 3>& a,
                         const std::array<std::int32_t, 3>& b) {
        for (std::size_t k = 0; k < 3; ++k)
            if (std::abs(a[k] - b[k]) > 1)
                return false;
        return true;
    };
    EXPECT_TRUE(near(f.in_view(right), {-100, 0, 0})) << "the ship's right is the aft view's left";
    EXPECT_TRUE(near(f.in_view(ahead), {0, -100, 0}));
    EXPECT_TRUE(near(f.in_view(up), up));
    w.yaw = 0x4000; // looking to the ship's right
    f.set_view_window(w);
    EXPECT_TRUE(near(f.in_view(ahead), {-100, 0, 0})) << "what is ahead is at the view's left";
    EXPECT_TRUE(near(f.in_view(right), {0, 100, 0})) << "what is to the right is ahead of it";
}

TEST(wide_fight, the_stars_streak_from_the_way_the_ship_goes_as_every_window_sees_it) {
    // The ship goes ahead: in the window that looks ahead the stars stream away from the middle
    // (the line of a star starts nearer it); out of the aft window they stream toward the middle
    // (it starts farther off); out of the side windows they go past, backward, so that the line of
    // each star starts on the side of the nose.
    flight::sky sky;
    sky.scatter({300, 11, 4, 0, 5});
    const flight::sky::streak going{0, 8192, 0, 5000}; // half way to the vanishing point
    struct run {
        int toward = 0, away = 0, left = 0, right = 0, marks = 0;
    };
    const auto lines = [&](std::uint16_t yaw) {
        rig r;
        wide_fight f(r.env(), {});
        wide::view_window w;
        w.yaw = yaw;
        f.set_view_window(w);
        std::vector<flight::sky::mark> marks;
        sky.project(f.view_projection(0), 256, marks, &going);
        run out;
        for (const auto& m : marks) {
            EXPECT_TRUE(m.tail);
            if (std::abs(m.x) < 30 && std::abs(m.y) < 20)
                continue;
            ++out.marks;
            const auto before = m.x * m.x + m.y * m.y, was = m.tx * m.tx + m.ty * m.ty;
            out.toward += was<before, out.away += was> before;
            out.left += m.tx<m.x, out.right += m.tx> m.x;
        }
        return out;
    };
    const auto fore = lines(window_yaws[0]);
    ASSERT_GT(fore.marks, 20);
    EXPECT_EQ(fore.away, 0) << "ahead the lines start nearer the middle";
    EXPECT_GT(fore.toward, fore.marks * 9 / 10);
    const auto aft = lines(window_yaws[3]);
    ASSERT_GT(aft.marks, 20);
    EXPECT_EQ(aft.toward, 0) << "astern the lines start farther from the middle";
    EXPECT_GT(aft.away, aft.marks * 9 / 10);
    const auto port = lines(window_yaws[1]);
    ASSERT_GT(port.marks, 20);
    EXPECT_EQ(port.left, 0)
        << "to the left, ahead is the view's right: the lines start at its right";
    EXPECT_GT(port.right, port.marks * 9 / 10);
    const auto starboard = lines(window_yaws[2]);
    ASSERT_GT(starboard.marks, 20);
    EXPECT_EQ(starboard.right, 0)
        << "to the right, ahead is the view's left: the lines start there";
    EXPECT_GT(starboard.left, starboard.marks * 9 / 10);
}
