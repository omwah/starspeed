#include "games/common/screens/trade_page.h"

#include "games/common/audio/cue_names.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

namespace {

// TEMPORARY: the values fixed in code before the layout record, for the comparison test.
constexpr int screen_w = 320, screen_h = 200;
constexpr int list_rows = 6;
constexpr int text_colour = 2, bar_colour = 4, shadow_colour = 8, button_text_colour = 15;
constexpr int box_colour = 0xc, box_alternate_colour = 0xbe; ///< the mark on the resting row, and the colour it blinks to

/// TEMPORARY: the view of the screen before the layout record.
render::view old_whole_screen() {
    render::view v;
    v.origin_x = 0, v.origin_y = 0, v.max_x = screen_w - 1, v.max_y = screen_h - 1;
    return v;
}

/// The whole of a space, as a view.
render::view whole_screen(const core::layout_space& space) {
    render::view v;
    v.origin_x = 0, v.origin_y = 0, v.max_x = space.width - 1, v.max_y = space.height - 1;
    return v;
}

/// A pen of a palette entry, replacing what is there.
render::pen pen_of(int colour) {
    return {static_cast<render::color_index>(colour), render::color_op::replace};
}

/// A piece of a picture (of either kind); what lies outside the picture is left clear.
content::image slice(const content::image& from, int x, int y, int w, int h) {
    content::image out;
    out.format = from.format;
    const auto bytes = static_cast<std::size_t>(from.bytes_per_pixel());
    out.width = std::max(w, 0), out.height = std::max(h, 0);
    out.pixels.assign(
        static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height) * bytes, 0);
    for (int j = 0; j < out.height; ++j)
        for (int i = 0; i < out.width; ++i) {
            const int sx = x + i, sy = y + j;
            if (sx >= 0 && sx < from.width && sy >= 0 && sy < from.height)
                for (std::size_t b = 0; b < bytes; ++b)
                    out.pixels[static_cast<std::size_t>(j * out.width + i) * bytes + b] =
                        from.pixels[static_cast<std::size_t>(sy * from.width + sx) * bytes + b];
        }
    return out;
}

/// A piece of a picture, cut by a rectangle.
content::image slice(const content::image& from, const render::rect& r) {
    return slice(from, r.x, r.y, r.w, r.h);
}

/// The original's formats take up to two numbers: "%d", "%2d", "%02d" among other words.
std::string fill_format(const std::string& pattern, int a, int b) {
    std::string out;
    int next = 0;
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        if (pattern[i] != '%') {
            out += pattern[i];
            continue;
        }
        ++i;
        bool zero = false;
        int width = 0;
        if (i < pattern.size() && pattern[i] == '0')
            zero = true, ++i;
        while (i < pattern.size() && pattern[i] >= '0' && pattern[i] <= '9')
            width = width * 10 + (pattern[i++] - '0');
        if (i >= pattern.size() || pattern[i] != 'd')
            break;
        std::string digits = std::to_string(next++ == 0 ? a : b);
        while (static_cast<int>(digits.size()) < width)
            digits.insert(digits.begin(), zero ? '0' : ' ');
        out += digits;
    }
    return out;
}

/// How far the value marker moves either way from its middle place (the rules' 13 places).
constexpr int marker_reach = 6;
/// The resources page's click areas before its lists' rows: its buttons.
constexpr int resource_buttons = 6;

} // namespace

trade_page::trade_page(assets a) : assets_(std::move(a)) {
    const auto& l = assets_.layout;
    const auto& sheet = *assets_.sheet;
    for (const auto& c : l.item_cuts)
        pictures_.push_back(slice(sheet, c));
    // The button (marked or not), the value marker and the lists' scroll bar are cut from the same sheet.
    button_ = slice(sheet, l.pieces.button);
    marked_button_ = slice(sheet, l.pieces.marked_button);
    if (l.pieces.blinked_button) {
        blinked_button_ = slice(sheet, *l.pieces.blinked_button);
    } else {
        // (the mark blinks as the lists' does: inside the button the one colour turns into the
        // other and back)
        blinked_button_ = marked_button_;
        const auto& area = l.pieces.blink_area;
        const auto from = static_cast<std::uint8_t>(l.colours.mark),
                   to = static_cast<std::uint8_t>(l.colours.mark_alternate);
        if (blinked_button_.format == content::pixel_format::indexed8)
            for (int y = std::max(area.y, 0); y < area.y + area.h && y < blinked_button_.height;
                 ++y)
                for (int x = std::max(area.x, 0); x < area.x + area.w && x < blinked_button_.width;
                     ++x) {
                    auto& p = blinked_button_
                                  .pixels[static_cast<std::size_t>(y * blinked_button_.width + x)];
                    if (p == from)
                        p = to;
                    else if (p == to)
                        p = from;
                }
    }
    marker_ = slice(sheet, l.pieces.marker);
    bar_ = slice(sheet, l.pieces.bar);

    // TEMPORARY: the pieces as cut before the layout record.
    old_button_ = slice(*assets_.sheet, 41, 63, 34, 18);
    old_marked_button_ = slice(*assets_.sheet, 41, 82, 34, 18);
    old_blinked_button_ = old_marked_button_;
    for (int y = 1; y < 16 && y < old_blinked_button_.height; ++y)
        for (int x = 1; x < 32 && x < old_blinked_button_.width; ++x) {
            auto& p = old_blinked_button_
                          .pixels[static_cast<std::size_t>(y * old_blinked_button_.width + x)];
            if (p == box_colour)
                p = box_alternate_colour;
            else if (p == box_alternate_colour)
                p = box_colour;
        }
    old_marker_ = slice(*assets_.sheet, 42, 53, 12, 7);
    old_bar_ = slice(*assets_.sheet, 78, 50, 9, 104);
}

std::vector<int> trade_page::left_items(const trade::session& s) {
    std::vector<int> out;
    for (int i = 0; i < trade::fuel_item; ++i)
        if (s.species_buys(i) && s.available(i) != 0)
            out.push_back(i);
    return out;
}

std::vector<int> trade_page::right_items(const trade::session& s) {
    std::vector<int> out;
    for (int i = 0; i <= trade::fuel_item; ++i)
        if (s.species_sells(i))
            out.push_back(i);
    return out;
}

void trade_page::draw_lists(render::renderer& r, const state& s) const {
    const auto& l = assets_.layout;
    const auto v = whole_screen(l.space);
    const auto clear = pen_of(l.colours.background);
    // The scroll bar: filled from its top for the part of the list that is shown or above it.
    auto bar = [&](const trade_page_layout::list_column& column, int count, int offset) {
        const auto& in = column.scroll;
        int height = std::max(count - offset - l.list_rows, 0);
        height = count == 0
                     ? in.h
                     : static_cast<int>(static_cast<std::int16_t>(height * -in.h) / count) + in.h;
        r.fill_rect(v, pen_of(l.colours.scroll_bar), {in.x, in.y, in.w, height});
        r.fill_rect(v, clear, {in.x, height + in.y, in.w, in.h - height});
    };
    auto put_text = [&](int x, int y, const std::string& text) {
        render::text_style st;
        st.fg = static_cast<render::color_index>(l.colours.text);
        r.draw_text(v, assets_.label_font, st, x, y, text);
    };
    const auto picture = [&](int item) -> const content::image& {
        return pictures_[static_cast<std::size_t>(l.item_picture[static_cast<std::size_t>(item)])];
    };
    const auto left = left_items(*s.session);
    r.fill_rect(v, clear, l.left_list.clear);
    bar(l.left_list, static_cast<int>(left.size()), s.left_offset);
    int shown = 0;
    for (std::size_t i = static_cast<std::size_t>(std::max(s.left_offset, 0));
         i < left.size() && shown < l.list_rows &&
         static_cast<std::size_t>(shown) < l.left_slots.size();
         ++i, ++shown) {
        const int item = left[i];
        const auto& slot = l.left_slots[static_cast<std::size_t>(shown)];
        r.draw_sprite(v, slot.x0, slot.y0, picture(item));
        put_text(
            slot.x0 + l.list_text.x, slot.y0 + l.list_text.y,
            fill_format(assets_.count_format, s.session->available(item),
                        static_cast<std::int8_t>(s.session->prices().buys[static_cast<std::size_t>(
                            item)]))); // (the original shows a price as a signed byte)
    }
    const auto right = right_items(*s.session);
    r.fill_rect(v, clear, l.right_list.clear);
    bar(l.right_list, static_cast<int>(right.size()), s.right_offset);
    shown = 0;
    for (std::size_t i = static_cast<std::size_t>(std::max(s.right_offset, 0));
         i < right.size() && shown < l.list_rows &&
         static_cast<std::size_t>(shown) < l.right_slots.size();
         ++i, ++shown) {
        const int item = right[i];
        const auto& slot = l.right_slots[static_cast<std::size_t>(shown)];
        r.draw_sprite(v, slot.x0, slot.y0, picture(item));
        put_text(slot.x0 + l.list_text.x, slot.y0 + l.list_text.y,
                 fill_format(assets_.price_format,
                             static_cast<std::int8_t>(
                                 s.session->prices().sells[static_cast<std::size_t>(item)]),
                             0));
    }
}

void trade_page::draw_value_bar(render::renderer& r, const state& s, trade::category c) const {
    const auto& l = assets_.layout;
    const auto& bar = l.value_bar;
    const auto v = whole_screen(l.space);
    const int offered = s.session->offered_value(c), requested = s.session->requested_value(c);
    const int diff = std::clamp(requested - offered, -marker_reach, marker_reach);
    const auto line = pen_of(l.colours.text);
    const auto& f = bar.frame;
    r.fill_rect(v, pen_of(l.colours.background), bar.clear);
    r.line(v, line, f.x0, f.y0, f.x1, f.y0);
    r.line(v, line, f.x0, f.y1, f.x1, f.y1);
    r.line(v, line, f.x0, f.y0, f.x0, f.y1);
    r.line(v, line, f.x1, f.y0, f.x1, f.y1);
    const int at = bar.marker_places[static_cast<std::size_t>(diff + marker_reach)];
    r.draw_sprite(v, at, bar.marker_y, marker_);
    const auto light = [&](int colour, int x) {
        r.fill_rect(v, pen_of(colour), {x + bar.light.x, bar.light.y, bar.light.w, bar.light.h});
    };
    if (requested == 0 && offered == 0)
        light(l.colours.background, at);
    else if (diff == 0)
        light(l.colours.value_even, bar.marker_places[marker_reach]);
    // (the original compares the two totals as unsigned words, so a negative one counts as a large
    // one)
    const auto o16 = static_cast<std::uint16_t>(offered),
               r16 = static_cast<std::uint16_t>(requested);
    if (o16 < r16)
        light(l.colours.value_short, at);
    if (r16 < o16)
        light(l.colours.value_over, at);
}

void trade_page::draw_table(render::renderer& r, const state& s) const {
    const auto& l = assets_.layout;
    const auto v = whole_screen(l.space);
    const auto c = trade::category::components;
    auto put = [&](const std::vector<place>& slots, const std::vector<int>& items) {
        for (std::size_t i = 0; i < items.size() && i < slots.size(); ++i)
            r.draw_sprite(v, slots[i].x, slots[i].y,
                          pictures_[static_cast<std::size_t>(
                              l.item_picture[static_cast<std::size_t>(items[i])])]);
    };
    put(l.offer_slots, s.session->offered(c));
    put(l.request_slots, s.session->requested(c));
    const auto& t = l.table_line;
    r.line(v, pen_of(l.colours.text), t.x0, t.y0, t.x1, t.y1);
}

void trade_page::draw_mark(render::renderer& r, const cut& at, bool alternate) const {
    const auto& l = assets_.layout;
    const auto v = whole_screen(l.space);
    const auto box = pen_of(alternate ? l.colours.mark_alternate : l.colours.mark);
    const int x0 = at.x0 + l.mark.x0, y0 = at.y0 + l.mark.y0, x1 = at.x0 + l.mark.x1,
              y1 = at.y0 + l.mark.y1;
    r.line(v, box, x0, y0, x0, y1);
    r.line(v, box, x0, y1, x1, y1);
    r.line(v, box, x1, y1, x1, y0);
    r.line(v, box, x1, y0, x0, y0);
}

void trade_page::draw_caption(render::renderer& r, const std::string& caption) const {
    if (caption.empty())
        return;
    const auto& l = assets_.layout;
    render::text_style st;
    st.fg = static_cast<render::color_index>(l.colours.text);
    r.draw_text(whole_screen(l.space), assets_.label_font, st,
                l.caption.x + (l.caption.width - r.text_width(assets_.label_font, caption)) / 2,
                l.caption.y, caption);
}

void trade_page::draw_button(render::renderer& r, const button& b, const content::image& picture,
                             const std::string& words) const {
    const auto& l = assets_.layout;
    const auto v = whole_screen(l.space);
    const auto& f = l.face;
    r.draw_sprite(v, b.area.x0 + f.picture.x, b.area.y0 + f.picture.y, picture);
    render::text_style st;
    st.fg = static_cast<render::color_index>(l.colours.shadow);
    r.draw_text(v, assets_.button_font, st, b.area.x0 + f.words.x + f.shadow.x,
                b.area.y0 + f.words.y + f.shadow.y, words);
    st.fg = static_cast<render::color_index>(l.colours.button_text);
    r.draw_text(v, assets_.button_font, st, b.area.x0 + f.words.x, b.area.y0 + f.words.y, words);
}

void trade_page::draw_resources(render::renderer& r, const state& s) const {
    const auto& l = assets_.layout;
    const auto& page = l.resources;
    const auto v = whole_screen(l.space);
    const auto black = pen_of(l.colours.background);
    const auto line = pen_of(l.colours.text);
    r.fill_rect(v, black, page.clear);
    r.fill_rect(v, pen_of(l.colours.panel), page.panel); // (the panel under the buttons, cleared)
    for (std::size_t i = 0; i < 4 && i < l.buttons.size() && i < assets_.resource_labels.size();
         ++i)
        draw_button(r, l.buttons[i], static_cast<int>(i) == s.selected_button ? marked(s) : button_,
                    assets_.resource_labels[i]);
    render::text_style ts;
    ts.fg = static_cast<render::color_index>(l.colours.text);
    r.draw_text(v, assets_.label_font, ts, page.title.x, page.title.y, assets_.resource_title);
    r.draw_text(v, assets_.label_font, ts, page.species.x, page.species.y, s.species_name);
    for (const auto& ln : page.lines)
        r.line(v, line, ln.x0, ln.y0, ln.x1, ln.y1);
    const auto picture = [&](int index) -> const content::image& {
        return pictures_[static_cast<std::size_t>(index)];
    };
    r.fill_rect(v, black, page.left_clear);
    std::size_t n = 0;
    for (int item = trade::first_resource; item < trade::item_count; ++item) {
        const int have = s.session->available(item);
        if (have == 0 || n >= page.left_slots.size())
            continue;
        const auto& at = page.left_slots[n++];
        r.draw_sprite(v, at.x, at.y, picture(l.item_picture[static_cast<std::size_t>(item)]));
        render::text_style t;
        t.fg = static_cast<render::color_index>(l.colours.text);
        r.draw_text(
            v, assets_.label_font, t, at.x + page.text.x, at.y + page.text.y,
            fill_format(assets_.resource_count_format, have,
                        static_cast<std::int8_t>(s.session->prices().buys[static_cast<std::size_t>(
                            item)]))); // (the original shows a price as a signed byte)
    }
    r.fill_rect(v, black, page.right_clear);
    n = 0;
    for (int item = trade::first_resource; item < trade::item_count; ++item) {
        const int price =
            static_cast<std::int8_t>(s.session->prices().sells[static_cast<std::size_t>(
                item)]); // (a signed byte; only a positive one is on the page)
        if (price <= 0 || n >= page.right_slots.size())
            continue;
        const auto& at = page.right_slots[n++];
        r.draw_sprite(v, at.x, at.y, picture(l.item_picture[static_cast<std::size_t>(item)]));
        render::text_style t;
        t.fg = static_cast<render::color_index>(l.colours.text);
        r.draw_text(v, assets_.label_font, t, at.x + page.text.x, at.y + page.text.y,
                    std::to_string(price));
    }
    draw_value_bar(r, s, trade::category::resources);
    const auto table = [&](const std::vector<place>& slots, const std::vector<int>& items) {
        for (std::size_t i = 0; i < items.size() && i < slots.size(); ++i)
            r.draw_sprite(v, slots[i].x, slots[i].y,
                          picture(l.item_picture[static_cast<std::size_t>(items[i])]));
    };
    table(page.offer_slots, s.session->offered(trade::category::resources));
    table(page.request_slots, s.session->requested(trade::category::resources));
    // The mark on the entry the pointer (or the keys) rests on, at its click area, and the name of
    // what is there.
    for (const int area :
         {s.hovered_left >= 0 && s.hovered_left < page.rows ? resource_buttons + s.hovered_left
                                                            : -1,
          s.hovered_right >= 0 && s.hovered_right < page.rows
              ? resource_buttons + page.rows + s.hovered_right
              : -1})
        if (area >= 0 && static_cast<std::size_t>(area) < page.hits.size())
            draw_mark(r, page.hits[static_cast<std::size_t>(area)].area, s.box_alternate);
    if (s.hovered_left >= 0 || s.hovered_right >= 0)
        draw_caption(r, s.caption);
}

void trade_page::draw_values(render::renderer& r, const state& s) const {
    const auto& l = assets_.layout;
    const auto& view = l.values;
    const auto v = whole_screen(l.space);
    const auto black = pen_of(l.colours.background);
    const auto line = pen_of(l.colours.text);
    const bool resources = s.values->of_resources;
    r.fill_rect(v, black, view.name_clear); // (the name under the bar goes: the pointer is on none)
    r.fill_rect(v, black, view.clear);
    for (const auto& ln : view.lines)
        r.line(v, line, ln.x0, ln.y0, ln.x1, ln.y1);
    r.fill_rect(v, pen_of(l.colours.panel), view.panel);
    for (int i = 0; i < 3 && static_cast<std::size_t>(i) < l.buttons.size(); ++i) {
        const int word = resources && i == 2 ? 3 : i;
        // (the first button is marked when the view comes up)
        draw_button(r, l.buttons[static_cast<std::size_t>(i)],
                    i == std::max(s.selected_button, 0) ? marked(s) : button_,
                    assets_.value_labels[static_cast<std::size_t>(word)]);
    }
    // The inner part.
    r.fill_rect(v, black, view.inner_clear);
    for (const auto& ln : view.inner_lines)
        r.line(v, line, ln.x0, ln.y0, ln.x1, ln.y1);
    render::text_style t;
    t.fg = static_cast<render::color_index>(l.colours.text);
    const auto centred = [&](const trade_page_layout::centred& at, const std::string& text) {
        r.draw_text(v, assets_.label_font, t,
                    at.x + (at.width - r.text_width(assets_.label_font, text)) / 2, at.y, text);
    };
    centred(view.heading, s.values->species_name + (resources ? assets_.value_resource_words
                                                              : assets_.value_trade_words));
    if (!resources)
        centred(view.other, assets_.value_other);
    centred(view.valued, assets_.value_valued);
    centred(view.offered, assets_.value_offered);
    const auto& prices = *s.values->prices;
    std::size_t valued = 0, offered = 0;
    const auto put = [&](const place& at, int item, int number) {
        r.draw_sprite(
            v, at.x + view.picture.x, at.y + view.picture.y,
            pictures_[static_cast<std::size_t>(l.item_picture[static_cast<std::size_t>(item)])]);
        r.draw_text(v, assets_.label_font, t, at.x + view.number.x, at.y + view.number.y,
                    std::to_string(number));
    };
    const auto& valued_slots = resources ? view.resource_valued : view.component_valued;
    const auto& offered_slots = resources ? view.resource_offered : view.component_offered;
    const int first = resources ? trade::first_resource : 0,
              last = resources ? trade::item_count : trade::fuel_item;
    for (int item = first; item < last; ++item) {
        const int pays = prices.buys[static_cast<std::size_t>(item)],
                  asks = prices.sells[static_cast<std::size_t>(item)];
        if (resources ? pays != 0 : pays > 1) {
            if (valued < valued_slots.size())
                put(valued_slots[valued++], item, pays);
        }
        if (resources ? asks != 0 : asks > 0) {
            if (offered < offered_slots.size())
                put(offered_slots[offered++], item, asks);
        }
    }
}

void trade_page::draw(render::renderer& r, const state& s) const {
    const auto& l = assets_.layout;
    const auto v = whole_screen(l.space);
    if (s.values) {
        state under = s;
        under.values.reset();
        draw(r, under);
        draw_values(r, s);
        return;
    }
    if (s.resources) {
        state under = s;
        under.resources = false;
        draw(r, under);
        draw_resources(r, s);
        return;
    }
    r.clear(0, static_cast<render::color_index>(l.colours.background));
    r.draw_sprite(v, l.backdrop_at.x, l.backdrop_at.y, *assets_.backdrop);
    // The buttons: a grey one each (the marked one red), the words beside.
    const int mode = s.deals_in_resources ? 1 : 0;
    const int count = s.deals_in_resources ? 6 : 5;
    for (int i = 0; i < count && i < static_cast<int>(l.buttons.size()); ++i)
        draw_button(r, l.buttons[static_cast<std::size_t>(i)],
                    i == s.selected_button ? marked(s) : button_,
                    assets_.labels[static_cast<std::size_t>(mode * 6 + i)]);
    r.draw_sprite(v, l.left_list.bar_at.x, l.left_list.bar_at.y, bar_);
    r.draw_sprite(v, l.right_list.bar_at.x, l.right_list.bar_at.y, bar_);
    render::text_style st;
    st.fg = static_cast<render::color_index>(l.colours.text);
    r.draw_text(v, assets_.label_font, st, l.title.x, l.title.y, assets_.title);
    r.draw_text(v, assets_.label_font, st, l.species.x, l.species.y, s.species_name);
    const auto line = pen_of(l.colours.text);
    for (const auto& ln : l.heading_lines)
        r.line(v, line, ln.x0, ln.y0, ln.x1, ln.y1);
    draw_lists(r, s);
    draw_value_bar(r, s, trade::category::components);
    draw_table(r, s);
    // The mark on the row the pointer (or the keys) rests on, and the name of what is there.
    if (s.hovered_left >= 0 && s.hovered_left < l.list_rows &&
        static_cast<std::size_t>(s.hovered_left) < l.left_slots.size())
        draw_mark(r, l.left_slots[static_cast<std::size_t>(s.hovered_left)], s.box_alternate);
    if (s.hovered_right >= 0 && s.hovered_right < l.list_rows &&
        static_cast<std::size_t>(s.hovered_right) < l.right_slots.size())
        draw_mark(r, l.right_slots[static_cast<std::size_t>(s.hovered_right)], s.box_alternate);
    draw_caption(r, s.caption);
}

// TEMPORARY: the drawing before the layout record, for the comparison test.
void trade_page::old_draw_lists(render::renderer& r, const state& s) const {
    const auto v = old_whole_screen();
    const render::pen replace0{0, render::color_op::replace};
    auto bar = [&](int x, int count, int offset) {
        int height = std::max(count - offset - list_rows, 0);
        height = count == 0 ? 0x5a : static_cast<int>(static_cast<std::int16_t>(height * -0x5a) / count) + 0x5a;
        r.fill_rect(v, {bar_colour, render::color_op::replace}, {x, 0x12, 5, height});
        r.fill_rect(v, replace0, {x, height + 0x12, 5, 0x5a - height});
    };
    auto put_text = [&](int x, int y, const std::string& text) {
        render::text_style st;
        st.fg = text_colour;
        r.draw_text(v, assets_.label_font, st, x, y, text);
    };
    const auto left = left_items(*s.session);
    r.fill_rect(v, replace0, {0, 10, 0x36, 0x6a});
    bar(0x37, static_cast<int>(left.size()), s.left_offset);
    int shown = 0;
    for (std::size_t i = static_cast<std::size_t>(std::max(s.left_offset, 0)); i < left.size() && shown < list_rows; ++i, ++shown) {
        const int item = left[i];
        const auto& slot = assets_.layout.left_slots[static_cast<std::size_t>(shown)];
        r.draw_sprite(v, slot.x0, slot.y0,
                      pictures_[static_cast<std::size_t>(
                          assets_.layout.item_picture[static_cast<std::size_t>(item)])]);
        put_text(slot.x0 + 0x17, slot.y0 + 5,
                 fill_format(assets_.count_format, s.session->available(item), static_cast<std::int8_t>(s.session->prices().buys[static_cast<std::size_t>(item)])));   // (the original shows a price as a signed byte)
    }
    const auto right = right_items(*s.session);
    r.fill_rect(v, replace0, {0x101, 10, 0x31, 0x69});
    bar(0xfb, static_cast<int>(right.size()), s.right_offset);
    shown = 0;
    for (std::size_t i = static_cast<std::size_t>(std::max(s.right_offset, 0)); i < right.size() && shown < list_rows; ++i, ++shown) {
        const int item = right[i];
        const auto& slot = assets_.layout.right_slots[static_cast<std::size_t>(shown)];
        r.draw_sprite(v, slot.x0, slot.y0,
                      pictures_[static_cast<std::size_t>(
                          assets_.layout.item_picture[static_cast<std::size_t>(item)])]);
        put_text(slot.x0 + 0x17, slot.y0 + 5, fill_format(assets_.price_format, static_cast<std::int8_t>(s.session->prices().sells[static_cast<std::size_t>(item)]), 0));
    }
}

void trade_page::old_draw_value_bar(render::renderer& r, const state& s, trade::category c) const {
    const auto v = old_whole_screen();
    const int offered = s.session->offered_value(c), requested = s.session->requested_value(c);
    const int diff = std::clamp(requested - offered, -6, 6);
    const render::pen line{text_colour, render::color_op::replace};
    r.fill_rect(v, {0, render::color_op::replace}, {1, 0x74, 0x133, 8});
    r.line(v, line, 10, 0x75, 300, 0x75);
    r.line(v, line, 10, 0x7b, 300, 0x7b);
    r.line(v, line, 10, 0x75, 10, 0x7b);
    r.line(v, line, 300, 0x75, 300, 0x7b);
    const int at = assets_.layout.value_bar.marker_places[static_cast<std::size_t>(diff + 6)];
    r.draw_sprite(v, at, 0x75, old_marker_);
    int colour = -1, where = at;
    if (requested == 0 && offered == 0) {
        colour = 0;
    } else if (diff == 0) {
        colour = 0xe;
        where = assets_.layout.value_bar.marker_places[6];
    }
    if (colour >= 0)
        r.fill_rect(v, {static_cast<render::color_index>(colour), render::color_op::replace}, {where + 2, 0x77, 9, 3});
    // (the original compares the two totals as unsigned words, so a negative one counts as a large one)
    const auto o16 = static_cast<std::uint16_t>(offered), r16 = static_cast<std::uint16_t>(requested);
    if (o16 < r16)
        r.fill_rect(v, {4, render::color_op::replace}, {at + 2, 0x77, 9, 3});
    if (r16 < o16)
        r.fill_rect(v, {2, render::color_op::replace}, {at + 2, 0x77, 9, 3});
}

void trade_page::old_draw_table(render::renderer& r, const state& s) const {
    const auto v = old_whole_screen();
    const auto c = trade::category::components;
    auto put = [&](const std::vector<place>& slots, const std::vector<int>& items) {
        for (std::size_t i = 0; i < items.size() && i < slots.size(); ++i)
            r.draw_sprite(v, slots[i].x, slots[i].y,
                          pictures_[static_cast<std::size_t>(
                              assets_.layout.item_picture[static_cast<std::size_t>(items[i])])]);
    };
    put(assets_.layout.offer_slots, s.session->offered(c));
    put(assets_.layout.request_slots, s.session->requested(c));
    r.line(v, {text_colour, render::color_op::replace}, 0x9c, 0xb, 0x9c, 0x72);
}

void trade_page::old_draw_mark(render::renderer& r, const cut& at, bool alternate) const {
    const auto v = old_whole_screen();
    const render::pen box{static_cast<std::uint8_t>(alternate ? box_alternate_colour : box_colour), render::color_op::replace};
    const int x0 = at.x0 - 1, y0 = at.y0 - 1, x1 = at.x0 + 0x13, y1 = at.y0 + 0x10;
    r.line(v, box, x0, y0, x0, y1);
    r.line(v, box, x0, y1, x1, y1);
    r.line(v, box, x1, y1, x1, y0);
    r.line(v, box, x1, y0, x0, y0);
}

void trade_page::old_draw_caption(render::renderer& r, const std::string& caption) const {
    if (caption.empty())
        return;
    render::text_style st;
    st.fg = text_colour;
    r.draw_text(old_whole_screen(), assets_.label_font, st,
                (0x13a - r.text_width(assets_.label_font, caption)) / 2, 0x7f, caption);
}

void trade_page::old_draw_resources(render::renderer& r, const state& s) const {
    const auto v = old_whole_screen();
    const render::pen black{0, render::color_op::replace};
    const render::pen line{text_colour, render::color_op::replace};
    r.fill_rect(v, black, {1, 1, 0x130, 0x82});
    r.fill_rect(v, {0x16, render::color_op::replace}, {1, 0x8c, 0x13a, 0x3a}); // (the panel under the buttons, cleared)
    for (std::size_t i = 0;
         i < 4 && i < assets_.layout.buttons.size() && i < assets_.resource_labels.size(); ++i) {
        const auto& b = assets_.layout.buttons[i];
        r.draw_sprite(v, b.area.x0 - 1, b.area.y0 - 1,
                      static_cast<int>(i) == s.selected_button ? old_marked(s) : old_button_);
        render::text_style st;
        st.fg = shadow_colour;
        r.draw_text(v, assets_.button_font, st, b.area.x0 + 0x24 + 1, b.area.y0 + 4 + 1, assets_.resource_labels[i]);
        st.fg = button_text_colour;
        r.draw_text(v, assets_.button_font, st, b.area.x0 + 0x24, b.area.y0 + 4, assets_.resource_labels[i]);
    }
    render::text_style ts;
    ts.fg = text_colour;
    r.draw_text(v, assets_.label_font, ts, 2, 2, assets_.resource_title);
    r.draw_text(v, assets_.label_font, ts, 0xfa, 2, s.species_name);
    r.line(v, line, 2, 9, 0x3c, 9);
    r.line(v, line, 0xfa, 9, 0x130, 9);
    r.line(v, line, 0x3c, 0xb, 0x3c, 0x72);
    r.line(v, line, 0xfa, 0xb, 0xfa, 0x72);
    r.line(v, line, 0x9c, 0xb, 0x9c, 0x72);
    const auto picture = [&](int index) -> const content::image& { return pictures_[static_cast<std::size_t>(index)]; };
    r.fill_rect(v, black, {0, 10, 0x36, 0x6a});
    std::size_t n = 0;
    for (int item = trade::first_resource; item < trade::item_count; ++item) {
        const int have = s.session->available(item);
        if (have == 0 || n >= assets_.layout.resources.left_slots.size())
            continue;
        const auto& at = assets_.layout.resources.left_slots[n++];
        r.draw_sprite(v, at.x, at.y,
                      picture(assets_.layout.item_picture[static_cast<std::size_t>(item)]));
        render::text_style t;
        t.fg = text_colour;
        r.draw_text(v, assets_.label_font, t, at.x + 0x18, at.y + 6,
                    fill_format(assets_.resource_count_format, have, static_cast<std::int8_t>(s.session->prices().buys[static_cast<std::size_t>(item)])));   // (the original shows a price as a signed byte)
    }
    r.fill_rect(v, black, {0x101, 10, 0x31, 0x69});
    n = 0;
    for (int item = trade::first_resource; item < trade::item_count; ++item) {
        const int price = static_cast<std::int8_t>(s.session->prices().sells[static_cast<std::size_t>(item)]);   // (a signed byte; only a positive one is on the page)
        if (price <= 0 || n >= assets_.layout.resources.right_slots.size())
            continue;
        const auto& at = assets_.layout.resources.right_slots[n++];
        r.draw_sprite(v, at.x, at.y,
                      picture(assets_.layout.item_picture[static_cast<std::size_t>(item)]));
        render::text_style t;
        t.fg = text_colour;
        r.draw_text(v, assets_.label_font, t, at.x + 0x18, at.y + 6, std::to_string(price));
    }
    old_draw_value_bar(r, s, trade::category::resources);
    const auto table = [&](const std::vector<place>& slots, const std::vector<int>& items) {
        for (std::size_t i = 0; i < items.size() && i < slots.size(); ++i)
            r.draw_sprite(v, slots[i].x, slots[i].y,
                          picture(assets_.layout.item_picture[static_cast<std::size_t>(items[i])]));
    };
    table(assets_.layout.resources.offer_slots, s.session->offered(trade::category::resources));
    table(assets_.layout.resources.request_slots, s.session->requested(trade::category::resources));
    // The mark on the entry the pointer (or the keys) rests on, at its click area, and the name of what is there.
    for (const int area : {s.hovered_left >= 0 && s.hovered_left < 4 ? 6 + s.hovered_left : -1,
                           s.hovered_right >= 0 && s.hovered_right < 4 ? 10 + s.hovered_right : -1})
        if (area >= 0 && static_cast<std::size_t>(area) < assets_.layout.resources.hits.size())
            old_draw_mark(r, assets_.layout.resources.hits[static_cast<std::size_t>(area)].area,
                          s.box_alternate);
    if (s.hovered_left >= 0 || s.hovered_right >= 0)
        old_draw_caption(r, s.caption);
}

void trade_page::old_draw_values(render::renderer& r, const state& s) const {
    const auto v = old_whole_screen();
    const render::pen black{0, render::color_op::replace};
    const render::pen line{text_colour, render::color_op::replace};
    const bool resources = s.values->of_resources;
    r.fill_rect(v, black, {0x73, 0x7f, 0xbe, 5}); // (the name under the bar goes: the pointer is on none)
    r.fill_rect(v, black, {0x41, 0xb, 0xb5, 0x68});
    r.line(v, line, 0x41, 0xb, 0xf5, 0xb);
    r.line(v, line, 0xf5, 0xb, 0xf5, 0x72);
    r.line(v, line, 0xf5, 0x72, 0x41, 0x72);
    r.line(v, line, 0x41, 0x72, 0x41, 0xb);
    r.line(v, line, 0x9c, 0x18, 0x9c, 0x6d);
    r.fill_rect(v, {0x16, render::color_op::replace}, {1, 0x8c, 0x13a, 0x3a});
    for (int i = 0; i < 3 && static_cast<std::size_t>(i) < assets_.layout.buttons.size(); ++i) {
        const auto& b = assets_.layout.buttons[static_cast<std::size_t>(i)];
        // (the first button is marked when the view comes up)
        r.draw_sprite(v, b.area.x0 - 1, b.area.y0 - 1,
                      i == std::max(s.selected_button, 0) ? old_marked(s) : old_button_);
        const int word = resources && i == 2 ? 3 : i;
        const auto& label = assets_.value_labels[static_cast<std::size_t>(word)];
        render::text_style st;
        st.fg = shadow_colour;
        r.draw_text(v, assets_.button_font, st, b.area.x0 + 0x24 + 1, b.area.y0 + 4 + 1, label);
        st.fg = button_text_colour;
        r.draw_text(v, assets_.button_font, st, b.area.x0 + 0x24, b.area.y0 + 4, label);
    }
    // 2ebc: the inner part
    r.fill_rect(v, black, {0x42, 0xc, 0xb2, 0x65});
    r.line(v, line, 0x9c, 0x18, 0x9c, 100);
    r.line(v, line, 0x46, 0x20, 0xf0, 0x20);
    render::text_style t;
    t.fg = text_colour;
    const auto centred = [&](int x, int y, int width, const std::string& text) {
        r.draw_text(v, assets_.label_font, t, x + (width - r.text_width(assets_.label_font, text)) / 2, y, text);
    };
    centred(0x42, 0xf, 0xb2, s.values->species_name + (resources ? assets_.value_resource_words : assets_.value_trade_words));
    if (!resources)
        centred(0x41, 0x6b, 0xb4, assets_.value_other);
    centred(0x41, 0x1a, 0x5c, assets_.value_valued);
    centred(0x9d, 0x1a, 0x5c, assets_.value_offered);
    const auto& prices = *s.values->prices;
    std::size_t valued = 0, offered = 0;
    const auto put = [&](const place& at, int item, int number) {
        r.draw_sprite(v, at.x, at.y + 4,
                      pictures_[static_cast<std::size_t>(
                          assets_.layout.item_picture[static_cast<std::size_t>(item)])]);
        r.draw_text(v, assets_.label_font, t, at.x + 0x16, at.y + 10, std::to_string(number));
    };
    const auto& valued_slots =
        resources ? assets_.layout.values.resource_valued : assets_.layout.resources.offer_slots;
    const auto& offered_slots =
        resources ? assets_.layout.values.resource_offered : assets_.layout.resources.request_slots;
    const int first = resources ? trade::first_resource : 0, last = resources ? trade::item_count : trade::fuel_item;
    for (int item = first; item < last; ++item) {
        const int pays = prices.buys[static_cast<std::size_t>(item)], asks = prices.sells[static_cast<std::size_t>(item)];
        if (resources ? pays != 0 : pays > 1) {
            if (valued < valued_slots.size())
                put(valued_slots[valued++], item, pays);
        }
        if (resources ? asks != 0 : asks > 0) {
            if (offered < offered_slots.size())
                put(offered_slots[offered++], item, asks);
        }
    }
}

void trade_page::old_draw(render::renderer& r, const state& s) const {
    const auto v = old_whole_screen();
    if (s.values) {
        state under = s;
        under.values.reset();
        old_draw(r, under);
        old_draw_values(r, s);
        return;
    }
    if (s.resources) {
        state under = s;
        under.resources = false;
        old_draw(r, under);
        old_draw_resources(r, s);
        return;
    }
    r.clear(0, 0);
    r.draw_sprite(v, 0, 0, *assets_.backdrop);
    // The buttons: a grey one each (the marked one red), the words beside.
    const int mode = s.deals_in_resources ? 1 : 0;
    const int count = s.deals_in_resources ? 6 : 5;
    for (int i = 0; i < count && i < static_cast<int>(assets_.layout.buttons.size()); ++i) {
        const auto& b = assets_.layout.buttons[static_cast<std::size_t>(i)];
        r.draw_sprite(v, b.area.x0 - 1, b.area.y0 - 1,
                      i == s.selected_button ? old_marked(s) : old_button_);
        const auto& label = assets_.labels[static_cast<std::size_t>(mode * 6 + i)];
        render::text_style st;
        st.fg = shadow_colour;
        r.draw_text(v, assets_.button_font, st, b.area.x0 + 0x24 + 1, b.area.y0 + 4 + 1, label);
        st.fg = button_text_colour;
        r.draw_text(v, assets_.button_font, st, b.area.x0 + 0x24, b.area.y0 + 4, label);
    }
    r.draw_sprite(v, 0x35, 0xb, old_bar_);
    r.draw_sprite(v, 0xf9, 0xb, old_bar_);
    render::text_style st;
    st.fg = text_colour;
    r.draw_text(v, assets_.label_font, st, 2, 2, assets_.title);
    r.draw_text(v, assets_.label_font, st, 0xfa, 2, s.species_name);
    const render::pen line{text_colour, render::color_op::replace};
    r.line(v, line, 2, 9, 0x3c, 9);
    r.line(v, line, 0xfa, 9, 0x130, 9);
    old_draw_lists(r, s);
    old_draw_value_bar(r, s, trade::category::components);
    old_draw_table(r, s);
    // The mark on the row the pointer (or the keys) rests on, and the name of what is there.
    if (s.hovered_left >= 0 && s.hovered_left < list_rows)
        old_draw_mark(r, assets_.layout.left_slots[static_cast<std::size_t>(s.hovered_left)],
                      s.box_alternate);
    if (s.hovered_right >= 0 && s.hovered_right < list_rows)
        old_draw_mark(r, assets_.layout.right_slots[static_cast<std::size_t>(s.hovered_right)],
                      s.box_alternate);
    old_draw_caption(r, s.caption);
}

} // namespace starspeed::games::screens

namespace starspeed::games::screens {

original_trade_screen::original_trade_screen(std::shared_ptr<const trade_page> page, std::string species,
                                             const trade::price_row& prices, trade::ship_cargo& cargo,
                                             std::function<void(const trade::deal&)> on_deal,
                                             std::function<std::vector<known_species>()> known, int row,
                                             std::function<std::unique_ptr<ui::screen>()> engine)
    : page_(std::move(page)), species_(std::move(species)), cargo_(&cargo),
      session_(prices, cargo.goods, cargo.fuel), on_deal_(std::move(on_deal)), known_(std::move(known)), row_(row),
      engine_(std::move(engine)) {}

namespace {
bool deals_in_resources(const trade::price_row& p) {
    for (int i = trade::first_resource; i < trade::item_count; ++i)
        if (p.sells[static_cast<std::size_t>(i)] != 0 || p.buys[static_cast<std::size_t>(i)] != 0)
            return true;
    return false;
}
} // namespace

void original_trade_screen::keys_to_buttons() {
    on_buttons_ = mark_by_keys_ = true;
    keyed_ = false;
    marked_ = 0;
}

void original_trade_screen::keys_to_lists() {
    on_buttons_ = false;
    keyed_ = true;
    marked_ = -1;
    right_ = false;
    cursor_ = left_offset_; // (the top row shown of each list)
    other_cursor_ = right_offset_;
}

int original_trade_screen::buttons_shown() const {
    const bool resources_too = trade_page::trades_resources(session_.prices());
    return viewing_ ? 3 : resources_ ? 4 : resources_too ? 6 : 5;
}

ui::screen_action original_trade_screen::at_buttons(ui::screen_context& ctx) {
    using way = trade_page::way;
    mark_by_keys_ = true;
    for (const auto& [action, to] : {std::pair{"ui.up", way::up}, std::pair{"ui.down", way::down},
                                     std::pair{"ui.right", way::right}, std::pair{"ui.left", way::left}})
        if (ctx.input.pressed(action))
            marked_ = trade_page::button_toward(page_->data().layout.button_moves, buttons_shown(),
                                                std::max(marked_, 0), to);
    if (ctx.input.pressed("trade.choose"))
        return press(std::max(marked_, 0));
    return ui::screen_action::none();
}

void original_trade_screen::open_values(bool of_resources) {
    before_view_ = std::max(marked_, 0);
    marked_ = mark_by_keys_ ? 0 : -1; // (the view comes up with its first button marked)
    shown_ = known_ ? known_() : std::vector<known_species>{};
    std::erase_if(shown_, [&](const known_species& k) { return of_resources && !deals_in_resources(k.prices); });
    std::ranges::sort(shown_, {}, &known_species::row);
    std::size_t at = 0;
    for (std::size_t i = 0; i < shown_.size(); ++i)
        if (shown_[i].row == row_)
            at = i;
    if (shown_.empty())
        shown_.push_back({row_, species_, session_.prices()}), at = 0;
    viewing_ = at;
    values_of_resources_ = of_resources;
}

void original_trade_screen::walk_list(int by, int count) {
    if (cursor_ + by < 0 || cursor_ + by >= count)
        return;
    cursor_ += by;
    keyed_ = true;
    follow_cursor();
}

void original_trade_screen::follow_cursor() {
    auto& offset = right_ ? right_offset_ : left_offset_;
    if (cursor_ < offset)
        offset = cursor_;
    const int rows = page_->data().layout.list_rows;
    if (cursor_ >= offset + rows)
        offset = cursor_ - rows + 1;
}

void original_trade_screen::step_values(int by) {
    if (viewing_ && !shown_.empty())
        viewing_ = (*viewing_ + shown_.size() + static_cast<std::size_t>(by + static_cast<int>(shown_.size()))) % shown_.size();
}

int original_trade_screen::row_at(const std::vector<trade_page::cut>& slots, int x, int y) const {
    // (The original's tests are strict: the border pixels belong to no row.)
    const auto rows = static_cast<std::size_t>(std::max(page_->data().layout.list_rows, 0));
    for (std::size_t i = 0; i < slots.size() && i < rows; ++i)
        if (slots[i].x0 < x && x < slots[i].x1 && slots[i].y0 < y && y < slots[i].y1)
            return static_cast<int>(i);
    return -1;
}

int original_trade_screen::resource_row_at(const std::vector<trade_page::place>& slots, int x, int y) const {
    const auto& page = page_->data().layout.resources;
    const auto rows = static_cast<std::size_t>(std::max(page.rows, 0));
    for (std::size_t i = 0; i < slots.size() && i < rows; ++i)
        if (slots[i].x < x && x < slots[i].x + page.hit.x && slots[i].y < y &&
            y < slots[i].y + page.hit.y)
            return static_cast<int>(i);
    return -1;
}

// TEMPORARY: the hit tests before the layout record.
int original_trade_screen::old_row_at(const std::vector<trade_page::cut>& slots, int x,
                                      int y) const {
    for (std::size_t i = 0; i < slots.size() && i < 6; ++i)
        if (slots[i].x0 < x && x < slots[i].x1 && slots[i].y0 < y && y < slots[i].y1)
            return static_cast<int>(i);
    return -1;
}

int original_trade_screen::old_resource_row_at(const std::vector<trade_page::place>& slots, int x,
                                               int y) const {
    for (std::size_t i = 0; i < slots.size() && i < 4; ++i)
        if (slots[i].x < x && x < slots[i].x + 0x14 && slots[i].y < y && y < slots[i].y + 0x11)
            return static_cast<int>(i);
    return -1;
}

int original_trade_screen::button_at(int x, int y) const {
    return trade_page::button_hit(page_->data().layout.buttons,
                                  static_cast<std::size_t>(buttons_shown()), x, y);
}

ui::screen_action original_trade_screen::press(int button) {
    const auto kind = resources_ ? trade::category::resources : trade::category::components;
    if (viewing_) {
        if (button == 0)
            step_values(1);
        else if (button == 1)
            step_values(-1);
        else if (button == 2) {
            viewing_.reset();
            if (mark_by_keys_)
                marked_ = before_view_;
        }
        return ui::screen_action::none();
    }
    const bool resources_too = trade_page::trades_resources(session_.prices());
    if (resources_) {
        if (button == 2) {
            open_values(true);
            return ui::screen_action::none();
        }
        if (button == 3) { // back to the components
            resources_ = false;
            return ui::screen_action::none();
        }
    } else if (resources_too) {
        if (button == 2) { // to the resources: the keys start at its lists
            resources_ = true;
            if (mark_by_keys_)
                keys_to_lists();
            return ui::screen_action::none();
        }
        if (button == 5)
            return ui::screen_action::pop();
        if (button == 4) {
            open_values(false);
            return ui::screen_action::none();
        }
        if (button == 3 && engine_) {
            engine_open_ = true;
            return ui::screen_action::push(engine_());
        }
    } else if (button == 3) {
        open_values(false);
        return ui::screen_action::none();
    } else if (button == 2) {
        if (engine_) {
            engine_open_ = true;
            return ui::screen_action::push(engine_());
        }
        return ui::screen_action::none();
    }
    switch (button) {
    case 0: {
        const auto d = session_.accept(kind);
        if (d.accepted) {
            cargo_->goods = session_.committed();
            cargo_->fuel = session_.fuel_level();
            left_offset_ = right_offset_ = 0;
            if (on_deal_)
                on_deal_(d);
        }
        break;
    }
    case 1:
        session_.cancel(kind);
        left_offset_ = right_offset_ = 0; // (the lists come up from the top again)
        break;
    case 4:
        if (!resources_ && !resources_too)
            return ui::screen_action::pop();
        break;
    default:
        break; // (the engine room and the values are not here)
    }
    return ui::screen_action::none();
}

ui::screen_action original_trade_screen::update(ui::screen_context& ctx) {
    if (engine_open_) {
        // Back from the engine room: what the ship holds may have changed (the table is cleared).
        engine_open_ = false;
        session_.set_holdings(cargo_->goods);
    }
    auto resource_items = [&](bool selling) { return trade_page::resource_items(session_, selling); };
    const auto left = resources_ ? resource_items(false) : trade_page::left_items(session_);
    const auto right = resources_ ? resource_items(true) : trade_page::right_items(session_);
    const auto& layout = page_->data().layout;
    const int list_rows = layout.list_rows;
    auto clamp_offset = [list_rows](int& offset, std::size_t count) {
        offset = std::clamp(offset, 0, std::max(static_cast<int>(count) - list_rows, 0));
    };
    clamp_offset(left_offset_, left.size());
    clamp_offset(right_offset_, right.size());
    const int px = ctx.input.pointer_x(), py = ctx.input.pointer_y();
    const bool moved = ctx.input.pointer_dx() != 0 || ctx.input.pointer_dy() != 0;
    // (The resources page tests the original's table of fourteen click areas: its six buttons',
    // then the rows of the left list, then the right list's; in the original the last of them
    // starts a pixel earlier than the others.)
    const auto& hits = layout.resources.hits;
    const int rows = layout.resources.rows, first_row = resource_buttons;
    const int area =
        resources_ && !hits.empty()
            ? trade_page::button_hit(hits, static_cast<std::size_t>(first_row + 2 * rows), px, py)
            : -1;
    const bool areas = resources_ && !hits.empty();
    hover_left_ = areas ? (area >= first_row && area < first_row + rows ? area - first_row : -1)
                  : resources_ ? resource_row_at(layout.resources.left_slots, px, py)
                               : row_at(layout.left_slots, px, py);
    hover_right_ =
        areas ? (area >= first_row + rows && area < first_row + 2 * rows ? area - first_row - rows
                                                                         : -1)
        : resources_ ? resource_row_at(layout.resources.right_slots, px, py)
                     : row_at(layout.right_slots, px, py);
    if (moved)
        keyed_ = mark_by_keys_ = false;
    // The button the pointer reaches stays marked until it reaches another, a scroll arrow or an entry of a list;
    // the entry last reached is marked again when no button is.
    if (!keyed_ && moved) {
        const int on = button_at(px, py);
        const bool on_left = trade_page::row_filled(static_cast<int>(left.size()), resources_ ? 0 : left_offset_, hover_left_);
        const bool on_right = trade_page::row_filled(static_cast<int>(right.size()), resources_ ? 0 : right_offset_, hover_right_);
        bool on_arrow = false;
        for (std::size_t k = 6; !resources_ && k < 10 && k < page_->data().layout.buttons.size();
             ++k) {
            const auto& arrow = page_->data().layout.buttons[k].area;
            on_arrow = on_arrow || (arrow.x0 < px && px < arrow.x1 && arrow.y0 < py && py < arrow.y1);
        }
        if (on >= 0)
            marked_ = on, on_buttons_ = true;
        else if (on_left || on_right)
            marked_ = -1, on_buttons_ = false, rest_left_ = on_left ? hover_left_ : -1, rest_right_ = on_left ? -1 : hover_right_;
        else if (on_arrow)
            marked_ = -1, on_buttons_ = false;
    } else if (keyed_) {
        marked_ = -1;
    }
    if (--box_wait_ <= 0)
        box_alternate_ = !box_alternate_, box_wait_ = 13;

    if (viewing_) {
        if (!mark_by_keys_)
            if (const int on = button_at(px, py); on >= 0) // (the view's button under the pointer is marked at once)
                marked_ = on, on_buttons_ = true;
        if (ctx.input.pressed("ui.back")) {
            viewing_.reset();
            if (mark_by_keys_)
                marked_ = before_view_;
            return ui::screen_action::none();
        }
        // (The view has no list: the keys are at its buttons.)
        if (ctx.input.pressed("ui.up") || ctx.input.pressed("ui.down") || ctx.input.pressed("ui.left") ||
            ctx.input.pressed("ui.right") || ctx.input.pressed("trade.choose")) {
            on_buttons_ = true, keyed_ = false;
            return at_buttons(ctx);
        }
        if (ctx.input.pressed("ui.select") && !ctx.input.pressed("trade.mode"))
            if (const int button = button_at(px, py); button >= 0)
                return press(button);
        return ui::screen_action::none();
    }
    if (ctx.input.pressed("ui.back"))
        return ui::screen_action::pop();
    if (ctx.input.pressed("trade.accept"))
        return press(0);
    if (ctx.input.pressed("trade.cancel"))
        return press(1);
    if (ctx.input.pressed("trade.mode")) { // (the space bar: from the lists to the buttons, and back)
        if (on_buttons_)
            keys_to_lists();
        else
            keys_to_buttons();
        return ui::screen_action::none();
    }
    if (on_buttons_) {
        if (ctx.input.pressed("ui.up") || ctx.input.pressed("ui.down") || ctx.input.pressed("ui.left") ||
            ctx.input.pressed("ui.right") || ctx.input.pressed("trade.choose")) {
            keyed_ = false;
            return at_buttons(ctx);
        }
        if (!ctx.input.pressed("ui.select")) // (what is left is a click)
            return ui::screen_action::none();
        if (const int button = button_at(px, py); button >= 0)
            return press(button);
    }
    // The keys at the lists: left and right change list (when both hold something), up and down walk it.
    if ((ctx.input.pressed("ui.left") && right_) || (ctx.input.pressed("ui.right") && !right_)) {
        if (!left.empty() && !right.empty())
            right_ = !right_, std::swap(cursor_, other_cursor_);
        keyed_ = true;
    } else if (ctx.input.pressed("ui.left") || ctx.input.pressed("ui.right")) {
        keyed_ = true;
    }
    auto& items = right_ ? right : left;
    if (ctx.input.pressed("trade.choose"))
        keyed_ = true; // (a key chooses the entry under the keys' cursor, wherever the pointer rests)
    if (ctx.input.pressed("ui.up") && cursor_ > 0)
        walk_list(-1, static_cast<int>(items.size()));
    if (ctx.input.pressed("ui.down") && cursor_ + 1 < static_cast<int>(items.size()))
        walk_list(1, static_cast<int>(items.size()));
    if (!items.empty())
        cursor_ = std::clamp(cursor_, 0, static_cast<int>(items.size()) - 1);
    if (keyed_) // (the list follows the keys' cursor; the pointer scrolls it by its arrows)
        follow_cursor();

    if (ctx.input.pressed("ui.select") && !resources_ && !keyed_ &&
        page_->data().layout.buttons.size() >= 10) {
        // The arrows at the ends of the scroll bars move a list one row.
        const auto& arrows = page_->data().layout.buttons;
        for (int k = 6; k < 10; ++k) {
            const auto& a = arrows[static_cast<std::size_t>(k)].area;
            if (a.x0 < px && px < a.x1 && a.y0 < py && py < a.y1) {
                auto& off = k < 8 ? left_offset_ : right_offset_;
                const int count = static_cast<int>(k < 8 ? left.size() : right.size());
                if (k % 2 == 0 && off > 0)
                    --off;
                if (k % 2 == 1 && count - off >= list_rows + 1)
                    ++off;
                return ui::screen_action::none();
            }
        }
    }
    if (ctx.input.pressed("ui.select")) {
        const int button = button_at(px, py);
        if (button >= 0 && !keyed_)
            return press(button);
        const auto put = [&](const std::vector<int>& list, int offset_now, int row, bool asking) {
            const auto at = static_cast<std::size_t>(offset_now + row);
            if (!trade_page::row_filled(static_cast<int>(list.size()), offset_now, row)) {
                ctx.play(cues::refused);
                return;
            }
            const auto result = asking ? session_.request(list[at]) : session_.offer(list[at]);
            ctx.play(result == trade::status::ok ? cues::confirm : cues::refused);
        };
        if (!keyed_ && hover_left_ >= 0)
            put(left, left_offset_, hover_left_, false);
        else if (!keyed_ && hover_right_ >= 0)
            put(right, right_offset_, hover_right_, true);
        else if (keyed_)
            put(items, 0, cursor_, right_);
    }
    return ui::screen_action::none();
}

void original_trade_screen::draw(ui::screen_context& ctx) {
    ctx.renderer.set_palette(0, page_->palette().colors);
    trade_page::state st;
    st.session = &session_;
    st.resources = resources_;
    st.box_alternate = box_alternate_;
    st.selected_button = marked_;
    st.species_name = species_;
    const auto& prices = session_.prices();
    for (int i = trade::first_resource; i < trade::item_count; ++i)
        st.deals_in_resources = st.deals_in_resources || prices.sells[static_cast<std::size_t>(i)] != 0 ||
                                prices.buys[static_cast<std::size_t>(i)] != 0;
    st.left_offset = left_offset_;
    st.right_offset = right_offset_;
    const auto left = resources_ ? trade_page::resource_items(session_, false) : trade_page::left_items(session_);
    const auto right = resources_ ? trade_page::resource_items(session_, true) : trade_page::right_items(session_);
    int shown_item = -1;
    if (keyed_) {
        const auto& list = right_ ? right : left;
        const int offset = right_ ? right_offset_ : left_offset_;
        if (cursor_ < static_cast<int>(list.size())) {
            (right_ ? st.hovered_right : st.hovered_left) = cursor_ - offset;
            shown_item = list[static_cast<std::size_t>(cursor_)];
        }
    } else if (marked_ < 0 && rest_left_ >= 0 && left_offset_ + rest_left_ < static_cast<int>(left.size())) {
        st.hovered_left = rest_left_;
        shown_item = left[static_cast<std::size_t>(left_offset_ + rest_left_)];
    } else if (marked_ < 0 && rest_right_ >= 0 && right_offset_ + rest_right_ < static_cast<int>(right.size())) {
        st.hovered_right = rest_right_;
        shown_item = right[static_cast<std::size_t>(right_offset_ + rest_right_)];
    }
    if (shown_item >= 0 && static_cast<std::size_t>(shown_item) < page_->data().item_names.size())
        st.caption = page_->data().item_names[static_cast<std::size_t>(shown_item)];
    if (viewing_) // (no entry of the lists is marked under the values view)
        st.hovered_left = st.hovered_right = -1;
    if (viewing_ && *viewing_ < shown_.size())
        st.values = trade_page::values_view{shown_[*viewing_].name, &shown_[*viewing_].prices, values_of_resources_};
    if (old_drawing)
        page_->old_draw(ctx.renderer, st);
    else
        page_->draw(ctx.renderer, st);
}

} // namespace starspeed::games::screens
