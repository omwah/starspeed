#pragma once

#include <vector>

namespace starspeed::games::lightspeed {

/// The straight distance between two systems (the whole part of the root of the squares' sum).
int system_distance(int dx, int dy, int dz);

/// What the spindrive burns for a stretch of `length`: a ship with more than three working pairs of
/// turbines and accelerators (`working`, the fourth group's working count) burns less.
int spindrive_fuel(int length, int working);

/// The stretches a journey of this distance is flown in: legs of about fifty, the remainder last.
/// (A single leg is flown as half of it and the remainder grows by the other half.) What each
/// stretch adds to the time is its length; what it burns is `spindrive_fuel` of it.
std::vector<int> journey_legs(int distance);

} // namespace starspeed::games::lightspeed
