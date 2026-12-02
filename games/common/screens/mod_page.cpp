#include "games/common/screens/mod_page.h"

#include "games/common/screens/window_backdrop.h"

#include <algorithm>
#include <utility>

namespace starspeed::games::screens {

namespace {
// (Temporary: the values the page had before its layout.)
constexpr int old_view_x = cockpit_panel::window_x + 8;
constexpr int old_view_w = mod_page_screen::columns * mod_page_screen::cell_width;
constexpr int old_title_y = 5, old_rule_y = 14, old_first_y = 18;
constexpr int old_green = 0x13, old_white = 0x0F;
constexpr int old_arrow_x = old_view_x + old_view_w + 3, old_arrow_above_y = old_first_y + 1,
              old_arrow_below_y =
                  old_first_y + (mod_page_screen::rows - 1) * mod_page_screen::row_height + 1;

/// `text` cut to fit `width` pixels, ending in the mark when something was cut.
std::string cut(render::renderer& r, const content::font& font, std::string text, int width) {
    if (r.text_width(font, text) <= width)
        return text;
    const std::string mark(mod_page_screen::cut_mark);
    while (!text.empty() && r.text_width(font, text + mark) > width)
        text.pop_back();
    return text + mark;
}

/// `text` as rows no wider than `width` pixels: broken at spaces, within a word only where it alone
/// is too wide.
std::vector<std::string> wrapped(render::renderer& r, const content::font& font,
                                 const std::string& text, int width) {
    std::vector<std::string> out(1);
    std::size_t at = 0;
    while (at < text.size()) {
        if (text[at] == '\n') {
            out.emplace_back();
            ++at;
            continue;
        }
        const bool space = text[at] == ' ';
        std::size_t end = at + 1;
        while (!space && end < text.size() && text[end] != ' ' && text[end] != '\n')
            ++end;
        std::string word = text.substr(at, end - at);
        at = end;
        if (r.text_width(font, out.back() + word) <= width) {
            out.back() += word;
            continue;
        }
        if (space) {
            out.emplace_back();
            continue;
        }
        if (!out.back().empty())
            out.emplace_back();
        for (const char c : word) {
            if (!out.back().empty() && r.text_width(font, out.back() + c) > width)
                out.emplace_back();
            out.back() += c;
        }
    }
    return out;
}
} // namespace

mod_page_screen::mod_page_screen(cockpit_menu_screen::assets a, page_source source)
    : assets_(std::move(a)), source_(std::move(source)) {
    panel_ = window_panel(assets_.layout, assets_.cockpit, assets_.palette, assets_.instruments);
}

void mod_page_screen::lay_out(render::renderer& r) {
    laid_.clear();
    heading_.reset();
    const auto& font = assets_.font;
    using kind = page_content::kind;
    if (content_.what == kind::text || content_.what == kind::list) {
        for (std::size_t i = 0; i < content_.lines.size(); ++i) {
            const auto& line = content_.lines[i];
            for (auto& part : wrapped(r, font, line.text, view_width() - (line.bold ? 1 : 0)))
                laid_.push_back({{{0, {std::move(part), line.bold, line.colour}}},
                                 content_.what == kind::list ? static_cast<int>(i) : -1});
        }
    } else if (content_.what == kind::table) {
        const auto row_of = [&](const auto& cell_of) {
            row made;
            int x = 0;
            for (std::size_t c = 0; c < content_.columns.size() && x < view_width(); ++c) {
                const int width = std::min(
                    content_.columns[c].width * assets_.layout.page.cell_width, view_width() - x);
                page_words words = cell_of(c);
                // (A cell's room ends a cell short of the next, so that the words stand apart.)
                words.text =
                    cut(r, font, std::move(words.text),
                        std::max(0, width - assets_.layout.page.cell_width - (words.bold ? 1 : 0)));
                made.pieces.push_back({x, std::move(words)});
                x += width;
            }
            return made;
        };
        heading_ = row_of([&](std::size_t c) {
            return page_words{content_.columns[c].title, true, page_colour::white};
        });
        for (const auto& cells : content_.rows)
            laid_.push_back(
                row_of([&](std::size_t c) { return c < cells.size() ? cells[c] : page_words{}; }));
    } else {
        for (const auto& cell : content_.cells) {
            if (cell.row < 0 || cell.column < 0 || cell.column >= assets_.layout.page.columns)
                continue;
            if (laid_.size() <= static_cast<std::size_t>(cell.row))
                laid_.resize(static_cast<std::size_t>(cell.row) + 1);
            const int x = cell.column * assets_.layout.page.cell_width;
            page_words words = cell.words;
            words.text =
                cut(r, font, std::move(words.text), view_width() - x - (words.bold ? 1 : 0));
            laid_[static_cast<std::size_t>(cell.row)].pieces.push_back({x, std::move(words)});
        }
    }
}

bool mod_page_screen::refresh(render::renderer& r) {
    auto now = source_.show ? source_.show() : std::nullopt;
    if (!now)
        return false;
    content_ = std::move(*now);
    lay_out(r);
    const auto lines = content_.lines.size();
    selected_ = lines ? std::min(selected_, lines - 1) : 0;
    first_ = std::min(first_, last_first());
    if (content_.what == page_content::kind::list)
        follow_selection();
    return true;
}

void mod_page_screen::follow_selection() {
    std::size_t from = laid_.size(), to = 0;
    for (std::size_t i = 0; i < laid_.size(); ++i)
        if (laid_[i].choice == static_cast<int>(selected_))
            from = std::min(from, i), to = i;
    if (from == laid_.size())
        return;
    if (to >= first_ + page_rows())
        first_ = to - page_rows() + 1;
    first_ = std::min(first_, from);
}

screen_action mod_page_screen::update(screen_context& ctx) {
    if (old_path)
        return old_update(ctx);
    if (panel_)
        panel_->tick();
    const auto& pl = assets_.layout.page;
    // (What a page opened from this one did may show here.)
    if (!shown_ || std::exchange(covered_, false)) {
        shown_ = true;
        return refresh(ctx.renderer) ? screen_action::none() : screen_action::pop();
    }
    const auto& in = ctx.input;
    if (in.pressed("ui.back"))
        return screen_action::pop();
    const int shown_rows = static_cast<int>(rows_shown());
    const auto bottom = laid_.size() > static_cast<std::size_t>(shown_rows)
                            ? laid_.size() - static_cast<std::size_t>(shown_rows)
                            : 0;
    // A click on an arrow head scrolls a row its way, and the wheel three rows a notch; on a list
    // the line chosen stays on the page.
    const int arrow = in.code_pressed("mouse:left") ? arrow_at(in.pointer_x(), in.pointer_y()) : 0;
    int scroll = arrow;
    if (in.code_pressed("mouse:wheel_up"))
        scroll -= wheel_rows;
    if (in.code_pressed("mouse:wheel_down"))
        scroll += wheel_rows;
    if (scroll < 0)
        first_ -= std::min(first_, static_cast<std::size_t>(-scroll));
    if (scroll > 0)
        first_ = std::min(bottom, first_ + static_cast<std::size_t>(scroll));
    if (scroll != 0 && content_.what == page_content::kind::list)
        keep_selection_shown();
    if (arrow != 0)
        return screen_action::none(); // (the click takes no line)
    const bool up = in.pressed("ui.up"), down = in.pressed("ui.down");
    const bool page_up = in.code_pressed("key:pageup"), page_down = in.code_pressed("key:pagedown");
    if (content_.what != page_content::kind::list) {
        const std::size_t step = page_up || page_down ? static_cast<std::size_t>(shown_rows) : 1;
        if (up || page_up)
            first_ -= std::min(first_, step);
        if (down || page_down)
            first_ = std::min(bottom, first_ + step);
        return screen_action::none();
    }
    const auto count = content_.lines.size();
    if (count == 0)
        return screen_action::none();
    const std::size_t step = page_up || page_down ? page_rows() : 1;
    if (up || page_up)
        selected_ -= std::min(selected_, step), follow_selection();
    if (down || page_down)
        selected_ = std::min(count - 1, selected_ + step), follow_selection();
    // The pointer chooses the line it is over, and a click on a line takes it.
    const int x = in.pointer_x() - pl.view_x, y = in.pointer_y() - pl.first_y;
    int under = -1;
    if (x >= 0 && x < view_width() && y >= 0 && y / pl.row_height < pl.rows)
        if (const auto at = first_ + static_cast<std::size_t>(y / pl.row_height); at < laid_.size())
            under = laid_[at].choice;
    const bool clicked = in.code_pressed("mouse:left") && in.pressed("ui.select");
    if (under >= 0 && (clicked || in.pointer_dx() != 0 || in.pointer_dy() != 0))
        selected_ = static_cast<std::size_t>(under);
    if (clicked && under < 0)
        return screen_action::none();
    if (!in.pressed("ui.select") || !source_.choose)
        return screen_action::none();
    ctx.play(cues::confirm);
    auto answer = source_.choose(selected_);
    switch (answer.then) {
    case page_answer::what::close:
        return screen_action::pop();
    case page_answer::what::open:
        covered_ = answer.next != nullptr;
        return screen_action::push(std::move(answer.next));
    case page_answer::what::stay:
        break;
    }
    return refresh(ctx.renderer) ? screen_action::none() : screen_action::pop();
}

void mod_page_screen::draw(screen_context& ctx) {
    if (old_path)
        return old_draw(ctx);
    auto& r = ctx.renderer;
    const auto& pl = assets_.layout.page;
    r.set_palette(0, assets_.palette.colors);
    if (panel_)
        panel_->apply_colours(r);
    r.clear(0, 0);
    const auto picture =
        window_backdrop(assets_.layout, panel_.get(), assets_.instruments, assets_.backdrop);
    r.draw_sprite({}, 0, 0, picture);
    // Colours the picture does not use, for the words.
    std::array<int, 6> pen{pl.green, pl.white, pl.green, pl.green, pl.green, pl.green};
    {
        bool used[256] = {};
        for (const auto pixel : picture.pixels)
            used[pixel] = true;
        std::size_t next = 0;
        for (int i = std::min(pl.shades_from, 255); i > pl.green && next < pl.shades.size(); --i)
            if (!used[i]) {
                const auto& shade = pl.shades[next];
                const content::rgb colour = content::palette::from_vga6(
                    static_cast<std::uint8_t>(shade.r), static_cast<std::uint8_t>(shade.g),
                    static_cast<std::uint8_t>(shade.b));
                r.set_palette(i, std::span<const content::rgb>(&colour, 1));
                pen[next++ + 2] = i;
            }
    }
    const auto write = [&](int x, int y, const std::string& text, int colour, bool bold) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(colour);
        r.draw_text({}, assets_.font, style, x, y, text);
        if (bold)
            r.draw_text({}, assets_.font, style, x + 1, y, text);
    };
    const int title_width = r.text_width(assets_.font, content_.title);
    const int middle = pl.view_x + view_width() / 2;
    write(middle - title_width / 2, pl.title_y, content_.title, pl.green, false);
    r.line({}, {static_cast<render::color_index>(pl.green), render::color_op::replace},
           middle - title_width / 2 - pl.rule_extra, pl.rule_y,
           middle + title_width / 2 + pl.rule_extra, pl.rule_y);
    int y = pl.first_y;
    const auto draw_row = [&](const row& line, bool chosen) {
        for (const auto& piece : line.pieces) {
            const int colour =
                chosen ? pl.white : pen[static_cast<std::size_t>(piece.words.colour)];
            write(pl.view_x + piece.x, y, piece.words.text, colour, piece.words.bold);
        }
        y += pl.row_height;
    };
    if (heading_)
        draw_row(*heading_, false);
    const auto shown_rows = rows_shown();
    for (std::size_t i = first_; i < laid_.size() && i < first_ + shown_rows; ++i)
        draw_row(laid_[i], laid_[i].choice >= 0 && laid_[i].choice == static_cast<int>(selected_));
    // Arrow heads beside the rows say that there is more above or below (a click on one scrolls).
    const int arrow_x = pl.view_x + view_width() + pl.arrow_gap;
    const auto arrow = [&](int top, int step) {
        for (int k = 0; k < 3; ++k) {
            const int line = top + (step > 0 ? k : 2 - k);
            r.line({}, {static_cast<render::color_index>(pl.white), render::color_op::replace},
                   arrow_x - (2 - k), line, arrow_x + (2 - k), line);
        }
    };
    if (first_ > 0)
        arrow(pl.first_y + 1, -1);
    if (first_ + shown_rows < laid_.size())
        arrow(pl.first_y + (pl.rows - 1) * pl.row_height + 1, 1);
}

int mod_page_screen::arrow_at(int x, int y) const {
    if (old_path)
        return old_arrow_at(x, y);
    const auto& pl = assets_.layout.page;
    const int arrow_x = pl.view_x + view_width() + pl.arrow_gap;
    const int above = pl.first_y + 1, below = pl.first_y + (pl.rows - 1) * pl.row_height + 1;
    // (A head is five pixels wide and three high; it can be hit a little beside it.)
    const auto near = [&](int top) {
        return x >= arrow_x - pl.arrow_reach && x <= arrow_x + pl.arrow_reach && y >= top - 3 &&
               y <= top + 5;
    };
    if (first_ > 0 && near(above))
        return -1;
    if (first_ + rows_shown() < laid_.size() && near(below))
        return 1;
    return 0;
}

void mod_page_screen::keep_selection_shown() {
    const std::size_t past = std::min(laid_.size(), first_ + rows_shown());
    // The rows of each line of the list, from its first to its last.
    const auto rows_of = [&](int choice) {
        std::size_t from = laid_.size(), to = 0;
        for (std::size_t i = 0; i < laid_.size(); ++i)
            if (laid_[i].choice == choice)
                from = std::min(from, i), to = i;
        return std::pair{from, to};
    };
    const auto whole = [&](int choice) {
        const auto [from, to] = rows_of(choice);
        return from >= first_ && from < laid_.size() && to < past;
    };
    if (whole(static_cast<int>(selected_)))
        return;
    // The line nearest to the one chosen that is wholly on the page takes its place.
    const bool above = rows_of(static_cast<int>(selected_)).first < first_;
    for (std::size_t k = 0; k < past - first_; ++k) {
        const auto& at = laid_[above ? first_ + k : past - 1 - k];
        if (at.choice >= 0 && whole(at.choice)) {
            selected_ = static_cast<std::size_t>(at.choice);
            return;
        }
    }
}

screen_action mod_page_screen::old_update(screen_context& ctx) {
    panel_->tick();
    // (What a page opened from this one did may show here.)
    if (!shown_ || std::exchange(covered_, false)) {
        shown_ = true;
        return refresh(ctx.renderer) ? screen_action::none() : screen_action::pop();
    }
    const auto& in = ctx.input;
    if (in.pressed("ui.back"))
        return screen_action::pop();
    const int shown_rows = static_cast<int>(rows_shown());
    const auto bottom = laid_.size() > static_cast<std::size_t>(shown_rows)
                            ? laid_.size() - static_cast<std::size_t>(shown_rows)
                            : 0;
    // A click on an arrow head scrolls a row its way, and the wheel three rows a notch; on a list
    // the line chosen stays on the page.
    const int arrow =
        in.code_pressed("mouse:left") ? old_arrow_at(in.pointer_x(), in.pointer_y()) : 0;
    int scroll = arrow;
    if (in.code_pressed("mouse:wheel_up"))
        scroll -= wheel_rows;
    if (in.code_pressed("mouse:wheel_down"))
        scroll += wheel_rows;
    if (scroll < 0)
        first_ -= std::min(first_, static_cast<std::size_t>(-scroll));
    if (scroll > 0)
        first_ = std::min(bottom, first_ + static_cast<std::size_t>(scroll));
    if (scroll != 0 && content_.what == page_content::kind::list)
        keep_selection_shown();
    if (arrow != 0)
        return screen_action::none(); // (the click takes no line)
    const bool up = in.pressed("ui.up"), down = in.pressed("ui.down");
    const bool page_up = in.code_pressed("key:pageup"), page_down = in.code_pressed("key:pagedown");
    if (content_.what != page_content::kind::list) {
        const std::size_t step = page_up || page_down ? static_cast<std::size_t>(shown_rows) : 1;
        if (up || page_up)
            first_ -= std::min(first_, step);
        if (down || page_down)
            first_ = std::min(bottom, first_ + step);
        return screen_action::none();
    }
    const auto count = content_.lines.size();
    if (count == 0)
        return screen_action::none();
    const std::size_t step = page_up || page_down ? rows : 1;
    if (up || page_up)
        selected_ -= std::min(selected_, step), follow_selection();
    if (down || page_down)
        selected_ = std::min(count - 1, selected_ + step), follow_selection();
    // The pointer chooses the line it is over, and a click on a line takes it.
    const int x = in.pointer_x() - old_view_x, y = in.pointer_y() - old_first_y;
    int under = -1;
    if (x >= 0 && x < old_view_w && y >= 0 && y / row_height < rows)
        if (const auto at = first_ + static_cast<std::size_t>(y / row_height); at < laid_.size())
            under = laid_[at].choice;
    const bool clicked = in.code_pressed("mouse:left") && in.pressed("ui.select");
    if (under >= 0 && (clicked || in.pointer_dx() != 0 || in.pointer_dy() != 0))
        selected_ = static_cast<std::size_t>(under);
    if (clicked && under < 0)
        return screen_action::none();
    if (!in.pressed("ui.select") || !source_.choose)
        return screen_action::none();
    ctx.play(cues::confirm);
    auto answer = source_.choose(selected_);
    switch (answer.then) {
    case page_answer::what::close:
        return screen_action::pop();
    case page_answer::what::open:
        covered_ = answer.next != nullptr;
        return screen_action::push(std::move(answer.next));
    case page_answer::what::stay:
        break;
    }
    return refresh(ctx.renderer) ? screen_action::none() : screen_action::pop();
}

void mod_page_screen::old_draw(screen_context& ctx) {
    auto& r = ctx.renderer;
    r.set_palette(0, assets_.palette.colors);
    panel_->apply_colours(r);
    r.clear(0, 0);
    content::image picture;
    picture.width = cockpit_panel::width, picture.height = cockpit_panel::height;
    picture.pixels = panel_->compose(assets_.instruments);
    r.draw_sprite({}, 0, 0, picture);
    // Colours the picture does not use, for the words.
    std::array<int, 6> pen{old_green, old_white, old_green, old_green, old_green, old_green};
    {
        bool used[192] = {};
        for (const auto pixel : picture.pixels)
            if (pixel < 192)
                used[pixel] = true;
        static constexpr std::uint8_t shades[][3] = {
            {63, 16, 16}, {63, 63, 16}, {24, 32, 63}, {32, 32, 32}};
        std::size_t next = 0;
        for (int i = 191; i > old_green && next < std::size(shades); --i)
            if (!used[i]) {
                const content::rgb colour =
                    content::palette::from_vga6(shades[next][0], shades[next][1], shades[next][2]);
                r.set_palette(i, std::span<const content::rgb>(&colour, 1));
                pen[next++ + 2] = i;
            }
    }
    const auto write = [&](int x, int y, const std::string& text, int colour, bool bold) {
        render::text_style style;
        style.fg = static_cast<render::color_index>(colour);
        r.draw_text({}, assets_.font, style, x, y, text);
        if (bold)
            r.draw_text({}, assets_.font, style, x + 1, y, text);
    };
    const int title_width = r.text_width(assets_.font, content_.title);
    const int middle = old_view_x + old_view_w / 2;
    write(middle - title_width / 2, old_title_y, content_.title, old_green, false);
    r.line({}, {old_green, render::color_op::replace}, middle - title_width / 2 - 2, old_rule_y,
           middle + title_width / 2 + 2, old_rule_y);
    int y = old_first_y;
    const auto draw_row = [&](const row& line, bool chosen) {
        for (const auto& piece : line.pieces) {
            const int colour =
                chosen ? old_white : pen[static_cast<std::size_t>(piece.words.colour)];
            write(old_view_x + piece.x, y, piece.words.text, colour, piece.words.bold);
        }
        y += row_height;
    };
    if (heading_)
        draw_row(*heading_, false);
    const auto shown_rows = rows_shown();
    for (std::size_t i = first_; i < laid_.size() && i < first_ + shown_rows; ++i)
        draw_row(laid_[i], laid_[i].choice >= 0 && laid_[i].choice == static_cast<int>(selected_));
    // Arrow heads beside the rows say that there is more above or below (a click on one scrolls).
    const auto arrow = [&](int top, int step) {
        for (int k = 0; k < 3; ++k) {
            const int line = top + (step > 0 ? k : 2 - k);
            r.line({}, {old_white, render::color_op::replace}, old_arrow_x - (2 - k), line,
                   old_arrow_x + (2 - k), line);
        }
    };
    if (first_ > 0)
        arrow(old_arrow_above_y, -1);
    if (first_ + shown_rows < laid_.size())
        arrow(old_arrow_below_y, 1);
}

int mod_page_screen::old_arrow_at(int x, int y) const {
    // (A head is five pixels wide and three high; it can be hit a little beside it.)
    const auto near = [&](int top) {
        return x >= old_arrow_x - 4 && x <= old_arrow_x + 4 && y >= top - 3 && y <= top + 5;
    };
    if (first_ > 0 && near(old_arrow_above_y))
        return -1;
    if (first_ + rows_shown() < laid_.size() && near(old_arrow_below_y))
        return 1;
    return 0;
}

} // namespace starspeed::games::screens
