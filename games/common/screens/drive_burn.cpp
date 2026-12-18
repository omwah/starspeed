// The burn of a ship's drive (see the header). The flame is a hollow shell of turned rings, open at
// its tail: from the side it is white hot at the bell and goes to the glow's colour and then dark
// along its length; from behind, through its open tail, its inner walls and the throat's disc are
// seen, so that its middle is the brightest there too. A small change of length and a half turn of
// its sides from one phase to the next makes it flicker, each glow out of step with the next.
#include "games/common/screens/drive_burn.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace starspeed::games::screens {

namespace {

/// Sides of each ring.
constexpr int sides = 12;

/// A flame's length and width at each phase, in hundredths.
constexpr std::array<int, drive_burn_phases> phase_length{100, 93, 105, 96};
constexpr std::array<int, drive_burn_phases> phase_width{100, 104, 97, 102};

/// `c` taken `share` (0 to 1) of the way to white, then times `bright`.
std::array<float, 4> shade(const std::array<std::uint8_t, 3>& c, double share, double bright) {
    std::array<float, 4> out{0, 0, 0, 1};
    for (std::size_t k = 0; k < 3; ++k) {
        const double v = (c[k] + (255.0 - c[k]) * share) * bright / 255.0;
        out[k] = static_cast<float>(std::clamp(v, 0.0, 1.0));
    }
    return out;
}

/// A ring: how far back from the glow's point, and its radius.
struct ring {
    double back, radius;
};

} // namespace

int drive_burn_length(int radius, int level) {
    const int k = std::clamp(level, 0, 100);
    return std::max(1, radius) * (250 + 95 * k / 10) / 100;
}

present::mesh_model drive_burn(std::span<const cinematic_glow> glows, int level, int phase,
                               std::span<const std::array<std::uint8_t, 3>> colours) {
    present::mesh_model out;
    // Each flame's bands from the throat to the tail, a part each: the throat (with the disc that
    // closes it) and the band out of the bell are lamps.
    constexpr std::size_t bands = 6;
    const auto step = [](int p) {
        return static_cast<std::size_t>(((p % drive_burn_phases) + drive_burn_phases) %
                                        drive_burn_phases);
    };
    for (std::size_t g = 0; g < glows.size(); ++g) {
        const auto& glow = glows[g];
        const int at_level = glow.throttle ? std::clamp(level, 0, 100) : 100;
        if (at_level <= 0)
            continue;
        const double k = at_level / 100.0;
        const auto colour =
            g < colours.size() ? colours[g] : std::array<std::uint8_t, 3>{255, 255, 255};
        const std::array<std::array<float, 4>, bands> band_colour{
            shade(colour, 0.55 + 0.4 * k, 1.0), shade(colour, 0.4 + 0.4 * k, 1.0),
            shade(colour, 0.2 + 0.3 * k, 1.0),  shade(colour, 0.0, 0.8 + 0.2 * k),
            shade(colour, 0.0, 0.5 + 0.2 * k),  shade(colour, 0.0, 0.25 + 0.15 * k)};
        const auto turn = step(phase + static_cast<int>(g));
        const double r = std::max(1, glow.radius) * phase_width[turn] / 100.0;
        const double length = drive_burn_length(glow.radius, at_level) * phase_length[turn] / 100.0;
        const double out_of_bell = 0.45 * r;
        const double reach = std::max(length, out_of_bell * 2) - out_of_bell;
        // (Past the bell the rings swell and shrink by turns, a twentieth, the other way each
        // phase.)
        const auto wobble = [&](std::size_t n) { return ((n + turn) % 2 == 0 ? 1.05 : 0.95) * r; };
        const std::array<ring, bands + 1> rings{{{0.0, 0.62 * r},
                                                 {out_of_bell, 0.84 * r},
                                                 {out_of_bell + reach * 0.1, 0.9 * wobble(2)},
                                                 {out_of_bell + reach * 0.28, 0.78 * wobble(3)},
                                                 {out_of_bell + reach * 0.48, 0.58 * wobble(4)},
                                                 {out_of_bell + reach * 0.7, 0.36 * wobble(5)},
                                                 {out_of_bell + reach, 0.1 * r}}};
        // (Every other phase the rings are turned half a side.)
        const double start = (turn % 2) * std::numbers::pi / sides;
        // A point of the ship (x right, y ahead, z up) in the model's space (x right, y up, z
        // astern).
        const auto point = [&](double across, double up, double back) {
            render::gpu_vertex v;
            v.x = static_cast<float>(glow.at.x + across);
            v.y = static_cast<float>(glow.at.z + up);
            v.z = static_cast<float>(-(glow.at.y - back));
            const double length_out = std::hypot(across, up);
            if (length_out > 0)
                v.nx = static_cast<float>(across / length_out),
                v.ny = static_cast<float>(up / length_out), v.nz = 0;
            return v;
        };
        const auto ring_point = [&](const ring& rg, int side) {
            const double a = start + 2.0 * std::numbers::pi * side / sides;
            return point(rg.radius * std::cos(a), rg.radius * std::sin(a), rg.back);
        };
        std::array<present::mesh_model::part, bands> parts;
        parts[0].lamp = parts[1].lamp = true;
        for (std::size_t b = 0; b < bands; ++b) {
            auto& part = parts[b];
            for (int s = 0; s < sides; ++s) {
                const auto first = static_cast<std::uint32_t>(part.points.size());
                part.points.push_back(ring_point(rings[b], s));
                part.points.push_back(ring_point(rings[b], s + 1));
                part.points.push_back(ring_point(rings[b + 1], s + 1));
                part.points.push_back(ring_point(rings[b + 1], s));
                for (const std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u})
                    part.indices.push_back(first + i);
            }
        }
        // The throat's disc, closing the flame at the bell.
        auto& throat = parts[0];
        const auto middle = static_cast<std::uint32_t>(throat.points.size());
        auto centre = point(0, 0, 0);
        centre.nx = 0, centre.ny = 0, centre.nz = 1;
        throat.points.push_back(centre);
        for (int s = 0; s < sides; ++s) {
            const auto first = static_cast<std::uint32_t>(throat.points.size());
            throat.points.push_back(ring_point(rings[0], s));
            throat.points.push_back(ring_point(rings[0], s + 1));
            for (const std::uint32_t i : {middle, first + 1, first})
                throat.indices.push_back(i);
        }
        for (std::size_t b = 0; b < bands; ++b) {
            parts[b].colour = band_colour[b];
            out.parts.push_back(std::move(parts[b]));
        }
    }
    return out;
}

} // namespace starspeed::games::screens
