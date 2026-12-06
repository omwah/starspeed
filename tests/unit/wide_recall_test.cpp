// The wide fight's craft: the leash that turns a craft that strays too far back toward the ship (and
// says so, once), and the recall that flies a launched craft back into its own bay and takes it
// aboard there, never from a distance.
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
    lists.player.push_back({box_of(-215, -439, -68, 430, 973, 219),
                            box_of(104, -391, -159, 102, 739, 114),
                            box_of(-206, -391, -159, 102, 768, 114),
                            box_of(-188, -506, -149, 383, 296, 241)});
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
    rig() : boxes(lists_for_the_test()), env{nullptr, nullptr, &boxes, &rng, 2, 4, 4, &weapons} {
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

struct arena {
    rig r;
    wide::wide_world w;
    int docked = 0;      ///< craft taken aboard, from the events
    int docked_type = -1;
    int failed = 0, started = 0, cancelled = 0, leashes = 0, lost = 0;
    explicit arena(const fight_world& n) : w(r.env, n) {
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
