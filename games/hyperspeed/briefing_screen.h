#pragma once

#include "content/content.h"
#include "formats/original/pan.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/animated_scene.h"
#include "games/common/screens/dissolve.h"
#include "games/common/ui/screen.h"
#include "games/dos16/present/kept_models.h"

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::hyperspeed {

/// One set of ships the briefing shows, a model at a time, each in four windows.
struct ship_set {
    std::shared_ptr<const formats::model_catalog> models;
    std::vector<int> order;      ///< the models shown, in turn
    std::vector<int> distances;  ///< how far the camera stands from each model (by model number)
    int first_text = 0;          ///< the string of the first model's two captions (two to a model)
    int label = -1;              ///< the string of the label that blinks (-1: none)
    bool big_view = false;       ///< ends with a long look at model 3 from above
};

/// What the briefing is made of.
struct briefing_assets {
    std::shared_ptr<const formats::pan_file> figure; ///< the officer who walks in, and the portrait
    content::palette colours;                        ///< the briefing's colours (all 256)
    std::vector<std::string> pages;                  ///< the commander's words, a page at a time
    content::font font;                              ///< the font they are written in
    std::shared_ptr<const space3d::trig> trig;       ///< the 3D routines' tables
    present::presentation* presentation =
        nullptr; ///< what draws the models (not owned; null: the original)
    std::vector<ship_set> ships;                     ///< the ship pages, in order
    /// What follows: the colours the officer's walk-out leaves the screen with, and the two
    /// animations after it (a figure walking, a ship being dropped).
    content::palette end_colours;
    std::shared_ptr<const formats::pan_file> walk, drop;
    /// The screen that follows (the credits in the docking bay's cockpit): the last picture of the
    /// drop is dissolved into its first. Null: the briefing just ends.
    std::function<std::unique_ptr<ui::screen>()> after;
};

/// The briefing that follows the title: an officer walks into a green wireframe room, a portrait
/// of two officers is dissolved in, and the commander's words come up page by page in the
/// right-hand panel, each page fading in as the last one fades away. The officer keeps moving
/// throughout.
///
/// Everything runs on the original's clock of 18.2 Hz ticks: the animation takes a step every two
/// ticks (whole ticks of that clock), the fades and the dissolve one step per display frame.
class briefing_screen final : public ui::screen {
public:
    std::string_view name() const override { return "briefing"; }
    explicit briefing_screen(briefing_assets assets);

    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

    /// The picture without the text, and the colours that go with it.
    const content::image& image() const;
    /// The page of words on the screen (-1: none yet) and the brightness of the colours of its
    /// text and of the page before it (0..63).
    int page() const { return page_; }
    bool finished() const { return finished_; }

    /// What the original does, in order and in 18.2 Hz ticks from the start of the briefing.
    static constexpr int walk_steps = 45;        ///< animation steps before the panel fades in
    static constexpr int fade_levels = 17;       ///< steps of the panel's fade-in
    static constexpr int fade_frames = 3;        ///< display frames each takes
    static constexpr int fade_lead = -2;         ///< frames the fade starts after the last step ends
    static constexpr int dissolve_per_frame = 457;
    static constexpr int page_steps = 156;       ///< animation steps a page of words is held
    static constexpr int end_steps = 41;         ///< steps the officer takes after the last page

private:
    enum class phase {
        walk, panel_in, dissolve, page_fade, page_hold, ship_frames, ship_steps, ship_clear, ship_wait,
        end_clear, fade_out, end_steps, change, walk_anim, drop_anim, done
    };
    struct stage {
        bool ship;
        int index; ///< the page of words (its string), or the set of ships
    };
    struct text_item {
        int string, x, y, colour;
    };
    void step_animation();
    void begin_stage();
    void load_animation(std::shared_ptr<const formats::pan_file> pan);
    void begin_page(int string, bool both);
    void enter_stage(bool dissolved);
    void begin_ship(int set);
    void ship_frame();
    void end_ship_model();
    void draw_ship_windows(const ship_set& set, int model);
    void draw_big_view();
    void apply_colours();
    void set_panel_brightness(bool bright);

    briefing_assets assets_;
    std::unique_ptr<screens::animated_scene> scene_;
    present::kept_models kept_; ///< the ships' pictures with the models apart (drawn by the GPU)
    std::unique_ptr<present::model_painter> kept_painter_; ///< (made when first needed)
    content::image shown_; ///< what the screen shows (the scene, or a dissolve towards it)
    phase phase_ = phase::walk;
    int ticks_ = 0;        ///< display frames since the briefing began
    int clock_ = 0;        ///< ticks of the 18.2 Hz clock since it began
    int next_step_ = 2;    ///< the tick of that clock at which the animation steps next
    int steps_ = 1;        ///< animation steps taken (the first picture is step one)
    int frame_ = 0;        ///< display frames into the current phase
    screens::dissolve dissolve_;
    int page_ = -1;        ///< the string of the page of words on the screen (-1: none yet)
    int pages_shown_ = 0;  ///< pages of words begun so far (they take turns in two colours)
    std::vector<stage> plan_;
    int stage_ = -1;
    int colour_ = 0xC0, other_colour_ = 0xC1; ///< the colours of the page of words and of the one before
    std::vector<text_item> text_, fading_text_;
    int hold_ = 0;         ///< animation steps of the page held so far
    bool finale_ = false;  ///< the dissolve in progress leads to the closing animations
    int leaving_ = 0;      ///< steps taken since the last page (or frames of the fade, while it fades)
    int ship_set_ = 0, ship_model_ = 0, ship_frame_ = 0, ship_steps_ = 0;
    bool big_view_ = false;
    int wait_until_ = 0;   ///< (sim ticks) when the pause after a model ends
    int beat_ = 9;          ///< (the original's clock, see update)
    int counter_ = 0;       ///< its beats since the last frame was drawn
    std::uint16_t angle_ = 0;
    std::vector<std::uint8_t> last_scene_; ///< the animation's picture as it was before the last step
    int panel_level_ = 0;  ///< the panel's fade-in level
    int up_ = 16, down_ = 16;      ///< brightness of the page's colour and of the one before it
    bool finished_ = false;
    bool hurry_ = false;   ///< a key has asked for the wait the page or the model is in to end
    bool colours_loaded_ = false;
    content::palette now_;         ///< the colours as they are now
};

} // namespace starspeed::games::hyperspeed
