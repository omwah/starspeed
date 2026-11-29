#include "games/common/screens/file_dialog.h"

#include <cctype>
#include <string_view>

namespace starspeed::games::screens {

namespace {
constexpr int origin_x = cockpit_panel::window_x, origin_y = cockpit_panel::window_y;
constexpr int window_w = cockpit_panel::window_w, window_h = cockpit_panel::window_h;
constexpr int green = 2, white = 0x0F, red = 4;
constexpr int rows = 10, columns = 4, column_step = 0x40, row_step = 8;
constexpr int list_x = 10, list_y = 0x18, prompt_y = 8, typed_x = 0x4A;
constexpr std::size_t longest_name = 0x2C;
} // namespace

file_dialog_screen::file_dialog_screen(assets a, std::string title, std::string prompt,
                                       std::vector<std::string> files, accept on_accept,
                                       std::shared_ptr<std::unique_ptr<screen>> sink)
    : assets_(std::move(a)), title_(std::move(title)), prompt_(std::move(prompt)),
      files_(std::move(files)), on_accept_(std::move(on_accept)), sink_(std::move(sink)) {
    if (files_.size() > static_cast<std::size_t>(rows * columns))
        files_.resize(static_cast<std::size_t>(rows * columns));
    panel_ = std::make_unique<cockpit_panel>(assets_.cockpit, assets_.palette);
    if (assets_.instruments.ship)
        panel_->refresh_lights(*assets_.instruments.ship);
}

screen_action file_dialog_screen::update(screen_context& ctx) {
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
    // The arrows move among the files: down the column, then across the columns.
    const auto count = files_.size();
    const auto column = selected_ / rows, row = selected_ % rows;
    auto move_to = [&](std::size_t c, std::size_t r) {
        if (c < static_cast<std::size_t>(columns) && r < static_cast<std::size_t>(rows) &&
            c * rows + r < count)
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
    for (char c = 'a'; c <= 'z'; ++c)
        if (in.code_pressed(std::string("key:") + c) && typed_.size() < longest_name)
            typed_ += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    for (char c = '0'; c <= '9'; ++c)
        if (in.code_pressed(std::string("key:") + c) && typed_.size() < longest_name)
            typed_ += c;
    // Punctuation is taken as well, so that a name's ending can be typed; a space is not.
    for (const char c : std::string_view("-.,;'=/\\[]`"))
        if (in.code_pressed(std::string("key:") + c) && typed_.size() < longest_name)
            typed_ += c;
    if (in.code_pressed("key:backspace") && !typed_.empty())
        typed_.pop_back();
    // The pointer: the file it is over, if any.
    const int across = in.pointer_x() - origin_x - list_x, down = in.pointer_y() - origin_y - list_y;
    std::size_t under = count;
    if (across >= 0 && down >= 0 && across / column_step < columns && down / row_step < rows)
        under = std::min(count, static_cast<std::size_t>(across / column_step * rows + down / row_step));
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
    r.set_palette(0, assets_.palette.colors);
    panel_->apply_colours(r);
    r.clear(0, 0);
    content::image picture;
    picture.width = cockpit_panel::width, picture.height = cockpit_panel::height;
    picture.pixels = panel_->compose(assets_.instruments);
    r.draw_sprite({}, 0, 0, picture);
    r.fill_rect({}, {0, render::color_op::replace}, {origin_x, origin_y, window_w, window_h});
    auto text = [&](int x, int y, const std::string& words, int colour) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(colour);
        r.draw_text({}, assets_.font, style, origin_x + x, origin_y + y, words);
    };
    // (The title is centred in a width of 256.)
    text((0x100 - r.text_width(assets_.font, title_)) / 2, 2, title_, green);
    text(10, prompt_y, prompt_, green);
    if (!typed_.empty())
        text(typed_x, prompt_y, typed_, white);
    for (std::size_t i = 0; i < files_.size(); ++i) {
        const int x = list_x + static_cast<int>(i / rows) * column_step;
        const int y = list_y + static_cast<int>(i % rows) * row_step;
        text(x, y, files_[i], i == selected_ && typed_.empty() ? white : green);
    }
    if (!error_.empty())
        text(0x14, 0x10, error_, red);
}

} // namespace starspeed::games::screens
