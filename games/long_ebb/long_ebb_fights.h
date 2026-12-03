#pragma once
// The fights of The Long Ebb that only code can say: which rule builds a fleet's ships. The ships
// themselves, how they are set up and how they think, are the game's script (`scripts/fights.lua`);
// the numbers of a fight are `rules/fight.json` and `rules/fight_shape.json`.
#include "games/common/hooks/fight_rules.h"

#include <memory>

namespace starspeed::games::long_ebb {

/// The fight rule of the game: it builds no species of its own, because each fleet's ships are
/// the script's (the script's species makers stand over this rule and answer for the species whose
/// entry in `species.json` names them).
std::unique_ptr<hooks::fight_rules> make_fight_rules();

} // namespace starspeed::games::long_ebb
