#pragma once
// A star system as a flight there shows it: the bodies of its scenery in the fight's space (its
// world, the world's still mesh, its second body, its sun) and those of its sky (a world or a sun
// at its true size and distance), built from the pack's data by the campaign
// (`campaign::system_look_of`), and the one way they are put into a wide world, used by the cockpit
// for its fight and by a 3D scene for its own world.

#include "games/common/combat/wide/wide_world.h"
#include "games/common/screens/wide_view_painter.h"

#include <vector>

namespace starspeed::games::screens {

/// A star system's bodies, as a flight there has them (both empty: the system shows none).
struct system_look {
    wide_scenery_bodies bodies;
    wide_sky_bodies sky;
};

/// Where a system's bodies were put: the index of each of `wide_scenery_bodies::items` among the
/// world's bodies, and the place of each of `wide_sky_bodies::items` in its sky (-1: not put).
struct placed_system {
    std::vector<int> scenery, sky;
};

/// Puts the bodies of `bodies` and `sky` into `world`, in their order, each turning about its own
/// up at the pace its `turn_seconds` gives at `frames_a_second` (0 seconds: it does not turn). All
/// or none: where the world cannot take one of them (the pack's `scenery_bodies` or `sky_bodies`
/// too few, a value out of its range) none is put, and both lists come back empty.
placed_system place_system(combat::wide::wide_world& world, const wide_scenery_bodies& bodies,
                           const wide_sky_bodies& sky, int frames_a_second);

} // namespace starspeed::games::screens
