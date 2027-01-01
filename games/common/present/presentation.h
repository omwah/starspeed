#pragma once
/// How a game is drawn: the renderer its screens draw with, and the painter of its 3D models. The
/// original games' presentation (320x200 pictures of palette indices, and their software renderer)
/// is in original_presentation.h, the truecolour one of the packs in mesh_painter.h.

#include "render/sun.h"
#include "core/layout.h"
#include "formats/original/model.h"
#include "games/common/present/model_pose.h"
#include "games/common/space3d/real_matrix.h"
#include "games/common/space3d/view.h"
#include "render/frame.h"
#include "render/gpu_surface.h"
#include "render/renderer.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace starspeed::games::present {

struct mesh_model;

/// A model by name: its catalogue's content name and its place in it.
struct model_ref {
    std::string_view catalog;
    int object = 0;
};

/// A table by which a model's colour numbers are palette indices as they are.
inline constexpr std::array<std::uint8_t, 256> own_colours = [] {
    std::array<std::uint8_t, 256> table{};
    for (int i = 0; i < 256; ++i)
        table[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
    return table;
}();

/// A particle of a view, where it is at the moment of the picture (see
/// `games/wide/present/particles.h`, which works them out). Its places are from the eye, in the
/// axes `draw_object`'s are given in.
struct view_particle {
    std::array<double, 3> at{}, tail{}; ///< its head, and its tail (the same place: it is round)
    float radius = 1;                   ///< in units
    std::array<std::uint8_t, 4> rgba{};
    render::particle_shape shape = render::particle_shape::dot;
    /// Which go first where there are too many: the steady ones before those of a burst, and among
    /// them the ones with the highest `rank` (0 to 1).
    bool steady = true;
    float rank = 0;
};

/// One 3D view: what holds for every model drawn between a painter's `begin` and `end`.
struct view3d {
    space3d::mat3 camera{}; ///< the camera's orientation, Q15
    int zoom = 0x80;
    bool wide_pixels = false;         ///< without the correction for pixels taller than wide
    space3d::view_window window{};    ///< what the view is clipped to
    space3d::vec3 light{-36, 36, 36}; ///< the light's direction in camera space
    bool shaded = true;
    bool later_rounding = false;
    /// A model's colour numbers to palette indices (not owned; null: the painter keeps what it
    /// had).
    const std::array<std::uint8_t, 256>* colours = nullptr;
    /// The camera's orientation unrounded (a game of files gives it from its 32-bit attitudes):
    /// where given, the painters of meshes take it in place of `camera`. The original's painters
    /// take `camera` always.
    std::optional<space3d::real_mat3> real_camera;
    /// A sun that lights the objects marked `draw_object::sunlit` and has them throw shadows on
    /// each other (none: every object is lit by `light`, as ever). Only a painter on a GPU draws
    /// by it.
    std::optional<render::sun_light> sun;
    /// Lamps that light the objects marked `draw_object::sunlit`, with or without a sun, and how
    /// many of them light one body at most. Only a painter on a GPU draws by them.
    std::vector<render::lamp> lamps;
    int lamps_a_body = 6;
    /// How many of the lamps, the strongest cones, throw shadows (0 to `render::lamp_maps`), and
    /// how strongly the sun and the lamps glint on what shines (`render::surface::shine`; 0: not).
    int lamp_shadows = 0;
    float shine = 0;
    /// The texels the edges of the lamps' shadows are spread over where the view has no sun (0:
    /// sharp); with one they are as soft as the sun's (`render::sun_light::soft`).
    float lamp_soft = 0;
    /// The particles drawn once over the meshes, each hidden by what is nearer, and how many of
    /// them at most (the processor draws fewer: `software_particles`). Only a painter given a
    /// layer draws them.
    std::vector<view_particle> particles;
    int most_particles = 1000;
    /// Whether the painter is to keep where it drew the meshes, for `model_painter::take_depths`.
    bool keep_depths = false;
};

/// The depths of the meshes of a view that has been drawn, for what is laid over its picture
/// afterwards and is to be hidden by what is nearer. They are worked out where they are asked for,
/// on the processor, whichever painter drew the view. Good until the next picture is drawn.
class mesh_depths {
public:
    virtual ~mesh_depths() = default;
    /// The pixels of the picture the view was drawn on, and how many of them to a unit.
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual int per_unit() const = 0;
    /// The depth of the nearest mesh on each of `pixels` (inside the picture), row by row: the
    /// larger the nearer, and less than any thing's where there is none.
    virtual void over(const render::rect& pixels, std::vector<float>& depths) const = 0;
    /// The depth a thing has, in the same measure, `ahead` units ahead of the eye along its axis.
    virtual float at(double ahead) const = 0;
};

/// Where a painter draws. The original models go on the indexed picture (`pixels`, `pitch` bytes
/// to a row, a pixel to a unit); new models (meshes) on the RGBA one, if there is one: `rgba`, four
/// bytes a pixel, `width` x `height` pixels, `per_unit` of them to a unit each way. The view's
/// window and centre are told in units either way. Where `layer` is given too (the layer `rgba` is
/// the picture of), the painters of new models add a pass to it at `end` and draw nothing then: the
/// pass is drawn on the layer when its picture is asked for (see `render::mesh_layer`).
struct paint_target {
    std::uint8_t* pixels = nullptr;
    int pitch = 320;
    std::uint8_t* rgba = nullptr;
    int width = 0, height = 0;
    int per_unit = 1;
    render::mesh_layer* layer = nullptr;

    /// The indexed picture, as the original's renderer takes it.
    space3d::frame_surface indexed() const { return {pixels, pitch}; }
};

/// How far each lamp of a model is turned down, by its number, in per cent: 0 full on, 100 out.
struct lamp_levels {
    std::array<std::uint8_t, 32> down{};
    friend bool operator==(const lamp_levels&, const lamp_levels&) = default;
};

/// One model to draw. What it points to (the model, the animation, the catalogue's name) is good
/// for the `draw` call alone: a painter that draws later copies it. `original` may be a shape made
/// from the model named (a struck shield's box is the box model, sized).
struct draw_object {
    model_ref model;
    const formats::model_object* original =
        nullptr;                      ///< the model as an original catalogue holds it
    std::int32_t x = 0, y = 0, z = 0; ///< where, from the camera (a wide fight's are not 16 bits)
    /// The parts of a unit past `x`, `y` and `z` (a mesh only: an original model is drawn at whole
    /// units). A picture drawn between the ticks places a body that finely, so that it does not
    /// step from one unit to the next; 0 at a tick, where it changes nothing.
    std::array<float, 3> part{};
    space3d::mat3 orientation{};
    /// The orientation unrounded, as `view3d::real_camera` is (a mesh only: the painters of meshes
    /// take it in place of `orientation` where it is given).
    std::optional<space3d::real_mat3> real_orientation;
    std::span<const std::int16_t> animation; ///< moving parts and optional surfaces, by slot
    bool lit = false;                        ///< filled in the colour that flashes
    bool plain = false;                      ///< the plain version, where the model has one
    /// How many times the mesh's own units it is drawn (a mesh only; 1: as the model is). A far-off
    /// body of the fight is a mesh of a radius of 100 units drawn as large as the body is.
    float size = 1.0f;
    /// What part of its true distance from the eye it is drawn at (a mesh only; 1: where it is). A
    /// body far off may be drawn nearer and as much smaller, the same picture; the painters test
    /// its depth as at its true distance, so that it hides, and is hidden by, what it truly would.
    double nearer = 1.0;
    /// The light's direction for this object alone, in the axes its orientation is given in: the
    /// view's camera does not turn it (a mesh only; none: the view's). A zero direction draws the
    /// mesh unlit: each face in its own colour as it stands.
    std::optional<space3d::vec3> light;
    /// Lit by the view's sun where it has one (`view3d::sun`), throwing its shadow on the others
    /// so marked and taking theirs (a mesh only).
    bool sunlit = false;
    /// How much of the sun reaches it, 0 to 1 (less behind a world).
    float sun_share = 1.0f;
    /// How far each of the model's own lamps is turned down: their glass is drawn as much dimmer (a
    /// mesh only).
    lamp_levels lamps;
    /// A mesh the program made itself, drawn by the painters of meshes in place of the one `model`
    /// names (null: that one). It is the caller's, and is to stay where it is while a painter that
    /// drew it lives, as a game's own meshes do (one changed in place is drawn anew). The
    /// original's painters, which draw no meshes, leave it out.
    const mesh_model* mesh = nullptr;
    /// How the mesh stands (a mesh only; null: as its file leaves it). Good for the `draw` call
    /// alone.
    const model_pose* pose = nullptr;
};

/// Object `object` of `catalog`, which must have it.
inline draw_object object_of(const formats::model_catalog& catalog, std::size_t object) {
    draw_object d;
    d.model = {catalog.name, static_cast<int>(object)};
    d.original = &catalog.objects[object];
    return d;
}

/// What a model covers of a picture: the middle of the box round all of it that is not nearer than
/// the original draws, and that box's half width and height, in units of the picture's space.
struct seen_extent {
    int x = 0, y = 0;
    int half_w = 0, half_h = 0;
};

/// Draws 3D models into a picture.
class model_painter {
public:
    virtual ~model_painter() = default;
    virtual void begin(const view3d& view, paint_target target) = 0;
    virtual void draw(const draw_object& object) = 0;
    virtual void end() = 0;
    /// Whether it has a mesh to draw for the model (a painter that cannot say is taken to have
    /// it). A screen that puts a mesh in place of something it can also draw plainly asks first:
    /// a painter draws nothing for a model it has no mesh of.
    virtual bool has_model(const model_ref& ref) const {
        (void)ref;
        return true;
    }
    /// Where on the picture the mesh of `object` is, placed as `draw` would place it in `view`
    /// (whether or not it is inside the view's window). Nothing is drawn and nothing changes. None
    /// where the painter has no mesh for it, or none of it is in front of the eye.
    virtual std::optional<seen_extent> extent_of(const view3d& view,
                                                 const draw_object& object) const {
        (void)view, (void)object;
        return std::nullopt;
    }
    /// The depths of the view just drawn (after `end`), where it was asked to keep them
    /// (`view3d::keep_depths`) and draws meshes on a layer; null otherwise, and once taken.
    virtual std::shared_ptr<const mesh_depths> take_depths() { return nullptr; }
};

/// A screen takes the presentation in force as it is made, so a module wraps or replaces it while
/// it loads.
class presentation {
public:
    virtual ~presentation() = default;
    /// What the screens draw with.
    virtual std::unique_ptr<render::renderer> make_renderer() = 0;
    /// How many pixels of that renderer's picture a unit of `space` is, each way (at least 1): its
    /// picture for a space is the space that many times over.
    virtual int pixels_per_unit(const core::layout_space& space) const = 0;
    /// A painter, for a game whose 3D tables are `trig`, which outlives it.
    virtual std::unique_ptr<model_painter> make_painter(const space3d::trig& trig) = 0;
    /// Whether it draws with a GPU where there is one: asked before the window is made, which is
    /// then made with one if it can be had. (The original games' presentation does not.)
    virtual bool wants_gpu() const { return false; }
    /// Whether its painters draw meshes onto an RGBA layer (`paint_target::rgba`) that a screen
    /// puts over its picture. (The original games' presentation does not.)
    virtual bool draws_meshes() const { return false; }
    /// Whether what it draws with shows pictures in full colour as they are (the original games'
    /// draws palette entries alone).
    virtual bool draws_full_colour() const { return false; }
    /// Whether words and shapes are drawn in colours of their own too, not in palette entries (a
    /// game in true colour).
    virtual bool draws_own_colours() const { return draws_full_colour(); }
    /// Whether a graphics card draws its meshes.
    virtual bool meshes_on_gpu() const { return false; }
    /// Whether its models are drawn with the patterns and markings a pack gives them (none: with a
    /// graphics card alone, the usual way). Taken at the next picture.
    virtual void show_surface_detail(std::optional<bool> shown) { (void)shown; }
    /// Whether the parts of its models that a pack has as glass are drawn, see-through (none: with
    /// a graphics card alone); without them those parts are open. Taken at the next picture.
    virtual void show_glass(std::optional<bool> shown) { (void)shown; }
    /// The GPU had for it (null: none). It may be held past the platform, which leaves it lost.
    virtual void use_gpu(std::shared_ptr<render::gpu_surface> gpu) { (void)gpu; }
};

/// The pixels to a unit that make `space` fill a picture `frame_width` x `frame_height` at least as
/// far as whole pixels allow: the whole number of times the space goes into the frame across and
/// down, the smaller of the two (at least 1). A space of 960 x 540 in a frame of 1920 x 1080 is 2;
/// one of 1920 x 1080 is 1.
constexpr int pixels_per_unit_filling(int frame_width, int frame_height,
                                      const core::layout_space& space) {
    const int across = space.width > 0 ? frame_width / space.width : 1;
    const int down = space.height > 0 ? frame_height / space.height : 1;
    const int fits = across < down ? across : down;
    return fits < 1 ? 1 : fits;
}

/// A painter of `from`'s, or one that draws nothing where there is none (the game's presentation
/// is the one in force as a screen is made: see the original games' in original_presentation.h,
/// and the packs' in mesh_painter.h).
std::unique_ptr<model_painter> make_painter(presentation* from, const space3d::trig& trig);

} // namespace starspeed::games::present
