#pragma once

#include "formats/original/model.h"
#include "games/common/opening/space_scene.h"
#include "games/common/space3d/object_renderer.h"

#include <cstdint>
#include <span>

namespace starspeed::games::opening {

/// Draws the scene on a 320 x 200 picture of palette indices: black, the stars, then the bodies
/// that are in sight, in the order the original draws them (the camera stays at the origin,
/// looking straight ahead).
class space_view {
public:
    explicit space_view(const space3d::trig& trig);

    /// Draws `scene` (as `prepare` left it) over `pixels`, which is cleared first.
    void draw(const space_scene& scene, const formats::model_catalog& models,
              std::span<std::uint8_t> pixels);

private:
    const space3d::trig* trig_;
    space3d::object_renderer renderer_;
};

} // namespace starspeed::games::opening
