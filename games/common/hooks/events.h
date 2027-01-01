#pragma once
#include "games/common/hooks/ids.h"

#include <cstdint>
#include <functional>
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

/// Where the handlers of a moment have placed a 3D scene (a script's `play_scene3d` with `place`):
/// at most one a moment, the first asked. Not a field a script reads: the game looks at it once the
/// moment has been told.
struct scene_placing {
    bool placed = false; ///< a scene has been placed at the moment
    /// What puts a scene in place of the moment's own part, where it has one (`replaceable`): done
    /// only once the scene placed `instead` has been made, on the tick the moment is told.
    std::function<void()> replace{};
};

struct game_started {
    int cluster = 1;
    scene_placing placing{};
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
    scene_placing placing{};
    std::string graph{}; ///< the conversation's name in the game's list of them
    static constexpr auto description() {
        return describe("talk_closed", event_kind::moment, field("species", &talk_closed::species),
                        field("graph", &talk_closed::graph));
    }
};
/// A call held over the cockpit was hung up: not one talked to its end, nor one cut by the tug's
/// loss.
struct call_hung_up {
    species_number species = no_species;
    std::string how; ///< "key" (the player), "dropped" (no answer in time) or "drive"
    static constexpr auto description() {
        return describe("call_hung_up", event_kind::notice, field("species", &call_hung_up::species),
                        field("how", &call_hung_up::how));
    }
};
/// A call a script offered rang unanswered to its end.
struct call_missed {
    species_number species = no_species;
    bool story = false; ///< it will ring again
    static constexpr auto description() {
        return describe("call_missed", event_kind::notice, field("species", &call_missed::species),
                        field("story", &call_missed::story));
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
    scene_placing placing{};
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

// The events below are told where the moment is in the game (`docs/modding/experimental/README.md`
// gives their order). A system in them is its place in the cluster's file, from 0, or -1 for none
// (open space). None of them is told as a saved game is loaded: loading tells `game_loaded`, then
// `screen_opened` (`resumed`) alone.

/// The game has been saved, and the file written.
struct game_saved {
    std::string checkpoint; ///< the checkpoint it resumes at (a screen's name), or empty
    static constexpr auto description() {
        return describe("game_saved", event_kind::notice,
                        field("checkpoint", &game_saved::checkpoint));
    }
};
/// The game is about to end in `outcome`, before anything of the ending is made. A listener that
/// sets `cancelled` keeps the game going: the ending is not made, and the way to it goes on as if
/// there were none.
struct before_ending {
    std::string outcome; ///< the outcome's name, or its number as text where it has none
    bool cancelled = false;
    static constexpr auto description() {
        return describe("before_ending", event_kind::cancellable,
                        field("outcome", &before_ending::outcome),
                        field("cancelled", &before_ending::cancelled));
    }
};
/// The game ends in `outcome`: told before its ending is made.
struct ending_reached {
    std::string outcome;
    scene_placing placing{};
    static constexpr auto description() {
        return describe("ending_reached", event_kind::moment,
                        field("outcome", &ending_reached::outcome));
    }
};
/// The star chart has come on display (`system`: where the ship is, or -1).
struct chart_opened {
    int system = -1;
    static constexpr auto description() {
        return describe("chart_opened", event_kind::notice, field("system", &chart_opened::system));
    }
};
/// The star chart has left the display (`system`: where the ship is as it goes, or -1).
struct chart_closed {
    int system = -1;
    static constexpr auto description() {
        return describe("chart_closed", event_kind::notice, field("system", &chart_closed::system));
    }
};
/// A journey has been chosen and taken: none of the refusals stopped it.
struct journey_chosen {
    int from = -1, to = -1;
    int legs = 0; ///< how many legs it is flown in
    static constexpr auto description() {
        return describe("journey_chosen", event_kind::notice, field("from", &journey_chosen::from),
                        field("to", &journey_chosen::to), field("legs", &journey_chosen::legs));
    }
};
/// The ship sets out: told before its legs are flown and the drive's rush is shown.
struct departed {
    int from = -1, to = -1;
    scene_placing placing{};
    static constexpr auto description() {
        return describe("departed", event_kind::moment, field("from", &departed::from),
                        field("to", &departed::to));
    }
};
/// The expedition's time (the variable `score.total`) has gone on by a leg flown.
struct time_passed {
    std::int64_t from = 0, to = 0;
    static constexpr auto description() {
        return describe("time_passed", event_kind::notice, field("from", &time_passed::from),
                        field("to", &time_passed::to));
    }
};
/// A fleet is met on a leg (after `before_encounter`; told once the screen it is met in has been
/// made, before it is shown: a fleet with nowhere to be met that passes is not met). `attacks`: it
/// has decided as it is met to attack; false where it has decided not to, or decides later by what
/// the ship does. A meeting whose fleet attacks is told while a fight is on.
struct meeting {
    species_number species = no_species;
    int level = 3;
    bool attacks = false;
    bool told_in_fight() const { return attacks; }
    scene_placing placing{};
    static constexpr auto description() {
        return describe("meeting", event_kind::moment, field("species", &meeting::species),
                        field("level", &meeting::level), field("attacks", &meeting::attacks));
    }
};
/// The ship has come out of the drive: told as the screen it comes out into comes on display.
struct drive_exit {
    int system = -1;
    /// A cockpit where no fight may come shows the ship coming out (its slowing and the stars'
    /// rush ending), which a 3D scene placed `instead` replaces: the ship stands in it at once.
    bool replaceable = false;
    scene_placing placing{};
    static constexpr auto description() {
        return describe("drive_exit", event_kind::moment, field("system", &drive_exit::system),
                        field("replaceable", &drive_exit::replaceable));
    }
};
/// The ship has arrived at the end of a journey: told as the screen of its arrival comes on
/// display, before anything of it is shown.
struct arrived {
    int system = -1;
    species_number species = no_species; ///< the system's owner (0: none)
    bool home = false;                   ///< the player's own people's system
    /// An arrival movie (the docking at a home base) plays, which a 3D scene placed `instead`
    /// replaces: what follows the movie comes at once after the scene.
    bool replaceable = false;
    scene_placing placing{};
    static constexpr auto description() {
        return describe("arrived", event_kind::moment, field("system", &arrived::system),
                        field("species", &arrived::species), field("home", &arrived::home),
                        field("replaceable", &arrived::replaceable));
    }
};
/// The ship has come within the approach of a docking place.
struct dock_approach {
    int system = -1;
    std::string body; ///< the body whose docking place it is, by its `sys.` id
    std::string port; ///< the port's id on the body (empty at a home base's bay)
    static constexpr auto description() {
        return describe("dock_approach", event_kind::notice,
                        field("system", &dock_approach::system),
                        field("body", &dock_approach::body), field("port", &dock_approach::port));
    }
};
/// The ship has docked.
struct docked {
    int system = -1;
    std::string body;
    std::string port;
    scene_placing placing{};
    static constexpr auto description() {
        return describe("docked", event_kind::moment, field("system", &docked::system),
                        field("body", &docked::body), field("port", &docked::port));
    }
};
/// The ship has left the docking place it was docked at.
struct undocked {
    int system = -1;
    std::string body;
    std::string port;
    static constexpr auto description() {
        return describe("undocked", event_kind::notice, field("system", &undocked::system),
                        field("body", &undocked::body), field("port", &undocked::port));
    }
};
/// A frame of a cockpit's flight has run: about fifteen a second, in the drive too, and none while
/// a page, the pause or anything else over the cockpit holds it. Not in a practice fight.
struct flight_frame {
    int frame = 0;      ///< how many this cockpit has run, this one included
    int system = -1;    ///< where the cockpit is (-1: at no system)
    bool fight = false; ///< a fight is on
    static constexpr auto description() {
        return describe("flight_frame", event_kind::notice, field("frame", &flight_frame::frame),
                        field("system", &flight_frame::system),
                        field("fight", &flight_frame::fight));
    }
};
/// A timer a script started (`ss.timer.start`) has run out.
struct timer_ended {
    std::string mod;  ///< whose it is
    std::string name; ///< what the script called it
    static constexpr auto description() {
        return describe("timer_ended", event_kind::notice, field("mod", &timer_ended::mod),
                        field("name", &timer_ended::name));
    }
};
/// A craft (or missile) has left its bay.
struct craft_launched {
    int launch_type = 0; ///< its kind, from 0
    int index = 0;       ///< its object in the cockpit's world
    static constexpr auto description() {
        return describe("craft_launched", event_kind::notice,
                        field("launch_type", &craft_launched::launch_type),
                        field("index", &craft_launched::index));
    }
};
/// A recalled craft is back in its bay.
struct craft_recalled {
    int launch_type = 0;
    int index = 0; ///< the object it was in the cockpit's world
    static constexpr auto description() {
        return describe("craft_recalled", event_kind::notice,
                        field("launch_type", &craft_recalled::launch_type),
                        field("index", &craft_recalled::index));
    }
};
/// The model of a body of the cockpit's world has come to a named moment of a clip it plays
/// (`marks` of a list of models).
struct flight_mark {
    int index = 0;      ///< the body's number in the cockpit's world (the ship's is 0)
    std::string body{}; ///< "ship", the id of a body of the system, or empty for any other
    std::string clip{};
    std::string move{}; ///< the id of the movement that plays it (empty: it has none)
    std::string mark{}; ///< the moment's name
    static constexpr auto description() {
        return describe("flight_mark", event_kind::notice, field("index", &flight_mark::index),
                        field("body", &flight_mark::body), field("clip", &flight_mark::clip),
                        field("move", &flight_mark::move), field("mark", &flight_mark::mark));
    }
};
/// A cockpit has come on display, out of the drive (the drive's rush is not one).
struct cockpit_opened {
    int system = -1;
    bool quiet = true; ///< no fight is on in it as it opens
    static constexpr auto description() {
        return describe("cockpit_opened", event_kind::notice,
                        field("system", &cockpit_opened::system),
                        field("quiet", &cockpit_opened::quiet));
    }
};
/// The ship has broken up: told when the breaking-up has been seen out, before the page that
/// follows it.
struct ship_destroyed {
    species_number species = no_species; ///< whose cockpit it was in (0: none)
    scene_placing placing{};
    static constexpr auto description() {
        return describe("ship_destroyed", event_kind::moment,
                        field("species", &ship_destroyed::species));
    }
};
/// The escape pod is home: told before the screen its arrival leads to is made.
struct ship_lost {
    scene_placing placing{};
    static constexpr auto description() { return describe("ship_lost", event_kind::moment); }
};
/// A blow has struck the player's ship in a fight: told by the fight's step once the blow is dealt,
/// once a blow, in the order the step dealt them.
struct ship_hit {
    /// What struck: `"bolt"`, `"missile"`, `"ram"`, `"beam"` or `"ray"` (words that live as long
    /// as the program).
    std::string_view weapon = "bolt";
    int amount = 0; ///< its damage, in the fight's points (a beam on the systems: their points)
    /// `"hull"` (the ship took it), `"shield"` (the shields did) or `"turned"` (it found nothing
    /// left to break).
    std::string_view result = "hull";
    std::vector<std::string> broken; ///< the systems it broke a working part of, by name
    static constexpr auto description() {
        return describe("ship_hit", event_kind::in_fight, field("weapon", &ship_hit::weapon),
                        field("amount", &ship_hit::amount), field("result", &ship_hit::result),
                        field("broken", &ship_hit::broken));
    }
};
/// An enemy's ship, or a part of one, has been destroyed in a fight: told by the fight's step, once
/// each.
struct enemy_destroyed {
    species_number species = no_species; ///< whose ship it was
    int model = 0;                       ///< its model, as the fight numbers it
    int index = 0;                       ///< the object it was in the cockpit's world
    static constexpr auto description() {
        return describe(
            "enemy_destroyed", event_kind::in_fight, field("species", &enemy_destroyed::species),
            field("model", &enemy_destroyed::model), field("index", &enemy_destroyed::index));
    }
};

// Talks, trade, mining, the ship and the hold, and the world's state.

/// A conversation has been left before its end (it leaves the screens another way than by being
/// talked to its end, as when a page opened over it takes a journey). Given up by a saved game
/// loaded over it, it tells of nothing.
struct talk_left {
    species_number species = no_species;
    std::string state;   ///< the conversation's state it was left at
    std::string graph{}; ///< the conversation's name in the game's list of them
    static constexpr auto description() {
        return describe("talk_left", event_kind::notice, field("species", &talk_left::species),
                        field("state", &talk_left::state), field("graph", &talk_left::graph));
    }
};
/// A trade page has come on display.
struct trade_opened {
    species_number species = no_species;
    static constexpr auto description() {
        return describe("trade_opened", event_kind::notice,
                        field("species", &trade_opened::species));
    }
};
/// A trade page has left the screens.
struct trade_closed {
    species_number species = no_species;
    static constexpr auto description() {
        return describe("trade_closed", event_kind::notice,
                        field("species", &trade_closed::species));
    }
};
/// The trade page has turned something down: an item put on the table, or a deal.
struct trade_refused {
    species_number species = no_species;
    std::string item; ///< the item's id; empty for a deal turned down
    /// `not_traded`, `none_left`, `table_full`, `fuel_unavailable`, `refused` or `invalid_item`
    /// for an item; `deal` for a deal. One of these words, which live as long as the program.
    std::string_view why;
    static constexpr auto description() {
        return describe("trade_refused", event_kind::notice,
                        field("species", &trade_refused::species),
                        field("item", &trade_refused::item), field("why", &trade_refused::why));
    }
};
/// Mining has been tried and has not mined.
struct mining_failed {
    int system = -1;
    /// The mining rule's word: `not_in_view`, `not_here`, `no_pods`, `not_minable`,
    /// `no_deposit` or `already_mined`.
    std::string_view result;
    static constexpr auto description() {
        return describe("mining_failed", event_kind::notice,
                        field("system", &mining_failed::system),
                        field("result", &mining_failed::result));
    }
};
/// The count of an item in the hold (as `ss.hold.count` reads it) has changed.
struct hold_changed {
    std::string item; ///< the item's id
    std::int64_t delta = 0;
    /// What changed it: `trade`, `mined`, `fitted`, `refit`, `talk`, `fight` or `game`. One of
    /// these words, which live as long as the program.
    std::string_view why;
    static constexpr auto description() {
        return describe("hold_changed", event_kind::notice, field("item", &hold_changed::item),
                        field("delta", &hold_changed::delta), field("why", &hold_changed::why));
    }
};
/// A part has been put in a socket of the ship (as `ss.ship.socket` reads it).
struct part_fitted {
    std::string bay;
    int socket = 1; ///< its place in the bay, from 1
    std::string part; ///< the item's id
    static constexpr auto description() {
        return describe("part_fitted", event_kind::notice, field("bay", &part_fitted::bay),
                        field("socket", &part_fitted::socket), field("part", &part_fitted::part));
    }
};
/// A part has been taken out of a socket of the ship.
struct part_removed {
    std::string bay;
    int socket = 1;
    std::string part;
    static constexpr auto description() {
        return describe("part_removed", event_kind::notice, field("bay", &part_removed::bay),
                        field("socket", &part_removed::socket),
                        field("part", &part_removed::part));
    }
};
/// A species' standing with the player's people has changed.
struct standing_changed {
    species_number species = no_species;
    std::int64_t old = 0;
    std::int64_t now = 0;
    static constexpr auto description() {
        return describe("standing_changed", event_kind::notice,
                        field("species", &standing_changed::species),
                        field("old", &standing_changed::old), field("new", &standing_changed::now));
    }
};
/// A base's fleet has been beaten: told after the fight's end.
struct base_beaten {
    int system = -1;
    species_number species = no_species;
    bool spared = false; ///< the system stays its people's (it is not taken)
    scene_placing placing{};
    static constexpr auto description() {
        return describe("base_beaten", event_kind::moment, field("system", &base_beaten::system),
                        field("species", &base_beaten::species),
                        field("spared", &base_beaten::spared));
    }
};
/// A field of a system has changed: one of the game's own (`rules/systems.json`), or one of those
/// a conversation may set (`species`, `color`, `visited`, `surveyed`, `taken`, `kind`).
struct system_changed {
    int system = -1;
    std::string field_name; ///< (heard as `field`)
    bool declared = false;  ///< the field is one of the game's own
    std::int64_t old = 0;
    std::int64_t now = 0;
    static constexpr auto description() {
        return describe("system_changed", event_kind::notice,
                        field("system", &system_changed::system),
                        field("field", &system_changed::field_name),
                        field("declared", &system_changed::declared),
                        field("old", &system_changed::old), field("new", &system_changed::now));
    }
};

/// A 3D scene has begun: told as its screen first runs, before its script does.
struct scene3d_started {
    std::string name;
    static constexpr auto description() {
        return describe("scene3d_started", event_kind::notice,
                        field("name", &scene3d_started::name));
    }
};
/// A 3D scene has ended: by itself (or by `s.done`, or an error), or skipped by the player.
struct scene3d_ended {
    std::string name;
    bool skipped = false;
    static constexpr auto description() {
        return describe("scene3d_ended", event_kind::notice, field("name", &scene3d_ended::name),
                        field("skipped", &scene3d_ended::skipped));
    }
};

/// An encounter a pack places at a system has begun, as the ship arrives there.
struct encounter_started {
    std::string name; ///< the file's, without its ending
    int system = -1;
    static constexpr auto description() {
        return describe("encounter_started", event_kind::notice,
                        field("name", &encounter_started::name),
                        field("system", &encounter_started::system));
    }
};
/// An encounter is over: `outcome` is "won", "peace", "paid", "left" or "lost".
struct encounter_ended {
    std::string name;
    int system = -1;
    std::string outcome;
    static constexpr auto description() {
        return describe(
            "encounter_ended", event_kind::notice, field("name", &encounter_ended::name),
            field("system", &encounter_ended::system), field("outcome", &encounter_ended::outcome));
    }
};

/// An answer of a choice in a 3D scene has been taken (by the player, by Escape or by its
/// timeout): told before the scene's script goes on with it.
struct scene3d_choice {
    std::string scene;
    std::string choice; ///< its name, or its number in the playing (from 1) as words
    int answer = 0;     ///< the answer's number in the script's list (from 1)
    static constexpr auto description() {
        return describe("scene3d_choice", event_kind::notice,
                        field("scene", &scene3d_choice::scene),
                        field("choice", &scene3d_choice::choice),
                        field("answer", &scene3d_choice::answer));
    }
};

/// A room has been entered: told as its screen first runs, before its script does.
struct room_entered {
    std::string name;
    static constexpr auto description() {
        return describe("room_entered", event_kind::notice, field("name", &room_entered::name));
    }
};
/// The player has clicked an object of a room (or chosen it with the keys and acted): told before
/// its `on_click` runs, whether it has one or not.
struct room_clicked {
    std::string room;
    std::string object;
    static constexpr auto description() {
        return describe("room_clicked", event_kind::notice, field("room", &room_clicked::room),
                        field("object", &room_clicked::object));
    }
};
/// An answer of a choice a room's script put up (`r.choice`) has been taken (by the player, by its
/// timeout, or by the leave key in a room it does not leave): told before the script goes on.
struct room_choice {
    std::string room;
    std::string choice; ///< its name, or its number in the room (from 1) as words
    int answer = 0;     ///< the answer's number in the script's list (from 1)
    static constexpr auto description() {
        return describe("room_choice", event_kind::notice, field("room", &room_choice::room),
                        field("choice", &room_choice::choice),
                        field("answer", &room_choice::answer));
    }
};
/// A room has been left: by the player, by its script, or by an error.
struct room_left {
    std::string name;
    static constexpr auto description() {
        return describe("room_left", event_kind::notice, field("name", &room_left::name));
    }
};

/// Every event a script can hear, in the order the documents list them.
template <class... Events> struct event_list {};
using all_events = event_list<
    game_started, game_loaded, before_save, leg_flown, system_reached, before_encounter,
    talk_opened, talk_said, talk_chose, talk_action, talk_closed, fight_started, fight_ended,
    trade_completed, trade_button, deposit_mined, screen_opened, screen_closed, game_saved,
    before_ending, ending_reached, chart_opened, chart_closed, journey_chosen, departed,
    time_passed, meeting, drive_exit, arrived, dock_approach, docked, undocked, craft_launched,
    craft_recalled, flight_mark, flight_frame, timer_ended, cockpit_opened, ship_destroyed,
    ship_lost, ship_hit, enemy_destroyed, talk_left, trade_opened, trade_closed, trade_refused,
    mining_failed, hold_changed, part_fitted, part_removed, standing_changed, base_beaten,
    system_changed, scene3d_started, scene3d_ended, scene3d_choice, room_entered, room_clicked,
    room_choice, room_left, encounter_started, encounter_ended, call_hung_up, call_missed>;

/// The events of the first version of the scripts' interface (`api = 1`); the others are
/// experimental.
constexpr bool settled_event(std::string_view name) {
    for (const std::string_view settled :
         {"game_started", "game_loaded", "before_save", "leg_flown", "system_reached",
          "before_encounter", "talk_opened", "talk_action", "talk_closed", "fight_started",
          "fight_ended", "trade_completed", "trade_button", "deposit_mined"})
        if (name == settled)
            return true;
    return false;
}

} // namespace starspeed::games::hooks
