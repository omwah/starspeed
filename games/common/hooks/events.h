#pragma once
#include "games/common/hooks/ids.h"

#include <string>
#include <vector>

/// What happens in the game, published on the event bus for whoever listens. An event changes nothing by itself;
/// publishing draws no random number. The campaign publishes each where it happens (`screen_opened` is not published
/// yet).
namespace starspeed::games::hooks {

struct game_started {
    int cluster = 1;
};
struct game_loaded {};
struct before_save {};
struct leg_flown {
    int time = 0; ///< what the leg added to the expedition's time
};
struct system_reached {
    system_index system;
};
/// A meeting has been chosen and the ships have not yet decided whether to attack. A listener that sets
/// `cancelled` makes the leg quiet.
struct before_encounter {
    species_number species = no_species;
    int level = 3; ///< 2 near a base, 3 in deep space
    bool cancelled = false;
};
struct talk_opened {
    species_number species = no_species;
    int cluster = 1;
};
/// A conversation has run one of its actions.
struct talk_action {
    std::string name; ///< the action's name, before any ':'
    std::string arg;  ///< what follows the ':'
};
/// A conversation has been talked to its end and left. One given up another way (a saved game loaded over it) tells
/// of nothing.
struct talk_closed {
    species_number species = no_species;
};
/// A cockpit with another species' ships has begun to move.
struct fight_started {
    species_number species = no_species;
    int level = 2; ///< the original's level, 0-3
};
/// That cockpit has been won, or left; told once. One given up another way (the main menu, a saved game loaded over
/// it) tells of nothing.
struct fight_ended {
    species_number species = no_species;
    int level = 2;
    bool won = false;
};
struct trade_completed {
    species_number species = no_species;
    std::vector<int> given;    ///< items handed over, one entry a unit
    std::vector<int> received; ///< items taken, one entry a unit
};
struct deposit_mined {
    system_index system;
    int type = 0; ///< 0-4
};
struct screen_opened {
    std::string name; ///< the screen's `name()`
};

} // namespace starspeed::games::hooks
