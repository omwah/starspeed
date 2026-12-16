#pragma once
// What the tests of a wide fight over time are built from: a heavy, charging kind of ship (two of
// them ram), a small, quick one that circles and fires, the same ships for the original games'
// world, the tables a fight needs and the orders the player's ship is given each frame.

#include "games/common/combat/combat.h"
#include "games/common/combat/dos_fight.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/flight/projection.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/space3d/trig.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace starspeed::test::toys {

using namespace starspeed::games;
using namespace starspeed::games::combat;

/// A collision table where every model is one 100-unit box around its centre (or, with `away`
/// above 0, a box that far toward the back of the model's origin: the centre of mass is off it).
constexpr std::uint16_t box_base = 0x100, box_pointers = box_base + 0x888;

inline std::vector<std::uint8_t> box_table(int away = 0) {
    std::vector<std::uint8_t> d(0x8B2, 0);
    auto put = [&](std::uint16_t addr, int v) {
        const std::size_t at = addr - box_base;
        d[at] = static_cast<std::uint8_t>(v);
        d[at + 1] = static_cast<std::uint8_t>(v >> 8);
    };
    const std::uint16_t box = box_base, pointers = box_base + 0x98,
                        species_pointers = box_base + 0x144;
    const int values[6] = {-50, -50 - away, -50, 100, 100, 100};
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

/// The launchable weapons: damage words, then parts, guidance and speed bytes.
inline std::vector<std::uint8_t> weapon_table() {
    return {0x90,          0x01, 100, 0, 0, 0, /*parts*/ 0, 0, 2, 0, /*guidance*/ 0, 1, 0, 0,
            /*speed*/ 100, 100,  200, 0};
}

/// What a fight is made of: the tables and a fresh generator for each fight.
struct rig {
    weapon_stats weapons{weapon_table()};
    flight::flight_math math{space3d::computed_sine_table()};
    space3d::trig trig{space3d::computed_trig_tables().tables,
                       space3d::computed_trig_tables().octants};
    hit_boxes boxes;
    core::msc_lcg rng{7};
    explicit rig(int away = 0) : boxes(box_table(away), box_base, box_pointers) {}
    environment env() { return {&math, &trig, &boxes, &rng, 2, 4, 4, &weapons, false, {}, {}, {}}; }
};

/// A practice fight: the player's ship and what the species brings, no approach.
inline fight_setup practice_setup() {
    fight_setup s;
    s.level = 1;
    s.system_number = 3;
    s.eye = {0, 12, 3};
    return s;
}

/// Which kind of ship a fight is of.
enum class kind { hammer, skiff, plain };

/// How many ships, their numbers and how far off (whole units) the fleet starts.
struct fleet {
    int count = 3;
    int hull = 100, radius = 40, speed = 20, top_speed = 40, turn_rate = 2048;
    int away = 1500;
};

/// The numbers of a kind. A hammer is heavy and slow to turn; its two ships start close and charge,
/// so they ram. A skiff is small and turns quickly; it circles and fires.
inline fleet fleet_of(kind k) {
    switch (k) {
    case kind::hammer:
        return {2, 600, 70, 60, 90, 1024, 500};
    case kind::skiff:
        return {3, 60, 20, 30, 80, 6144, 900};
    case kind::plain:
        break;
    }
    return {};
}

/// A species of one kind for the wide world.
class wide_species final : public enemy_species {
public:
    /// A fleet of kind `k`; `hull` (if given) is each ship's hull, to have a fight that lasts.
    explicit wide_species(kind k, int hull = 0) : kind_(k), f_(fleet_of(k)) {
        if (hull > 0)
            f_.hull = hull;
    }
    int number() const override { return 2; }
    bool flies_wide() const override { return true; }
    void spawn_encounter(world&, int, int) const override {}
    void think(world&, int, const senses&) const override {}
    void spawn_wide(wide::wide_world& w, int, int) const override {
        for (int k = 0; k < f_.count; ++k) {
            const int n = w.allocate();
            if (n < 0)
                return;
            auto& b = w.bodies[static_cast<std::size_t>(n)];
            b.set_state(0x205);
            b.model = 0x100;
            b.at = {(k * 300 - 150 * (f_.count - 1)) * 256, f_.away * 256, k * 50 * 256};
            b.previous = b.at;
            b.hull = f_.hull, b.radius = f_.radius, b.speed = f_.speed;
            b.top_speed = f_.top_speed, b.turn_rate = f_.turn_rate;
            b.set_angles(0x80000000u, 0, 0);
        }
    }
    void think_wide(wide::wide_world& w, int index, const senses&) const override {
        auto& b = w.bodies[static_cast<std::size_t>(index)];
        const auto a = w.aim_at(index, 0);
        // (A skiff circles: it aims a quarter turn off the player's ship.)
        b.want_yaw = kind_ == kind::skiff ? a.yaw_error + 0x3000 : a.yaw_error;
        b.want_pitch = a.pitch_error;
        // The slow beat, on which a ship fires at the player's.
        if (kind_ != kind::hammer && w.beat != 0xFFFF && (w.beat & 1) == 0)
            w.fire_cannon(index, w.beat >> 1 & 3, 1200, (w.beat & 6) == 0);
    }

private:
    kind kind_;
    fleet f_;
};

/// The same ships for the original games' world: three that turn after the player's.
class narrow_species final : public enemy_species {
public:
    /// Ships of `hull` each (a big one to have a fight that lasts).
    explicit narrow_species(int hull = 100) : hull_(hull) {}
    int number() const override { return 2; }
    void spawn_encounter(world& w, int, int) const override {
        for (int k = 0; k < 3; ++k) {
            const int n = w.allocate();
            auto& o = w.objects[static_cast<std::size_t>(n)];
            o.set_state(0x205);
            o.model = 0x100;
            o.x = static_cast<std::int16_t>(k * 300 - 300), o.y = 1500,
            o.z = static_cast<std::int16_t>(k * 50);
            o.previous_x = o.x, o.previous_y = o.y, o.previous_z = o.z;
            o.hull = static_cast<std::int16_t>(hull_), o.radius = 40, o.speed = 20,
            o.top_speed = 40, o.turn_rate = 2048;
            o.heading = 0x8000;
        }
    }
    void think(world& w, int index, const senses&) const override {
        auto& o = w.objects[static_cast<std::size_t>(index)];
        const auto a = aim_at(o, w.objects[0]);
        o.want_yaw = a.yaw_error;
        o.want_pitch = a.pitch_error;
    }

private:
    int hull_;
};

/// The player's orders of frame `f`, given through the interface alone: a speed, a turn every few
/// frames, the main gun, a missile and a probe once, the cannon now and then. Nothing reads a
/// clock.
inline void order(fight_sim& sim, int f) {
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

/// One frame of a fight with the orders of frame `f`, its events and blows let go.
inline void frame(fight_sim& sim, const enemy_species* species, int f) {
    order(sim, f);
    frame_input in;
    in.power = true;
    sim.step(in, species);
    sim.clear_events();
    sim.clear_impacts();
}

} // namespace starspeed::test::toys
