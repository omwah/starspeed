// Damage by the energy a ram takes out (`contact_numbers::damage_energy`): a centred head-on ram
// costs what it costs by speed and reduced mass, a ram off the middle of a body that can turn costs
// less, and the energy the formula counts is the energy the bump took out, worked out independently
// from the velocities and spins before and after. The floor, the cap and a pair that is not closing
// are held as they are by speed.
#include "games/common/combat/wide/contact.h"
#include "games/common/combat/wide/wide_math.h"

#include <algorithm>
#include <cstdint>
#include <gtest/gtest.h>
#include <utility>

using namespace starspeed::games;
namespace wide = starspeed::games::combat::wide;

namespace {

using real = long double;

/// A bump of two bodies of the given masses through their centres, head on at `closing` fine units
/// a frame, with the numbers of the Long Ebb pack (rigid or not).
struct ram_case {
    wide::motion a, b;
    wide::overlap o;
    wide::contact_numbers n;
    explicit ram_case(bool rigid, int mass_a, int mass_b, int closing, int offset_units = 0) {
        a.mass = mass_a, b.mass = mass_b;
        a.gyration = b.gyration = 300 * 256;
        a.velocity = {0, -closing, 0}; // a moves in -y into b which is still
        b.where.at = {0, -400 * 256, 0};
        o.hit = true;
        o.depth = 256;
        o.normal = {0, wide::one, 0}; // from b toward a
        o.point = {offset_units * 256, -200 * 256, 0};
        n.restitution = 300;
        n.friction = 100;
        n.spin_scale = 250;
        n.spin_cap = 0x7FFF0000;
        n.scrape_speed = 90 * 32;
        n.damage_ref_speed = 330 * 32;
        n.damage_ref = 80;
        n.damage_cap = 120;
        n.damage_floor_speed = 220 * 32;
        n.damage_ref_mass = 441;
        n.rigid = rigid;
    }
    /// The kinetic energy the bump took out of the pair, worked out from the velocities and
    /// spins before and after (long doubles; the spin about the centre of mass with the
    /// isotropic inertia M k^2 each).
    real lost(const wide::response& r) const {
        const auto ke = [](const wide::motion& m, wide::vec v, wide::vec spin) {
            const real k = static_cast<real>(m.gyration);
            const real rad = 4294967296.0L / 6.283185307179586L;
            const real w2 =
                (static_cast<real>(spin.x) * spin.x + static_cast<real>(spin.y) * spin.y +
                 static_cast<real>(spin.z) * spin.z) /
                (rad * rad);
            return 0.5L * m.mass *
                   (static_cast<real>(v.x) * v.x + static_cast<real>(v.y) * v.y +
                    static_cast<real>(v.z) * v.z + k * k * w2);
        };
        const wide::vec va{a.velocity.x + r.dv_a.x, a.velocity.y + r.dv_a.y,
                           a.velocity.z + r.dv_a.z};
        const wide::vec vb{b.velocity.x + r.dv_b.x, b.velocity.y + r.dv_b.y,
                           b.velocity.z + r.dv_b.z};
        const wide::vec sa{a.spin.x + r.dspin_a.x, a.spin.y + r.dspin_a.y, a.spin.z + r.dspin_a.z};
        const wide::vec sb{b.spin.x + r.dspin_b.x, b.spin.y + r.dspin_b.y, b.spin.z + r.dspin_b.z};
        return ke(a, a.velocity, a.spin) + ke(b, b.velocity, b.spin) - ke(a, va, sa) -
               ke(b, vb, sb);
    }
};

} // namespace

TEST(wide_energy_damage, a_centred_head_on_ram_costs_by_energy_what_it_costs_by_speed) {
    // Equal masses, and the reference pair (a tug and a hammer, reduced mass 441), at and about the
    // reference speed: the two ways agree to a point.
    for (const bool rigid : {false, true})
        for (const auto& [ma, mb] :
             {std::pair{512, 3200}, std::pair{900, 900}, std::pair{512, 1700}})
            for (const int speed : {230, 280, 330, 360, 400}) {
                ram_case c(rigid, ma, mb, speed * 32);
                const auto r = wide::resolve(c.o, c.a, c.b, c.n);
                ASSERT_GT(r.closing, 0);
                const int by_speed = wide::ram_damage(r.closing, ma, mb, c.n);
                const int by_energy = wide::ram_damage_lost(r, c.n);
                EXPECT_NEAR(by_energy, by_speed, 1)
                    << "rigid " << rigid << " masses " << ma << " " << mb << " speed " << speed;
            }
}

TEST(wide_energy_damage, the_energy_the_formula_counts_is_the_energy_the_bump_took_out) {
    // The independent energy of the bump: before minus after, from the velocities and spins. The
    // damage by energy is that over the reference ram's energy times `damage_ref`.
    for (const bool rigid : {false, true})
        for (const int offset : {0, 30, 90}) {
            ram_case c(rigid, 900, 1700, 330 * 32, offset);
            c.n.friction = 0; // (what friction takes out along the face is not counted)
            const auto r = wide::resolve(c.o, c.a, c.b, c.n);
            ASSERT_GT(r.closing, 0);
            const real lost = c.lost(r);
            const real e = 0.3L;
            const real ref_energy = 0.5L * (1 - e * e) * 441 * (330.0L * 32) * (330.0L * 32);
            const real expect = 80 * lost / ref_energy;
            const int got = wide::ram_damage_lost(r, c.n);
            // (The rigid bump's spin carries energy too: the energy taken out is what is counted
            // when the spin is a part of the closing.)
            EXPECT_NEAR(static_cast<double>(got),
                        std::min<double>(static_cast<double>(expect), 120),
                        std::max(1.0, static_cast<double>(expect) * 0.03))
                << "rigid " << rigid << " offset " << offset;
        }
}

TEST(wide_energy_damage, a_ram_off_the_middle_of_a_body_that_can_turn_costs_less_by_energy) {
    ram_case centred(true, 900, 1700, 360 * 32, 0), glance(true, 900, 1700, 360 * 32, 250);
    const auto rc = wide::resolve(centred.o, centred.a, centred.b, centred.n);
    const auto rg = wide::resolve(glance.o, glance.a, glance.b, glance.n);
    const int speed_c = wide::ram_damage(rc.closing, 900, 1700, centred.n);
    const int speed_g = wide::ram_damage(rg.closing, 900, 1700, glance.n);
    const int energy_c = wide::ram_damage_lost(rc, centred.n);
    const int energy_g = wide::ram_damage_lost(rg, glance.n);
    EXPECT_EQ(speed_c, speed_g) << "by speed the place of the hit makes no difference";
    EXPECT_NEAR(energy_c, speed_c, 1);
    EXPECT_LT(energy_g, energy_c) << "a hit that spins the body takes less out of the pair";
    EXPECT_GT(energy_g, 0);
}

TEST(wide_energy_damage, energy_damage_keeps_the_floor_the_cap_and_a_pair_that_is_not_closing) {
    ram_case slow(false, 512, 3200, 219 * 32);
    const auto rs = wide::resolve(slow.o, slow.a, slow.b, slow.n);
    EXPECT_EQ(wide::ram_damage_lost(rs, slow.n), 0) << "below the floor";
    ram_case fast(false, 512, 3200, 600 * 32);
    const auto rf = wide::resolve(fast.o, fast.a, fast.b, fast.n);
    EXPECT_EQ(wide::ram_damage_lost(rf, fast.n), 120) << "held to the cap";
    ram_case apart(false, 512, 3200, 330 * 32);
    apart.a.velocity = {0, 330 * 32, 0}; // moving away
    const auto ra = wide::resolve(apart.o, apart.a, apart.b, apart.n);
    EXPECT_EQ(ra.closing, 0);
    EXPECT_EQ(wide::ram_damage_lost(ra, apart.n), 0);
    // The cap 0 means none, as for the speed's damage.
    ram_case capless(false, 512, 3200, 330 * 32);
    capless.n.damage_cap = 0;
    const auto rl = wide::resolve(capless.o, capless.a, capless.b, capless.n);
    EXPECT_EQ(wide::ram_damage_lost(rl, capless.n), 0);
}

TEST(wide_energy_damage, the_further_points_of_a_patch_cost_what_their_impulses_took_out) {
    // A plate that lands flat on another with two points of contact, one each side of its middle,
    // the pack's restitution at the first and none at the second (as a bump with a patch does):
    // the first impulse alone turns the plate and costs little, and the second stops what still
    // closes. The damage counted over both is the energy the two took out together, from the
    // velocities and spins before and after, against the reference ram's.
    for (const int offset : {120, 250}) {
        ram_case first(true, 900, 1700, 330 * 32, offset);
        first.n.friction = 0;
        const auto r1 = wide::resolve(first.o, first.a, first.b, first.n);
        ASSERT_GT(r1.closing, 0);
        // The pair as the first impulse leaves it, then the second point on the far side.
        ram_case second = first;
        second.a.velocity = {first.a.velocity.x + r1.dv_a.x, first.a.velocity.y + r1.dv_a.y,
                             first.a.velocity.z + r1.dv_a.z};
        second.b.velocity = {first.b.velocity.x + r1.dv_b.x, first.b.velocity.y + r1.dv_b.y,
                             first.b.velocity.z + r1.dv_b.z};
        second.a.spin = {first.a.spin.x + r1.dspin_a.x, first.a.spin.y + r1.dspin_a.y,
                         first.a.spin.z + r1.dspin_a.z};
        second.b.spin = {first.b.spin.x + r1.dspin_b.x, first.b.spin.y + r1.dspin_b.y,
                         first.b.spin.z + r1.dspin_b.z};
        second.o.point = {-offset * 256, -200 * 256, 0};
        auto at_rest = second.n;
        at_rest.restitution = 0;
        const auto r2 = wide::resolve(second.o, second.a, second.b, at_rest);
        ASSERT_GT(r2.impulse, 0) << "the far point is still closing after the first impulse";
        // Both together as one response, against the pair as it was before the first.
        wide::response both;
        const auto add = [](wide::vec x, wide::vec y) {
            return wide::vec{x.x + y.x, x.y + y.y, x.z + y.z};
        };
        both.dv_a = add(r1.dv_a, r2.dv_a), both.dv_b = add(r1.dv_b, r2.dv_b);
        both.dspin_a = add(r1.dspin_a, r2.dspin_a), both.dspin_b = add(r1.dspin_b, r2.dspin_b);
        const real lost = first.lost(both);
        const real e = 0.3L;
        const real ref_energy = 0.5L * (1 - e * e) * 441 * (330.0L * 32) * (330.0L * 32);
        const real expect = 80 * lost / ref_energy;
        const int only_first = wide::ram_damage_lost(r1, first.n);
        const int together = only_first + wide::ram_damage_lost(r2, first.n, 0);
        // (A second impulse that takes out next to nothing, below the floor, adds nothing.)
        EXPECT_GE(together, only_first) << "offset " << offset;
        if (offset > 200) {
            EXPECT_GT(together, only_first) << "the far point took energy out too";
        }
        EXPECT_NEAR(static_cast<double>(together),
                    std::min<double>(static_cast<double>(expect), 120),
                    std::max(1.5, static_cast<double>(expect) * 0.04))
            << "offset " << offset;
    }
}

TEST(wide_energy_damage, an_impulse_at_the_packs_own_restitution_costs_what_it_always_did) {
    ram_case c(true, 900, 1700, 330 * 32, 90);
    const auto r = wide::resolve(c.o, c.a, c.b, c.n);
    EXPECT_EQ(wide::ram_damage_lost(r, c.n, c.n.restitution), wide::ram_damage_lost(r, c.n));
    EXPECT_EQ(wide::ram_damage_lost(r, c.n, -1), wide::ram_damage_lost(r, c.n));
    // (One that took out nothing costs nothing: at 1000 nothing is lost.)
    EXPECT_EQ(wide::ram_damage_lost(r, c.n, 1000), 0);
}
