#include "games/common/ui/quit_prompt.h"
#include "games/common/screens/cockpit_menu.h"

#include "games/common/screens/bay_doors.h"

namespace starspeed::games::screens {

namespace {
constexpr int text_x = 0x20, text_w = 0x108;  // (what lines are centred in)
constexpr int title_y = 0x18, rule_y = 0x23, first_y = 0x28, line_step = 10;
constexpr int green = 0x13, white = 0x0F;
// The rush: frames of four updates, the stars as at this speed for a while, then ten slower each frame.
constexpr int rush_updates = 4, rush_speed = 150, rush_full_frames = 38, rush_slowing = 10;
} // namespace

cockpit_menu_screen::cockpit_menu_screen(std::string name, assets a, std::string title, std::vector<item> items,
                                         chosen on_choose, core::shared_rng chance)
    : name_(std::move(name)), assets_(std::move(a)), title_(std::move(title)), items_(std::move(items)),
      on_choose_(std::move(on_choose)), rng_(std::move(chance)) {
    panel_ = std::make_unique<cockpit_panel>(assets_.cockpit, assets_.palette);
    if (assets_.instruments.ship)
        panel_->refresh_lights(*assets_.instruments.ship);
    stars_->scatter(rng_, assets_.star_tables, cockpit_panel::window_w, cockpit_panel::window_h);
}

void cockpit_menu_screen::add_line(item line, std::function<screen_action()> on_choose) {
    items_.push_back(std::move(line));
    if (items_.size() == lines_a_page + 1)
        set_seven_lines();
    added_.push_back(std::move(on_choose));
}

int cockpit_menu_screen::line_at(int x, int y, int count) {
    if (x < text_x || x >= text_x + text_w || y < first_y)
        return 0;
    const int line = (y - first_y) / line_step + 1;
    return line <= count ? line : 0;
}

std::optional<std::pair<int, int>> cockpit_menu_screen::take_pointer_place() {
    if (!pause_ || std::exchange(pointer_placed_, true))
        return std::nullopt;
    const auto lines = static_cast<int>(std::min(items_.size(), page_));
    return std::pair{text_x + text_w / 2, first_y - raised_ + lines * line_step / 2};
}

screen_action cockpit_menu_screen::leave_for(screen_action action) {
    after_ = std::move(action);
    departing_ = true;
    return screen_action::none();
}

screen_action cockpit_menu_screen::update(screen_context& ctx) {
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
        constexpr int w = cockpit_panel::window_w - 1, h = cockpit_panel::window_h - 1;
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
            ctx.play(assets_.choose_effect);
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
        ctx.play(assets_.choose_effect);
        adjust_(selected_, in.pressed("ui.left") ? -1 : 1);
    }
    if (in.pressed("ui.select") && items_[selected_].enabled) {
        ctx.play(assets_.choose_effect);
        if (const auto own = count - added_.size(); selected_ >= own)
            return added_[selected_ - own]();
        if (on_choose_)
            return on_choose_(selected_);
    }
    return screen_action::none();
}

void cockpit_menu_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    r.set_palette(0, assets_.palette.colors);
    panel_->apply_colours(r);
    if (green_level_ >= 0) {
        const auto level = static_cast<std::uint8_t>(green_level_ > 63 ? 63 : green_level_);
        const content::rgb colour = content::palette::from_vga6(0, level, 0);
        r.set_palette(green, std::span<const content::rgb>(&colour, 1));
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
    // A faint green for lines not to be had: in a colour the picture does not use.
    int faint = green;
    {
        bool used[192] = {};
        for (const auto pixel : picture.pixels)
            if (pixel < 192)
                used[pixel] = true;
        for (int i = 191; i > green; --i)
            if (!used[i] && i != white) {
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
        r.draw_text({}, assets_.font, style, text_x + (text_w - width) / 2, y, words);
    };
    if (rush_frame_ >= 0)
        return; // (the view is empty but for the stars)
    std::string title = capture_ ? capture_title_ : title_;
    if (!capture_ && !plain_ && items_.size() > page_)
        title += " " + std::to_string(selected_ / page_ + 1) + "/" +
                 std::to_string((items_.size() + page_ - 1) / page_);
    if (!title.empty()) {
        line(title_y - raised_, title, green);
        const int half = static_cast<int>((title.size() * 5) >> 1) + 2;
        r.line({}, {green, render::color_op::replace}, 0xA3 - half, rule_y - raised_, 0xA3 + half, rule_y - raised_);
    }
    if (capture_) {
        line(first_y + line_step, "Press a key or button", white);
        line(first_y + 3 * line_step, "Escape cancels", green);
        return;
    }
    const auto first = plain_ ? 0 : first_shown();
    const auto end = plain_ ? items_.size() : std::min(items_.size(), first + page_);
    for (std::size_t i = first; i < end; ++i)
        line(first_y - raised_ + static_cast<int>(i - first) * line_step, items_[i].label,
             !plain_ && i == selected_ ? white
             : items_[i].dim          ? faint
                                      : green);
    if (!note_.empty())
        line(first_y - raised_ + static_cast<int>(page_) * line_step, note_, green);
}

} // namespace starspeed::games::screens
