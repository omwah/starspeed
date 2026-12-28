#pragma once
/// The pictures laid on the surfaces of meshes: grey patterns that make a surface's own colour a
/// little lighter or darker (`detail`), pictures in place of its colour (`colour`) and markings
/// laid once at a place (`mark`). Each is kept with its smaller copies, which both painters read,
/// so that a surface far off does not shimmer. A detail pattern is balanced: on the whole it
/// changes nothing, and its smallest copy is exactly the grey that changes nothing.
///
/// Where a pattern stands in the order a surface's colour is worked out in: see surface.h.

#include "content/content.h"
#include "core/error.h"
#include "render/surface.h"

#include <array>
#include <cstdint>
#include <vector>

namespace starspeed::render {

/// The least and the most pixels of a side of a pattern (a power of two).
inline constexpr int pattern_side_least = 16, pattern_side_most = 1024;

/// The grey of a detail pattern that changes nothing.
inline constexpr int middle_grey = 128;

struct pattern {
    enum class kind : std::uint8_t { detail, colour, mark };
    kind what = kind::detail;
    /// Its picture is the six squares of a cube, one under another, and is looked up by the
    /// direction from the model's middle: right, left, up, down, astern, ahead (the game's axes +x,
    /// -x, +y, -y, +z, -z), each as a cube map of a graphics card has it.
    bool round = false;
    /// The picture and its smaller copies, the largest first, each half the one before it each
    /// way, down to one pixel. Of a detail pattern a byte a pixel (indexed8, no palette); of the
    /// others RGBA, the colour of a marking times its alpha.
    std::vector<content::image> levels;

    int width() const { return levels.empty() ? 0 : levels.front().width; }
    /// Of one of its squares, where it is `round`.
    int height() const { return levels.empty() ? 0 : levels.front().height / (round ? 6 : 1); }
};

/// The most a picture's grey may lie off `middle_grey` on the whole to be a detail pattern.
/// (What it lies off by is taken away as it is read.)
inline constexpr double grey_balance_most = 24;

/// How far, on the whole, the greys of `picture` lie from `middle_grey`. The colours are taken as
/// their mean.
double grey_balance(const content::image& rgba);

/// Whether a pixel of `rgba` is coloured (its red, green and blue apart by more than 2).
bool has_colour(const content::image& rgba);

/// Makes a pattern of the RGBA picture `rgba`. Its sides are to be powers of two from
/// `pattern_side_least` to `pattern_side_most`, or, of a detail pattern, its height six times its
/// width: that one is `round`. Anything else is refused, saying what is accepted.
core::result<pattern> make_pattern(const content::image& rgba, pattern::kind what);

/// The four channels of a pattern at a place: a detail pattern gives how far it lies from middle
/// grey, -1 to 1, in the first.
using pattern_value = std::array<float, 4>;

/// The pattern at (`u`, `v`) (one repeat from 0 to 1; a marking is not repeated: past its edge is
/// nothing), taken evenly between the pixels about the place and between the two copies about
/// `level` (0: the picture itself).
pattern_value sample(const pattern& p, float u, float v, float level);

/// The same of a `round` pattern in the direction (`x`, `y`, `z`) (of any length, not zero).
pattern_value sample_round(const pattern& p, float x, float y, float z, float level);

/// How the pattern of a surface is laid: on its flat faces, or by the direction from the model's
/// middle; and that on a body that gives light itself (a sun), where it fades towards the edge.
/// `whole` is `round` with no fading towards the night, which a device is told in a view that is
/// not lit (no surface has it). The shaders know these by their numbers (pattern.glsl).
enum class pattern_lay : std::uint8_t { faces, round, sun, whole };

/// The lowest place on the run of `of` that a pattern may darken a lit face to: its night colour,
/// where that is no brighter than the entry above it (a lamp lit at night is not brought out by day).
float lowest_on_run(const surface& of);

/// The colour of a face of `of` (0 to 1) with `detail` (how far its pattern takes it: its greys
/// times its strength: entries of a run, or shares of a plain colour), a picture `over` it (its
/// colour times its alpha, and that; a marking or a colour pattern) where the view is `lit` and the
/// face turned `towards` the light. Without either it is `face_colour`'s, to the byte.
std::array<std::uint8_t, 3> patterned_colour(const surface& of, bool lit,
                                             std::optional<double> towards, float detail,
                                             const pattern_value& over);

} // namespace starspeed::render
