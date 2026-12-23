#pragma once
// The models a screen of the original games drew into its own 320 x 200 picture, kept with the
// picture as it was without them: so that where the presentation draws meshes (the models drawn by
// the GPU: original_meshes.h) the screen draws them again on a layer over that picture, as fine as
// the window. The screen's own picture is drawn as ever, which is all there is with the mode off.

#include "content/content.h"
#include "games/common/present/presentation.h"
#include "render/frame.h"

#include <cstdint>
#include <span>
#include <vector>

namespace starspeed::games::present {

class kept_models {
public:
    /// Forgets what was kept: nothing is drawn until the next `under`.
    void clear();
    bool empty() const { return under_.empty(); }
    /// The picture (320 pixels across) as it is before its models are drawn.
    void under(std::span<const std::uint8_t> pixels);
    /// That picture, for what is put on it later.
    std::span<std::uint8_t> under_pixels() { return under_; }
    /// A view the models after it are drawn in.
    void view(const view3d& v);
    /// A model drawn in the last view given.
    void model(const draw_object& object);

    /// Draws the picture without the models, and the models over it on a layer of `from`'s pixels a
    /// unit, as `painter` (one of `from`'s) draws them. False, with nothing drawn, where there is
    /// nothing kept or `from` draws no meshes: the screen then draws its own picture.
    bool draw(render::renderer& r, presentation* from, model_painter& painter);

private:
    struct kept_object {
        draw_object object;
        std::vector<std::int16_t> animation; ///< what the object's own points to is the caller's
    };
    struct kept_view {
        view3d view;
        std::vector<kept_object> objects;
    };
    std::vector<std::uint8_t> under_;
    std::vector<kept_view> views_;
    render::mesh_layer layer_;
};

} // namespace starspeed::games::present
