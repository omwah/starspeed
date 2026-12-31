#include "games/common/screens/cockpit_menu.h"

#include "core/words.h"
#include "games/common/flight/motion.h"
#include "games/common/screens/bay_doors.h"
#include "games/common/screens/window_backdrop.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/quit_prompt.h"

#include <algorithm>
#include <cstdlib>

namespace starspeed::games::screens {

namespace {
// The rush: frames of four updates, the stars as at this speed for a while, then ten slower each
// frame.
constexpr int rush_updates = 4, rush_speed = 150, rush_full_frames = 38, rush_slowing = 10;
} // namespace

cockpit_menu_screen::cockpit_menu_screen(std::string name, assets a, std::string title,
                                         std::vector<item> items, chosen on_choose,
                                         core::shared_rng chance)
    : name_(std::move(name)), assets_(std::move(a)), title_(std::move(title)),
      items_(std::move(items)), on_choose_(std::move(on_choose)), rng_(std::move(chance)) {
    panel_ = window_panel(assets_.layout, assets_.cockpit, assets_.palette, assets_.instruments);
    std::bitset<256> stars;
    if (const auto& t = assets_.star_tables; t.vga_ramp)
        for (int bright = 0; bright < 36; ++bright)
            stars.set(static_cast<std::size_t>(0x24 + bright));
    else
        for (const auto colour : t.colours)
            stars.set(static_cast<std::size_t>(colour & 0xFF));
    stars |= assets_.drawn_over;
    placed_ = place_window_colours(assets_.layout, assets_.palette, panel_.get(),
                                   assets_.instruments, assets_.backdrop, stars);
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
    const auto& m = assets_.layout.menu;
    if (form_) {
        // (On the first line, which has the focus.)
        return first_line_place();
    }
    const auto lines = static_cast<int>(std::min(items_.size(), page_));
    return std::pair{m.text_x + m.text_w / 2, m.first_y - raised_ + lines * m.line_step / 2};
}

ui::scroll_bar cockpit_menu_screen::bar() const {
    const auto& m = assets_.layout.menu;
    const auto& window = assets_.layout.window;
    const auto lines = static_cast<int>(page_);
    return {ui::scroll_bar_beside(m.text_x + m.text_w, window.x + window.w, m.first_y - raised_,
                                  lines * m.line_step, m.line_step),
            static_cast<int>(first_), lines, plain_ ? 0 : static_cast<int>(items_.size())};
}

int cockpit_menu_screen::line_width(const window_pages_layout& layout, std::size_t count) {
    const auto& m = layout.menu;
    if (count <= static_cast<std::size_t>(m.lines_a_page))
        return m.text_w;
    const auto at = ui::scroll_bar_beside(m.text_x + m.text_w, layout.window.x + layout.window.w, 0,
                                          m.line_step, m.line_step);
    // (The lines are centred: what the bar takes at the right is left at the left too.)
    return std::max(1, m.text_w - 2 * std::max(0, m.text_x + m.text_w + 2 - at.x));
}

void cockpit_menu_screen::follow_choice() {
    if (selected_ < first_ || selected_ >= first_ + page_ || first_ >= items_.size())
        first_ = selected_ / page_ * page_;
}

std::size_t cockpit_menu_screen::page_shown() const {
    // (With the last line shown it is the last page, wherever the wheel has left the first.)
    const bool at_end = first_ + page_ >= items_.size();
    return at_end ? (items_.size() + page_ - 1) / page_ : first_ / page_ + 1;
}

void cockpit_menu_screen::scroll(int by) {
    const auto count = items_.size();
    if (count <= page_)
        return;
    const auto step = static_cast<std::size_t>(std::abs(by));
    if (by < 0)
        first_ -= std::min(first_, step);
    else // (the keys' last page may start lower than the last whole one: it stays)
        first_ = std::max(first_, std::min(count - page_, first_ + step));
    selected_ = std::clamp(selected_, first_, std::min(count, first_ + page_) - 1);
}

screen_action cockpit_menu_screen::leave_for(screen_action action) {
    after_ = std::move(action);
    departing_ = true;
    return screen_action::none();
}

screen_action cockpit_menu_screen::update(screen_context& ctx) {
    if (panel_)
        panel_->tick();
    const auto& in = ctx.input;
    if (sink_ && *sink_) {
        auto next = std::move(*std::exchange(sink_, nullptr));
        leave_for(arrival_ ? arrival_(std::move(next)) : screen_action::push(std::move(next)));
    }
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
        const int w = assets_.layout.window.w - 1, h = assets_.layout.window.h - 1;
        stars_->run_out(rng_, assets_.star_tables, speed, flight::measure_frame(rush_updates).rate,
                        w, h, w, h);
        ++rush_frame_;
        return screen_action::none();
    }
    if (live_ && !plain_)
        items_ = live_();
    if (capture_) {
        if (std::exchange(capture_fresh_, false)) {
            if (form_)
                lay_out(ctx.renderer);
            return screen_action::none();
        }
        // (A notch of the wheel is no key to bind: it is passed over.)
        const auto& codes = in.codes_pressed();
        const auto code = std::ranges::find_if(
            codes, [](const input::input_code& c) { return !ui::is_wheel(c); });
        if (code == codes.end())
            return screen_action::none();
        const auto taken = std::exchange(capture_, nullptr);
        if (!in.code_pressed("key:escape")) {
            ctx.play(cues::confirm);
            taken(*code);
        }
        if (form_) {
            if (live_)
                items_ = live_();
            lay_out(ctx.renderer);
        }
        return screen_action::none();
    }
    if (form_)
        return update_controls(ctx);
    if (in.pressed("ui.back") && has_back_) {
        if (back_.what == screen_action::kind::quit) // (ending the game is asked about first)
            return ui::ask_to_quit(captures_mouse(), assets_.layout.prompt);
        return std::move(back_);
    }
    const auto count = items_.size();
    if (count == 0 || plain_)
        return screen_action::none();
    // (A click is told by the page as it was last drawn, whatever moves the lines this tick. The
    // bar stands over the lines' band: the pointer on it is on no line.)
    const bool pressed = in.code_pressed("mouse:left");
    const auto drawn = first_;
    const auto beside = bar();
    const bool on_bar = beside.on(in.pointer_x(), in.pointer_y());
    if (in.pressed("ui.up") && selected_ > 0)
        --selected_;
    if (in.pressed("ui.down") && selected_ + 1 < count)
        ++selected_;
    if (count > page_) {
        const auto keyed = static_cast<int>(in.code_pressed("key:pagedown")) -
                           static_cast<int>(in.code_pressed("key:pageup"));
        if (keyed != 0)
            selected_ = keyed < 0 ? selected_ - std::min(selected_, page_)
                                  : std::min(count - 1, selected_ + page_);
    }
    follow_choice();
    constexpr int lines_a_notch = 3;
    scroll(ui::list_notches(in) * lines_a_notch);
    if (on_bar && pressed) {
        const int press = beside.press(in.pointer_x(), in.pointer_y());
        scroll(std::abs(press) == 2 ? press / 2 * static_cast<int>(page_) : press * lines_a_notch);
        return screen_action::none();
    }
    const auto first = pressed ? drawn : first_;
    const int under =
        on_bar ? 0
               : line_at(in.pointer_x(), in.pointer_y() + raised_,
                         static_cast<int>(std::min(count - std::min(count, first), page_)));
    const bool clicked = pressed && in.pressed("ui.select");
    if (under > 0 && (clicked || in.pointer_dx() != 0 || in.pointer_dy() != 0))
        selected_ = first + static_cast<std::size_t>(under - 1), first_ = first;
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
    auto& r = ctx.renderer;
    const auto& l = assets_.layout;
    const auto& m = l.menu;
    if (form_)
        dress();
    r.set_palette(0, assets_.palette.colors);
    if (panel_)
        panel_->apply_colours(r);
    // (A display in full colour draws the words in the colour itself, as far up as it has come.)
    int green = m.green;
    if (green_level_ >= 0 && ui::is_own_colour(m.green)) {
        const int level = std::min(green_level_, 63);
        const auto full = ui::rgb_of_own(m.green);
        const auto up = [level](std::uint8_t c) {
            return static_cast<std::uint8_t>(c * level / 63);
        };
        green = ui::own_colour({up(full.r), up(full.g), up(full.b)});
    }
    // (A colour of the layout's own that shares its entry with the picture stays as it is.)
    if (green_level_ >= 0 && !ui::is_own_colour(m.green) &&
        (!placed_.menu_own || placed_.menu_alone)) {
        const auto level = static_cast<std::uint8_t>(green_level_ > 63 ? 63 : green_level_);
        auto colour = content::palette::from_vga6(0, level, 0);
        if (placed_.menu_own) {
            // (A colour of the layout's own comes up from black to itself.)
            const auto up = [level](std::uint8_t full) {
                return static_cast<std::uint8_t>(full * level / 63);
            };
            colour = assets_.palette.colors[static_cast<std::size_t>(m.green)];
            colour = {up(colour.r), up(colour.g), up(colour.b)};
        }
        r.set_palette(m.green, std::span<const content::rgb>(&colour, 1));
    }
    clear_window(r, l, assets_.backdrop.get());
    content::image picture =
        window_backdrop(l, panel_.get(), assets_.instruments, assets_.backdrop);
    // The stars still in the dark view.
    const int w = l.window.w, h = l.window.h;
    for (int i = 0; i < stars_->size(); ++i) {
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
    draw_window_backdrop(r, picture, panel_.get());
    if (doors_full_ && panel_ && r.draws_full_colour()) {
        // (Over the same doors in palette entries, cut to the view.)
        const auto layout = original_cockpit_layout();
        render::view cut;
        cut.origin_x = layout.window.x, cut.origin_y = layout.window.y;
        cut.max_x = layout.window.w - 1, cut.max_y = layout.window.h - 1;
        for (const auto& door : bay_door_panels(door_tick_)) {
            const int columns = door.columns > 0 ? std::min(door.columns, doors_full_->width)
                                                 : doors_full_->width - door.first;
            if (columns <= 0)
                continue;
            picture_look look;
            look.how = picture_look::fit::stretch;
            look.part = {door.first, 0, columns, doors_full_->height};
            doors_kept_.draw(r, *doors_full_,
                             {layout.doors_x + door.first + door.shift - layout.window.x,
                              layout.doors_y - layout.window.y, columns, doors_full_->height},
                             look, cut);
        }
    }
    draw_full_colour_view(r, l.space, assets_.view.get());
    // A faint green for lines not to be had: in a colour the picture does not use.
    int faint = green;
    const auto faint_shade = content::palette::from_vga6(static_cast<std::uint8_t>(m.faint.r),
                                                         static_cast<std::uint8_t>(m.faint.g),
                                                         static_cast<std::uint8_t>(m.faint.b));
    if (l.in_full_colour) {
        faint = ui::own_colour(faint_shade);
    } else {
        bool used[256] = {};
        for (const auto pixel : picture.pixels)
            used[pixel] = true;
        // (Down to the words' colour, unless it stands where there was room for it.)
        const int least = placed_.menu_own ? 0 : m.green;
        for (int i = std::min(m.faint_from, 255); i > least; --i)
            if (!used[i] && !placed_.entries.test(static_cast<std::size_t>(i)) && i != m.white) {
                faint = i;
                r.set_palette(faint, std::span<const content::rgb>(&faint_shade, 1));
                break;
            }
    }
    auto line = [&](int y, const std::string& words, int colour) {
        render::text_style style;
        style.fg = render::ink(colour);
        const int width = r.text_width(assets_.font, words);
        r.draw_text({}, assets_.font, style, m.text_x + (m.text_w - width) / 2, y, words);
    };
    if (rush_frame_ >= 0)
        return; // (the view is empty but for the stars)
    if (form_) {
        auto& shown = capture_ ? waiting_ : set_;
        if (!shown.laid_out())
            lay_out(r);
        shown.draw(r, assets_.font, skin_);
        return;
    }
    std::string title = capture_ ? capture_title_ : title_;
    if (!capture_ && !plain_ && items_.size() > page_)
        title += " " + std::to_string(page_shown()) + "/" +
                 std::to_string((items_.size() + page_ - 1) / page_);
    if (!title.empty()) {
        line(m.title_y - raised_, title, green);
        const int half =
            static_cast<int>((title.size() * static_cast<std::size_t>(m.rule_letter)) >> 1) +
            m.rule_extra;
        r.line({}, {render::ink(green), render::color_op::replace}, m.rule_centre - half,
               m.rule_y - raised_, m.rule_centre + half, m.rule_y - raised_);
    }
    if (capture_) {
        line(m.first_y + m.capture_line * m.line_step, core::tr("cockpit_menu.press_key_button"),
             m.white);
        line(m.first_y + m.capture_escape_line * m.line_step,
             core::tr("cockpit_menu.escape_cancels"), green);
        return;
    }
    const auto first = plain_ ? 0 : first_;
    const auto end = plain_ ? items_.size() : std::min(items_.size(), first + page_);
    for (std::size_t i = first; i < end; ++i)
        line(m.first_y - raised_ + static_cast<int>(i - first) * m.line_step, items_[i].label,
             !plain_ && i == selected_ ? m.white
             : items_[i].dim           ? faint
                                       : green);
    bar().draw(r, bar_colours(l, ctx.colors, m.white, faint, green));
    if (!note_.empty())
        line(m.first_y - raised_ + static_cast<int>(page_) * m.line_step, note_, green);
}

} // namespace starspeed::games::screens
