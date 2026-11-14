#pragma once

#include "content/content.h"
#include "formats/original/pan.h"
#include "games/common/animation/animation_system.h"

#include <memory>

namespace starspeed::games::screens {

/// A conversation scene as the original shows it: a picture with the animation's actors (the
/// alien's head, hands and tentacles) drawn over it. The picture alone has no alien in it. Each
/// `step` runs the animation one tick and redraws; colour 0 of a sprite is clear. The image carries
/// the picture's palette with the animation's colours added.
class animated_scene {
public:
    animated_scene(content::image picture, std::shared_ptr<const formats::pan_file> pan);

    /// One tick of the animation. The control script is started over when it ends, so the scene
    /// never runs dry.
    void step();
    /// The scene as it is now.
    const content::image& image() const { return frame_; }

private:
    void redraw();
    content::image picture_, frame_;
    std::shared_ptr<const formats::pan_file> pan_;
    animation::animation_system system_;
};

} // namespace starspeed::games::screens
