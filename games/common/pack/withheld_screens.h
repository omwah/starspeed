#pragma once
// A game's catalogue of screens without those its content cannot make.

#include "games/common/hooks/screen_catalog.h"
#include "games/common/supply/content_source.h"

#include <functional>
#include <memory>
#include <string_view>

namespace starspeed::games::pack {

/// Whether `content` holds what the catalogue's screen `name` is made from (see the table of what a
/// game's content gives the screens). A name it does not know is taken to be there.
bool content_makes(const supply::content_source& content, std::string_view name);

/// Where a catalogue finds the content of the game it serves (null: none is loaded yet, and
/// nothing is withheld).
using content_finder = std::function<const supply::content_source*()>;

/// `next`, without the names whose content the game lacks: they are not listed, and a screen of
/// one is not made (nothing of it is asked for).
std::unique_ptr<hooks::screen_catalog> withhold_screens(std::unique_ptr<hooks::screen_catalog> next,
                                                        content_finder content);

} // namespace starspeed::games::pack
