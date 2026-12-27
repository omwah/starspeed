#pragma once
/// Particles: specks, streaks and puffs drawn once over a finished layer of meshes, each hidden by
/// what its pass drew nearer than it. They are drawn on a picture of their own, their colour times
/// their coverage (so that one may be half clear over what is behind the meshes), and that picture
/// is laid over the layer. A GPU does the same with particle.vert, particle.frag and lay.frag.

#include "render/gpu_surface.h"

#include <cstdint>
#include <span>

namespace starspeed::render {

/// How much of a pixel whose middle is at (`x`, `y`) the particle covers, 0 to 1: a dot or a
/// streak has a hard edge softened over one pixel, a streak is fainter by thirds towards its tail,
/// and a puff has three steps from its middle out.
float particle_cover(const gpu_particle& p, float x, float y);

/// Draws `particles` in their order on `rgba` (`width` x `height` pixels, four bytes each, colour
/// times coverage), inside `scissor`, where `depth` (as many floats as pixels, the nearer the
/// larger; none: nothing hides them) is not nearer than theirs. The rows are shared among threads;
/// the bytes are the same with any number of them.
void paint_particles(std::span<const gpu_particle> particles, const rect& scissor,
                     std::span<const float> depth, std::uint8_t* rgba, int width, int height);

/// The box round every pixel inside `within` that `particles` may reach (0 wide: none).
rect particles_box(std::span<const gpu_particle> particles, const rect& within);

/// Lays the pixels in `box` of `particles` (as `paint_particles` left them) over `rgba`, a layer of
/// the same size (`width` x `height`) whose alpha is the share of the pixel that is drawn, and
/// leaves them clear in `particles`, for the next that are drawn there.
void lay_particles(std::uint8_t* particles, std::uint8_t* rgba, int width, int height,
                   const rect& box);

} // namespace starspeed::render
