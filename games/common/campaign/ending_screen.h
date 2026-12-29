#pragma once

#include "content/content.h"
#include "core/rng.h"
#include "formats/original/pan.h"
#include "games/common/campaign/ending_layout.h"
#include "games/common/campaign/ending_text.h"
#include "games/common/flight/flight_math.h"
#include "games/common/flight/starfield.h"
#include "games/common/screens/animated_scene.h"
#include "games/common/ui/screen.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include <vector>

namespace starspeed::games::common {

/// The end of the game, as the original shows it: the scene of the ending's animation over a few
/// stars drifting down the screen, the page that tells how the expedition went (green, fading in
/// and out), then the new colony's planet rising through the stars while its colours change to
/// those of the outcome, held a while and carried off the top. A key skips ahead from the page on,
/// and ends a scene that has words under it. Where it all goes, and in which colours, is its layout
/// record's.
class ending_screen final : public ui::screen {
public:
    std::string_view name() const override { return "ending"; }
    using fade_group = ending_fade;
    struct assets {
        std::shared_ptr<const formats::pan_file> scene; ///< the ending's scene
        content::image palette_picture;                 ///< the planet's picture, with its colours
        content::image planet;                          ///< the planet, cut from it (0 is clear)
        content::font font;                             ///< the text's
        content::font title_font;                       ///< the closing title's
        std::shared_ptr<const formats::pan_file> closing_scene; ///< (none for most endings)
        ending_page page;
        int variant =
            0; ///< the place in the layout's outcomes (0..2 as `ending_variant` for the originals)
        bool signed_colour_steps = false; ///< (the second game's gradients divide with the sign)
        ending_layout layout;             ///< where everything goes, the colours and the fades
        std::shared_ptr<const flight::flight_math> math;
        flight::starfield::tables star_tables;
        /// The screen the game goes back to when the ending is over (unset or null: the ending just leaves).
        std::function<std::unique_ptr<ui::screen>()> title;
    };
    ending_screen(assets a, core::shared_rng chance);

    /// The record's space.
    core::layout_space layout() const override { return assets_.layout.space; }
    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

    enum class phase {
        scene, page_in, page_wait, page_out, planet_in, tune, fades, hold, planet_out, done,
        closing_in, closing_wait, closing_scene
    };
    phase current() const { return phase_; }
    /// What is on the screen (palette indices, one a unit of the space, without the words), and the
    /// colours.
    const std::vector<std::uint8_t>& picture() const { return picture_; }
    /// One colour of the palette in the DAC's 6 bits (for tests).
    std::array<int, 3> colour(int entry) const;
    /// The lines of the page, as broken for the font.
    const std::vector<std::string>& lines() const { return lines_; }
    const std::vector<std::string>& narration() const { return narration_; }
    int planet_y() const { return planet_y_; }
    int scene_steps() const { return scene_steps_; }

private:
    void compose(); ///< the stars and the scene (or the planet) into `picture_`
    void layout_page();
    void begin_page();
    std::string_view outcome_tune() const; ///< the cue heard once the planet is up
    void begin_planet();
    void begin_fades();
    void end_fades(); ///< the planet is held, or the closing words are set over it
    void leave_closing(); ///< from the closing words: the last animation, or the end
    void move_stars();
    void gradient(int first, int last);
    void apply_group(int index);
    void upload_text_colour(int level);

    assets assets_;
    core::shared_rng rng_;
    std::unique_ptr<screens::animated_scene> scene_;
    flight::starfield stars_;
    std::vector<std::uint8_t> picture_;
    std::array<std::array<std::uint8_t, 3>, 256> dac_{}; ///< the colours as the original keeps them
    phase phase_ = phase::scene;
    bool started_ = false;
    int ticks_ = 0;       ///< in the phase
    int next_step_ = 0;   ///< (the scene's, in the original's clock)
    int scene_steps_ = 0;
    bool drifting_ = true;
    int level_ = 0; ///< the text colour's green
    /// (Hyperspeed's words under the scene fade in once they are set, and out before the page; the scene waits.)
    enum class narration_fade { none, in, out };
    narration_fade narrating_ = narration_fade::none;
    std::vector<std::string> lines_;
    std::vector<std::string> narration_;
    std::vector<int> narration_y_;
    std::vector<int> line_y_;
    int planet_y_ = 125;
    int step_clock_ = 0, steps_ = 0;
    bool key_seen_ = false;
    // The colour fades: the groups in the order each pass runs them.
    struct running {
        int group;
        int current[3];
        int delta[3];
    };
    std::vector<running> pass_[2];
    int pass_index_ = 0, round_ = 0, in_round_ = 0;
    int hold_left_ = 0;
};

} // namespace starspeed::games::common
