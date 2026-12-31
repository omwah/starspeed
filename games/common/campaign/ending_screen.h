#pragma once

#include "content/content.h"
#include "core/rng.h"
#include "formats/original/pan.h"
#include "games/common/campaign/ending_canvas.h"
#include "games/common/campaign/ending_layout.h"
#include "games/common/campaign/ending_text.h"
#include "games/common/flight/flight_math.h"
#include "games/common/flight/starfield.h"
#include "games/common/screens/animated_scene.h"
#include "games/common/ui/screen.h"

#include <array>
#include <bitset>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace starspeed::games::common {

/// The end of the game, as the original shows it: the scene of the ending's animation over a few
/// stars drifting down the screen, the page that tells how the expedition went (green, fading in
/// and out), then the new colony's planet rising through the stars while its colours change to
/// those of the outcome, held a while and carried off the top. A key skips ahead from the page on,
/// and ends a scene that has words under it or that would never end by itself. Where it all goes,
/// and in which colours, is its layout record's.
///
/// A scene, a planet or its glow in full colour is put together on an `ending_canvas` instead of
/// from colour numbers. A planet in full colour has no numbers to change: its glow picture is laid
/// over it more and more as the fades run, and the words fade in and out over what is behind them.
class ending_screen final : public ui::screen {
public:
    std::string_view name() const override { return "ending"; }
    using fade_group = ending_fade;
    struct assets {
        std::shared_ptr<const formats::pan_file> scene; ///< the ending's scene
        content::image palette_picture;                 ///< the planet's picture, with its colours
        content::image planet;                          ///< the planet, cut from it (0 is clear)
        /// What is laid over the planet as its colours change, of the planet's size (none:
        /// nothing).
        std::optional<content::image> planet_glow;
        content::font font;                             ///< the text's
        content::font title_font;                       ///< the closing title's
        std::shared_ptr<const formats::pan_file> closing_scene; ///< (none for most endings)
        ending_page page;
        int variant =
            0; ///< the place in the layout's outcomes (0..2 as `ending_variant` for the originals)
        /// Whether the display is in full colour, on which colours that are no entries are drawn as
        /// they are.
        bool in_full_colour = false;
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
    /// colours. (All 0 where something of the ending is in full colour.)
    const std::vector<std::uint8_t>& picture() const { return picture_; }
    /// One colour of the palette in the DAC's 6 bits (for tests).
    std::array<int, 3> colour(int entry) const;
    /// The lines of the page, as broken for the font.
    const std::vector<std::string>& lines() const { return lines_; }
    const std::vector<std::string>& narration() const { return narration_; }
    int planet_y() const { return planet_y_; }
    int scene_steps() const { return scene_steps_; }
    /// How far the planet's glow is laid over it, of 255 (for tests).
    int glow() const { return glow_; }

private:
    void compose(); ///< the stars and the scene (or the planet) into `picture_`
    /// The same for an ending with something in full colour, on `canvas_` in the colours `of`, in
    /// palette entries where the display has no more.
    void compose_full(const ending_canvas::colours& of, bool in_entries);
    /// Lays the picture again over what is in `area`, so that the words there are seen only as far
    /// as they have faded in.
    void veil(render::renderer& r, const render::rect& area);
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
    /// Puts the words' colour and their ground's, where they are no entries, in entries that
    /// nothing else of the ending is drawn in.
    void place_colours();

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
    std::optional<content::rgb> words_;  ///< the words' colour, where the layout's is no entry
    std::optional<content::rgb> ground_; ///< the same of the ground under them
    /// The words are drawn in an entry that is not theirs alone: it stays as it is, and they come
    /// and go without fading.
    bool still_ = false;
    /// (Hyperspeed's words under the scene fade in once they are set, and out before the page; the
    /// scene waits.)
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
    const bool full_;      ///< something of it is in full colour
    ending_canvas canvas_; ///< (then: the picture, made again as it is drawn where `stale_`)
    bool stale_ = true;
    int glow_ = 0, fade_ticks_ = 0; ///< the planet's glow, and the ticks its fades have run
};

} // namespace starspeed::games::common
