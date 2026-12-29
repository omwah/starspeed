#pragma once
/// Panes: triangles of tinted glass drawn once over a finished layer of meshes, each hidden by what
/// its pass drew nearer than it, on the picture its particles are drawn on after them (see
/// `particles.h`). A GPU does the same with pane.vert, pane.frag and lay.frag.

#include "render/gpu_surface.h"

#include <cstdint>
#include <span>

namespace starspeed::render {

/// Draws `panes` in their order on `rgba` (`width` x `height` pixels, four bytes each, colour times
/// coverage), inside `scissor`, where `depth` (as many floats as pixels, the nearer the larger;
/// none: nothing hides them) is not nearer than theirs. A pixel is a pane's where its middle is
/// inside, so that two panes with an edge in common never share a pixel nor leave one between them.
/// The rows are shared among threads; the bytes are the same with any number of them.
void paint_panes(std::span<const gpu_pane> panes, const rect& scissor, std::span<const float> depth,
                 std::uint8_t* rgba, int width, int height);

/// Puts `panes` in the order they are laid over one another in, whichever models they are of: the
/// furthest first, each by the mean nearness of its corners; those as far stay as they were.
void far_to_near(std::span<gpu_pane> panes);

/// The box round every pixel inside `within` that `panes` may reach (0 wide: none).
rect panes_box(std::span<const gpu_pane> panes, const rect& within);

/// The box round both; of one that is 0 wide, the other.
rect around(const rect& a, const rect& b);

} // namespace starspeed::render
