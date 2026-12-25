#pragma once
// A talk held inside another screen (a room, a cockpit's call), which the screens' stack never
// holds: the holder gives it its ticks and does what it asks, and this tells of it what the stack
// would have told as it was shown and as it went.

#include "games/common/ui/screen.h"

#include <memory>

namespace starspeed::games::screens {

class talk_host {
public:
    /// What the talk asked for at a tick.
    struct step {
        /// A page it opens, over the holder.
        std::unique_ptr<ui::screen> page;
        /// The talk is over (the holder then ends it, with `end`, before it opens `page`).
        bool over = false;
        /// What is the holder's to hand on as it is: a game loaded, or the program left.
        ui::screen_action through;
    };

    /// Takes `talk` to hold, and tells what is told of it as it is shown.
    void hold(std::unique_ptr<ui::screen> talk);
    /// Whether a talk is held.
    explicit operator bool() const { return talk_ != nullptr; }
    ui::screen* talk() const { return talk_.get(); }
    /// Gives the talk a tick. A talk must be held.
    step update(ui::screen_context& ctx);
    /// The talk goes: what is told of it as it leaves is told, then one left before its end ends
    /// as a talk does. Nothing is held afterwards.
    void end();
    // (A talk that goes with its holder, never ended, tells nothing: as a screen that goes with
    // its game, what it would tell may be gone already.)

private:
    std::unique_ptr<ui::screen> talk_;
    ui::screen::shown_tells tells_;
};

} // namespace starspeed::games::screens
