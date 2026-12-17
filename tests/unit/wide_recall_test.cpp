// The wide fight's craft: the leash that turns a craft that strays too far back toward the ship
// (and says so, once), and the recall that flies a launched craft back into its own bay and takes
// it aboard there, never from a distance.
#include "games/common/combat/wide/contact.h"
#include "games/common/combat/wide/wide_world.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <gtest/gtest.h>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace wide = starspeed::games::combat::wide;

namespace {

/// The bays of the test (as the pack's).
std::array<int, 3> bay_of(int type) {
    return type == 0   ? std::array<int, 3>{0, 0, -102}
           : type == 1 ? std::array<int, 3>{156, 399, -102}
                       : std::array<int, 3>{0, 0, -100};
}

/// The weapon table of the test: type 0 a maul (unguided, 400 damage, speed 250), type 1 a gnat
/// (homing, 100 damage), type 2 a hornet (a small ship with two blasters, speed 150).
std::vector<std::uint8_t> weapon_table() {
    return {0x90,          0x01, 100, 0, 0, 0, /*parts*/ 0, 0, 2, 0, /*guidance*/ 0, 1, 0, 0,
            /*speed*/ 250, 255,  150, 0};
}

hit_box box_of(int x, int y, int z, int dx, int dy, int dz) {
    hit_box b;
    b.x = static_cast<std::int16_t>(x), b.y = static_cast<std::int16_t>(y),
    b.z = static_cast<std::int16_t>(z);
    b.dx = static_cast<std::int16_t>(dx), b.dy = static_cast<std::int16_t>(dy),
    b.dz = static_cast<std::int16_t>(dz);
    return b;
}

/// The player's models of the test: 0 a small craft, 1 the tug (a long hull between two pods, as
/// the pack's), 2 a missile.
hit_boxes::lists lists_for_the_test() {
    hit_boxes::lists lists;
    lists.player.push_back({box_of(-16, -33, -16, 32, 66, 32)});
    lists.player.push_back(
        {box_of(-215, -439, -68, 430, 973, 219), box_of(104, -391, -159, 102, 739, 114),
         box_of(-206, -391, -159, 102, 768, 114), box_of(-188, -506, -149, 383, 296, 241)});
    lists.player.push_back({box_of(-10, -29, -10, 20, 58, 20)});
    lists.species.assign(3, {});
    lists.species[2] = {{box_of(-150, -800, -150, 300, 1600, 300)}};
    return lists;
}

struct rig {
    weapon_stats weapons{weapon_table()};
    hit_boxes boxes;
    core::msc_lcg rng{1};
    environment env;
    rig()
        : boxes(lists_for_the_test()),
          env{nullptr, nullptr, &boxes, &rng, 2, 4, 4, &weapons, false, {}, {}, {}} {
        env.shape.objects = 64;
        env.numbers.come_home_distance = 2000;
        env.numbers.launch_grace_frames = 60;
        env.numbers.missile_radius = 25;
        env.numbers.armed_missile_hull = 1;
        env.numbers.missile_turn_rate = 12288;
        env.numbers.player_radius = 512;
        env.numbers.player_hull = 512;
    }
    rig(const rig&) = delete;
    rig& operator=(const rig&) = delete;
};

fight_world base_numbers() {
    fight_world n;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0, n.thrust_cancel = 0;
    n.rigid_contacts = 1;
    n.spin_cap = n.rigid_spin_cap = 4000;
    n.shots_inherit_velocity = 1;
    return n;
}

constexpr std::int32_t unit = 256;

fight_world recall_numbers() {
    auto n = base_numbers();
    n.recall_frames = 1200;
    n.recall_speed = 200;
    n.recall_close_speed = 8;
    n.recall_tolerance = 40;
    n.recall_standoff = 600;
    return n;
}

struct arena {
    rig r;
    wide::wide_world w;
    int docked = 0; ///< craft taken aboard, from the events
    int docked_type = -1;
    int failed = 0, leashes = 0, lost = 0, destroyed = 0;
    explicit arena(const fight_world& n) : w(r.env, n) {
        // (Where each craft leaves from, as the pack's bays: the maul and the hornet under the
        // middle, the gnat under a side.)
        r.weapons.launch_at[0] = std::array<int, 3>{0, 0, -102};
        r.weapons.launch_at[1] = std::array<int, 3>{156, 399, -102};
        r.weapons.launch_at[2] = std::array<int, 3>{0, 0, -100};
        wide::spawn_player(w);
        auto& p = at(0);
        p.at = p.previous = {};
        p.radius = r.env.numbers.player_radius;
        p.hull = r.env.numbers.player_hull;
        p.top_speed = 36;
    }
    wide::body& at(int i) { return w.bodies[static_cast<std::size_t>(i)]; }
    /// Where the body is from the tug's centre, in whole units.
    std::array<int, 3> from_tug(int i) const {
        const auto d = w.offset(0, i);
        return {d[0], d[1], d[2]};
    }
    void tell() {
        for (const auto& e : w.events) {
            switch (e.what) {
            case event::kind::leash:
                ++leashes;
                break;
            case event::kind::view_lost:
                ++lost;
                break;
            case event::kind::craft_docked:
                ++docked;
                docked_type = e.value;
                break;
            case event::kind::recall_timeout:
                ++failed;
                break;
            case event::kind::ship_destroyed:
                ++destroyed;
                break;
            default:
                break;
            }
        }
        w.events.clear();
    }
    void frame() {
        frame_input in;
        w.step(in, nullptr);
        tell();
    }
    /// How far (whole units) the body is from the bay of `type` now.
    std::int64_t from_bay(int i, int type) const {
        const auto& tug = w.bodies[0];
        const auto bay = bay_of(type);
        const auto off =
            wide::rotate(tug.facing, {std::int64_t{bay[0]} * unit, std::int64_t{bay[1]} * unit,
                                      std::int64_t{bay[2]} * unit});
        const auto& o = w.bodies[static_cast<std::size_t>(i)];
        return wide::length({o.at.x - tug.at.x - off.x, o.at.y - tug.at.y - off.y,
                             o.at.z - tug.at.z - off.z}) /
               unit;
    }
    /// A craft of `type` launched and flown, put at `where` (whole units from the tug's centre) at
    /// rest.
    int fly(int type, std::array<int, 3> where) {
        const int n = w.launch_missile(type, -1);
        EXPECT_GE(n, 2);
        auto& o = at(n);
        o.at = o.previous = {where[0] * unit, where[1] * unit, where[2] * unit};
        o.drift = {};
        o.speed = 0;
        o.eject = 0;
        o.grace = 0;
        w.viewpoint = n;
        w.events.clear();
        return n;
    }
};

} // namespace

TEST(wide_leash, a_flown_craft_out_of_range_is_told_of_once_and_again_after_it_comes_back) {
    auto n = base_numbers();
    n.leash_banner = 1;
    arena a(n);
    const int m = a.fly(2, {3000, 0, 0});
    for (int f = 0; f < 100; ++f) {
        a.at(m).at = a.at(m).previous = {3000 * unit, 0, 0}; // (held out there)
        a.frame();
    }
    EXPECT_EQ(a.leashes, 1) << "told once, not at each look";
    // It is turned toward the tug, as it always was.
    EXPECT_NE(a.at(m).want_yaw, 0);
    // It comes back inside the range...
    a.at(m).at = a.at(m).previous = {1000 * unit, 0, 0};
    for (int f = 0; f < 100; ++f)
        a.frame();
    EXPECT_EQ(a.leashes, 1);
    // ...and strays again: told again.
    for (int f = 0; f < 100; ++f) {
        a.at(m).at = a.at(m).previous = {3000 * unit, 0, 0};
        a.frame();
    }
    EXPECT_EQ(a.leashes, 2);
}

TEST(wide_leash, a_craft_that_is_not_flown_is_not_told_of_and_neither_is_one_without_the_key) {
    auto n = base_numbers();
    n.leash_banner = 1;
    arena a(n);
    const int m = a.fly(2, {3000, 0, 0});
    a.w.viewpoint = 0; // (the pilot is in the tug)
    for (int f = 0; f < 100; ++f) {
        a.at(m).at = a.at(m).previous = {3000 * unit, 0, 0};
        a.frame();
    }
    EXPECT_EQ(a.leashes, 0);
    // When the pilot takes it over it is still out there: it is told of then.
    a.w.viewpoint = m;
    for (int f = 0; f < 100; ++f) {
        a.at(m).at = a.at(m).previous = {3000 * unit, 0, 0};
        a.frame();
    }
    EXPECT_EQ(a.leashes, 1);

    arena silent(base_numbers());
    const int s = silent.fly(2, {3000, 0, 0});
    for (int f = 0; f < 100; ++f) {
        silent.at(s).at = silent.at(s).previous = {3000 * unit, 0, 0};
        silent.frame();
    }
    EXPECT_EQ(silent.leashes, 0);
    EXPECT_NE(silent.at(s).want_yaw, 0) << "the leash itself is what it was";
}

TEST(wide_leash, the_telling_is_hashed_only_when_it_has_been_made) {
    auto n = base_numbers();
    arena quiet(n);
    n.leash_banner = 1;
    arena told(n);
    const int q = quiet.fly(2, {1000, 0, 0});
    const int t = told.fly(2, {1000, 0, 0});
    for (int f = 0; f < 40; ++f)
        quiet.frame(), told.frame();
    EXPECT_EQ(quiet.w.hash(), told.w.hash()) << "in range the two fights are the same";
    quiet.at(q).at = quiet.at(q).previous = {3000 * unit, 0, 0};
    told.at(t).at = told.at(t).previous = {3000 * unit, 0, 0};
    for (int f = 0; f < 40; ++f)
        quiet.frame(), told.frame();
    EXPECT_NE(quiet.w.hash(), told.w.hash());
}

// ---- the recall -------------------------------------------------------------------------------

namespace {

struct outcome {
    int frames = -1;             ///< the frame the craft was taken aboard in (-1: never)
    std::int64_t at_the_bay = 0; ///< its distance from its bay then (whole units)
    int type = -1;               ///< the kind the event named
};

/// A craft of `type` flown at `start` (whole units from the tug) and recalled; the tug flies on
/// and turns when `moving`; the pilot works the stick against the recall when `fighting`. The
/// craft must be there, whole, in every frame up to the one it is taken aboard in.
outcome recall_run(arena& a, int type, std::array<int, 3> start, bool moving, bool fighting,
                   int most = 2500) {
    const int n = a.fly(type, start);
    EXPECT_EQ(a.w.recall(n), 1);
    if (moving)
        a.at(0).speed = 30;
    outcome out;
    for (int f = 0; f < most && out.frames < 0; ++f) {
        if (moving)
            a.w.set_turning(0, {300, 40, 0});
        if (fighting)
            a.w.set_turning(n, {3000, -2000, 500});
        a.frame();
        if (a.docked > 0) {
            out.frames = f;
            out.at_the_bay = a.from_bay(n, type);
            out.type = a.docked_type;
        } else {
            EXPECT_NE(a.at(n).state(), 0) << "the craft is gone before the bay, frame " << f;
        }
    }
    return out;
}

} // namespace

TEST(wide_recall, a_pack_without_the_numbers_has_the_old_instant_give_up_and_no_recall) {
    arena a(base_numbers());
    const int n = a.fly(2, {3000, 0, 0});
    EXPECT_EQ(a.w.recall(n), 0) << "the world has no recall to start";
    EXPECT_TRUE(a.w.give_up(n));
    EXPECT_EQ(a.at(n).state(), 0) << "and give_up is as immediate as it was";
}

TEST(wide_recall, each_craft_flies_into_its_bay_and_is_taken_aboard_only_there) {
    for (int type = 0; type < 3; ++type) {
        for (const bool moving : {false, true}) {
            SCOPED_TRACE("type " + std::to_string(type) + (moving ? " tug moving" : " tug still"));
            arena a(recall_numbers());
            const auto done = recall_run(a, type, {2500, 1500, 1000}, moving, false);
            ASSERT_GE(done.frames, 0) << "never taken aboard";
            EXPECT_EQ(done.type, type);
            EXPECT_LE(done.at_the_bay, recall_numbers().recall_tolerance)
                << "it is taken aboard in the bay";
            EXPECT_EQ(a.docked, 1);
            EXPECT_EQ(a.destroyed, 0);
            EXPECT_EQ(a.at(0).damage_taken, 0) << "and does not smash the tug on the way";
            EXPECT_EQ(a.w.viewpoint, 0) << "the view goes back to the tug";
        }
    }
}

TEST(wide_recall, the_pilot_cannot_steer_a_craft_that_is_being_recalled) {
    for (int type = 0; type < 3; ++type) {
        SCOPED_TRACE("type " + std::to_string(type));
        arena a(recall_numbers());
        const auto done = recall_run(a, type, {-2000, -2500, 800}, true, true);
        ASSERT_GE(done.frames, 0);
        EXPECT_LE(done.at_the_bay, recall_numbers().recall_tolerance);
    }
}

TEST(wide_recall, a_craft_above_or_ahead_of_the_tug_goes_round_it_to_its_bay_below) {
    for (const auto start : {std::array<int, 3>{0, 0, 3000}, std::array<int, 3>{0, 3000, 0},
                             std::array<int, 3>{0, -3000, 200}}) {
        SCOPED_TRACE(std::to_string(start[0]) + " " + std::to_string(start[1]) + " " +
                     std::to_string(start[2]));
        arena a(recall_numbers());
        const int n = a.fly(2, start);
        ASSERT_EQ(a.w.recall(n), 1);
        int docked_at = -1;
        for (int f = 0; f < 2500 && docked_at < 0; ++f) {
            a.frame();
            if (a.docked > 0)
                docked_at = f;
            else
                EXPECT_LT(a.at(n).last_bump.frames, 0) << "bumped the tug, frame " << f;
        }
        ASSERT_GE(docked_at, 0);
        EXPECT_EQ(a.at(0).damage_taken, 0);
        EXPECT_LE(a.from_bay(n, 2), recall_numbers().recall_tolerance);
    }
}

TEST(wide_recall,
     a_craft_recalled_from_three_thousand_units_slows_to_the_closing_speed_at_the_bay) {
    arena a(recall_numbers());
    const int n = a.fly(2, {0, 0, -3000});
    ASSERT_EQ(a.w.recall(n), 1);
    std::int64_t closest_speed = 1 << 30;
    for (int f = 0; f < 2500 && a.docked == 0; ++f) {
        a.frame();
        if (a.docked == 0 && a.from_bay(n, 2) < 120) {
            const auto v = a.w.velocity_of(a.at(n));
            const auto t = a.w.velocity_of(a.at(0));
            const std::int64_t rel = wide::length({v.x - t.x, v.y - t.y, v.z - t.z});
            closest_speed = std::min(closest_speed, rel);
        }
    }
    ASSERT_EQ(a.docked, 1);
    // (A speed unit is 32 fine units a frame here; the closing speed is 8 of them, and the
    // approach is no faster than a few times that within 120 units of the bay.)
    EXPECT_LE(closest_speed, std::int64_t{8 + 120 / 4} * 32);
}

TEST(wide_recall, a_maul_recalled_keeps_its_warhead_and_does_not_burst_on_the_tug) {
    arena a(recall_numbers());
    const auto done = recall_run(a, 0, {1200, 600, -300}, true, false);
    ASSERT_GE(done.frames, 0);
    EXPECT_EQ(a.destroyed, 0);
    EXPECT_EQ(a.at(0).damage_taken, 0) << "nothing struck the tug";
    EXPECT_EQ(a.docked_type, 0);
    // The body was the maul all the way: still armed when it was taken aboard.
    EXPECT_EQ(a.at(2).damage_dealt, a.r.weapons.damage[0]);
}

TEST(wide_recall, a_craft_still_being_pushed_out_of_its_bay_can_be_recalled_at_once) {
    arena a(recall_numbers());
    a.r.weapons.eject_frames[0] = 20, a.r.weapons.eject_speed[0] = 80;
    a.r.weapons.eject_release_frames[0] = 15;
    const int n = a.w.launch_missile(0, -1);
    ASSERT_GE(n, 2);
    a.w.viewpoint = n;
    for (int f = 0; f < 5; ++f)
        a.frame();
    ASSERT_GT(a.at(n).eject, 0);
    ASSERT_EQ(a.w.recall(n), 1);
    for (int f = 0; f < 1500 && a.docked == 0; ++f)
        a.frame();
    EXPECT_EQ(a.docked, 1);
    EXPECT_LE(a.from_bay(n, 0), recall_numbers().recall_tolerance);
    EXPECT_EQ(a.at(n).eject, 0);
}

TEST(wide_recall, pressing_it_again_gives_the_craft_back_to_the_pilot) {
    arena a(recall_numbers());
    const int n = a.fly(2, {2500, 1500, 1000});
    ASSERT_EQ(a.w.recall(n), 1);
    for (int f = 0; f < 30; ++f)
        a.frame();
    EXPECT_NE(a.at(n).recall, 0);
    ASSERT_EQ(a.w.recall(n), 2) << "the second press cancels";
    EXPECT_EQ(a.at(n).recall, 0);
    EXPECT_EQ(a.at(n).recall_stage, 0);
    EXPECT_EQ(a.w.viewpoint, n) << "the view never left it";
    // The pilot's steering is heard again.
    const auto before = a.at(n).heading16();
    for (int f = 0; f < 5; ++f) {
        a.w.set_turning(n, {2000, 0, 0});
        a.frame();
    }
    EXPECT_NE(a.at(n).heading16(), before);
    for (int f = 0; f < 600; ++f)
        a.frame();
    EXPECT_EQ(a.docked, 0) << "and it is not taken aboard";
    EXPECT_NE(a.at(n).state(), 0);
    EXPECT_EQ(a.w.recall(n), 1) << "it can be recalled again";
}

TEST(wide_recall, a_recall_that_runs_out_of_time_gives_the_craft_back_and_never_removes_it) {
    auto numbers = recall_numbers();
    numbers.recall_frames = 40;
    arena a(numbers);
    const int n = a.fly(2, {0, 0, -9000});
    ASSERT_EQ(a.w.recall(n), 1);
    for (int f = 0; f < 200; ++f)
        a.frame();
    EXPECT_EQ(a.failed, 1) << "it says so once";
    EXPECT_EQ(a.docked, 0);
    EXPECT_NE(a.at(n).state(), 0) << "the craft is still there, far from the bay";
    EXPECT_GT(a.from_bay(n, 2), 1000);
    EXPECT_EQ(a.at(n).recall, 0);
    EXPECT_EQ(a.w.viewpoint, n);
}

TEST(wide_recall, a_craft_shot_down_on_the_way_is_lost_as_any_craft_is) {
    arena a(recall_numbers());
    const int n = a.fly(2, {1500, 0, 0});
    ASSERT_EQ(a.w.recall(n), 1);
    for (int f = 0; f < 5; ++f)
        a.frame();
    // An enemy bolt that is heavy enough, on the craft.
    const int b = a.w.allocate();
    ASSERT_GE(b, 0);
    auto& bolt = a.at(b);
    bolt.set_state(0x201);
    bolt.model = 3;
    bolt.at = bolt.previous = a.at(n).at;
    bolt.speed = 0;
    bolt.radius = 30;
    bolt.timer = 100;
    bolt.damage_dealt = 30000;
    for (int f = 0; f < 60 && a.at(n).state() != 0; ++f)
        a.frame();
    for (int f = 0; f < 600; ++f)
        a.frame();
    EXPECT_EQ(a.docked, 0);
    EXPECT_EQ(a.at(n).state(), 0);
    EXPECT_GE(a.lost, 1);
}

TEST(wide_recall, the_tugs_hull_is_solid_to_a_craft_until_it_is_in_the_bays_funnel) {
    // A hornet inside the tug's main hull bumps it; the same hornet in the last stage of its
    // recall, in the funnel under the bay, does not.
    arena solid(recall_numbers()), exempt(recall_numbers());
    const int s = solid.fly(2, {0, 0, -45});
    const int e = exempt.fly(2, {0, 0, -45});
    ASSERT_EQ(exempt.w.recall(e), 1);
    exempt.at(e).recall_stage = 1;
    for (int f = 0; f < 6; ++f)
        solid.frame(), exempt.frame();
    // (The hull throws the one out of itself; the other only goes on its way to the bay, a few
    // units in the frames.)
    EXPECT_LT(solid.from_tug(s)[2], -45 - 25)
        << "the hull is solid to a craft that is not recalled";
    EXPECT_GT(exempt.from_tug(e)[2], -45 - 20) << "and not to the craft in the funnel";
    EXPECT_EQ(exempt.at(0).drift, (wide::vec{}));
}

TEST(wide_recall, a_pack_with_the_numbers_hashes_as_one_without_them_until_a_craft_is_recalled) {
    arena without(base_numbers()), with(recall_numbers());
    without.fly(2, {1000, 0, 0});
    const int n = with.fly(2, {1000, 0, 0});
    for (int f = 0; f < 30; ++f)
        without.frame(), with.frame();
    EXPECT_EQ(without.w.hash(), with.w.hash());
    ASSERT_EQ(with.w.recall(n), 1);
    for (int f = 0; f < 3; ++f)
        without.frame(), with.frame();
    EXPECT_NE(without.w.hash(), with.w.hash());
}

TEST(wide_recall, a_missile_being_recalled_strikes_nothing_and_its_life_does_not_run_out) {
    for (const int type : {0, 1}) {
        SCOPED_TRACE("type " + std::to_string(type));
        arena a(recall_numbers());
        const int n = a.fly(type, {2500, 1500, 1000});
        ASSERT_EQ(a.at(n).category, 2) << "a missile";
        a.at(n).timer = 40; // (it would be gone in forty frames if it were left to fly)
        ASSERT_EQ(a.w.recall(n), 1);
        int docked_at = -1;
        for (int f = 0; f < 2500 && docked_at < 0; ++f) {
            a.frame();
            if (a.docked > 0)
                docked_at = f;
            else
                ASSERT_NE(a.at(n).state(), 0) << "lost before the bay, frame " << f;
        }
        EXPECT_GT(docked_at, 40) << "taken aboard long after its life would have ended";
        EXPECT_EQ(a.docked, 1);
        EXPECT_EQ(a.failed, 0);
    }
}

TEST(wide_recall, a_craft_recalled_to_a_ship_in_the_final_approach_flies_through_the_hull) {
    // The ship sits at its dock mark inside the hull of a body (a station's cradle): the way to
    // the bay, 600 units under it, is inside the hull's boxes. A craft is taken aboard there.
    const auto run = [](int approach) {
        auto n = recall_numbers();
        n.scenery_bodies = 2;
        arena a(n);
        wide::scenery_spec spec;
        spec.at = {};
        spec.radius = 3000, spec.hull_unit = 1;
        spec.model = 4;
        spec.hull = {box_of(-3000, -3000, -3000, 6000, 6000, 6000)};
        wide::dock_spec dock;
        dock.at = {0, 0, 0};
        dock.tolerance = 40, dock.approach = approach, dock.speed = 2, dock.lined = 2048;
        dock.hold = 15;
        spec.dock = dock;
        EXPECT_GE(a.w.add_scenery(spec), 0);
        const auto done = recall_run(a, 2, {0, 0, -1200}, false, false, 1500);
        return std::pair{done.frames >= 0, a.failed};
    };
    const auto cradle = run(120);
    EXPECT_TRUE(cradle.first) << "the craft arrived and was taken aboard";
    EXPECT_EQ(cradle.second, 0);
}

// ---- a fighter that is left -------------------------------------------------------------------

namespace {

fight_world station_numbers() {
    auto n = recall_numbers();
    n.craft_station = 1100;
    return n;
}

struct attitude {
    wide::angle heading, pitch, roll;
    bool operator==(const attitude&) const = default;
};

attitude attitude_of(const wide::body& o) {
    return {o.heading, o.pitch, o.roll};
}

/// A hornet flown from `start` (whole units from the tug), turned to `own` and then left, while the
/// tug points `tug_way`; the ship has a working fighter mind unless `mind` is false.
int leave_hornet(arena& a, std::array<int, 3> start, const attitude& own, const attitude& tug_way,
                 bool mind = true) {
    a.w.set_fighter_mind(mind);
    a.at(0).set_angles(tug_way.heading, tug_way.pitch, tug_way.roll);
    const int n = a.fly(2, start);
    a.at(n).set_angles(own.heading, own.pitch, own.roll);
    a.frame(); // (the view is on it: it counts as flown, where a fighter may keep station)
    EXPECT_EQ(a.at(n).flown != 0, a.w.numbers().craft_station > 0);
    a.w.viewpoint = 0;
    EXPECT_EQ(a.w.keeps_station(n), mind);
    return n;
}

/// Where every body is, and how it moves and points, frame by frame: the same in two worlds when
/// they run alike.
std::vector<std::int64_t> bodies_of(const wide::wide_world& w) {
    std::vector<std::int64_t> v;
    for (int i = 0; i < w.count; ++i) {
        const auto& o = w.bodies[static_cast<std::size_t>(i)];
        v.insert(v.end(), {o.at.x, o.at.y, o.at.z, o.drift.x, o.drift.y, o.drift.z, o.speed,
                           o.heading, o.pitch, o.roll, o.want_yaw, o.want_pitch});
    }
    return v;
}

/// A hornet flown and left at `speed` from 1100 units to the right of the tug, which then goes and
/// turns for `frames` frames, in a world with `craft_station` and no fighter mind and in one
/// without a station at all: both should run alike. Gives the frames in which the leash turned it.
int left_alone_as_without_a_station(int speed, int frames) {
    const attitude own{0x30000000, 0x0A000000, 0x05000000};
    arena with(station_numbers());
    arena without(recall_numbers());
    const int n = leave_hornet(with, {1100, 0, 275}, own, {0, 0, 0}, false);
    EXPECT_EQ(leave_hornet(without, {1100, 0, 275}, own, {0, 0, 0}, false), n);
    for (auto* a : {&with, &without}) {
        a->at(n).speed = a->at(n).want_speed = speed;
        a->at(0).drift = {0, 20 * unit, 0}; // (the tug goes off)
    }
    int turned = 0;
    for (int f = 0; f < frames; ++f) {
        for (auto* a : {&with, &without}) {
            a->w.set_turning(0, {300, 40, 0});
            a->frame();
        }
        EXPECT_FALSE(with.w.keeps_station(n)) << "frame " << f;
        EXPECT_EQ(bodies_of(with.w), bodies_of(without.w)) << "frame " << f;
        turned += with.at(n).want_yaw != 0 || with.at(n).want_pitch != 0;
    }
    return turned;
}

} // namespace

TEST(wide_station, a_hornet_left_at_its_place_keeps_its_heading_pitch_and_roll_as_the_tug_turns) {
    arena a(station_numbers());
    const attitude own{0x30000000, 0x0A000000, 0x05000000};
    // (Its first place, to the right of the tug and a quarter of the way up.)
    const int n = leave_hornet(a, {1100, 0, 275}, own, {0, 0, 0});
    ASSERT_LE(a.w.distance(0, n), 1200);
    for (int f = 0; f < 300; ++f) {
        a.w.set_turning(0, {400, 150, 60});
        a.frame();
        ASSERT_TRUE(a.w.keeps_station(n)) << "frame " << f;
        ASSERT_EQ(attitude_of(a.at(n)), own) << "it turned on frame " << f;
        EXPECT_EQ(a.at(n).want_yaw, 0);
        EXPECT_EQ(a.at(n).want_pitch, 0);
    }
    EXPECT_NE(attitude_of(a.at(0)), attitude_of(a.at(n))) << "the tug has turned away from it";
}

TEST(wide_station, it_still_holds_its_place_as_the_tug_turns_and_goes) {
    arena a(station_numbers());
    const attitude own{0x30000000, 0x0A000000, 0x05000000};
    const int n = leave_hornet(a, {1100, 0, 275}, own, {0, 0, 0});
    a.at(0).speed = 30;
    int most = 0;
    for (int f = 0; f < 400; ++f) {
        a.w.set_turning(0, {300, 40, 0});
        a.frame();
        most = std::max<int>(most, static_cast<int>(a.w.distance(0, n)));
    }
    EXPECT_LT(most, 2400) << "it goes with the tug, whichever way the tug points";
    EXPECT_LT(a.w.distance(0, n), 1500);
    EXPECT_EQ(attitude_of(a.at(n)), own);
}

TEST(wide_station, a_hornet_left_far_off_flies_nose_first_and_keeps_the_heading_it_ends_with) {
    arena a(station_numbers());
    const attitude own{0x30000000, 0x0A000000, 0x05000000};
    const int n = leave_hornet(a, {-2500, 2500, 800}, own, {0x50000000, 0, 0});
    for (int f = 0; f < 1500; ++f) {
        a.frame();
        ASSERT_TRUE(a.w.keeps_station(n)) << "frame " << f;
    }
    ASSERT_LT(a.w.distance(0, n), 1500) << "it is at its place";
    const auto kept = attitude_of(a.at(n));
    EXPECT_NE(kept, own) << "it flew nose first on the way";
    for (int f = 0; f < 200; ++f) {
        a.w.set_turning(0, {500, -200, 100});
        a.frame();
        ASSERT_EQ(attitude_of(a.at(n)), kept) << "it turned on frame " << f;
    }
    EXPECT_NE(kept, attitude_of(a.at(0)));
}

TEST(wide_station, without_a_fighter_mind_a_hornet_left_with_its_engine_off_stays_where_it_was) {
    arena a(station_numbers());
    const attitude own{0x30000000, 0x0A000000, 0x05000000};
    const int n = leave_hornet(a, {1100, 0, 275}, own, {0, 0, 0}, false);
    a.at(n).speed = a.at(n).want_speed = 0;
    const auto left_at = a.at(n).at;
    a.at(0).drift = {0, 20 * unit, 0}; // (the tug goes off)
    for (int f = 0; f < 400; ++f) {
        a.w.set_turning(0, {300, 40, 0});
        a.frame();
        ASSERT_FALSE(a.w.keeps_station(n)) << "frame " << f;
        ASSERT_EQ(a.at(n).at.x, left_at.x) << "it moved on frame " << f;
        ASSERT_EQ(a.at(n).at.y, left_at.y) << "it moved on frame " << f;
        ASSERT_EQ(a.at(n).at.z, left_at.z) << "it moved on frame " << f;
    }
    EXPECT_GT(a.w.distance(0, n), 3000) << "the tug has gone on without it";
}

TEST(wide_station, without_a_fighter_mind_a_hornet_left_runs_as_with_no_station_at_all) {
    // Its engine off: it stays, and the leash turns it toward the tug as the tug goes off.
    EXPECT_GT(left_alone_as_without_a_station(0, 400), 0);
    // Its engine on: it flies on, and the leash brings it round when it strays.
    EXPECT_GT(left_alone_as_without_a_station(40, 600), 0);
}

TEST(wide_station, a_hornet_whose_fighter_mind_stops_working_is_left_on_its_own) {
    arena a(station_numbers());
    const attitude own{0x30000000, 0x0A000000, 0x05000000};
    const int n = leave_hornet(a, {-2500, 2500, 800}, own, {0x50000000, 0, 0});
    for (int f = 0; f < 20; ++f)
        a.frame();
    ASSERT_TRUE(a.w.keeps_station(n));
    a.w.set_fighter_mind(false);
    EXPECT_FALSE(a.w.keeps_station(n));
    a.at(n).speed = a.at(n).want_speed = 0;
    a.at(n).drift = {};
    const auto left_at = a.at(n).at;
    for (int f = 0; f < 200; ++f)
        a.frame();
    EXPECT_EQ(a.at(n).at.x, left_at.x);
    EXPECT_EQ(a.at(n).at.y, left_at.y);
    EXPECT_EQ(a.at(n).at.z, left_at.z);
    // With it working again it goes back to its place.
    a.w.set_fighter_mind(true);
    EXPECT_TRUE(a.w.keeps_station(n));
    for (int f = 0; f < 1500; ++f)
        a.frame();
    EXPECT_LT(a.w.distance(0, n), 1500);
}
