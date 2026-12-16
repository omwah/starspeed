// The maneuvering thrusters of a craft that is flown (the fighter): with the pack's
// `craft_thruster_*` numbers the cockpit's orders (`craft_thrusters`, as the tug's) push the flown
// craft's velocity along its own sideways, up and nose axes, ease in over `thruster_ramp` frames,
// keep their speed as a burst that `thruster_settle` fades once they are let go, and add spin about
// its nose. The tug's thrusters are not touched, and without the numbers nothing changes.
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

/// A fight with thrust (the tug's own thrusters at 20 a frame) and a craft's of 30 sideways, 20 up,
/// 40 along the nose and a roll of 200; the pack's decays and cancelling as The Long Ebb's.
fight_world numbers(bool craft = true, int ramp = 0, int settle = 0) {
    fight_world n;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0;
    n.thrust_cancel = 800, n.thrust_accel = 96, n.thrust_power_ref = 80, n.player_mass = 512;
    n.thruster_sway = 20 * 512, n.thruster_top = 20, n.thruster_ramp = ramp,
    n.thruster_settle = settle;
    if (craft) {
        n.craft_thruster_sway = 30, n.craft_thruster_heave = 20, n.craft_thruster_surge = 40;
        n.craft_thruster_roll = 200, n.craft_thruster_top = 30;
    }
    return n;
}

struct sortie {
    rig r;
    wide::wide_world w;
    int craft = -1;
    explicit sortie(const fight_world& n, bool fly = true) : w(r.env, n) {
        wide::spawn_player(w);
        w.bodies[0].at = {-100000000, 0, 0};
        craft = w.allocate();
        auto& o = at(craft);
        o.set_state(0x103);
        o.model = 3;
        o.hull = 1000;
        o.at = o.previous = {0, 0, 0};
        o.top_speed = 100;
        o.mass = 100;
        o.launch_type = 2;
        if (fly)
            w.viewpoint = craft;
    }
    wide::body& at(int i) { return w.bodies[static_cast<std::size_t>(i)]; }
    /// How many fine units a frame a speed of 1 is.
    int fps() {
        auto& o = at(craft);
        const auto was = o.speed;
        o.speed = 1;
        const int one = velocity().y;
        o.speed = was;
        return one;
    }
    wide::vec velocity() const { return w.velocity_of(w.bodies[static_cast<std::size_t>(craft)]); }
    void frame(int sway, int heave = 0, int roll = 0, int surge = 0) {
        w.craft_thrusters = {sway, heave, roll, surge};
        frame_input in;
        w.step(in, nullptr);
    }
};

} // namespace

TEST(wide_craft_thruster, the_pack_gives_none_by_default_and_orders_to_none_are_nothing) {
    const fight_world defaults;
    EXPECT_EQ(defaults.craft_thruster_sway, 0);
    EXPECT_EQ(defaults.craft_thruster_heave, 0);
    EXPECT_EQ(defaults.craft_thruster_surge, 0);
    EXPECT_EQ(defaults.craft_thruster_roll, 0);
    EXPECT_EQ(defaults.craft_thruster_top, 0);
    sortie a(numbers(false)), b(numbers(false));
    for (int i = 0; i < 40; ++i) {
        a.frame(0);
        b.frame(1, 1, 1, 1);
    }
    EXPECT_EQ(a.w.hash(), b.w.hash());
    EXPECT_EQ(b.velocity(), (wide::vec{}));
    EXPECT_EQ(b.at(b.craft).spin.y, 0);
    EXPECT_EQ(b.w.thruster_use(), 0);
}

TEST(wide_craft_thruster, each_axis_pushes_the_flown_craft_by_its_own_number_along_its_own_axes) {
    sortie f(numbers());

    EXPECT_EQ(f.velocity().y, 0);
    EXPECT_EQ(f.velocity().z, 0);
    f.frame(0, 1);
    EXPECT_EQ(f.velocity().z, 20) << "heave up";
    EXPECT_EQ(f.velocity().x, 0) << "and, with no settle, the sway let go is gone";
    f.frame(0, 0, 0, 1);
    EXPECT_EQ(f.velocity().y, 40) << "surge ahead";
    f.frame(0, 0, 0, -1);
    EXPECT_EQ(f.velocity().y, 0) << "and astern, equal and opposite";
    f.frame(0, 0, 0, -1);
    EXPECT_EQ(f.velocity().y, -40);
}

TEST(wide_craft_thruster,
     a_push_is_stopped_at_the_top_and_the_burst_is_gone_at_once_without_a_settle) {
    sortie f(numbers());
    for (int i = 0; i < 40; ++i)
        f.frame(1);
    EXPECT_EQ(f.velocity().x, 30 * f.fps())
        << "the top (30 speed units, 32 fine units each) is the most";
    f.frame(0);
    EXPECT_EQ(f.velocity().x, 0) << "no settle: the burst goes when the key is let go";
}

TEST(wide_craft_thruster, the_ramp_eases_a_push_in_and_the_settle_fades_the_burst_to_rest) {
    sortie f(numbers(true, 4, 200));
    f.frame(1);
    EXPECT_EQ(f.velocity().x, 30 / 4) << "a quarter of the force in the first frame";
    f.frame(1);
    EXPECT_EQ(f.velocity().x, 30 / 4 + 30 * 2 / 4);
    for (int i = 0; i < 4; ++i)
        f.frame(1);
    const int held = f.velocity().x;
    f.frame(0);
    const int one = f.velocity().x;
    EXPECT_GT(one, 0) << "momentum: it is not stopped at once";
    EXPECT_LT(one, held);
    EXPECT_EQ(one, held - (held * 200 + 999) / 1000);
    for (int i = 0; i < 200 && f.velocity().x != 0; ++i)
        f.frame(0);
    EXPECT_EQ(f.velocity().x, 0) << "it comes to rest";
}

TEST(wide_craft_thruster, the_burst_keeps_its_world_axes_when_the_craft_turns) {
    sortie f(numbers(true, 0, 100));
    f.frame(1);
    const auto before = f.velocity();
    auto& o = f.at(f.craft);
    o.set_angles(0x40000000, 0, 0); // (a quarter turn)
    f.frame(0);
    EXPECT_GT(f.velocity().x, 0) << "still going the way it was going";
    EXPECT_LE(f.velocity().x, before.x);
}

TEST(wide_craft_thruster, roll_adds_spin_about_the_nose_up_to_the_cap_and_the_tug_is_not_pushed) {
    sortie f(numbers());
    f.frame(0, 0, 1);
    EXPECT_EQ(f.at(f.craft).spin.y, 200 << 12);
    for (int i = 0; i < 100; ++i)
        f.frame(0, 0, 1);
    const auto capped = f.at(f.craft).spin.y;
    EXPECT_GT(capped, 200 << 12);
    f.frame(0, 0, 1);
    EXPECT_EQ(f.at(f.craft).spin.y, capped) << "the spin cap holds it";
    f.frame(0, 0, -1);
    EXPECT_LT(f.at(f.craft).spin.y, capped) << "and the other way takes it off";
    EXPECT_EQ(f.w.velocity_of(f.at(0)), (wide::vec{})) << "the tug's own orders are the tug's";
}

TEST(wide_craft_thruster,
     only_the_craft_that_is_flown_is_pushed_and_the_tug_keeps_its_own_thrusters) {
    sortie f(numbers(), false);
    f.frame(1, 1, 1, 1);
    EXPECT_EQ(f.velocity(), (wide::vec{})) << "not flown: no orders to it";
    EXPECT_EQ(f.at(f.craft).spin.y, 0);
    EXPECT_EQ(f.w.thruster_use(), 0);
    sortie g(numbers());
    g.w.player_throttle = -1; // (the screen's own: the tug's engines are not worked)
    g.w.player_thrusters = {1, 0, 0, 0};
    g.frame(0);
    EXPECT_EQ(g.w.velocity_of(g.at(0)), (wide::vec{}))
        << "the tug is not worked while a craft is flown";
}

TEST(wide_craft_thruster, the_use_reads_while_the_craft_is_pushed_and_the_world_hashes_the_burst) {
    sortie f(numbers());
    EXPECT_EQ(f.w.thruster_use(), 0);
    f.frame(1);
    EXPECT_EQ(f.w.thruster_use(), 500) << "one axis of the four, as the tug's reading is";
    sortie a(numbers()), b(numbers());
    a.frame(1), b.frame(0);
    EXPECT_NE(a.w.hash(), b.w.hash());
    sortie c(numbers()), d(numbers());
    for (int i = 0; i < 20; ++i)
        c.frame(i % 3 - 1, 0, i % 2), d.frame(i % 3 - 1, 0, i % 2);
    EXPECT_EQ(c.w.hash(), d.w.hash()) << "deterministic";
}
