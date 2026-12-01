#pragma once
/// How a game is drawn: the renderer its screens draw with, and the painter of its 3D models. The
/// program's own is the original games': 320x200 pictures of palette indices, and their software
/// renderer.

#include "core/layout.h"
#include "formats/original/model.h"
#include "games/common/space3d/object_renderer.h"
#include "render/renderer.h"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

namespace starspeed::games::present {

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
};

/// Where a painter draws.
using paint_target = space3d::frame_surface;

/// One model to draw. What it points to (the model, the animation, the catalogue's name) is good
/// for the `draw` call alone: a painter that draws later copies it. `original` may be a shape made
/// from the model named (a struck shield's box is the box model, sized).
struct draw_object {
    model_ref model;
    const formats::model_object* original =
        nullptr;                      ///< the model as an original catalogue holds it
    std::int16_t x = 0, y = 0, z = 0; ///< where, from the camera
    space3d::mat3 orientation{};
    std::span<const std::int16_t> animation; ///< moving parts and optional surfaces, by slot
    bool lit = false;                        ///< filled in the colour that flashes
    bool plain = false;                      ///< the plain version, where the model has one
};

/// Object `object` of `catalog`, which must have it.
inline draw_object object_of(const formats::model_catalog& catalog, std::size_t object) {
    draw_object d;
    d.model = {catalog.name, static_cast<int>(object)};
    d.original = &catalog.objects[object];
    return d;
}

/// Draws 3D models into a picture.
class model_painter {
public:
    virtual ~model_painter() = default;
    virtual void begin(const view3d& view, paint_target target) = 0;
    virtual void draw(const draw_object& object) = 0;
    virtual void end() = 0;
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
};

/// The original games' presentation.
std::unique_ptr<presentation> make_original_presentation();

/// A painter of `from`'s, or of the original presentation where there is none.
std::unique_ptr<model_painter> make_painter(presentation* from, const space3d::trig& trig);

} // namespace starspeed::games::present
