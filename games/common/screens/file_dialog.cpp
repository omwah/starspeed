#include "games/common/screens/file_dialog.h"

#include "games/common/screens/window_backdrop.h"

#include <algorithm>
#include <cctype>
#include <string_view>

namespace starspeed::games::screens {

file_dialog_screen::file_dialog_screen(assets a, std::string title, std::string prompt,
                                       std::vector<std::string> files, accept on_accept,
                                       std::shared_ptr<std::unique_ptr<screen>> sink)
    : assets_(std::move(a)), title_(std::move(title)), prompt_(std::move(prompt)),
      files_(std::move(files)), on_accept_(std::move(on_accept)), sink_(std::move(sink)) {
    const auto most = static_cast<std::size_t>(
        std::max(0, assets_.layout.dialog.rows * assets_.layout.dialog.columns));
    if (files_.size() > most)
        files_.resize(most);
    panel_ = window_panel(assets_.layout, assets_.cockpit, assets_.palette, assets_.instruments);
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
        }
        return screen_action::none();
    }
    if (in.pressed("ui.back"))
        return screen_action::pop();
    // The arrows move among the files: down the column, then across the columns.
    const auto count = files_.size();
    const auto rows = static_cast<std::size_t>(d.rows),
               columns = static_cast<std::size_t>(d.columns);
    const auto column = selected_ / rows, row = selected_ % rows;
    auto move_to = [&](std::size_t c, std::size_t r) {
        if (c < columns && r < rows && c * rows + r < count)
            selected_ = c * rows + r;
    };
    if (in.pressed("ui.up") && row > 0)
        move_to(column, row - 1);
    if (in.pressed("ui.down"))
        move_to(column, row + 1);
    if (in.pressed("ui.left") && column > 0)
        move_to(column - 1, row);
    if (in.pressed("ui.right"))
        move_to(column + 1, row);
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
        if (in.code_pressed("key:-"))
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
        for (const char c : std::string_view("-.,;'=/\\[]`"))
            if (in.code_pressed(std::string("key:") + c) && typed_.size() < longest)
                typed_ += c;
    }
    if (in.code_pressed("key:backspace") && !typed_.empty())
        typed_.pop_back();
    // The pointer: the file it is over, if any.
    const int across = in.pointer_x() - l.window.x - d.list.x,
              down = in.pointer_y() - l.window.y - d.list.y;
    std::size_t under = count;
    if (across >= 0 && down >= 0 && across / d.column_step < d.columns &&
        down / d.row_step < d.rows)
        under = std::min(count, static_cast<std::size_t>(across / d.column_step) * rows +
                                    static_cast<std::size_t>(down / d.row_step));
    const bool clicked = in.code_pressed("mouse:left") && under < count;
    if (under < count && (clicked || in.pointer_dx() != 0 || in.pointer_dy() != 0))
        selected_ = under;
    if (clicked)
        typed_.clear(); // (the file clicked, whatever had been typed)
    if (clicked || in.code_pressed("key:return") || in.code_pressed("key:keypad enter")) {
        std::string name = typed_;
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
    r.draw_sprite({}, 0, 0,
                  window_backdrop(l, panel_.get(), assets_.instruments, assets_.backdrop));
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
    const auto rows = static_cast<std::size_t>(d.rows);
    for (std::size_t i = 0; i < files_.size(); ++i) {
        const int x = d.list.x + static_cast<int>(i / rows) * d.column_step;
        const int y = d.list.y + static_cast<int>(i % rows) * d.row_step;
        text(x, y, files_[i], i == selected_ && typed_.empty() ? d.white : d.green);
    }
    if (!error_.empty())
        text(d.error.x, d.error.y, error_, d.red);
}

} // namespace starspeed::games::screens
