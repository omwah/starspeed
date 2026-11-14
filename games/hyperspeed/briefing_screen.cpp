#include "games/hyperspeed/briefing_screen.h"

#include "games/common/ui/ui.h"

#include <algorithm>

namespace starspeed::games::hyperspeed {

namespace {
constexpr std::size_t pixel_count = 320 * 200;
/// The two colours the pages of words take turns in, and the colours of the panel's frame.
constexpr int page_colour[2] = {0xC0, 0xC1};
constexpr int panel_colours[4] = {213, 214, 215, 216};
constexpr int text_x = 195, text_y_top = 10, text_y_bottom = 98, line_step = 7;

content::rgb green(int level) {
    // (The original sets a DAC entry to 0, level, 0; the palette here holds 8-bit colours.)
    return content::palette::from_vga6(0, static_cast<std::uint8_t>(std::clamp(level, 0, 63)), 0);
}
} // namespace

briefing_screen::briefing_screen(briefing_assets assets) : assets_(std::move(assets)) {
    if (!assets_.figure || !assets_.figure->background) {
        finished_ = true;
        return;
    }
    scene_ = std::make_unique<screens::animated_scene>(*assets_.figure->background, assets_.figure);
    shown_ = scene_->image();
    now_ = *scene_->image().pal;
}

const content::image& briefing_screen::image() const { return shown_; }

void briefing_screen::step_animation() {
    scene_->step();
    ++steps_;
}

void briefing_screen::apply_colours() {
    // From the first step on, the briefing's own colours replace the figure file's.
    if (steps_ >= 2 && phase_ != phase::done && !colours_loaded_) {
        now_ = assets_.colours;
        colours_loaded_ = true;
    }
}

ui::screen_action briefing_screen::update(ui::screen_context& ctx) {
    if (finished_ || ctx.input.any_pressed()) {
        finished_ = true;
        return ui::screen_action::pop();
    }
    ++ticks_;
    clock_ = static_cast<int>(static_cast<long long>(ticks_) * 182065 / 700000);
    ++frame_;
    switch (phase_) {
    case phase::walk:
        if (clock_ >= next_step_) {
            next_step_ = clock_ + 2;
            step_animation();
            shown_ = scene_->image();
            apply_colours();
            if (steps_ >= walk_steps) {
                phase_ = phase::panel_in;
                frame_ = 0;
            }
        }
        break;
    case phase::panel_in: {
        // Level L of the panel's four colours is set over three frames: two of them now, two a frame on.
        const int at = frame_ - 1 + fade_lead, level = at / fade_frames, sub = at % fade_frames;
        if (level < fade_levels) {
            if (sub == 0) {
                now_.colors[panel_colours[0]] = green(level);
                now_.colors[panel_colours[1]] = green(level + 1);
            } else if (sub == 1) {
                now_.colors[panel_colours[2]] = green(level);
                now_.colors[panel_colours[3]] = green(level + 1);
            }
        } else {
            // The animation takes a step, and then the page it has built is dissolved in.
            next_step_ = clock_ + 2;
            step_animation();
            phase_ = phase::dissolve;
            frame_ = 0;
            placed_ = 0;
            lfsr_ = 1;
        }
        break;
    }
    case phase::dissolve: {
        const auto& target = scene_->image();
        for (int n = 0; n < dissolve_per_frame && placed_ < static_cast<int>(pixel_count); ++n, ++placed_) {
            do {
                const bool carry = lfsr_ & 1;
                lfsr_ >>= 1;
                if (carry)
                    lfsr_ ^= 0xB400;
            } while (lfsr_ > pixel_count);
            shown_.pixels[lfsr_ - 1] = target.pixels[lfsr_ - 1];
        }
        if (placed_ >= static_cast<int>(pixel_count)) {
            step_animation();
            begin_page();
        }
        break;
    }
    case phase::page_fade: {
        // Two levels a frame: the new page's colour comes up, then (after the first page) the
        // last page's goes down.
        if (up_ < 63) {
            up_ = std::min(63, up_ + 2);
            now_.colors[page_colour[page_ & 1]] = green(up_);
        } else if (page_ > 0 && down_ > 16) {
            down_ = std::max(16, down_ - 2);
            now_.colors[page_colour[(page_ + 1) & 1]] = green(down_);
        } else {
            phase_ = phase::page_hold;
            hold_ = 0;
        }
        break;
    }
    case phase::page_hold:
        if (clock_ >= next_step_) {
            next_step_ = clock_ + 2;
            step_animation();
            shown_ = scene_->image();
            // A few steps before the page ends the game tells the animation (variable one) that
            // the commander has finished speaking.
            if (hold_ == page_steps - 6)
                scene_->set_variable(1, 1);
            if (++hold_ >= page_steps) {
                if (static_cast<std::size_t>(page_ + 1) < assets_.pages.size() && page_ < 4)
                    begin_page();
                else
                    phase_ = phase::done;
            }
        }
        break;
    case phase::done:
        break;
    }
    return ui::screen_action::none();
}

void briefing_screen::begin_page() {
    ++page_;
    phase_ = phase::page_fade;
    frame_ = 0;
    up_ = 16;
    now_.colors[page_colour[page_ & 1]] = green(16);
    if (page_ == 0)
        now_.colors[page_colour[1]] = green(16);
    down_ = 63;
}

void briefing_screen::draw(ui::screen_context& ctx) {
    if (!scene_)
        return;
    auto& r = ctx.renderer;
    content::image frame = phase_ == phase::dissolve || phase_ == phase::walk || phase_ == phase::panel_in
                               ? shown_
                               : scene_->image();
    frame.pal = now_;
    frame.pal_first = 0;
    frame.pal_last = 255;
    ui::install_image_palette(r, frame);
    r.clear(0, 0);
    r.draw_sprite({}, 0, 0, frame);
    // A page stays where it was drawn while its colour fades away; once the next page has faded
    // in, the room is cleared of it.
    if (phase_ != phase::dissolve) {
        for (int p = std::max(0, phase_ == phase::page_fade ? page_ - 1 : page_);
             p <= page_ && static_cast<std::size_t>(p) < assets_.pages.size(); ++p) {
            render::text_style style;
            style.fg = static_cast<render::color_index>(page_colour[p & 1]);
            int y = (p & 1) == 0 ? text_y_top : text_y_bottom;
            const std::string& text = assets_.pages[static_cast<std::size_t>(p)];
            std::size_t from = 0;
            while (from <= text.size()) {
                const std::size_t to = text.find('\r', from);
                const std::string line =
                    text.substr(from, to == std::string::npos ? std::string::npos : to - from);
                r.draw_text({}, assets_.font, style, text_x, y, line);
                y += line_step;
                if (to == std::string::npos)
                    break;
                from = to + 1;
            }
        }
    }
}

} // namespace starspeed::games::hyperspeed
