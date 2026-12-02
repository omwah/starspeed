#pragma once
#include "games/common/combat/approach.h"

#include <cstdint>

namespace starspeed::games::combat {

/// How a species' hits act on the player's ship: they knock things out, or turn controls over.
enum class hit_effect { breaks, upsets };

/// What a fight asks about the species fought, as the game's data gives it.
struct fight_traits {
    refusal refuses_combat =
        refusal::no;            ///< it forbids opening fire, with the first or the second message
    bool holds_target = false;  ///< the player's choice of target stays where it is
    bool fought_unseen = false; ///< choosing a weapon starts the fight with no ship picked out, and
                                ///< the sight shows no box
    bool fading_ships_hold_target =
        false; ///< the choice of target stays while the third object is one of its ships
    std::uint16_t view_tipped =
        0; ///< how far the fight's view tips its ships (drawn only; no rule reads it)
    hit_effect hits = hit_effect::breaks;
    bool revised_ai =
        false; ///< its ships fly and fire by the revised form of its rules, where there are two
};

/// How a species with these traits answers being approached.
/// @param refusal_halts_throttle whether a refused shot also brings the throttle to nothing
approach_rules approach_from(const fight_traits& traits, bool refusal_halts_throttle);

} // namespace starspeed::games::combat
