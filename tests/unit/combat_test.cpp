#include "games/common/campaign/ship_mirror.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/combat/species_makers.h"
#include "games/common/combat/world.h"
#include "games/originals/combat/acari.h"
#include "games/originals/combat/athdal.h"
#include "games/originals/combat/automata.h"
#include "games/originals/combat/balath.h"
#include "games/originals/combat/brood.h"
#include "games/originals/combat/dacian.h"
#include "games/originals/combat/didin.h"
#include "games/originals/combat/dignee.h"
#include "games/originals/combat/fel.h"
#include "games/originals/combat/halicot.h"
#include "games/originals/combat/jot.h"
#include "games/originals/combat/lutin.h"
#include "games/originals/combat/monad.h"
#include "games/originals/combat/original_species.h"
#include "games/originals/combat/second_species.h"
#include "games/originals/combat/stentor.h"
#include "games/originals/combat/venge.h"
#include "games/originals/combat/vort.h"

#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;

namespace {
// Synthetic tables with the original's layouts (not its values).
std::vector<std::uint8_t> sine_table() {
    std::vector<std::uint8_t> bytes;
    for (std::size_t i = 0; i < flight::flight_math::table_entries; ++i) {
        const auto v = static_cast<std::int16_t>(std::lround(
            32767.0 * std::sin(2.0 * std::numbers::pi * static_cast<double>(i) / 256.0)));
        bytes.push_back(static_cast<std::uint8_t>(v & 0xFF));
        bytes.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    }
    return bytes;
}

std::vector<std::uint8_t> trig_tables() {
    std::vector<std::uint8_t> t(0x3C00, 0);
    auto put = [&](std::size_t at, int v) {
        t[at] = static_cast<std::uint8_t>(v);
        t[at + 1] = static_cast<std::uint8_t>(v >> 8);
    };
    const double pi = std::numbers::pi;
    for (int i = 0; i < 2048; ++i)
        put(static_cast<std::size_t>(i) * 2,
            static_cast<int>(std::lround(32767 * std::sin((i + 0.5) / 2048 * pi / 2))));
    return t;
}

// A collision table where every model is one 100-unit box around its centre, for the player's file
// and for the enemy species 2.
constexpr std::uint16_t box_base = 0x100, box_pointers = box_base + 0x888; ///< (any place will do)

std::vector<std::uint8_t> box_table() {
    std::vector<std::uint8_t> d(0x8B2, 0);
    auto put = [&](std::uint16_t addr, int v) {
        const std::size_t at = addr - box_base;
        d[at] = static_cast<std::uint8_t>(v);
        d[at + 1] = static_cast<std::uint8_t>(v >> 8);
    };
    const std::uint16_t box = box_base, pointers = box_base + 0x98, species_pointers = box_base + 0x144;
    const int values[6] = {-50, -50, -50, 100, 100, 100};
    for (int i = 0; i < 6; ++i)
        put(static_cast<std::uint16_t>(box + 2 * i), values[i]);
    put(box + 12, -0x8000);
    for (int m = 0; m < 128; m += 1) {
        if (pointers + 2 * m < box_base + 0x8B2)
            put(static_cast<std::uint16_t>(pointers + 2 * m), box);
    }
    for (int m = 0; m < 16; ++m)
        put(static_cast<std::uint16_t>(species_pointers + 2 * m), box);
    put(box_pointers, pointers);
    put(box_pointers + 4 + 2 * 2, species_pointers);
    return d;
}

// Four ship kinds: the number of guns per kind is the only table that matters here.
std::vector<std::uint8_t> brood_stats() {
    std::vector<std::uint8_t> d(0xC0, 0);
    auto put = [&](std::uint16_t addr, int v) {
        const std::size_t at = addr;
        d[at] = static_cast<std::uint8_t>(v);
        d[at + 1] = static_cast<std::uint8_t>(v >> 8);
    };
    const int guns[4] = {1, 2, 4, 6}, hull[4] = {100, 200, 400, 800}, speed[4] = {50, 40, 30, 20},
              turn[4] = {4096, 3072, 2048, 1024};
    for (int k = 0; k < 4; ++k) {
        put(static_cast<std::uint16_t>(0xB0 + 2 * k), guns[k]);
        put(static_cast<std::uint16_t>(0x22 + 2 * k), hull[k]);
        put(static_cast<std::uint16_t>(0x12 + 2 * k), speed[k]);
        put(static_cast<std::uint16_t>(0x1A + 2 * k), turn[k]);
        put(static_cast<std::uint16_t>(0x2A + 2 * k), k);
        put(static_cast<std::uint16_t>(0x3A + 2 * k), 12);
        put(static_cast<std::uint16_t>(0x42 + 2 * k), 40);
    }
    return d;
}

// The three launchable weapons: damage words, then parts, guidance and speed bytes.
std::vector<std::uint8_t> weapon_table() {
    return {0x90,          0x01, 100, 0, 0, 0, /*parts*/ 0, 0, 2, 0, /*guidance*/ 0, 1, 0, 0,
            /*speed*/ 100, 100,  200, 0};
}

struct fixture {
    weapon_stats weapons{weapon_table()};
    flight::flight_math math{sine_table()};
    space3d::trig trig{trig_tables(), std::array<std::uint16_t, 16>{}};
    hit_boxes boxes{box_table(), box_base, box_pointers};
    core::msc_lcg rng{1};
    brood fighters{brood_stats()};
    environment env{&math, &trig, &boxes, &rng, 2, 4, 4, &weapons, false, {}, {}, {}};
    world w{env};
    fixture() { spawn_player(w); }
    /// A fight whose table of objects has `objects` places.
    explicit fixture(int objects) {
        env.shape.objects = objects;
        w = world{env};
        spawn_player(w);
    }
};
} // namespace

TEST(combat_math, headings_point_the_way_the_axes_say) {
    using M = flight::flight_math;
    EXPECT_EQ(M::heading_to(0, 100), 0);
    EXPECT_EQ(M::heading_to(100, 0), 0x4000);
    EXPECT_EQ(M::heading_to(0, -100), -0x8000);
    EXPECT_EQ(M::heading_to(-100, 0), -0x4000);
    EXPECT_NEAR(M::heading_to(100, 100), 0x2000, 0x100);
    EXPECT_NEAR(M::heading_to(-100, 100), -0x2000, 0x100);
}

TEST(combat_math, the_distance_estimate_is_close_and_clamping_limits_a_turn) {
    using M = flight::flight_math;
    EXPECT_NEAR(M::distance(3000, 4000), 5000, 150);
    EXPECT_NEAR(M::distance(-1000, 0), 1000, 20);
    EXPECT_EQ(M::clamp(5000, 3000), 3000);
    EXPECT_EQ(M::clamp(-5000, 3000), -3000);
    EXPECT_EQ(M::clamp(200, 3000), 200);
}

TEST(combat, steering_turns_at_most_the_turn_rate_spread_over_the_frame) {
    object o;
    o.turn_rate = 1000;
    o.want_yaw = 4000;
    o.want_pitch = -300;
    steer(o, 4);
    EXPECT_EQ(o.heading, 250); // 1000 / 4
    EXPECT_EQ(o.want_yaw, 3750);
    EXPECT_EQ(static_cast<std::int16_t>(o.pitch), -75);
    EXPECT_EQ(o.want_pitch, -225);
}

TEST(combat, objects_whose_paths_cross_are_found_and_distant_ones_are_not) {
    object a, b;
    a.radius = 10, b.radius = 10;
    a.x = a.previous_x = 0;
    b.x = b.previous_x = 15;
    EXPECT_TRUE(paths_cross(a, b));
    b.x = b.previous_x = 100;
    EXPECT_FALSE(paths_cross(a, b));
    b.previous_x = 0; // it came from where `a` is
    EXPECT_TRUE(paths_cross(a, b));
}

TEST(combat, a_point_inside_a_models_box_touches_it) {
    fixture f;
    object shot, ship;
    shot.radius = 4;
    ship.model = 0x100;
    const auto boxes = f.boxes.boxes_for(ship.model, 2);
    ASSERT_EQ(boxes.size(), 1u);
    EXPECT_TRUE(touches(f.math, f.trig, shot, ship, boxes));
    shot.x = 500;
    EXPECT_FALSE(touches(f.math, f.trig, shot, ship, boxes));
}

TEST(combat, a_strong_enough_shot_destroys_a_ship_and_clears_the_fight) {
    fixture f;
    const int n = f.fighters.spawn(f.w, 0, 0, 1000, 0);
    ASSERT_GE(n, 2);
    auto& ship = f.w.objects[static_cast<std::size_t>(n)];
    EXPECT_EQ(ship.hull, 100);
    ship.heading = 0;
    const int s = f.w.allocate();
    auto& shot = f.w.objects[static_cast<std::size_t>(s)];
    shot.set_state(0x101);
    shot.model = 3;
    shot.x = shot.previous_x = 0, shot.y = shot.previous_y = 1000, shot.z = shot.previous_z = 0;
    shot.radius = 4;
    shot.damage_dealt = 400;
    shot.timer = 5;
    f.w.shot_step(s);
    EXPECT_EQ(ship.state(), 0) << "the ship is gone";
    EXPECT_EQ(f.w.score, 202) << "the ship's 100 hull doubled, and the 1 of the part riding on it";
    bool exploded = false, cleared = false;
    for (const auto& e : f.w.events) {
        exploded = exploded || e.what == event::kind::ship_destroyed;
        cleared = cleared || e.what == event::kind::cleared;
    }
    EXPECT_TRUE(exploded);
    EXPECT_TRUE(cleared);
    bool explosion = false;
    for (const auto& o : f.w.objects)
        explosion = explosion || o.state() == 0x8000;
    EXPECT_TRUE(explosion);
}

TEST(combat, a_cannon_bolt_wears_a_small_ship_down_but_big_armour_shrugs_it_off) {
    fixture f;
    auto fire_at = [&](int kind) {
        const int n = f.fighters.spawn(f.w, kind, 0, 1000, 0);
        const int s = f.w.allocate();
        auto& shot = f.w.objects[static_cast<std::size_t>(s)];
        shot.set_state(0x101);
        shot.model = 3;
        shot.y = shot.previous_y = 1000;
        shot.radius = 4;
        shot.damage_dealt = 20;
        shot.timer = 5;
        f.w.shot_step(s);
        return n;
    };
    const int small = fire_at(1); // hull 200
    EXPECT_NE(f.w.objects[static_cast<std::size_t>(small)].state(), 0);
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(small)].damage_taken, 20);
    f.w.remove(small);
    const int big = fire_at(2); // hull 400: no damage from a bolt this weak
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(big)].damage_taken, 0);
}

TEST(combat, a_ship_lined_up_on_the_player_stops_and_fires_all_its_guns) {
    fixture f;
    const int n =
        f.fighters.spawn(f.w, 2, 0, -1000, 0); // four guns, 1000 behind the player, facing it
    auto& ship = f.w.objects[static_cast<std::size_t>(n)];
    ship.heading = 0;
    const int before = f.w.count;
    f.fighters.think(f.w, n, {});
    EXPECT_EQ(ship.speed, 0);
    EXPECT_EQ(ship.cooldown, 39); // 40 frames to the next volley, one already gone
    EXPECT_EQ(f.w.count, before + 4);
    int shots = 0;
    for (int i = before; i < f.w.count; ++i)
        if (f.w.objects[static_cast<std::size_t>(i)].category == 2 &&
            f.w.objects[static_cast<std::size_t>(i)].owner == 2)
            ++shots;
    EXPECT_EQ(shots, 4);
}

TEST(combat, a_ship_that_is_not_lined_up_closes_in_at_full_speed) {
    fixture f;
    const int n = f.fighters.spawn(f.w, 1, 0, -1000, 0);
    auto& ship = f.w.objects[static_cast<std::size_t>(n)];
    ship.heading = 0x4000; // looking sideways
    f.fighters.think(f.w, n, {});
    EXPECT_EQ(ship.speed, ship.top_speed);
    EXPECT_EQ(ship.want_yaw, static_cast<std::int16_t>(-0x4000))
        << "asks to turn back toward the player";
}

TEST(combat, the_cannon_fires_a_bolt_from_the_players_side) {
    fixture f;
    f.w.fire_cannon(0, 0, 800);
    ASSERT_EQ(f.w.count, 3);
    const auto& bolt = f.w.objects[2];
    EXPECT_EQ(bolt.state(), 0x101);
    EXPECT_EQ(bolt.model, 3);
    EXPECT_EQ(bolt.speed, 400);
    EXPECT_EQ(bolt.damage_dealt, 20);
    EXPECT_NE(bolt.x, 0) << "30 units to one side of the ship";
}

TEST(combat, an_explosion_runs_through_its_frames) {
    fixture f;
    f.w.explode(0);
    int e = -1;
    for (int i = 0; i < f.w.count; ++i)
        if (f.w.objects[static_cast<std::size_t>(i)].state() == 0x8000)
            e = i;
    ASSERT_GE(e, 0);
    EXPECT_EQ(f.w.next_explosion_model(e), 6);
    EXPECT_EQ(f.w.next_explosion_model(e), 7);
    for (int i = 0; i < 10; ++i)
        f.w.next_explosion_model(e);
    EXPECT_EQ(f.w.next_explosion_model(e), 12) << "it holds the last frame";
}

TEST(combat, removing_a_ship_takes_its_part_with_it_and_shrinks_the_table) {
    fixture f;
    const int n = f.fighters.spawn(f.w, 0, 0, 1000, 0);
    EXPECT_EQ(f.w.count, 4); // player, cockpit, ship, part
    f.w.remove(n);
    EXPECT_EQ(f.w.count, 2);
}

TEST(combat, the_weapon_table_is_read_per_type) {
    const weapon_stats ws(weapon_table());
    EXPECT_EQ(ws.damage[0], 400);
    EXPECT_EQ(ws.damage[1], 100);
    EXPECT_EQ(ws.damage[2], 0);
    EXPECT_EQ(ws.guidance[1], 1);
    EXPECT_EQ(ws.speed[2], 200);
}

TEST(combat, a_missile_leaves_from_under_the_ship_and_a_fighter_does_no_damage_by_itself) {
    fixture f;
    const int homing = f.w.launch_missile(1, 5);
    ASSERT_GT(homing, 1);
    const auto& m = f.w.objects[static_cast<std::size_t>(homing)];
    EXPECT_EQ(m.state(), 0x102);
    EXPECT_EQ(m.model, 2);
    EXPECT_EQ(m.damage_dealt, 100);
    EXPECT_EQ(m.speed, 100);
    EXPECT_EQ(m.kind, 1);
    EXPECT_EQ(m.target, 5);
    EXPECT_EQ(m.z, -0x32) << "a homing missile hangs 50 units under a level ship";
    EXPECT_EQ(f.w.launched.size(), 1u);
    EXPECT_TRUE(f.w.unguided.empty());

    const int fighter = f.w.launch_missile(2, -1);
    ASSERT_GT(fighter, homing);
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(fighter)].state(), 0x103);
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(fighter)].model, 0);
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(fighter)].speed, 200);
}

TEST(combat, the_escape_pod_flies_for_twice_the_frame_ticks_and_then_says_so) {
    fixture f;
    const int pod = f.w.launch_pod();
    ASSERT_GT(pod, 1);
    const auto& o = f.w.objects[static_cast<std::size_t>(pod)];
    EXPECT_EQ(o.state(), 0x104);
    EXPECT_EQ(o.speed, 200);
    EXPECT_EQ(o.hull, 1);
    const int frames = f.w.env().frame_ticks * 2;
    f.w.events.clear();
    for (int i = 0; i < frames - 1; ++i)
        f.w.think_all();
    EXPECT_TRUE(std::none_of(f.w.events.begin(), f.w.events.end(),
                             [](const event& e) { return e.what == event::kind::pod_ready; }));
    f.w.think_all();
    EXPECT_TRUE(std::any_of(f.w.events.begin(), f.w.events.end(), [pod](const event& e) {
        return e.what == event::kind::pod_ready && e.value == pod;
    }));
}

TEST(combat, the_probe_flies_for_three_times_the_frame_ticks_then_is_gone_and_says_so) {
    fixture f;
    const int probe = f.w.launch_probe();
    ASSERT_GT(probe, 1);
    const auto& o = f.w.objects[static_cast<std::size_t>(probe)];
    EXPECT_EQ(o.model, 13);
    EXPECT_EQ(o.state(), 0x104);
    EXPECT_EQ(o.speed, 150);
    EXPECT_EQ(f.w.viewpoint, 0) << "it is not flown";
    const int frames = f.w.env().frame_ticks * 3;
    f.w.events.clear();
    for (int i = 0; i < frames - 1; ++i)
        f.w.think_all();
    EXPECT_TRUE(std::none_of(f.w.events.begin(), f.w.events.end(),
                             [](const event& e) { return e.what == event::kind::probe_ready; }));
    f.w.think_all();
    EXPECT_TRUE(std::any_of(f.w.events.begin(), f.w.events.end(), [probe](const event& e) {
        return e.what == event::kind::probe_ready && e.value == probe;
    }));
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(probe)].state(), 0) << "and it is gone";
}

TEST(combat, the_turret_is_a_part_of_the_ship_that_keeps_its_own_angles_while_it_is_looked_from) {
    fixture f;
    auto& ship = f.w.objects[0];
    auto& turret = f.w.objects[1];
    ship.heading = 0x1000;
    f.w.move_all();
    EXPECT_EQ(turret.heading, 0x1000) << "the part goes with the ship";
    f.w.viewpoint = 1;
    turret.heading = 0x5555;
    ship.heading = 0x2000;
    f.w.move_all();
    EXPECT_EQ(turret.heading, 0x5555) << "the part that is looked from stays where it was turned";
    EXPECT_EQ(turret.x, ship.x) << "it is at the ship's place all the same";
    f.w.viewpoint = 0;
    f.w.move_all();
    EXPECT_EQ(turret.heading, 0x2000) << "and falls in with the ship again";
}

TEST(combat, only_four_unguided_weapons_can_be_in_flight_and_removal_frees_a_place) {
    fixture f;
    int first = -1;
    for (int i = 0; i < 4; ++i) {
        const int n = f.w.launch_missile(0, -1);
        ASSERT_GT(n, 1);
        if (first < 0)
            first = n;
    }
    EXPECT_EQ(f.w.launch_missile(0, -1), -1);
    EXPECT_GE(f.w.launch_missile(1, 3), 0) << "a homing missile is not held to the cap";
    f.w.remove(first);
    EXPECT_EQ(f.w.unguided.size(), 3u);
    EXPECT_GT(f.w.launch_missile(0, -1), 1);
}

TEST(combat, a_shot_is_heard_only_when_aimed_at_what_the_player_looks_from) {
    auto heard = [](int viewpoint, int target) {
        fixture f;
        f.w.viewpoint = viewpoint;
        f.w.shot_heard(target);
        return !f.w.events.empty();
    };
    EXPECT_TRUE(heard(0, 0));
    EXPECT_TRUE(heard(1, 0)) << "the turret is part of the ship";
    EXPECT_TRUE(heard(3, 3));
    EXPECT_FALSE(heard(3, 0));
    EXPECT_FALSE(heard(0, 3));
}

TEST(combat, the_view_goes_back_to_the_ship_when_the_missile_flown_is_gone_or_hits) {
    auto count = [](const world& w, event::kind k) {
        return std::count_if(w.events.begin(), w.events.end(),
                             [k](const event& e) { return e.what == k; });
    };
    {
        fixture f;
        const int a = f.w.launch_missile(0, -1), b = f.w.launch_missile(0, -1);
        f.w.viewpoint = a;
        f.w.remove(b);
        EXPECT_EQ(f.w.viewpoint, a) << "another missile going does not matter";
        EXPECT_EQ(count(f.w, event::kind::view_lost), 0);
        f.w.remove(a);
        EXPECT_EQ(f.w.viewpoint, 0);
        EXPECT_EQ(count(f.w, event::kind::view_lost), 1);
    }
    {
        // Removing the ship itself, which is what the view is when nothing is flown, says nothing.
        fixture f;
        f.fighters.spawn(f.w, 0, 0, 1000, 0);
        f.w.remove(0);
        EXPECT_EQ(count(f.w, event::kind::view_lost), 0);
    }
    {
        // A missile flown straight into a ship ahead of it hits (it leaves 100 units under ours).
        fixture f;
        f.fighters.spawn(f.w, 0, 0, 1000, -100);
        const int m = f.w.launch_missile(0, -1);
        f.w.viewpoint = m;
        for (int i = 0; i < 400 && f.w.viewpoint != 0; ++i) {
            f.w.move_all();
            f.w.think_all();
        }
        EXPECT_EQ(f.w.viewpoint, 0);
        EXPECT_EQ(count(f.w, event::kind::missile_struck), 1);
        EXPECT_EQ(f.w.last_struck, m);
    }
}

TEST(combat, a_fighters_blasters_make_a_bolt_a_barrel_from_alternate_sides_of_the_craft) {
    fixture f;
    f.w.fire_blasters(0, 2, 800);
    std::vector<int> bolts;
    for (int i = 0; i < f.w.count; ++i)
        if (f.w.objects[static_cast<std::size_t>(i)].state() == 0x101)
            bolts.push_back(i);
    ASSERT_EQ(bolts.size(), 2u);
    const auto& left = f.w.objects[static_cast<std::size_t>(bolts[0])];
    const auto& right = f.w.objects[static_cast<std::size_t>(bolts[1])];
    EXPECT_EQ(left.damage_dealt, 10) << "a blaster does half what the cannon does";
    EXPECT_EQ(left.speed, 400);
    EXPECT_EQ(left.timer, 4) << "it lives for one frame";
    EXPECT_EQ(left.x, 30);
    EXPECT_EQ(right.x, -30);
    // The cannon's bolt does twice the damage and lives a frame longer.
    f.w.fire_cannon(0, 0, 800);
    const auto& cannon = f.w.objects[static_cast<std::size_t>(f.w.count - 1)];
    EXPECT_EQ(cannon.damage_dealt, 20);
    EXPECT_EQ(cannon.timer, 5);
}

TEST(combat, the_sights_of_a_craft_see_the_shots_in_the_sky_but_the_ships_do_not) {
    fixture f;
    const int ship = f.fighters.spawn(f.w, 0, 0, 1000, 0);
    const int craft = f.w.launch_missile(0, -1);
    ASSERT_GT(craft, 1);
    // An enemy shot dead ahead of both, nearer than the ship.
    const int shot = f.w.allocate();
    auto& s = f.w.objects[static_cast<std::size_t>(shot)];
    s.set_state(0x202); // a shot (category 2) of the enemy (owner 2)
    s.x = 0, s.y = 300, s.z = -50;
    s.radius = 10;
    EXPECT_EQ(f.w.in_sight(0).index, ship) << "the ship's sights pass the shot by";
    EXPECT_EQ(f.w.in_sight(craft).index, shot) << "a craft's sights are on it";
}

TEST(combat, an_eye_off_the_ships_centre_turns_with_the_ship_and_the_gun_and_sights_go_from_it) {
    fixture f;
    // Zero is the ship's centre: the ship itself.
    EXPECT_EQ(f.w.eye_of(0).y, 0);
    f.w.eye_offset = {0, 468, 152};
    const auto level = f.w.eye_of(0);
    EXPECT_EQ(level.x, 0);
    EXPECT_NEAR(level.y, 468, 2);
    EXPECT_NEAR(level.z, 152, 2);
    EXPECT_EQ(f.w.objects[0].y, 0) << "the ship itself does not move";
    // A craft the player flies has no offset.
    const int craft = f.w.launch_missile(0, -1);
    ASSERT_GT(craft, 1);
    EXPECT_EQ(f.w.eye_of(craft).y, f.w.objects[static_cast<std::size_t>(craft)].y);
    // Turned a quarter to the right, 'ahead' is along +x.
    f.w.objects[0].heading = 0x4000;
    const auto turned = f.w.eye_of(0);
    EXPECT_NEAR(std::abs(turned.x), 468, 3);
    EXPECT_NEAR(turned.y, 0, 3);
    f.w.objects[0].heading = 0;
    // The bolt starts gun_ahead beyond the eye, in the sight line (the eye's x and z).
    const int n = f.w.fire_main_gun(150);
    ASSERT_GT(n, 1);
    const auto& bolt = f.w.objects[static_cast<std::size_t>(n)];
    EXPECT_NEAR(bolt.y, 468 + 100, 2);
    EXPECT_NEAR(bolt.z, 152, 2);
    EXPECT_EQ(bolt.x, 0);
    // A ship 1000 ahead of the centre: the sights measure from the eye.
    const int ship = f.fighters.spawn(f.w, 0, 0, 1000, 0);
    EXPECT_EQ(f.w.in_sight(0).index, ship);
    EXPECT_NEAR(f.w.in_sight(0).reach, std::hypot(1000 - 468, 152), 4);
}

TEST(combat, a_bolt_from_an_eye_far_ahead_with_a_long_reach_does_not_start_behind_the_ship) {
    fixture f;
    f.env.numbers.gun_ahead = 30000;
    f.w = world{f.env};
    spawn_player(f.w);
    f.w.eye_offset = {0, 8192, 0};
    const int n = f.w.fire_main_gun(150);
    ASSERT_GT(n, 1);
    EXPECT_GT(f.w.objects[static_cast<std::size_t>(n)].y, 0) << "the sum 38192 must not wrap";
}

TEST(combat, the_main_gun_alarms_the_enemy_for_a_few_frames) {
    fixture f;
    const int n = f.w.fire_main_gun(150);
    ASSERT_GT(n, 1);
    const auto& bolt = f.w.objects[static_cast<std::size_t>(n)];
    EXPECT_EQ(bolt.state(), 0x101);
    EXPECT_EQ(bolt.model, 4);
    EXPECT_EQ(bolt.speed, 300);
    EXPECT_EQ(bolt.damage_dealt, 150);
    EXPECT_EQ(bolt.y, 100) << "100 units ahead of a ship pointing along y";
    EXPECT_TRUE(f.w.fired_now);
    EXPECT_EQ(f.w.alarm_frames, 12);
    f.w.end_frame();
    EXPECT_FALSE(f.w.fired_now);
    EXPECT_EQ(f.w.alarm_frames, 11);
}

TEST(combat, the_carrier_comes_with_six_turrets_riding_on_it) {
    fixture f;
    const int c = f.fighters.spawn_carrier(f.w, 0, 6000, 0);
    ASSERT_EQ(c, 2);
    EXPECT_EQ(f.w.objects[2].state(), 0x206);
    EXPECT_EQ(f.w.objects[2].hull, 1000);
    for (int i = 3; i <= 8; ++i) {
        EXPECT_EQ(f.w.objects[static_cast<std::size_t>(i)].state(), 0x207) << i;
        EXPECT_EQ(f.w.objects[static_cast<std::size_t>(i)].top_speed, 0x46) << i;
    }
    EXPECT_EQ(f.w.objects[9].state(), 0);
}

TEST(combat, a_turret_reaches_what_is_in_front_of_it_and_near) {
    fixture f;
    object turret;
    turret.radius = 0x18;
    turret.heading = 0, turret.pitch = 0; // looking along +y
    object missile;
    missile.radius = 0x19;
    missile.y = 500;
    EXPECT_TRUE(in_line_of_fire(f.math, turret, missile, 0x46 << 4, 0));
    missile.y = -500; // behind it
    EXPECT_FALSE(in_line_of_fire(f.math, turret, missile, 0x46 << 4, 0));
    missile.y = 3000; // too far
    EXPECT_FALSE(in_line_of_fire(f.math, turret, missile, 0x46 << 4, 0));
}

TEST(combat, turrets_wear_down_a_missile_in_reach_until_it_is_destroyed) {
    fixture f;
    f.fighters.spawn_carrier(f.w, 0, 0, 0);
    const int m = f.w.launch_missile(1, 2);
    ASSERT_GT(m, 8);
    auto& missile = f.w.objects[static_cast<std::size_t>(m)];
    missile.x = 0, missile.y = 300, missile.z = 0;
    for (int i = 3; i <= 8; ++i) // every turret looks along +y
        f.w.objects[static_cast<std::size_t>(i)].heading = 0;
    for (int frame = 0; frame < 400 && !(missile.owner & 0x80); ++frame) {
        f.w.advance_beat();
        for (int i = 3; i <= 8; ++i)
            f.fighters.think_turret(f.w, i);
    }
    EXPECT_TRUE(missile.owner & 0x80) << "one hit destroys a missile of hull 1";
    EXPECT_GT(missile.timer, 0);
}

TEST(combat, the_carrier_fires_four_shots_when_the_player_is_close) {
    fixture f;
    const int c = f.fighters.spawn_carrier(f.w, 0, 1500, 0);
    f.fighters.think_carrier(f.w, c);
    int shots = 0;
    for (int i = 0; i < f.w.count; ++i)
        shots += f.w.objects[static_cast<std::size_t>(i)].model == 0x105;
    EXPECT_EQ(shots, 4);
    EXPECT_GT(f.w.objects[static_cast<std::size_t>(c)].cooldown, 0);
}

TEST(combat, the_second_species_levels_set_up_their_ships) {
    fixture f;
    const second_species species;
    species.spawn_encounter(f.w, 0);
    EXPECT_EQ(f.w.objects[2].state(), 0x306) << "level 0 starts with the mothership";
    int ships = 0, fighters = 0, turrets = 0;
    for (int i = 2; i < f.w.count; ++i) {
        ships += f.w.objects[static_cast<std::size_t>(i)].category == 4;
        fighters += f.w.objects[static_cast<std::size_t>(i)].category == 3;
        turrets += f.w.objects[static_cast<std::size_t>(i)].category == 7;
    }
    EXPECT_EQ(ships, 2);
    EXPECT_EQ(fighters, 3);
    EXPECT_EQ(turrets, 2 + 2 * 2);
    fixture g;
    species.spawn_encounter(g.w, 2);
    EXPECT_EQ(g.w.objects[2].category, 4);
    EXPECT_EQ(g.w.objects[2].hull, 200);
}

TEST(combat, a_fighter_on_the_player_fires_a_bolt_and_waits) {
    fixture f;
    const second_species species;
    const int n = species.spawn_fighter(f.w, 0, 300, 0);
    auto& fighter = f.w.objects[static_cast<std::size_t>(n)];
    fighter.heading = 0x8000; // pointing back at the player at the origin
    species.think(f.w, n, senses{});
    ASSERT_EQ(f.w.count, 4);
    EXPECT_EQ(f.w.objects[3].state(), 0x301);
    EXPECT_EQ(f.w.objects[3].model, 0x11);
    EXPECT_EQ(f.w.objects[3].damage_dealt, 10);
    EXPECT_GT(fighter.cooldown, 0);
}

TEST(combat, a_ship_hurt_past_its_hull_runs_and_the_fight_turns_to_a_retreat) {
    fixture f;
    const second_species species;
    f.w.level = 2;
    const int n = species.spawn_ship(f.w, 0, 1000, 0);
    auto& ship = f.w.objects[static_cast<std::size_t>(n)];
    ship.damage_taken = 250; // over the hull of 200, short of twice
    f.w.score = 77;
    species.think(f.w, n, senses{});
    EXPECT_EQ(f.w.phase, 3);
    EXPECT_EQ(f.w.retreat_score, 77);
    EXPECT_NE(ship.state(), 0) << "not gone until it is far away";
    ship.y = 5000;
    species.think(f.w, n, senses{});
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(n)].state(), 0)
        << "out of the fight beyond 4000";
}

TEST(combat, on_the_first_two_levels_a_hurt_ship_stands_and_fights) {
    fixture f;
    const second_species species;
    f.w.level = 1;
    const int n = species.spawn_ship(f.w, 0, 1000, 0);
    f.w.objects[static_cast<std::size_t>(n)].damage_taken = 250;
    species.think(f.w, n, senses{});
    EXPECT_EQ(f.w.phase, 2);
}

TEST(combat, every_species_levels_set_up_ships_of_that_species) {
    const didin d;
    const fel f;
    const lutin l;
    const stentor st;
    const acari a;
    const athdal at;
    const balath b;
    const dacian da;
    const dignee dg;
    const halicot h;
    const jot j;
    const monad m;
    const venge v;
    const vort vo;
    for (const enemy_species* species : std::vector<const enemy_species*>{&d, &f, &l, &st, &a, &at, &b, &da,
                                                                 &dg, &h, &j, &m, &v, &vo}) {
        for (int level = 0; level < 4; ++level) {
            fixture fx;
            fx.w.level = level;
            fx.w.phase = 2;
            species->dos()->spawn_encounter(fx.w, level);
            int ships = 0;
            for (int i = 2; i < fx.w.count; ++i) {
                const auto& o = fx.w.objects[static_cast<std::size_t>(i)];
                EXPECT_EQ(o.owner, species->number())
                    << "species " << species->number() << " level " << level;
                ships += o.category >= 3 && o.category != 7;
            }
            EXPECT_GE(ships, 1) << "species " << species->number() << " level " << level;
            EXPECT_LT(fx.w.count, fx.w.capacity());
        }
    }
}

TEST(combat, a_dacian_ship_bursts_into_five_fighters_ringed_round_it) {
    fixture f;
    const dacian species;
    f.w.on_remove = [&](world& w, int index) { species.before_remove(w, index); };
    const int n = species.spawn_ship(f.w, 100, 200, 300);
    f.w.remove(n);
    int fighters = 0;
    for (int i = 2; i < f.w.count; ++i) {
        const auto& o = f.w.objects[static_cast<std::size_t>(i)];
        if (o.state() != 0xC03)
            continue;
        ++fighters;
        const int dx = o.x - 100, dy = o.y - 200, dz = o.z - 300;
        EXPECT_NEAR(std::sqrt(dx * dx + dy * dy + dz * dz), 0x140 + 10, 40.0);
    }
    EXPECT_EQ(fighters, 5);
}

TEST(combat, the_venge_ship_and_carrier_carry_turrets_and_armour_plates) {
    fixture f;
    const venge species;
    const int ship = species.spawn_ship(f.w, 0, 2000, 0);
    const int carrier = species.spawn_carrier(f.w, 0, 6000, 0);
    auto turrets = [&](int first, int parts) {
        int t = 0, plates = 0;
        for (int i = first + 1; i <= first + parts; ++i) {
            const auto& p = f.w.objects[static_cast<std::size_t>(i)];
            EXPECT_EQ(p.category, 7);
            (p.kind == 0 ? t : plates) += 1;
        }
        EXPECT_EQ(plates, 1);
        return t;
    };
    EXPECT_EQ(turrets(ship, 3), 2);
    EXPECT_EQ(turrets(carrier, 5), 4);
}

TEST(combat, the_jots_escorts_follow_their_carrier_and_take_its_target) {
    fixture f;
    const jot species;
    f.w.level = 1;
    f.w.phase = 2;
    species.spawn_encounter(f.w, 1);
    ASSERT_GE(f.w.leader, 2);
    int escort = -1;
    for (int i = 2; i < f.w.count; ++i)
        if (f.w.objects[static_cast<std::size_t>(i)].category == 4)
            escort = i;
    ASSERT_GE(escort, 2);
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(escort)].target, f.w.leader);
    f.w.objects[static_cast<std::size_t>(f.w.leader)].target = 0;
    species.think(f.w, escort, senses{});
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(escort)].target, 0)
        << "once the carrier has the player in its sights, so do its escorts";
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(escort)].flag_36, 2);
}

TEST(combat, an_approaching_player_is_warned_then_the_enemy_opens_fire) {
    fixture f;
    f.w.phase = 0;
    f.w.approach_step();
    EXPECT_EQ(f.w.phase, 1);
    ASSERT_EQ(f.w.events.size(), 1u);
    EXPECT_EQ(f.w.events[0].value, static_cast<int>(world::message::cease_approach));
    f.w.events.clear();
    // Five seconds of frames (4 ticks each, so 20), the last of which opens hostilities.
    for (int frame = 1; frame < 20; ++frame) {
        f.w.approach_step();
        EXPECT_EQ(f.w.phase, 1) << frame;
    }
    f.w.approach_step();
    EXPECT_EQ(f.w.phase, 2);
    ASSERT_EQ(f.w.events.size(), 1u);
    EXPECT_EQ(f.w.events[0].value, static_cast<int>(world::message::hostilities));
}

TEST(combat, the_countdown_stops_when_the_ship_has_no_power) {
    fixture f;
    f.w.phase = 0;
    f.w.approach_step();
    f.w.approach.power = false;
    f.w.approach_step();
    EXPECT_EQ(f.w.phase, 0);
    f.w.approach_step(); // nothing happens while it stays dark
    EXPECT_EQ(f.w.phase, 0);
}

TEST(combat, firing_first_opens_hostilities_unless_a_treaty_or_the_peaceful_species_forbids_it) {
    fixture f;
    f.w.phase = 0;
    EXPECT_TRUE(f.w.weapon_chosen(3));
    EXPECT_EQ(f.w.phase, 2);

    fixture treaty;
    treaty.w.phase = 0;
    treaty.w.approach.treaty = true;
    EXPECT_FALSE(treaty.w.weapon_chosen(0));
    EXPECT_EQ(treaty.w.phase, 0);
    treaty.w.approach_step(); // a treaty means no warning either
    EXPECT_EQ(treaty.w.phase, 0);

    fixture peaceful;
    auto env = peaceful.env;
    env.species = 13;
    world w(env);
    w.approach_answer.refuses = refusal::forbids;
    w.phase = 1;
    EXPECT_FALSE(w.weapon_chosen(3));
    EXPECT_EQ(w.phase, 1);
}

TEST(combat, the_original_games_refuse_the_fighter_craft_at_a_treaty_unless_the_game_lets_it_go) {
    fixture treaty;
    treaty.w.phase = 0;
    treaty.w.approach.treaty = true;
    EXPECT_FALSE(treaty.w.weapon_chosen(2));
    fixture let;
    let.env.numbers.fighter_launch_in_hail = 1;
    let.w = world{let.env};
    spawn_player(let.w);
    let.w.phase = 0;
    let.w.approach.treaty = true;
    EXPECT_TRUE(let.w.weapon_chosen(2));
    EXPECT_FALSE(let.w.weapon_chosen(3));
    EXPECT_EQ(let.w.phase, 0);
}

TEST(combat, a_second_peaceful_species_is_refused_with_its_own_line) {
    fixture f;
    auto env = f.env;
    env.species = 20;
    world w(env);
    w.approach_answer.refuses = refusal::forbids_second;
    w.phase = 0;
    EXPECT_FALSE(w.weapon_chosen(3));
    EXPECT_EQ(w.phase, 0);
    ASSERT_FALSE(w.events.empty());
    EXPECT_EQ(w.events.back().value, static_cast<int>(world::message::forbidden_second));
    world other(env); // a species with no answer of its own is fought like any other
    other.phase = 0;
    EXPECT_TRUE(other.weapon_chosen(3));
    EXPECT_EQ(other.phase, 2);
}

TEST(combat, a_fight_can_be_given_another_answer_to_an_approach) {
    fixture f;
    f.w.phase = 0;
    f.w.approach.target_chosen = false;
    f.w.approach_answer = approach_rules{refusal::forbids_second, true, true};
    EXPECT_FALSE(f.w.weapon_chosen(3));
    ASSERT_EQ(f.w.events.size(), 2u);
    EXPECT_EQ(f.w.events[0].value, static_cast<int>(world::message::forbidden_second));
    EXPECT_EQ(f.w.events[1].what, event::kind::halted);
}

TEST(combat, the_fight_is_unchanged_once_it_has_begun) {
    fixture f; // phase 2: neither call does anything
    f.w.approach_step();
    EXPECT_TRUE(f.w.weapon_chosen(3));
    EXPECT_EQ(f.w.phase, 2);
    EXPECT_TRUE(f.w.events.empty());
}

TEST(ship_systems, a_hit_breaks_one_item_per_point_then_the_armour_then_the_spares) {
    // A ship with three things in the last group and nothing else, whose every hit goes there.
    std::array<std::uint8_t, ship_systems::pick_entries> picks{};
    picks.fill(4);
    ship_systems ship({}, picks);
    for (const auto address : {146, 147, 148})
        ship.at(static_cast<std::uint16_t>(address)) = 1;
    ship.refresh();
    ship.armour() = 2;
    ship.spares[1] = 1;
    core::msc_lcg rng(1);
    EXPECT_EQ(ship.fitted_count(), 3);
    EXPECT_EQ(ship.damage(2, rng), 0);
    EXPECT_EQ(ship.fitted_count(), 1) << "two points break two items";
    EXPECT_EQ(ship.last_hit, 4);
    EXPECT_EQ(ship.damage(4, rng), 0);
    EXPECT_EQ(ship.fitted_count(), 0);
    EXPECT_EQ(ship.armour(), 0);
    EXPECT_EQ(ship.spares[1], 0);
    EXPECT_EQ(ship.last_hit, 5) << "the armour and spares took the rest";
    EXPECT_EQ(ship.damage(3, rng), 3) << "nothing is left to break";
}

TEST(ship_systems, items_that_hang_on_a_missing_one_stop_working) {
    std::array<std::uint8_t, ship_systems::pick_entries> picks{};
    ship_systems ship({}, picks);
    ship.at(30) = 1; // a shield generator, which needs the five things below to work
    ship.refresh();
    EXPECT_EQ(ship.at(42), 0) << "it is fitted but cannot work alone";
    for (const auto address : {33, 36, 37, 39, 41})
        ship.at(static_cast<std::uint16_t>(address)) = 1;
    ship.refresh();
    EXPECT_EQ(ship.at(42), 1);
    EXPECT_EQ(ship.shield_front(), 2) << "the generator and the one riding on it";
    ship.at(37) = 0;
    ship.refresh();
    EXPECT_EQ(ship.at(42), 0);
    EXPECT_EQ(ship.shield_front(), 0);
}

TEST(ship_systems, a_talk_takes_one_item_or_strips_a_group) {
    std::array<std::uint8_t, ship_systems::pick_entries> picks{};
    ship_systems ship({}, picks);
    for (int g = 0; g < ship_systems::group_count; ++g)
        for (int i = 0; i < ship_systems::group_size[static_cast<std::size_t>(g)]; ++i)
            ship.fitted_at(g, i) = ship.stamp_at(g, i) = 1;
    const int all = ship.fitted_count();
    ship.take(2, 12);
    EXPECT_EQ(ship.fitted_at(2, 12), 0);
    EXPECT_EQ(ship.stamp_at(2, 12), 0);
    EXPECT_EQ(ship.fitted_count(), all - 1);
    ship.strip_group(4);
    EXPECT_EQ(ship.fitted_count(), all - 1 - ship_systems::group_size[4]);
    for (int i = 0; i < ship_systems::group_size[4]; ++i)
        EXPECT_EQ(ship.working_at(4, i), 0) << "slot " << i;
}

TEST(ship_mirror, every_spare_part_and_both_bytes_of_the_tank_can_be_written_by_name) {
    starspeed::games::trade::ship_cargo cargo;
    starspeed::games::survey::mining_hold hold;
    std::array<std::int16_t, ship_systems::spare_cells> spares{};
    std::array<std::size_t, starspeed::games::trade::component_count> cells{};
    for (std::size_t i = 0; i < cells.size(); ++i)
        cells[i] = ship_systems::spare_cells - 1 - i;
    cargo.fuel = 100;
    starspeed::games::common::ship_mirror mirror;
    const starspeed::games::common::ship_stores stores{cargo, hold, spares, cells};
    starspeed::games::common::ship_mirror::variables vars;
    mirror.load(vars, stores);
    vars.at("hs_spare.0.0") += 1;
    vars.at("hs_spare.0.8") += 2; // (the fifth part of the first row)
    vars.at("hs_fuel") = 244;     // a refill: 244 and 1 are the two bytes of 500
    vars.at("hs_fuel_high") = 1;
    mirror.store(vars, stores);
    EXPECT_EQ(spares[0], 1);
    EXPECT_EQ(spares[4], 2);
    EXPECT_EQ(cargo.fuel, 500);
}

TEST(ship_mirror,
     a_game_with_fewer_items_than_the_originals_is_mirrored_without_going_past_its_holds) {
    namespace trade = starspeed::games::trade;
    auto made = trade::item_table::make({{"plate", "parts", "", trade::item_kind::fitted, false},
                                         {"coil", "parts", "", trade::item_kind::fitted, false},
                                         {"ore", "goods", "", trade::item_kind::carried, false}});
    ASSERT_TRUE(made);
    trade::ship_cargo cargo{trade::holdings(std::make_shared<const trade::item_table>(*made))};
    cargo.goods.components = {3, 4};
    cargo.goods.resources = {5};
    starspeed::games::survey::mining_hold hold;
    std::array<std::int16_t, ship_systems::spare_cells> spares{};
    std::array<std::size_t, trade::component_count> cells{};
    for (std::size_t i = 0; i < cells.size(); ++i)
        cells[i] = i; // (the items the game lacks have cells too)
    starspeed::games::common::ship_mirror mirror;
    const starspeed::games::common::ship_stores stores{cargo, hold, spares, cells};
    starspeed::games::common::ship_mirror::variables vars;
    mirror.load(vars, stores);
    EXPECT_EQ(vars.at("hs_radioactives"), 5);
    EXPECT_EQ(vars.count("hs_water"), 0u); // (the hold has no second resource)
    EXPECT_EQ(vars.at("hs_spare.0.0"), 3);
    vars.at("hs_radioactives") += 2;
    vars.at("hs_spare.0.2") += 1; // (the second part, in the cell after the first)
    vars["hs_water"] = 9;         // (nothing is kept for a resource the game lacks)
    mirror.store(vars, stores);
    EXPECT_EQ(cargo.goods.resources, (std::vector<std::int32_t>{7}));
    EXPECT_EQ(cargo.goods.components, (std::vector<std::int32_t>{3, 5}));
}

TEST(ship_systems, jettisoning_gives_up_spares_before_fitted_items) {
    std::array<std::uint8_t, ship_systems::pick_entries> picks{};
    ship_systems ship({}, picks);
    ship.armour() = 0;
    ship.spares[0] = 2;
    ship.at(148) = 1;
    ship.refresh();
    core::msc_lcg rng(3);
    EXPECT_EQ(ship.jettison(2, rng), 0);
    EXPECT_EQ(ship.spares[0], 0);
    EXPECT_EQ(ship.fitted_count(), 1) << "the spares were enough";
}

TEST(combat, a_demand_can_be_met_by_jettisoning_and_that_ends_the_fight) {
    fixture f;
    const auto n = f.fighters.spawn(f.w, 2, 100, 200, 300);
    ASSERT_GE(n, 0);
    EXPECT_EQ(f.w.surrender(), -1) << "nothing was demanded";
    ASSERT_FALSE(f.w.events.empty());
    EXPECT_EQ(f.w.events.back().value, static_cast<int>(world::message::jettison_refused));
    f.w.events.clear();
    f.w.begin_demand();
    const int asked = f.w.demand_count;
    EXPECT_GE(asked, 3);
    EXPECT_EQ(f.w.surrender(), asked);
    EXPECT_EQ(f.w.phase, 4);
    EXPECT_TRUE(f.w.over);
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(n)].state(), 0) << "the aliens depart";
    EXPECT_EQ(f.w.surrender(), -1) << "only once";
}

TEST(ship_systems, the_gun_and_the_power_gauge_follow_what_is_working) {
    std::array<std::uint8_t, ship_systems::pick_entries> picks{};
    ship_systems bare({}, picks);
    EXPECT_EQ(bare.main_gun_delay(), 0x30C) << "a bare ship's gun is slow";
    EXPECT_EQ(bare.main_gun_damage(), 0x96);
    EXPECT_EQ(bare.power_capacity(), 0);
    bare.at(146) = 1; // one of the gun group's items
    bare.at(148) = 1; // one that adds damage
    bare.refresh();
    EXPECT_EQ(bare.main_gun_delay(), 0x30C - 0x78);
    EXPECT_EQ(bare.main_gun_damage(), 0x96 + 100);
}

TEST(combat, the_end_of_a_fight_announces_itself_once_and_gives_up_salvage) {
    fixture f;
    const auto n = f.fighters.spawn(f.w, 2, 100, 200, 300);
    ASSERT_GE(n, 0);
    f.w.salvage = {0, 1, 2, 3, 4, 5, 6, 7};
    f.w.score = 1000;
    f.w.absorbed = 40; // half of it alone would be more than the score is worth
    f.w.events.clear();
    f.w.remove(n);
    EXPECT_TRUE(f.w.over);
    EXPECT_EQ(f.w.phase, 0);
    int lines = 0, loot = 0;
    for (const auto& e : f.w.events) {
        if (e.what == event::kind::message) {
            ++lines;
            EXPECT_EQ(e.value, static_cast<int>(world::message::scavenge_destroyed));
        }
        loot += e.what == event::kind::loot;
    }
    EXPECT_EQ(lines, 1);
    EXPECT_GT(f.w.score, 1000) << "the ship's own worth was added first";
    EXPECT_EQ(loot, f.w.score / 100) << "no more than the score is worth";
    f.w.events.clear();
    f.w.finish(world::message::scavenge_gone);
    EXPECT_TRUE(f.w.events.empty()) << "it happens once";
}

TEST(ship_systems, salvage_joins_the_spares) {
    std::array<std::uint8_t, ship_systems::pick_entries> picks{};
    ship_systems ship({}, picks);
    ship.armour() = 0;
    ship.add_spare(2, 3);
    ship.add_spare(2, 1);
    ship.add_spare(16, 1);
    ship.add_spare(0xFF, 1);
    ship.add_spare(17, 1);
    EXPECT_EQ(ship.spares[12], 4);
    EXPECT_EQ(ship.spares[20], 1);
    int total = 0;
    for (const auto n : ship.spares)
        total += n;
    EXPECT_EQ(total, 5) << "an item that is not one of the seventeen is ignored";
}

TEST(ship_systems, a_ram_breaks_each_place_on_the_panels_once) {
    std::array<std::uint8_t, ship_systems::pick_entries> picks{};
    ship_systems ship({}, picks);
    for (const auto address : {30, 54, 152, 166})
        ship.at(static_cast<std::uint16_t>(address)) = 2;
    core::msc_lcg rng(5);
    std::array<bool, 8> seen{};
    for (int i = 0; i < 200; ++i) {
        const int broken = ship.break_panel(rng);
        if (broken >= 0) {
            EXPECT_FALSE(seen[static_cast<std::size_t>(broken)]) << "no place twice";
            seen[static_cast<std::size_t>(broken)] = true;
        }
    }
    EXPECT_GE(ship.panels_broken, 6) << "twenty tries each time find nearly all of eight";
    if (seen[0]) {
        EXPECT_EQ(ship.at(30), 0);
    }
    if (seen[7]) {
        EXPECT_EQ(ship.at(152), 0);
    }
}

TEST(species_makers, a_species_registered_with_other_stats_spawns_ships_with_them) {
    auto stats = didin::standard_stats();
    stats.hull = 999;
    stats.top_speed = 7;
    species_makers makers;
    makers.add("didin", [stats](const stats_book&) { return std::make_shared<const didin>(stats); });
    fixture f;
    auto& w = f.w;
    const int n = static_cast<const didin&>(*makers.make("didin")).spawn_ship(w, 0, 0, 0);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(n)].hull, 999);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(n)].top_speed, 7);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(n)].radius, 300);   // what the stats left alone
    const int plain = didin().spawn_ship(w, 0, 0, 0);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(plain)].hull, 300);
    EXPECT_EQ(w.objects[static_cast<std::size_t>(plain)].light, 1);
}

TEST(species_makers, a_changed_stats_file_changes_what_it_names_and_nothing_else) {
    const auto changed = original_stats_book().with(
        R"({"lutin": {"carrier": {"radius": 1234, "turn_rate": "0x0100"}},
                                                       "thoth": {"fighter": {"hull": 7}}})");
    ASSERT_TRUE(changed) << changed.error().message;
    EXPECT_EQ(changed->at("lutin", "carrier").radius, 1234);
    EXPECT_EQ(changed->at("lutin", "carrier").turn_rate, 0x100);
    EXPECT_EQ(changed->at("lutin", "carrier").hull, 1000);
    EXPECT_EQ(changed->at("thoth", "fighter").hull, 7);
    EXPECT_EQ(original_stats_book().at("thoth", "fighter").hull, 50);

    // A maker builds its species with the book's numbers.
    const auto rules = original_species_makers().make("lutin", *changed);
    fixture f;
    const int n = static_cast<const lutin&>(*rules).spawn_carrier(f.w, 0, 0, 0);
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(n)].radius, 1234);

    for (const char* bad : {"[]", R"({"nobody": {}})", R"({"lutin": {"barge": {}}})",
                            R"({"lutin": {"carrier": {"armour": 1}}})", R"({"lutin": {"carrier": {"hull": 40000}}})",
                            R"({"lutin": {"carrier": {"hull": "many"}}})"})
        EXPECT_FALSE(original_stats_book().with(bad)) << bad;
}

// Every registered species finds its roles in the shipped file.
TEST(species_makers, a_species_with_several_kinds_of_ship_takes_each_kinds_stats) {
    auto stats = lutin::standard_stats();
    stats[lutin::small_fighter].hull = 77;
    stats[lutin::carrier].radius = 1234;
    fixture f;
    const lutin species(stats);
    const int small = species.spawn_ship(f.w, 4, 0, 0, 0);
    const int large = species.spawn_ship(f.w, 5, 0, 0, 0);
    const int carrier = species.spawn_carrier(f.w, 0, 0, 0);
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(small)].hull, 77);
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(large)].hull, 0x4B);
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(carrier)].radius, 1234);
    EXPECT_EQ(f.w.objects[static_cast<std::size_t>(small)].speed, 0xDC);
}

// (A mod can put a ship that has parts in the last places of the table, where the parts would be
// beyond its end.)
TEST(combat_species, a_ship_at_the_end_of_the_table_flies_without_the_parts_there_is_no_room_for) {
    std::vector<std::shared_ptr<const enemy_species>> all;
    for (const auto& name : original_species_makers().names())
        all.push_back(original_species_makers().make(name, original_stats_book()));
    all.push_back(std::make_shared<brood>(brood_stats()));
    all.push_back(std::make_shared<automata>(std::vector<std::uint8_t>(0x100, 0)));
    for (const auto& rules : all) {
        ASSERT_TRUE(rules);
        for (const int index : {fixture{}.w.capacity() - 2, fixture{}.w.capacity() - 1})
            for (const int category : {3, 4, 5, 6, 7})
                for (const int phase : {1, 2}) {
                    SCOPED_TRACE(std::to_string(rules->number()) + " at " + std::to_string(index) +
                                 ", category " + std::to_string(category));
                    fixture f;
                    f.w.env().species = rules->number();
                    f.w.count = f.w.capacity();
                    f.w.phase = phase;
                    auto& ship = f.w.objects[static_cast<std::size_t>(index)];
                    ship.set_state(static_cast<std::uint16_t>(rules->number() << 8 | category));
                    ship.y = 900;
                    ship.hull = 100, ship.top_speed = 50, ship.turn_rate = 0x1000;
                    rules->dos()->think(f.w, index, {true, true});
                    rules->dos()->before_remove(f.w, index);
                }
    }
}

TEST(combat_shape, a_table_of_twelve_holds_a_fight_to_its_end) {
    fixture f(12);
    EXPECT_EQ(f.w.capacity(), 12);
    EXPECT_EQ(f.w.objects.size(), 12u);
    // The player's two records are there and the rest is free.
    EXPECT_NE(f.w.objects[0].state(), 0);
    EXPECT_EQ(f.w.objects[11].state(), 0);
    const int n = f.fighters.spawn(f.w, 0, 0, 1000, 0);
    ASSERT_GE(n, 2);
    f.w.phase = 2;
    // A full table hands out its last place again, as the original's does.
    for (int i = 0; i < 12; ++i) {
        const int at = f.w.allocate();
        f.w.objects[static_cast<std::size_t>(at)].set_state(0x101);
    }
    EXPECT_EQ(f.w.count, 12);
    EXPECT_EQ(f.w.allocate(), 11);
    // Past the table is the one place that belongs to nothing: what is written there is lost.
    f.w.beside(12).timer = 5;
    EXPECT_EQ(f.w.beside(12).timer, 0);
    EXPECT_EQ(f.w.objects.size(), 12u);
    for (int i = 2; i < 12; ++i)
        if (i != n)
            f.w.objects[static_cast<std::size_t>(i)] = object{};
    // A shot that destroys the ship ends the fight.
    auto& ship = f.w.objects[static_cast<std::size_t>(n)];
    ship.heading = 0;
    const int s = f.w.allocate();
    ASSERT_LT(s, 12);
    auto& shot = f.w.objects[static_cast<std::size_t>(s)];
    shot.set_state(0x101);
    shot.model = 3;
    shot.x = shot.previous_x = 0, shot.y = shot.previous_y = 1000, shot.z = shot.previous_z = 0;
    shot.radius = 4;
    shot.damage_dealt = 400;
    shot.timer = 5;
    f.w.shot_step(s);
    EXPECT_EQ(ship.state(), 0);
    EXPECT_TRUE(f.w.over);
}

TEST(combat_shape, every_species_sets_up_and_flies_a_few_frames_in_a_small_table) {
    const dacian da;
    const dignee dg;
    const halicot h;
    const jot j;
    const monad m;
    const venge v;
    const vort vo;
    const fel fe;
    const athdal at;
    const balath b;
    for (const enemy_species* species :
         std::vector<const enemy_species*>{&da, &dg, &h, &j, &m, &v, &vo, &fe, &at, &b}) {
        for (int level = 0; level < 4; ++level) {
            SCOPED_TRACE("species " + std::to_string(species->number()) + " level " +
                         std::to_string(level));
            fixture f(12);
            f.w.env().species = species->number();
            f.w.level = level;
            f.w.phase = 2;
            f.w.enemy_ai = [&](world& w, int i) { species->dos()->think(w, i, {}); };
            species->dos()->spawn_encounter(f.w, level);
            EXPECT_LE(f.w.count, 12);
            for (int frame = 0; frame < 20; ++frame) {
                f.w.advance_beat();
                f.w.move_all();
                f.w.think_all();
                f.w.end_frame();
            }
            EXPECT_LE(f.w.count, 12);
            EXPECT_EQ(f.w.objects.size(), 12u);
        }
    }
}

// What the step tells of a blow on the ship and of a ship destroyed, for the scripts: what struck
// and whether the shields took it (the hit is the same whatever struck), and whose ship was
// destroyed and its model.
TEST(combat, a_blow_on_the_ship_and_a_ship_destroyed_say_what_they_were) {
    fixture f, g;
    f.w.shield_front = g.w.shield_front = 8;
    f.w.hit_player(0x10, 0, event::blow::ram);
    g.w.hit_player(0x10, 0, event::blow::beam);
    ASSERT_EQ(f.w.events.size(), 1u);
    EXPECT_EQ(f.w.events[0].what, event::kind::player_struck);
    EXPECT_EQ(f.w.events[0].value, 0x10);
    EXPECT_EQ(f.w.events[0].other, event::struck(event::blow::ram, true));
    f.w.shield_front = 0;
    g.w.shield_front = 0;
    f.w.hit_player(0x40, 0, event::blow::missile);
    g.w.hit_player(0x40, 0, event::blow::bolt);
    ASSERT_EQ(f.w.events.size(), 3u);
    EXPECT_EQ(f.w.events[1].other, event::struck(event::blow::missile, false));
    EXPECT_EQ(f.w.events[2].what, event::kind::player_hit);
    EXPECT_EQ(f.w.objects[0].damage_taken, g.w.objects[0].damage_taken)
        << "the same whatever struck";
    EXPECT_EQ(f.rng.state(), g.rng.state());
    f.w.events.clear();
    const int n = f.w.allocate();
    auto& o = f.w.objects[static_cast<std::size_t>(n)];
    o.set_state(0x205);
    o.model = 0x103;
    f.w.emit_destroyed(n);
    ASSERT_EQ(f.w.events.size(), 1u);
    EXPECT_EQ(f.w.events[0].what, event::kind::ship_destroyed);
    EXPECT_EQ(f.w.events[0].value, n);
    EXPECT_EQ(f.w.events[0].other, 0x103);
    EXPECT_EQ(f.w.events[0].species, 2);
    // A missile of the player's is no enemy's ship.
    o.set_state(0x102);
    f.w.emit_destroyed(n);
    EXPECT_EQ(f.w.events[1].species, 0);
}
