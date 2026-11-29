#pragma once

#include <optional>
#include <vector>

namespace starspeed::games::common {

/// The picks from `low` up to, but not, `high` meet this species.
struct encounter_range {
    int low = 0, high = 0;
    int species = 0;
};

/// Who is met in one cluster. A leg meets someone when a first number leaves no remainder by `meet_one_in`; a second
/// number, by `pick_modulus`, is the pick. The ranges are taken in order, a later one over an earlier. A pick of
/// `near_from` or more instead meets the species of the nearest system, if that is within `near_radius`.
struct encounter_table {
    struct fallback {
        int from = 0;    ///< picks of this or more
        int species = 0; ///< meet this species where no range says otherwise
    };
    int meet_one_in = 4;
    int pick_modulus = 63;
    std::optional<fallback> default_species;
    std::vector<encounter_range> ranges;
    int near_from = 0;
    int near_radius = 0;
};

} // namespace starspeed::games::common
