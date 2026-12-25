#pragma once

#include "core/rng.h"
#include "games/common/combat/fight_world.h"
#include "games/common/combat/placed_ship.h"
#include "games/common/screens/screens.h"

#include <cstddef>
#include <memory>
#include <vector>

namespace starspeed::games::screens {

/// What makes the cockpit of a fight: the screen of the world its assets ask for (the original
/// games' world, `dos_combat_screen`, or the wide one, `wide_combat_screen`). Each world's side
/// makes its own screen; a game's rules hold the maker that knows the worlds the game flies (see
/// `common::provide_default_rules`): an original game's the original games' world, a pack's the
/// wide one.
class cockpit_maker {
public:
    virtual ~cockpit_maker() = default;
    /// Whether it makes the cockpits of fights flown in `world` (a cockpit is asked for only of a
    /// world it flies; any other is refused, `std::logic_error`).
    virtual bool flies(combat::fight_world::kind world) const = 0;
    virtual std::unique_ptr<combat_screen> make(combat_screen::assets a,
                                                core::shared_rng chance) const = 0;
    /// The rules of a fight whose ships are placed one by one, of one species or several, the one
    /// at `speaks` standing for it (see `combat::make_alliance`): null where this world places no
    /// ships, or a species does not, or has no kind asked for.
    virtual std::shared_ptr<const combat::enemy_species>
    place_ships(std::vector<combat::placed_species>, std::size_t speaks) const {
        (void)speaks;
        return nullptr;
    }
};

} // namespace starspeed::games::screens
