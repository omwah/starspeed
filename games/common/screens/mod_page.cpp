#include "games/common/screens/mod_page.h"

#include "core/words.h"
#include "games/common/screens/form_view.h"
#include "games/common/screens/window_backdrop.h"
#include "games/common/ui/colour_places.h"

#include <algorithm>
#include <utility>

namespace starspeed::games::screens {

namespace {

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
    : mod_page_screen(std::move(a), std::move(source), {}) {}

mod_page_screen::mod_page_screen(cockpit_menu_screen::assets a, page_source source,
                                 form_sources forms)
    : assets_(std::move(a)), source_(std::move(source)) {
    panel_ = window_panel(assets_.layout, assets_.cockpit, assets_.palette, assets_.instruments);
    placed_ = place_window_colours(assets_.layout, assets_.palette, panel_.get(),
                                   assets_.instruments, assets_.backdrop);
    auto colours = std::make_shared<content::image>();
    colours->pal = assets_.palette;
    forms.palette = std::move(colours);
    forms.space = assets_.layout.space;
    form_ = std::make_unique<form_view>(std::move(forms));
}

mod_page_screen::~mod_page_screen() = default;

core::layout_space mod_page_screen::layout() const {
    return shows_form() ? form_->look().space : assets_.layout.space;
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
    not_shown_.clear();
    if (!now)
        return false;
    if (now->what == page_content::kind::form) {
        const auto read = form_->show(*now->form);
        if (!read && read.error().code == picture_fault) {
            // (A picture that is missing is no fault of what the script does: the page alone ends.)
            not_shown_ = read.error().message;
            if (source_.tell)
                source_.tell(not_shown_);
            now->what = page_content::kind::text;
            now->form.reset();
            now->title = core::tr("mod_page.page_cannot_shown");
            now->lines = {{not_shown_}, {}, {core::tr("mod_page.back_leaves_page")}};
        } else if (!read) {
            if (source_.refuse)
                source_.refuse(read.error().message);
            return false;
        } else {
            content_ = std::move(*now);
            return true;
        }
    }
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
    if (panel_)
        panel_->tick();
    const auto& pl = assets_.layout.page;
    // (What a page opened from this one did may show here.)
    if (!shown_ || std::exchange(covered_, false)) {
        shown_ = true;
        if (!refresh(ctx.renderer))
            return screen_action::pop();
        if (shows_form())
            form_->settle(ctx);
        return screen_action::none();
    }
    if (shows_form())
        return update_form(ctx);
    const auto& in = ctx.input;
    if (in.pressed("ui.back"))
        return screen_action::pop();
    if (!source_.close_action.empty() && in.pressed(source_.close_action) &&
        !in.code_down("key:left_alt") && !in.code_down("key:right_alt"))
        return screen_action::pop();
    const int shown_rows = static_cast<int>(rows_shown());
    const auto bottom = laid_.size() > static_cast<std::size_t>(shown_rows)
                            ? laid_.size() - static_cast<std::size_t>(shown_rows)
                            : 0;
    // A click on an arrow head scrolls a row its way, one beside the bar's thumb a page, and the
    // wheel three rows a notch; on a list the line chosen stays on the page.
    const int arrow =
        in.code_pressed("mouse:left") ? bar().press(in.pointer_x(), in.pointer_y()) : 0;
    int scroll = arrow == 2 || arrow == -2 ? arrow / 2 * shown_rows : arrow;
    scroll += ui::list_notches(in) * wheel_rows;
    // (A click is told by the rows as they were last drawn, whatever moves them this tick.)
    const bool pressed = in.code_pressed("mouse:left");
    const auto drawn = first_;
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
        if (const auto at =
                (pressed ? drawn : first_) + static_cast<std::size_t>(y / pl.row_height);
            at < laid_.size())
            under = laid_[at].choice;
    const bool clicked = pressed && in.pressed("ui.select");
    if (clicked && under >= 0)
        first_ = drawn;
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

screen_action mod_page_screen::update_form(screen_context& ctx) {
    const auto& in = ctx.input;
    // (The key that opened the page may be a letter being typed.)
    if (!form_->typing() && !source_.close_action.empty() && in.pressed(source_.close_action) &&
        !in.code_down("key:left_alt") && !in.code_down("key:right_alt"))
        return screen_action::pop();
    const auto asked = form_->handle(ctx);
    for (const auto& work : asked.worked) {
        const auto function = form_->take(work);
        if (!function)
            continue;
        if (work.chosen)
            ctx.play(cues::confirm);
        if (*function >= 0 && source_.act) {
            auto answer = source_.act(*function, work.value);
            if (answer.then == page_answer::what::close)
                return screen_action::pop();
            if (answer.then == page_answer::what::open && answer.next) {
                covered_ = true;
                form_->settle(ctx);
                return screen_action::push(std::move(answer.next));
            }
        }
        if (!refresh(ctx.renderer) || !shows_form())
            return shows_form() ? screen_action::pop() : screen_action::none();
    }
    if (asked.back) {
        auto menu = form_->held() && source_.pause ? source_.pause() : nullptr;
        if (!menu)
            return screen_action::pop();
        ctx.play(cues::stop);
        covered_ = true;
        form_->settle(ctx);
        return screen_action::push(std::move(menu));
    }
    form_->settle(ctx);
    return screen_action::none();
}

void mod_page_screen::draw(screen_context& ctx) {
    // (Until its first tick it has asked the script nothing, and may have nothing to show: what was
    // on display stays.)
    if (!shown_)
        return;
    if (shows_form())
        return form_->draw(ctx);
    auto& r = ctx.renderer;
    const auto& pl = assets_.layout.page;
    r.set_palette(0, assets_.palette.colors);
    if (panel_)
        panel_->apply_colours(r);
    clear_window(r, assets_.layout, assets_.backdrop.get());
    const auto picture =
        window_backdrop(assets_.layout, panel_.get(), assets_.instruments, assets_.backdrop);
    draw_window_backdrop(r, picture, panel_.get());
    draw_full_colour_view(r, assets_.layout.space, assets_.view.get());
    // Colours the picture does not use, for the words (in full colour, the colours themselves).
    std::array<int, 6> pen{pl.green, pl.white, pl.green, pl.green, pl.green, pl.green};
    const auto shade_of = [](const layout_level& shade) {
        return content::palette::from_vga6(static_cast<std::uint8_t>(shade.r),
                                           static_cast<std::uint8_t>(shade.g),
                                           static_cast<std::uint8_t>(shade.b));
    };
    if (assets_.layout.in_full_colour) {
        for (std::size_t i = 0; i < pl.shades.size(); ++i)
            pen[i + 2] = ui::own_colour(shade_of(pl.shades[i]));
    } else {
        bool used[256] = {};
        for (const auto pixel : picture.pixels)
            used[pixel] = true;
        std::size_t next = 0;
        const int least = placed_.page_own ? 0 : pl.green;
        for (int i = std::min(pl.shades_from, 255); i > least && next < pl.shades.size(); --i)
            if (!used[i] && !placed_.entries.test(static_cast<std::size_t>(i))) {
                const auto colour = shade_of(pl.shades[next]);
                r.set_palette(i, std::span<const content::rgb>(&colour, 1));
                pen[next++ + 2] = i;
            }
    }
    const auto write = [&](int x, int y, const std::string& text, int colour, bool bold) {
        render::text_style style;
        style.fg = render::ink(colour);
        r.draw_text({}, assets_.font, style, x, y, text);
        if (bold)
            r.draw_text({}, assets_.font, style, x + 1, y, text);
    };
    const int title_width = r.text_width(assets_.font, content_.title);
    const int middle = pl.view_x + view_width() / 2;
    write(middle - title_width / 2, pl.title_y, content_.title, pl.green, false);
    r.line({}, {render::ink(pl.green), render::color_op::replace},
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
    bar().draw(r, bar_colours(assets_.layout, ctx.colors, pl.white,
                              pen[static_cast<std::size_t>(page_colour::grey)], pl.green));
}

ui::scroll_bar mod_page_screen::bar() const {
    const auto& pl = assets_.layout.page;
    const auto& window = assets_.layout.window;
    // (Its middle is where the layout puts the arrow heads, and it is as wide as there is room for
    // between the rows and the window's edge, but no wider than a row is high.)
    const int middle = pl.view_x + view_width() + pl.arrow_gap;
    const int half = std::clamp(std::min(pl.arrow_gap, window.x + window.w - middle) - 1, 2,
                                std::max(2, std::min(7, (pl.row_height - 1) / 2)));
    // (A head is half as high as its box and in its middle: its top is a unit below its row's.)
    const int wide = 2 * half + 1, above = (wide - (wide + 1) / 2) / 2;
    return {{middle - half, pl.first_y + 1 - above, wide, (pl.rows - 1) * pl.row_height + wide},
            static_cast<int>(first_),
            static_cast<int>(rows_shown()),
            static_cast<int>(laid_.size()),
            std::max(0, pl.arrow_reach - half)};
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

} // namespace starspeed::games::screens
