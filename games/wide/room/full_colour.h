#pragma once
// A room's backdrop in full colour (red, green, blue and alpha to a pixel, no palette): what is
// done to it once, before the room draws it.

#include "content/content.h"

#include <array>
#include <cstdint>
#include <vector>

namespace starspeed::games::room {

/// Lays the half-clear pixels of the full-colour `picture` on the colour `under`, as the renderer
/// would: each is then opaque, so that it may be drawn twice (the backdrop, then a walk-behind cut
/// from it) and look the same. Wholly clear pixels stay clear.
void lay_on(content::image& picture, const content::rgb& under);

/// The entries of one palette nearest to colours, as `render::nearest_entry` gives them, found
/// quickly for pictures of very many colours: what is worked out for one picture serves the next.
class nearest_entries {
public:
    explicit nearest_entries(const content::palette& colours) : colours_(colours) {}
    const content::palette& colours() const { return colours_; }
    std::uint8_t of(std::uint8_t r, std::uint8_t g, std::uint8_t b);

private:
    content::palette colours_;
    /// The entries that can be the nearest to a colour of each cube of 16 by 16 by 16 colours, in
    /// their order (empty: not worked out yet).
    std::array<std::vector<std::uint8_t>, 4096> near_;
};

/// The full-colour `picture` in the entries of `colours` nearest to its colours, for a renderer of
/// 256 colours; a pixel less than half opaque is entry 0, which is clear.
content::image in_entries(const content::image& picture, nearest_entries& colours);

} // namespace starspeed::games::room
