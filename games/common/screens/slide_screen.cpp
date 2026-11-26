#include "games/common/screens/slide_screen.h"

#include "games/common/ui/ui.h"

#include <utility>

namespace starspeed::games::screens {

slide_screen::slide_screen(std::vector<std::shared_ptr<const content::image>> pictures, int first_hold)
    : pictures_(std::move(pictures)), first_hold_(first_hold) {
    finished_ = pictures_.empty();
}

ui::screen_action slide_screen::update(ui::screen_context& ctx) {
    if (first_cue_)
        ctx.play(*std::exchange(first_cue_, std::nullopt));
    if (finished_ || ctx.input.any_pressed()) {
        finished_ = true;
        return ui::screen_action::pop();
    }
    ++frame_;
    // The colours of picture i are loaded `first_hold - 1 + (i - 1) * hold` frames in, and the
    // picture itself a frame after; the show ends when the colours of the one after the last
    // would be loaded.
    const int n = static_cast<int>(pictures_.size());
    for (int i = 1; i <= n; ++i) {
        const int loaded = first_hold_ - 1 + (i - 1) * hold;
        if (frame_ == loaded) {
            if (i == n) {
                finished_ = true;
                return ui::screen_action::pop();
            }
            palette_ = static_cast<std::size_t>(i);
        } else if (frame_ == loaded + 1 && i < n) {
            picture_ = static_cast<std::size_t>(i);
        }
    }
    return ui::screen_action::none();
}

void slide_screen::draw(ui::screen_context& ctx) {
    if (pictures_.empty())
        return;
    auto& r = ctx.renderer;
    ui::install_image_palette(r, colours());
    r.clear(0, 0);
    r.draw_sprite({}, 0, 0, shown());
}

} // namespace starspeed::games::screens
