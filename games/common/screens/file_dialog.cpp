#include "games/common/screens/file_dialog.h"

#include "games/common/screens/window_backdrop.h"

#include <algorithm>
#include <cctype>
#include <string_view>

namespace starspeed::games::screens {

namespace {
constexpr int old_origin_x = cockpit_panel::window_x, old_origin_y = cockpit_panel::window_y;
constexpr int old_window_w = cockpit_panel::window_w, old_window_h = cockpit_panel::window_h;
constexpr int old_green = 2, old_white = 0x0F, old_red = 4;
constexpr int old_rows = 10, old_columns = 4, old_column_step = 0x40, old_row_step = 8;
constexpr int old_list_x = 10, old_list_y = 0x18, old_prompt_y = 8, old_typed_x = 0x4A;
constexpr std::size_t old_longest_name = 0x2C;
} // namespace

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
    if (old_path)
        return old_update(ctx);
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
    if (old_path)
        return old_draw(ctx);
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

screen_action file_dialog_screen::old_update(screen_context& ctx) {
    panel_->tick();
    const auto& in = ctx.input;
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
    // The arrows move among the files: down the column, then across the old_columns.
    const auto count = files_.size();
    const auto column = selected_ / old_rows, row = selected_ % old_rows;
    auto move_to = [&](std::size_t c, std::size_t r) {
        if (c < static_cast<std::size_t>(old_columns) && r < static_cast<std::size_t>(old_rows) &&
            c * old_rows + r < count)
            selected_ = c * old_rows + r;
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
    for (char c = 'a'; c <= 'z'; ++c)
        if (in.code_pressed(std::string("key:") + c) && typed_.size() < old_longest_name)
            typed_ += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    for (char c = '0'; c <= '9'; ++c)
        if (in.code_pressed(std::string("key:") + c) && typed_.size() < old_longest_name)
            typed_ += c;
    // Punctuation is taken as well, so that a name's ending can be typed; a space is not.
    for (const char c : std::string_view("-.,;'=/\\[]`"))
        if (in.code_pressed(std::string("key:") + c) && typed_.size() < old_longest_name)
            typed_ += c;
    if (in.code_pressed("key:backspace") && !typed_.empty())
        typed_.pop_back();
    // The pointer: the file it is over, if any.
    const int across = in.pointer_x() - old_origin_x - old_list_x,
              down = in.pointer_y() - old_origin_y - old_list_y;
    std::size_t under = count;
    if (across >= 0 && down >= 0 && across / old_column_step < old_columns &&
        down / old_row_step < old_rows)
        under = std::min(count, static_cast<std::size_t>(across / old_column_step * old_rows +
                                                         down / old_row_step));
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

void file_dialog_screen::old_draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    r.set_palette(0, assets_.palette.colors);
    panel_->apply_colours(r);
    r.clear(0, 0);
    content::image picture;
    picture.width = cockpit_panel::width, picture.height = cockpit_panel::height;
    picture.pixels = panel_->compose(assets_.instruments);
    r.draw_sprite({}, 0, 0, picture);
    r.fill_rect({}, {0, render::color_op::replace},
                {old_origin_x, old_origin_y, old_window_w, old_window_h});
    auto text = [&](int x, int y, const std::string& words, int colour) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(colour);
        r.draw_text({}, assets_.font, style, old_origin_x + x, old_origin_y + y, words);
    };
    // (The title is centred in a width of 256.)
    text((0x100 - r.text_width(assets_.font, title_)) / 2, 2, title_, old_green);
    text(10, old_prompt_y, prompt_, old_green);
    if (!typed_.empty())
        text(old_typed_x, old_prompt_y, typed_, old_white);
    for (std::size_t i = 0; i < files_.size(); ++i) {
        const int x = old_list_x + static_cast<int>(i / old_rows) * old_column_step;
        const int y = old_list_y + static_cast<int>(i % old_rows) * old_row_step;
        text(x, y, files_[i], i == selected_ && typed_.empty() ? old_white : old_green);
    }
    if (!error_.empty())
        text(0x14, 0x10, error_, old_red);
}

} // namespace starspeed::games::screens
