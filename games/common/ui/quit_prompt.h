#pragma once

#include "core/words.h"
#include "games/common/ui/prompt_layout.h"
#include "games/common/ui/screen.h"

#include <functional>
#include <string>
#include <utility>

namespace starspeed::games::ui {

/// Asks whether the game is to end, over whatever is on display (which stands still meanwhile). Y,
/// or a gamepad's south button, ends it; any other key or button goes back. Either way it acts as
/// the key is let up, so the screen below does not see it held.
class confirm_prompt : public screen {
public:
    std::string_view name() const override { return "confirm"; }
    /// `question` (and a line `below` it, if any) is answered by `yes`.
    /// @param captures whether the screen below holds the mouse (it goes on being held).
    /// @param place where the frame goes (the original's by default).
    confirm_prompt(std::string question, std::string below, std::function<screen_action()> yes,
                   bool captures = false, prompt_layout place = {})
        : question_(std::move(question)), below_(std::move(below)), yes_(std::move(yes)),
          captures_(captures), place_(place) {}
    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;
    bool captures_mouse() const override { return captures_; }
    bool keeps_layout() const override { return true; }
    /// Where the frame goes.
    const prompt_layout& place() const { return place_; }

private:
    std::string question_, below_;
    std::function<screen_action()> yes_;
    bool captures_;
    prompt_layout place_;
    input::input_code answer_; ///< the key or button that answered, until it is let up
};

/// The question asked before the program ends.
class quit_prompt final : public confirm_prompt {
public:
    std::string_view name() const override { return "quit_prompt"; }
    explicit quit_prompt(bool captures = false, prompt_layout place = {})
        : confirm_prompt(
              core::tr("quit_prompt.quit"), {}, [] { return screen_action::quit(); }, captures,
              place) {}
};

/// Whether `code` is a notch of the mouse's wheel, which answers no question and binds to nothing.
inline bool is_wheel(const input::input_code& code) {
    return code == "mouse:wheel_up" || code == "mouse:wheel_down";
}

/// What a screen returns for its way out of the game: the question first.
screen_action ask_to_quit(bool captures_mouse = false, prompt_layout place = {});

} // namespace starspeed::games::ui
