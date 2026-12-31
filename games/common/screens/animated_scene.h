#pragma once

#include "content/content.h"
#include "formats/original/pan.h"
#include "games/common/animation/animation_system.h"

#include <memory>
#include <vector>

namespace starspeed::games::screens {

/// A conversation scene as the original shows it: a picture with the animation's actors (the
/// alien's head, hands and tentacles) drawn over it. The picture alone has no alien in it. Each
/// `step` runs the animation one tick and redraws; colour 0 of a sprite is clear. The image carries
/// the picture's palette with the animation's colours added. Sprites in full colour are laid by
/// their alpha on a picture in full colour; a sprite and a picture of different kinds do not mix,
/// and the sprite is left out.
class animated_scene {
public:
    animated_scene(content::image picture, std::shared_ptr<const formats::pan_file> pan);
    /// With the script's first variable set before its first step (a script that spawns its actors by it).
    animated_scene(content::image picture, std::shared_ptr<const formats::pan_file> pan, std::int16_t first_variable);

    /// One tick of the animation. By default the control script is started over when it ends, so
    /// the scene never runs dry; after `play_once` it stops there instead.
    void step();
    void play_once() { looping_ = false; }
    /// Whether what the script hides is drawn into the picture for good (a scene whose picture
    /// stays), or only into the tick it is hidden in (a scene that is drawn afresh every tick, as
    /// the opening movie's: there the background is wiped between ticks).
    void bake_hidden(bool bake) { bake_ = bake; }
    /// Where the animation's own origin lies on the picture (a scene drawn into a window of it).
    void set_origin(int x, int y) {
        origin_x_ = x, origin_y_ = y;
        redraw();
    }
    /// A variable of the control script (the game talks to the animation through these).
    void set_variable(int index, std::int16_t value) { system_.set_variable(index, value); }
    /// Whether the control script has reached its end (only for a scene that plays once).
    bool finished() const { return finished_; }
    /// The scene as it is now.
    const content::image& image() const { return frame_; }
    /// A sprite as it is shown now, its corner at (`x`, `y`) of the picture.
    struct placed_sprite {
        const content::image* sprite;
        int x, y;
    };
    /// The sprites in full colour shown now, in the order they are drawn: for a screen that draws
    /// them itself, over a picture of the other kind.
    std::vector<placed_sprite> full_colour_shown() const;

private:
    void redraw();
    const content::image* sprite_of(const animation::placed_cel& cel) const;
    void draw_cel(content::image& target, const animation::placed_cel& cel) const;
    content::image picture_, frame_;
    std::shared_ptr<const formats::pan_file> pan_;
    animation::animation_system system_;
    bool looping_ = true;
    bool bake_ = true;
    int origin_x_ = 0, origin_y_ = 0;
    bool finished_ = false;
};

} // namespace starspeed::games::screens
