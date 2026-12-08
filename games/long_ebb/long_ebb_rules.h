#pragma once
// The rules of The Long Ebb that only code can say: what the ship's parts give and what a hit does
// to them, how the species' records start, what mining, the home visit and the escape pod do. Each
// takes the place of the rule of the original games, which is never reached; the numbers they use
// are the game's own (`numbers.lua` holds the ones the scripts share).
#include "games/common/combat/ship_shape.h"
#include "games/common/hooks/mod_host.h"
#include "games/common/hooks/ship_rules.h"

#include <memory>

namespace starspeed::games::long_ebb {

/// The numbers of the ship's arithmetic: fuel for a leg by the working pairs of coil and bell, the
/// gun, the screens and the power. `rules/ship.json` may give `gun_delay`, `delay_per_emitter`,
/// `most_emitters`, `power_per_cell` and `radar_percent_per_eye` under `numbers`; these stand where
/// it does not.
namespace ship_numbers {
inline constexpr int fuel_three_pairs = 40, fuel_two_pairs = 55, fuel_one_pair = 80;
/// A journey is one leg for each started so many units of its length.
inline constexpr int leg_length = 60;
/// How many hail buoys Harbour makes the tug up to.
inline constexpr int harbour_buoys = 6;
/// A fuel no tank holds: with no working pair the tug cannot leave.
inline constexpr int fuel_no_pairs = 65535;
inline constexpr int gun_delay = 60, delay_per_emitter = 18, most_emitters = 2;
inline constexpr int gun_damage = 90, damage_per_lens = 30;
inline constexpr int screen_per_working = 2, most_screen = 4;
inline constexpr int power_per_cell = 36;
/// How much further the radar sees for each working range eye, in percent of its usual range.
inline constexpr int radar_percent_per_eye = 50;
/// A hit knocks out one working part for each this many points of damage.
inline constexpr int points_per_part = 40;
/// The day the Ebb comes: a tug that is lost reaches Harbour on it.
inline constexpr int deadline = 40;
} // namespace ship_numbers

/// The arithmetic of the tug's parts. It reads which parts work by the ids of the items in the
/// ship's layout (`spin_coil`, `thrust_bell`, `lance_emitter`, `lance_lens`, `fore_screen`,
/// `aft_screen`, `cell_stack`); what a hit, a demand or a talk takes is the program's plain
/// stand-in until the game's fights are written.
std::unique_ptr<hooks::ship_rules> make_ship_rules();

/// Replaces every rule of the original games the game has an answer for, so that none of them is
/// reached: the ship's arithmetic, the species' records, mining, damage, the world's events (no
/// home visit refills anything, the escape pod ends the game rather than giving a new ship), the
/// flow between screens, the ending's test, the program's pages and the conversations' actions that
/// open the trade page or say where the tug is. What the game has not written yet (the fights, the
/// status and ending pages and the conversations' other actions) stays the program's: a game with
/// its own rules refuses a fight or a page of those (nothing opens, once told on the error
/// output), and a rule that only the originals answer stops the program.
void replace_rules(hooks::mod_host& host);

} // namespace starspeed::games::long_ebb
