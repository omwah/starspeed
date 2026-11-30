#pragma once

namespace starspeed::games::combat {

/// What a species does when the player tries to open fire.
enum class refusal {
    no,             ///< it warns, counts down, then fights
    forbids,        ///< it forbids combat, with the first line for that
    forbids_second, ///< it forbids combat, with the second line
};

/// How a species answers being approached.
struct approach_rules {
    refusal refuses = refusal::no;
    bool halts_throttle = false;     ///< a refused shot also brings the throttle to nothing
    bool shot_counts_unseen = false; ///< choosing a weapon starts hostilities with no ship picked out
};

} // namespace starspeed::games::combat
