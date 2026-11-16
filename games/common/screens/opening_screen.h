#pragma once

#include "content/content.h"
#include "core/rng.h"
#include "formats/original/model.h"
#include "games/common/flight/flight_math.h"
#include "games/common/flight/palette_cycle.h"
#include "games/common/flight/starfield.h"
#include "games/common/opening/space_scene.h"
#include "formats/original/pan.h"
#include "games/common/opening/space_view.h"
#include "games/common/screens/animated_scene.h"
#include "games/common/space3d/object_renderer.h"
#include "games/common/ui/screen.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace starspeed::games::screens {

/// The original's opening movie, as far as it is done: the space scene (stars streaming by while
/// ships and bodies cross the view) to its clock of 400 quarter seconds, then the title coming in
/// over the stars and flying out with the last body. Any key ends it. When it is over the screen
/// pops itself.
class opening_screen final : public ui::screen {
public:
    struct assets {
        std::shared_ptr<const formats::model_catalog> models; ///< title3d1.zdt
        std::shared_ptr<const space3d::trig> trig;
        std::shared_ptr<const flight::flight_math> math;
        flight::starfield::tables star_tables;
        content::palette palette; ///< the logo picture's
        opening::space_view::sprite logo; ///< the title, cut from the logo picture
        /// The animation that draws the title in (ces7.pan); null: none.
        std::shared_ptr<const formats::pan_file> title_animation;
    };
    /// `seed` starts the stars (the original seeds its generator from the clock).
    opening_screen(assets a, std::uint32_t seed);

    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

    const opening::space_scene& scene() const { return scene_; }
    /// What the screen shows now (320 x 200 palette indices).
    const std::vector<std::uint8_t>& picture() const { return picture_; }
    bool finished() const { return finished_; }

private:
    void frame();

    assets assets_;
    core::msc_lcg rng_;
    opening::space_scene scene_;
    opening::space_view view_;
    std::unique_ptr<animated_scene> title_scene_;
    opening::space_view::sprite actors_; ///< what the title's animation shows now
    flight::palette_blink blink_;
    content::palette palette_;
    std::vector<std::uint8_t> picture_;
    int skip_ = 0;        ///< the game's clock misses one simulation tick in seven
    int frame_clock_ = 0; ///< ticks of the game's clock into the frame
    int frame_length_ = 4; ///< ticks of the game's clock a frame lasts (twice that with the title)
    bool finished_ = false;
};

} // namespace starspeed::games::screens
