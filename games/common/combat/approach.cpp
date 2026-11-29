#include "games/common/combat/approach.h"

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

} // namespace starspeed::games::combat
