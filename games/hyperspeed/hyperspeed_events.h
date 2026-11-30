#pragma once
#include "games/common/world/species_vars.h"

#include <cstdint>
#include <map>
#include <string>

namespace starspeed::games::hyperspeed {


/// What Hyperspeed's species take stock of whenever a conversation opens: from the bytes of the
/// species' records (the standings, who has been met, the one-time events the conversations
/// leave behind) the stage of the expedition (`conversation_stage`, `expedition_stage`, `fel_contact_stage`) and the
/// species' standings are worked out, and the one-time events are cleared.
/// The bytes are named as the conversations name them (see `world_fields.json`).
void hyperspeed_species_events(std::map<std::string, std::int64_t>& vars,
                               const common::species_vars& of);
/// The parts of the above, in its order: what each of the first three species makes of the table of
/// events, and the clearing of the table.
void event_brood_takes_stock(std::map<std::string, std::int64_t>& vars,
                             const common::species_vars& of);
void event_cicisbeo_takes_stock(std::map<std::string, std::int64_t>& vars,
                                const common::species_vars& of);
void event_fel_takes_stock(std::map<std::string, std::int64_t>& vars,
                           const common::species_vars& of);
void clear_events(std::map<std::string, std::int64_t>& vars);

/// The end of a talk with a species: its first three tally bytes are cleared and the other sixteen are added into its
/// record's counters (and cleared).
void hyperspeed_settle_tally(std::map<std::string, std::int64_t>& vars, int species);

} // namespace starspeed::games::hyperspeed
