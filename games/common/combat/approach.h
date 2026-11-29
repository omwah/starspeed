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

/// The original's answers for a species; `later_rules` asks for the second game's where it parts from the first.
approach_rules original_approach(int species, bool later_rules);

} // namespace starspeed::games::combat
