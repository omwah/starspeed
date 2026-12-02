#pragma once
// The standing and stage rules of the first game's species: what each makes of the ship's doings in
// its first two clusters, and what a won fight there does to the standings.
#include "games/common/campaign/species.h"
#include "games/common/hooks/species_handlers.h"
#include "games/common/world/species_vars.h"

namespace starspeed::games::originals {

/// What the first three species make of what the ship has done to them in the first cluster (the
/// stage their conversations are at, and their standing).
void brood_takes_stock(common::species_bytes& bytes, const common::species_vars& of);
void cicisbeo_takes_stock(common::species_bytes& bytes, const common::species_vars& of);
void fel_takes_stock(common::species_bytes& bytes, const common::species_vars& of);

/// What a won fight in the second cluster does to the species' standings (each species' own sheet
/// of changes): `species` was fought at `level` (see `common::count_fight`); `talked_to` is that
/// the last conversation was with it; `live_of_index` is how many worlds the original counts for
/// the number `species - 2` (it asks about that number, not the species'). @return true if the
/// remains of the species that was fought last are to be cleared.
bool second_cluster_fight(common::species_bytes& bytes, const common::species_vars& of, int species,
                          int level, bool talked_to, int live_of_index, int last_species);

/// Registers the first game's stock rules (`brood`, `cicisbeo`, `fel`), by the names its data gives
/// the species.
void add_first_game_stock_rules(hooks::species_handlers& handlers);

} // namespace starspeed::games::originals
