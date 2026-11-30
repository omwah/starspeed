#pragma once
#include "ext/context.h"
#include "ext/registry.h"
#include "games/common/hooks/species_handlers.h"

#include <memory>

namespace starspeed::games::hyperspeed {

/// The behaviour this game's species data names.
hooks::species_handlers shipped_species_handlers();

/// Wraps the rules where this game's differ from the common ones; `handlers` is where the species'
/// named behaviour is looked up. Its module calls this.
void decorate_rules(ext::context& context, std::shared_ptr<const hooks::species_handlers> handlers);

/// A registry holding the common rules with this game's over them, for a game that runs without
/// modules.
std::shared_ptr<ext::registry> default_rules();

} // namespace starspeed::games::hyperspeed
