#pragma once

#include "content/content.h"
#include "core/rng.h"
#include "formats/original/model.h"
#include "formats/original/pan.h"
#include "games/common/audio/cue_names.h"
#include "games/common/flight/flight_math.h"
#include "games/common/flight/palette_cycle.h"
#include "games/common/flight/starfield.h"
#include "games/common/screens/animated_scene.h"
#include "games/common/screens/dissolve.h"
#include "games/common/screens/opening_maker.h"
#include "games/common/ui/screen.h"
#include "games/dos16/opening/space_scene.h"
#include "games/dos16/opening/space_view.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace starspeed::games::screens {

/// The original's opening movie, as far as it is done: the space scene (stars streaming by while
/// ships and bodies cross the view) to its clock of 400 quarter seconds, then the title coming in
/// over the stars and flying out with the last body, then the bay and the cockpit. A key cuts short the
/// part that is playing: the stream of stars (the title follows), the title (nothing follows) or the bay;
/// the cockpit's part plays out. When it is over the screen pops itself. The arrival at the home base is the
/// movie's last stretch and the bay, which a key ends.
class opening_screen final : public ui::screen {
public:
    std::string_view name() const override { return arrival_ ? "docking" : "opening"; }
    struct assets {
        std::shared_ptr<const formats::model_catalog> models; ///< title3d1.zdt
        std::shared_ptr<const space3d::trig> trig;
        std::shared_ptr<const flight::flight_math> math;
        flight::starfield::tables star_tables;
        bool later_rounding = false; ///< the later game's models are rounded its own way
        present::presentation* presentation =
            nullptr;              ///< what draws the models (not owned; null: the original)
        content::palette palette; ///< the logo picture's
        opening::space_view::sprite logo; ///< the title, cut from the logo picture
        /// The animation that draws the title in (ces7.pan); null: none.
        std::shared_ptr<const formats::pan_file> title_animation;
        /// The animation of the bay that follows the movie (refit.pan, with its own picture); null: none.
        std::shared_ptr<const formats::pan_file> bay_animation;
        /// The cockpit the bay's doors are seen from (a whole screen with its own palette), the
        /// animation of the doors over it (out1.pan), and the cockpit's glow and blinking colours.
        std::shared_ptr<const content::image> cockpit;
        /// The cockpit in full colour, seen in its place on a display that draws it (null: none).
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
    using outcome = opening_outcome;
    std::shared_ptr<const outcome> result() const { return result_; }

    /// `seed` starts the stars (the original seeds its generator from the clock).
    opening_screen(assets a, core::shared_rng chance, bool arrival = false);

    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

    const opening::space_scene& scene() const { return scene_; }
    /// What the screen shows now (320 x 200 palette indices).
    const std::vector<std::uint8_t>& picture() const { return picture_; }
    bool finished() const { return finished_; }

private:
    void frame();
    void begin_bay();
    void bay_update();
    void begin_cockpit(bool credits = false);
    void cockpit_update();
    void credits_update();

    assets assets_;
    core::shared_rng rng_;
    opening::space_scene scene_;
    opening::space_view view_;
    std::unique_ptr<animated_scene> title_scene_;
    opening::space_view::sprite actors_; ///< what the title's animation shows now
    flight::palette_blink blink_;
    content::palette palette_;
    std::vector<std::uint8_t> picture_;
    int skip_ = 0;        ///< the movie's clock gains a tick every seventh simulation tick
    int frame_clock_ = 0; ///< ticks of the game's clock into the frame
    int frame_length_ = 4; ///< ticks of the game's clock a frame lasts (twice that with the title)
    bool finished_ = false;
    bool arrival_ = false; ///< the ship's arrival at the home base: the movie's last stretch and the bay
    bool tune_started_ = false;
    std::shared_ptr<outcome> result_ = std::make_shared<outcome>();
    std::vector<cues::name> cues_; ///< sounds asked for by the bay's steps, played with the update
    int bay_steps_ = 0;
    /// After the space scene: the bay's first picture dissolves in over the last frame (a scatter of
    /// pixels, as the screens of the intro do), and then its animation plays, one step per tick of
    /// the PC's 18.2 Hz clock, to its end.
    enum class phase { movie, dissolving, bay, cockpit, credits };
    phase phase_ = phase::movie;
    std::unique_ptr<animated_scene> bay_scene_;
    content::image bay_shown_;
    cockpit_view cockpit_full_; ///< the cockpit of the doors and the credits, in full colour
    dissolve dissolve_;
    int bay_ticks_ = 0;     ///< simulation ticks since the bay's animation began
    int bay_next_step_ = 0; ///< the tick of the 18.2 Hz clock at which the next step is taken
    flight::palette_cycle glow_;
    int cockpit_clock_ = 0;      ///< ticks of the 18.2 Hz clock since the cockpit began
    int cockpit_next_step_ = 0;
    int credit_clock_ = 0;       ///< ticks of the movie's 80 Hz clock into the credits' step
    static constexpr int cockpit_glow_period = 356; ///< tenths of a simulation tick
    int glow_phase_ = 0;
    int glow_clock_ = 0;
    bool cockpit_shown_ = false; ///< (the first two ticks are black)
};

/// The maker of the original games' opening movie and arrival (this screen), for a game's rules.
std::unique_ptr<opening_maker> make_original_opening_maker();

} // namespace starspeed::games::screens
