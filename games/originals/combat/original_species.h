#pragma once
// The enemy species of the two original games: what builds each one's rules, and the book of their
// ships' numbers.
#include "games/common/combat/ship_stats.h"
#include "games/common/combat/species_makers.h"

namespace starspeed::games::combat {

/// The book of the original games' ships' numbers (`ship_stats.json`, which the original has in its
/// code).
const stats_book& original_stats_book();

/// The makers of the original games' enemy species: those that need nothing but their code, and (by
/// name only, with the code that builds them) the five built from the player's data files.
const species_makers& original_species_makers();

} // namespace starspeed::games::combat
