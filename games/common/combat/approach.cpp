#include "games/common/combat/approach.h"

#include "games/common/combat/fight_traits.h"

namespace starspeed::games::combat {

approach_rules original_approach(int species, bool later_rules) {
    approach_rules out;
    if (species == 13) {
        out.refuses = refusal::forbids;
        out.halts_throttle = !later_rules;
    } else if (later_rules && species == 20) {
        out.refuses = refusal::forbids_second;
    }
    out.shot_counts_unseen = later_rules && species == 19;
    return out;
}

approach_rules approach_from(const fight_traits& traits, bool refusal_halts_throttle) {
    approach_rules out;
    out.refuses = traits.refuses_combat;
    out.halts_throttle = traits.refuses_combat == refusal::forbids && refusal_halts_throttle;
    out.shot_counts_unseen = traits.fought_unseen;
    return out;
}

} // namespace starspeed::games::combat
