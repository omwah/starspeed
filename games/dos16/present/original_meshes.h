#pragma once
/// The original games' models drawn by the GPU: an optional mode of the original games
/// (Settings, Display, GPU-drawn models; `STARSPEED_GPU_MODELS`), never the default. The original's
/// renderer still decides everything a model is made of each time it is drawn (its level of detail,
/// plain version, parts, the faces in sight and their order, conditions, shading and the flash of a
/// hit: `object_renderer::trace`); what it draws is then projected, clipped and filled by the GPU,
/// at the picture's pixels (k to a unit) rather than the original's 320 x 200. The original's order
/// is kept by depth: each thing drawn is nearer than all drawn before it, so the GPU draws as the
/// original's painter does, faces over faces as their lists order them. The colours are palette
/// indices, looked up as the frame is made.
///
/// Where the frame is made whole on the processor (a blow's shake moves it, a page copies it) the
/// GPU draws the models all the same and they are read back; only where it cannot (none, lost) is
/// the original renderer's own picture of the same models laid on instead, exactly.

#include "games/common/present/graphics_report.h"
#include "games/common/present/presentation.h"
#include "games/dos16/space3d/object_renderer.h"
#include "render/gpu_surface.h"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace starspeed::games::present {

/// What the original models of a pass draw, as triangles for the GPU.
struct traced_mesh {
    /// Each point: x and y in units of the picture (pixel n of the original's picture spans n to
    /// n + 1), z the place of its primitive in the drawing order (0 first), and u, v its colour's
    /// place on the index ramp (`index_ramp`).
    std::vector<render::gpu_vertex> points;
    std::vector<std::uint32_t> indices; ///< three a triangle
    int primitives = 0;                 ///< how many places in the drawing order are taken
};

/// Adds the triangles of `traced` (one model's, in drawing order) to `out`, each primitive after
/// those there: a polygon's edges cut where they go behind the eye (as the original cuts them, at
/// a depth of 65,536), put on the picture as the original puts them (256 x / z from the window's
/// centre, the middle of the pixel), the convex hull of their ends cut to `window` and filled as
/// a fan; a line a quad one unit wide; a point a square of one unit. A polygon that comes to two
/// points is drawn as a line, one as a point.
void add_traced(std::span<const space3d::traced_primitive> traced,
                const space3d::view_window& window, traced_mesh& out);

/// The index ramp: 256 x 1, texel i (i, 0, 0, 255), so that the mesh shader writes a point's index
/// into red as it is.
content::image index_ramp();

/// Model to clip space (column-major) for a `traced_mesh` on a layer of `units_w` x `units_h`
/// units: x and y as they lie on it (+y down there, up in clip space), z from the drawing order of
/// `primitives`: the first deepest, each after it nearer (depths (n + 1) / (primitives + 1), the
/// GPU keeping the greater, as for the meshes: see `present::screen_point`).
std::array<float, 16> traced_clip(int units_w, int units_h, int primitives);

/// The most primitives a pass draws on the GPU: their depths are kept apart even with a depth of
/// 16 bits. A pass with more is drawn on the processor alone.
inline constexpr int most_traced = 30000;

/// Where the GPU the painters draw with is kept, shared by a presentation and its painters.
struct original_mesh_gpu;

/// A painter of original models that draws them on the GPU where it can (`gpu` holds one that is
/// not lost, and the target has a layer of meshes: a pass of indices is added to it), else as the
/// original painter draws them, on the indexed picture.
std::unique_ptr<model_painter> make_original_mesh_painter(const space3d::trig& trig,
                                                          std::shared_ptr<original_mesh_gpu> gpu);

/// A presentation of the original games' models drawn by the GPU, which can be turned to their
/// own picture and back.
class original_models_presentation : public presentation {
public:
    /// Draws the models with the GPU at `per_unit` pixels a unit from here on (kept to 1 to
    /// `two_plane_renderer::max_pixels_per_unit`), or, with 0, makes the original games' picture.
    virtual void use_original_meshes(int per_unit) = 0;
    /// Whether what a cockpit draws after the models goes over their layer of meshes (while they
    /// are drawn by the GPU).
    virtual bool cockpit_over_meshes() const = 0;
};

/// The original games' presentation with their models drawn by the GPU: the two-plane renderer at
/// `per_unit` pixels a unit (kept to 1 to `two_plane_renderer::max_pixels_per_unit`), the painter
/// above, meshes drawn on a layer. It does not want a GPU of its own: it draws with the one opened
/// for the GPU executor (`use_gpu`), and as the original presentation without one. In use from
/// the start; `use_original_meshes(0)` makes it the original games' picture again (a pixel a
/// unit, no meshes, the original painter) until it is told a number.
std::unique_ptr<original_models_presentation> make_original_mesh_presentation(int per_unit);

/// The most pixels a unit the models are drawn at by the window's size (the environment may ask for
/// more): the cockpit's own picture is filled in blocks of so many each way on the processor.
inline constexpr int most_per_unit_by_window = 8;

/// The pixels a unit the models are drawn at in a window that shows the 320 x 200 picture `shown_w`
/// x `shown_h` of the display's pixels large: as many as a unit is shown on, the larger of the two
/// ways and rounded up, so that no pixel of the window goes without one of its own; or with `whole`
/// (a scaling that blends what is over a whole number of times) the whole number of times the
/// picture fits both ways, so that the cockpit's own pixels are blended as they are without the
/// mode. 2 to `most_per_unit_by_window`.
int original_models_per_unit(int shown_w, int shown_h, bool whole);

} // namespace starspeed::games::present
