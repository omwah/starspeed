#pragma once

#include "formats/original/model.h"
#include "games/common/space3d/matrix.h"
#include "games/common/space3d/trig.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace starspeed::games::space3d {

/// The drawing area: 8-bit pixels, `pitch` bytes per row.
struct frame_surface {
    std::uint8_t* pixels = nullptr;
    int pitch = 320;
};

/// The window the 3D view is clipped to (inclusive), and where its centre is.
struct view_window {
    int left = 0, top = 0, right = 319, bottom = 199;
    int centre_x = 160, centre_y = 100;
    /// How far the picture plane is from the eye, in the units the window is told in (256 in the
    /// original games): a point `x` to the side of the view's axis and `z` ahead lands `focal / 2 *
    /// x / z` from the centre. A wider window wants a longer one, or the view becomes a fisheye.
    /// Only the painter of new models (meshes) and the target bracket read it.
    int focal = 256;
};

/// Rotation matrices from three angles, as the original builds them (the two axis orders).
mat3 rotation_zyx(const trig& t, std::uint16_t a, std::uint16_t b, std::uint16_t c);
mat3 rotation_xyz(const trig& t, std::uint16_t a, std::uint16_t b, std::uint16_t c);

/// The orientation the game hands the renderer for an object. It is given three angles, builds the
/// rotation they make (as it does for the camera, from their negatives for the first two) and then
/// turns that matrix round (transposes it). For a ship whose heading, pitch and roll are known the
/// angles are the negated heading, the pitch and the roll.
mat3 object_orientation(const trig& t, std::uint16_t turn, std::uint16_t pitch, std::uint16_t roll);

/// One thing a model's drawing lists draw, as `object_renderer::trace` gives it: what `draw` would
/// draw, before it is projected, clipped and filled.
struct traced_primitive {
    enum class kind { polygon, lines, points } what = kind::polygon;
    std::uint8_t colour = 0; ///< the palette index `draw` draws it in (shaded, lit: as drawn)
    /// A polygon's or lines' edges, two ends each, in the camera's space as the renderer works it
    /// out (32 bits: z the depth; nearer than 65,536 is behind the eye; a point in front lands
    /// 256 x / z and 256 y / z from the window's centre). Points: each point's pixel on the
    /// picture (x, y, 0), where `draw` plots it.
    std::vector<std::array<std::int32_t, 3>> at;
};

/// Draws the game's 3D objects: ships, planets, stations. It reproduces the original software
/// renderer step by step: culling, part matrices, face visibility and lighting, vertex transform
/// and projection, edge clipping (16 and 32 bit), polygon fill and lines, so pictures come out
/// pixel for pixel.
class object_renderer {
public:
    explicit object_renderer(const trig& t) : trig_(&t) {}

    /// The view: camera orientation (Q15) and zoom, as the game sets them once per frame.
    /// `wide_pixels` leaves out the correction for pixels taller than wide. The game always draws with the correction
    /// (`false`), as do the target's bracket and the beams, which are projected apart from the models.
    void set_view(const mat3& camera, int zoom, bool wide_pixels);
    void set_window(const view_window& w) { window_ = w; }
    /// The light direction in camera space (the game uses (-36, 36, 36)).
    void set_light(std::int16_t x, std::int16_t y, std::int16_t z) { light_ = {x, y, z}; }
    /// What a face's colour index in a model's drawing list means on screen.
    void set_colours(const std::array<std::uint8_t, 256>& table) { colours_ = table; }
    /// Shaded colours (the VGA ramps) rather than flat ones.
    void set_shading(bool on) { shaded_ = on; }
    /// Rounds the vector-by-matrix products as the later game's build does (see `transform_later`).
    void set_later_rounding(bool on) { later_rounding_ = on; }

    /// Everything filled in the one bright colour that flashes: a thing just hit.
    void set_lit(bool on) { lit_ = on; }
    /// Draw the plain version of the objects that have one (the lowest graphics detail).
    void set_plain(bool on) { plain_ = on; }

    /// Draws object `object` of `catalog` at the camera-relative position (x, y, z) with
    /// orientation `orientation`; `animation` holds the signed values models use for moving parts
    /// and optional surfaces (indexed by slot).
    void draw(frame_surface target, const formats::model_object& object, std::int16_t x,
              std::int16_t y, std::int16_t z, const mat3& orientation,
              std::span<const std::int16_t> animation);

    /// What `draw` with the same arguments would draw, in the order it draws it, appended to `out`
    /// (nothing where the object is culled): the same level of detail, parts, visible faces in
    /// the same order, conditions and colours; the edges' ends in the camera's space rather than
    /// clipped and filled. For a painter that projects and fills them itself (the GPU's). An edge
    /// `draw` would leave unmade (its points not needed by a visible face) is left out.
    void trace(const formats::model_object& object, std::int16_t x, std::int16_t y, std::int16_t z,
               const mat3& orientation, std::span<const std::int16_t> animation,
               std::vector<traced_primitive>& out);

private:
    struct edge_record;
    struct impl;
    const trig* trig_;
    mat3 view_{};
    std::int32_t zoom_limit_ = 0;
    bool wide_pixels_ = false;
    view_window window_{};
    vec3 light_{-36, 36, 36};
    std::array<std::uint8_t, 256> colours_{};
    bool shaded_ = true;
    bool lit_ = false;
    bool plain_ = false;
    bool later_rounding_ = false;
};

} // namespace starspeed::games::space3d
