#include "games/common/screens/file_dialog.h"

#include "games/common/present/graphics_report.h"
#include "games/common/screens/window_backdrop.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string_view>

namespace starspeed::games::screens {

file_dialog_screen::file_dialog_screen(assets a, std::string title, std::string prompt,
                                       std::vector<std::string> files, accept on_accept,
                                       std::shared_ptr<std::unique_ptr<screen>> sink)
    : assets_(std::move(a)), title_(std::move(title)), prompt_(std::move(prompt)),
      files_(std::move(files)), on_accept_(std::move(on_accept)), sink_(std::move(sink)) {
    if (assets_.note)
        for (const auto& file : files_)
            notes_.push_back(assets_.note(file));
    panel_ = window_panel(assets_.layout, assets_.cockpit, assets_.palette, assets_.instruments);
    place_window_colours(assets_.layout, assets_.palette, panel_.get(), assets_.instruments,
                         assets_.backdrop);
    // (Where a scroll bar would stand over names of the last column, the columns move left, as far
    // as the window leaves room.)
    const auto& d = assets_.layout.dialog;
    if (const auto beside = bar(); beside.needed()) {
        const int last_x = assets_.layout.window.x + d.list.x + (d.columns - 1) * d.column_step;
        const int room = beside.area.x - 1 - last_x;
        if (std::ranges::any_of(files_, [&](const std::string& name) {
                return present::ellipsize_to_width(name, assets_.font, room) != name;
            }))
            shift_ = std::clamp(d.column_step - room, 0, std::max(0, d.list.x - 2));
    }
}

void file_dialog_screen::set_new_name(const std::string& stem) {
    const auto plain = [](std::string_view name) {
        std::string out(name.substr(0, name.rfind('.')));
        for (char& c : out)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return out;
    };
    for (int n = 1;; ++n) {
        new_name_ = stem + std::to_string(n);
        if (std::ranges::none_of(
                files_, [&](const std::string& file) { return plain(file) == plain(new_name_); }))
            return;
    }
}

ui::scroll_bar file_dialog_screen::bar() const {
    const auto& window = assets_.layout.window;
    const auto& d = assets_.layout.dialog;
    return {ui::scroll_bar_beside(window.x + d.list.x + d.columns * d.column_step,
                                  window.x + window.w, window.y + d.list.y, d.rows * d.row_step,
                                  d.row_step),
            static_cast<int>(first_column_), static_cast<int>(columns()),
            static_cast<int>(files_columns())};
}

void file_dialog_screen::scroll(int by) {
    const auto count = files_columns();
    if (count <= columns())
        return;
    const auto last = static_cast<int>(count - columns());
    first_column_ =
        static_cast<std::size_t>(std::clamp(static_cast<int>(first_column_) + by, 0, last));
    const auto column =
        std::clamp(selected_ / rows(), first_column_, first_column_ + columns() - 1);
    selected_ = std::min(files_.size() - 1, column * rows() + selected_ % rows());
}

screen_action file_dialog_screen::update(screen_context& ctx) {
    if (panel_)
        panel_->tick();
    const auto& in = ctx.input;
    const auto& l = assets_.layout;
    const auto& d = l.dialog;
    if (!error_.empty()) {
        // The error stays until a key; then the dialog begins again.
        if (in.any_pressed()) {
            error_.clear();
            typed_.clear();
            selected_ = 0;
            first_column_ = 0;
        }
        return screen_action::none();
    }
    if (in.pressed("ui.back"))
        return screen_action::pop();
    // (A click is told by the files as they were last drawn, whatever moves them this tick.)
    const bool pressed = in.code_pressed("mouse:left");
    const auto drawn = first_column_;
    const auto beside = bar();
    const bool on_bar = beside.on(in.pointer_x(), in.pointer_y());
    // The arrows move among the files: down the column, then across the columns.
    const auto count = files_.size();
    const auto rows = this->rows(), shown_columns = columns();
    const bool scrolls = files_columns() > shown_columns;
    const auto column = selected_ / rows, row = selected_ % rows;
    auto move_to = [&](std::size_t c, std::size_t r) {
        if (r < rows && c * rows + r < count)
            selected_ = c * rows + r;
        else if (scrolls && c == column + 1 && c * rows < count)
            selected_ = count - 1; // (the last column is shorter: its last file)
    };
    const auto by_pad = [&](const char* action) {
        return in.pressed(action) &&
               std::ranges::any_of(in.codes_pressed(), [](const input::input_code& code) {
                   return code.starts_with("pad:");
               });
    };
    const bool naming = !new_name_.empty() && typed_ == new_name_;
    if (!new_name_.empty() && typed_.empty() && row == 0 && by_pad("ui.up"))
        typed_ = new_name_;
    else if (naming && by_pad("ui.down"))
        typed_.clear();
    else {
        if (in.pressed("ui.up") && row > 0)
            move_to(column, row - 1);
        if (in.pressed("ui.down"))
            move_to(column, row + 1);
    }
    if (in.pressed("ui.left") && column > 0)
        move_to(column - 1, row);
    if (in.pressed("ui.right"))
        move_to(column + 1, row);
    // (The columns shown follow the file chosen; then the wheel, the bar and the page keys.)
    if (const auto now = selected_ / rows; now < first_column_)
        first_column_ = now;
    else if (now >= first_column_ + shown_columns)
        first_column_ = now + 1 - shown_columns;
    const auto page = static_cast<int>(shown_columns);
    // The gamepad takes a file with the menus' choosing button. The keyboard does with Return
    // alone: the space bar, which chooses elsewhere, is typed here.
    const bool from_pad = by_pad("ui.select");
    const bool taking =
        from_pad || in.code_pressed("key:return") || in.code_pressed("key:keypad_enter");
    scroll((taking ? 0 : ui::list_notches(in)) +
           (static_cast<int>(in.code_pressed("key:pagedown")) -
            static_cast<int>(in.code_pressed("key:pageup"))) *
               page);
    if (on_bar && pressed) {
        const int press = beside.press(in.pointer_x(), in.pointer_y());
        scroll(std::abs(press) == 2 ? press / 2 * page : press);
    }
    // Typing makes a name.
    const auto longest = static_cast<std::size_t>(d.longest_name);
    if (d.case_names != 0) {
        // The case typed is kept: Shift gives capitals (and '_' for the hyphen). Letters, digits,
        // '-' and '_' only; a space is '_'.
        const bool shift = in.code_down("key:left_shift") || in.code_down("key:right_shift");
        auto add = [&](char c) {
            if (typed_.size() < longest)
                typed_ += c;
        };
        for (char c = 'a'; c <= 'z'; ++c)
            if (in.code_pressed(std::string("key:") + c))
                add(shift ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c);
        for (char c = '0'; c <= '9'; ++c)
            if (in.code_pressed(std::string("key:") + c))
                add(c);
        if (in.code_pressed("key:_")) // (the minus key's code: a code has no '-' of its own)
            add(shift ? '_' : '-');
        if (in.code_pressed("key:space"))
            add('_');
    } else {
        for (char c = 'a'; c <= 'z'; ++c)
            if (in.code_pressed(std::string("key:") + c) && typed_.size() < longest)
                typed_ += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        for (char c = '0'; c <= '9'; ++c)
            if (in.code_pressed(std::string("key:") + c) && typed_.size() < longest)
                typed_ += c;
        // Punctuation is taken as well, so that a name's ending can be typed; a space is not.
        // (The minus key's code is "key:_".)
        for (const char c : std::string_view("_.,;'=/\\[]`"))
            if (in.code_pressed(std::string("key:") + c) && typed_.size() < longest)
                typed_ += c == '_' ? '-' : c;
    }
    if (in.code_pressed("key:backspace") && !typed_.empty())
        typed_.pop_back();
    // The pointer: the file it is over, if any.
    const int across = in.pointer_x() - l.window.x - list_x(),
              down = in.pointer_y() - l.window.y - d.list.y;
    std::size_t under = count;
    if (!on_bar && across >= 0 && down >= 0 && across / d.column_step < d.columns &&
        down / d.row_step < d.rows)
        under = std::min(count, ((pressed ? drawn : first_column_) +
                                 static_cast<std::size_t>(across / d.column_step)) *
                                        rows +
                                    static_cast<std::size_t>(down / d.row_step));
    const bool clicked = pressed && under < count;
    if (under < count && (clicked || in.pointer_dx() != 0 || in.pointer_dy() != 0))
        selected_ = under;
    if (clicked) {
        first_column_ = drawn;
        typed_.clear(); // (the file clicked, whatever had been typed)
    }
    if (clicked || taking) {
        std::string name = typed_;
        if (name.empty() && count == 0 && from_pad)
            name = new_name_;
        if (name.empty() && selected_ < count)
            name = files_[selected_];
        auto result = on_accept_ ? on_accept_(name) : outcome{"", nullptr};
        if (!result.error.empty()) {
            error_ = std::move(result.error);
            return screen_action::none();
        }
        if (sink_) {
            *sink_ = std::move(result.next);
            return screen_action::pop();
        }
        if (result.next)
            return screen_action::replace(std::move(result.next));
        return screen_action::pop();
    }
    return screen_action::none();
}

void file_dialog_screen::draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& l = assets_.layout;
    const auto& d = l.dialog;
    r.set_palette(0, assets_.palette.colors);
    if (panel_)
        panel_->apply_colours(r);
    r.clear(0, 0);
    draw_window_backdrop(r, window_backdrop(l, panel_.get(), assets_.instruments, assets_.backdrop),
                         panel_.get());
    draw_full_colour_view(r, l.space, assets_.view.get());
    r.fill_rect({}, {static_cast<render::color_index>(d.fill), render::color_op::replace},
                l.window);
    auto text = [&](int x, int y, const std::string& words, int colour) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(colour);
        r.draw_text({}, assets_.font, style, l.window.x + x, l.window.y + y, words);
    };
    text((d.title_w - r.text_width(assets_.font, title_)) / 2, d.title_y, title_, d.green);
    text(d.prompt.x, d.prompt.y, prompt_, d.green);
    if (!typed_.empty())
        text(d.typed_x, d.prompt.y, typed_, d.white);
    const auto rows = this->rows();
    const auto beside = bar();
    const auto first = first_shown(), end = std::min(files_.size(), first + rows * columns());
    for (std::size_t i = first; i < end; ++i) {
        const int x = list_x() + static_cast<int>((i - first) / rows) * d.column_step;
        const int y = d.list.y + static_cast<int>(i % rows) * d.row_step;
        // (A name that would run under the bar is cut short of it.)
        auto name = beside.needed()
                        ? present::ellipsize_to_width(files_[i], assets_.font,
                                                      beside.area.x - 1 - l.window.x - x)
                        : files_[i];
        const int colour = i == selected_ && typed_.empty() ? d.white : d.green;
        // (A note stands at the right of the file's column, or of the window where no file is
        // listed to its right, and is what is cut short where it does not fit beside the name.)
        if (i < notes_.size() && !notes_[i].empty()) {
            const int gap = d.column_step / 14;
            int right = i + rows < end ? x + d.column_step - gap : l.window.w - d.list.x;
            if (beside.needed())
                right = std::min(right, beside.area.x - 1 - l.window.x);
            const int room = right - x - r.text_width(assets_.font, name) - gap;
            const int wide = r.text_width(assets_.font, notes_[i]);
            if (room >= std::min(wide, d.column_step / 4)) {
                const auto note = present::ellipsize_to_width(notes_[i], assets_.font, room);
                text(right - r.text_width(assets_.font, note), y, note, colour);
            }
        }
        text(x, y, name, colour);
    }
    // (The original's window leaves no fainter green than the words'.)
    beside.draw(r, {d.white, l.over_cockpit() ? d.green : static_cast<int>(ctx.colors.dim)});
    if (!error_.empty())
        text(d.error.x, d.error.y, error_, d.red);
}

} // namespace starspeed::games::screens
