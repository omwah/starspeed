#pragma once
// Enemy ships a pack places one by one, of one species or several (an encounter's `ships`): what
// the campaign hands to the wide world's side, and what a species' script says of its kinds.

#include "games/common/combat/enemy_species.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::combat {

/// A kind of ship a species can place, as its script names it (`kinds`).
struct fleet_kind {
    std::string name;
    int most = 0; ///< the most of it in one fight (0: any number)
    int size = 0; ///< its radius in units, for the check of overlaps (0: not said)
};

/// One ship of an encounter: where it is put, in whole units, and how it faces.
struct placed_ship {
    std::string kind;
    std::array<int, 3> at{};
    std::uint16_t heading = 0, pitch = 0;
};

/// One species of a fight whose ships are placed, with them in the file's order.
struct placed_species {
    std::shared_ptr<const enemy_species> rules;
    std::vector<placed_ship> ships;
};

/// The most ships an encounter places, and the most species among them. (The table of a fight's
/// objects also holds the shots, the craft, the wreckage and the scenery.)
inline constexpr std::size_t most_placed_ships = 16;
inline constexpr std::size_t most_placed_species = 4;

} // namespace starspeed::games::combat
