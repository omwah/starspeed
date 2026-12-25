// A docking port's clamp in the wide world: it draws the ship to the mark and holds it there, turns
// with its body, measures the speed against the mark's own motion, keeps everything but damage from
// moving the held ship, and lets it go with a push.
#include "games/wide/combat/wide_math.h"
#include "games/wide/combat/wide_world.h"
#include "games/wide/screens/port_readout.h"

#include <algorithm>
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

fight_world numbers() {
    fight_world n;
    n.world = fight_world::kind::wide;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0;
    n.thrust_accel = 96;
    n.thruster_sway = n.thruster_heave = n.thruster_surge = 64;
    n.scenery_bodies = 2;
    return n;
}

/// A port 300 units toward -y of a body 6000 units ahead, with room for a released ship.
wide::dock_spec clamp_port() {
    wide::dock_spec port;
    port.at = {0, -300, 0};
    port.tolerance = 72, port.approach = 120, port.speed = 13, port.lined = 2731, port.hold = 5;
    port.clamp = true;
    return port;
}

constexpr int mark_y = (6000 - 300) * 256;

struct sortie {
    rig r;
    wide::wide_world w;
    int ark = -1;
    std::vector<event> told;
    explicit sortie(wide::dock_spec port = clamp_port(), wide::angle turn = 0,
                    fight_world n = numbers())
        : w(r.env, n) {
        wide::spawn_player(w);
        w.bodies[0].top_speed = 180;
        w.bodies[0].radius = 20;
        wide::scenery_spec spec;
        spec.at = {0, 6000 * 256, 0};
        spec.radius = 100;
        spec.turn = turn;
        spec.ports = {port};
        ark = w.add_scenery(spec);
        // (Far off, so that the start is no docking there already.)
        w.bodies[0].at = {0, 0, 0};
    }
    void frame(int throttle = 0) {
        w.events.clear();
        w.player_throttle = throttle;
        frame_input in;
        w.step(in, nullptr);
        for (const auto& e : w.events)
            told.push_back(e);
    }
    int count_of(event::kind what) const {
        return static_cast<int>(
            std::ranges::count_if(told, [&](const event& e) { return e.what == what; }));
    }
    /// Puts the ship near the mark, still, and runs until the clamp has it (at most 60 frames).
    void dock(std::int32_t x = 30 * 256) {
        w.bodies[0].at = {x, mark_y, 0};
        for (int f = 0; f < 60 && !w.clamped_to(); ++f)
            frame();
    }
    std::int64_t from_mark() const {
        const auto place = w.dock_place_of(ark);
        const auto& at = w.bodies[0].at;
        return wide::length({at.x - place->at.x, at.y - place->at.y, at.z - place->at.z});
    }
};

} // namespace

TEST(wide_port, a_port_with_no_clamp_only_tells_that_the_ship_docked) {
    auto port = clamp_port();
    port.clamp = false;
    sortie s(port);
    s.w.bodies[0].at = {30 * 256, mark_y, 0};
    for (int f = 0; f < 60; ++f)
        s.frame();
    EXPECT_EQ(s.count_of(event::kind::docked), 1);
    EXPECT_FALSE(s.w.clamped_to());
    EXPECT_EQ(s.w.bodies[0].at.x, 30 * 256);
    EXPECT_FALSE(s.w.release_clamp());
}

TEST(wide_port, the_clamp_draws_the_ship_to_the_mark_and_holds_it) {
    sortie s;
    s.dock();
    ASSERT_TRUE(s.w.clamped_to());
    EXPECT_EQ(s.w.clamped_to()->body, s.ark);
    EXPECT_EQ(s.w.clamped_to()->port, 0);
    EXPECT_EQ(s.count_of(event::kind::docked), 1);
    auto last = s.from_mark();
    EXPECT_GT(last, 29 * 256) << "it is drawn in, not set there";
    for (int f = 0; f < 15; ++f) {
        s.frame();
        EXPECT_LE(s.from_mark(), last) << "frame " << f;
        last = s.from_mark();
    }
    EXPECT_EQ(last, 0);
    for (int f = 0; f < 30; ++f)
        s.frame();
    EXPECT_EQ(s.from_mark(), 0);
    EXPECT_TRUE(s.w.is_docked(s.ark));
    EXPECT_EQ(s.count_of(event::kind::docked), 1);
}

TEST(wide_port, a_held_ship_has_no_speed_and_its_controls_do_nothing) {
    sortie s;
    s.dock(0);
    ASSERT_TRUE(s.w.clamped_to());
    const auto facing = s.w.bodies[0].facing;
    for (int f = 0; f < 60; ++f) {
        s.w.player_thrusters = {1, 1, 1, 1};
        s.w.bodies[0].speed = 100; // (as a cockpit that sets the speed would)
        s.w.bodies[0].drift = {4000, -4000, 4000};
        s.w.bodies[0].spin = {1 << 22, 1 << 22, 1 << 22};
        s.w.bodies[0].want_yaw = 500;
        s.w.set_turning(0, {300, 300, 300});
        s.frame(180);
        ASSERT_EQ(s.from_mark(), 0) << "frame " << f;
        ASSERT_EQ(s.w.bodies[0].facing, facing) << "frame " << f;
    }
    const auto& ship = s.w.bodies[0];
    EXPECT_EQ(ship.speed, 0);
    EXPECT_EQ(ship.drift.x, 0);
    EXPECT_EQ(ship.spin.y, 0);
    EXPECT_EQ(s.w.thruster_use(), 0);
}

TEST(wide_port, gravity_and_hits_do_not_move_a_held_ship_and_damage_still_lands) {
    auto n = numbers();
    n.gravity_constant = 1000;
    n.gravity_feel = 7;
    sortie s(clamp_port(), 0, n);
    s.w.bodies[static_cast<std::size_t>(s.ark)].mass =
        3500; // (some 10 fine units a frame a frame at the mark)
    s.dock(0);
    ASSERT_TRUE(s.w.clamped_to());
    for (int f = 0; f < 20; ++f)
        s.frame(); // (the settling: gravity had it off the mark when it was taken)
    int hits = 0;
    for (int f = 0; f < 30; ++f) {
        s.w.events.clear();
        s.w.damage_unit = 1;
        s.w.hit_player(5, 0);
        hits += static_cast<int>(std::ranges::count_if(
            s.w.events, [](const event& e) { return e.what == event::kind::player_hit; }));
        s.frame();
        ASSERT_EQ(s.from_mark(), 0) << "frame " << f;
    }
    EXPECT_EQ(hits, 30);
}

TEST(wide_port, the_held_ship_goes_round_with_a_body_that_turns) {
    const wide::angle turn = 1u << 22; // (a turn in 1,024 frames)
    sortie s(clamp_port(), turn);
    s.w.assist_player = false;
    for (int f = 0; f < 80 && !s.w.clamped_to(); ++f) {
        const auto place = s.w.dock_place_of(s.ark);
        s.w.bodies[0].at = {static_cast<std::int32_t>(place->at.x),
                            static_cast<std::int32_t>(place->at.y),
                            static_cast<std::int32_t>(place->at.z)};
        s.w.bodies[0].set_facing(place->facing);
        s.w.bodies[0].speed = 0;
        s.w.bodies[0].drift = s.w.mark_velocity(s.ark);
        s.frame();
    }
    ASSERT_TRUE(s.w.clamped_to()) << "the speed is measured against the mark";
    const auto first = s.w.dock_place_of(s.ark)->at;
    for (int f = 0; f < 200; ++f) {
        s.frame();
        if (f > 20) {
            ASSERT_EQ(s.from_mark(), 0) << "frame " << f;
        }
    }
    EXPECT_EQ(s.w.bodies[0].facing, s.w.dock_place_of(s.ark)->facing);
    EXPECT_NE(s.w.dock_place_of(s.ark)->at, first) << "the mark has gone round";
}

TEST(wide_port, a_still_ship_on_a_moving_mark_is_not_slow_enough) {
    const wide::angle turn = 1u << 22;
    auto port = clamp_port();
    port.at = {0, -3000, 0}; // (the mark goes some 18 units a frame)
    for (const bool keeping_up : {false, true}) {
        sortie s(port, turn);
        s.w.assist_player = false;
        for (int f = 0; f < 30 && !s.w.clamped_to(); ++f) {
            const auto place = s.w.dock_place_of(s.ark);
            s.w.bodies[0].at = {static_cast<std::int32_t>(place->at.x),
                                static_cast<std::int32_t>(place->at.y),
                                static_cast<std::int32_t>(place->at.z)};
            s.w.bodies[0].set_facing(place->facing);
            s.w.bodies[0].speed = 0;
            s.w.bodies[0].drift = keeping_up ? s.w.mark_velocity(s.ark) : wide::vec{};
            s.frame();
        }
        EXPECT_EQ(s.w.clamped_to().has_value(), keeping_up);
    }
}

TEST(wide_port, a_released_ship_is_pushed_out_and_is_not_taken_again_until_it_has_left) {
    sortie s;
    s.dock(0);
    ASSERT_TRUE(s.w.clamped_to());
    for (int f = 0; f < 20; ++f)
        s.frame();
    s.told.clear();
    ASSERT_TRUE(s.w.release_clamp());
    EXPECT_FALSE(s.w.release_clamp());
    EXPECT_FALSE(s.w.clamped_to());
    EXPECT_FALSE(s.w.is_docked(s.ark));
    EXPECT_TRUE(s.w.being_released());
    // Out of the port: from the body's middle through the mark, here toward -y.
    const int per_speed = s.r.env.move_ticks * 8; // (fine units a frame for a speed unit)
    for (int f = 0; f < 30; ++f) {
        s.frame(180); // (the engines are not heard yet)
        ASSERT_EQ(s.w.bodies[0].at.y, mark_y - (f + 1) * 13 * per_speed) << "frame " << f;
    }
    EXPECT_FALSE(s.w.being_released());
    EXPECT_EQ(s.count_of(event::kind::undocked), 1);
    // About 2 m, well within twice the tolerance: the engines stop it, and it is not taken.
    for (int f = 0; f < 120; ++f)
        s.frame();
    EXPECT_EQ(s.w.bodies[0].speed, 0);
    EXPECT_EQ(s.w.bodies[0].drift.y, 0);
    EXPECT_LT(s.from_mark(), 144 * 256);
    s.w.bodies[0].at = {0, mark_y, 0};
    for (int f = 0; f < 60; ++f)
        s.frame();
    EXPECT_FALSE(s.w.clamped_to());
    EXPECT_EQ(s.count_of(event::kind::docked), 0);
    // Farther than twice the tolerance, and back: taken again. Leaving tells nothing more.
    s.w.bodies[0].at = {0, mark_y - 200 * 256, 0};
    s.frame();
    EXPECT_EQ(s.count_of(event::kind::undocked), 1);
    s.dock(0);
    EXPECT_TRUE(s.w.clamped_to());
    EXPECT_EQ(s.count_of(event::kind::docked), 1);
}

TEST(wide_port, the_push_goes_the_way_the_port_gives) {
    auto port = clamp_port();
    port.out = {5, 0, 0};
    sortie s(port);
    s.dock(0);
    ASSERT_TRUE(s.w.release_clamp());
    s.frame();
    EXPECT_EQ(s.w.bodies[0].at.x, 13 * s.r.env.move_ticks * 8);
    EXPECT_EQ(s.w.bodies[0].at.y, mark_y);
}

TEST(wide_port, a_ship_set_down_elsewhere_is_no_longer_held) {
    sortie s;
    s.dock(0);
    ASSERT_TRUE(s.w.clamped_to());
    s.w.to_origin(0);
    EXPECT_FALSE(s.w.clamped_to());
    s.frame();
    EXPECT_EQ(s.w.bodies[0].at.y, 0);
}

TEST(wide_port, the_same_fight_holds_and_lets_go_the_same_way) {
    sortie a, b;
    for (auto* s : {&a, &b}) {
        s->dock();
        for (int f = 0; f < 7; ++f)
            s->frame();
    }
    EXPECT_EQ(a.w.hash(), b.w.hash());
    ASSERT_TRUE(a.w.release_clamp());
    EXPECT_NE(a.w.hash(), b.w.hash());
    ASSERT_TRUE(b.w.release_clamp());
    for (int f = 0; f < 40; ++f)
        a.frame(), b.frame();
    EXPECT_EQ(a.w.hash(), b.w.hash());
}

TEST(wide_port, a_ship_put_at_a_port_is_held_there_and_nothing_is_told) {
    sortie s;
    ASSERT_FALSE(s.w.dock_at(s.ark, 1));
    ASSERT_TRUE(s.w.dock_at(s.ark, 0));
    ASSERT_TRUE(s.w.clamped_to());
    EXPECT_EQ(s.from_mark(), 0);
    for (int f = 0; f < 60; ++f)
        s.frame(180);
    EXPECT_EQ(s.from_mark(), 0);
    EXPECT_TRUE(s.told.empty());
    ASSERT_TRUE(s.w.release_clamp());
    s.frame();
    EXPECT_EQ(s.count_of(event::kind::undocked), 1);
}

TEST(wide_port, a_port_with_no_clamp_takes_no_ship_put_at_it) {
    auto port = clamp_port();
    port.clamp = false;
    sortie s(port);
    EXPECT_FALSE(s.w.dock_at(s.ark, 0));
}

TEST(wide_port, the_reading_begins_at_the_guide_and_gives_the_way_to_the_mark) {
    auto port = clamp_port();
    port.guide = 1000;
    sortie s(port);
    s.w.bodies[0].at = {0, mark_y - 1001 * 256, 0};
    EXPECT_FALSE(s.w.read_port());
    // (The mark 500 ahead, 100 to the left and 40 below.)
    s.w.bodies[0].at = {100 * 256, mark_y - 500 * 256, 40 * 256};
    const auto r = s.w.read_port();
    ASSERT_TRUE(r);
    EXPECT_EQ(r->off[0], -100 * 256);
    EXPECT_EQ(r->off[1], 500 * 256);
    EXPECT_EQ(r->off[2], -40 * 256);
    EXPECT_EQ(r->distance, wide::length({100 * 256, 500 * 256, 40 * 256}));
    EXPECT_FALSE(r->in_position);
    EXPECT_TRUE(r->lined_up);
    EXPECT_TRUE(r->slow_enough);
    EXPECT_EQ(r->speed, 0);
    // (Going ahead at more than the port allows: it closes.)
    s.w.bodies[0].speed = 40;
    const auto moving = s.w.read_port();
    ASSERT_TRUE(moving);
    EXPECT_FALSE(moving->slow_enough);
    EXPECT_GT(moving->closing, 0);
    EXPECT_LT(moving->closing, moving->speed);
    s.w.bodies[0].speed = -40;
    EXPECT_LT(s.w.read_port()->closing, 0);
}

TEST(wide_port, the_lamps_judge_as_the_port_does) {
    sortie s;
    s.w.bodies[0].at = {73 * 256, mark_y, 0};
    ASSERT_TRUE(s.w.read_port());
    EXPECT_FALSE(s.w.read_port()->in_position);
    s.w.bodies[0].at = {72 * 256, mark_y, 0};
    EXPECT_TRUE(s.w.read_port()->in_position);
    const auto facing = s.w.bodies[0].facing;
    s.w.bodies[0].set_facing(wide::from_angles(wide::angle{2800} << 16, 0, 0));
    EXPECT_FALSE(s.w.read_port()->lined_up);
    s.w.bodies[0].set_facing(wide::from_angles(wide::angle{2600} << 16, 0, 0));
    EXPECT_TRUE(s.w.read_port()->lined_up);
    s.w.bodies[0].set_facing(facing);
}

TEST(wide_port, there_is_no_reading_while_held_or_until_a_released_ship_has_cleared) {
    sortie s;
    ASSERT_FALSE(s.w.read_port()) << "beyond the approach, where the readout begins by default";
    s.dock();
    ASSERT_TRUE(s.w.clamped_to());
    EXPECT_FALSE(s.w.read_port());
    ASSERT_TRUE(s.w.release_clamp());
    for (int f = 0; f < 10; ++f) {
        s.frame();
        EXPECT_FALSE(s.w.read_port()) << "frame " << f;
    }
    // (Beyond twice the tolerance and still within the approach, it may dock again.)
    s.w.bodies[0].at = {0, mark_y - 150 * 256, 0};
    for (int f = 0; f < 40; ++f)
        s.frame();
    s.w.bodies[0].at = {0, mark_y - 110 * 256, 0};
    EXPECT_FALSE(s.w.being_released());
    EXPECT_TRUE(s.w.read_port());
}

TEST(wide_port, the_readouts_rows_are_in_metres_and_degrees) {
    wide::wide_world::port_reading r;
    r.off = {-100 * 24 * 256, 41 * 24 * 256, 24 * 256 * 2 / 5};
    r.distance = 423 * 24 * 256 / 10;
    r.cosine = wide::cos30(wide::angle{2184} << 16); // (12 degrees)
    r.closing = 32 * 10;                             // (10 speed units)
    const auto rows = screens::port_readout_rows({}, r, 15);
    EXPECT_EQ(rows[0], "DIST 42.3 m");
    EXPECT_EQ(rows[1], "RIGHT -100.0   UP 0.4   AHEAD 41.0");
    EXPECT_EQ(rows[2], "OFF 12 deg   CLOSING 0.8 m/s");
    supply::port_readout_words words;
    words.distance = "ENTFERNUNG";
    EXPECT_EQ(screens::port_readout_rows(words, r, 15)[0], "ENTFERNUNG 42.3 m");
}
