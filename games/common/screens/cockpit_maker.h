#pragma once

#include "core/rng.h"
#include "games/common/screens/screens.h"

#include <memory>

namespace starspeed::games::screens {

/// What makes the cockpit of a fight: the screen of the world its assets ask for (the original
/// games' world, `dos_combat_screen`, or the wide one, `wide_combat_screen`). Each world's side
/// makes its own screen; a game's rules hold the maker that knows the worlds the game flies (see
/// `common::provide_default_rules`).
class cockpit_maker {
public:
    virtual ~cockpit_maker() = default;
    virtual std::unique_ptr<combat_screen> make(combat_screen::assets a,
                                                core::shared_rng chance) const = 0;
};

} // namespace starspeed::games::screens
