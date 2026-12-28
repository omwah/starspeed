#pragma once
/// What a surface of a mesh is made of, as both painters take it, and the order its colour is
/// worked out in. The GPU painter's `mesh.frag` follows the same order:
///
///   1. the light amount: how far the face is turned to the light;
///      Shadows and lamps are in it;
///   2. the colour: the base colour lit by that amount, or the step of the colour run it picks;
///   3. a pattern: the colour made a little lighter or darker, or moved towards the next step of
///      the run (see pattern.h);
///   4. a marking over it, in the same light;
///   5. shine.
///
/// (A lamp's glow is laid over the finished picture afterwards.)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::render {

/// The light every face has, and the part that comes from facing the light.
inline constexpr float ambient_light = 0.35f, diffuse_light = 0.65f;

/// The most colours a colour run has.
inline constexpr std::size_t most_run_steps = 8;

struct surface {
    std::array<float, 4> colour{1, 1, 1, 1}; ///< the base colour
    /// A colour run (none, or one to eight colours of red, green and blue): where the view is
    /// lit the face shows one of these as it stands and not the base colour times the light: the
    /// first turned from the light (and for a run of one, always), else the entry
    /// `1 + min(N - 2, floor(t * (N - 1)))` for `t`, how far the face is turned to the light.
    /// So a face has a night colour of its own, and a lamp on a night side is a bright first
    /// entry. Not used by a lamp, nor where the view is not lit.
    std::vector<std::array<std::uint8_t, 3>> run;
    /// The light moves evenly along the run (`run_place`), and from point to point as their normals
    /// have it, in place of a step to a face: a world, whose light has no bands.
    bool smooth = false;
    /// A lamp: drawn at full brightness, and given a soft glow by the painters.
    bool lamp = false;
    /// It gives light itself (a sun): no lamp or shadow falls on it. Only a surface with a pattern
    /// laid as a sun's says so.
    bool gives_light = false;
    /// How much it catches the light, 0 (dull) to 1: hard glints of the sun and of lamps, drawn by the
    /// GPU painter alone and only where the view is lit by them (`view3d::shine`).
    float shine = 0;
    /// The model's name for the material (empty: none), by which a pack can say which part of a
    /// model it means.
    std::string material;

    /// Whether the light picks its colour from the run, where the view is `lit`.
    bool stepped(bool lit) const { return lit && !lamp && !run.empty(); }
};

/// The entry of a colour run of `steps` (at least 1) that a face shows which is turned `towards`
/// the light (1: straight at it; 0 or under: away from it).
inline std::size_t run_entry(std::size_t steps, double towards) {
    if (steps < 2 || !(towards > 0))
        return 0;
    const auto last = static_cast<double>(steps - 2);
    return 1 + static_cast<std::size_t>(
                   std::min(std::floor(towards * static_cast<double>(steps - 1)), last));
}

/// The place on a run of `steps` (its entries at whole numbers) of a `smooth` surface turned
/// `towards` the light: evenly from the first entry, its night, to the last, through the middle of
/// each stretch `run_entry` gives one entry to. So the light begins half a step before the edge of
/// the night, and the edge is not seen as a line. (A `towards` that is not a number is the night.)
inline double run_place(std::size_t steps, double towards) {
    if (steps < 2 || std::isnan(towards))
        return 0;
    const auto last = static_cast<double>(steps - 1);
    return std::clamp(towards * last + 0.5, 0.0, last);
}

/// The colour (red, green, blue) of a flat face of `of`, where the view is `lit` and the face is
/// turned `towards` the light (none: it has no facing, as a triangle with no area, and is taken at
/// full light, or at the first entry of its run). `towards` is not used for a lamp nor where the
/// view is not lit.
inline std::array<std::uint8_t, 3> face_colour(const surface& of, bool lit,
                                               std::optional<double> towards) {
    const bool shaded = lit && !of.lamp && towards.has_value();
    if (of.stepped(lit) && of.smooth && shaded) {
        const auto steps = std::min(of.run.size(), most_run_steps);
        const double along = run_place(steps, *towards);
        const auto low = static_cast<std::size_t>(along);
        const auto &a = of.run[low], &b = of.run[std::min(low + 1, steps - 1)];
        std::array<std::uint8_t, 3> colour{};
        for (std::size_t ch = 0; ch < 3; ++ch)
            colour[ch] = static_cast<std::uint8_t>(
                std::lround(a[ch] + (b[ch] - a[ch]) * (along - static_cast<double>(low))));
        return colour;
    }
    if (of.stepped(lit)) // (a colour run's entry is written as it stands)
        return of.run[shaded ? run_entry(std::min(of.run.size(), most_run_steps), *towards) : 0];
    const float light =
        shaded ? std::min(1.0f, ambient_light +
                                    diffuse_light * static_cast<float>(std::max(0.0, *towards)))
               : 1.0f;
    std::array<std::uint8_t, 3> colour{};
    for (std::size_t ch = 0; ch < 3; ++ch)
        colour[ch] = static_cast<std::uint8_t>(
            std::lround(std::clamp(of.colour[ch] * light, 0.0f, 1.0f) * 255.0f));
    return colour;
}

} // namespace starspeed::render
