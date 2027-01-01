#include "games/common/ui/talk_boxes.h"

#include "core/words.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/control_schemes.h"

#include <algorithm>
#include <string>
#include <utility>

namespace starspeed::games::ui {

namespace {

render::pen pen_of(int colour) {
    return {render::ink(colour), render::color_op::replace};
}

/// Draws `words` in `colour` from (x, y).
void put_words(render::renderer& r, const content::font& font, int x, int y, std::string_view words,
               int colour) {
    render::text_style st;
    st.fg = render::ink(colour);
    r.draw_text({}, font, st, x, y, words);
}

} // namespace

void draw_arrow(render::renderer& r, const render::rect& area, bool up, render::ink colour) {
    const int size = std::max(3, std::min(area.w, area.h) / 2);
    const int x = area.x + area.w / 2, top = area.y + (area.h - size) / 2;
    for (int i = 0; i < size; ++i) {
        const int w = up ? 2 * i + 1 : 2 * (size - 1 - i) + 1;
        r.fill_rect({}, {colour, render::color_op::replace}, {x - w / 2, top + i, w, 1});
    }
}

// ------------------------------------------------------------------------------------ the words

namespace {

/// The page count at the bottom right of a words box.
std::string page_count(int page, int pages) {
    return "<  " + std::to_string(page + 1) + "/" + std::to_string(pages) + "  >";
}

/// Where the page count `words` is drawn in the box.
render::rect count_area(const render::renderer& r, const content::font& font,
                        const words_box_look& look, std::string_view words) {
    const auto& a = look.area;
    const int w = r.text_width(font, words);
    return {a.x + a.w - look.pad - 1 - w, a.y + a.h - look.pad - look.text, w, look.text};
}

} // namespace

page_hint page_hint_for(const input::input_state& in) {
    const bool pad = in.pad_last();
    const auto named = [&](const char* action) {
        const auto& codes = in.bound().codes(action);
        const auto at = std::ranges::find_if(
            codes, [&](const auto& code) { return code.starts_with(pad ? "pad:" : "key:"); });
        std::string said = at == codes.end() ? std::string() : code_words(*at);
        if (!pad)
            said += said.empty() ? "Wheel" : core::tr("talk_boxes.wheel");
        return said;
    };
    const auto line = [](const std::string& control, const char* does) {
        return control.empty() ? std::string() : control + ": " + does;
    };
    return {line(named("ui.right"), "more"), line(named("ui.left"), "back")};
}

namespace {

/// Whether `c` begins a letter, of a UTF-8 text.
bool begins_letter(char c) {
    return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
}
bool begins_mark(char c) {
    return begins_letter(c) && c != ' ' && c != '\n' && c != '\t' && c != '\r';
}

/// How many letters of `text` are no spaces.
std::int64_t marks_in(std::string_view text) {
    return std::ranges::count_if(text, begins_mark);
}

/// The start of `text` up to, not with, the letter number `most` of those `counted` tells.
std::string_view up_to(std::string_view text, std::int64_t most, bool (*counted)(char)) {
    for (std::size_t i = 0; i < text.size(); ++i)
        if (counted(text[i]) && most-- <= 0)
            return text.substr(0, i);
    return text;
}
std::string_view first_letters(std::string_view text, std::int64_t most) {
    return up_to(text, most, begins_letter);
}
std::string_view first_marks(std::string_view text, std::int64_t most) {
    return up_to(text, most, begins_mark);
}

} // namespace

void words_box::handle(const input::input_state& in) {
    if (in.pressed("ui.right") || in.code_pressed("key:pagedown"))
        ++page_;
    if (in.pressed("ui.left") || in.code_pressed("key:pageup"))
        --page_;
}

bool words_box::go_on(int pages) {
    if (page_ + 1 >= pages)
        return false;
    ++page_;
    return true;
}

bool words_box::point(const input::input_state& in, const render::renderer& r,
                      const content::font& font, const words_box_look& look, int pages,
                      bool wheel) {
    if (pages <= 1)
        return false;
    hold(pages);
    const int x = in.pointer_x(), y = in.pointer_y();
    if (in.code_pressed("mouse:left") && inside(look.area, x, y)) {
        auto back = count_area(r, font, look, page_count(page_, pages));
        back.w /= 2;
        // (A little more than the letters: they are a small thing to hit.)
        back = {back.x - look.pad, back.y - look.pad, back.w + look.pad, back.h + 2 * look.pad};
        if (inside(back, x, y)) {
            page_ = std::max(0, page_ - 1);
            return true;
        }
        return go_on(pages);
    }
    const int notches = wheel ? list_notches(in) : 0;
    page_ += notches;
    hold(pages);
    return notches != 0;
}

std::vector<std::string> words_box::wrap(const render::renderer& r, const content::font& font,
                                         const words_box_look& look, std::string_view words) {
    return wrap_text(r, font, words, look.area.w - 2 * look.pad - 2);
}

int words_box::lines_a_page(const words_box_look& look) {
    const int head = look.speaker ? look.row : 0;
    return std::max(1, (look.area.h - 2 * look.pad - head) / std::max(1, look.row));
}

int words_box::pages_of(const words_box_look& look, std::size_t lines) {
    const long long per_page = lines_a_page(look);
    return static_cast<int>(
        std::max<long long>(1, (static_cast<long long>(lines) + per_page - 1) / per_page));
}

int words_box::pages(const render::renderer& r, const content::font& font,
                     const words_box_look& look, std::string_view words) {
    return pages_of(look, wrap(r, font, look, words).size());
}

void words_box::draw(render::renderer& r, const content::font& font, const words_box_look& look,
                     std::string_view speaker, std::optional<std::string_view> words,
                     const page_hint* hint, std::optional<std::int64_t> letters) {
    if (!words) {
        draw_lines(r, font, look, speaker, nullptr);
        return;
    }
    const auto lines = wrap(r, font, look, *words);
    // (The spaces a line breaks at are in no line: the letters there are counted without any.)
    std::optional<std::int64_t> marks;
    if (letters)
        marks = marks_in(first_letters(*words, *letters));
    draw_lines(r, font, look, speaker, &lines, hint, marks);
}

void words_box::draw_lines(render::renderer& r, const content::font& font,
                           const words_box_look& look, std::string_view speaker,
                           const std::vector<std::string>* wrapped, const page_hint* hint,
                           std::optional<std::int64_t> marks) {
    const auto& a = look.area;
    if (look.panel >= 0)
        r.fill_rect({}, pen_of(look.panel), a);
    if (look.frame >= 0)
        draw_frame(r, {}, a, render::ink(look.frame));
    const int pd = look.pad;
    // (Where a line starts: from the left inside the frame, in the middle, or ending at the right.)
    const auto x_of = [&](std::string_view line) {
        switch (look.align) {
        case box_align::left:
            break;
        case box_align::centre:
            return a.x + std::max(pd + 1, (a.w - r.text_width(font, line)) / 2);
        case box_align::right:
            return a.x + a.w - pd - 1 - r.text_width(font, line);
        }
        return a.x + pd + 1;
    };
    const int head = look.speaker ? look.row : 0;
    if (look.speaker)
        put_words(r, font, x_of(speaker), a.y + pd, speaker, look.speaker_colour);
    if (!wrapped)
        return;
    const auto& lines = *wrapped;
    const int per_page = std::max(1, (a.h - 2 * pd - head) / look.row);
    const int pages = std::max(1, (static_cast<int>(lines.size()) + per_page - 1) / per_page);
    page_ = std::clamp(page_, 0, pages - 1);
    for (int i = 0; marks && i < page_ * per_page; ++i)
        *marks -= marks_in(lines[static_cast<std::size_t>(i)]);
    for (int i = 0; i < per_page; ++i) {
        const auto at = static_cast<std::size_t>(page_ * per_page + i);
        if (at >= lines.size())
            break;
        std::string_view line = lines[at];
        if (marks) {
            const auto all = marks_in(line);
            if (*marks < all)
                line = first_marks(line, *marks);
            *marks -= all;
        }
        if (!line.empty())
            put_words(r, font, x_of(lines[at]), a.y + pd + head + i * look.row, line, look.colour);
    }
    if (pages > 1) {
        const auto where = page_count(page_, pages);
        const auto at = count_area(r, font, look, where);
        put_words(r, font, at.x, at.y, where, look.pages_colour);
        if (!hint)
            return;
        // (Before the count, where it is clear of the words and inside the box.)
        const auto& says = page_ + 1 < pages ? hint->on : hint->back;
        const int x = at.x - 2 * look.text - r.text_width(font, says);
        const int shown = std::min(per_page, static_cast<int>(lines.size()) - page_ * per_page);
        const int foot = a.y + pd + head + (shown - 1) * look.row + look.text;
        if (!says.empty() && x > a.x + pd && foot <= at.y)
            put_words(r, font, x, at.y, says, look.pages_colour);
    }
}

// ---------------------------------------------------------------------------------- the answers

answer_list_look dressed(answer_list_look look,
                         const std::map<std::string, int, std::less<>>& theme) {
    const auto put = [&](int& colour, const char* name) {
        if (const auto at = theme.find(name); at != theme.end())
            colour = at->second;
    };
    put(look.panel, "panel"), put(look.panel_edge, "panel_edge");
    put(look.colour, "button_text"), put(look.dim, "text_greyed");
    put(look.greyed, "greyed");
    put(look.button, "button"), put(look.frame, "button_edge");
    put(look.highlight, "focus"), put(look.highlight_edge, "focus_edge");
    put(look.highlight_text, "focus_text"), put(look.mark, "mark");
    put(look.bar, "scroll_bar"), put(look.bar_track, "scroll_track");
    return look;
}

namespace {

/// Puts the colours `b` gives in `look`.
void put_colours(answer_list_look& look, const box_record& b) {
    look.colour = b.colour.value_or(look.colour), look.dim = b.dim.value_or(look.dim);
    look.highlight = b.highlight.value_or(look.highlight);
    look.highlight_text = b.highlight_text.value_or(look.highlight_text);
    look.button = b.button.value_or(look.button), look.frame = b.frame.value_or(look.frame);
    look.panel = b.panel.value_or(look.panel);
    if (look.panel < 0) // (no panel, no edge of one)
        look.panel_edge = -1;
}

} // namespace

answer_list_look recoloured(answer_list_look look, const box_record& b,
                            const content::palette& palette) {
    put_colours(look, b);
    if (b.button)
        look.greyed = look.button;
    const auto told = [&](int mark, int ground, int least) {
        return contrast(rgb_in(palette, mark), rgb_in(palette, ground)) >= least;
    };
    /// Changes the one of the two that the box does not give, where they are too near each other.
    const auto settle = [&](int& mark, bool mark_given, int& ground, bool ground_given, int least) {
        if (mark < 0 || ground < 0 || mark_given == ground_given || told(mark, ground, least))
            return;
        if (ground_given)
            mark = legible_entry(palette, mark, ground, least);
        else
            ground = legible_entry(palette, ground, mark, least);
    };
    const bool filled = look.button >= 0;
    settle(look.colour, b.colour.has_value(), filled ? look.button : look.panel,
           filled ? b.button.has_value() : b.panel.has_value(), words_apart);
    const bool lit = look.highlight >= 0;
    settle(look.highlight_text, b.highlight_text.has_value(), lit ? look.highlight : look.panel,
           lit ? b.highlight.has_value() : b.panel.has_value(), words_apart);
    // (What the box has no key for follows what it has.)
    const bool fill_given = b.button || b.colour || b.panel;
    settle(look.dim, b.dim.has_value(), look.greyed >= 0 ? look.greyed : look.panel, fill_given,
           marks_apart);
    settle(look.mark, false, look.highlight, b.highlight || b.highlight_text, marks_apart);
    settle(look.bar, false, look.panel, b.panel.has_value(), marks_apart);
    settle(look.bar_track, false, look.bar, b.panel.has_value(), track_apart);
    return look;
}

const answer_list::measured& answer_list::measure(const render::renderer& r,
                                                  const content::font& font, int room,
                                                  bool beside_bar) const {
    auto& m = measured_[beside_bar ? 1 : 0];
    if (m.font == &font && m.room == room && m.text == font.rows_in_units() &&
        m.lines.size() == items().size())
        return m;
    m = {&font, room, font.rows_in_units(), {}, 0};
    for (const auto& item : items()) {
        auto lines = r.text_width(font, item.label) <= room ? std::vector<std::string>{item.label}
                                                            : wrap_text(r, font, item.label, room);
        if (lines.empty())
            lines.emplace_back();
        for (const auto& line : lines)
            m.widest = std::max(m.widest, r.text_width(font, line));
        m.lines.push_back(std::move(lines));
    }
    return m;
}

placed_answers answer_list::place(const render::renderer& r, const content::font& font,
                                  const answer_list_look& given) const {
    placed_answers out;
    out.look = given;
    auto& look = out.look;
    // (However narrow the box and wide its padding, a letter or two has room: a button is never
    // turned inside out.)
    const int bar_room = scroll_bar_width(look.step, 0) + std::max(2, look.pad / 2);
    look.pad = std::clamp((look.w - 2 * look.inset - bar_room - 2 * look.text) / 4, 0, look.pad);
    look.w = std::max(look.w, 2 * look.inset + bar_room + look.text);
    const int count = static_cast<int>(items().size());
    const int rows = std::max(1, look.rows), between = std::max(0, look.step - look.button_h);
    const int most = look.most_h > 0 ? std::max(look.button_h, look.most_h - 2 * look.inset) : 0;
    const auto room_beside = [&](int bar) {
        return std::max(1, look.w - 2 * look.inset - 2 * look.lead() - bar);
    };
    const auto* m = &measure(r, font, room_beside(0), false);
    const auto high = [&](int i) {
        const int lines = static_cast<int>(m->lines[static_cast<std::size_t>(i)].size());
        const int h = look.button_h + (lines - 1) * look.row;
        return most > 0 ? std::min(h, most) : h;
    };
    /// The last answer (and one more) of those shown from `first` on, and how tall they are.
    const auto window = [&](int first) {
        int end = first, tall = 0;
        for (; end < count && end - first < rows; ++end) {
            const int with = tall + (end > first ? between : 0) + high(end);
            if (end > first && most > 0 && with > most)
                break;
            tall = with;
        }
        return std::pair{end, tall};
    };
    // (A scroll bar only where there is more than is shown: it takes room from the words.)
    int bar = 0;
    auto [end, tall] = window(0);
    if (end < count) {
        bar = bar_room;
        m = &measure(r, font, room_beside(bar), true);
        // (The menu is as tall wherever it is scrolled to, and scrolls no further than its last
        // answer.)
        int last_first = 0;
        for (tall = 0; last_first < count; ++last_first) {
            const auto [last, height] = window(last_first);
            tall = std::max(tall, height);
            if (last >= count)
                break;
        }
        // (It stays where it was but for what the chosen one needs to be among those shown.)
        out.first = std::clamp(std::min(first_, selected()), 0, last_first);
        while (window(out.first).first <= selected() && out.first < last_first)
            ++out.first;
        end = window(out.first).first;
    }
    const int frame = 2 * look.inset + bar;
    const int w =
        std::min(std::max(m->widest + 2 * look.lead() + frame, look.least_w), std::max(1, look.w));
    const int h = tall + 2 * look.inset;
    int x = look.x;
    if (look.stands == box_align::centre)
        x += (look.w - w) / 2;
    else if (look.stands == box_align::right)
        x += look.w - w;
    out.area = {x, look.foot ? *look.foot - h : look.y, w, h};
    const int left = x + look.inset + (look.arrows_right ? 0 : bar);
    int y = out.area.y + look.inset;
    out.bar.first = out.first, out.bar.shown = std::max(1, end - out.first), out.bar.count = count;
    for (int i = out.first; i < end; ++i) {
        out.bands.push_back({left, y, w - frame, high(i)});
        y += high(i) + between;
    }
    if (bar > 0) {
        const int wide = scroll_bar_width(look.step, 0);
        out.bar.area = {look.arrows_right ? x + w - look.inset - wide : x + look.inset,
                        out.area.y + look.inset, wide, tall};
    }
    return out;
}

bool answer_list::point(const input::input_state& in, const placed_answers& at, int& chosen) {
    first_ = at.first;
    // (The button under the pointer is found by the places the buttons are drawn at.)
    const int count = static_cast<int>(items().size());
    int under = -1;
    for (std::size_t k = 0; k < at.bands.size(); ++k)
        if (inside(at.bands[k], in.pointer_x(), in.pointer_y()))
            under = at.first + static_cast<int>(k);
    const bool enabled =
        under >= 0 && under < count && items()[static_cast<std::size_t>(under)].enabled;
    if (enabled && (in.pointer_dx() != 0 || in.pointer_dy() != 0))
        select(under);
    if (const int notches = list_notches(in); notches != 0)
        select(std::clamp(selected() + 3 * notches, 0, std::max(0, count - 1)));
    if (!in.code_pressed("mouse:left") || !in.pressed("ui.select"))
        return false;
    if (enabled) {
        select(under);
        chosen = under;
    } else if (at.bar.on(in.pointer_x(), in.pointer_y())) {
        // (A click on an arrow moves the list as a notch of the wheel does, one beside the thumb a
        // page.)
        const int press = at.bar.press(in.pointer_x(), in.pointer_y());
        const int by = press == 2 || press == -2 ? press / 2 * at.bar.shown : press * 3;
        select(std::clamp(selected() + by, 0, count - 1));
    }
    return true;
}

namespace {

/// `line` with "..." after it, as many of its letters as leave the dots room in `room`.
std::string cut_short(const render::renderer& r, const content::font& font, std::string line,
                      int room) {
    while (!line.empty() && r.text_width(font, line + "...") > room) {
        // (A letter of more than one byte goes whole.)
        while (line.size() > 1 && (static_cast<unsigned char>(line.back()) & 0xC0) == 0x80)
            line.pop_back();
        line.pop_back();
    }
    return line + "...";
}

} // namespace

void draw_answer(render::renderer& r, const content::font& font, const answer_list_look& look,
                 const render::rect& area, const std::vector<std::string>& lines, bool chosen,
                 bool enabled) {
    // (One that cannot be taken keeps the fill its greyed words are read on, chosen or not.)
    if (const int fill = !enabled ? look.greyed : chosen ? look.highlight : look.button; fill >= 0)
        r.fill_rect({}, pen_of(fill), area);
    if (const int edge = chosen ? look.highlight_edge : look.frame; edge >= 0)
        draw_frame(r, {}, area, render::ink(edge));
    if (chosen && look.mark >= 0) {
        // (An arrow's head pointing at the words, as at a control with the focus.)
        const int size = std::clamp(look.text / 3, 2, std::max(2, look.lead() - 4));
        const int x = area.x + std::max(2, (look.lead() - size) / 2), y = area.y + area.h / 2;
        for (int i = 0; i < size; ++i)
            r.fill_rect({}, pen_of(look.mark), {x + i, y - (size - 1 - i), 1, 2 * (size - i) - 1});
    }
    const int colour = !enabled ? look.dim : chosen ? look.highlight_text : look.colour;
    // (As many lines as the button is tall for.)
    const int fit = std::max(1, (area.h - look.button_h) / std::max(1, look.row) + 1);
    const int shown = std::min(fit, static_cast<int>(lines.size()));
    int y = area.y + (area.h - (shown - 1) * look.row - look.text) / 2;
    for (int i = 0; i < shown; ++i, y += look.row) {
        const auto& line = lines[static_cast<std::size_t>(i)];
        const bool cut = i + 1 == shown && shown < static_cast<int>(lines.size());
        put_words(r, font, area.x + look.lead(), y,
                  cut ? cut_short(r, font, line, area.w - 2 * look.lead()) : line, colour);
    }
}

void answer_list::draw(render::renderer& r, const content::font& font,
                       const placed_answers& at) const {
    const auto& look = at.look;
    if (at.bands.empty())
        return;
    if (look.panel >= 0)
        r.fill_rect({}, pen_of(look.panel), at.area);
    if (look.panel_edge >= 0)
        draw_frame(r, {}, at.area, render::ink(look.panel_edge));
    const auto& lines = measured_[at.bar.needed() ? 1 : 0].lines;
    for (std::size_t k = 0; k < at.bands.size(); ++k) {
        const auto i = static_cast<std::size_t>(at.first) + k;
        if (i < items().size() && i < lines.size())
            draw_answer(r, font, look, at.bands[k], lines[i], static_cast<int>(i) == selected(),
                        items()[i].enabled);
    }
    at.bar.draw(r, {look.bar, look.bar_track});
}

// ------------------------------------------------------------------------------------- the menu

int menu_list::first_shown(const menu_list_look& look) const {
    const int count = static_cast<int>(items().size());
    if (look.rows <= 0 || count <= look.rows)
        return 0;
    int first = first_;
    // (Only a choice that has changed pulls the window along: one the wheel has left stays behind.)
    if (selected() != followed_) {
        if (selected() < first)
            first = selected();
        if (selected() >= first + look.rows)
            first = selected() + 1 - look.rows;
    }
    return std::clamp(first, 0, count - look.rows);
}

scroll_bar menu_list::scrolling(const menu_list_look& look, const core::layout_space& space) const {
    const int count = static_cast<int>(items().size());
    const int rows = look.rows > 0 ? look.rows : std::max(1, count);
    const auto lines = look.bar_of(0);
    constexpr int gap = 2;
    const int left = lines.x - gap, right = space.width - (lines.x + lines.w + gap);
    const int w = scroll_bar_width(look.step, std::max(left, 0));
    const int x = left >= w || left >= right ? std::max(0, left - w)
                                             : std::min(lines.x + lines.w + gap, space.width - w);
    // (A last line partly below the space leaves the whole of the arrow on it.)
    const int high = std::min((rows - 1) * look.step + lines.h, space.height - lines.y);
    return {{x, lines.y, w, high}, first_shown(look), rows, count};
}

void menu_list::scroll(int by, const menu_list_look& look) {
    const int count = static_cast<int>(items().size());
    if (by == 0 || look.rows <= 0 || count <= look.rows)
        return;
    first_ = std::clamp(first_shown(look) + by, 0, count - look.rows);
    // (The line chosen is kept among those shown: the nearest that can be chosen, if any can.)
    const int end = first_ + look.rows;
    for (int k = 0; k < look.rows && (selected() < first_ || selected() >= end); ++k)
        select(selected() < first_ ? first_ + k : end - 1 - k);
    followed_ = selected();
}

std::optional<int> menu_list::line_at(const menu_list_look& look, int x, int y) const {
    const auto first = look.bar_of(0);
    if (x < first.x || x >= first.x + first.w || y < first.y)
        return std::nullopt;
    const int line = (y - first.y) / look.step;
    if (first_shown(look) + line >= static_cast<int>(items().size()) ||
        (look.rows > 0 && line >= look.rows))
        return std::nullopt;
    // (A bar lower than the step leaves rows between the bars, and below the last: they are no
    // line's.)
    const auto bar = look.bar_of(line);
    if (y >= bar.y + bar.h)
        return std::nullopt;
    return first_shown(look) + line;
}

menu_list::pointing menu_list::point(const input::input_state& in, const menu_list_look& look,
                                     const core::layout_space& space) {
    if (const auto bar = scrolling(look, space); bar.needed()) {
        constexpr int lines_a_notch = 3;
        first_ = first_shown(look), followed_ = selected();
        // (A click takes the line last drawn under the pointer: nothing scrolls before it.)
        scroll(list_notches(in) * lines_a_notch, look);
        if (!in.code_pressed("mouse:left") && !in.pressed("ui.select"))
            scroll((static_cast<int>(in.code_pressed("key:pagedown")) -
                    static_cast<int>(in.code_pressed("key:pageup"))) *
                       look.rows,
                   look);
        if (in.code_pressed("mouse:left") && bar.on(in.pointer_x(), in.pointer_y())) {
            const int press = bar.press(in.pointer_x(), in.pointer_y());
            scroll(press == 2 || press == -2 ? press / 2 * look.rows : press * lines_a_notch, look);
            return {true, std::nullopt};
        }
    }
    const auto under = line_at(look, in.pointer_x(), in.pointer_y());
    if (under && (in.pointer_dx() != 0 || in.pointer_dy() != 0) &&
        items()[static_cast<std::size_t>(*under)].enabled)
        select(*under);
    // (A click chooses only the line it is on.)
    if (!in.code_pressed("mouse:left") || !in.pressed("ui.select"))
        return {};
    if (under)
        select(*under);
    return {true, under};
}

void menu_list::draw(render::renderer& r, const content::font& font, const menu_list_look& look,
                     const core::layout_space& space) const {
    menu_.draw(r, {}, font, look.colours, look.x, look.y, look.width, look.step, look.bar_top,
               look.bar_height, first_shown(look), look.rows, look.centred);
    scrolling(look, space).draw(r, {look.colours.highlight.number(), look.colours.dim.number()});
}

// ---------------------------------------------------------------------------- the boxes' records

std::vector<int*> colours_of(box_record& record) {
    std::vector<int*> out;
    for (auto* const colour : {&record.colour, &record.dim, &record.highlight,
                               &record.highlight_text, &record.speaker_colour, &record.pages_colour,
                               &record.panel, &record.button, &record.frame})
        if (*colour)
            out.push_back(&**colour);
    return out;
}

box_record lay_over(box_record under, const box_record& over) {
    const auto put = [](auto& to, const auto& from) {
        if (from)
            to = from;
    };
    put(under.x, over.x), put(under.y, over.y), put(under.w, over.w), put(under.h, over.h);
    put(under.width, over.width), put(under.step, over.step), put(under.rows, over.rows);
    put(under.button_h, over.button_h), put(under.bar_top, over.bar_top);
    put(under.bar_height, over.bar_height), put(under.padding, over.padding);
    put(under.colour, over.colour), put(under.dim, over.dim), put(under.highlight, over.highlight);
    put(under.highlight_text, over.highlight_text), put(under.speaker_colour, over.speaker_colour);
    put(under.pages_colour, over.pages_colour), put(under.panel, over.panel);
    put(under.button, over.button), put(under.frame, over.frame), put(under.align, over.align);
    put(under.speaker, over.speaker), put(under.arrows_right, over.arrows_right);
    if (!over.font.empty())
        under.font = over.font;
    return under;
}

words_box_look apply(words_box_look look, const box_record& b) {
    auto& a = look.area;
    a.x = b.x.value_or(a.x), a.y = b.y.value_or(a.y), a.w = b.w.value_or(a.w),
    a.h = b.h.value_or(a.h);
    look.pad = b.padding.value_or(look.pad);
    look.colour = b.colour.value_or(look.colour);
    look.speaker_colour = b.speaker_colour.value_or(look.speaker_colour);
    look.pages_colour = b.pages_colour.value_or(look.pages_colour);
    look.panel = b.panel.value_or(look.panel);
    look.frame = b.frame.value_or(look.frame);
    look.speaker = b.speaker.value_or(look.speaker);
    look.align = b.align.value_or(look.align);
    return look;
}

answer_list_look apply(answer_list_look look, const box_record& b) {
    look.x = b.x.value_or(look.x), look.y = b.y.value_or(look.y), look.w = b.w.value_or(look.w);
    look.rows = b.rows.value_or(look.rows);
    look.button_h = b.button_h.value_or(look.button_h);
    look.step = b.step.value_or(look.step);
    look.pad = b.padding.value_or(look.pad);
    look.arrows_right = b.arrows_right.value_or(look.arrows_right);
    put_colours(look, b);
    // (A corner the box gives is the menu's own.)
    if (b.x)
        look.stands = box_align::left;
    if (b.y)
        look.foot.reset();
    // (And as many rows as it gives are its own, not the page's room for them.)
    if (b.y || b.rows)
        look.most_h = 0;
    return look;
}

menu_list_look apply(menu_list_look look, const box_record& b) {
    look.x = b.x.value_or(look.x), look.y = b.y.value_or(look.y);
    look.width = b.width.value_or(look.width), look.step = b.step.value_or(look.step);
    look.bar_top = b.bar_top.value_or(look.bar_top);
    look.bar_height = b.bar_height.value_or(look.bar_height);
    auto& c = look.colours;
    const auto colour = [](const std::optional<int>& v, render::ink was) {
        return v ? render::ink(*v) : was;
    };
    c.text = colour(b.colour, c.text), c.dim = colour(b.dim, c.dim);
    c.highlight = colour(b.highlight, c.highlight);
    c.highlight_text = colour(b.highlight_text, c.highlight_text);
    return look;
}

boxes_layout lay_over(boxes_layout under, const boxes_layout& over) {
    for (const auto& [name, box] : over.boxes) {
        const auto at = under.boxes.find(name);
        if (at != under.boxes.end() && at->second.kind == box.kind)
            at->second = lay_over(at->second, box);
        else
            under.boxes.insert_or_assign(name, box);
    }
    return under;
}

} // namespace starspeed::games::ui
