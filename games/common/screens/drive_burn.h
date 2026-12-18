#pragma once
/// The burn of a ship's drive: a flame out of the stern at each of the ship's glows
/// (`layouts/cinematic.json`), made as a mesh in the ship's own model space, so that it is drawn
/// with the ship, in its place and turned as it is, in the same pass: the hull hides the flame
/// wherever the hull is nearer, as it hides any part of itself, on every painter of meshes.

#include "games/common/present/mesh_painter.h"
#include "games/common/screens/cinematic_layout.h"

#include <array>
#include <cstdint>
#include <span>

namespace starspeed::games::screens {

/// How many shapes a burn flickers through, and how many ticks each is shown.
inline constexpr int drive_burn_phases = 4;
inline constexpr int drive_burn_ticks_a_phase = 2;

/// The shape a burn has at `tick` (0 to `drive_burn_phases` - 1): it goes through them in turn.
constexpr int drive_burn_phase(std::int64_t tick) {
    const auto step = tick / drive_burn_ticks_a_phase;
    return static_cast<int>(((step % drive_burn_phases) + drive_burn_phases) % drive_burn_phases);
}

/// The burn of the glows `glows` at `level` per cent (1 to 100; a glow that is not the throttle's
/// burns whole whatever the level), at flicker `phase`, each glow's flame in `colours` (one a glow,
/// red, green and blue; a glow with none is white). A glow's `at` is the point of the ship (x to
/// its right, y ahead, z up) the flame comes out of, within the bell, and its `radius` the size of
/// the flame there: the flame runs back from it along the ship, from 2.5 to 12 radii long as the
/// level goes from nothing to whole, widening as it leaves the bell and drawn in toward its tail,
/// white hot in its throat and its own colour along it, darker toward its tail, and brighter as the
/// level rises. Its throat and the band out of the bell are lamps, so the painters give them their
/// glow where they are in sight. The faces are to be drawn unlit, each in its colour as it stands.
present::mesh_model drive_burn(std::span<const cinematic_glow> glows, int level, int phase,
                               std::span<const std::array<std::uint8_t, 3>> colours);

/// How long a burn at `level` of a glow of `radius` is, in units, before its flicker (see
/// `drive_burn`).
int drive_burn_length(int radius, int level);

} // namespace starspeed::games::screens
