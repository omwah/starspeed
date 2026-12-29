#pragma once
/// The names the program's own code asks for. Each game's `cues.json` says what a name plays in it.
#include <array>
#include <string_view>

namespace starspeed::games::cues {

using name = std::string_view;

inline constexpr name stop = "control.stop"; ///< everything stops
inline constexpr name silence =
    "control.silence";                       ///< the voices fall silent (a tune is ended with it)
inline constexpr name title = "music.title"; ///< the tune of the opening, and of the ship viewer
inline constexpr name opening_next =
    "music.opening.next"; ///< moves that tune on (a game may have no such cue)
inline constexpr name menu_departure =
    "effect.menu.departure"; ///< as a game is started from the first menu
inline constexpr name confirm = "effect.ui.confirm";
inline constexpr name refused = "effect.ui.refused";

// The cockpit, and what is heard from it.
inline constexpr name launch = "effect.cockpit.launch";
inline constexpr name hit = "effect.cockpit.hit";
inline constexpr name system_damaged = "effect.cockpit.system_damaged";
inline constexpr name ship_engines_start = "effect.cockpit.ship_engines_start";
inline constexpr name craft_engines_start = "effect.cockpit.craft_engines_start";
inline constexpr name engines_quiet = "control.engines_quiet";
inline constexpr name ship_hum = "effect.cockpit.ship_hum";
inline constexpr name craft_hum = "effect.cockpit.craft_hum";
inline constexpr name drive_slowing = "effect.cockpit.drive_slowing";
// The spindrive's hum, for a game whose cues have it (a looping effect that the cockpit stops
// itself).
inline constexpr name drive_run =
    "effect.drive.run"; ///< the spin-up and then the steady note, until stopped
inline constexpr name drive_loop = "effect.drive.loop"; ///< the steady note alone, until stopped
inline constexpr name drive_spin_down =
    "effect.drive.spin_down"; ///< the fall, once, as the drive ends
inline constexpr name pass_by = "effect.cockpit.pass_by";
/// The alarm of a fleet near while the ship stays in the drive: sounded again and again while the
/// warning lasts, and stopped as it ends (a game may have no such cue).
inline constexpr name klaxon = "effect.cockpit.klaxon";
inline constexpr name passage_gone_by = "control.passage.gone_by";
inline constexpr name gun_ready = "effect.cockpit.gun_ready";
inline constexpr name pod_rush = "effect.pod.rush";
inline constexpr name engine_room = "effect.engine_room.open";
inline constexpr name mine = "effect.chart.mine";

// The arrival at the home base and the bay's doors.
inline constexpr name bay_arrival = "effect.bay.arrival";
inline constexpr name bay_turn = "effect.bay.turn";
inline constexpr name bay_doors = "effect.bay.doors";
inline constexpr name bay_doors_open = "effect.bay.doors_open";

// The ending: the tune, its parts as the scene goes on, one of three outcomes, and the page's.
inline constexpr name ending_start = "music.ending.start";
inline constexpr std::array<name, 4> ending_scene{"music.ending.scene_1", "music.ending.scene_2",
                                                  "music.ending.scene_3", "music.ending.scene_4"};
inline constexpr std::array<name, 3> ending_outcome{
    "music.ending.outcome_1", "music.ending.outcome_2", "music.ending.outcome_3"};
inline constexpr name ending_page = "music.ending.page";

// A call held over the live cockpit (a game may have none of these): as it is placed, as it takes
// the screen, and as it is hung up.
inline constexpr name call_placed = "effect.call.placed";
inline constexpr name call_answered = "effect.call.answered";
inline constexpr name call_hung_up = "effect.call.hung_up";
inline constexpr name call_ended = "effect.call.ended";     ///< a call talked to its end
inline constexpr name call_live = "effect.call.live";       ///< a call goes on
inline constexpr name call_waiting = "effect.call.waiting"; ///< an answer is wanted
inline constexpr name call_urgent = "effect.call.urgent";   ///< the caller is about to drop
inline constexpr name call_ringing = "effect.call.ringing"; ///< a call is offered

/// The tune of a conversation with a species is this, followed by the species' name.
inline constexpr std::string_view talk_prefix = "music.talk.";

/// The cockpit's own tunes, for a game whose rules say what stage it is at
/// (`world_events::music_stage`) and whose cues have them: these, followed by the stage's word. The
/// first plays while no fight is on, the second while one is.
inline constexpr std::string_view flight_prefix = "music.flight.";
inline constexpr std::string_view fight_prefix = "music.fight.";

} // namespace starspeed::games::cues
