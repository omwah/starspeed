#pragma once
#include "games/common/hooks/ids.h"

#include <cstdint>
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
/// A conversation has begun.
struct talk_opened {
    species_number species = no_species;
    int cluster = 1;
    system_index system{};    ///< where the ship is
    std::string graph;        ///< the conversation's name in the game's list of them
    std::int64_t time = 0;    ///< the expedition's time (the variable `score.total`)
    std::string species_name; ///< as the game shows it
    std::string system_name;  ///< as the game shows it
};
/// A conversation shows what is said: its first words, and those that follow each choice. The words
/// are the game's own, from the player's files, and may differ from one visit to the next.
struct talk_said {
    species_number species = no_species;
    std::string graph;
    std::string state;              ///< the conversation's state
    int node = -1;                  ///< the node of the dialogue file it shows
    std::string text;               ///< as shown, with its figures and inserted word, as one line
    std::vector<std::string> words; ///< the inserted word, if there is one, then each figure
};
/// A choice has been made in a conversation (told before it takes effect).
struct talk_chose {
    species_number species = no_species;
    std::string graph;
    std::string state;
    int option = 0; ///< its place among those shown: the list, then the buttons
    int text_id =
        -1; ///< the number of its text in the dialogue file; -1 where words are only read on
    std::string text; ///< its label as shown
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
/// There is shooting between the ship and another species' ships. A cockpit left while they are
/// still at peace (as when a probe talks to them) tells of no fight.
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
/// A button of the trading page that a pack added (its `extra_buttons`, with an `action` for its target) has
/// been pressed. A script that hears it does what the action means; nothing else changes.
struct trade_button {
    species_number species = no_species; ///< the species the page trades with
    std::string action;                  ///< the action's name, as the pack wrote it
};
struct deposit_mined {
    system_index system;
    int type = 0; ///< 0-4
};
struct screen_opened {
    std::string name; ///< the screen's `name()`
};

} // namespace starspeed::games::hooks
