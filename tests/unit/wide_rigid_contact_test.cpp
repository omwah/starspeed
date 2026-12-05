// The rigid bump of the wide world's contact library (`contact_numbers::rigid`): the speed of the
// contact point, the effective mass with the rotational terms, the inertia about the centre of mass
// and the impulse applied as a change of velocity and of spin. Each is checked against the rigid
// body's textbook answer worked out in long doubles (the library itself is whole numbers), and the
// laws that a bump keeps: linear and angular momentum, no energy made, the mirror result when the
// two bodies change places.
#include "games/common/combat/combat.h"
#include "games/common/combat/wide/contact.h"
#include "games/common/combat/wide/wide_math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <gtest/gtest.h>
#include <limits>
#include <span>
#include <utility>
#include <vector>

using namespace starspeed::games;
namespace wide = starspeed::games::combat::wide;

namespace {

using real = long double;
using i64 = std::int64_t;
using combat::hit_box;

/// The turn units in a radian, as the world counts them (2^32 to 2 pi).
constexpr real units_per_radian = 4294967296.0L / (2 * 3.14159265358979323846264338327950288L);

/// The same small generator as the other contact tests, so that the numbers are the same on every
/// machine.
struct rng {
    std::uint64_t state;
    explicit rng(std::uint64_t seed) : state(seed) {}
    std::uint64_t next() {
        std::uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    i64 between(i64 lo, i64 hi) {
        return lo + static_cast<i64>(next() % static_cast<std::uint64_t>(hi - lo + 1));
    }
};

hit_box box(int x, int y, int z, int dx, int dy, int dz) {
    hit_box b;
    b.x = static_cast<std::int16_t>(x), b.y = static_cast<std::int16_t>(y),
    b.z = static_cast<std::int16_t>(z), b.dx = static_cast<std::int16_t>(dx),
    b.dy = static_cast<std::int16_t>(dy), b.dz = static_cast<std::int16_t>(dz);
    return b;
}

wide::shape make_shape(const std::vector<hit_box>& boxes, int radius = 50) {
    return wide::shape_of(boxes, radius);
}

/// A body of a bump, with what the law checks need.
struct thing {
    wide::vec v;
    wide::vec spin; // turn units a frame, in the body's axes (the flat world's signs)
    int mass = 1;
    wide::shape s;
    wide::pose p;
};

wide::motion motion_of(const thing& t) {
    wide::motion m;
    m.velocity = t.v;
    m.spin = t.spin;
    m.mass = t.mass;
    m.gyration = t.s.gyration;
    m.where = t.p;
    m.centre_of_mass = t.s.centre_of_mass;
    m.gyration2 = t.s.gyration2;
    return m;
}

wide::contact_numbers rigid_numbers(int e, int friction, wide::angle cap = 0x7FFF0000u) {
    wide::contact_numbers n;
    n.restitution = e;
    n.friction = friction;
    n.spin_cap = cap;
    n.scrape_speed = 90 * 32;
    n.damage_ref_speed = 740 * 32;
    n.damage_ref = 80;
    n.damage_cap = 120;
    n.damage_floor_speed = 220 * 32;
    n.damage_ref_mass = 441;
    n.rigid = true;
    return n;
}

using v3 = std::array<real, 3>;

v3 minus(const v3& a, const v3& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}
v3 plus(const v3& a, const v3& b) {
    return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
}
v3 times(const v3& a, real k) {
    return {a[0] * k, a[1] * k, a[2] * k};
}
real dot(const v3& a, const v3& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
v3 cross(const v3& a, const v3& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
v3 world_of(const wide::vec& v) {
    return {static_cast<real>(v.x), static_cast<real>(v.y), static_cast<real>(v.z)};
}
v3 unit_of(const wide::vec& n) {
    constexpr real q = 1073741824.0L;
    return {n.x / q, n.y / q, n.z / q};
}
/// A body's axes in the world: `column(i)` is the i-th axis.
v3 column(const wide::mat& m, int i) {
    constexpr real q = 1073741824.0L;
    return {m[static_cast<std::size_t>(i)] / q, m[static_cast<std::size_t>(3 + i)] / q,
            m[static_cast<std::size_t>(6 + i)] / q};
}
/// `local` (the body's axes) in the world.
v3 rotated(const wide::mat& m, const v3& local) {
    return plus(plus(times(column(m, 0), local[0]), times(column(m, 1), local[1])),
                times(column(m, 2), local[2]));
}

/// The angular velocity in the body's own axes, right-handed, radians a frame.
v3 omega_body(const wide::vec& spin) {
    return {spin.x / units_per_radian, spin.y / units_per_radian, -spin.z / units_per_radian};
}

/// Where the centre of mass is in the world: the library takes the turned centre of mass to the
/// fine unit, so that the arms are whole numbers.
v3 centre_of(const thing& t) {
    const v3 off = rotated(t.p.facing, world_of(t.s.centre_of_mass));
    return plus(world_of(t.p.at), {std::round(off[0]), std::round(off[1]), std::round(off[2])});
}

real kinetic_linear(const thing& t) {
    return 0.5L * t.mass * dot(world_of(t.v), world_of(t.v));
}

/// The rotational energy with the shape's own inertia (diagonal in the body's axes).
real kinetic_turning(const thing& t) {
    const v3 w = omega_body(t.spin);
    return 0.5L * t.mass *
           (static_cast<real>(t.s.gyration2.x) * w[0] * w[0] +
            static_cast<real>(t.s.gyration2.y) * w[1] * w[1] +
            static_cast<real>(t.s.gyration2.z) * w[2] * w[2]);
}

/// The angular momentum of the body about the world's origin: its centre of mass crossed with its
/// momentum, plus the turning about the centre of mass.
v3 angular_momentum(const thing& t) {
    const v3 orbit = cross(centre_of(t), times(world_of(t.v), t.mass));
    const v3 w = omega_body(t.spin);
    const v3 own = rotated(t.p.facing, {t.mass * static_cast<real>(t.s.gyration2.x) * w[0],
                                        t.mass * static_cast<real>(t.s.gyration2.y) * w[1],
                                        t.mass * static_cast<real>(t.s.gyration2.z) * w[2]});
    return plus(orbit, own);
}

/// The body after the response.
thing after(thing t, const wide::vec& dv, const wide::vec& dspin) {
    t.v = {t.v.x + dv.x, t.v.y + dv.y, t.v.z + dv.z};
    t.spin = {t.spin.x + dspin.x, t.spin.y + dspin.y, t.spin.z + dspin.z};
    return t;
}

} // namespace

TEST(wide_rigid_shape, a_box_has_the_inertia_of_a_box_about_its_middle) {
    const auto s = make_shape({box(-20, -500, -20, 40, 1000, 40)});
    EXPECT_EQ(s.centre_of_mass, (wide::vec{0, 0, 0}));
    const real lx = 40 * 256.0L, ly = 1000 * 256.0L, lz = 40 * 256.0L;
    const real kx = (ly * ly + lz * lz) / 12, ky = (lx * lx + lz * lz) / 12,
               kz = (lx * lx + ly * ly) / 12;
    EXPECT_NEAR(static_cast<double>(s.gyration2.x / kx), 1.0, 1e-6);
    EXPECT_NEAR(static_cast<double>(s.gyration2.y / ky), 1.0, 1e-6);
    EXPECT_NEAR(static_cast<double>(s.gyration2.z / kz), 1.0, 1e-6);
}

TEST(wide_rigid_shape, an_offset_box_has_its_centre_of_mass_at_its_middle_and_the_same_inertia) {
    const auto s = make_shape({box(100, 100, 0, 100, 100, 100)});
    EXPECT_EQ(s.centre_of_mass, (wide::vec{150 * 256, 150 * 256, 50 * 256}));
    const real k = 100 * 256.0L * 100 * 256.0L / 6;
    for (const auto v : {s.gyration2.x, s.gyration2.y, s.gyration2.z})
        EXPECT_NEAR(static_cast<double>(v / k), 1.0, 1e-6);
}

TEST(wide_rigid_shape, two_boxes_weigh_as_their_volumes_and_take_the_parallel_axis_term) {
    // A big cube and a small one set to the side along x: the centre of mass lies between them,
    // nearer the big one.
    const auto s = make_shape({box(-50, -50, -50, 100, 100, 100), box(50, -10, -10, 20, 20, 20)});
    const real big = 100.0L * 100 * 100, small = 20.0L * 20 * 20;
    const real cx = (big * 0 + small * 60) / (big + small) * 256;
    EXPECT_NEAR(static_cast<double>(s.centre_of_mass.x), static_cast<double>(cx), 2.0);
    EXPECT_EQ(s.centre_of_mass.y, 0);
    EXPECT_EQ(s.centre_of_mass.z, 0);
    // About y (a pitch-free axis through the centre of mass): both cubes' own inertia, then the
    // parallel axis for the distance of each middle from the centre of mass, in the same units.
    const real u = 256.0L;
    const real dbig = 0 - cx / u, dsmall = 60 - cx / u;
    const real ky = (big * ((100.0L * 100 + 100 * 100) / 12 + dbig * dbig) +
                     small * ((20.0L * 20 + 20 * 20) / 12 + dsmall * dsmall)) /
                    (big + small) * u * u;
    EXPECT_NEAR(static_cast<double>(s.gyration2.y / ky), 1.0, 1e-3);
}

TEST(wide_rigid_contact, an_end_on_hit_on_a_rod_is_the_rigid_bodys_answer) {
    // A 512 body hits the end of a 3200 rod, 450 of its 500 units out, closing at 4000 fine units
    // a frame, restitution 0.3 and no friction.
    thing rod{{}, {}, 3200, make_shape({box(-20, -500, -20, 40, 1000, 40)}, 500), {}};
    thing hitter{{4000, 0, 0}, {}, 512, make_shape({box(-10, -10, -10, 20, 20, 20)}, 10), {}};
    hitter.p.at = {-(30 * 256) + 64, 450 * 256, 0};
    const auto o = wide::touch(hitter.s, hitter.p, rod.s, rod.p);
    ASSERT_TRUE(o.hit);
    const auto r = wide::resolve(o, motion_of(hitter), motion_of(rod), rigid_numbers(300, 0));
    // The textbook answer from the arm of the contact point itself.
    const v3 ra = minus(world_of(o.point), centre_of(hitter)),
             rb = minus(world_of(o.point), centre_of(rod));
    const v3 n = unit_of(o.normal);
    const real ma = hitter.mass, mb = rod.mass;
    const v3 cb = cross(rb, n);
    const real izz = mb * static_cast<real>(rod.s.gyration2.z);
    const real k = 1 / ma + 1 / mb + cb[2] * cb[2] / izz +
                   (cross(ra, n)[0] * cross(ra, n)[0] + cross(ra, n)[1] * cross(ra, n)[1] +
                    cross(ra, n)[2] * cross(ra, n)[2]) /
                       (ma * static_cast<real>(hitter.s.gyration2.x));
    const real closing = -dot(world_of(hitter.v), n);
    const real j = 1.3L * closing / k;
    const real dv_rod = j / mb;
    const real spin_rod = j * std::fabs(cb[2]) / izz; // rad a frame
    // The tolerance: 0.2 per cent of each (the integer work is exact to a few parts in 10^6; the
    // exact rigid answer is the one the audit gives: J 1.72M, 537, 0.01132 rad a frame).
    constexpr real tolerance = 0.002L;
    EXPECT_NEAR(static_cast<double>(r.impulse / j), 1.0, static_cast<double>(tolerance));
    EXPECT_NEAR(static_cast<double>(std::fabs(static_cast<real>(r.dv_b.x)) / dv_rod), 1.0,
                static_cast<double>(tolerance));
    const real got_spin = std::fabs(static_cast<real>(r.dspin_b.z)) / units_per_radian;
    EXPECT_NEAR(static_cast<double>(got_spin / spin_rod), 1.0, static_cast<double>(tolerance));
    EXPECT_EQ(r.dspin_b.x, 0);
    EXPECT_EQ(r.dspin_b.y, 0);
    // The numbers of the audit (hand worked, a little looser: the point is at 450.0 units).
    EXPECT_NEAR(static_cast<double>(r.impulse), 1719698.0, 1719698.0 * 0.005);
    EXPECT_NEAR(static_cast<double>(r.dv_b.x), 537.4, 537.4 * 0.005);
    EXPECT_NEAR(static_cast<double>(got_spin), 0.01132, 0.01132 * 0.005);
    // The hitter carries on in the same direction (the audit: +641), and 41 per cent of the energy
    // is kept.
    const auto a2 = after(hitter, r.dv_a, r.dspin_a);
    const auto b2 = after(rod, r.dv_b, r.dspin_b);
    EXPECT_NEAR(a2.v.x, 641, 3);
    const real e0 = kinetic_linear(hitter) + kinetic_linear(rod);
    const real e1 =
        kinetic_linear(a2) + kinetic_linear(b2) + kinetic_turning(a2) + kinetic_turning(b2);
    EXPECT_NEAR(static_cast<double>(e1 / e0), 0.4122, 0.005);
    // The scaled kick, for the record, is 33 per cent too hard on the shove and half the spin.
    auto old = rigid_numbers(300, 0, 160u << 16);
    old.rigid = false;
    old.spin_scale = 250;
    const auto s = wide::resolve(o, motion_of(hitter), motion_of(rod), old);
    EXPECT_GT(s.impulse, r.impulse * 13 / 10);
}

TEST(wide_rigid_contact,
     two_equal_masses_head_on_through_their_centres_are_the_straight_line_case) {
    for (const int e : {0, 300, 500, 1000}) {
        for (const int speed : {32, 1000, 18400}) {
            thing a{{speed, 0, 0}, {}, 1000, make_shape({box(-50, -50, -50, 100, 100, 100)}), {}};
            thing b{{-speed, 0, 0}, {}, 1000, a.s, {}};
            a.p.at = {-(50 * 256 - 128), 0, 0};
            b.p.at = {50 * 256 - 128, 0, 0};
            const auto o = wide::touch(a.s, a.p, b.s, b.p);
            ASSERT_TRUE(o.hit);
            const auto rigid = wide::resolve(o, motion_of(a), motion_of(b), rigid_numbers(e, 100));
            auto flat = rigid_numbers(e, 100, 160u << 16);
            flat.rigid = false;
            const auto legacy = wide::resolve(o, motion_of(a), motion_of(b), flat);
            EXPECT_EQ(rigid.dv_a, legacy.dv_a) << "e " << e << " speed " << speed;
            EXPECT_EQ(rigid.dv_b, legacy.dv_b);
            EXPECT_EQ(rigid.impulse, legacy.impulse);
            EXPECT_EQ(rigid.closing, legacy.closing);
            EXPECT_EQ(rigid.dspin_a, (wide::vec{}));
            EXPECT_EQ(rigid.dspin_b, (wide::vec{}));
            // Each comes back at e times the speed it had.
            EXPECT_NEAR(a.v.x + rigid.dv_a.x, -speed * e / 1000.0, 1.0)
                << "e " << e << " speed " << speed;
            EXPECT_NEAR(b.v.x + rigid.dv_b.x, speed * e / 1000.0, 1.0);
        }
    }
}

TEST(wide_rigid_contact, a_glancing_hit_on_a_cube_turns_it_by_the_textbook_spin) {
    // A 100 body of 100 units a side, hit on its face a third of the way along by a small light
    // body moving square to the face.
    thing big{{}, {}, 1000, make_shape({box(-50, -50, -50, 100, 100, 100)}), {}};
    thing small{{3000, 0, 0}, {}, 100, make_shape({box(-5, -5, -5, 10, 10, 10)}, 5), {}};
    small.p.at = {-(55 * 256) + 100, 40 * 256, 0};
    const auto o = wide::touch(small.s, small.p, big.s, big.p);
    ASSERT_TRUE(o.hit);
    const auto r = wide::resolve(o, motion_of(small), motion_of(big), rigid_numbers(300, 0));
    ASSERT_GT(r.impulse, 0);
    // Cube: I = M L^2 / 6 about any axis through its middle. The small body's arm is along the
    // impulse (nothing turns it).
    const real ma = 100, mb = 1000, i_big = mb * (100 * 256.0L) * (100 * 256.0L) / 6;
    const v3 rb = minus(world_of(o.point), world_of(big.p.at));
    const v3 n = unit_of(o.normal);
    const v3 cb = cross(rb, n);
    const real k = 1 / ma + 1 / mb + dot(cb, cb) / i_big;
    const real j = 1.3L * 3000 / k;
    const v3 w = times(cross(rb, times(n, -j)), 1 / i_big); // the big body is struck by -J
    // The big body's spin in the body's axes (the identity attitude): the yaw is the other way.
    // (The impulse is along x and the arm along y: the turning is about z alone.)
    EXPECT_NEAR(static_cast<double>(r.dspin_b.x), 0.0, 1.0);
    EXPECT_NEAR(static_cast<double>(r.dspin_b.y), 0.0, 1.0);
    EXPECT_NEAR(static_cast<double>(-r.dspin_b.z / (w[2] * units_per_radian)), 1.0, 0.002);
    // A hit on the ahead side of a body, pushing it to the right, turns it to the right.
    EXPECT_GT(r.dspin_b.z, 0);
    // And the hit that goes through the middle gives no spin at all.
    small.p.at = {-(55 * 256) + 100, 0, 0};
    const auto m = wide::touch(small.s, small.p, big.s, big.p);
    const auto centred = wide::resolve(m, motion_of(small), motion_of(big), rigid_numbers(300, 0));
    EXPECT_EQ(centred.dspin_b, (wide::vec{}));
}

TEST(wide_rigid_contact, a_bump_with_no_spin_allowed_is_one_of_bodies_that_do_not_turn) {
    thing rod{{}, {}, 3200, make_shape({box(-20, -500, -20, 40, 1000, 40)}, 500), {}};
    thing hitter{{4000, 0, 0}, {}, 512, make_shape({box(-10, -10, -10, 20, 20, 20)}, 10), {}};
    hitter.p.at = {-(30 * 256) + 64, 450 * 256, 0};
    const auto o = wide::touch(hitter.s, hitter.p, rod.s, rod.p);
    const auto r = wide::resolve(o, motion_of(hitter), motion_of(rod), rigid_numbers(300, 0, 0));
    EXPECT_EQ(r.dspin_a, (wide::vec{}));
    EXPECT_EQ(r.dspin_b, (wide::vec{}));
    // The straight-line impulse: (1.3 * 4000) * 512 * 3200 / 3712.
    EXPECT_NEAR(static_cast<double>(r.impulse), 1.3 * 4000 * 512 * 3200 / 3712.0, 2.0);
}

TEST(wide_rigid_contact, a_body_spinning_into_a_wall_is_bumped_by_its_spin) {
    // A rod turning about its middle, its tip against a wall: not moving, but the tip is.
    thing rod{
        {}, {0, 0, 160 << 16}, 1000, make_shape({box(-20, -500, -20, 40, 1000, 40)}, 500), {}};
    thing wall{{}, {}, 65535, make_shape({box(-50, 400, -2000, 100, 1600, 4000)}, 2000), {}};
    wall.p.at = {(20 + 50) * 256 - 128, 0, 0}; // (it reaches the rod's last 100 units only)
    const auto o = wide::touch(rod.s, rod.p, wall.s, wall.p);
    ASSERT_TRUE(o.hit);
    auto flat = rigid_numbers(300, 100, 160u << 16);
    flat.rigid = false;
    const auto old = wide::resolve(o, motion_of(rod), motion_of(wall), flat);
    EXPECT_EQ(old.impulse, 0) << "(the scaled kick takes no notice of the spin)";
    const auto r = wide::resolve(o, motion_of(rod), motion_of(wall), rigid_numbers(300, 100));
    EXPECT_GT(r.impulse, 0);
    // The speed of the point touched is the spin times its arm (450 units, about 0.0153 rad a
    // frame): about 1767 fine units a frame.
    EXPECT_GT(r.closing, 1700);
    EXPECT_LT(r.closing, 1830);
    // The bump takes the spin off the rod (it was turning one way: the change is the other).
    EXPECT_LT(r.dspin_a.z, 0);
    // The rod is pushed back and the wall barely moves.
    EXPECT_NE(r.dv_a, (wide::vec{}));
    EXPECT_LE(std::abs(r.dv_b.x) + std::abs(r.dv_b.y) + std::abs(r.dv_b.z), 20);
}

namespace {

/// What a random bump left: the worst of each law, and how many bumps counted.
struct audit {
    int bumps = 0, capped = 0;  ///< bumps counted; of them, the ones the cap held
    real worst_momentum = 0;    ///< over the allowed (ma + mb) / 2, 1.0 is at the limit
    real worst_angular = 0;     ///< over its tolerance
    real worst_energy_gain = 0; ///< energy made over its tolerance
    real worst_conserving = 0;  ///< at e = 1 with no friction: the energy change over its tolerance
    real worst_mirror = 0;      ///< any difference in the mirror result (0: exact)
    real worst_raised = 0;      ///< a capped bump: how far the turn is from one raised inertia
    real worst_cap = 0;         ///< a capped bump: the largest turn over the cap (1.0 at the cap)
    real least_cap = 1e9;       ///< a capped bump: the largest turn of a held body over the cap
};

/// A random body of a bump: a shape from a short list (a cube, a rod, a hull with a wing that puts
/// its centre of mass off the origin), a mass up to 65535, an attitude, a velocity and a spin.
thing random_thing(rng& g, std::span<const wide::shape> shapes, int max_mass, int max_speed,
                   i64 max_spin) {
    thing t;
    t.s = shapes[static_cast<std::size_t>(g.between(0, static_cast<i64>(shapes.size()) - 1))];
    t.mass = static_cast<int>(g.between(1, max_mass));
    const auto heading = static_cast<std::uint32_t>(g.next());
    const auto pitch = static_cast<std::uint32_t>(g.next());
    const auto roll = static_cast<std::uint32_t>(g.next());
    t.p.facing = wide::from_angles(heading, pitch >> 2, roll);
    t.p.at = {static_cast<std::int32_t>(g.between(-30000, 30000)),
              static_cast<std::int32_t>(g.between(-30000, 30000)),
              static_cast<std::int32_t>(g.between(-30000, 30000))};
    t.v = {static_cast<std::int32_t>(g.between(-max_speed, max_speed)),
           static_cast<std::int32_t>(g.between(-max_speed, max_speed)),
           static_cast<std::int32_t>(g.between(-max_speed, max_speed))};
    t.spin = {static_cast<std::int32_t>(g.between(-max_spin, max_spin)),
              static_cast<std::int32_t>(g.between(-max_spin, max_spin)),
              static_cast<std::int32_t>(g.between(-max_spin, max_spin))};
    return t;
}

std::vector<wide::shape> random_shapes() {
    return {make_shape({box(-50, -50, -50, 100, 100, 100)}),
            make_shape({box(-20, -200, -20, 40, 400, 40)}, 200),
            make_shape({box(-30, -150, -10, 60, 300, 20), box(30, -40, -10, 120, 80, 20)}, 150),
            make_shape({box(-100, -20, -20, 200, 40, 40)}, 100)};
}

/// `count` random bumps with the numbers given, each checked against the laws.
audit run_random_bumps(std::uint64_t seed, int count, bool conserving, int max_mass = 65535,
                       wide::angle cap = 0x7FFF0000u) {
    audit out;
    rng g(seed);
    const auto shapes = random_shapes();
    // (Pairs are drawn until `count` of them are bumps that close.)
    for (int trial = 0; out.bumps < count && trial < count * 60; ++trial) {
        const thing a = random_thing(g, shapes, max_mass, 20000, 3000000);
        const thing b = random_thing(g, shapes, max_mass, 20000, 3000000);
        const auto o = wide::touch(a.s, a.p, b.s, b.p);
        if (!o.hit)
            continue;
        const int e = conserving ? 1000 : static_cast<int>(g.between(0, 1000));
        const int friction = conserving ? 0 : static_cast<int>(g.between(0, 1000));
        const auto n = rigid_numbers(e, friction, cap);
        const auto r = wide::resolve(o, motion_of(a), motion_of(b), n);
        if (r.impulse <= 0)
            continue;
        // A bump the cap holds is one whose free answer (the same bump with the largest cap) turns
        // a body by more than the cap: its turn is that of a body with a raised inertia, and the
        // laws of it are not those of the free bump.
        const auto most_of = [](const wide::vec& d) {
            return std::max({std::abs(static_cast<i64>(d.x)), std::abs(static_cast<i64>(d.y)),
                             std::abs(static_cast<i64>(d.z))});
        };
        const auto free_bump =
            wide::resolve(o, motion_of(a), motion_of(b), rigid_numbers(e, friction));
        // (A turn within a part in 2000 of the cap is a held one: the answer with the largest cap
        // is itself fitted to that cap when the free bump turns past it.)
        const i64 near_cap = static_cast<i64>(cap) - (static_cast<i64>(cap) >> 11);
        const bool held_a = most_of(free_bump.dspin_a) > static_cast<i64>(cap) ||
                            most_of(r.dspin_a) >= near_cap,
                   held_b = most_of(free_bump.dspin_b) > static_cast<i64>(cap) ||
                            most_of(r.dspin_b) >= near_cap;
        const bool held = held_a || held_b;
        ++out.bumps;
        out.capped += held ? 1 : 0;
        // (A body's spin is held to 2^31 in the world: a bump that would take a body past it is
        // not one the laws are asked of, the sum of the spins does not fit the test's integers.)
        const auto fits = [](const thing& t, const wide::vec& d) {
            return std::abs(static_cast<i64>(t.spin.x) + d.x) < (i64{1} << 31) &&
                   std::abs(static_cast<i64>(t.spin.y) + d.y) < (i64{1} << 31) &&
                   std::abs(static_cast<i64>(t.spin.z) + d.z) < (i64{1} << 31);
        };
        if (!fits(a, r.dspin_a) || !fits(b, r.dspin_b))
            continue;
        const thing a2 = after(a, r.dv_a, r.dspin_a), b2 = after(b, r.dv_b, r.dspin_b);
        // What a held body's old spin is worth in energy that its raised inertia counts and its
        // real one does not (the energy a bump may give back when it slows that spin).
        real raised_spin_energy = 0;
        if (held) {
            // No turn is past the cap, one held body of the bump turns by about the cap (by the cap
            // to a part in 2^10 when there is no friction), and the three axes of each held body
            // turn as one inertia raised in proportion: each axis' change of angular momentum is
            // the same share of the impulse's moment about the centre of mass.
            real most_held = 0;
            for (const auto& d : {r.dspin_a, r.dspin_b})
                out.worst_cap = std::max<real>(out.worst_cap, static_cast<real>(most_of(d)) /
                                                                  static_cast<real>(cap));
            for (const auto* side : {&a, &b}) {
                const bool first = side == &a;
                if (!(first ? held_a : held_b))
                    continue;
                const auto& dv = first ? r.dv_a : r.dv_b;
                const auto& dspin = first ? r.dspin_a : r.dspin_b;
                most_held =
                    std::max(most_held, static_cast<real>(most_of(dspin)) / static_cast<real>(cap));
                const v3 arm = minus(world_of(o.point), centre_of(*side));
                const v3 moment_world = cross(arm, times(world_of(dv), side->mass));
                // The moment in the body's axes (the columns of the attitude are the axes).
                const v3 m_body = {dot(moment_world, column(side->p.facing, 0)),
                                   dot(moment_world, column(side->p.facing, 1)),
                                   dot(moment_world, column(side->p.facing, 2))};
                const v3 w = omega_body(dspin);
                const v3 w0 = omega_body(side->spin);
                const real k2[3] = {static_cast<real>(side->s.gyration2.x),
                                    static_cast<real>(side->s.gyration2.y),
                                    static_cast<real>(side->s.gyration2.z)};
                std::size_t top = 0;
                for (std::size_t k = 1; k < 3; ++k)
                    top = std::fabs(m_body[k]) > std::fabs(m_body[top]) ? k : top;
                const real raise = w[top] * side->mass * k2[top] / m_body[top];
                const real size = std::sqrt(dot(m_body, m_body));
                const real arm_size = std::sqrt(dot(arm, arm));
                // (The impulse is known to the rounding of the velocity change: half a mass.)
                const real slack = 0.03L * std::fabs(raise) * size + 1.8L * side->mass * arm_size;
                for (std::size_t k = 0; k < 3; ++k) {
                    const real tolerance = slack + 2 * side->mass * k2[k] / units_per_radian;
                    out.worst_raised = std::max(
                        out.worst_raised,
                        std::fabs(w[k] * side->mass * k2[k] - raise * m_body[k]) / tolerance);
                    // The raised inertia is the real one over `raise`: its extra share of the old
                    // spin's energy.
                    if (raise > 0.0L)
                        raised_spin_energy +=
                            0.5L * side->mass * k2[k] * (1 / raise - 1) * w0[k] * w0[k];
                }
                out.worst_raised = std::max(
                    out.worst_raised, raise > 1 + slack / std::max<real>(size, 1) ? 2.0L : 0.0L);
            }
            out.least_cap = std::min(out.least_cap, most_held);
        }

        // Linear momentum: each of the two velocity changes is rounded to the nearest, so that the
        // momentum is out by at most half of each mass on an axis.
        const real half = (static_cast<real>(a.mass) + b.mass) / 2;
        const v3 p0 = plus(times(world_of(a.v), a.mass), times(world_of(b.v), b.mass));
        const v3 p1 = plus(times(world_of(a2.v), a2.mass), times(world_of(b2.v), b2.mass));
        for (int k = 0; k < 3; ++k)
            out.worst_momentum = std::max(out.worst_momentum, std::fabs(p1[k] - p0[k]) / half);

        // Angular momentum about the world's origin: the rounding of the velocity changes at the
        // distance of each centre of mass, and of the spin changes at the inertia of each body
        // (half a unit of spin), with the arms' own rounding (a 64th of a fine unit of each).
        const v3 l0 = plus(angular_momentum(a), angular_momentum(b));
        const v3 l1 = plus(angular_momentum(a2), angular_momentum(b2));
        const real reach_a = std::sqrt(dot(centre_of(a), centre_of(a))),
                   reach_b = std::sqrt(dot(centre_of(b), centre_of(b)));
        const real top_a = std::max({a.s.gyration2.x, a.s.gyration2.y, a.s.gyration2.z}),
                   top_b = std::max({b.s.gyration2.x, b.s.gyration2.y, b.s.gyration2.z});
        // (An arm is a whole number of fine units and the library turns the centre of mass term by
        // term, so that the two bodies' arms may be a unit and a half each off the reckoning here
        // (3 units of arm at the impulse); the change of spin takes the arm to a 64th and the
        // normal to a part in 10^9: 0.05 of the impulse.)
        const real tolerance_l = 0.87L * (a.mass * reach_a + b.mass * reach_b) +
                                 0.87L * (a.mass * top_a + b.mass * top_b) / units_per_radian +
                                 3.05L * r.impulse + 1;
        real worst = 0;
        for (int k = 0; k < 3; ++k)
            worst = std::max(worst, std::fabs(l1[k] - l0[k]) / tolerance_l);
        if (!held)
            out.worst_angular = std::max(out.worst_angular, worst);

        // Energy: none made beyond the rounding of the velocity changes (each is half a unit off on
        // an axis: a change of energy of the body's momentum times half a unit) and of the spin
        // changes.
        const real e0 =
            kinetic_linear(a) + kinetic_linear(b) + kinetic_turning(a) + kinetic_turning(b);
        const real e1 =
            kinetic_linear(a2) + kinetic_linear(b2) + kinetic_turning(a2) + kinetic_turning(b2);
        const real speed_a = std::sqrt(dot(world_of(a2.v), world_of(a2.v))),
                   speed_b = std::sqrt(dot(world_of(b2.v), world_of(b2.v)));
        const real spin_a = std::sqrt(dot(omega_body(a2.spin), omega_body(a2.spin))),
                   spin_b = std::sqrt(dot(omega_body(b2.spin), omega_body(b2.spin)));
        const real tolerance_e =
            0.87L * (a.mass * (speed_a + 1) + b.mass * (speed_b + 1)) +
            // (The contact points' speeds are rounded to a fine unit a frame: an impulse out by a
            // unit of speed times the reduced mass, at the closing speed.)
            1.8L * std::min(a.mass, b.mass) * r.closing +
            0.87L * (a.mass * top_a * spin_a + b.mass * top_b * spin_b) / units_per_radian + 1;
        // (A held bump gives back at most what the raised inertia counts in the old spin.)
        out.worst_energy_gain =
            std::max(out.worst_energy_gain, (e1 - e0) / (tolerance_e + 1.05L * raised_spin_energy));
        if (conserving && !held)
            out.worst_conserving = std::max(out.worst_conserving, std::fabs(e1 - e0) / tolerance_e);

        // The mirror: the same bump with the bodies the other way round.
        wide::overlap flipped = o;
        flipped.normal = {-o.normal.x, -o.normal.y, -o.normal.z};
        std::swap(flipped.box_a, flipped.box_b);
        const auto m = wide::resolve(flipped, motion_of(b), motion_of(a), n);
        const bool same = m.dv_a == r.dv_b && m.dv_b == r.dv_a && m.dspin_a == r.dspin_b &&
                          m.dspin_b == r.dspin_a && m.impulse == r.impulse &&
                          m.closing == r.closing && m.scrape == r.scrape && m.push_a == r.push_b &&
                          m.push_b == r.push_a;
        out.worst_mirror = std::max<real>(out.worst_mirror, same ? 0 : 1);
    }
    return out;
}

} // namespace

TEST(wide_rigid_contact, over_20000_random_bumps_momentum_is_kept_to_the_rounding) {
    const auto a = run_random_bumps(0x5EED0001, 20000, false);
    EXPECT_EQ(a.bumps, 20000);
    EXPECT_LE(a.worst_momentum, 1.0L + 1e-9L) << "(half of each mass on an axis at the most)";
}

TEST(wide_rigid_contact, over_20000_random_bumps_angular_momentum_is_kept_to_the_rounding) {
    const auto a = run_random_bumps(0x5EED0002, 20000, false);
    EXPECT_EQ(a.bumps, 20000);
    EXPECT_LE(a.worst_angular, 1.0L);
}

TEST(wide_rigid_contact, over_20000_random_bumps_no_energy_is_made_even_at_the_highest_numbers) {
    // Restitution up to 1000, friction up to 1000, the largest spin cap, masses to 65535.
    const auto a = run_random_bumps(0x5EED0003, 20000, false);
    EXPECT_EQ(a.bumps, 20000);
    EXPECT_LE(a.worst_energy_gain, 1.0L) << "(no more than the rounding of the changes)";
    // With light bodies too (masses to 1000: the largest changes of velocity).
    const auto light = run_random_bumps(0x5EED0004, 20000, false, 1000);
    EXPECT_EQ(light.bumps, 20000);
    EXPECT_LE(light.worst_energy_gain, 1.0L);
}

TEST(wide_rigid_contact, a_bump_of_restitution_one_without_friction_keeps_the_total_energy) {
    const auto a = run_random_bumps(0x5EED0005, 20000, true);
    EXPECT_EQ(a.bumps, 20000);
    EXPECT_LE(a.worst_conserving, 1.0L) << "(kept to the rounding of the changes, up or down)";
}

TEST(wide_rigid_contact, swapping_the_two_bodies_gives_the_mirror_result_exactly) {
    const auto a = run_random_bumps(0x5EED0006, 20000, false);
    EXPECT_EQ(a.bumps, 20000);
    EXPECT_EQ(a.worst_mirror, 0);
}

TEST(wide_rigid_contact, with_the_real_cap_a_held_bump_keeps_every_law_that_holds_for_it) {
    // The pack's cap of 160 (16-bit units): many bumps are held. A held body turns by the cap and
    // no more, as one whose inertia is raised in proportion on every axis; momentum is kept, no
    // energy is made, and swapping the bodies gives the mirror result. The free bumps among them
    // keep angular momentum as before.
    const wide::angle cap = 160u << 16;
    const auto a = run_random_bumps(0x5EED0007, 4000, false, 65535, cap);
    EXPECT_EQ(a.bumps, 4000);
    EXPECT_GT(a.capped, 2000) << "(the cap holds a good part of the bumps)";
    EXPECT_LE(a.worst_cap, 1.0L) << "(no turn is past the cap)";
    EXPECT_GE(a.least_cap, 0.8L) << "(a held bump turns a body by about the cap)";
    EXPECT_LE(a.worst_raised, 1.0L) << "(the three axes turn as one raised inertia)";
    EXPECT_LE(a.worst_momentum, 1.0L + 1e-9L);
    EXPECT_LE(a.worst_angular, 1.0L);
    EXPECT_LE(a.worst_energy_gain, 1.0L);
    EXPECT_EQ(a.worst_mirror, 0);
    const auto light = run_random_bumps(0x5EED0008, 4000, false, 1000, cap);
    EXPECT_GT(light.capped, 2000);
    EXPECT_LE(light.worst_cap, 1.0L);
    EXPECT_LE(light.worst_raised, 1.0L);
    EXPECT_LE(light.worst_energy_gain, 1.0L);
    EXPECT_EQ(light.worst_mirror, 0);
    // With restitution 1 and no friction the energy is kept for the free bumps, and never made for
    // the held ones.
    const auto kept = run_random_bumps(0x5EED0009, 4000, true, 65535, cap);
    EXPECT_LE(kept.worst_conserving, 1.0L);
    EXPECT_GE(kept.least_cap, 0.999L) << "(with no friction a held body turns by the cap)";
    EXPECT_LE(kept.worst_energy_gain, 1.0L);
}

TEST(wide_rigid_contact, the_extremes_of_mass_speed_spin_and_size_come_out_as_the_exact_answer) {
    // The biggest and smallest masses, the largest speeds (held to 2^24 on an axis) and spins
    // (2^31), boxes the size of the int16 box list allows (the arms reach 2^23 and more): the
    // answer is the exact one to 2 per cent (the arms' rounding), which no overflow would leave.
    const auto big = make_shape({box(-32000, -32000, -32000, 32000, 32000, 32000)}, 100);
    const auto small = make_shape({box(0, 0, 0, 1, 1, 1)}, 1);
    const auto rod = make_shape({box(-30000, -20, -20, 60000, 40, 40)}, 100);
    const std::array<wide::shape, 3> shapes{big, small, rod};
    const std::array<int, 2> masses{1, 65535};
    int tried = 0, held_tried = 0;
    for (const auto& sa : shapes)
        for (const auto& sb : shapes)
            for (const int ma : masses)
                for (const int mb : masses)
                    for (const int speed : {1000, 1 << 24, -(1 << 24)}) {
                        thing a{{speed, speed / 3, -speed / 5}, {}, ma, sa, {}};
                        thing b{{-speed / 2, 0, speed / 7}, {}, mb, sb, {}};
                        a.spin = {2147483647, -2147483647, 2147483000};
                        b.spin = {-1000000000, 1000000000, 7};
                        a.p.facing = wide::from_angles(0x12345678u, 0x01234567u, 0x7654321u);
                        b.p.at = {1000, 1500, 1200};
                        a.p.at = {1060, 1540, 1220};
                        const auto o = wide::touch(a.s, a.p, b.s, b.p);
                        if (!o.hit)
                            continue;
                        const auto n = rigid_numbers(1000, 0);
                        const auto r = wide::resolve(o, motion_of(a), motion_of(b), n);
                        if (r.impulse <= 0)
                            continue;
                        // (A turn the cap holds is a bump of a raised inertia, not the free one:
                        // its answer is that the contact points part at the speed they closed at,
                        // whatever the turn, to the rounding of the arms.)
                        if (std::max({std::abs(static_cast<i64>(r.dspin_a.x)),
                                      std::abs(static_cast<i64>(r.dspin_a.y)),
                                      std::abs(static_cast<i64>(r.dspin_a.z)),
                                      std::abs(static_cast<i64>(r.dspin_b.x)),
                                      std::abs(static_cast<i64>(r.dspin_b.y)),
                                      std::abs(static_cast<i64>(r.dspin_b.z))}) >
                            i64{0x7FFF0000} - (i64{0x7FFF0000} >> 10)) {
                            const auto point_of = [&](const thing& t, const wide::vec& dv,
                                                      const wide::vec& dspin) {
                                // (The spin is summed in long doubles: the test's own spins are
                                // at the top of 32 bits.)
                                const v3 arm = minus(world_of(o.point), centre_of(t));
                                const v3 held_v =
                                    world_of({std::clamp(t.v.x, -(1 << 24), 1 << 24),
                                              std::clamp(t.v.y, -(1 << 24), 1 << 24),
                                              std::clamp(t.v.z, -(1 << 24), 1 << 24)});
                                const v3 total = {
                                    (static_cast<real>(t.spin.x) + dspin.x) / units_per_radian,
                                    (static_cast<real>(t.spin.y) + dspin.y) / units_per_radian,
                                    -(static_cast<real>(t.spin.z) + dspin.z) / units_per_radian};
                                return plus(plus(held_v, world_of(dv)),
                                            cross(rotated(t.p.facing, total), arm));
                            };
                            const v3 nn = unit_of(o.normal);
                            const real before =
                                dot(minus(point_of(a, {}, {}), point_of(b, {}, {})), nn);
                            const real apart = dot(minus(point_of(a, r.dv_a, r.dspin_a),
                                                         point_of(b, r.dv_b, r.dspin_b)),
                                                   nn);
                            if (before < 0) {
                                ++held_tried;
                                EXPECT_NEAR(static_cast<double>(apart / -before), 1.0, 2e-2)
                                    << "masses " << ma << ", " << mb << " speed " << speed;
                            }
                            continue;
                        }
                        ++tried;
                        // The answer in long doubles, from the same arms and the same inertias.
                        // (The arms are whole fine units, the turned centre of mass rounded term by
                        // term: a body of one unit has arms of about 150, so an arm is out by up to
                        // a part in 150 and the answer by under 2 per cent; an overflow is out by
                        // far more.)
                        const auto side = [&](const thing& t, v3& arm, v3& rel_v) {
                            arm = minus(world_of(o.point), centre_of(t));
                            const v3 w =
                                rotated(t.p.facing, {omega_body(t.spin)[0], omega_body(t.spin)[1],
                                                     omega_body(t.spin)[2]});
                            rel_v = plus(world_of({std::clamp(t.v.x, -(1 << 24), 1 << 24),
                                                   std::clamp(t.v.y, -(1 << 24), 1 << 24),
                                                   std::clamp(t.v.z, -(1 << 24), 1 << 24)}),
                                         cross(w, arm));
                        };
                        v3 ra, rb, va, vb;
                        side(a, ra, va), side(b, rb, vb);
                        const v3 nn = unit_of(o.normal);
                        const real closing = -dot(minus(va, vb), nn);
                        if (closing <= 0)
                            continue;
                        const auto give = [&](const thing& t, const v3& arm) {
                            // c = arm x n in the body's axes.
                            const v3 c = cross(arm, nn);
                            const v3 cb = {dot(c, column(t.p.facing, 0)),
                                           dot(c, column(t.p.facing, 1)),
                                           dot(c, column(t.p.facing, 2))};
                            return (1 + cb[0] * cb[0] / t.s.gyration2.x +
                                    cb[1] * cb[1] / t.s.gyration2.y +
                                    cb[2] * cb[2] / t.s.gyration2.z) /
                                   t.mass;
                        };
                        const real k = give(a, ra) + give(b, rb);
                        const real j = 2 * closing / k;
                        EXPECT_NEAR(static_cast<double>(r.impulse / j), 1.0, 2e-2)
                            << "masses " << ma << ", " << mb << " speed " << speed;
                        // The velocity change of the lighter body is J over its mass (to rounding).
                        const real dva = std::sqrt(static_cast<real>(r.dv_a.x) * r.dv_a.x +
                                                   static_cast<real>(r.dv_a.y) * r.dv_a.y +
                                                   static_cast<real>(r.dv_a.z) * r.dv_a.z);
                        EXPECT_NEAR(static_cast<double>(dva), static_cast<double>(j / ma),
                                    static_cast<double>(2 + j / ma * 2e-2));
                    }
    EXPECT_GT(tried, 3) << "(the cases were bumps)";
    EXPECT_GT(held_tried, 10) << "(and the ones the cap holds were bumps)";
}

TEST(wide_rigid_contact, friction_takes_energy_and_the_tangent_speed_never_reverses) {
    // A cube slides across a flat wall while it also closes on it: with friction the sliding is
    // slower after the bump but not reversed, and with more friction not slower still than stopped.
    thing wall{{}, {}, 65535, make_shape({box(-50, -2000, -2000, 100, 4000, 4000)}, 2000), {}};
    wall.p.at = {(5 + 50) * 256 - 40, 0, 0};
    thing cube{{3000, 5000, 0}, {}, 500, make_shape({box(-5, -5, -5, 10, 10, 10)}, 5), {}};
    cube.p.at = {0, 0, 0};
    const auto o = wide::touch(cube.s, cube.p, wall.s, wall.p);
    ASSERT_TRUE(o.hit);
    std::int32_t last = 5000;
    for (const int friction : {0, 100, 500, 1000}) {
        const auto r =
            wide::resolve(o, motion_of(cube), motion_of(wall), rigid_numbers(300, friction));
        const auto a2 = after(cube, r.dv_a, r.dspin_a);
        EXPECT_GE(a2.v.y, 0) << "friction " << friction;
        EXPECT_LE(a2.v.y, last) << "friction " << friction;
        last = a2.v.y;
    }
}

namespace {

/// How fast the contact point `point` of the body `t` moves along `n` once the body has `dv` and
/// `dspin` added: its velocity plus its turning crossed with the arm from the centre of mass (fine
/// units a frame).
real normal_speed_of_point(const thing& t, const wide::vec& dv, const wide::vec& dspin,
                           const v3& point, const v3& n) {
    const thing t2 = after(t, dv, dspin);
    const v3 w = rotated(t2.p.facing, omega_body(t2.spin));
    const v3 arm = minus(point, centre_of(t2));
    return dot(plus(world_of(t2.v), cross(w, arm)), n);
}

} // namespace

TEST(wide_rigid_contact, a_bump_the_cap_holds_still_gives_the_rebound_of_the_turn_it_allows) {
    // The same end-on hit on a rod as above but three times as fast: the free bump turns the rod by
    // 0.034 radians a frame, the cap (160 of 16-bit units, 0.0153 radians) holds it. The impulse is
    // then the one for the turn the rod is allowed (its inertia about the axis counted as raised
    // until it turns by the cap), so that the two contact points part at exactly e times the speed
    // they closed at: not the free bump's impulse with only part of its turn.
    thing rod{{}, {}, 3200, make_shape({box(-20, -500, -20, 40, 1000, 40)}, 500), {}};
    thing hitter{{12000, 0, 0}, {}, 512, make_shape({box(-10, -10, -10, 20, 20, 20)}, 10), {}};
    hitter.p.at = {-(30 * 256) + 64, 450 * 256, 0};
    const auto o = wide::touch(hitter.s, hitter.p, rod.s, rod.p);
    ASSERT_TRUE(o.hit);
    constexpr wide::angle cap = 160u << 16;
    const auto free_turn =
        wide::resolve(o, motion_of(hitter), motion_of(rod), rigid_numbers(300, 0));
    ASSERT_GT(std::abs(static_cast<i64>(free_turn.dspin_b.z)), 2 * static_cast<i64>(cap))
        << "(the case is one the cap holds)";
    const auto held =
        wide::resolve(o, motion_of(hitter), motion_of(rod), rigid_numbers(300, 0, cap));
    EXPECT_LE(std::abs(static_cast<i64>(held.dspin_b.z)), static_cast<i64>(cap));
    EXPECT_GE(std::abs(static_cast<i64>(held.dspin_b.z)), static_cast<i64>(cap) - (cap >> 10))
        << "(the turn is the cap, not less)";
    EXPECT_GT(held.impulse, free_turn.impulse) << "(a body that turns less pushes back harder)";
    // The rebound: the points part at 0.3 of the speed they closed at.
    const v3 point = world_of(o.point), n = unit_of(o.normal);
    const real before = normal_speed_of_point(hitter, {}, {}, point, n) -
                        normal_speed_of_point(rod, {}, {}, point, n);
    const real rebound = normal_speed_of_point(hitter, held.dv_a, held.dspin_a, point, n) -
                         normal_speed_of_point(rod, held.dv_b, held.dspin_b, point, n);
    ASSERT_LT(before, 0);
    EXPECT_NEAR(static_cast<double>(rebound / -before), 0.3, 0.003);
    // Linear momentum is kept and no energy is made.
    const auto a2 = after(hitter, held.dv_a, held.dspin_a);
    const auto b2 = after(rod, held.dv_b, held.dspin_b);
    EXPECT_NEAR(static_cast<double>(a2.mass * static_cast<real>(a2.v.x) +
                                    b2.mass * static_cast<real>(b2.v.x)),
                static_cast<double>(hitter.mass * static_cast<real>(hitter.v.x)), 4000.0);
    const real e0 = kinetic_linear(hitter) + kinetic_linear(rod);
    const real e1 =
        kinetic_linear(a2) + kinetic_linear(b2) + kinetic_turning(a2) + kinetic_turning(b2);
    EXPECT_LE(e1, e0);
}

namespace {

/// A still hitter against the end of a rod, and what the bump does when the rod is asked to turn
/// (about the yaw axis) by `yaw` units a frame, about its origin or its centre of mass.
struct asked_run {
    wide::response r;
    wide::overlap o;
};

asked_run bump_of_asked_turn(const thing& rod, int yaw, bool about_centre, bool rigid) {
    thing hitter{{}, {}, 512, make_shape({box(-10, -10, -10, 20, 20, 20)}, 10), {}};
    hitter.p.at = {-(30 * 256) + 64, 450 * 256, 0};
    asked_run out;
    out.o = wide::touch(hitter.s, hitter.p, rod.s, rod.p);
    auto b = motion_of(rod);
    b.asked = {0, 0, yaw};
    b.asked_about_centre = about_centre;
    auto n = rigid_numbers(300, 0);
    n.rigid = rigid;
    out.r = wide::resolve(out.o, motion_of(hitter), b, n);
    return out;
}

/// The same with the turn that swings the end into the hitter (one of the two ways about yaw).
asked_run swing_into_hitter(const thing& rod, int yaw, bool about_centre) {
    const auto one = bump_of_asked_turn(rod, yaw, about_centre, true);
    const auto other = bump_of_asked_turn(rod, -yaw, about_centre, true);
    return one.r.impulse >= other.r.impulse ? one : other;
}

} // namespace

TEST(wide_rigid_contact, a_turn_asked_of_a_body_carries_its_contact_point_into_the_other) {
    // A rod whose end is 450 units from its origin, asked to turn by the angle that moves a point
    // there 3000 fine units a frame.
    thing rod{{}, {}, 3200, make_shape({box(-20, -500, -20, 40, 1000, 40)}, 500), {}};
    const int yaw = static_cast<int>(3000.0L / (450 * 256) * units_per_radian);
    const auto still = bump_of_asked_turn(rod, 0, false, true);
    ASSERT_TRUE(still.o.hit);
    EXPECT_EQ(still.r.impulse, 0) << "(nothing closes without the turn)";
    const auto swung = swing_into_hitter(rod, yaw, false);
    ASSERT_TRUE(swung.o.hit);
    const real tail = static_cast<real>(swung.o.point.y) * yaw / units_per_radian;
    EXPECT_NEAR(static_cast<double>(std::abs(swung.r.closing)), static_cast<double>(std::abs(tail)),
                std::abs(static_cast<double>(tail)) * 0.02 + 2);
    EXPECT_GT(std::abs(swung.r.closing), 2000);
    EXPECT_GT(swung.r.impulse, 0);
    const auto again = swing_into_hitter(rod, yaw, false);
    EXPECT_EQ(again.r.impulse, swung.r.impulse);
    EXPECT_EQ(again.r.dv_a, swung.r.dv_a);
    // A bump that is not rigid reads nothing of the asked turn.
    EXPECT_EQ(bump_of_asked_turn(rod, yaw, false, false).r.impulse, 0);
    EXPECT_EQ(bump_of_asked_turn(rod, -yaw, false, false).r.impulse, 0);
}

TEST(wide_rigid_contact, the_asked_turn_pivots_about_the_origin_or_about_the_centre_of_mass) {
    // The rod's box lies from 300 to 500 units: its centre of mass is 400 from its origin.
    thing rod{{}, {}, 3200, make_shape({box(-20, 300, -20, 40, 200, 40)}, 500), {}};
    const int yaw = static_cast<int>(1000.0L / (90 * 256) * units_per_radian);
    const auto origin = swing_into_hitter(rod, yaw, false);
    const auto centre = swing_into_hitter(rod, yaw, true);
    ASSERT_TRUE(origin.o.hit);
    ASSERT_TRUE(centre.o.hit);
    const real arm = static_cast<real>(origin.o.point.y);
    EXPECT_NEAR(static_cast<double>(std::abs(origin.r.closing)),
                static_cast<double>(arm * yaw / units_per_radian), 30.0);
    EXPECT_NEAR(static_cast<double>(std::abs(centre.r.closing)),
                static_cast<double>((arm - 400 * 256) * yaw / units_per_radian), 30.0);
    EXPECT_GT(std::abs(origin.r.closing), std::abs(centre.r.closing) * 3);
}

TEST(wide_rigid_contact, a_spin_made_by_the_friction_test_stays_below_two_to_the_31) {
    // Two large bodies, one thin as a rod, with friction at the top of the pack's range and every
    // speed and spin near the end of what a body may hold: the spin that the normal impulse would
    // give a body of small radius of gyration, taken to test the sliding, is far past 2^31 and
    // is held there (before, the cross product that followed it overflowed 64 bits: undefined
    // behaviour that a sanitizer build reports, and an answer a few units off).
    thing cube{{1936886542, -1917250182, -62769977},
               {1208828709, 889794128, 325473686},
               51628,
               make_shape({box(-32000, -32000, -32000, 32000, 32000, 32000)}),
               {}};
    thing rod{{1785971410, 763464378, -1119908531},
              {-1762234670, 1061870810, -1548569044},
              58840,
              make_shape({box(-16000, -1, -1, 32000, 1, 1)}),
              {}};
    cube.p.at = {106964742, 97354197, -103681035};
    cube.p.facing = {521073718,  -928953057, 135830424, -809389359, -523218834,
                     -473341762, 475702168,  127317619, -954158886};
    rod.p.at = {101632836, 101632836, -101632836};
    rod.p.facing = {-612055122, 7848842,   882183897,  -649669655, -730412416,
                    -444239289, 596857917, -786992759, 421099192};
    const auto o = wide::touch(cube.s, cube.p, rod.s, rod.p);
    ASSERT_TRUE(o.hit);
    const auto n = rigid_numbers(509, 100);
    const auto r = wide::resolve(o, motion_of(cube), motion_of(rod), n);
    EXPECT_EQ(r.closing, 21056480);
    EXPECT_EQ(r.impulse, 649159130624);
    // The same bump with the bodies the other way about is the mirror of it.
    const auto o2 = wide::touch(rod.s, rod.p, cube.s, cube.p);
    ASSERT_TRUE(o2.hit);
    const auto m = wide::resolve(o2, motion_of(rod), motion_of(cube), n);
    EXPECT_EQ(m.impulse, r.impulse);
    EXPECT_EQ(m.dspin_a, r.dspin_b);
    EXPECT_EQ(m.dspin_b, r.dspin_a);
}
