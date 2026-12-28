#pragma once
// A room's backdrop in full colour (red, green, blue and alpha to a pixel, no palette): what is
// done to it once, before the room draws it.

#include "content/content.h"

namespace starspeed::games::room {

/// Lays the half-clear pixels of the full-colour `picture` on the colour `under`, as the renderer
/// would: each is then opaque, so that it may be drawn twice (the backdrop, then a walk-behind cut
/// from it) and look the same. Wholly clear pixels stay clear.
void lay_on(content::image& picture, const content::rgb& under);

/// The full-colour `picture` in the entries of `colours` nearest to its colours, for a game drawn
/// in 256 colours; a pixel less than half opaque is entry 0, which is clear.
content::image in_entries(const content::image& picture, const content::palette& colours);

} // namespace starspeed::games::room
