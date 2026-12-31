#pragma once
// What makes the original games' opening movie and the ship's arrival at the home base: the
// campaign gathers the parts from the game's content, and the maker the top level gives the game's
// rules (`common::side_makers`) makes the screen from them. The original games' side makes it
// (`make_original_opening_maker`, opening_screen.h).

#include "content/content.h"
#include "core/rng.h"
#include "formats/original/model.h"
#include "formats/original/pan.h"
#include "games/common/flight/flight_math.h"
#include "games/common/flight/palette_cycle.h"
#include "games/common/flight/starfield.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/cockpit_view.h"
#include "games/common/space3d/trig.h"
#include "games/common/ui/screen.h"

#include <array>
#include <memory>

namespace starspeed::games::screens {

/// What the opening movie (or the arrival) is made from.
struct opening_parts {
    std::shared_ptr<const formats::model_catalog> models; ///< title3d1.zdt
    std::shared_ptr<const space3d::trig> trig;
    std::shared_ptr<const flight::flight_math> math;
    flight::starfield::tables star_tables;
    bool later_rounding = false; ///< the later game's models are rounded its own way
    present::presentation* presentation =
        nullptr;              ///< what draws the models (not owned; null: the original)
    content::palette palette; ///< the logo picture's (the arrival: the ships' under the cockpit's)
    /// The picture the title is cut from (a row of pixels in from the left, 21 down); null: none
    /// (the arrival has no title).
    std::shared_ptr<const content::image> logo_picture;
    /// The animation that draws the title in (ces7.pan); null: none.
    std::shared_ptr<const formats::pan_file> title_animation;
    /// The animation of the bay that follows the movie (refit.pan, with its own picture); null:
    /// none.
    std::shared_ptr<const formats::pan_file> bay_animation;
    /// The cockpit the bay's doors are seen from (a whole screen with its own palette), the
    /// animation of the doors over it (out1.pan), and the cockpit's glow and blinking colours.
    std::shared_ptr<const content::image> cockpit;
    /// The cockpit in full colour, seen in its place where the display draws full colour (null:
    /// none).
    std::shared_ptr<cockpit_picture> cockpit_view;
    std::shared_ptr<const formats::pan_file> doors_animation;
    /// The credits that follow, in the same view with the doors gone (out2.pan); null: none.
    std::shared_ptr<const formats::pan_file> credits_animation;
    /// Whether the bay is heard (on arriving at the home base; not in the opening).
    bool bay_sounds = false;
    std::array<int, 6> glow_shades{163, 163, 164, 165, 165, 164};
    flight::palette_blink::tables blink_tables;
};

/// How the opening was left, for what follows it.
struct opening_outcome {
    bool title_skipped = false; ///< a key during the title: nothing follows
    bool key_waiting = false; ///< a key while the cockpit's part played: it is still to be answered
};

/// Makes the opening movie, or with `arrival` the ship's arrival at the home base (the movie's last
/// stretch and the bay).
class opening_maker {
public:
    virtual ~opening_maker() = default;
    struct made {
        std::unique_ptr<ui::screen> screen;
        std::shared_ptr<const opening_outcome> left; ///< how it was left, once it is
    };
    virtual made make(opening_parts parts, core::shared_rng chance, bool arrival) const = 0;
};

} // namespace starspeed::games::screens
