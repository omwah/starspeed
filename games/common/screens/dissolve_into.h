#pragma once

#include "games/common/screens/dissolve.h"
#include "games/common/ui/screen.h"
#include "games/common/ui/ui.h"

#include <memory>
#include <utility>

namespace starspeed::games::screens {

/// The original's change from one scene to the next: the last picture of the old one stays on the
/// screen, in its own colours, while the first picture of the new one is dissolved over it a
/// scatter of pixels at a time; when the last pixel is in, the new colours load and the new
/// screen carries on. The new picture is what `next` draws on its first frame. A key cuts it
/// short.
class dissolve_into final : public ui::screen {
public:
    std::string_view name() const override { return "dissolve"; }
    /// `wait`: updates the old picture stays before the dissolve begins; `hold`: updates the new
    /// picture stays, in its colours, before the new screen takes over.
    dissolve_into(content::image from, std::unique_ptr<ui::screen> next, int wait = 0, int hold = 0)
        : shown_(std::move(from)), next_(std::move(next)), wait_(wait), hold_(hold) {
        dissolve_.begin();
    }

    /// The next screen's space, in which its first picture is drawn.
    core::layout_space layout() const override {
        return next_ ? next_->layout() : core::layout_space{};
    }

    ui::screen_action update(ui::screen_context& ctx) override {
        if (ctx.input.any_pressed() || !next_)
            return ui::screen_action::replace(std::move(next_));
        if (wait_ > 0) {
            --wait_;
            return ui::screen_action::none();
        }
        if (target_.pixels.empty()) {
            // (What the next screen shows first: draw it once and keep the picture.)
            next_->draw(ctx);
            target_ = ctx.renderer.screen_image();
        }
        if (!dissolve_.done()) {
            dissolve_.step(shown_.pixels, target_.pixels);
            if (dissolve_.done())
                shown_.pal = target_.pal; // (the new colours load with the last pixels)
            return ui::screen_action::none();
        }
        if (hold_-- <= 0)
            return ui::screen_action::replace(std::move(next_));
        return ui::screen_action::none();
    }

    void draw(ui::screen_context& ctx) override {
        ui::install_image_palette(ctx.renderer, shown_);
        ctx.renderer.clear(0, 0);
        ctx.renderer.draw_sprite({}, 0, 0, shown_);
    }

    const content::image& shown() const { return shown_; }

private:
    content::image shown_, target_;
    std::unique_ptr<ui::screen> next_;
    dissolve dissolve_;
    int wait_ = 0, hold_ = 0;
};

} // namespace starspeed::games::screens
