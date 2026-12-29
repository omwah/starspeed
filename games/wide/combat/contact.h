#pragma once

#include "games/common/combat/hit_boxes.h"
#include "games/wide/combat/wide_math.h"

#include <cstdint>
#include <span>
#include <vector>

/// How two bodies of the wide world touch: where their boxes overlap, where a shot's path crosses a
/// body, and what a bump does to the two of them (a push apart, a change of velocity, a spin, the
/// damage). Whole numbers only, so that every compiler and machine comes out with the same numbers.
///
/// Lengths are in fine units (1/256 of the flat world's unit); velocities in fine units a frame;
/// angles as in `wide_math.h`. The ranges each function works within are stated with it; inside
/// them no sum or product overflows 64 bits. Everything is deterministic: no random numbers, and
/// ties go to the lower index.
namespace starspeed::games::combat::wide {

/// One solid box of a body's shape: its middle and its half extents in the body's own frame (x
/// right, y ahead, z up), in fine units. Meant for numbers within +-2^26.
struct box_local {
    vec centre, half;
    /// A box turned in the body's frame about its own middle (from the model's `yaw`, `pitch` and
    /// `roll`): `turn` is the attitude of its axes in the body's. Left at the identity and
    /// `turned` false for a box square to the body (all the original games' boxes), which takes
    /// every path it took before.
    mat turn = identity();
    bool turned = false;
};

/// A body's collision shape: boxes, and the numbers worked out from them.
struct shape {
    std::vector<box_local> boxes;
    std::int64_t bound = 0; ///< a sphere about the body's origin that holds every box
    std::int64_t thin = 0;  ///< the shortest side of the thinnest box (at least one unit, 256)
    std::int64_t gyration =
        0; ///< the radius of gyration of the boxes taken as solid, about any axis
    /// Where the centre of mass is, in the body's own frame (fine units). The boxes are taken as
    /// solid and of one density, so each weighs as its volume.
    vec centre_of_mass;
    /// The squared radius of gyration (fine units squared) about each of the body's own axes
    /// through the centre of mass: x, y, z. The same solid, equally dense boxes, the inertia of
    /// each box about its own middle plus the parallel-axis term for its distance from the centre
    /// of mass; each at least 1. The inertia tensor is taken as diagonal in the body's axes (the
    /// products of inertia are left out: boxes are the shape of a ship's hull, which is nearly
    /// symmetrical about its axes). Worked out once with the shape.
    vec64 gyration2{1, 1, 1};
    /// With `shape_parts`: what the boxes this shape holds weigh in all, and what all the model's
    /// boxes weigh (the same units; both 0 for a shape made without them), so that a body that has
    /// lost a box has `weight / weight_all` of its mass.
    std::uint64_t weight = 0, weight_all = 0;
};

/// How a shape's boxes weigh and which of them a body still has. `weighed`: each box weighs its
/// `hit_box::mass` if any box of the list gives one (a box that gives none weighs nothing), else
/// its volume; the default is a weight of each box's volume. `lost`: bit `i` set for box `i` of the
/// list that the body has lost: the shape holds the others (its boxes are in the list's order
/// without the lost ones), and its centre of mass and inertia are those of what is left. Bits for
/// boxes the list does not have are ignored; a list with every box lost is one with the first
/// kept.
struct shape_parts {
    bool weighed = false;
    std::uint64_t lost = 0;
    /// Each number of every box (corner and size) is this many units: a body larger than 16-bit
    /// boxes reach holds them in 16, 32 or more units. 1 (a unit): as the flat world's. The
    /// boxes' middle and reach then stay within 2^26 fine units while no corner or far side is
    /// beyond 262,144 units; the caller keeps to that (`scenery_spec::hull_unit` does).
    std::int32_t unit = 1;
    bool special() const { return weighed || lost != 0; }
};

/// The shape of a model's `boxes` (the flat world's lists, whole units, `x y z` the corner and
/// `dx dy dz` the size), each box widened to fine units. With no boxes, one cube of half side
/// `radius` units about the origin. Of a list of more than 64 boxes all are solid, and the first 64
/// give the weight, the middle and the gyration (which a body of scenery, never moved by a bump,
/// has no use for).
shape shape_of(std::span<const hit_box> boxes, std::int32_t radius);
/// The same with the weights and the lost boxes of `parts`.
shape shape_of(std::span<const hit_box> boxes, std::int32_t radius, const shape_parts& parts);

/// Where a body is and how it faces: a position in fine units and the attitude of `wide_math.h`.
struct pose {
    vec at;
    mat facing = identity();
};

/// A box as the contact maths sees it at a pose: for a turned box, an unturned one about the
/// origin (`centre` 0) at a pose whose position is the box's middle in the world and whose
/// facing is the body's turned by the box's own turn; any other box and pose unchanged. The
/// middle is cut to 32 bits (it is within 2^27 of the body's position, which stays inside
/// +-2^30 in the games that use turned boxes). Exact: `world middle = at + facing * centre` is
/// worked out as for any box, and the axes are the product of two Q30 matrices (each entry
/// within 1 of the true product). A pair with a turned box is symmetrical in the two bodies only to
/// the rounding of the turn (a unit of depth, about 2^-20 of the normal); a pair without one is
/// as before.
struct placed_box {
    box_local box;
    pose at;
};

/// `box` of a body at `p` as `placed_box` says.
placed_box placed(const box_local& box, const pose& p);

/// Two boxes seen to overlap, or not. `normal` is a unit vector (Q30) along the way to push `a` out
/// of `b`, that is from `b` toward `a`; `depth` is how far in (fine units, 1 or more when `hit`);
/// `point` is a place on the contact (in the world, fine units).
struct overlap {
    bool hit = false;
    std::int64_t depth = 0;
    vec normal;
    vec point;
    int box_a = -1, box_b = -1;
};

/// Do the box `a` (at pose `pa`) and the box `b` overlap? Tests all fifteen separating axes in
/// 64-bit whole numbers (the method of Gottschalk, with 1 added to every entry of the absolute
/// rotation so that rounding never makes a touching pair look apart; axes of two nearly parallel
/// edges are left out as that method does). When they overlap, the axis of least depth gives
/// `normal` and `depth` (a cross axis wins only if it is more than 1 fine unit shallower than every
/// face axis). Range: the boxes' numbers within +-2^26, the attitudes rotation matrices, bodies'
/// positions anywhere in 32 bits.
overlap sat(const box_local& a, const pose& pa, const box_local& b, const pose& pb);

/// The deepest overlap over all pairs of boxes of `a` and `b` (the first of equal depth), with the
/// indices of the two boxes; no hit if the bounding spheres are apart. Where one face lies flat on
/// the other, `point` is the middle of the stretch where the two faces overlap and of the two
/// deepest planes, so that it is the same whichever body is `a`; a corner or an edge keeps its
/// place, held within the reference face's extents.
overlap touch(const shape& a, const pose& pa, const shape& b, const pose& pb);

/// Where a segment first meets a body: `t` is how far along the segment, in 65536ths
/// of the segment (0 to 65536), `box` the box struck, `normal` (Q30, world) the outward direction
/// of the face crossed. A segment that starts inside a box hits at 0, with the normal against its
/// direction. The segment is thickened by `radius` (fine units, at least 0) on every side.
struct sweep_hit {
    bool hit = false;
    std::uint32_t t = 0;
    int box = -1;
    vec normal;
};

/// The slab test of the segment `from` to `to` (world, fine units) against every box of `s` at pose
/// `p`; the earliest hit, the first box of equal times. Range: points and the pose's position in
/// 32 bits, the boxes within +-2^26, `radius` within 2^26.
sweep_hit segment(const vec& from, const vec& to, std::int32_t radius, const shape& s,
                  const pose& p);

/// How many parts to cut a frame into so that no body goes through another: the least number
/// that keeps a step to half of `thin`, which is `2 * relative_travel / thin` rounded up, held
/// within 1 to `most`. A `thin` of 0 or less gives `most`.
int substeps(std::int64_t relative_travel, std::int64_t thin, int most);

/// The arc the farthest point of a body (at distance `bound` from its origin, fine units) travels
/// in a frame that turns it by `per_frame` (a signed turn of 2^32 to the turn, about any one
/// axis), rounded up, in fine units. Add it to the linear travel of the two bodies for the
/// `relative_travel` of `substeps`. `bound` is held within 0 to 2^30.
std::int64_t tip_travel(angle per_frame, std::int64_t bound);

/// A cheap sphere test before `touch`: whether the bounding spheres of the two shapes (at the two
/// poses) are within `margin` fine units (0 to 2^28) of touching. False means the shapes cannot
/// touch; true means only that they might.
bool is_near(const shape& a, const pose& pa, const shape& b, const pose& pb, std::int64_t margin);

/// A body as the contact sees it. `velocity` is in fine units a frame (world axes); `spin` is a
/// turn a frame in the body's own axes (x pitch, y roll, z yaw, as `turned` takes them); `mass` is
/// 1 to 65535; `gyration` is the radius of gyration in fine units (at least 1, at most 2^26).
struct motion {
    vec velocity;
    vec spin;
    /// For the rigid bump: the turn the body is asked to make this frame (as `spin`: pitch, roll,
    /// yaw, in units of 2^32 to the turn a frame), which carries it about `asked_pivot` whatever
    /// the bump does (a kinematic term of the contact point's velocity: the body is as heavy as
    /// it needs to be to keep it). `asked_about_centre`: the pivot is the centre of mass, not
    /// the origin of the body.
    vec asked;
    bool asked_about_centre = false;
    std::int32_t mass = 1;
    std::int64_t gyration = 1;
    pose where;
    /// For the rigid bump (`contact_numbers::rigid`): the centre of mass in the body's frame and
    /// the squared radii of gyration about its axes through it (a shape's `centre_of_mass` and
    /// `gyration2`). A `gyration2` with an entry of 0 or less is not given: the isotropic
    /// `gyration` squared is used about every axis, and the centre of mass is the origin.
    vec centre_of_mass;
    vec64 gyration2;
};

/// The numbers of a bump, all of them pack data. Restitution, friction and spin scale are per
/// mille. `spin_cap` is the most a bump may turn a body about one axis, in units of 2^32 to the
/// turn a frame (the units of `motion::spin`; at most 2^31 - 1); 0 means a bump gives no spin.
/// `scrape_speed` is the sliding speed (fine units a frame, as velocities are) above which a bump
/// scrapes. Damage: `damage_ref` points for two bodies of the reference mass
/// `damage_ref_mass` closing at `damage_ref_speed`; it grows with the square of the speed and in
/// proportion to the reduced mass, up to `damage_cap`; no damage below `damage_floor_speed`. Meant
/// for `damage_ref` up to 2^15 and `damage_ref_mass` of at least 1.
struct contact_numbers {
    int restitution = 300, friction = 200, spin_scale = 250;
    angle spin_cap = 0;
    std::int32_t scrape_speed = 0;
    std::int32_t damage_ref_speed = 1, damage_ref = 0, damage_cap = 0, damage_floor_speed = 0;
    std::int32_t damage_ref_mass = 1;
    /// A rigid bump: see `resolve`. False: the bump described there as the scaled kick.
    bool rigid = false;
    /// Damage by the energy a bump takes out of the pair: see `ram_damage_lost`. False: by the
    /// closing speed squared and the reduced mass, as `ram_damage` says.
    bool damage_energy = false;
};

/// What a bump does. `dv_*` are changes of velocity (world), `dspin_*` changes of spin (body axes),
/// `push_*` moves apart (fine units, world) which together separate the pair along the normal by
/// the depth and one fine unit more (or the depth alone when the shares tie; never more than the
/// depth plus 3 with the rounding of the vectors). `impulse` is the size of the whole impulse (mass
/// times fine units a frame); `closing` is how fast the two were closing along the normal (fine
/// units a frame), 0 if they were not. `scrape` says the two slide along each other faster than
/// `scrape_speed` whether or not they close: a body drawn along a hull while moving apart still
/// scrapes it (only a closing pair also gets an impulse).
struct response {
    vec dv_a, dv_b, dspin_a, dspin_b, push_a, push_b;
    std::int64_t impulse = 0;
    /// The normal part of the impulse alone (0 when the pair was not closing).
    std::int64_t normal_impulse = 0;
    std::int32_t closing = 0;
    bool scrape = false;
};

/// The bump of `a` and `b` where `o` says they overlap (no overlap, no response). Only a closing
/// pair gets an impulse: the normal part of the impulse is `(1 + e) * mu * v_n` for the reduced
/// mass `mu`, the sliding part is a Coulomb friction cut off where it would stop the sliding, and
/// the spin is the impulse's moment about the contact point over the body's mass and radius of
/// gyration, scaled and held to the cap. The push applies whenever the boxes overlap, split by the
/// masses (the lighter body moves more). Both bodies take the same impulse the other way, so the
/// call is symmetrical: swapping the two bodies (and turning the normal about) swaps the two halves
/// of the response. Momentum is kept to within `mass_a + mass_b` on each axis. Range: velocities
/// are held to 2^24 on each axis first; the contact point within 2^28 of each body.
///
/// With `n.rigid` the bump is that of two rigid bodies. The speed at the contact point of a body
/// is its velocity plus its spin about the centre of mass crossed with the arm from the centre
/// of mass to the contact point, so a spinning body strikes (and is struck) at the speed of the
/// point that touches; `closing` and `scrape` are measured there. The normal impulse is
/// `(1 + e) * closing / K` where `K` is the sum over the two bodies of
/// `(1 + sum_i c_i^2 / k_i^2) / mass`, `c = arm x normal` taken in the body's axes and `k_i^2` the
/// squared radius of gyration about axis `i` (the effective mass of the contact, with the
/// rotational terms). The impulse is applied as a change of velocity `J / mass` and a change of
/// spin `I^-1 (arm x J)`, with no `spin_scale` (it is ignored). Friction is a second impulse along
/// the sliding direction of the contact point after the normal one, with the effective mass of that
/// direction, held to `friction * normal impulse` and to the impulse that stops the sliding, so
/// that it only ever takes energy away. A body whose bump gives no spin (`spin_cap` 0) is taken as
/// one that does not turn (its rotational terms are left out). Momentum is kept to within
/// `mass_a + mass_b` on each axis, and the angular momentum about any point as well, up to the
/// rounding of the arms. Range: as above, spins held to 2^31 on each axis, the contact point within
/// 2^28 of each body's centre of mass; every product of the bump is worked out in 128 bits, so that
/// nothing overflows for masses to 65535.
///
/// `spin_cap` holds each axis of one bump's change of spin, and it holds the bump, not just the
/// spin: if the impulse above would turn a body by more, the bump is worked out again with the
/// inertia of that body about every axis raised in one proportion until its largest axis turns by
/// the cap (the other body's too, if it is over, and again until neither is: a body that turns
/// less gives the other a harder push). The bump is then that of bodies of those inertias, so that
/// the contact points still part at `restitution` times the speed they closed at, linear momentum
/// is kept, and the angular momentum is kept for the raised inertia (not for the shape's own; a
/// turned body that was already spinning counts that old spin with its raised inertia too, so that
/// slowing it can give back, at most, half the difference of the two inertias times its old spin
/// squared). A turn that stays over the cap after all that (it does not happen in the cases
/// tried) is held to it.
response resolve(const overlap& o, const motion& a, const motion& b, const contact_numbers& n);

/// The damage points of a ram at `closing_speed` (fine units a frame) between bodies of the two
/// masses: `damage_ref * (speed / damage_ref_speed)^2 * (mu / damage_ref_mass)`, 0 below
/// `damage_floor_speed`, at most `damage_cap`. Symmetrical in the two masses.
int ram_damage(std::int32_t closing_speed, std::int32_t mass_a, std::int32_t mass_b,
               const contact_numbers& n);

/// The damage points of the bump `r` by the kinetic energy it took out of the pair along the
/// normal: `(1 - e) * normal_impulse * closing / 2` (the energy lost by a bump that parts the two
/// contact points at `e` times the speed they closed at), against the energy a head-on bump of two
/// bodies of `damage_ref_mass` (reduced) at `damage_ref_speed` takes out, `(1 - e^2) * mass *
/// speed^2 / 2`, so that `damage_ref` points are that bump's. A centred head-on ram costs what
/// `ram_damage` says; a ram that turns the bodies (rigid bumps: the effective mass is less than the
/// reduced mass) or strikes at a slant costs what energy it really took out. 0 below
/// `damage_floor_speed` and for a pair that was not closing; at most `damage_cap`.
///
/// `applied_restitution` (-1: the pack's) is the restitution the impulse `r` was worked out at: the
/// energy it took out is `(1 - applied) * normal_impulse * closing / 2` against the same reference.
int ram_damage_lost(const response& r, const contact_numbers& n, int applied_restitution = -1);

/// What an impulse does to one body: the change of velocity (world) and of spin (the body's axes,
/// as `response::dspin_a` is), each axis of the spin held to `n.spin_cap` (0: no spin).
struct impulse_effect {
    vec dv, dspin;
};

/// An impulse `impulse` (mass times fine units a frame, world axes, each within 2^48) applied to
/// the body `m` at `point` (world, fine units, within 2^28 of its centre of mass). The change of
/// velocity is `impulse / mass`; the spin is the impulse's moment about the centre of mass over the
/// inertia of each axis with `n.rigid` (as a rigid bump's), and the scaled kick of `n.spin_scale`
/// about the body's origin without. Momentum is kept to within the mass on each axis.
impulse_effect impulse_on(const motion& m, const vec& point, const vec64& impulse,
                          const contact_numbers& n);

} // namespace starspeed::games::combat::wide
