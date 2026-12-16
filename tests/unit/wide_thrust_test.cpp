// The player's thrust in the wide world: with `thrust_accel` the player's ship has a velocity of
// its own that only its engines and impacts change. With the flight assist on the throttle is a
// speed along the nose and the engines push the velocity toward it, by at most the thrust, from
// any direction; with it off the throttle is a share of the thrust, the ship coasts, and turning
// it does not turn its velocity. The thrust goes with the working power cells, nothing is added to
// a fight with no thrust, and the other ships fly as they did, but for a ship whose script has it
// fly by thrust (`thrust_flight`), which flies as the player's does with the assist on.
#include "games/common/combat/wide/wide_math.h"
#include "games/common/combat/wide/wide_world.h"

#include <cstdint>
#include <cstdlib>
#include <gtest/gtest.h>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace wide = starspeed::games::combat::wide;

namespace {

/// What a fight is made of: no boxes and no tables beyond what a lone ship in empty space needs.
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

/// The numbers of a fight with thrust: no decay, nothing else changed from the defaults.
fight_world thrust_numbers(int accel, int power_ref = 0, int reverse = 0) {
    fight_world n;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0;
    n.thrust_accel = accel, n.thrust_power_ref = power_ref, n.reverse_fraction = reverse;
    return n;
}

/// A world with the player far from the edge, pointing along +y (the nose), with `top` its top
/// speed.
struct sortie {
    rig r;
    wide::wide_world w;
    sortie(const fight_world& n, int top) : w(r.env, n) {
        wide::spawn_player(w);
        w.bodies[0].at = {0, 0, 0};
        w.bodies[0].top_speed = top;
    }
    wide::body& ship() { return w.bodies[0]; }
    /// A speed of 1 is this many fine units a frame.
    std::int64_t fps() const { return std::int64_t{r.env.move_ticks} * 8; }
    /// The velocity the ship has now: its speed along the nose and its drift.
    wide::vec64 velocity() const {
        const auto& o = w.bodies[0];
        const std::int64_t sp = o.speed * fps();
        return {wide::mul30(sp, o.facing[1]) + o.drift.x, wide::mul30(sp, o.facing[4]) + o.drift.y,
                wide::mul30(sp, o.facing[7]) + o.drift.z};
    }
    /// One frame with the throttle at `throttle` (-1: the engines not worked).
    void frame(int throttle) {
        w.player_throttle = throttle;
        frame_input in;
        w.step(in, nullptr);
    }
};

std::int64_t speed_of(const wide::vec64& v) {
    return wide::length(v);
}

} // namespace

TEST(wide_thrust, the_thrust_goes_with_the_working_power_cells_and_the_pack_gives_none_by_default) {
    const fight_world defaults;
    EXPECT_EQ(defaults.thrust_accel, 0);
    EXPECT_EQ(defaults.thrust_power_ref, 0);
    EXPECT_EQ(defaults.reverse_fraction, 0);
    sortie none(thrust_numbers(0), 80);
    EXPECT_EQ(none.w.thrust_of_player(), 0);
    sortie f(thrust_numbers(96, 80), 80);
    EXPECT_EQ(f.w.thrust_of_player(), 96);
    f.ship().top_speed = 40;
    EXPECT_EQ(f.w.thrust_of_player(), 48) << "half the cells, half the thrust";
    f.ship().top_speed = 20;
    EXPECT_EQ(f.w.thrust_of_player(), 24);
    f.ship().top_speed = 200;
    EXPECT_EQ(f.w.thrust_of_player(), 96) << "more than the reference gives no more";
    f.ship().top_speed = 0;
    EXPECT_EQ(f.w.thrust_of_player(), 0) << "no power, no thrust";
    sortie plain(thrust_numbers(96), 20);
    EXPECT_EQ(plain.w.thrust_of_player(), 96) << "without a reference the thrust is the pack's";
}

TEST(wide_thrust, a_speed_percent_leaves_each_share_of_the_cells_its_thrust) {
    EXPECT_EQ(fight_world{}.player_speed_percent, 100);
    auto n = thrust_numbers(96, 72);
    n.player_speed_percent = 125;
    // The reference is in the ship's power: at 125 percent three cells' power of 72 is a top speed
    // of 90, which has the whole thrust, and one cell's (30) a third of it.
    sortie f(n, 90);
    EXPECT_EQ(f.w.thrust_of_player(), 96);
    f.ship().top_speed = 30;
    EXPECT_EQ(f.w.thrust_of_player(), 32);
    f.ship().top_speed = 72;
    EXPECT_EQ(f.w.thrust_of_player(), 76);
    f.ship().top_speed = 120;
    EXPECT_EQ(f.w.thrust_of_player(), 96) << "more than the reference gives no more";
    f.ship().top_speed = 0;
    EXPECT_EQ(f.w.thrust_of_player(), 0);
}

TEST(wide_thrust, a_speed_percent_that_cuts_the_top_speed_short_keeps_the_whole_thrust_at_the_cut) {
    // A top speed is cut at 32767. At a percent so high that the reference power (72) would make
    // 36000, the engines of the reference power reach the cut, which is the whole thrust.
    auto n = thrust_numbers(96, 72);
    n.player_speed_percent = 50000;
    sortie f(n, 32767);
    EXPECT_EQ(f.w.thrust_of_player(), 96) << "the cut top speed is the reference";
    f.ship().top_speed = 16383;
    EXPECT_EQ(f.w.thrust_of_player(), 96 * 16383 / 32767) << "about half the cut, half the thrust";
    // With a drive of 150 percent the body's top speed is cut at 32767 as well, and what the power
    // alone makes of it is 21845.
    f.w.player_drive_percent = 150;
    f.ship().top_speed = 32767;
    EXPECT_EQ(f.w.thrust_of_player(), 96 * 150 / 100);
    // A percent that makes the reference no more than the cut is as it was.
    auto m = thrust_numbers(96, 72);
    m.player_speed_percent = 45000; // (72 times 450 is 32400)
    sortie g(m, 32400);
    EXPECT_EQ(g.w.thrust_of_player(), 96);
    g.ship().top_speed = 16200;
    EXPECT_EQ(g.w.thrust_of_player(), 48);
}

TEST(wide_thrust, with_the_assist_on_the_ship_speeds_up_and_stops_in_the_frames_the_thrust_gives) {
    sortie f(thrust_numbers(96, 80), 80);
    const std::int64_t full = 80 * f.fps();
    // From rest to a throttle of 80: the velocity grows by the thrust a frame along the nose and
    // the ship is at its speed when the thrust is enough.
    int frames = 0;
    while (speed_of(f.velocity()) < full && frames < 100) {
        const auto before = speed_of(f.velocity());
        f.frame(80);
        ++frames;
        ASSERT_LE(speed_of(f.velocity()) - before, 96) << frames;
    }
    EXPECT_EQ(frames, static_cast<int>((full + 95) / 96));
    EXPECT_EQ(f.velocity().y, full);
    EXPECT_EQ(f.velocity().x, 0);
    // The throttle to nothing: it slows by the thrust a frame, and is still.
    frames = 0;
    while (speed_of(f.velocity()) > 0 && frames < 100) {
        f.frame(0);
        ++frames;
    }
    EXPECT_EQ(frames, static_cast<int>((full + 95) / 96));
    EXPECT_EQ(f.velocity().x, 0);
    EXPECT_EQ(f.velocity().y, 0);
    EXPECT_EQ(f.velocity().z, 0);
}

TEST(wide_thrust,
     fewer_working_cells_take_longer_to_stop_and_the_assist_burns_sideways_motion_off) {
    sortie weak(thrust_numbers(96, 80), 20), strong(thrust_numbers(96, 80), 80);
    weak.ship().drift = strong.ship().drift = {19200, 0, 0}; // sideways
    int weak_frames = 0, strong_frames = 0;
    wide::vec64 last{19200, 0, 0};
    while (weak.velocity().x != 0 && weak_frames < 1000) {
        weak.frame(0);
        ++weak_frames;
        ASSERT_LE(speed_of({last.x - weak.velocity().x, last.y - weak.velocity().y,
                            last.z - weak.velocity().z}),
                  24)
            << "no more than the thrust a frame";
        last = weak.velocity();
    }
    while (strong.velocity().x != 0 && strong_frames < 1000) {
        strong.frame(0);
        ++strong_frames;
    }
    EXPECT_EQ(strong_frames, 200);
    EXPECT_EQ(weak_frames, 800);
}

TEST(wide_thrust, a_turn_leaves_the_velocity_alone_and_the_assist_bends_it_by_the_thrust) {
    sortie f(thrust_numbers(96, 80), 80);
    f.ship().speed = 80;
    const auto v0 = f.velocity();
    // A quarter turn in one frame: the speed along the nose is no longer the velocity's.
    f.w.set_turning(0, {-0x4000, 0, 0});
    f.frame(80);
    const auto v1 = f.velocity();
    // The assist pushed it toward the new nose by at most the thrust.
    EXPECT_LE(speed_of({v1.x - v0.x, v1.y - v0.y, v1.z - v0.z}), 96);
    EXPECT_NE(v1.x, v0.x);
    EXPECT_GT(v1.y, v0.y - 100);
}

TEST(wide_thrust, with_the_assist_off_the_throttle_is_thrust_and_the_ship_coasts_through_a_turn) {
    sortie f(thrust_numbers(96, 80), 80);
    f.w.assist_player = false;
    // Half the throttle is half the thrust, along the nose.
    f.frame(40);
    f.frame(40);
    EXPECT_EQ(f.velocity().y, 96);
    EXPECT_EQ(f.velocity().x, 0);
    // The throttle at nothing does not brake: the velocity stays for ever.
    const auto coasting = f.velocity();
    for (int i = 0; i < 500; ++i)
        f.frame(0);
    EXPECT_EQ(f.velocity().x, coasting.x);
    EXPECT_EQ(f.velocity().y, coasting.y);
    // Turning the ship does not turn its velocity; thrust then adds along the new nose.
    f.w.set_turning(0, {-0x4000, 0, 0});
    f.frame(0);
    EXPECT_NEAR(static_cast<double>(f.velocity().y), static_cast<double>(coasting.y), 2.0);
    EXPECT_NEAR(static_cast<double>(f.velocity().x), 0.0, 2.0);
    f.frame(80);
    EXPECT_NEAR(static_cast<double>(f.velocity().y), static_cast<double>(coasting.y), 2.0);
    EXPECT_GT(std::abs(f.velocity().x), 90) << "the thrust is along the new nose";
}

TEST(wide_thrust, the_engines_give_no_speed_past_the_top_speed_but_a_ram_can_carry_more) {
    sortie f(thrust_numbers(96, 80), 20);
    f.w.assist_player = false;
    for (int i = 0; i < 400; ++i)
        f.frame(20);
    EXPECT_LE(speed_of(f.velocity()), 20 * f.fps());
    EXPECT_GE(speed_of(f.velocity()), 20 * f.fps() - 1);
    // A velocity already past it is not taken down by thrust, nor raised.
    f.ship().speed = 0;
    f.ship().drift = {0, 5000, 0};
    f.frame(20);
    EXPECT_GE(speed_of(f.velocity()), 5000 - 1);
    EXPECT_LE(speed_of(f.velocity()), 5000 + 1);
}

TEST(wide_thrust,
     a_reverse_fraction_takes_forward_motion_off_with_the_throttle_at_nothing_and_no_more) {
    sortie f(thrust_numbers(96, 80, 500), 80);
    f.w.assist_player = false;
    f.ship().drift = {0, 200, 0};
    f.frame(0);
    EXPECT_EQ(f.velocity().y, 200 - 48) << "half the thrust, backward";
    for (int i = 0; i < 10; ++i)
        f.frame(0);
    EXPECT_EQ(f.velocity().y, 0) << "it stops the motion and does not carry on backward";
    // Sideways motion is not braked by it, and thrust forward is not either.
    f.ship().drift = {300, 0, 0};
    f.frame(0);
    EXPECT_EQ(f.velocity().x, 300);
    f.frame(80);
    EXPECT_EQ(f.velocity().y, 96);
    // Without a reverse fraction, the throttle at nothing never brakes.
    sortie none(thrust_numbers(96, 80, 0), 80);
    none.w.assist_player = false;
    none.ship().drift = {0, 200, 0};
    for (int i = 0; i < 20; ++i)
        none.frame(0);
    EXPECT_EQ(none.velocity().y, 200);
}

TEST(wide_thrust, a_fight_without_thrust_ignores_the_throttle_and_the_assist_and_hashes_alike) {
    sortie a(thrust_numbers(0), 80), b(thrust_numbers(0), 80);
    a.ship().speed = b.ship().speed = 30;
    b.w.assist_player = false;
    for (int i = 0; i < 50; ++i) {
        a.frame(0);
        b.frame(80);
    }
    EXPECT_EQ(a.ship().at, b.ship().at);
    EXPECT_EQ(a.ship().speed, 30) << "the speed is only the screen's to set";
    EXPECT_EQ(a.w.hash(), b.w.hash());
    // With thrust, the switch is part of the hash; with the assist on there is nothing added.
    sortie on(thrust_numbers(96), 80), off(thrust_numbers(96), 80);
    off.w.assist_player = false;
    EXPECT_NE(on.w.hash(), off.w.hash());
}

TEST(wide_thrust, only_the_players_ship_flies_by_thrust_and_a_craft_flown_coasts) {
    sortie with(thrust_numbers(96, 80), 80), without(thrust_numbers(0), 80);
    // Another ship's speed and drift act as ever: the ship moves along its nose and its drift is
    // cancelled while it does.
    for (auto* const f : {&with, &without}) {
        const int n = f->w.allocate();
        auto& o = f->w.bodies[static_cast<std::size_t>(n)];
        o.set_state(0x205);
        o.model = 0x100;
        o.hull = 20000;
        o.speed = 40;
        o.drift = {3000, 0, 0};
        o.at = o.previous = {100000000, 0, 0};
    }
    for (int i = 0; i < 20; ++i) {
        with.frame(80);
        without.frame(80);
    }
    EXPECT_EQ(with.w.bodies[2].at, without.w.bodies[2].at);
    EXPECT_EQ(with.w.bodies[2].drift, without.w.bodies[2].drift);
    // The player's engines are not worked while a craft is flown (-1): the ship coasts.
    with.ship().speed = 0;
    with.ship().drift = {0, 300, 0};
    for (int i = 0; i < 30; ++i)
        with.frame(-1);
    EXPECT_EQ(with.velocity().y, 300);
}

TEST(wide_thrust, a_throttle_above_the_top_speed_asks_the_assist_for_no_more_than_the_top) {
    // The cells are lost (the top speed comes down) while the throttle stays where it was.
    sortie f(thrust_numbers(96, 80), 80);
    for (int i = 0; i < 40; ++i)
        f.frame(80);
    ASSERT_EQ(speed_of(f.velocity()), 80 * f.fps());
    f.ship().top_speed = 20;
    for (int i = 0; i < 400; ++i)
        f.frame(80);
    EXPECT_EQ(speed_of(f.velocity()), 20 * f.fps()) << "the engines bring it to the top and hold";
    // (From rest the same: the throttle's excess is not asked for.)
    sortie g(thrust_numbers(96, 80), 20);
    for (int i = 0; i < 400; ++i)
        g.frame(80);
    EXPECT_EQ(speed_of(g.velocity()), 20 * g.fps());
}

namespace {

/// A ship of an enemy fleet far ahead of the player, pointing along +y, flying at `speed`.
int fleet_ship(sortie& f, bool by_thrust, int speed, int accel, int top) {
    const int n = f.w.allocate();
    auto& o = f.w.bodies[static_cast<std::size_t>(n)];
    o.set_state(0x205);
    o.at = o.previous = {0, 100000 * 256, 0};
    o.hull = 500, o.radius = 60;
    o.speed = o.want_speed = speed;
    o.accel = accel, o.top_speed = top;
    o.thrust_flight = by_thrust ? 1 : 0;
    return n;
}

wide::vec64 velocity_of_body(const sortie& f, int i) {
    const wide::vec v = f.w.velocity_of(f.w.bodies[static_cast<std::size_t>(i)]);
    return {v.x, v.y, v.z};
}

std::int64_t change(const wide::vec64& a, const wide::vec64& b) {
    return wide::length({a.x - b.x, a.y - b.y, a.z - b.z});
}

} // namespace

TEST(wide_thrust, a_fleets_ship_by_thrust_keeps_its_velocity_as_it_turns_and_changes_it_by_accel) {
    sortie f(thrust_numbers(96), 80);
    const int n = fleet_ship(f, true, 100, 2, 100);
    ASSERT_GE(n, 2);
    auto& o = f.w.bodies[static_cast<std::size_t>(n)];
    const std::int64_t fps = f.fps();
    // Turned a quarter turn at once, with its way left where it was.
    o.set_angles(0x40000000u, 0, 0);
    o.speed = 0;
    o.drift = {0, static_cast<std::int32_t>(100 * fps), 0};
    wide::vec64 was = velocity_of_body(f, n);
    f.frame(0);
    wide::vec64 now = velocity_of_body(f, n);
    // One frame of the engines: the velocity moved by `accel` speed units toward the new nose.
    EXPECT_NEAR(change(now, was), 2 * fps, 2);
    EXPECT_GT(now.y, 97 * fps) << "most of its way is still the old one";
    // It comes to its nose times the speed asked for, never changing faster than that.
    for (int i = 0; i < 200; ++i) {
        was = now;
        f.frame(0);
        now = velocity_of_body(f, n);
        ASSERT_LE(change(now, was), 2 * fps + 2) << i;
    }
    EXPECT_NEAR(now.x, wide::mul30(100 * fps, o.facing[1]), fps);
    EXPECT_NEAR(now.y, wide::mul30(100 * fps, o.facing[4]), fps);
    EXPECT_NEAR(o.speed, 100, 1);
}

TEST(wide_thrust, a_ship_by_thrust_is_held_to_its_top_speed_and_may_back_off) {
    sortie f(thrust_numbers(96), 80);
    const int n = fleet_ship(f, true, 0, 5, 50);
    auto& o = f.w.bodies[static_cast<std::size_t>(n)];
    o.want_speed = 900;
    for (int i = 0; i < 40; ++i)
        f.frame(0);
    EXPECT_EQ(o.speed, 50);
    o.want_speed = -30;
    f.frame(0);
    EXPECT_EQ(o.speed, 45) << "5 a frame down";
    for (int i = 0; i < 40; ++i)
        f.frame(0);
    // (Way backward is all drift.)
    EXPECT_EQ(o.speed, 0);
    EXPECT_NEAR(velocity_of_body(f, n).y, -30 * f.fps(), 2);
}

TEST(wide_thrust, a_ship_without_the_flag_turns_its_way_with_its_nose_as_before) {
    sortie f(thrust_numbers(96), 80);
    const int n = fleet_ship(f, false, 100, 2, 100);
    auto& o = f.w.bodies[static_cast<std::size_t>(n)];
    o.set_angles(0x40000000u, 0, 0);
    f.frame(0);
    const wide::vec64 now = velocity_of_body(f, n);
    EXPECT_NEAR(now.x, wide::mul30(100 * f.fps(), o.facing[1]), 2);
    EXPECT_NEAR(now.y, wide::mul30(100 * f.fps(), o.facing[4]), 2);
}

TEST(wide_thrust, a_ship_by_thrust_is_told_apart_in_the_hash) {
    sortie f(thrust_numbers(96), 80), g(thrust_numbers(96), 80);
    fleet_ship(f, false, 0, 2, 100);
    const int n = fleet_ship(g, false, 0, 2, 100);
    EXPECT_EQ(f.w.hash(), g.w.hash());
    g.w.bodies[static_cast<std::size_t>(n)].thrust_flight = 1;
    EXPECT_NE(f.w.hash(), g.w.hash());
}
