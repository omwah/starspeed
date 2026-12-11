#pragma once

#include "games/common/campaign/attacks.h"

#include <optional>
#include <vector>

namespace starspeed::games::common {

/// The picks from `low` up to, but not, `high` meet this species.
struct encounter_range {
    int low = 0, high = 0;
    int species = 0;
    /// When set, the species is met only if this rule passes, as an attack rule does (a standing of its record, a
    /// chance); a pick that fails it meets no one.
    std::optional<attack_rule> when;
};

/// Who is met in one cluster. A leg meets someone when a first number leaves no remainder by
/// `meet_one_in`; a second number, by `pick_modulus`, is the pick. The ranges are taken in order, a
/// later one over an earlier. A pick of `near_from` or more instead meets the species of the
/// nearest system, if that is within `near_radius`, looking only at the first `systems_looked_at`
/// systems of the cluster's file (the original games look at nineteen).
struct encounter_table {
    struct fallback {
        int from = 0;    ///< picks of this or more
        int species = 0; ///< meet this species where no range says otherwise
    };
    int meet_one_in = 4;
    /// Or, when above 0, a leg meets a fleet this many times in a hundred (in place of `meet_one_in`).
    int meet_percent = 0;
    int pick_modulus = 63;
    std::optional<fallback> default_species;
    std::vector<encounter_range> ranges;
    int near_from = 0;
    int near_radius = 0;
    int systems_looked_at = original_systems_looked_at;
    /// In a game with the rule `journey_meetings`: the length of a leg of a journey, in units (the legs are
    /// equal, as many as the length is reached), and how long a meeting lasts, in seconds.
    int leg_length = 60;
    int meeting_seconds = 10;
    /// How many systems of the cluster's file the original games' roll looks at.
    static constexpr int original_systems_looked_at = 19;
};

} // namespace starspeed::games::common
