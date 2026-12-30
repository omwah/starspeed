#pragma once
// What the ending is put together on when something of it is in full colour. (An ending of palette
// pictures alone is put together from colour numbers, in `ending_screen`.)

#include "content/content.h"
#include "core/layout.h"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace starspeed::games::common {

/// A picture of a pixel to a unit that palette pictures and full-colour ones are laid on, one over
/// another. It is made in full colour, or, for a display of 256 colours, in palette entries: a
/// pixel in full colour then takes the entry nearest what it comes to over what is under it.
class ending_canvas {
public:
    using colours = std::array<content::rgb, 256>;

    /// Starts a picture of `space`'s size, all of it entry 0 of `of`; in palette entries if
    /// `in_entries`. No pixel in full colour takes one of the entries `moving`, whose colours
    /// change while the picture stays.
    void begin(const core::layout_space& space, const colours& of, bool in_entries,
               const std::bitset<256>& moving);
    /// A unit in the colour of `entry` (outside the picture: nothing).
    void dot(int x, int y, std::uint8_t entry);
    /// Lays `picture` with its corner at (`x`, `y`). Entry 0 of a palette picture is clear; one in
    /// full colour is laid by its alpha, times `strength` of 255.
    void lay(int x, int y, const content::image& picture, int strength = 255);

    const content::image& picture() const { return picture_; }
    /// The part of the picture (in full colour) at (`x`, `y`), `width` by `height` units, all of
    /// it within the picture, with `alpha` for its alpha.
    content::image part(int x, int y, int width, int height, std::uint8_t alpha) const;

private:
    std::uint8_t nearest(const content::rgb& wanted);

    content::image picture_;
    colours colours_{};
    std::bitset<256> moving_;
    /// The entries looked for so far, by the six upper bits of each part (empty: none yet).
    std::vector<std::int16_t> nearest_;
};

} // namespace starspeed::games::common
