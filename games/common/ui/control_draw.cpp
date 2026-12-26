// How the controls are drawn: a skin's colours and pictures, and the shapes each kind is made of.
#include "games/common/ui/control_skin.h"
#include "games/common/ui/scroll_bar.h"
#include "games/common/ui/talk_boxes.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <utility>

namespace starspeed::games::ui {

std::shared_ptr<const stretched_picture> cut_stretched(const content::image& sheet,
                                                       const render::rect& cut, int border) {
    if (sheet.format != content::pixel_format::indexed8 || border < 1 || cut.x < 0 || cut.y < 0 ||
        cut.w < 2 * border + 1 || cut.h < 2 * border + 1 || cut.x > sheet.width - cut.w ||
        cut.y > sheet.height - cut.h)
        return nullptr;
    auto out = std::make_shared<stretched_picture>();
    out->border = border;
    const int xs[4] = {cut.x, cut.x + border, cut.x + cut.w - border, cut.x + cut.w};
    const int ys[4] = {cut.y, cut.y + border, cut.y + cut.h - border, cut.y + cut.h};
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column) {
            auto& part = out->parts[static_cast<std::size_t>(row * 3 + column)];
            part.width = xs[column + 1] - xs[column];
            part.height = ys[row + 1] - ys[row];
            part.pixels.reserve(static_cast<std::size_t>(part.width) * part.height);
            for (int y = ys[row]; y < ys[row + 1]; ++y) {
                const auto* from =
                    sheet.pixels.data() + static_cast<std::size_t>(y) * sheet.width + xs[column];
                part.pixels.insert(part.pixels.end(), from, from + part.width);
            }
        }
    return out;
}

void draw_stretched(render::renderer& r, const stretched_picture& picture, const render::rect& a) {
    if (a.w <= 0 || a.h <= 0)
        return;
    // (The box is put together at its own size and drawn as it is: a part stretched by the
    // renderer may lose its last column or row where the picture has more pixels than units.)
    // (A box too small for the corners takes them narrower.)
    const int bx = std::min(picture.border, a.w / 2), by = std::min(picture.border, a.h / 2);
    const int xs[4] = {0, bx, a.w - bx, a.w};
    const int ys[4] = {0, by, a.h - by, a.h};
    content::image box;
    box.width = a.w, box.height = a.h;
    box.pixels.assign(static_cast<std::size_t>(a.w) * a.h, 0);
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column) {
            const int w = xs[column + 1] - xs[column], h = ys[row + 1] - ys[row];
            const auto& part = picture.parts[static_cast<std::size_t>(row * 3 + column)];
            // (The first and last keep their outer edge, the last where it was cut too; the
            // middle one is stretched.)
            const auto source = [](int part_no, int at, int size, int of) {
                return part_no == 1 ? at * of / size : part_no == 2 ? of - size + at : at;
            };
            for (int y = 0; y < h; ++y) {
                const auto from =
                    static_cast<std::size_t>(source(row, y, h, part.height) * part.width);
                const auto to = static_cast<std::size_t>(ys[row] + y) * a.w + xs[column];
                for (int x = 0; x < w; ++x)
                    box.pixels[to + x] = part.pixels[from + source(column, x, w, part.width)];
            }
        }
    r.draw_sprite({}, a.x, a.y, box);
}

state_look control_skin::look(std::string_view part, std::string_view variant,
                              control_state state) const {
    state_look out;
    const auto lay = [&](std::string_view name, control_state s) {
        const auto at = looks.find(name);
        if (at == looks.end())
            return;
        const auto& over = at->second[static_cast<std::size_t>(s)];
        if (over.text)
            out.text = over.text;
        if (over.fill)
            out.fill = over.fill;
        if (over.frame)
            out.frame = over.frame;
        if (over.mark)
            out.mark = over.mark;
        if (over.picture)
            out.picture = over.picture;
    };
    const std::string varied =
        variant.empty() ? std::string() : std::string(part) + "." + std::string(variant);
    for (const auto s : {control_state::normal, state}) {
        lay("default", s);
        lay(part, s);
        if (!varied.empty())
            lay(varied, s);
        if (state == control_state::normal)
            break;
    }
    return out;
}

namespace {

render::pen pen_of(int colour) {
    return {static_cast<render::color_index>(colour), render::color_op::replace};
}

/// The box of a look: its picture, or its fill and frame.
void draw_box(render::renderer& r, const state_look& look, const render::rect& area) {
    if (look.picture) {
        draw_stretched(r, *look.picture, area);
        return;
    }
    if (look.fill && *look.fill >= 0)
        r.fill_rect({}, pen_of(*look.fill), area);
    if (look.frame && *look.frame >= 0)
        draw_frame(r, {}, area, static_cast<render::color_index>(*look.frame));
}

/// `words`, cut short where they are wider than `room`: "..." stands for what is left out, at the
/// end, or at the start (`tail`) of what is being typed.
std::string cut_to(const render::renderer& r, const content::font& font, std::string words,
                   int room, bool tail = false) {
    if (r.text_width(font, words) <= room)
        return words;
    std::string dots = "...";
    while (!dots.empty() && r.text_width(font, dots) > room)
        dots.pop_back();
    if (dots.size() < 3)
        return dots;
    while (!words.empty()) {
        if (tail)
            words.erase(0, 1);
        else
            words.pop_back();
        if (const auto cut = tail ? dots + words : words + dots; r.text_width(font, cut) <= room) {
            // (No room is left for a space before the dots.)
            while (!tail && !words.empty() && words.back() == ' ')
                words.pop_back();
            return tail ? cut : words + dots;
        }
    }
    return dots;
}

void put(render::renderer& r, const content::font& font, int x, int y, std::string_view words,
         const state_look& look) {
    if (look.text.value_or(15) < 0)
        return;
    render::text_style style;
    style.fg = static_cast<render::color_index>(look.text.value_or(15));
    r.draw_text({}, font, style, x, y, words);
}

/// An arrow's head pointing left or right, `size` columns from (x, y) its middle row.
void draw_head(render::renderer& r, int x, int y, int size, bool right, int colour) {
    if (colour < 0)
        return;
    for (int i = 0; i < size; ++i) {
        const int half = right ? size - 1 - i : i;
        r.fill_rect({}, pen_of(colour), {x + i, y - half, 1, 2 * half + 1});
    }
}

} // namespace

void control_set::draw(render::renderer& r, const content::font& font,
                       const control_skin& skin) const {
    const int text = font.rows_in_units();
    const int pad = skin.pad;
    const auto state_of = [&](const placed_control& c) {
        return !c.enabled       ? control_state::greyed
               : c.id == held_  ? control_state::held
               : c.id == focus_ ? control_state::focused
                                : control_state::normal;
    };
    for (const auto& c : placed_) {
        if (!c.shown)
            continue;
        const auto& n = *c.node;
        const auto& a = c.area;
        const auto& variant = n.options.look;
        const bool focusable_kind = n.kind != control_kind::words &&
                                    n.kind != control_kind::picture &&
                                    n.kind != control_kind::panel && n.kind != control_kind::heads;
        const auto state = focusable_kind ? state_of(c)
                           : c.enabled    ? control_state::normal
                                          : control_state::greyed;
        const int ty = a.y + (a.h - text) / 2;
        const int half = a.x + a.w / 2;
        const int words_x = a.x + 2 * pad;
        // (The words of a control with its value in the right half.)
        const auto label = [&](const state_look& look) {
            put(r, font, words_x, ty, cut_to(r, font, n.name, half - words_x - pad), look);
        };
        const auto part = [&](std::string_view name, control_state s) {
            return skin.look(name, variant, s);
        };
        switch (n.kind) {
        case control_kind::words: {
            const auto look = part("words", state);
            int y = a.y;
            for (const auto& line : wrap_text(r, font, n.name, a.w)) {
                put(r, font, a.x, y, line, look);
                y += text;
            }
            break;
        }
        case control_kind::picture: {
            if (!n.image)
                break;
            // (At its own size it is drawn as it is: see `draw_stretched`.)
            if (a.w == n.image->width && a.h == n.image->height)
                r.draw_sprite({}, a.x, a.y, *n.image);
            else
                r.draw_sprite_scaled({}, a.x, a.y, a.w, a.h, *n.image);
            break;
        }
        case control_kind::panel: {
            const auto look = part("panel", state);
            draw_box(r, look, a);
            put(r, font, a.x + pad, a.y + pad, cut_to(r, font, n.name, a.w - 2 * pad), look);
            break;
        }
        case control_kind::heads:
        case control_kind::line: {
            const bool chosen = n.kind == control_kind::line && n.options.chosen;
            const auto look =
                part(n.kind == control_kind::heads ? "heads"
                     : chosen && (state == control_state::normal || state == control_state::greyed)
                         ? "line_chosen"
                         : "line",
                     state);
            draw_box(r, look, a);
            // (The line that was chosen has a bar at its left, with the focus or without.)
            if (const int bar = part("line_chosen", control_state::normal).mark.value_or(-1);
                chosen && bar >= 0)
                r.fill_rect({}, pen_of(bar), {a.x, a.y + 2, 2, a.h - 4});
            int total = 0;
            for (const int share : n.shares)
                total += share;
            const int room = a.w - 3 * pad;
            int so_far = 0;
            for (std::size_t i = 0; i < n.parts.size() && i < n.shares.size() && total > 0; ++i) {
                const int x = words_x + room * so_far / total;
                so_far += n.shares[i];
                const int end = words_x + room * so_far / total;
                put(r, font, x, ty, cut_to(r, font, n.parts[i], end - x - 2), look);
            }
            break;
        }
        case control_kind::button: {
            const auto look = part("button", state);
            draw_box(r, look, a);
            const auto words = cut_to(r, font, n.name, a.w - 4 * pad);
            put(r, font, a.x + (a.w - r.text_width(font, words)) / 2, ty, words, look);
            break;
        }
        case control_kind::toggle: {
            const auto look = part("toggle", state);
            draw_box(r, look, a);
            label(look);
            // (WORK IN PROGRESS: STARSPEED_TOGGLE_DESIGN picks a design on trial, "switch",
            // "check" or "pair"; unset draws the switch as it was. To be removed, with the
            // designs not chosen.)
            const char* const env = std::getenv("STARSPEED_TOGGLE_DESIGN");
            const std::string_view design = env ? env : "";
            const bool greyed = state == control_state::greyed;
            const int ink = look.text.value_or(15);
            const auto edged = [&](const render::rect& box) { // (two units thick)
                if (ink < 0)
                    return;
                const auto colour = static_cast<render::color_index>(ink);
                draw_frame(r, {}, box, colour);
                draw_frame(r, {}, {box.x + 1, box.y + 1, box.w - 2, box.h - 2}, colour);
            };
            if (design == "switch") {
                // A small switch and its word. A greyed one is drawn in the greyed words' colour.
                const int high = std::min(a.h - 8, text - 2), wide = 2 * high;
                const render::rect track{half, a.y + (a.h - high) / 2, wide, high};
                const int knob = high - 6;
                if (!greyed && n.value)
                    draw_box(r, part("toggle_on", state), track);
                edged(track);
                r.fill_rect({}, pen_of(ink),
                            {n.value ? track.x + wide - knob - 3 : track.x + 3, track.y + 3, knob,
                             knob});
                put(r, font, half + wide + pad, ty, n.value ? "On" : "Off", look);
            } else if (design == "check") {
                // A box, ticked when on.
                const int side = std::min(a.h - 6, text);
                const render::rect box{half, a.y + (a.h - side) / 2, side, side};
                edged(box);
                if (n.value) {
                    // (A tick four units thick: a short stroke down, a long one up.)
                    const int left = box.x + 4, foot = box.y + side - 8;
                    const int down = (side - 8) / 3, up = side - 8 - down - 1;
                    for (int i = 0; i <= down; ++i)
                        r.fill_rect({}, pen_of(ink), {left + i, foot - down + i, 1, 4});
                    for (int i = 1; i <= up; ++i)
                        r.fill_rect({}, pen_of(ink), {left + down + i, foot - i, 1, 4});
                }
            } else if (design == "pair") {
                // "Off" and "On" side by side, the one that holds filled.
                const int high = std::min(a.h - 4, text + 2);
                const int cell =
                    std::max(r.text_width(font, "Off"), r.text_width(font, "On")) + 2 * pad;
                const render::rect both{half, a.y + (a.h - high) / 2, 2 * cell, high};
                const int ground =
                    part("toggle_track", control_state::normal).fill.value_or(0);
                for (int i = 0; i < 2; ++i) {
                    const render::rect one{both.x + i * cell, both.y, cell, high};
                    const std::string_view word = i ? "On" : "Off";
                    auto written = look;
                    if (i == (n.value ? 1 : 0)) {
                        if (ink >= 0)
                            r.fill_rect({}, pen_of(ink), one);
                        written.text = ground;
                    }
                    put(r, font, one.x + (cell - r.text_width(font, word)) / 2, ty, word, written);
                }
                edged(both);
            } else {
                // (The knob's side and a word say it, not the colour alone.)
                const int high = a.h - 6, wide = 2 * high + 4;
                const render::rect track{half, a.y + 3, wide, high};
                draw_box(r, part(n.value ? "toggle_on" : "toggle_track", state), track);
                const int knob = high - 2;
                draw_box(r, part("toggle_knob", state),
                         {n.value ? track.x + wide - knob - 2 : track.x + 2, track.y + 1,
                          knob + (n.value ? 1 : 0), knob});
                put(r, font, half + wide + pad, ty, n.value ? "On" : "Off", look);
            }
            break;
        }
        case control_kind::slider: {
            const auto look = part("slider", state);
            draw_box(r, look, a);
            // (Words longer than half push the track along.)
            const int start = std::max(a.w / 2, n.options.label_room);
            put(r, font, words_x, ty, cut_to(r, font, n.name, start - 2 * pad - pad), look);
            const int left = a.x + start;
            const int width =
                std::max(1, a.w - start - std::max(6 * pad, n.options.value_room) - 1);
            draw_box(r, part("slider_track", state), {left, a.y + a.h / 2 - 3, width + 1, 6});
            const int at = static_cast<int>(static_cast<long long>(n.value - n.low) * width /
                                            (n.high - n.low));
            draw_box(r, part("slider_thumb", state), {left + at - 3, a.y + 2, 7, a.h - 4});
            const auto number = n.options.shows.empty() ? std::to_string(n.value) : n.options.shows;
            put(r, font, a.x + a.w - pad - r.text_width(font, number), ty, number, look);
            break;
        }
        case control_kind::choice: {
            const auto look = part("choice", state);
            draw_box(r, look, a);
            label(look);
            const int colour = look.mark.value_or(look.text.value_or(15));
            const int y = a.y + a.h / 2;
            draw_head(r, half + pad / 2, y, 4, false, colour);
            draw_head(r, a.x + a.w - pad - 4, y, 4, true, colour);
            const int left = half + 3 * pad, room = a.x + a.w - 2 * pad - 4 - left;
            const auto words = cut_to(r, font, n.parts[static_cast<std::size_t>(n.value)], room);
            put(r, font, left + (room - r.text_width(font, words)) / 2, ty, words, look);
            break;
        }
        case control_kind::text_field: {
            const auto look = part("text_field", state);
            draw_box(r, look, a);
            label(look);
            const render::rect box{half, a.y + 2, a.w - a.w / 2 - pad, a.h - 4};
            const bool here = c.id == typing_;
            const auto inner = part("field_box", here ? control_state::held : state);
            draw_box(r, inner, box);
            const auto words = cut_to(r, font, n.text, box.w - 2 * pad - 4, here);
            put(r, font, box.x + pad, ty, words, inner);
            if (here)
                r.fill_rect({}, pen_of(inner.text.value_or(15)),
                            {box.x + pad + r.text_width(font, words) + 1, box.y + 2, 2, box.h - 4});
            break;
        }
        case control_kind::tabs: {
            const auto count = static_cast<int>(n.parts.size());
            for (int i = 0; i < count; ++i) {
                const int x0 = a.x + a.w * i / count, x1 = a.x + a.w * (i + 1) / count;
                const bool current = i == n.value;
                const auto look =
                    part(current ? "tab_current" : "tab", current ? state : control_state::normal);
                const render::rect tab{x0, a.y, x1 - x0 - (i + 1 < count ? 2 : 0), a.h};
                draw_box(r, look, tab);
                const auto words =
                    cut_to(r, font, n.parts[static_cast<std::size_t>(i)], tab.w - pad);
                const int wx = tab.x + (tab.w - r.text_width(font, words)) / 2;
                put(r, font, wx, ty, words, look);
                // (The tab on show is underlined, whatever its colours.)
                if (current)
                    r.fill_rect({}, pen_of(look.text.value_or(15)),
                                {wx, a.y + a.h - 3, r.text_width(font, words), 2});
            }
            break;
        }
        default:
            break;
        }
        // The focus has a mark of its own shape at the left, as well as its colours.
        if (focusable_kind && c.id == focus_) {
            const auto look = part("default", control_state::focused);
            if (look.mark && *look.mark >= 0)
                draw_head(r, a.x + 3, a.y + a.h / 2, std::min(6, a.h / 3), true, *look.mark);
        }
    }
    for (const auto& s : scrollers_)
        if (s.bar_w) {
            const auto look = skin.look("scroll_bar", {}, control_state::normal);
            if (look.mark.value_or(250) >= 0)
                bar_of(s).draw(r, {look.mark.value_or(250), look.fill.value_or(247)});
        }
    // The tip, under its control or over it, kept in the page.
    if (const auto id = tip_of(); !id.empty()) {
        const auto* c = find(id);
        const auto look = skin.look("tip", {}, control_state::normal);
        const auto& words = c->enabled ? c->node->options.tip : c->why;
        const auto lines = wrap_text(r, font, words, whole_.w / 2);
        int wide = 0;
        for (const auto& line : lines)
            wide = std::max(wide, r.text_width(font, line));
        const int high = static_cast<int>(lines.size()) * text + pad;
        render::rect box{c->area.x + 2 * pad, c->area.y + c->area.h + 1, wide + 2 * pad, high};
        if (box.y + box.h > whole_.y + whole_.h)
            box.y = c->area.y - box.h - 1;
        box.x = std::clamp(box.x, whole_.x, std::max(whole_.x, whole_.x + whole_.w - box.w));
        draw_box(r, look, box);
        int y = box.y + pad / 2;
        for (const auto& line : lines) {
            put(r, font, box.x + pad, y, line, look);
            y += text;
        }
    }
}

} // namespace starspeed::games::ui
