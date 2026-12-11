#pragma once
/// A fight's pace (`pace_percent` of `rules/fight_world.json`): one number that makes everything
/// that flies in a wide fight faster, and the distances it flies over longer by as much, so that
/// what takes a second still takes a second.
#include "games/common/combat/fight_numbers.h"
#include "games/common/combat/fight_shape.h"
#include "games/common/combat/fight_world.h"

namespace starspeed::games::combat {

/// `value` at `pace` percent, rounded toward zero.
constexpr int at_pace(int value, int pace) {
    return static_cast<int>(static_cast<long long>(value) * pace / 100);
}

/// Takes the numbers of a fight, as the game gives them, to the pace of `world`
/// (`fight_world::pace_percent`; 100 changes nothing). To be done once, to the copies a fight is
/// made from. `world.pace_percent` is left as it is: the world, the screen and the species' scripts
/// read it for what is not among these numbers.
///
/// Multiplied by the pace: the speeds (of the player's ship, the craft and probe it launches, its
/// gun's and the barrels' bolts, the recall, the Wingman (its holding of the ship too), and what a
/// meeting reads as standing still or approaching), the accelerations (the main drive, the
/// maneuvering thrusters, the thrust cancelling, a launched craft's own drive) and the distances
/// that are flown or seen over (how far a bolt is aimed, the leash, where a fleeing ship is gone,
/// the sights, the Gunner's and the Wingman's reach).
///
/// Left as they are: times (lives of shots, cooldowns, timers), turns, sizes and places on a hull,
/// hit points, damage and the speeds a ram's cost is worked out from, masses, the push a craft is
/// put out of its bay with, what bumps, hits and blasts show and do, the escape pod, scenery and
/// gravity.
///
/// Also done here: every ship at `ship_speed_percent` (100: nothing is changed), whatever the pace
/// is, before it. Multiplied by it: the player's ship's top speed (`player_speed_percent`), thrust
/// (`thrust_accel`) and retro catch-up (`throttle_catch_up`); each launched craft's `speed`,
/// `top_speed` and `accel` (the top speed cut at 32767 speed units, as the player's is, and the
/// acceleration with it); the speeds the recall and the Wingman fly a craft or the tug at
/// (`recall_speed`, `wingman_speed`, `wingman_tug_speed`; the Wingman's step is read at it where
/// it is taken). A species written in Lua reads `fight.ship_speed` for its own ships. Not shots,
/// the probe, turns, the thrusters' speeds, `recall_close_speed`, distances, times, masses or
/// what a ram costs: a ship takes the same time to its top speed and to stop, over that many
/// times the distance. `world.ship_speed_percent` is left as it is.
void apply_pace(fight_numbers& numbers, fight_world& world, fight_shape& shape);

} // namespace starspeed::games::combat
