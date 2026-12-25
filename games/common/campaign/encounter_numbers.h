#pragma once
/// An encounter's changes put on the copies of a fight's numbers, and lent to the ship for as long
/// as the encounter lasts.

#include "games/common/combat/fight_world.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/screens/scenery_bodies.h"
#include "games/common/supply/encounter_numbers.h"

namespace starspeed::games::common {

/// Takes the top speed and the thrust of the player's ship to the encounter's percents, before the
/// pace is applied.
void number_encounter_world(const supply::encounter_numbers& numbers, combat::fight_world& world);

/// Makes each body named pull as hard as the encounter says.
void weigh_encounter_bodies(const supply::encounter_numbers& numbers,
                            screens::wide_scenery_bodies& bodies, screens::wide_sky_bodies& sky);

/// Fits, wears and strengthens `ship` as the encounter says. A bay the ship does not have, and an
/// item its socket does not take, are left out (the pack's check tells of them).
void lend_encounter_ship(const supply::encounter_numbers& numbers, combat::declared_ship& ship);

/// Takes what was lent back out of `ship`, `own` being the ship as it was just before: the bays
/// named are the ship's own again, with the damage they had; a lent part that is now in the spares
/// (or in another bay) goes with them; the hull is the ship's own, less what was lost since.
void return_encounter_ship(const supply::encounter_numbers& numbers, combat::declared_ship& ship,
                           const combat::declared_ship& own);

} // namespace starspeed::games::common
