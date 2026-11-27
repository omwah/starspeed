#pragma once

#include "games/common/ui/screen.h"

namespace starspeed::games::ui {

/// Asks whether the game is to end, over whatever is on display (which stands still meanwhile). Y, or a gamepad's
/// south button, ends it; any other key or button goes back. Either way it acts as the key is let up, so the screen
/// below does not see it held.
class quit_prompt final : public screen {
public:
    /// @param captures whether the screen below holds the mouse (it goes on being held).
    explicit quit_prompt(bool captures = false) : captures_(captures) {}
    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;
    bool captures_mouse() const override { return captures_; }

private:
    bool captures_;
    input::input_code answer_; ///< the key or button that answered, until it is let up
};

/// What a screen returns for its way out of the game: the question first.
screen_action ask_to_quit(bool captures_mouse = false);

} // namespace starspeed::games::ui
