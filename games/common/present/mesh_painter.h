#pragma once
/// The painters of new models (meshes, from glTF): on the GPU, or in software where there is none.
/// Both place a mesh as the original's renderer places a model, from the game's camera, zoom,
/// window and pixel shape, so that what the game works out in whole numbers (the target's bracket)
/// falls where the mesh is drawn.

#include "formats/modern/gltf_read.h"
#include "games/common/present/presentation.h"
#include "render/gpu_surface.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace starspeed::games::present {

/// A model made of meshes, ready to draw: its points in the game's model space (a unit of the
/// model is a unit of the original models; x across, y and z as theirs).
struct mesh_model {
    struct part {
        std::vector<render::gpu_vertex> points;
        std::vector<std::uint32_t> indices; ///< three a triangle
        std::array<float, 4> colour{1, 1, 1, 1};
        int texture = -1; ///< in `textures`, or -1
        /// A lamp: the material is emissive, and the painters give it a soft glow of its own
        /// colour (the emissive factor's, or the base colour where that is black and white).
        bool lamp = false;
        std::array<float, 3> glow{0, 0, 0};
        /// A colour run (none, or one to eight colours of red, green and blue): where the view is
        /// lit the part's faces show one of these as it stands and not the base colour times the
        /// light: the first turned from the light (and for a run of one, always), else the entry
        /// `1 + min(N - 2, floor(t * (N - 1)))` for `t`, how far the face is turned to the light.
        /// So a face has a night colour of its own, and a lamp on a night side is a bright first
        /// entry. Not used by a lamp, nor where the view is not lit.
        std::vector<std::array<std::uint8_t, 3>> run;
        /// How many layers the part's faces lie over others of the model (0: none): each layer
        /// is drawn `raised_depth` nearer in the depth both painters test, so that a face lying
        /// a little over another (a window on a hull) is not lost in the depth's rounding far
        /// away (see `raise_decals`).
        int raised = 0;
        /// For a lamp whose glows are drawn one to a lamp (`glow_each_lamp`): the lamp each of
        /// its triangles belongs to (empty: a glow for each triangle).
        std::vector<std::uint32_t> lamp_of;
    };
    std::vector<part> parts;
    std::vector<content::image> textures; ///< RGBA pictures
    /// How the glows of its lamps are drawn.
    render::glow_look glows{};
};

/// The depth (as both painters keep it, 0 near to 1 far) a face is drawn nearer by for each layer
/// it is raised (`mesh_model::part::raised`): 2^-21, eight of the steps a 32-bit depth takes near
/// its far end, which is a few thousandths of a unit at a thousand units from the eye and a few
/// hundred units at the farthest the painters draw.
inline constexpr double raised_depth = 1.0 / 2097152.0;

/// Finds the faces of `model` that lie over a face of another part, facing the same way, no more
/// than `gap` units in front of it (a window or a lamp on a hull) and raises them a layer above
/// the highest they lie over (at most 4), splitting a part whose faces are raised differently
/// into a part for each layer. Nothing is moved: only the depth the painters test changes. A
/// `gap` of 0 or less changes nothing.
void raise_decals(mesh_model& model, double gap);

/// Has the glows of `model`'s lamps drawn one to a lamp, at its middle and as large as it is,
/// where it is in sight, in place of one to each of its triangles: a lamp is a set of triangles
/// that meet at their corners.
void glow_each_lamp(mesh_model& model);

/// A glTF model's meshes as a `mesh_model`, each point times `scale`, its pictures decoded (one
/// that cannot be read is left out: its parts are drawn in their colour). The model's axes are
/// glTF's (+y up, +z the nose, +x its left): they are turned half a turn about the up axis into
/// the game's object space, where a thing's nose is along -z (a thing with a heading of 0 flies
/// away from the camera), so that a mesh shows its bow to a camera it is flying towards.
mesh_model make_mesh_model(const formats::gltf_model& model, float scale = 1.0f);

/// Finds the mesh model a `model_ref` names, or null (then nothing is drawn for it). The GPU
/// painter keeps its own copy of a model on the device, found by the model's address and checked
/// against the model's sizes, colours and a sample of its points: a model should stay where it is,
/// unchanged, while a painter that drew it lives (another put in its place is uploaded anew).
using mesh_source = std::function<const mesh_model*(const model_ref&)>;

/// Where an object's meshes go: model space to the GPU's clip space for a picture `width` x
/// `height` pixels at `per_unit` to a unit, and to the picture's pixels.
struct mesh_placement {
    /// Model to clip space, column-major: clip x and y with +y up, depth 0 at the nearest the
    /// original draws (a depth of 65,536) to 1 far away.
    std::array<float, 16> clip{};
    /// Model space to the camera's (x, y across and down the picture, z its depth), as the
    /// original works it out: `camera[c] = sum over r of point[r] * axes[r][c] + centre[c]`.
    std::array<std::array<double, 3>, 3> axes{};
    std::array<double, 3> centre{};
    /// Towards the light, in model space, as a unit vector (zero when unlit).
    std::array<float, 3> light{};
    double centre_x = 0, centre_y = 0; ///< the view's centre, in units
    int per_unit = 1;
    int focal =
        256; ///< the picture plane's distance from the eye, in units (256 in the original games)

    /// Where `point` (model space) lands on the picture, in its pixels (continuous: pixel n spans
    /// n to n + 1), and its depth; nothing if it is nearer than the original draws.
    std::optional<std::array<double, 3>> project(const std::array<float, 3>& point) const;
    /// `point` (model space) in the camera's space, whether or not it is nearer than the original
    /// draws.
    std::array<double, 3> camera_of(const std::array<float, 3>& point) const;
    /// Where a point of the camera's space (not nearer than the original draws) lands on the
    /// picture, as `project` gives it.
    std::array<double, 3> on_picture(const std::array<double, 3>& camera) const;
};

/// Where `object` goes in `view`, on a picture `width` x `height` pixels at `per_unit` to a unit.
mesh_placement place_mesh(const view3d& view, const draw_object& object, int width, int height,
                          int per_unit);

/// What `model` placed so covers of the picture, in units. A triangle that reaches nearer than the
/// original draws is cut at that depth, as it is when drawn. None where all of it is nearer.
std::optional<seen_extent> mesh_extent(const mesh_model& model, const mesh_placement& place);

/// The software painter: flat-shaded triangles in their base colours, with a depth test, on the
/// target's RGBA picture. A part that is not whole triangles of its own points is left out (by
/// both painters). Objects that are original models go to the original's renderer, on the
/// indexed one. With a layer in the target, the meshes of a `begin` to `end` are one pass of it,
/// drawn on the layer as they would have been at once (each mesh, then its lamps' glows).
std::unique_ptr<model_painter> make_software_painter(const space3d::trig& trig, mesh_source meshes);

/// The GPU painter: meshes drawn on `gpu` (null: the software painter instead) into a layer laid
/// over the target's RGBA picture, with their pictures and the game's light. If the device is
/// lost, or cannot draw the layer, it draws as the software painter; a mesh or picture the device
/// refuses is left out. Original models go to the original's renderer. With a layer in the
/// target, the meshes of a `begin` to `end` are one pass of it (its draws, and the same drawing
/// on the layer when the pass is drawn); the meshes and pictures are uploaded as they are drawn.
std::unique_ptr<model_painter> make_gpu_painter(const space3d::trig& trig, mesh_source meshes,
                                                std::shared_ptr<render::gpu_surface> gpu);

/// A point on the picture, with its depth as the GPU keeps it (0 near to 1 far).
struct screen_point {
    double x, y, depth;
};

/// Which pixels of a triangle's bounding box `fill_triangle` tests.
enum class triangle_scan {
    by_rows,  ///< in each row only the columns where an edge's test can pass (the same pixels are
              ///< drawn)
    whole_box ///< every pixel of the box, as the plain loop does (for a test to compare with)
};

/// The software painter's flat triangle (it is public to be tested): draws one triangle in
/// `colour` (RGB) on `target`'s RGBA picture, inside `cut`, where it is nearer than `depth` has
/// (a float a pixel of the picture). A pixel is covered when its centre is inside, or on a top or
/// left edge. Both scans draw the same pixels, and keep the same depths.
void fill_triangle(screen_point a, screen_point b, screen_point c,
                   const std::array<std::uint8_t, 3>& colour, const paint_target& target,
                   const render::rect& cut, std::vector<float>& depth,
                   triangle_scan scan = triangle_scan::by_rows);

/// A presentation in true colour: the two-plane renderer at `per_unit` pixels to a unit, and the
/// GPU painter where `gpu` (if given, or later through `use_gpu`) has not been lost, else the
/// software painter. It wants a GPU. `per_unit` is kept to 1 to
/// `two_plane_renderer::max_pixels_per_unit`.
std::unique_ptr<presentation>
make_truecolour_presentation(int per_unit, mesh_source meshes,
                             std::shared_ptr<render::gpu_surface> gpu = nullptr);

/// A presentation in true colour whose picture is `frame_width` x `frame_height` pixels whatever
/// the screen's space: each screen's pictures are `pixels_per_unit_filling` pixels to a unit, so a
/// screen laid out in 960 x 540 units and one in 1920 x 1080 both fill a frame of 1920 x 1080.
/// (A space that does not divide the frame is shown at the whole pixels that fit, the rest
/// bare.) Painters as for `make_truecolour_presentation`. Sizes are kept to at least 1. A soft
/// font's edges are blended (as `two_plane_renderer::set_soft_text`) unless `soft_text` is false.
std::unique_ptr<presentation>
make_framed_presentation(int frame_width, int frame_height, mesh_source meshes,
                         std::shared_ptr<render::gpu_surface> gpu = nullptr, bool soft_text = true);

} // namespace starspeed::games::present
