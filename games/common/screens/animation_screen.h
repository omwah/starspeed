#pragma once

#include "formats/original/pan.h"
#include "games/common/screens/animated_scene.h"
#include "games/common/ui/screen.h"

#include <memory>

namespace starspeed::games::screens {

/// An animation file played full screen, once, the way Hyperspeed's opening plays them: its
/// background picture with the actors over it, the first step of the control script on the first tick of
/// the PC's 18.2 Hz clock after it begins, then one every two ticks of it (each step lands on a
/// whole tick of that clock). The animation's colours
/// replace the screen's. Any key ends it, and so does the end of the script; the screen then pops
/// itself.
class animation_screen final : public ui::screen {
public:
    std::string_view name() const override { return "title_animation"; }
    /// How many ticks of the 18.2 Hz clock a step of the animation takes.
    static constexpr int clock_ticks_per_step = 2;

    /// `pan` must have a background picture (null: the screen ends at once).
    explicit animation_screen(std::shared_ptr<const formats::pan_file> pan);

    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

    /// The animation as it is now.
    const content::image& image() const { return scene_->image(); }
    /// How many steps have been taken.
    int steps() const { return steps_; }
    bool finished() const { return finished_; }
    /// Whether a key ended it.
    bool skipped() const { return skipped_; }

private:
    std::unique_ptr<animated_scene> scene_;
    int ticks_ = 0;     ///< simulation ticks since the animation began
    int next_step_ = 0; ///< the tick of the 18.2 Hz clock at which the next step is taken
    int steps_ = 1;     ///< (the first picture is on the screen when it begins)
    bool finished_ = false;
    bool skipped_ = false;
};

} // namespace starspeed::games::screens
