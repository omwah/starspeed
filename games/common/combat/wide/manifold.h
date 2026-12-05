#pragma once

#include "games/common/combat/wide/contact.h"

#include <array>

/// Where two bodies touch along a face, not just at a point. `touch` gives the one place the
/// deepest pair of boxes meets; a hull that lies on another does so over a patch, and a bump at
/// one point of it turns the hull as though it rested on a pin. The manifold is a few points of
/// that patch: the corners of the one face clipped to the other. Whole numbers only; ties go to
/// the lower box and the lower corner, so that the answer is the same on every machine.
namespace starspeed::games::combat::wide {

/// The most points a manifold holds.
constexpr int manifold_most = 8;

/// The points (world, fine units) a bump is worked out at.
struct manifold {
    std::array<vec, manifold_most> points;
    int count = 0; ///< 1 to `manifold_most`; the first is `deepest.point`
};

/// The contact points of two shapes at the poses `pa` and `pb` where `touch` found `deepest`
/// (its normal, depth and point). Every pair of boxes that overlaps with a normal within about 25
/// degrees of the deepest pair's gives points: where one box's face lies on the other's (the
/// normal is along a face of one of the two, within about 11 degrees) the corners of the other
/// box's facing face, clipped to the side planes of the first box and kept where they are no
/// further from the first box's face than `4 + depth / 4` fine units outside it, each moved half
/// the way to that face; for a pair that meets edge to edge (no face along the normal), its own
/// point. The manifold is `deepest.point` first and then, up to `most` (held to 1 to
/// `manifold_most`) in all, each time the point farthest from those taken (at least 32 fine units
/// from each); a patch of one point gives a manifold of one.
manifold contact_manifold(const shape& a, const pose& pa, const shape& b, const pose& pb,
                          const overlap& deepest, int most);

/// The point of the patch nearest to `target` (world, fine units): the manifold's points are
/// taken as lying in one plane across `normal`, their convex hull is the patch, and the answer is
/// `target` itself (moved onto the plane of the first point) if it lies inside the hull, else the
/// nearest point of the hull's edge. A manifold of one point gives that point. This is where a
/// support under a body's centre of mass acts: a hull lying with its centre of mass over the patch
/// is pushed there and not turned, one with its centre past the patch's edge is pushed at the edge
/// and tips.
vec patch_point(const manifold& m, const vec& normal, const vec& target);

} // namespace starspeed::games::combat::wide
