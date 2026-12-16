// The player's maneuvering thrusters in the wide world: with `thrust_accel` and the pack's thruster
// numbers the cockpit's orders (`player_thrusters`: -1, 0 or 1 for sway, heave and roll) push the
// player's velocity along the ship's own sideways and up axes by the force the pack gives over the
// ship's mass, and its spin about the nose by the torque the pack gives. The push goes with the
// working power cells as the main drive's does, stops at the thrusters' own top speed, and with the
// flight assist on leaves alone the axis it works on. Without the numbers nothing changes.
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

/// A fight with thrust, a player mass of 512 and thrusters of an acceleration of 24 fine units a
/// frame sideways and 16 up (forces of 512 times that), a roll of 100, and no decay.
fight_world numbers(bool thrusters = true) {
    fight_world n;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0;
    n.thrust_accel = 96, n.thrust_power_ref = 80, n.player_mass = 512;
    if (thrusters) {
        n.thruster_sway = 24 * 512, n.thruster_heave = 16 * 512;
        n.thruster_roll = 100, n.thruster_top = 20, n.thruster_surge = 20 * 512;
    }
    return n;
}

struct sortie {
    rig r;
    wide::wide_world w;
    explicit sortie(const fight_world& n, int top = 80) : w(r.env, n) {
        wide::spawn_player(w);
        w.bodies[0].at = {0, 0, 0};
        w.bodies[0].top_speed = top;
    }
    wide::body& ship() { return w.bodies[0]; }
    std::int64_t fps() const { return std::int64_t{r.env.move_ticks} * 8; }
    wide::vec64 velocity() const {
        const auto& o = w.bodies[0];
        const std::int64_t sp = o.speed * fps();
        return {wide::mul30(sp, o.facing[1]) + o.drift.x, wide::mul30(sp, o.facing[4]) + o.drift.y,
                wide::mul30(sp, o.facing[7]) + o.drift.z};
    }
    void frame(int sway, int heave = 0, int roll = 0, int throttle = 0, int surge = 0) {
        w.player_throttle = throttle;
        w.player_thrusters = {sway, heave, roll, surge};
        frame_input in;
        w.step(in, nullptr);
    }
};

} // namespace

TEST(wide_thruster, the_pack_gives_none_by_default_and_a_fight_without_them_is_as_it_was) {
    const fight_world defaults;
    EXPECT_EQ(defaults.thruster_sway, 0);
    EXPECT_EQ(defaults.thruster_heave, 0);
    EXPECT_EQ(defaults.thruster_roll, 0);
    EXPECT_EQ(defaults.thruster_top, 0);
    EXPECT_EQ(defaults.thruster_surge, 0);
    sortie a(numbers(false)), b(numbers(false));
    for (int i = 0; i < 40; ++i) {
        a.frame(0);
        b.frame(1, 1, 1, 0, 1); // (orders to thrusters the pack does not have)
    }
    EXPECT_EQ(a.w.hash(), b.w.hash());
    EXPECT_EQ(b.velocity().x, 0);
    EXPECT_EQ(b.velocity().z, 0);
    EXPECT_EQ(b.ship().spin.y, 0);
}

TEST(wide_thruster, sway_and_heave_push_along_the_ships_own_axes_by_the_force_over_the_mass) {
    sortie f(numbers());
    f.w.assist_player = false;
    f.frame(1);
    EXPECT_EQ(f.velocity().x, 24) << "sway right: one frame of the acceleration";
    EXPECT_EQ(f.velocity().y, 0);
    EXPECT_EQ(f.velocity().z, 0);
    f.frame(1);
    EXPECT_EQ(f.velocity().x, 48);
    f.frame(-1);
    f.frame(-1);
    EXPECT_EQ(f.velocity().x, 0) << "equal and opposite";
    sortie g(numbers());
    g.w.assist_player = false;
    for (int i = 0; i < 3; ++i)
        g.frame(0, 1);
    EXPECT_EQ(g.velocity().z, 48) << "heave up";
    EXPECT_EQ(g.velocity().x, 0);
    for (int i = 0; i < 6; ++i)
        g.frame(0, -1);
    EXPECT_EQ(g.velocity().z, -48) << "heave down";
    // Opposite orders in one frame are no order.
    sortie h(numbers());
    h.w.assist_player = false;
    h.frame(0, 0, 0);
    EXPECT_EQ(h.velocity().x, 0);
}

TEST(wide_thruster, the_axes_are_the_ships_own_after_it_turns_and_a_heavier_ship_is_pushed_less) {
    sortie f(numbers());
    f.w.assist_player = false;
    f.w.set_turning(0, {0, 0, -0x4000}); // a quarter turn about the nose (a roll)
    f.frame(0);
    f.frame(1);
    // The ship's right is now the world's up or down: not along x.
    EXPECT_EQ(f.velocity().x, 0);
    EXPECT_EQ(std::abs(f.velocity().z), 24);
    auto heavy = numbers();
    heavy.player_mass = 1024;
    sortie g(heavy);
    g.w.assist_player = false;
    g.frame(1);
    EXPECT_EQ(g.velocity().x, 12) << "twice the mass, half the acceleration";
}

TEST(wide_thruster, the_thrust_goes_with_the_working_power_cells_and_none_is_none) {
    sortie f(numbers(), 40); // half the cells
    f.w.assist_player = false;
    f.frame(1);
    EXPECT_EQ(f.velocity().x, 12);
    f.ship().top_speed = 0;
    f.frame(1);
    EXPECT_EQ(f.velocity().x, 12) << "no power, no push";
}

TEST(wide_thruster, a_thruster_stops_at_its_top_speed_and_a_speed_past_it_is_not_taken_down) {
    sortie f(numbers());
    f.w.assist_player = false;
    for (int i = 0; i < 100; ++i)
        f.frame(1);
    EXPECT_EQ(f.velocity().x, 20 * f.fps());
    f.ship().drift = {5000, 0, 0};
    f.frame(1);
    EXPECT_EQ(f.velocity().x, 5000);
    f.frame(-1);
    EXPECT_EQ(f.velocity().x, 5000 - 24) << "the other way is not held";
}

TEST(wide_thruster, with_the_assist_on_the_axis_worked_is_left_alone_and_the_rest_is_still_held) {
    sortie f(numbers());
    f.ship().drift = {0, 0, 300}; // an upward drift the assist would take off
    f.ship().speed = 0;
    for (int i = 0; i < 10; ++i)
        f.frame(1); // sway: only that axis is the thrusters'
    EXPECT_EQ(f.velocity().x, 240);
    EXPECT_EQ(f.velocity().z, 0) << "the assist burned the drift off, 96 a frame";
    // Released, the assist takes the sway off by its own thrust.
    f.frame(0);
    EXPECT_EQ(f.velocity().x, 240 - 96);
    f.frame(0);
    f.frame(0);
    EXPECT_EQ(f.velocity().x, 0);
    // With the assist off the same drift stays and the sway is the same.
    sortie g(numbers());
    g.w.assist_player = false;
    g.ship().drift = {0, 0, 300};
    for (int i = 0; i < 10; ++i)
        g.frame(1);
    EXPECT_EQ(g.velocity().x, 240);
    EXPECT_EQ(g.velocity().z, 300);
}

TEST(wide_thruster, roll_turns_the_body_about_its_nose_and_the_spin_stays_without_a_decay) {
    sortie f(numbers());
    f.frame(0, 0, 1);
    const std::int32_t one = f.ship().spin.y;
    EXPECT_EQ(one, 100 << 12) << "the torque in the units of the pack's hold";
    EXPECT_EQ(f.ship().spin.x, 0);
    EXPECT_EQ(f.ship().spin.z, 0);
    f.frame(0, 0, 1);
    EXPECT_EQ(f.ship().spin.y, 2 * one);
    f.frame(0, 0, -1);
    f.frame(0, 0, -1);
    EXPECT_EQ(f.ship().spin.y, 0) << "equal and opposite";
    // The body has turned about its nose: the nose is still where it was, the up is not.
    EXPECT_NEAR(f.ship().facing[1], 0, 1 << 12);
    EXPECT_NEAR(f.ship().facing[4], 1 << 30, 1 << 12);
    EXPECT_NE(f.ship().facing[2], 0);
    // The spin is held to the spin cap.
    sortie g(numbers());
    for (int i = 0; i < 2000; ++i)
        g.frame(0, 0, 1);
    const std::int32_t cap = static_cast<std::int32_t>(g.w.numbers().spin_cap) << 16;
    EXPECT_LE(g.ship().spin.y, cap);
    EXPECT_GE(g.ship().spin.y, cap - (100 << 12));
}

TEST(wide_thruster, only_a_tug_that_is_flown_uses_them_and_they_are_deterministic) {
    sortie f(numbers());
    f.w.player_throttle = -1; // (a craft is flown: the tug's engines are not worked)
    f.w.player_thrusters = {1, 1, 1};
    frame_input in;
    for (int i = 0; i < 5; ++i)
        f.w.step(in, nullptr);
    EXPECT_EQ(f.velocity().x, 0);
    EXPECT_EQ(f.ship().spin.y, 0);
    sortie a(numbers()), b(numbers());
    for (int i = 0; i < 60; ++i) {
        a.frame(i % 3 - 1, i % 5 == 0 ? 1 : 0, i % 7 == 0 ? 1 : -1, 30);
        b.frame(i % 3 - 1, i % 5 == 0 ? 1 : 0, i % 7 == 0 ? 1 : -1, 30);
    }
    EXPECT_EQ(a.w.hash(), b.w.hash());
}

TEST(wide_thruster, surge_is_a_burst_along_the_nose_forward_or_astern_and_leaves_the_throttle_be) {
    sortie f(numbers());
    f.w.assist_player = false;
    f.frame(0, 0, 0, 0, 1);
    EXPECT_EQ(f.velocity().y, 20) << "the force over the mass, along the nose";
    EXPECT_EQ(f.velocity().x, 0);
    EXPECT_EQ(f.velocity().z, 0);
    EXPECT_EQ(f.w.player_throttle, 0) << "the throttle is the cockpit's and is not touched";
    f.frame(0, 0, 0, 0, 1);
    EXPECT_EQ(f.velocity().y, 40);
    // Astern: the main drive cannot go there, the burst can.
    sortie g(numbers());
    g.w.assist_player = false;
    for (int i = 0; i < 3; ++i)
        g.frame(0, 0, 0, 0, -1);
    EXPECT_EQ(g.velocity().y, -60);
    // It stops at the thrusters' top speed, either way.
    for (int i = 0; i < 100; ++i)
        g.frame(0, 0, 0, 0, -1);
    EXPECT_EQ(g.velocity().y, -20 * g.fps());
    // The power cells scale it as they do the others.
    sortie h(numbers(), 40);
    h.w.assist_player = false;
    h.frame(0, 0, 0, 0, 1);
    EXPECT_EQ(h.velocity().y, 10);
    // With the assist on, the axis is let be while the burst is worked and the assist takes the
    // speed back to the throttle's once it is let go.
    sortie k(numbers());
    for (int i = 0; i < 5; ++i)
        k.frame(0, 0, 0, 0, 1);
    EXPECT_EQ(k.velocity().y, 100);
    k.frame(0);
    EXPECT_EQ(k.velocity().y, 4) << "the assist's thrust of 96 takes it back toward the throttle";
    // None in the pack, none from the key.
    auto none = numbers();
    none.thruster_surge = 0;
    sortie m(none);
    m.w.assist_player = false;
    m.frame(0, 0, 0, 0, 1);
    EXPECT_EQ(m.velocity().y, 0);
}

TEST(wide_thruster, the_push_eases_in_over_the_ramps_frames_and_starts_again_after_a_release) {
    auto n = numbers();
    n.thruster_ramp = 4;
    sortie f(n);
    f.w.assist_player = false;
    const int want[] = {6, 18, 36, 60, 84}; // 24 a frame, a quarter, a half, three quarters, whole
    for (int speed : want) {
        f.frame(1);
        EXPECT_EQ(f.velocity().x, speed);
    }
    f.frame(0);
    EXPECT_EQ(f.velocity().x, 84) << "letting go ends the push (the speed stays: no assist)";
    f.frame(1);
    EXPECT_EQ(f.velocity().x, 90) << "and a new push begins at a quarter of the force";
    // The surge and the heave ease in the same way, and the other way is as slow.
    sortie g(n);
    g.w.assist_player = false;
    g.frame(0, 0, 0, 0, -1);
    g.frame(0, 1, 0, 0, -1);
    EXPECT_EQ(g.velocity().y, -5 - 10);
    EXPECT_EQ(g.velocity().z, 4);
    // A push the other way after a held one goes back through nothing.
    sortie h(n);
    h.w.assist_player = false;
    h.frame(1);
    h.frame(1);
    h.frame(-1);
    EXPECT_EQ(h.velocity().x, 6 + 12 - 6) << "the new order starts again from a quarter";
}

TEST(wide_thruster, roll_eases_in_and_the_hold_brings_it_gently_to_rest_after_the_release) {
    auto n = numbers();
    n.thruster_ramp = 4;
    n.hold_torque = 40;
    sortie f(n);
    f.frame(0, 0, 1);
    EXPECT_EQ(f.ship().spin.y, 0) << "a quarter of the torque is less than the hold's";
    f.frame(0, 0, 1);
    const std::int32_t first = f.ship().spin.y;
    EXPECT_GT(first, 0);
    EXPECT_LT(first, 100 << 12) << "half the torque less what the hold takes";
    for (int i = 0; i < 6; ++i)
        f.frame(0, 0, 1);
    EXPECT_GT(f.ship().spin.y, first);
    f.frame(0, 0, 0);
    EXPECT_GT(f.ship().spin.y, 0) << "it does not stop at once";
    int frames = 1;
    while (f.ship().spin.y != 0 && frames < 400) {
        f.frame(0, 0, 0);
        ++frames;
    }
    EXPECT_EQ(f.ship().spin.y, 0);
    EXPECT_GT(frames, 3);
    EXPECT_LT(frames, 400);
}

TEST(wide_thruster, with_the_assist_on_the_speed_a_burst_gave_fades_by_its_share_each_frame) {
    auto n = numbers();
    n.thruster_settle = 100; // a tenth of what is left, a frame
    sortie f(n);
    for (int i = 0; i < 5; ++i)
        f.frame(1);
    EXPECT_EQ(f.velocity().x, 120);
    f.frame(0);
    EXPECT_EQ(f.velocity().x, 108) << "a tenth of 120 (the assist alone would take 96)";
    f.frame(0);
    EXPECT_EQ(f.velocity().x, 108 - 11) << "a tenth of 108, rounded up";
    std::int64_t last = f.velocity().x;
    int frames = 2;
    while (f.velocity().x != 0 && frames < 400) {
        f.frame(0);
        EXPECT_LT(f.velocity().x, last) << "it only ever slows";
        EXPECT_GE(f.velocity().x, 0);
        last = f.velocity().x;
        ++frames;
    }
    EXPECT_EQ(f.velocity().x, 0) << "and comes to rest";
    EXPECT_GT(frames, 20) << "gently, over many frames";
    // The same without the number: the assist takes it off by its thrust.
    sortie g(numbers());
    for (int i = 0; i < 5; ++i)
        g.frame(1);
    g.frame(0);
    EXPECT_EQ(g.velocity().x, 24);
    // A burst along the nose is a speed the throttle does not ask for, and fades the same.
    sortie h(n);
    for (int i = 0; i < 5; ++i)
        h.frame(0, 0, 0, 0, 1);
    EXPECT_EQ(h.velocity().y, 100);
    h.frame(0);
    EXPECT_EQ(h.velocity().y, 90);
    // The throttle's own speed is not faded: a ship held at 10 keeps it.
    sortie k(n);
    k.ship().speed = 10;
    for (int i = 0; i < 20; ++i)
        k.frame(0, 0, 0, 10);
    EXPECT_EQ(k.velocity().y, 10 * k.fps());
}

TEST(wide_thruster, a_lowered_throttle_keeps_the_momentum_until_the_retro_thrusters_catch_up) {
    auto n = numbers(false);
    n.throttle_catch_up = 8;
    sortie f(n);
    f.ship().speed = 10; // 320 fine units a frame along the nose, the throttle at nothing
    f.frame(0);
    EXPECT_EQ(f.velocity().y, 312);
    for (int i = 0; i < 38; ++i)
        f.frame(0);
    EXPECT_EQ(f.velocity().y, 8) << "39 frames in";
    f.frame(0);
    EXPECT_EQ(f.velocity().y, 0) << "at rest after 40, not after the 4 the thrust would take";
    f.frame(0);
    EXPECT_EQ(f.velocity().y, 0);
    // Without the number, as always: the thrust of 96 a frame.
    sortie g(numbers(false));
    g.ship().speed = 10;
    g.frame(0);
    EXPECT_EQ(g.velocity().y, 224);
    for (int i = 0; i < 3; ++i)
        g.frame(0);
    EXPECT_EQ(g.velocity().y, 0);
    // The number never gives the retro thrusters more than the thrust.
    n.throttle_catch_up = 5000;
    sortie h(n);
    h.ship().speed = 10;
    h.frame(0);
    EXPECT_EQ(h.velocity().y, 224);
    // It holds the way down only: raising the throttle is the thrust's, and the sideways drift is
    // still burned off by it.
    sortie k(n);
    n.throttle_catch_up = 8;
    sortie m(n);
    for (int i = 0; i < 3; ++i) {
        k.frame(0, 0, 0, 20);
        m.frame(0, 0, 0, 20);
    }
    EXPECT_EQ(k.velocity().y, m.velocity().y);
    sortie d(n);
    d.ship().drift = {300, 0, 0};
    d.frame(0);
    EXPECT_EQ(d.velocity().x, 300 - 96) << "the drift is not the throttle's to hold back";
    // A stop (the throttle to nothing) from speed reaches rest and stays there.
    sortie s(n);
    s.ship().speed = 40;
    int frames = 0;
    while (s.velocity().y != 0 && frames < 500) {
        s.frame(0);
        ++frames;
    }
    EXPECT_EQ(frames, 40 * 32 / 8);
    EXPECT_EQ(s.velocity().y, 0);
}

TEST(wide_thruster, a_raised_throttle_spools_the_thrust_up_over_its_frames) {
    auto n = numbers(false);
    n.throttle_spool = 4;
    sortie f(n);
    const int want[] = {24, 72, 144, 240, 336}; // a quarter, a half, three quarters, then whole
    for (int speed : want) {
        f.frame(0, 0, 0, 20);
        EXPECT_EQ(f.velocity().y, speed);
    }
    // Once the speed is there nothing more is asked, and a new rise starts again from a quarter.
    for (int i = 0; i < 10; ++i)
        f.frame(0, 0, 0, 20);
    EXPECT_EQ(f.velocity().y, 20 * f.fps());
    const auto before = f.velocity().y;
    f.frame(0, 0, 0, 40);
    EXPECT_EQ(f.velocity().y, before + 24);
    // The assist off: the thrust setting's push spools the same way.
    sortie g(n);
    g.w.assist_player = false;
    const int pushed[] = {12, 36, 72, 120};
    for (int speed : pushed) {
        g.frame(0, 0, 0, 40);
        EXPECT_EQ(g.velocity().y, speed);
    }
    // Without the number the whole thrust is there at once, and nothing is told apart.
    sortie h(numbers(false));
    h.frame(0, 0, 0, 20);
    EXPECT_EQ(h.velocity().y, 96);
    sortie a(numbers(false)), b(n);
    for (int i = 0; i < 30; ++i) {
        a.frame(0);
        b.frame(0);
    }
    EXPECT_EQ(a.w.hash(), b.w.hash());
    sortie c(n), d(n);
    for (int i = 0; i < 30; ++i) {
        c.frame(0, 0, 0, i % 9 * 4);
        d.frame(0, 0, 0, i % 9 * 4);
    }
    EXPECT_EQ(c.w.hash(), d.w.hash());
}

TEST(wide_thruster, momentum_changes_nothing_while_off_and_only_what_is_in_use_is_hashed) {
    sortie a(numbers());
    auto n = numbers();
    n.thruster_ramp = 4, n.thruster_settle = 80;
    sortie b(n);
    for (int i = 0; i < 40; ++i) {
        a.frame(0);
        b.frame(0);
    }
    EXPECT_EQ(a.w.hash(), b.w.hash()) << "no orders, nothing to tell apart";
    sortie c(n), d(n);
    for (int i = 0; i < 30; ++i) {
        c.frame(i % 4 == 0 ? 1 : 0, i % 3 == 0 ? 1 : 0, i % 5 == 0 ? -1 : 0, 20,
                i % 7 == 0 ? 1 : 0);
        d.frame(i % 4 == 0 ? 1 : 0, i % 3 == 0 ? 1 : 0, i % 5 == 0 ? -1 : 0, 20,
                i % 7 == 0 ? 1 : 0);
    }
    EXPECT_EQ(c.w.hash(), d.w.hash()) << "deterministic";
    sortie e(n);
    e.frame(1);
    sortie g(numbers());
    g.frame(1);
    EXPECT_NE(e.w.hash(), g.w.hash()) << "a push that is easing in or fading is part of the state";
}

TEST(wide_thruster, the_use_is_the_size_of_the_push_the_cockpit_reads_for_its_dial) {
    // (Thousandths of the whole force on all four axes at once: one axis alone is half of that.)
    auto n = numbers();
    n.thruster_ramp = 4;
    sortie f(n);
    EXPECT_EQ(f.w.thruster_use(), 0);
    f.frame(1);
    EXPECT_EQ(f.w.thruster_use(), 125) << "a quarter of the force on one axis";
    f.frame(1);
    f.frame(1);
    f.frame(1);
    EXPECT_EQ(f.w.thruster_use(), 500) << "the whole force on one axis";
    f.frame(1, 1, 1, 0, 1);
    EXPECT_EQ(f.w.thruster_use(), 544) << "the others begin at a quarter";
    for (int i = 0; i < 4; ++i)
        f.frame(1, 1, 1, 0, 1);
    EXPECT_EQ(f.w.thruster_use(), 1000);
    f.frame(0);
    EXPECT_EQ(f.w.thruster_use(), 0) << "a release ends the push; the cockpit eases its needle";
    // A craft that is flown works none.
    f.w.player_throttle = -1;
    f.w.player_thrusters = {1, 1, 1, 1};
    frame_input in;
    f.w.step(in, nullptr);
    EXPECT_EQ(f.w.thruster_use(), 0);
    // Without a ramp the orders are the whole force; without thrusters in the pack, none.
    sortie g(numbers());
    g.frame(1, 0, 0, 0, 1);
    EXPECT_EQ(g.w.thruster_use(), 707);
    sortie none(numbers(false));
    none.frame(1, 1, 1, 0, 1);
    EXPECT_EQ(none.w.thruster_use(), 0);
}
