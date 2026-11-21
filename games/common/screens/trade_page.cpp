#include "games/common/screens/trade_page.h"

#include <algorithm>

namespace starspeed::games::screens {

namespace {

constexpr int screen_w = 320, screen_h = 200;
constexpr int list_rows = 6;
constexpr int text_colour = 2, bar_colour = 4, shadow_colour = 8, button_text_colour = 15;

render::view whole_screen() {
    render::view v;
    v.origin_x = 0, v.origin_y = 0, v.max_x = screen_w - 1, v.max_y = screen_h - 1;
    return v;
}

content::image slice(const content::image& from, int x, int y, int w, int h) {
    content::image out;
    out.width = std::max(w, 0), out.height = std::max(h, 0);
    out.pixels.assign(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height), 0);
    for (int j = 0; j < out.height; ++j)
        for (int i = 0; i < out.width; ++i) {
            const int sx = x + i, sy = y + j;
            if (sx >= 0 && sx < from.width && sy >= 0 && sy < from.height)
                out.pixels[static_cast<std::size_t>(j * out.width + i)] =
                    from.pixels[static_cast<std::size_t>(sy * from.width + sx)];
        }
    return out;
}

/// The original's formats take up to two numbers: "%d", "%2d", "%02d" among other words.
std::string format(const std::string& pattern, int a, int b) {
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

} // namespace

trade_page::trade_page(assets a) : assets_(std::move(a)) {
    for (const auto& c : assets_.item_cuts)
        pictures_.push_back(slice(*assets_.sheet, c.x0, c.y0 + 1, c.x1 - c.x0 - 1, c.y1 - c.y0 - 1));
    // The button (marked or not), the value marker and the lists' scroll bar are cut from the same sheet.
    button_ = slice(*assets_.sheet, 41, 63, 34, 18);
    marker_ = slice(*assets_.sheet, 42, 53, 12, 7);
    bar_ = slice(*assets_.sheet, 78, 50, 9, 104);
}

std::vector<int> trade_page::left_items(const trade::session& s) {
    std::vector<int> out;
    for (int i = 0; i < trade::fuel_item; ++i)
        if (s.race_buys(i) && s.available(i) != 0)
            out.push_back(i);
    return out;
}

std::vector<int> trade_page::right_items(const trade::session& s) {
    std::vector<int> out;
    for (int i = 0; i <= trade::fuel_item; ++i)
        if (s.race_sells(i))
            out.push_back(i);
    return out;
}

void trade_page::draw_lists(render::renderer& r, const state& s) const {
    const auto v = whole_screen();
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
        const auto& slot = assets_.left_slots[static_cast<std::size_t>(shown)];
        r.draw_sprite(v, slot.x0, slot.y0, pictures_[static_cast<std::size_t>(assets_.item_picture[static_cast<std::size_t>(item)])]);
        put_text(slot.x0 + 0x17, slot.y0 + 5,
                 format(assets_.count_format, s.session->available(item), s.session->prices().buys[static_cast<std::size_t>(item)]));
    }
    const auto right = right_items(*s.session);
    r.fill_rect(v, replace0, {0x101, 10, 0x31, 0x69});
    bar(0xfb, static_cast<int>(right.size()), s.right_offset);
    shown = 0;
    for (std::size_t i = static_cast<std::size_t>(std::max(s.right_offset, 0)); i < right.size() && shown < list_rows; ++i, ++shown) {
        const int item = right[i];
        const auto& slot = assets_.right_slots[static_cast<std::size_t>(shown)];
        r.draw_sprite(v, slot.x0, slot.y0, pictures_[static_cast<std::size_t>(assets_.item_picture[static_cast<std::size_t>(item)])]);
        put_text(slot.x0 + 0x17, slot.y0 + 5, format(assets_.price_format, s.session->prices().sells[static_cast<std::size_t>(item)], 0));
    }
}

void trade_page::draw_value_bar(render::renderer& r, const state& s) const {
    const auto v = whole_screen();
    const auto c = trade::category::components;
    const int offered = s.session->offered_value(c), requested = s.session->requested_value(c);
    const int diff = std::clamp(requested - offered, -6, 6);
    const render::pen line{text_colour, render::color_op::replace};
    r.fill_rect(v, {0, render::color_op::replace}, {1, 0x74, 0x133, 8});
    r.line(v, line, 10, 0x75, 300, 0x75);
    r.line(v, line, 10, 0x7b, 300, 0x7b);
    r.line(v, line, 10, 0x75, 10, 0x7b);
    r.line(v, line, 300, 0x75, 300, 0x7b);
    const int at = assets_.marker_places[static_cast<std::size_t>(diff + 6)];
    r.draw_sprite(v, at, 0x75, marker_);
    int colour = -1, where = at;
    if (requested == 0 && offered == 0) {
        colour = 0;
    } else if (diff == 0) {
        colour = 0xe;
        where = assets_.marker_places[6];
    }
    if (colour >= 0)
        r.fill_rect(v, {static_cast<render::color_index>(colour), render::color_op::replace}, {where + 2, 0x77, 9, 3});
    if (offered < requested)
        r.fill_rect(v, {4, render::color_op::replace}, {at + 2, 0x77, 9, 3});
    if (requested < offered)
        r.fill_rect(v, {2, render::color_op::replace}, {at + 2, 0x77, 9, 3});
}

void trade_page::draw_table(render::renderer& r, const state& s) const {
    const auto v = whole_screen();
    const auto c = trade::category::components;
    auto put = [&](const std::vector<place>& slots, const std::vector<int>& items) {
        for (std::size_t i = 0; i < items.size() && i < slots.size(); ++i)
            r.draw_sprite(v, slots[i].x, slots[i].y,
                          pictures_[static_cast<std::size_t>(assets_.item_picture[static_cast<std::size_t>(items[i])])]);
    };
    put(assets_.offer_slots, s.session->offered(c));
    put(assets_.request_slots, s.session->requested(c));
    r.line(v, {text_colour, render::color_op::replace}, 0x9c, 0xb, 0x9c, 0x72);
}

void trade_page::draw(render::renderer& r, const state& s) const {
    const auto v = whole_screen();
    r.clear(0, 0);
    r.draw_sprite(v, 0, 0, *assets_.backdrop);
    // The buttons: a grey one each (the marked one red), the words beside.
    const int mode = s.deals_in_resources ? 1 : 0;
    const int count = s.deals_in_resources ? 6 : 5;
    for (int i = 0; i < count && i < static_cast<int>(assets_.buttons.size()); ++i) {
        const auto& b = assets_.buttons[static_cast<std::size_t>(i)];
        r.draw_sprite(v, b.area.x0 - 1, b.area.y0 - 1, button_);
        const auto& label = assets_.labels[static_cast<std::size_t>(mode * 6 + i)];
        render::text_style st;
        st.fg = shadow_colour;
        r.draw_text(v, assets_.button_font, st, b.area.x0 + 0x24 + 1, b.area.y0 + 4 + 1, label);
        st.fg = button_text_colour;
        r.draw_text(v, assets_.button_font, st, b.area.x0 + 0x24, b.area.y0 + 4, label);
    }
    r.draw_sprite(v, 0x35, 0xb, bar_);
    r.draw_sprite(v, 0xf9, 0xb, bar_);
    render::text_style st;
    st.fg = text_colour;
    r.draw_text(v, assets_.label_font, st, 2, 2, assets_.title);
    r.draw_text(v, assets_.label_font, st, 0xfa, 2, s.race_name);
    const render::pen line{text_colour, render::color_op::replace};
    r.line(v, line, 2, 9, 0x3c, 9);
    r.line(v, line, 0xfa, 9, 0x130, 9);
    draw_lists(r, s);
    draw_value_bar(r, s);
    draw_table(r, s);
    // The mark on the row the pointer (or the keys) rests on, and the name of what is there.
    const auto left = left_items(*s.session);
    if (s.hovered_left >= 0 && s.hovered_left < list_rows) {
        const auto& slot = assets_.left_slots[static_cast<std::size_t>(s.hovered_left)];
        const render::pen box{0xc, render::color_op::replace};
        const int x0 = slot.x0 - 1, y0 = slot.y0 - 1, x1 = slot.x0 + 0x13, y1 = slot.y0 + 0x10;
        r.line(v, box, x0, y0, x0, y1);
        r.line(v, box, x0, y1, x1, y1);
        r.line(v, box, x1, y1, x1, y0);
        r.line(v, box, x1, y0, x0, y0);
    }
    if (!s.caption.empty()) {
        render::text_style cs;
        cs.fg = text_colour;
        r.draw_text(v, assets_.label_font, cs, (0x13a - r.text_width(assets_.label_font, s.caption)) / 2, 0x7f, s.caption);
    }
    (void)left;
}

} // namespace starspeed::games::screens
