#pragma once
/// The picture a ball is painted from (a mesh's `"ball"`), and looking up in it: a smooth world
/// whose colours are in a picture in place of its triangles.
///
/// The picture a pack gives is the six sides of a cube one under another, `side` pixels wide and
/// `6 * side` high, in the order +x, -x, +y, -y, +z, -z of the model's own axes (glTF's), each
/// side as a cube map has it. It is a PNG in full colour (or grey), each pixel the colour the ball
/// has there full in the sun, which the light makes darker; or one with a palette of runs of eight
/// tones, one run for each ground, from its night to full in the sun, a pixel's ground being its
/// index divided by 8.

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

/// Whether a ball can be painted from `picture`, of which only its size, its format and its palette
/// are looked at (as `formats::describe_png` tells them); if not, what is wrong.
core::result<void> ball_picture_fits(const content::image& picture);

/// The picture `picture` as the painters keep it, and smaller copies of it, the largest first: what
/// both the software painter and the GPU's shader read. A picture of another form is refused,
/// saying what is wrong.
///
///  - Of one in full colour or grey each level is an RGBA picture `side` wide and `6 * side` high,
///    solid whatever was clear in it; a pixel of a smaller copy is the mean of its four.
///  - Of one with a palette each is an RGBA picture `side / 4` wide whose bytes, taken in order,
///  are
///    first the grounds' numbers, a byte a pixel, `side` to a row and the six sides one after
///    another, and after them (from the byte `6 * side * side`) the 256 colours of the runs, four
///    bytes each; a pixel of a smaller copy is the ground most of its four have.
core::result<std::vector<content::image>> ball_levels(const content::image& picture);

/// Whether a level of `ball_levels` holds colours, and no grounds.
inline bool ball_in_colour(const content::image& level) {
    return level.height == 6 * level.width; // (the other kind has 24 rows and more to a column)
}

/// The side of the cube a level of `ball_levels` holds.
inline int ball_side_of(const content::image& level) {
    return ball_in_colour(level) ? level.width : level.width * 4;
}

/// The colour of tone `tone` (0 to 7) of the ground a level of `ball_levels` has towards `x`, `y`,
/// `z` (the model's own axes, as glTF has them; any length but 0).
std::array<std::uint8_t, 3> ball_colour(const content::image& level, double x, double y, double z,
                                        std::size_t tone);

/// The colour a level that is `ball_in_colour` has there, full in the sun.
std::array<std::uint8_t, 3> ball_full_colour(const content::image& level, double x, double y,
                                             double z);

/// How much of that colour shows at the place `along` of the tones (0 to 7, as a ground's run has
/// them): evenly from `night`, the part of it that the night side shows, to all of it.
inline float ball_light(float along, float night) {
    return night + (1 - night) * along / static_cast<float>(ball_tones - 1);
}

} // namespace starspeed::games::present
