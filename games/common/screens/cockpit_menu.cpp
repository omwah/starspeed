#include "games/common/screens/cockpit_menu.h"

#include "games/common/screens/bay_doors.h"
#include "games/common/screens/window_backdrop.h"
#include "games/common/ui/quit_prompt.h"

namespace starspeed::games::screens {

namespace {
// The rush: frames of four updates, the stars as at this speed for a while, then ten slower each frame.
constexpr int rush_updates = 4, rush_speed = 150, rush_full_frames = 38, rush_slowing = 10;
// (Temporary: the values the menu had before its layout.)
constexpr int old_text_x = 0x20, old_text_w = 0x108;
constexpr int old_title_y = 0x18, old_rule_y = 0x23, old_first_y = 0x28, old_line_step = 10;
constexpr int old_green = 0x13, old_white = 0x0F;
} // namespace

cockpit_menu_screen::cockpit_menu_screen(std::string name, assets a, std::string title, std::vector<item> items,
                                         chosen on_choose, core::shared_rng chance)
    : name_(std::move(name)), assets_(std::move(a)), title_(std::move(title)), items_(std::move(items)),
      on_choose_(std::move(on_choose)), rng_(std::move(chance)) {
    panel_ = window_panel(assets_.layout, assets_.cockpit, assets_.palette, assets_.instruments);
    stars_->scatter(rng_, assets_.star_tables, assets_.layout.window.w, assets_.layout.window.h);
}

void cockpit_menu_screen::add_line(item line, std::function<screen_action()> on_choose) {
    items_.push_back(std::move(line));
    if (items_.size() == static_cast<std::size_t>(assets_.layout.menu.lines_a_page) + 1)
        set_seven_lines();
    added_.push_back(std::move(on_choose));
}

int cockpit_menu_screen::line_at(int x, int y, int count) const {
    const auto& m = assets_.layout.menu;
    if (x < m.text_x || x >= m.text_x + m.text_w || y < m.first_y)
        return 0;
    const int line = (y - m.first_y) / m.line_step + 1;
    return line <= count ? line : 0;
}

std::optional<std::pair<int, int>> cockpit_menu_screen::take_pointer_place() {
    if (!pause_ || std::exchange(pointer_placed_, true))
        return std::nullopt;
    const auto lines = static_cast<int>(std::min(items_.size(), page_));
    if (old_path)
        return std::pair{old_text_x + old_text_w / 2,
                         old_first_y - raised_ + lines * old_line_step / 2};
    const auto& m = assets_.layout.menu;
    return std::pair{m.text_x + m.text_w / 2, m.first_y - raised_ + lines * m.line_step / 2};
}

screen_action cockpit_menu_screen::leave_for(screen_action action) {
    after_ = std::move(action);
    departing_ = true;
    return screen_action::none();
}

screen_action cockpit_menu_screen::update(screen_context& ctx) {
    if (old_path)
        return old_update(ctx);
    if (panel_)
        panel_->tick();
    const auto& in = ctx.input;
    if (sink_ && *sink_)
        leave_for(screen_action::push(std::move(*std::exchange(sink_, nullptr))));
    if (departing_) {
        if (rush_frame_ < 0) {
            ctx.play(departure_.cue);
            if (!departure_.star_rush || !departure_.math) {
                departing_ = false;
                return std::move(after_);
            }
            rush_frame_ = 0;
            rush_ticks_ = rush_updates - 1;
        }
        if (++rush_ticks_ < rush_updates)
            return screen_action::none();
        rush_ticks_ = 0;
        const int speed = rush_speed - rush_slowing * std::max(0, rush_frame_ - rush_full_frames + 1);
        if (speed < rush_slowing) {
            departing_ = false;
            rush_frame_ = -1;
            return std::move(after_);
        }
        const int w = assets_.layout.window.w - 1, h = assets_.layout.window.h - 1;
        stars_->run_out(rng_, assets_.star_tables, speed, flight::measure_frame(rush_updates).rate, w, h, w, h);
        ++rush_frame_;
        return screen_action::none();
    }
    if (live_ && !plain_)
        items_ = live_();
    if (capture_) {
        if (std::exchange(capture_fresh_, false) || in.codes_pressed().empty())
            return screen_action::none();
        const auto taken = std::exchange(capture_, nullptr);
        if (!in.code_pressed("key:escape")) {
            ctx.play(cues::confirm);
            taken(*in.codes_pressed().begin());
        }
        return screen_action::none();
    }
    if (in.pressed("ui.back") && has_back_) {
        if (back_.what == screen_action::kind::quit) // (ending the game is asked about first)
            return ui::ask_to_quit(captures_mouse());
        return std::move(back_);
    }
    const auto count = items_.size();
    if (count == 0 || plain_)
        return screen_action::none();
    if (in.pressed("ui.up") && selected_ > 0)
        --selected_;
    if (in.pressed("ui.down") && selected_ + 1 < count)
        ++selected_;
    const auto first = first_shown();
    const int under = line_at(in.pointer_x(), in.pointer_y() + raised_, static_cast<int>(std::min(count - first, page_)));
    const bool clicked = in.code_pressed("mouse:left") && in.pressed("ui.select");
    if (under > 0 && (clicked || in.pointer_dx() != 0 || in.pointer_dy() != 0))
        selected_ = first + static_cast<std::size_t>(under - 1);
    if (clicked && under == 0)
        return screen_action::none(); // (a click beside the lines chooses nothing)
    if (adjust_ && (in.pressed("ui.left") || in.pressed("ui.right"))) {
        ctx.play(cues::confirm);
        adjust_(selected_, in.pressed("ui.left") ? -1 : 1);
    }
    if (in.pressed("ui.select") && items_[selected_].enabled) {
        ctx.play(cues::confirm);
        if (const auto own = count - added_.size(); selected_ >= own)
            return added_[selected_ - own]();
        if (on_choose_)
            return on_choose_(selected_);
    }
    return screen_action::none();
}

void cockpit_menu_screen::draw(screen_context& ctx) {
    if (old_path)
        return old_draw(ctx);
    auto& r = ctx.renderer;
    const auto& l = assets_.layout;
    const auto& m = l.menu;
    r.set_palette(0, assets_.palette.colors);
    if (panel_)
        panel_->apply_colours(r);
    if (green_level_ >= 0) {
        const auto level = static_cast<std::uint8_t>(green_level_ > 63 ? 63 : green_level_);
        const content::rgb colour = content::palette::from_vga6(0, level, 0);
        r.set_palette(m.green, std::span<const content::rgb>(&colour, 1));
    }
    r.clear(0, 0);
    content::image picture =
        window_backdrop(l, panel_.get(), assets_.instruments, assets_.backdrop);
    // The stars still in the dark view.
    const int w = l.window.w, h = l.window.h;
    for (int i = 0; i < flight::starfield::count; ++i) {
        const auto s = stars_->at(i);
        const auto plot = [&](int x, int y) {
            x += (w - 1) / 2, y += (h - 1) / 2;
            const int px = l.window.x + x, py = l.window.y + y;
            if (x >= 0 && x < w && y >= 0 && y < h && px >= 0 && px < picture.width && py >= 0 &&
                py < picture.height)
                picture
                    .pixels[static_cast<std::size_t>(py) * static_cast<std::size_t>(picture.width) +
                            static_cast<std::size_t>(px)] = static_cast<std::uint8_t>(s.colour);
        };
        if (rush_frame_ < 0) {
            plot(s.x, s.y);
            continue;
        }
        const auto line = stars_->streak_of(i); // (a line from where the star was to where it is)
        const int steps = std::max(std::abs(line.x1 - line.x0), std::abs(line.y1 - line.y0));
        for (int k = 0; k <= steps; ++k)
            plot(steps ? line.x0 + (line.x1 - line.x0) * k / steps : line.x0,
                 steps ? line.y0 + (line.y1 - line.y0) * k / steps : line.y0);
    }
    if (doors_ && panel_)
        draw_bay_doors(picture.pixels, *doors_, door_tick_);
    r.draw_sprite({}, 0, 0, picture);
    // A faint green for lines not to be had: in a colour the picture does not use.
    int faint = m.green;
    {
        bool used[256] = {};
        for (const auto pixel : picture.pixels)
            used[pixel] = true;
        for (int i = std::min(m.faint_from, 255); i > m.green; --i)
            if (!used[i] && i != m.white) {
                faint = i;
                const content::rgb colour = content::palette::from_vga6(
                    static_cast<std::uint8_t>(m.faint.r), static_cast<std::uint8_t>(m.faint.g),
                    static_cast<std::uint8_t>(m.faint.b));
                r.set_palette(faint, std::span<const content::rgb>(&colour, 1));
                break;
            }
    }
    auto line = [&](int y, const std::string& words, int colour) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(colour);
        const int width = r.text_width(assets_.font, words);
        r.draw_text({}, assets_.font, style, m.text_x + (m.text_w - width) / 2, y, words);
    };
    if (rush_frame_ >= 0)
        return; // (the view is empty but for the stars)
    std::string title = capture_ ? capture_title_ : title_;
    if (!capture_ && !plain_ && items_.size() > page_)
        title += " " + std::to_string(selected_ / page_ + 1) + "/" +
                 std::to_string((items_.size() + page_ - 1) / page_);
    if (!title.empty()) {
        line(m.title_y - raised_, title, m.green);
        const int half =
            static_cast<int>((title.size() * static_cast<std::size_t>(m.rule_letter)) >> 1) +
            m.rule_extra;
        r.line({}, {static_cast<render::color_index>(m.green), render::color_op::replace},
               m.rule_centre - half, m.rule_y - raised_, m.rule_centre + half, m.rule_y - raised_);
    }
    if (capture_) {
        line(m.first_y + m.capture_line * m.line_step, "Press a key or button", m.white);
        line(m.first_y + m.capture_escape_line * m.line_step, "Escape cancels", m.green);
        return;
    }
    const auto first = plain_ ? 0 : first_shown();
    const auto end = plain_ ? items_.size() : std::min(items_.size(), first + page_);
    for (std::size_t i = first; i < end; ++i)
        line(m.first_y - raised_ + static_cast<int>(i - first) * m.line_step, items_[i].label,
             !plain_ && i == selected_ ? m.white
             : items_[i].dim           ? faint
                                       : m.green);
    if (!note_.empty())
        line(m.first_y - raised_ + static_cast<int>(page_) * m.line_step, note_, m.green);
}

int cockpit_menu_screen::old_line_at(int x, int y, int count) {
    if (x < old_text_x || x >= old_text_x + old_text_w || y < old_first_y)
        return 0;
    const int line = (y - old_first_y) / old_line_step + 1;
    return line <= count ? line : 0;
}

screen_action cockpit_menu_screen::old_update(screen_context& ctx) {
    panel_->tick();
    const auto& in = ctx.input;
    if (sink_ && *sink_)
        leave_for(screen_action::push(std::move(*std::exchange(sink_, nullptr))));
    if (departing_) {
        if (rush_frame_ < 0) {
            ctx.play(departure_.cue);
            if (!departure_.star_rush || !departure_.math) {
                departing_ = false;
                return std::move(after_);
            }
            rush_frame_ = 0;
            rush_ticks_ = rush_updates - 1;
        }
        if (++rush_ticks_ < rush_updates)
            return screen_action::none();
        rush_ticks_ = 0;
        const int speed =
            rush_speed - rush_slowing * std::max(0, rush_frame_ - rush_full_frames + 1);
        if (speed < rush_slowing) {
            departing_ = false;
            rush_frame_ = -1;
            return std::move(after_);
        }
        constexpr int w = cockpit_panel::window_w - 1, h = cockpit_panel::window_h - 1;
        stars_->run_out(rng_, assets_.star_tables, speed, flight::measure_frame(rush_updates).rate,
                        w, h, w, h);
        ++rush_frame_;
        return screen_action::none();
    }
    if (live_ && !plain_)
        items_ = live_();
    if (capture_) {
        if (std::exchange(capture_fresh_, false) || in.codes_pressed().empty())
            return screen_action::none();
        const auto taken = std::exchange(capture_, nullptr);
        if (!in.code_pressed("key:escape")) {
            ctx.play(cues::confirm);
            taken(*in.codes_pressed().begin());
        }
        return screen_action::none();
    }
    if (in.pressed("ui.back") && has_back_) {
        if (back_.what == screen_action::kind::quit) // (ending the game is asked about first)
            return ui::ask_to_quit(captures_mouse());
        return std::move(back_);
    }
    const auto count = items_.size();
    if (count == 0 || plain_)
        return screen_action::none();
    if (in.pressed("ui.up") && selected_ > 0)
        --selected_;
    if (in.pressed("ui.down") && selected_ + 1 < count)
        ++selected_;
    const auto first = first_shown();
    const int under = old_line_at(in.pointer_x(), in.pointer_y() + raised_,
                                  static_cast<int>(std::min(count - first, page_)));
    const bool clicked = in.code_pressed("mouse:left") && in.pressed("ui.select");
    if (under > 0 && (clicked || in.pointer_dx() != 0 || in.pointer_dy() != 0))
        selected_ = first + static_cast<std::size_t>(under - 1);
    if (clicked && under == 0)
        return screen_action::none(); // (a click beside the lines chooses nothing)
    if (adjust_ && (in.pressed("ui.left") || in.pressed("ui.right"))) {
        ctx.play(cues::confirm);
        adjust_(selected_, in.pressed("ui.left") ? -1 : 1);
    }
    if (in.pressed("ui.select") && items_[selected_].enabled) {
        ctx.play(cues::confirm);
        if (const auto own = count - added_.size(); selected_ >= own)
            return added_[selected_ - own]();
        if (on_choose_)
            return on_choose_(selected_);
    }
    return screen_action::none();
}

void cockpit_menu_screen::old_draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    r.set_palette(0, assets_.palette.colors);
    panel_->apply_colours(r);
    if (green_level_ >= 0) {
        const auto level = static_cast<std::uint8_t>(green_level_ > 63 ? 63 : green_level_);
        const content::rgb colour = content::palette::from_vga6(0, level, 0);
        r.set_palette(old_green, std::span<const content::rgb>(&colour, 1));
    }
    r.clear(0, 0);
    content::image picture;
    picture.width = cockpit_panel::width, picture.height = cockpit_panel::height;
    picture.pixels = panel_->compose(assets_.instruments);
    // The stars still in the dark view.
    constexpr int w = cockpit_panel::window_w, h = cockpit_panel::window_h;
    for (int i = 0; i < flight::starfield::count; ++i) {
        const auto s = stars_->at(i);
        const auto plot = [&](int x, int y) {
            x += (w - 1) / 2, y += (h - 1) / 2;
            if (x >= 0 && x < w && y >= 0 && y < h)
                picture.pixels[static_cast<std::size_t>(cockpit_panel::window_y + y) * picture.width +
                               static_cast<std::size_t>(cockpit_panel::window_x + x)] =
                    static_cast<std::uint8_t>(s.colour);
        };
        if (rush_frame_ < 0) {
            plot(s.x, s.y);
            continue;
        }
        const auto l = stars_->streak_of(i); // (a line from where the star was to where it is)
        const int steps = std::max(std::abs(l.x1 - l.x0), std::abs(l.y1 - l.y0));
        for (int k = 0; k <= steps; ++k)
            plot(steps ? l.x0 + (l.x1 - l.x0) * k / steps : l.x0,
                 steps ? l.y0 + (l.y1 - l.y0) * k / steps : l.y0);
    }
    if (doors_)
        draw_bay_doors(picture.pixels, *doors_, door_tick_);
    r.draw_sprite({}, 0, 0, picture);
    // A faint old_green for lines not to be had: in a colour the picture does not use.
    int faint = old_green;
    {
        bool used[192] = {};
        for (const auto pixel : picture.pixels)
            if (pixel < 192)
                used[pixel] = true;
        for (int i = 191; i > old_green; --i)
            if (!used[i] && i != old_white) {
                faint = i;
                const content::rgb colour = content::palette::from_vga6(0, 0x1A, 0);
                r.set_palette(faint, std::span<const content::rgb>(&colour, 1));
                break;
            }
    }
    auto line = [&](int y, const std::string& words, int colour) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(colour);
        const int width = r.text_width(assets_.font, words);
        r.draw_text({}, assets_.font, style, old_text_x + (old_text_w - width) / 2, y, words);
    };
    if (rush_frame_ >= 0)
        return; // (the view is empty but for the stars)
    std::string title = capture_ ? capture_title_ : title_;
    if (!capture_ && !plain_ && items_.size() > page_)
        title += " " + std::to_string(selected_ / page_ + 1) + "/" +
                 std::to_string((items_.size() + page_ - 1) / page_);
    if (!title.empty()) {
        line(old_title_y - raised_, title, old_green);
        const int half = static_cast<int>((title.size() * 5) >> 1) + 2;
        r.line({}, {old_green, render::color_op::replace}, 0xA3 - half, old_rule_y - raised_,
               0xA3 + half, old_rule_y - raised_);
    }
    if (capture_) {
        line(old_first_y + old_line_step, "Press a key or button", old_white);
        line(old_first_y + 3 * old_line_step, "Escape cancels", old_green);
        return;
    }
    const auto first = plain_ ? 0 : first_shown();
    const auto end = plain_ ? items_.size() : std::min(items_.size(), first + page_);
    for (std::size_t i = first; i < end; ++i)
        line(old_first_y - raised_ + static_cast<int>(i - first) * old_line_step, items_[i].label,
             !plain_ && i == selected_ ? old_white
             : items_[i].dim           ? faint
                                       : old_green);
    if (!note_.empty())
        line(old_first_y - raised_ + static_cast<int>(page_) * old_line_step, note_, old_green);
}

} // namespace starspeed::games::screens
