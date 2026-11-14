#pragma once

#include "content/content.h"
#include "formats/original/pan.h"
#include "games/common/screens/animated_scene.h"
#include "games/common/ui/screen.h"

#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::hyperspeed {

/// What the briefing is made of.
struct briefing_assets {
    std::shared_ptr<const formats::pan_file> figure; ///< the officer who walks in, and the portrait
    content::palette colours;                        ///< the briefing's colours (all 256)
    std::vector<std::string> pages;                  ///< the commander's words, a page at a time
    content::font font;                              ///< the font they are written in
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

private:
    enum class phase { walk, panel_in, dissolve, page_fade, page_hold, done };
    void tick_clock();
    void step_animation();
    void begin_page();
    void apply_colours();

    briefing_assets assets_;
    std::unique_ptr<screens::animated_scene> scene_;
    content::image shown_; ///< what the screen shows (the scene, or a dissolve towards it)
    phase phase_ = phase::walk;
    int ticks_ = 0;        ///< display frames since the briefing began
    int clock_ = 0;        ///< ticks of the 18.2 Hz clock since it began
    int next_step_ = 2;    ///< the tick of that clock at which the animation steps next
    int steps_ = 1;        ///< animation steps taken (the first picture is step one)
    int frame_ = 0;        ///< display frames into the current phase
    int placed_ = 0;       ///< pixels of the dissolve put in so far
    unsigned lfsr_ = 1;
    int page_ = -1;
    int hold_ = 0;         ///< animation steps of the page held so far
    int panel_level_ = 0;  ///< the panel's fade-in level
    int up_ = 16, down_ = 16;      ///< brightness of the page's colour and of the one before it
    bool finished_ = false;
    bool colours_loaded_ = false;
    content::palette now_;         ///< the colours as they are now
};

} // namespace starspeed::games::hyperspeed
