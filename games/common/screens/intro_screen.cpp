#include "games/common/screens/intro_screen.h"

#include "games/common/ui/ui.h"

#include <algorithm>

namespace starspeed::games::screens {

namespace {
constexpr int width = 320, height = 200, pixel_count = width * height; // 0xFA00
constexpr int ticks_per_skip = 7;

content::image blank() {
    content::image img;
    img.width = width, img.height = height;
    img.pixels.assign(pixel_count, 0);
    return img;
}
} // namespace

intro_screen::intro_screen(std::vector<std::shared_ptr<const content::image>> pictures)
    : pictures_(std::move(pictures)), shown_(blank()), black_(blank()) {
    begin_dissolve();
}

void intro_screen::begin_dissolve() {
    target_ = next_ < pictures_.size() ? pictures_[next_].get() : &black_;
    lfsr_ = 1;
    placed_ = 0;
    phase_ = phase::dissolving;
}

void intro_screen::dissolve_frame() {
    // The order the pixels come in: a 16-bit shift register that visits every value once, skipping
    // those past the end of the screen.
    for (int n = 0; n < pixels_per_frame && placed_ < pixel_count; ++n, ++placed_) {
        do {
            const bool carry = lfsr_ & 1;
            lfsr_ >>= 1;
            if (carry)
                lfsr_ ^= 0xB400;
        } while (lfsr_ > pixel_count);
        const std::size_t at = static_cast<std::size_t>(lfsr_ - 1);
        shown_.pixels[at] = target_->pixels[at];
    }
}

ui::screen_action intro_screen::update(ui::screen_context& ctx) {
    if (ctx.input.any_pressed())
        key_seen_ = true;
    switch (phase_) {
    case phase::dissolving:
        dissolve_frame();
        if (placed_ >= pixel_count) {
            // (The frame after the last pixels is the one that ends the dissolve.)
            if (next_ >= pictures_.size()) {
                phase_ = phase::done;
            } else {
                ++next_;
                phase_ = phase::holding;
                clock_ = 0;
            }
        }
        break;
    case phase::holding:
        if (++skip_ >= ticks_per_skip)
            skip_ = 0;
        else
            ++clock_;
        if (clock_ >= hold_ticks || key_seen_)
            begin_dissolve();
        break;
    case phase::done:
        return ui::screen_action::pop();
    }
    return ui::screen_action::none();
}

void intro_screen::draw(ui::screen_context& ctx) {
    auto& r = ctx.renderer;
    if (!palettes_set_) {
        // The original loads every picture (and with it its colours) before the first dissolve.
        for (const auto& p : pictures_)
            ui::install_image_palette(r, *p);
        palettes_set_ = true;
    }
    r.clear(0, 0);
    r.draw_sprite({}, 0, 0, shown_);
}

} // namespace starspeed::games::screens
