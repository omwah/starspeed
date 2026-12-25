#pragma once
/// The picture a ball is painted from (a mesh's `"ball"`), and looking up in it: a smooth world
/// whose colours are in a picture in place of its triangles.
///
/// The picture a pack gives is the six sides of a cube one under another, `side` pixels wide and
/// `6 * side` high, in the order +x, -x, +y, -y, +z, -z of the model's own axes (glTF's), each
/// side as a cube map has it. It is a PNG with a palette of runs of eight tones, one run for each
/// ground, from its night to full in the sun; a pixel's ground is its index divided by 8.

#include "content/content.h"
#include "core/error.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace starspeed::games::present {

/// The tones of each ground's run.
inline constexpr std::size_t ball_tones = 8;
/// The sides a ball's picture may have: powers of two from the first to the second.
inline constexpr int ball_side_least = 16, ball_side_most = 2048;
/// The side below which no smaller copy of a picture is made.
inline constexpr int ball_side_smallest_copy = 32;

/// The picture `picture` as the painters keep it, and smaller copies of it (each pixel the ground
/// most of its four have), the largest first. Each is an RGBA picture `side / 4` wide whose bytes,
/// taken in order, are first the grounds' numbers, a byte a pixel, `side` to a row and the six
/// sides one after another, and after them (from the byte `6 * side * side`) the 256 colours of
/// the runs, four bytes each: what both the software painter and the GPU's shader read. A picture
/// of another form is refused, saying what is wrong.
core::result<std::vector<content::image>> ball_levels(const content::image& picture);

/// The side of the cube a level of `ball_levels` holds.
inline int ball_side_of(const content::image& level) {
    return level.width * 4;
}

/// The colour of tone `tone` (0 to 7) of the ground a level of `ball_levels` has towards `x`, `y`,
/// `z` (the model's own axes, as glTF has them; any length but 0).
std::array<std::uint8_t, 3> ball_colour(const content::image& level, double x, double y, double z,
                                        std::size_t tone);

} // namespace starspeed::games::present
