#pragma once
// The species of a fight whose ships are placed one by one, as one: each species' script places
// its own ships and flies each of them.

#include "games/common/combat/placed_ship.h"

#include <memory>
#include <vector>

namespace starspeed::games::combat {

/// `species` in the order their ships are set up, with the one at `speaks` standing for the fight
/// (its number is the fight's `species`, its models the fleet file 1; the others are files 2 and
/// up, in order). Null where one of them places no ships, or has no kind a ship asks for.
std::shared_ptr<const enemy_species> make_alliance(std::vector<placed_species> species,
                                                   std::size_t speaks);

} // namespace starspeed::games::combat
