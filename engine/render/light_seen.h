#pragma once
/// What a coloured light does to what it falls on, for every lamp that lights a surface: the lamps
/// of a room on its people, and those of models, shots, blasts and drives on the hulls near them.

#include <algorithm>
#include <array>
#include <cstddef>

namespace starspeed::render {

/// A light as it acts on a surface: the colour it lays on it, and how strong it is beside a white
/// light of the same energy, 0 to 1.
struct seen_light {
    std::array<float, 3> colour{};
    float strength = 0;
};

/// The least a light does, however dark its colour is to the eye (a pure blue), beside a white one.
inline constexpr float least_seen = 0.4f;
/// How far the colour of a light of one pure colour is taken toward white.
inline constexpr float softened = 0.3f;

/// How a light of `colour` (each part 0 to 1) acts. Two things differ between lights of one energy:
///  - The eye takes green for much brighter than red, and red than blue: a light is as strong as
///    it looks bright.
///  - A surface sends back some of every colour, and the eye grows used to the colour of the light
///    it sees by: the stronger a light's colour, the more of white it acts with, so that it tints
///    a thing and does not give it a colour of its own. Pale lights (a warm lamp) hardly change.
/// The brightest part of the colour is kept as it is; a white light acts as it always did.
constexpr seen_light light_seen(const std::array<float, 3>& colour) {
    const float most = std::max({colour[0], colour[1], colour[2]});
    if (!(most > 0))
        return {};
    const float least = std::min({colour[0], colour[1], colour[2]});
    const float bright = (0.299f * colour[0] + 0.587f * colour[1] + 0.114f * colour[2]) / most;
    const float pure = (most - least) / most;
    const float whiter = softened * pure * pure;
    seen_light out;
    for (std::size_t c = 0; c < 3; ++c)
        out.colour[c] = colour[c] + (most - colour[c]) * whiter;
    out.strength = least_seen + (1 - least_seen) * bright;
    return out;
}

} // namespace starspeed::render
