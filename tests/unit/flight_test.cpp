#include "games/common/flight/attitude.h"
#include "games/common/flight/flight_math.h"
#include "games/common/flight/motion.h"
#include "games/common/flight/palette_cycle.h"
#include "games/common/flight/projection.h"
#include "games/common/flight/radar.h"
#include "games/common/flight/starfield.h"

#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

using namespace starspeed::games::flight;

namespace {
// A sine table like the game's, computed rather than read from its program file.
flight_math make_math() {
    std::vector<std::uint8_t> bytes;
    for (std::size_t i = 0; i < flight_math::table_entries; ++i) {
        const auto v = static_cast<std::int16_t>(std::lround(
            32767.0 * std::sin(2.0 * std::numbers::pi * static_cast<double>(i) / 256.0)));
        bytes.push_back(static_cast<std::uint8_t>(v & 0xFF));
        bytes.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    }
    return flight_math(bytes);
}
} // namespace

TEST(flight_math, sine_and_cosine_follow_the_table) {
    const auto m = make_math();
    EXPECT_EQ(m.sin(0), 0);
    EXPECT_EQ(m.sin(0x4000), 32767);
    EXPECT_EQ(m.cos(0), 32767);
    EXPECT_EQ(m.cos(0x4000), 0);
    EXPECT_NEAR(m.sin(0x2000), 23170, 4);
    EXPECT_NEAR(m.sin(0xC000), -32767, 1);
    // In between the table's entries it interpolates.
    EXPECT_NEAR(m.sin(0x0080), 0.5 * (m.sin(0x0000) + m.sin(0x0100)), 2);
}

TEST(flight_math, multiplication_is_q15_and_rounds) {
    EXPECT_EQ(flight_math::mul(16384, 16384), 8192);
    EXPECT_EQ(flight_math::mul(32767, 100), 100);
    EXPECT_EQ(flight_math::mul(-32768, 32767), -32767);
    EXPECT_EQ(flight_math::mul(3, 16384), 2); // 1.5 rounds up
}

TEST(flight_math, arcsin_inverts_sin_in_the_front_half) {
    const auto m = make_math();
    for (int angle = -0x3800; angle <= 0x3800; angle += 0x111)
        EXPECT_NEAR(m.arcsin(m.sin(static_cast<std::uint16_t>(angle))), angle, 0x60) << angle;
    EXPECT_EQ(m.arcsin(-0x8000), -0x4000);
    EXPECT_EQ(m.arcsin(0), 0);
}

TEST(flight_math, a_ratio_carries_both_signs) {
    EXPECT_EQ(flight_math::signed_ratio(8, 16), 0x4000);
    EXPECT_EQ(flight_math::signed_ratio(-8, 16), -0x4000);
    EXPECT_EQ(flight_math::signed_ratio(-8, -16), 0x4000);
    EXPECT_EQ(flight_math::signed_ratio(8, 0), 0); // no division by zero
}

TEST(attitude, a_matrix_from_no_angles_is_the_identity) {
    const auto m = make_math();
    const auto id = matrix_from_angles(m, 0, 0, 0);
    for (std::size_t i = 0; i < 9; ++i)
        EXPECT_NEAR(id[i], identity()[i], 2) << i; // products round
}

TEST(attitude, turning_without_a_rate_changes_nothing_but_rounding) {
    const auto m = make_math();
    attitude ship;
    ship.heading = 0x1234, ship.pitch = 0x0400, ship.roll = 0xF000;
    ship.orientation = matrix_from_angles(m, ship.heading, ship.pitch, ship.roll);
    turn(ship, m, {});
    EXPECT_NEAR(static_cast<int>(ship.heading), 0x1234, 0x80);
    EXPECT_NEAR(static_cast<int>(ship.pitch), 0x0400, 0x80);
}

TEST(attitude, a_yaw_step_changes_the_heading_only) {
    const auto m = make_math();
    attitude ship;
    ship.orientation = identity();
    turn(ship, m, {0x2000, 0, 0});
    EXPECT_NEAR(static_cast<int>(ship.heading), 0x2000, 0x80);
    EXPECT_NEAR(static_cast<int>(ship.pitch), 0, 0x80);
    EXPECT_NEAR(static_cast<int>(ship.roll), 0, 0x80);
}

TEST(attitude, a_pitch_step_changes_the_pitch) {
    const auto m = make_math();
    attitude ship;
    ship.orientation = identity();
    turn(ship, m, {0, 0x1000, 0});
    EXPECT_NEAR(static_cast<int>(static_cast<std::int16_t>(ship.pitch)), 0x1000, 0x80);
}

TEST(motion, flying_level_at_heading_zero_moves_along_y) {
    const auto m = make_math();
    space_object o;
    o.speed = 320;
    advance(o, m, 1);
    EXPECT_EQ(o.step, 10);
    EXPECT_EQ(o.x, 0);
    EXPECT_EQ(o.y, 10);
    EXPECT_EQ(o.z, 0);
    EXPECT_EQ(o.previous_y, 0);
}

TEST(motion, a_quarter_turn_of_heading_moves_along_x_and_a_climb_along_z) {
    const auto m = make_math();
    space_object o;
    o.speed = 320;
    o.heading = 0x4000;
    advance(o, m, 1);
    EXPECT_EQ(o.x, 10);
    EXPECT_NEAR(o.y, 0, 1);
    space_object climb;
    climb.speed = 320;
    climb.pitch = 0x4000;
    advance(climb, m, 1);
    EXPECT_EQ(climb.z, 10);
}

TEST(motion, the_throttle_stays_between_stopped_and_the_top_speed) {
    space_object ship;
    ship.top_speed = 25;
    throttle t;
    t.faster(ship);
    t.faster(ship);
    t.faster(ship);
    EXPECT_EQ(t.target, 25);
    t.slower();
    EXPECT_EQ(t.target, 15);
    t.full(ship);
    EXPECT_EQ(t.target, 25);
    for (int i = 0; i < 5; ++i)
        t.slower();
    EXPECT_EQ(t.target, 0);
}

TEST(motion, the_engines_close_on_the_target_and_report_starting_and_stopping) {
    space_object ship;
    ship.top_speed = 128; // one unit per tick
    EXPECT_EQ(accelerate(ship, 3, 1), engine_event::started);
    EXPECT_EQ(ship.speed, 1);
    accelerate(ship, 3, 1);
    accelerate(ship, 3, 1);
    EXPECT_EQ(ship.speed, 3);
    EXPECT_EQ(accelerate(ship, 3, 1), engine_event::none);
    accelerate(ship, 0, 2);
    EXPECT_EQ(ship.speed, 1);
    EXPECT_EQ(accelerate(ship, 0, 2), engine_event::stopped);
    EXPECT_EQ(ship.speed, 0);
}

TEST(projection, what_is_straight_ahead_lands_in_the_middle_and_what_is_behind_is_off_screen) {
    const auto camera = identity();
    const auto ahead = project_point(camera, 0, 1000, 0, 128, 53);
    EXPECT_TRUE(ahead.in_front);
    EXPECT_EQ(ahead.x, 128);
    EXPECT_EQ(ahead.y, 53);
    const auto right = project_point(camera, 500, 1000, 0, 128, 53);
    EXPECT_GT(right.x, 128);
    const auto up = project_point(camera, 0, 1000, 500, 128, 53);
    EXPECT_LT(up.y, 53);
    const auto behind = project_point(camera, 0, -1000, 0, 128, 53);
    EXPECT_FALSE(behind.in_front);
    EXPECT_EQ(behind.x, -1000);
}

TEST(projection, a_longer_focal_length_holds_a_point_far_off_the_axis_to_the_screens_numbers) {
    const auto camera = identity();
    // A point almost at right angles to the way the camera looks: its quotient does not fit in 16
    // bits. At the original's focal length of 256 it wraps as the original's does (the same
    // number as ever); at the longer ones a narrower field of view gives it is held to the
    // screen's numbers, as the wide projection holds it, and not wrapped to the other side.
    const auto original = project_point(camera, 20000, 40, 0, 128, 53, 256);
    EXPECT_TRUE(original.in_front);
    EXPECT_EQ(original.x, 128) << "wrapped, as the original has it (the number it always gave)";
    for (const int focal : {1441, 3105}) {
        const auto narrow = project_point(camera, 20000, 40, 0, 128, 53, focal);
        EXPECT_TRUE(narrow.in_front) << focal;
        EXPECT_EQ(narrow.x, 32767) << focal;
        const auto left = project_point(camera, -20000, 40, 0, 128, 53, focal);
        EXPECT_EQ(left.x, -32767) << focal;
    }
    // A point well inside the screen is as it was.
    EXPECT_NEAR(project_point(camera, 500, 1000, 0, 128, 53, 1441).x,
                project_point_wide(camera, 500, 1000, 0, 128, 53, 1441).x, 1);
}

TEST(projection, the_wide_projection_agrees_with_the_narrow_one_and_has_no_cap) {
    const auto camera = identity();
    for (const auto& p :
         {std::array<int, 3>{0, 1000, 0}, {500, 1000, 0}, {-300, 2000, 700}, {4000, 9000, -1500}}) {
        const auto narrow =
            project_point(camera, static_cast<std::int16_t>(p[0]), static_cast<std::int16_t>(p[1]),
                          static_cast<std::int16_t>(p[2]), 128, 53);
        const auto wide = project_point_wide(camera, p[0], p[1], p[2], 128, 53);
        EXPECT_TRUE(wide.in_front);
        EXPECT_NEAR(wide.x, narrow.x, 1);
        EXPECT_NEAR(wide.y, narrow.y, 1);
    }
    // 100,000 units ahead and 10,000 aside is where the line of sight puts it, not wrapped.
    const auto far = project_point_wide(camera, 10000, 100000, 0, 128, 53);
    EXPECT_TRUE(far.in_front);
    EXPECT_NEAR(far.x, 128 + 10000 * 256 / 200000, 2);
    EXPECT_FALSE(project_point_wide(camera, 0, -100000, 0, 128, 53).in_front);
    // A point a million units ahead, off to one side, is held to the screen's numbers.
    const auto edge = project_point_wide(camera, 2000000, 1000, 0, 128, 53);
    EXPECT_TRUE(edge.in_front);
    EXPECT_EQ(edge.x, 32767);
}

TEST(starfield, forward_flight_pushes_stars_out_and_turning_slides_them) {
    // The sine table, and a push table that is flat apart from standing still.
    std::vector<std::uint8_t> table(flight_math::table_bytes);
    for (std::size_t i = 0; i < flight_math::table_entries; ++i) {
        const auto v =
            static_cast<std::int16_t>(std::lround(32767 * std::sin(i * std::numbers::pi / 512)));
        table[2 * i] = static_cast<std::uint8_t>(v & 0xFF),
                  table[2 * i + 1] = static_cast<std::uint8_t>(v >> 8);
    }
    const flight_math math(table);
    starspeed::core::msc_lcg rng(3);
    starfield::tables tables;
    tables.colours = {8, 8, 7, 15, 15};
    tables.speeds.fill(12);
    tables.speeds[0] = 0; // at rest, nothing pushes
    starfield field;
    field.scatter(rng, tables, 255, 105);
    for (int i = 0; i < starfield::count; ++i) {
        EXPECT_GE(field.depth[static_cast<std::size_t>(i)], 0);
        EXPECT_LE(field.depth[static_cast<std::size_t>(i)], 4);
    }
    // At rest and not turning, nothing moves.
    const auto before = field;
    field.step(math, rng, tables, {0, 0, 0, 0, 4}, 255, 105);
    EXPECT_EQ(field.x, before.x);
    EXPECT_EQ(field.y, before.y);
    // Turning right slides every star left (or wraps it round).
    field.step(math, rng, tables, {0x200, 0, 0, 0, 4}, 255, 105);
    int moved_left = 0;
    for (int i = 0; i < starfield::count; ++i)
        moved_left += field.x[static_cast<std::size_t>(i)] < before.x[static_cast<std::size_t>(i)];
    EXPECT_GT(moved_left, starfield::count / 2);
}

TEST(starfield, a_rush_out_leaves_each_stars_streak_to_be_drawn) {
    starfield::tables tables;
    tables.speeds.fill(12);
    starspeed::core::msc_lcg rng(3);
    starfield field;
    field.scatter(rng, tables, 255, 105);
    const auto runs = field.run_out(rng, tables, 150, 4, 254, 104, 254, 104);
    int lines = 0;
    for (int k = 0; k < starfield::count; ++k) {
        const auto& run = runs[static_cast<std::size_t>(k)];
        const auto streak = field.streak_of(k);
        EXPECT_EQ(streak.x0, run.from_x / 64) << k;
        EXPECT_EQ(streak.y0, run.from_y / 64) << k;
        EXPECT_EQ(streak.x1, run.to_x / 64) << k;
        EXPECT_EQ(streak.y1, run.to_y / 64) << k;
        EXPECT_EQ(streak.x1, field.at(k).x) << k;
        lines += streak.x0 != streak.x1 || streak.y0 != streak.y1;
    }
    EXPECT_GT(lines, starfield::count / 2);
}

TEST(starfield, a_scatter_wider_than_sixteen_bits_hold_is_the_widest_scatter) {
    // The places are 64ths of a unit in 16 bits: a scatter over 2000 units would wrap round.
    starfield::tables tables;
    starspeed::core::msc_lcg one(9), two(9);
    starfield wide, widest;
    wide.scatter(one, tables, 2000, 4000);
    widest.scatter(two, tables, starfield::most_spread, starfield::most_spread);
    EXPECT_EQ(wide.x, widest.x);
    EXPECT_EQ(wide.y, widest.y);
}

TEST(starfield, in_a_field_of_1280_by_720_a_star_inside_it_stays_where_it_is) {
    // A field wider than 16 bits hold is the widest field: a star 200 units out is inside it, and
    // is pushed on from where it is rather than put back in the middle.
    starfield::tables tables;
    tables.speeds.fill(12);
    starspeed::core::msc_lcg rng(5);
    starfield field;
    field.scatter(rng, tables, 400, 400);
    const auto before = field;
    const auto runs = field.run_out(rng, tables, 150, 4, 1279, 719, 1280, 720);
    for (int k = 0; k < starfield::count; ++k) {
        const auto i = static_cast<std::size_t>(k);
        EXPECT_EQ(runs[i].from_x, before.x[i]) << k;
        EXPECT_EQ(runs[i].from_y, before.y[i]) << k;
        // (pushed out from the middle, never wrapped to the other side)
        EXPECT_GE(runs[i].to_x * before.x[i], 0) << k;
        EXPECT_GE(runs[i].to_y * before.y[i], 0) << k;
    }
    // Flown on a step, the same.
    std::vector<std::uint8_t> table(flight_math::table_bytes);
    for (std::size_t i = 0; i < flight_math::table_entries; ++i) {
        const auto v =
            static_cast<std::int16_t>(std::lround(32767 * std::sin(i * std::numbers::pi / 512)));
        table[2 * i] = static_cast<std::uint8_t>(v & 0xFF),
                  table[2 * i + 1] = static_cast<std::uint8_t>(v >> 8);
    }
    const flight_math math(table);
    starfield again;
    again.scatter(rng, tables, 400, 400);
    const auto start = again;
    starfield::motion m{};
    m.speed = 150, m.frame_ticks = 4, m.field_width = 1279, m.field_height = 719;
    again.step(math, rng, tables, m, 1280, 720);
    for (int k = 0; k < starfield::count; ++k) {
        const auto i = static_cast<std::size_t>(k);
        EXPECT_EQ(again.from_x[i], start.x[i]) << k;
        EXPECT_GE(again.x[i] * start.x[i], 0) << k;
        EXPECT_GE(again.y[i] * start.y[i], 0) << k;
    }
}

namespace {
struct counting_canvas final : radar_canvas {
    int plots = 0, lines = 0;
    void plot(int, int, int) override { ++plots; }
    void line(int, int, int, int, int) override { ++lines; }
};
} // namespace

TEST(radar, rings_are_drawn_and_what_is_out_of_range_is_not_marked) {
    radar r;
    counting_canvas rings;
    r.draw_rings(rings);
    EXPECT_GT(rings.plots, 100);
    EXPECT_EQ(rings.lines, 0);
    EXPECT_EQ(r.level(), radar::default_level);
    r.zoom_out();
    r.zoom_out();
    EXPECT_EQ(r.level(), radar::highest_level);
    for (int i = 0; i < 5; ++i)
        r.zoom_in();
    EXPECT_EQ(r.level(), radar::lowest_level);

    // The sine table is not needed to see a mark far beyond the range left out.
    std::vector<std::uint8_t> table(flight_math::table_bytes);
    for (std::size_t i = 0; i < flight_math::table_entries; ++i) {
        const auto v =
            static_cast<std::int16_t>(std::lround(32767 * std::sin(i * std::numbers::pi / 512)));
        table[2 * i] = static_cast<std::uint8_t>(v & 0xFF),
                  table[2 * i + 1] = static_cast<std::uint8_t>(v >> 8);
    }
    const flight_math math(table);
    counting_canvas marks;
    radar::contact far_away;
    far_away.dx = 30000, far_away.category = 5;
    r.draw_contact(marks, math, identity(), far_away);
    EXPECT_EQ(marks.plots + marks.lines, 0);
    radar::contact near_by;
    near_by.dy = 1000, near_by.category = 5;
    r.draw_contact(marks, math, identity(), near_by);
    EXPECT_EQ(marks.plots, 3); // a ship of this kind is three pixels and a stalk
    EXPECT_EQ(marks.lines, 1);
}

TEST(radar, a_wide_contact_is_drawn_as_a_narrow_one_and_one_beyond_the_range_is_not) {
    std::vector<std::uint8_t> table(flight_math::table_bytes);
    for (std::size_t i = 0; i < flight_math::table_entries; ++i) {
        const auto v =
            static_cast<std::int16_t>(std::lround(32767 * std::sin(i * std::numbers::pi / 512)));
        table[2 * i] = static_cast<std::uint8_t>(v & 0xFF),
                  table[2 * i + 1] = static_cast<std::uint8_t>(v >> 8);
    }
    const flight_math math(table);
    radar r;
    counting_canvas narrow, wide, none;
    radar::contact c;
    c.dy = 1000, c.category = 5;
    r.draw_contact(narrow, math, identity(), c);
    r.draw_contact_wide(wide, math, identity(), {0, 1000, 0, 5, false});
    EXPECT_EQ(wide.plots, narrow.plots);
    EXPECT_EQ(wide.lines, narrow.lines);
    EXPECT_GT(wide.plots, 0);
    // 65,536 + 1000 would narrow to 1000: it must not be drawn.
    r.draw_contact_wide(none, math, identity(), {0, 65536 + 1000, 0, 5, false});
    r.draw_contact_wide(none, math, identity(), {-2000000000, 0, 0, 5, false});
    EXPECT_EQ(none.plots + none.lines, 0);
}

namespace {
/// Where the marks of a radar are put.
struct placing_canvas final : radar_canvas {
    std::vector<std::pair<int, int>> plotted;
    void plot(int x, int y, int) override { plotted.push_back({x, y}); }
    void line(int, int, int, int, int) override {}
};
flight_math sine_math() {
    std::vector<std::uint8_t> table(flight_math::table_bytes);
    for (std::size_t i = 0; i < flight_math::table_entries; ++i) {
        const auto v =
            static_cast<std::int16_t>(std::lround(32767 * std::sin(i * std::numbers::pi / 512)));
        table[2 * i] = static_cast<std::uint8_t>(v & 0xFF),
                  table[2 * i + 1] = static_cast<std::uint8_t>(v >> 8);
    }
    return flight_math(table);
}
} // namespace

TEST(radar, a_far_thing_is_drawn_at_the_rim_even_where_the_range_passes_16_bits) {
    const auto math = sine_math();
    radar r;
    for (int i = 0; i < 4; ++i)
        r.zoom_out();
    r.set_reach(400);
    ASSERT_GE(r.range(), 0x8000 * 2);
    placing_canvas drawn;
    radar::contact_wide far_off{3000000, 0, 0, 5, false};
    far_off.clamp = true;
    r.draw_contact_wide(drawn, math, identity(), far_off);
    EXPECT_FALSE(drawn.plotted.empty()) << "the dot does not vanish";
}

TEST(radar, a_longer_reach_sees_further_and_puts_a_mark_nearer_the_middle) {
    const auto math = sine_math();
    radar r;
    ASSERT_EQ(r.reach(), 100);
    ASSERT_EQ(r.range(), 6400) << "the middle level";
    const auto drawn = [&](const radar& radar_at, std::int32_t dx) {
        placing_canvas canvas;
        radar_at.draw_contact_wide(canvas, math, identity(), {dx, 0, 0, 5, false});
        return canvas.plotted;
    };
    // Past the range: not there; with a reach of 150 percent (9600): there.
    EXPECT_TRUE(drawn(r, 8000).empty());
    r.set_reach(150);
    EXPECT_EQ(r.range(), 9600);
    EXPECT_FALSE(drawn(r, 8000).empty());
    EXPECT_TRUE(drawn(r, 10000).empty());
    // A thing at 3000 is drawn nearer the middle the longer the reach: the same field shows more.
    const auto first_x = [&](int percent) {
        radar longer;
        longer.set_reach(percent);
        const auto marks = drawn(longer, 3000);
        return marks.empty() ? -1 : marks.front().first;
    };
    const int middle = (radar::width - 1) / 2;
    EXPECT_EQ(first_x(100) - middle, 3000 >> 7);
    EXPECT_EQ(first_x(150) - middle, 2000 >> 7);
    EXPECT_EQ(first_x(200) - middle, 1500 >> 7);
    // The edge of the field stays the edge of the range: a mark at the range is as far out as one
    // at the usual range was.
    radar edge;
    edge.set_reach(200);
    ASSERT_EQ(edge.range(), 12800);
    const auto at_edge = drawn(edge, 12800);
    ASSERT_FALSE(at_edge.empty());
    EXPECT_NEAR(at_edge.front().first - middle, 6400 >> 7, 1);
    // A reach cannot be below a hundredth, and a longer one than the narrow numbers hold is cut.
    edge.set_reach(0);
    EXPECT_EQ(edge.reach(), 1);
    radar far;
    far.set_reach(400);
    EXPECT_TRUE(drawn(far, 40000).empty());
    EXPECT_FALSE(drawn(far, 25000).empty()) << "(level 7 at four times: 25600)";
}

namespace {
/// A camera turned by `yaw` about the vertical and `pitch` about the sideways axis, in the Q15 the
/// original's matrices use (nine entries, row by row).
matrix turned(double yaw, double pitch) {
    const double cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    const double m[9] = {cy, -sy, 0, sy * cp, cy * cp, -sp, sy * sp, cy * sp, cp};
    matrix out{};
    for (std::size_t i = 0; i < 9; ++i)
        out[i] = static_cast<std::int16_t>(std::lround(m[i] * 32767));
    return out;
}

/// Where a mark of a thing at (dx, dy, dz) lands across the field, worked out in 64 bits from the
/// camera as the radar reads it (the position the matrix gives, shortened to the reach, then
/// halved by the level), for a radar at `percent` reach and `level`.
int reference_across(const matrix& camera, std::int64_t dx, std::int64_t dy, std::int64_t dz,
                     int percent, int level) {
    const std::int64_t v[3] = {dx, dz, dy};
    std::int64_t sum = 0;
    for (int r = 0; r < 3; ++r)
        sum += 2 * v[r] * camera[static_cast<std::size_t>(3 * r)];
    const std::int64_t whole = (sum >> 16) * 100 / percent;
    return static_cast<int>(whole >> level) + (radar::width - 1) / 2;
}

/// The column of a drawn mark (the leftmost plot).
int column_of(const placing_canvas& drawn) {
    int x = drawn.plotted.front().first;
    for (const auto& mark : drawn.plotted)
        x = std::min(x, mark.first);
    return x;
}
} // namespace

TEST(radar, a_far_contact_at_the_longest_reach_is_not_drawn_on_the_far_side_of_the_field) {
    const auto math = sine_math();
    // The estimate of a distance reads up to a third of a percent short, so a thing 33186 long
    // passes the 32768 cut of the top level at twice the reach; turned to lie along an axis it is
    // longer than the narrow numbers the original's products hold.
    const std::int32_t dx = 29585, dz = 15035;
    radar r;
    for (int i = 0; i < 4; ++i)
        r.zoom_out();
    r.set_reach(200);
    ASSERT_EQ(r.range(), 32768);
    const double aim = std::atan2(double(dz), double(dx));
    for (int tenth = -90; tenth <= 90; tenth += 15) {
        const matrix camera = turned(aim + tenth * std::numbers::pi / 1800, 0);
        placing_canvas drawn;
        r.draw_contact_wide(drawn, math, camera, {dx, 0, dz, 5, false});
        ASSERT_FALSE(drawn.plotted.empty()) << tenth;
        EXPECT_EQ(column_of(drawn), reference_across(camera, dx, 0, dz, 200, r.level())) << tenth;
    }
}

TEST(radar, a_mark_at_every_reach_agrees_with_a_64_bit_reference_all_round_the_sphere) {
    const auto math = sine_math();
    for (const int percent : {100, 125, 150, 175, 200}) {
        radar r;
        for (int i = 0; i < 4; ++i)
            r.zoom_out();
        r.set_reach(percent);
        const int range = r.range();
        for (int yaw = 0; yaw < 360; yaw += 15)
            for (int pitch = -90; pitch <= 90; pitch += 30)
                for (const double share : {0.3, 0.7, 0.95}) {
                    const matrix camera =
                        turned(yaw * std::numbers::pi / 180, pitch * std::numbers::pi / 180);
                    // A thing spread over two axes at `share` of the range (so that the estimate
                    // of its distance reads short).
                    const auto dx = static_cast<std::int32_t>(range * share * 0.8944);
                    const auto dz = static_cast<std::int32_t>(range * share * 0.4472);
                    placing_canvas drawn;
                    r.draw_contact_wide(drawn, math, camera, {dx, 0, dz, 5, false});
                    if (drawn.plotted.empty())
                        continue;
                    ASSERT_EQ(column_of(drawn),
                              reference_across(camera, dx, 0, dz, percent, r.level()))
                        << percent << " yaw " << yaw << " pitch " << pitch << " share " << share;
                }
    }
}

TEST(palette_cycle, the_first_entry_takes_a_shade_and_the_rest_move_along) {
    using cycle = starspeed::games::flight::palette_cycle;
    auto c = [](int v) { return cycle::colour{static_cast<std::uint8_t>(v), 0, 0}; };
    cycle glow({c(1), c(2), c(3), c(4), c(5)}, {c(10), c(11), c(12), c(13), c(14), c(15)});
    glow.step();
    // The first takes the first shade; the second goes to the end; the others move up.
    EXPECT_EQ(glow.entries(), (std::array<cycle::colour, 5>{c(10), c(3), c(4), c(5), c(2)}));
    glow.step();
    EXPECT_EQ(glow.entries(), (std::array<cycle::colour, 5>{c(11), c(4), c(5), c(2), c(3)}));
    for (int i = 0; i < 4; ++i)
        glow.step();
    glow.step(); // the loop of shades starts again
    EXPECT_EQ(glow.entries()[0], c(10));
}

TEST(palette_blink, the_flash_is_random_and_the_sweeps_keep_their_own_pace) {
    using blink = starspeed::games::flight::palette_blink;
    auto c = [](int v) { return blink::colour{static_cast<std::uint8_t>(v), 0, 0}; };
    blink::tables t;
    for (int i = 0; i < 4; ++i)
        t.pulse[static_cast<std::size_t>(i)] = c(100 + i);
    for (int i = 0; i < 16; ++i)
        t.amber[static_cast<std::size_t>(i)] = c(200 + i),
        t.blue[static_cast<std::size_t>(i)] = c(i);
    blink b(t);
    EXPECT_FALSE(b.has(blink::flash_entry));
    // The first tick sets all four (the counter starts at a place every one of them acts on).
    b.step();
    for (const int e : {13, 16, 17, 18})
        EXPECT_TRUE(b.has(e));
    EXPECT_EQ(b.at(blink::pulse_entry), c(102)); // the third step of the counter: 2 & 3
    EXPECT_EQ(b.at(blink::amber_entry), c(200)); // the second: (1 >> 1) & 15
    EXPECT_EQ(b.at(blink::blue_entry), c(0));    // the first: 0
    // The flash is one of the three colours.
    for (int i = 0; i < 50; ++i) {
        b.step();
        const auto f = b.at(blink::flash_entry);
        EXPECT_TRUE(f == (blink::colour{63, 21, 21}) || f == (blink::colour{42, 0, 0}) ||
                    f == (blink::colour{63, 63, 21}));
    }
}

TEST(palette_blink, a_shake_moves_the_picture_for_as_many_ticks_as_it_was_given) {
    using blink = starspeed::games::flight::palette_blink;
    blink b;
    b.step();
    EXPECT_EQ(b.scroll(), 0);
    b.shake(30);
    int moved = 0;
    for (int i = 0; i < 29; ++i) {
        b.step();
        EXPECT_EQ(b.scroll() % 4, 0);
        EXPECT_LE(b.scroll(), 12);
        moved += b.scroll() != 0;
    }
    EXPECT_GT(moved, 10); // three steps in four are not zero
    b.step();
    EXPECT_EQ(b.scroll(), 0); // the last tick puts the picture back
    b.step();
    EXPECT_EQ(b.scroll(), 0);
}

TEST(attitude, a_joystick_asks_in_proportion_outside_its_middle) {
    using namespace starspeed::games::flight;
    EXPECT_EQ(stick_asks(16, -16, false).yaw, 0);
    EXPECT_EQ(stick_asks(16, -16, false).pitch, 0);
    EXPECT_EQ(stick_asks(18, 0, false).yaw, 0x100);
    EXPECT_EQ(stick_asks(-18, 20, false).yaw, -0x100);
    EXPECT_EQ(stick_asks(0, 20, false).pitch, -0x200);
    EXPECT_EQ(stick_asks(18, 0, true).roll, -0x100);
    EXPECT_EQ(stick_asks(18, 0, true).yaw, 0);
}

namespace {
/// Where the marks of a radar are put and in what colour.
struct coloured_canvas final : radar_canvas {
    struct mark {
        int x, y, colour;
    };
    std::vector<mark> plotted;
    int lines = 0;
    void plot(int x, int y, int colour) override { plotted.push_back({x, y, colour}); }
    void line(int, int, int, int, int) override { ++lines; }
};
} // namespace

TEST(radar, a_body_is_a_dot_of_two_by_two_in_its_own_colour_with_no_line_below_it) {
    const auto math = sine_math();
    radar r;
    coloured_canvas canvas;
    radar::contact_wide c;
    c.dx = 1500, c.dy = 800, c.dz = 0, c.dot = true, c.colour = 12;
    r.draw_contact_wide(canvas, math, identity(), c);
    ASSERT_EQ(canvas.plotted.size(), 4u);
    EXPECT_EQ(canvas.lines, 0);
    int left = 999, top = 999;
    for (const auto& m : canvas.plotted) {
        EXPECT_EQ(m.colour, 12);
        left = std::min(left, m.x), top = std::min(top, m.y);
    }
    for (const auto& m : canvas.plotted)
        EXPECT_TRUE(m.x - left <= 1 && m.y - top <= 1);
    // (Left without a colour a dot is the bright one.)
    coloured_canvas plain;
    c.colour = -1;
    r.draw_contact_wide(plain, math, identity(), c);
    ASSERT_EQ(plain.plotted.size(), 4u);
    EXPECT_EQ(plain.plotted.front().colour, 0xF);
    // A mark that is not a dot is as it was: a ship has its line and its blip in the bright colour,
    // and in its own colour where it has one.
    coloured_canvas ship;
    radar::contact_wide s;
    s.dx = 1500, s.dy = 800, s.category = 5;
    r.draw_contact_wide(ship, math, identity(), s);
    EXPECT_EQ(ship.lines, 1);
    for (const auto& m : ship.plotted)
        EXPECT_EQ(m.colour, 0xF);
    coloured_canvas blip;
    s.colour = 12;
    r.draw_contact_wide(blip, math, identity(), s);
    EXPECT_EQ(blip.lines, 1);
    ASSERT_EQ(blip.plotted.size(), ship.plotted.size());
    for (const auto& m : blip.plotted)
        EXPECT_EQ(m.colour, 12);
}

TEST(radar, a_body_past_the_range_is_put_at_the_rim_in_its_direction_when_it_is_to_be_clamped) {
    const auto math = sine_math();
    radar r;
    const int middle = (radar::width - 1) / 2;
    const auto first = [&](radar::contact_wide c) {
        coloured_canvas canvas;
        r.draw_contact_wide(canvas, math, identity(), c);
        return canvas.plotted;
    };
    radar::contact_wide sun;
    sun.dx = 225000000000ll, sun.dy = 0, sun.dz = 0, sun.dot = true, sun.colour = 14;
    // (Not clamped, it is out of sight like any other thing.)
    EXPECT_TRUE(first(sun).empty());
    sun.clamp = true;
    const auto right = first(sun);
    ASSERT_EQ(right.size(), 4u);
    // It is at the rim on the right, level with the middle of the field, where a thing at the range
    // along that axis is, and in its own colour (the colour does not change at the rim).
    radar::contact_wide at_range;
    at_range.dx = r.range() - r.range() / 64, at_range.dot = true, at_range.colour = 14;
    const auto rim = first(at_range);
    ASSERT_EQ(rim.size(), 4u);
    for (std::size_t i = 0; i < 4; ++i) {
        EXPECT_EQ(right[i].x, rim[i].x);
        EXPECT_EQ(right[i].y, rim[i].y);
        EXPECT_EQ(right[i].colour, 14);
    }
    EXPECT_GT(right.front().x, middle + 20);
    // On the left, at the same distance from the middle.
    sun.dx = -sun.dx;
    const auto left = first(sun);
    ASSERT_EQ(left.size(), 4u);
    EXPECT_LT(left.front().x, middle - 20);
    EXPECT_NEAR(middle - left.front().x, right.front().x - middle, 2);
    // Along a direction between axes, the place is that of the edge in that direction: a sun to
    // the right and ahead of the radar's plane is neither on the axis nor at the middle.
    sun.dx = 100000000000ll, sun.dy = 100000000000ll;
    const auto between = first(sun);
    ASSERT_EQ(between.size(), 4u);
    EXPECT_GT(between.front().x, middle + 5);
    EXPECT_NE(between.front().y, right.front().y);
    // A body in the range is where it is, clamped or not.
    radar::contact_wide near_one;
    near_one.dx = 1000, near_one.dot = true, near_one.colour = 3;
    const auto plain = first(near_one);
    near_one.clamp = true;
    const auto clamped = first(near_one);
    ASSERT_EQ(plain.size(), 4u);
    for (std::size_t i = 0; i < 4; ++i)
        EXPECT_EQ(plain[i].x, clamped[i].x);
    // A longer reach moves the rim out and the mark stays at the edge of the field.
    r.set_reach(200);
    const auto longer =
        first(sun = radar::contact_wide{300000000000ll, 0, 0, 0, false, 14, true, true});
    ASSERT_EQ(longer.size(), 4u);
    EXPECT_NEAR(longer.front().x, right.front().x, 2);
}

TEST(radar, a_pack_marks_bodies_only_where_its_radar_numbers_say_so) {
    EXPECT_FALSE(radar{}.marks_bodies());
    radar::tables t;
    EXPECT_EQ(t.mark_bodies, 0);
    t.mark_bodies = 1;
    EXPECT_TRUE(radar{t}.marks_bodies());
}

TEST(radar, a_thing_is_seen_within_the_range_on_every_axis_and_by_the_distance_estimate) {
    radar r;
    ASSERT_EQ(r.range(), 6400);
    radar::contact_wide c;
    c.dx = 6400;
    EXPECT_TRUE(r.sees(c));
    c.dx = 6401;
    EXPECT_FALSE(r.sees(c));
    c.dx = 5000, c.dy = 5000, c.dz = 5000;
    EXPECT_FALSE(r.sees(c)) << "(within each axis, but farther than the range)";
    c.dx = 3000, c.dy = 3000, c.dz = 0;
    EXPECT_TRUE(r.sees(c));
    c.dx = 300000000000ll, c.dy = 0, c.dz = 0;
    EXPECT_FALSE(r.sees(c));
    r.zoom_out();
    c.dx = 10000, c.dy = 0, c.dz = 0;
    EXPECT_TRUE(r.sees(c));
}

TEST(radar, the_longest_range_sees_what_any_zoom_would_not_and_leaves_the_zoom_alone) {
    radar::contact_wide c;
    c.dx = 10000;
    for (int step = 0; step < 3; ++step) {
        radar r;
        r.set_pace(150); // (the range follows the fittings and the pace in every level)
        for (int i = 0; i < step; ++i)
            r.zoom_out();
        const int level = r.level();
        EXPECT_TRUE(r.sees_at_longest(c)) << "level " << level;
        EXPECT_EQ(r.level(), level) << "the radar was not zoomed";
    }
    radar r;
    c.dx = 16384;
    EXPECT_TRUE(r.sees_at_longest(c));
    c.dx = 16385;
    EXPECT_FALSE(r.sees_at_longest(c));
    c.dx = 12000, c.dy = 12000, c.dz = 0;
    EXPECT_FALSE(r.sees_at_longest(c)) << "(the distance is the estimate's, as at any level)";
    radar::contact_wide none;
    none.dx = 300000000000ll;
    EXPECT_FALSE(r.sees_at_longest(none));
}
