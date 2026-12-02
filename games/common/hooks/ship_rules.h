#pragma once
/// The arithmetic of a game's own ship: what the fittings give, what a hit and a demand take away,
/// what a talk takes and restores, and the fuel a leg takes. A game whose ship is not the original
/// games' (`rules/ship.json`) replaces this service; the program provides the original games'
/// answer (the simple arithmetic of `combat::standard_ship`), which in a game with its own rules
/// stops the program when it is reached. Not settled.
#include "games/common/combat/ship_model.h"

namespace starspeed::games::hooks {

using combat::declared_ship;
using combat::ship_rules;

} // namespace starspeed::games::hooks
