#pragma once

#include "games/common/combat/world.h"

#include <cstdint>

namespace starspeed::games::combat {

/// A hash of a fight's state: how many objects it holds and every field of each, the phase, the
/// viewpoint, the score, the bumps and the throw back. Two fights that went the same way give the
/// same hash, whatever the machine or the compiler; any change in an object's place, heading,
/// speed, timers or damage changes it. It is how the tests tell that a change to the fight code
/// leaves a fight as it was.
std::uint64_t hash_of(const world& w);

} // namespace starspeed::games::combat
