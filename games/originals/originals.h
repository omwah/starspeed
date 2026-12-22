#pragma once
// What the two original games share: their enemy species and the book of their ships' numbers,
// which each game's module registers, and the rules a campaign runs on when no modules do.
#include "ext/context.h"
#include "ext/registry.h"
#include "games/common/hooks/mod_host.h"
#include "games/common/hooks/species_handlers.h"

#include <functional>
#include <memory>

namespace starspeed::games::originals {

/// Names the places among the world's variables that the original games give names of their own
/// (the fields single species name for themselves, and the places the program also knows by name).
/// Idempotent.
void install_world_fields();

/// Registers the original games' enemy species with the module being loaded: the makers of the
/// species that need nothing but code, the builders of those made from the player's data files, and
/// the book of their ships' numbers.
void register_species(hooks::mod_host& host);

/// Registers the actions, words and variables of the original games' conversations (both games').
void register_talk(hooks::mod_host& host);

/// Registers the first game's rules with the module being loaded: the stock rules its species' data
/// names, and what a won fight of its second cluster does to the species' standings.
void register_first_game_rules(hooks::mod_host& host);

/// As `common::default_rules`, with the original games' species and presentation. For a campaign
/// that runs without modules.
std::shared_ptr<ext::registry>
default_rules(const std::function<void(ext::context&)>& more = {},
              std::shared_ptr<hooks::species_handlers> handlers = {});

} // namespace starspeed::games::originals
