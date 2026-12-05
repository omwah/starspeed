#pragma once
// What the four conversations of The Long Ebb ask of the program beyond the engine's own actions:
// the variables they read (where the talk is, the day, what the tug holds) and the actions
// `ebb:...` that take parts and fuel out of the tug, put loans in its hold and settle a talk. Each
// is told in `tools/words.md`.
#include "games/common/hooks/talk_actions.h"

#include <memory>

namespace starspeed::games::long_ebb {

/// The variable that says a talk is with a fleet met on a journey: the code that opens such a talk
/// sets it to 1 before and clears it after, and `ebb:where` then gives the talk no place.
inline constexpr const char* meeting_variable = hooks::journey_meeting_variable;
/// The variable that counts the days (the script's `day`).
inline constexpr const char* day_variable = "mod.long-ebb.day";

/// The conversations' actions: `trade`, `trade_special:<table>` and `ending` hand over to those
/// screens (`ending` first ends the run: see `long_ebb_story.h`), and `ebb:<what>` is one of
/// `where`, `settle`, `give:<item>:<count>`, `gift:<item>:<count>`, `treaty:<species>:<0 or 1>`,
/// `toll_part`, `refuel`, `attack` and `peace`. It also makes afresh, as a talk opens and before
/// each choice, the variables `have.<item>` and `have.spares` (what the tug holds, fitted and spare
/// together), `have.working.<item>` (the fitted parts of an item that work: what the console's
/// dials count) and `ebb.day`.
std::unique_ptr<hooks::talk_actions> make_talk_actions();

} // namespace starspeed::games::long_ebb
