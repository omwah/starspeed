#pragma once

namespace starspeed::games::combat {

/// Rules of a fight that a game turns on or off. All off is the first game's fight.
struct fight_options {
    bool parts_score_nothing = false;       ///< a part (category 7) taken out adds nothing to the score
    bool one_probe_at_a_time = false;       ///< no probe is launched while one is out
    bool turned_cannon_bolts = false;       ///< the lower guns' bolts are turned, and heavy barrels make a second
    bool heavy_cannon_from_fitting = false; ///< a barrel of the second grade and up fires a heavier bolt
    bool later_rounding = false; ///< products of a vector and a matrix are rounded as the later game rounds them
};

} // namespace starspeed::games::combat
