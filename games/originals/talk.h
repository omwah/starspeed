#pragma once
// What the original games' conversations ask for beyond the common actions: the species they send
// the ship after, the words they set into a text, the colours of the translator's picture.
#include "games/common/dialog/dialog.h"
#include "games/common/hooks/species_handlers.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace starspeed::games::originals {

/// The Cicisbeo of the first two clusters show how they regard the ship in the colours of their
/// picture: the runs for a standing (none below 7, nor past 24; the byte is read as a signed
/// number).
std::vector<dialog::colour_run> standing_colours(std::uint8_t standing);

/// The species the Thoth of the third cluster send the ship after: systems are drawn until one is
/// free, marked 2, and of a species they will name. -1 if the cluster has none such.
int draw_scout_target(const std::vector<dialog::seen_system>& systems,
                      const std::function<unsigned()>& next);

/// The actions, words and variables of the original games' conversations.
hooks::species_handlers::talk_extras talk_extras();

} // namespace starspeed::games::originals
