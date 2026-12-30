#pragma once
// The palette entries the pictures of an animation or of a sprite are drawn in, for a screen that
// looks for entries nothing on it uses (ui/colour_places.h).

#include "formats/original/pan.h"
#include "games/common/animation/sprite.h"

#include <bitset>

namespace starspeed::games::screens {

/// Those of an animation: its own picture's and all its sprites'.
std::bitset<256> entries_drawn(const formats::pan_file& pan);
/// Those of a sprite's frames and its layers'.
std::bitset<256> entries_drawn(const animation::sprite_sheet& sheet);

} // namespace starspeed::games::screens
