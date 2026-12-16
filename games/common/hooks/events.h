#pragma once
#include "games/common/hooks/ids.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

/// What happens in the game, published on the event bus for whoever listens. An event changes
/// nothing by itself; publishing draws no random number, and is done only from the code of a
/// simulation tick (never while drawing or on the sound's thread). The campaign publishes each
/// where it happens; the session publishes `screen_opened` and `screen_closed`.
///
/// Each event describes itself once (`description()`): the name a script hears it by, its kind, and
/// its fields by name. The scripts' table of events is made from these, so a field added here
/// reaches them with nothing else to write. Names and fields only gain additions.
namespace starspeed::games::hooks {

/// What a handler of an event may do. Whatever its kind, an event told while a fight is on is heard
/// as `in_fight`. A fight is on while the topmost cockpit holds one (`ui::screen::holds_a_fight`):
/// from the first shot, or from the moment the attack is decided (a fleet's warning has started its
/// countdown, or a meeting's fleet will engage), until the fight has ended, is called off (the ship
/// stops in the countdown) or the ship has left it; a practice fight is one from its start. A
/// cockpit whose ships keep the peace holds none.
enum class event_kind {
    notice,      ///< tells: a handler may write variables and its store, and make requests
    cancellable, ///< `before_*`: a handler that sets `cancelled` stops what was about to happen
    moment,      ///< a notice at a point that a scene may later be put before, after or instead of
    in_fight, ///< told while a fight runs: a handler draws no random number, and what it asks for
              ///< waits for the fight's end
};

/// One field of an event, by the name a script reads it by.
template <class Event, class Value> struct event_field {
    std::string_view name;
    Value Event::* member;
};
template <class Event, class Value>
constexpr event_field<Event, Value> field(std::string_view name, Value Event::* member) {
    return {name, member};
}

/// An event's description: its name, its kind and its fields.
template <class... Fields> struct event_description {
    std::string_view name;
    event_kind kind = event_kind::notice;
    std::tuple<Fields...> fields;
};
template <class... Fields>
constexpr event_description<Fields...> describe(std::string_view name, event_kind kind,
                                                Fields... fields) {
    return {name, kind, std::tuple<Fields...>{fields...}};
}

struct game_started {
    int cluster = 1;
    static constexpr auto description() {
        return describe("game_started", event_kind::moment,
                        field("cluster", &game_started::cluster));
    }
};
struct game_loaded {
    static constexpr auto description() { return describe("game_loaded", event_kind::notice); }
};
struct before_save {
    static constexpr auto description() { return describe("before_save", event_kind::notice); }
};
struct leg_flown {
    int time = 0; ///< what the leg added to the expedition's time
    static constexpr auto description() {
        return describe("leg_flown", event_kind::notice, field("time", &leg_flown::time));
    }
};
struct system_reached {
    system_index system;
    static constexpr auto description() {
        return describe("system_reached", event_kind::notice,
                        field("system", &system_reached::system));
    }
};
/// A meeting has been chosen and the ships have not yet decided whether to attack. A listener that sets
/// `cancelled` makes the leg quiet.
struct before_encounter {
    species_number species = no_species;
    int level = 3; ///< 2 near a base, 3 in deep space
    bool cancelled = false;
    static constexpr auto description() {
        return describe("before_encounter", event_kind::cancellable,
                        field("species", &before_encounter::species),
                        field("level", &before_encounter::level),
                        field("cancelled", &before_encounter::cancelled));
    }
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
    static constexpr auto description() {
        return describe("talk_opened", event_kind::notice, field("species", &talk_opened::species),
                        field("cluster", &talk_opened::cluster),
                        field("system", &talk_opened::system), field("graph", &talk_opened::graph),
                        field("time", &talk_opened::time),
                        field("species_name", &talk_opened::species_name),
                        field("system_name", &talk_opened::system_name));
    }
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
    static constexpr auto description() {
        return describe("talk_said", event_kind::notice, field("species", &talk_said::species),
                        field("graph", &talk_said::graph), field("state", &talk_said::state),
                        field("node", &talk_said::node), field("text", &talk_said::text),
                        field("words", &talk_said::words));
    }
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
    static constexpr auto description() {
        return describe("talk_chose", event_kind::notice, field("species", &talk_chose::species),
                        field("graph", &talk_chose::graph), field("state", &talk_chose::state),
                        field("option", &talk_chose::option),
                        field("text_id", &talk_chose::text_id), field("text", &talk_chose::text));
    }
};
/// A conversation has run one of its actions.
struct talk_action {
    std::string name; ///< the action's name, before any ':'
    std::string arg;  ///< what follows the ':'
    static constexpr auto description() {
        return describe("talk_action", event_kind::notice, field("name", &talk_action::name),
                        field("arg", &talk_action::arg));
    }
};
/// A conversation has been talked to its end and left. One given up another way (a saved game loaded over it) tells
/// of nothing.
struct talk_closed {
    species_number species = no_species;
    static constexpr auto description() {
        return describe("talk_closed", event_kind::moment, field("species", &talk_closed::species));
    }
};
/// There is shooting between the ship and another species' ships. A cockpit left while they are
/// still at peace (as when a probe talks to them) tells of no fight.
struct fight_started {
    species_number species = no_species;
    int level = 2; ///< the original's level, 0-3
    static constexpr auto description() {
        return describe("fight_started", event_kind::in_fight,
                        field("species", &fight_started::species),
                        field("level", &fight_started::level));
    }
};
/// That cockpit has been won, or left; told once. One given up another way (the main menu, a saved game loaded over
/// it) tells of nothing.
struct fight_ended {
    species_number species = no_species;
    int level = 2;
    bool won = false;
    /// How it ended: `"won"` (the enemy cleared or fled), `"lost"` (left, or the ship abandoned) or
    /// `"paid"` (a demand met); one of the three words, which live as long as the program.
    std::string_view outcome = "lost";
    static constexpr auto description() {
        return describe("fight_ended", event_kind::moment, field("species", &fight_ended::species),
                        field("level", &fight_ended::level), field("won", &fight_ended::won),
                        field("outcome", &fight_ended::outcome));
    }
};
struct trade_completed {
    species_number species = no_species;
    std::vector<int> given;    ///< items handed over, one entry a unit
    std::vector<int> received; ///< items taken, one entry a unit
    static constexpr auto description() {
        return describe(
            "trade_completed", event_kind::notice, field("species", &trade_completed::species),
            field("given", &trade_completed::given), field("received", &trade_completed::received));
    }
};
/// A button of the trading page that a pack added (its `extra_buttons`, with an `action` for its target) has
/// been pressed. A script that hears it does what the action means; nothing else changes.
struct trade_button {
    species_number species = no_species; ///< the species the page trades with
    std::string action;                  ///< the action's name, as the pack wrote it
    static constexpr auto description() {
        return describe("trade_button", event_kind::notice,
                        field("species", &trade_button::species),
                        field("action", &trade_button::action));
    }
};
struct deposit_mined {
    system_index system;
    int type = 0; ///< 0-4
    static constexpr auto description() {
        return describe("deposit_mined", event_kind::notice,
                        field("system", &deposit_mined::system),
                        field("type", &deposit_mined::type));
    }
};
/// A screen has come on display on the session's stack: pushed, put in another's place, or put
/// alone there. The screens a game starts with (menus before a game included) are told as the first
/// tick runs. A screen that only plays others in its place is told again for each one it plays.
struct screen_opened {
    std::string name;     ///< the screen's `name()`
    bool resumed = false; ///< opened by a saved game being loaded (the screen the game resumes at)
    static constexpr auto description() {
        return describe("screen_opened", event_kind::notice, field("name", &screen_opened::name),
                        field("resumed", &screen_opened::resumed));
    }
};
/// A screen has left the session's stack (the topmost first, where several go at once). The screens
/// a saved game being loaded puts aside tell of nothing: they belonged to the game that was left.
struct screen_closed {
    std::string name;     ///< the screen's `name()` as it was shown
    bool resumed = false; ///< it had been opened by a saved game being loaded
    static constexpr auto description() {
        return describe("screen_closed", event_kind::notice, field("name", &screen_closed::name),
                        field("resumed", &screen_closed::resumed));
    }
};

/// Every event a script can hear, in the order the documents list them.
template <class... Events> struct event_list {};
using all_events = event_list<game_started, game_loaded, before_save, leg_flown, system_reached,
                              before_encounter, talk_opened, talk_said, talk_chose, talk_action,
                              talk_closed, fight_started, fight_ended, trade_completed,
                              trade_button, deposit_mined, screen_opened, screen_closed>;

} // namespace starspeed::games::hooks
