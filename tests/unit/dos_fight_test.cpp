// The fight behind an interface: the original games' world driven through `dos_fight` goes the same
// way, frame for frame, as the world driven directly in the order the combat screen has always
// used.
#include "games/common/combat/dos_fight.h"
#include "games/common/combat/fight_hash.h"
#include "games/common/combat/fight_sim.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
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
    const double pi = std::numbers::pi;
    for (int i = 0; i < 2048; ++i) {
        const int v = static_cast<int>(std::lround(32767 * std::sin((i + 0.5) / 2048 * pi / 2)));
        t[static_cast<std::size_t>(i) * 2] = static_cast<std::uint8_t>(v);
        t[static_cast<std::size_t>(i) * 2 + 1] = static_cast<std::uint8_t>(v >> 8);
    }
    return t;
}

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

// The three launchable weapons: damage words, then parts, guidance and speed bytes.
std::vector<std::uint8_t> weapon_table() {
    return {0x90,          0x01, 100, 0, 0, 0, /*parts*/ 0, 0, 2, 0, /*guidance*/ 0, 1, 0, 0,
            /*speed*/ 100, 100,  200, 0};
}

/// A species of three ships that fly toward the player's and turn after it, as simple as one can
/// be.
class toy_species final : public enemy_species {
public:
    int number() const override { return 2; }
    void spawn_encounter(world& w, int, int) const override {
        for (int k = 0; k < 3; ++k) {
            const int n = w.allocate();
            auto& o = w.objects[static_cast<std::size_t>(n)];
            o.set_state(0x205);
            o.model = 0x100;
            o.x = static_cast<std::int16_t>(k * 400 - 400), o.y = 1500,
            o.z = static_cast<std::int16_t>(k * 50);
            o.previous_x = o.x, o.previous_y = o.y, o.previous_z = o.z;
            o.hull = 100, o.radius = 40, o.speed = 20, o.top_speed = 40, o.turn_rate = 2048;
            o.heading = 0x8000;
        }
    }
    void think(world& w, int index, const senses& s) const override {
        auto& o = w.objects[static_cast<std::size_t>(index)];
        const auto a = aim_at(o, w.objects[0]);
        o.want_yaw = s.may_dodge ? static_cast<std::int16_t>(-a.yaw_error) : a.yaw_error;
        o.want_pitch = a.pitch_error;
    }
};

/// What a run is made of: the tables and a fresh generator for each world.
struct rig {
    weapon_stats weapons{weapon_table()};
    flight::flight_math math{sine_table()};
    space3d::trig trig{trig_tables(), std::array<std::uint16_t, 16>{}};
    hit_boxes boxes{box_table(), box_base, box_pointers};
    core::msc_lcg rng{7};
    environment env() { return {&math, &trig, &boxes, &rng, 2, 4, 4, &weapons}; }
};

constexpr int frames = 500;

/// The player's orders of frame `f`, given to a fight through its interface.
void order_through_sim(fight_sim& sim, int f) {
    if (f == 0)
        sim.set_speed(0, 40);
    if (f % 7 == 0)
        sim.face(0, static_cast<std::uint16_t>(f * 37), static_cast<std::uint16_t>(f * 5), 0);
    if (f == 30 && sim.weapon_chosen(3))
        sim.fire_main_gun(60);
    if (f == 60 && sim.weapon_chosen(1))
        sim.launch_missile(1, 2);
    if (f == 150)
        sim.launch_probe();
    if (f % 25 == 0)
        sim.fire_cannon(1, f / 25 & 1, 800, f % 50 == 0);
}

/// The same orders, made on the world itself.
void order_directly(world& w, int f) {
    if (f == 0)
        w.objects[0].speed = 40;
    if (f % 7 == 0) {
        w.objects[0].heading = static_cast<std::uint16_t>(f * 37);
        w.objects[0].pitch = static_cast<std::uint16_t>(f * 5);
        w.objects[0].roll = 0;
    }
    if (f == 30 && w.weapon_chosen(3))
        w.fire_main_gun(60);
    if (f == 60 && w.weapon_chosen(1))
        w.launch_missile(1, 2);
    if (f == 150)
        w.launch_probe();
    if (f % 25 == 0)
        w.fire_cannon(1, f / 25 & 1, 800, f % 50 == 0);
}

fight_setup practice_setup() {
    fight_setup s;
    s.level = 1;
    s.system_number = 3;
    s.salvage = {1, 2, 3, 4, 5, 6, 7, 0xFF};
    s.eye = {0, 12, 3};
    return s;
}

/// Runs the toy fight through the interface and records its hash after each frame.
std::vector<std::uint64_t> run_through_sim(int count = frames) {
    rig r;
    const toy_species toy;
    dos_fight sim(r.env());
    sim.begin(practice_setup(), &toy);
    std::vector<std::uint64_t> hashes;
    for (int f = 0; f < count; ++f) {
        order_through_sim(sim, f);
        const auto status = sim.status();
        frame_input in;
        in.shield_front = 3, in.shield_back = 5;
        in.power = sim.at(0).speed != 0;
        in.noticed.player_firing = status.alarm_frames != 0;
        in.noticed.may_dodge = status.fired_now;
        sim.step(in, &toy);
        sim.clear_events();
        hashes.push_back(sim.hash());
    }
    return hashes;
}
} // namespace

TEST(dos_fight, a_fight_through_the_interface_goes_as_the_world_driven_in_the_screens_order) {
    rig r;
    const toy_species toy;
    world w(r.env());
    // (What the screen's constructor does to a world.)
    const auto setup = practice_setup();
    w.eye_offset = setup.eye;
    w.damage_unit = setup.damage_unit;
    spawn_player(w);
    w.system_number = setup.system_number;
    w.level = setup.level;
    w.salvage = setup.salvage;
    toy.spawn_encounter(w, setup.level, 0);

    const auto through = run_through_sim();
    ASSERT_EQ(through.size(), static_cast<std::size_t>(frames));
    for (int f = 0; f < frames; ++f) {
        order_directly(w, f);
        w.shield_front = 3, w.shield_back = 5;
        w.approach.power = w.objects[0].speed != 0;
        w.approach_step();
        w.advance_beat();
        w.move_all();
        combat::senses senses;
        senses.player_firing = w.alarm_frames != 0;
        senses.may_dodge = w.fired_now;
        w.enemy_ai = [&toy, senses](world& wr, int i) { toy.think(wr, i, senses); };
        w.think_all();
        w.end_frame();
        w.events.clear();
        ASSERT_EQ(hash_of(w), through[static_cast<std::size_t>(f)]) << "frame " << f;
    }
    // (The script did something: the fight is not a still one.)
    EXPECT_NE(through.front(), through.back());
    EXPECT_NE(through[100], through[400]);
}

TEST(dos_fight, the_same_fight_run_twice_gives_equal_hashes_every_frame) {
    EXPECT_EQ(run_through_sim(), run_through_sim());
}

TEST(dos_fight, a_clone_is_equal_at_once_and_independent_after) {
    rig r;
    const toy_species toy;
    dos_fight sim(r.env());
    sim.begin(practice_setup(), &toy);
    frame_input in;
    in.power = true;
    for (int f = 0; f < 40; ++f) {
        order_through_sim(sim, f);
        sim.step(in, &toy);
        sim.clear_events();
    }
    const auto copy = sim.clone();
    ASSERT_NE(copy->dos(), nullptr);
    EXPECT_EQ(copy->hash(), sim.hash());
    EXPECT_EQ(copy->count(), sim.count());
    const auto ship = copy->at(2);
    const auto before = copy->hash();
    for (int f = 40; f < 80; ++f) {
        order_through_sim(sim, f);
        sim.step(in, &toy);
        sim.clear_events();
    }
    EXPECT_NE(sim.hash(), before);
    EXPECT_EQ(copy->hash(), before) << "the copy's table moved with the original's";
    EXPECT_EQ(copy->at(2).heading, ship.heading);
    // The copy can be steered away from the original too.
    copy->set_speed(0, 99);
    EXPECT_NE(sim.at(0).speed, 99);
}

TEST(dos_fight, aim_is_what_aim_at_says_widened_even_when_the_difference_wraps) {
    rig r;
    const toy_species toy;
    dos_fight sim(r.env());
    sim.begin(practice_setup(), &toy);
    auto& a = sim.world_ref().objects[0];
    auto& b = sim.world_ref().objects[2];
    a.x = 30000, a.y = -20000, a.z = 100, a.heading = 0x1234, a.pitch = 0x0200, a.radius = 10;
    b.x = -30000, b.y = 28000, b.z = -5000,
    b.radius = 40; // (60000 apart on x: it wraps past 32767)
    const auto got = sim.aim(0, 2);
    const auto want = aim_at(a, b);
    EXPECT_EQ(got.dx, want.dx);
    EXPECT_EQ(got.dy, want.dy);
    EXPECT_EQ(got.dz, want.dz);
    EXPECT_EQ(got.yaw_error, want.yaw_error);
    EXPECT_EQ(got.pitch_error, want.pitch_error);
    EXPECT_EQ(got.gap, want.gap);
    EXPECT_EQ(got.dx, 5536) << "the difference of -60000 wraps to a positive 16-bit number";
}

TEST(dos_fight, beginning_sets_what_the_screens_constructor_sets) {
    rig r;
    const toy_species toy;
    dos_fight sim(r.env());
    auto setup = practice_setup();
    setup.approach = true;
    sim.begin(setup, &toy);
    EXPECT_EQ(sim.count(), 5);
    EXPECT_EQ(sim.status().phase, 0);
    EXPECT_EQ(sim.status().level, 1);
    EXPECT_EQ(sim.status().system_number, 3);
    EXPECT_EQ(sim.world_ref().eye_offset[1], 12);
    EXPECT_EQ(sim.world_ref().salvage[2], 3);
    EXPECT_EQ(sim.at(2).state(), 0x205);

    rig other;
    dos_fight empty(other.env());
    auto none = practice_setup();
    none.empty = true;
    empty.begin(none, nullptr);
    EXPECT_EQ(empty.count(), 2) << "only the player's two objects";
    EXPECT_EQ(empty.status().phase, 0);
}

TEST(dos_fight, the_orders_reach_the_world_and_the_view_goes_where_it_is_sent) {
    rig r;
    const toy_species toy;
    dos_fight sim(r.env());
    sim.begin(practice_setup(), &toy);
    EXPECT_EQ(sim.viewpoint(), 0);
    sim.world_ref().bounce.frames = 5;
    sim.set_viewpoint(1);
    EXPECT_EQ(sim.viewpoint(), 1);
    EXPECT_EQ(sim.world_ref().bounce.frames, 0);
    sim.face(1, 100, 200, 300);
    EXPECT_EQ(sim.at(1).heading, 100);
    EXPECT_EQ(sim.at(1).pitch, 200);
    EXPECT_EQ(sim.at(1).roll, 300);
    sim.set_speed(1, 70);
    sim.set_top_speed(1, 90);
    EXPECT_EQ(sim.at(1).speed, 70);
    EXPECT_EQ(sim.at(1).top_speed, 90);
    sim.to_origin(1);
    EXPECT_EQ(sim.at(1).speed, 0);
    EXPECT_EQ(sim.at(1).heading, 0);
    EXPECT_EQ(sim.matching_speed(1, 2), std::min<int>(sim.at(2).speed, sim.at(1).top_speed));
    sim.absorb(4);
    EXPECT_EQ(sim.status().absorbed, 4);
    EXPECT_TRUE(sim.weapon_chosen(3));
    EXPECT_GE(sim.fire_main_gun(60), 0);
    EXPECT_TRUE(sim.status().fired_now);
    EXPECT_NE(sim.status().alarm_frames, 0);
}

TEST(dos_fight, the_original_world_reports_no_impacts_and_no_wide_side) {
    rig r;
    dos_fight sim(r.env());
    EXPECT_TRUE(sim.impacts().empty());
    sim.clear_impacts();
    EXPECT_NE(sim.dos(), nullptr);
    EXPECT_EQ(sim.wide(), nullptr);
    const fight_sim& as_base = sim;
    EXPECT_EQ(as_base.wide(), nullptr);
}
