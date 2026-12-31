#include "games/common/screens/trade_page.h"

#include "core/words.h"
#include "games/common/audio/cue_names.h"
#include "games/common/screens/picture_slice.h"
#include "games/common/screens/scroll_arrow.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/scroll_bar.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

namespace {

/// The whole of a space, as a view.
render::view whole_screen(const core::layout_space& space) {
    render::view v;
    v.origin_x = 0, v.origin_y = 0, v.max_x = space.width - 1, v.max_y = space.height - 1;
    return v;
}

/// A pen of a palette entry, replacing what is there.
render::pen pen_of(int colour) {
    return {render::ink(colour), render::color_op::replace};
}

/// A piece of a picture, cut by a rectangle.
content::image slice(const content::image& from, const render::rect& r) {
    return slice_of(from, r.x, r.y, r.w, r.h);
}

/// How light a colour is, 0 to 255.
int lightness(int r, int g, int b) {
    return (299 * r + 587 * g + 114 * b) / 1000;
}

/// The entry of `palette` (not the clear one) nearest the grey of half the lightness of `of`.
int dim_entry(const content::palette& palette, int of) {
    const auto& c = palette.colors[static_cast<std::size_t>(of)];
    const int level = lightness(c.r, c.g, c.b) / 2;
    int best = 1, least = -1;
    for (std::size_t i = 1; i < palette.colors.size(); ++i) {
        const auto& e = palette.colors[i];
        const int r = e.r - level, g = e.g - level, b = e.b - level;
        const int apart = r * r + g * g + b * b;
        if (least < 0 || apart < least)
            least = apart, best = static_cast<int>(i);
    }
    return best;
}

/// The same of a colour of the layout's; of one that is no entry, that grey itself.
int dim_colour(const content::palette& palette, int of) {
    if (!ui::is_own_colour(of))
        return dim_entry(palette, of);
    const auto c = ui::rgb_of_own(of);
    const auto level = static_cast<std::uint8_t>(lightness(c.r, c.g, c.b) / 2);
    return ui::own_colour({level, level, level});
}

/// Puts the page's colours that are no entries in entries its pictures leave free. A display in
/// full colour draws them as they are, but for one that turns up in a palette picture: one colour
/// of the button's mark, where the picture has the other.
void place_colours(trade_page::assets& a) {
    auto& c = a.layout.colours;
    const auto colours = trade_colours(a.layout);
    if (std::ranges::none_of(colours, [](const int* colour) { return ui::is_own_colour(*colour); }))
        return;
    ui::colour_places places(a.palette);
    if (a.sheet) {
        const auto of_sheet = ui::entries_used(*a.sheet);
        places.keep(of_sheet);
        // (The mark blinks where the button's picture has its colours, found by their entries.)
        for (int* const mark : {&c.mark, &c.mark_alternate})
            *mark = ui::entry_among(*mark, a.palette, of_sheet);
    }
    if (a.backdrop)
        places.keep(ui::entries_used(*a.backdrop));
    if (!a.in_full_colour)
        places.place(colours);
    else if (ui::is_own_colour(c.mark) != ui::is_own_colour(c.mark_alternate))
        places.place(std::array{&c.mark, &c.mark_alternate});
    a.palette = places.palette();
}

/// A picture greyed: its entries go by their lightness to the entries of `ramp` (the clear entry
/// stays clear), or with no ramp each to the palette's nearest to a grey half as light; a picture
/// of RGBA art loses its colour and half of its lightness.
content::image greyed(content::image picture, const content::palette& palette,
                      const std::vector<int>& ramp) {
    if (picture.format == content::pixel_format::indexed8) {
        const int last = static_cast<int>(ramp.size()) - 1;
        for (auto& p : picture.pixels)
            if (p != 0 && last < 0) {
                p = static_cast<std::uint8_t>(dim_entry(palette, p));
            } else if (p != 0) {
                const auto& c = palette.colors[p];
                const int at = (lightness(c.r, c.g, c.b) * last + 127) / 255;
                p = static_cast<std::uint8_t>(ramp[static_cast<std::size_t>(at)]);
            }
    } else {
        for (std::size_t i = 0; i + 3 < picture.pixels.size(); i += 4) {
            const auto level = static_cast<std::uint8_t>(
                lightness(picture.pixels[i], picture.pixels[i + 1], picture.pixels[i + 2]) / 2);
            picture.pixels[i] = picture.pixels[i + 1] = picture.pixels[i + 2] = level;
        }
    }
    return picture;
}

} // namespace

trade_page::trade_page(assets a) : assets_(std::move(a)) {
    place_colours(assets_);
    const auto& l = assets_.layout;
    const auto& sheet = *assets_.sheet;
    for (const auto& c : l.item_cuts)
        pictures_.push_back(slice(sheet, c));
    // The button (marked or not), the value marker and the lists' scroll bar are cut from the same
    // sheet.
    button_ = slice(sheet, l.pieces.button);
    marked_button_ = slice(sheet, l.pieces.marked_button);
    if (l.pieces.blinked_button) {
        blinked_button_ = slice(sheet, *l.pieces.blinked_button);
    } else {
        // (the mark blinks as the lists' does: inside the button the one colour turns into the
        // other and back)
        blinked_button_ = marked_button_;
        const auto& area = l.pieces.blink_area;
        const auto from = render::ink(l.colours.mark).entry(),
                   to = render::ink(l.colours.mark_alternate).entry();
        if (from != to && blinked_button_.format == content::pixel_format::indexed8)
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
    // (Greyed: what the species does not buy, with `unwanted`; and on a page of one page what it
    // will not trade as the table stands, and the deal's button then.)
    if (l.unwanted || l.one_page) {
        const auto ramp = l.unwanted ? l.unwanted->ramp : std::vector<int>{};
        for (const auto& p : pictures_)
            greyed_pictures_.push_back(greyed(p, assets_.palette, ramp));
        greyed_button_ = greyed(button_, assets_.palette, ramp);
        grey_text_ = l.unwanted ? l.unwanted->text : dim_colour(assets_.palette, l.colours.text);
    }
    marker_ = slice(sheet, l.pieces.marker);
    bar_ = slice(sheet, l.pieces.bar);
}

std::vector<int> trade_page::left_items(const trade::session& s) {
    std::vector<int> out;
    for (const int i : s.committed().items().on_table(trade::category::components))
        if (s.species_buys(i) && s.available(i) != 0)
            out.push_back(i);
    return out;
}

std::vector<int> trade_page::right_items(const trade::session& s) {
    std::vector<int> out;
    for (const int i : s.committed().items().on_table(trade::category::components))
        if (s.species_sells(i))
            out.push_back(i);
    return out;
}

std::vector<trade_line> trade_page::player_lines(const trade::session& s) const {
    const auto& l = assets_.layout;
    return trade_lines(
        s.committed().items(),
        [&](int i) { return s.available(i) != 0 && (l.unwanted || s.species_buys(i)); },
        l.unwanted ? std::function<bool(int)>([&](int i) { return s.species_buys(i); })
                   : std::function<bool(int)>{});
}

std::vector<trade_line> trade_page::species_lines(const trade::session& s) const {
    return trade_lines(s.committed().items(), [&](int i) { return s.species_sells(i); });
}

std::vector<int> trade_page::table_entries(const trade::session& s, bool requested) const {
    using trade::category;
    auto out = requested ? s.requested(category::components) : s.offered(category::components);
    if (assets_.layout.one_page) {
        const auto& more =
            requested ? s.requested(category::resources) : s.offered(category::resources);
        out.insert(out.end(), more.begin(), more.end());
    }
    return out;
}

std::vector<int> trade_page::player_items(const trade::session& s, bool resources) const {
    if (assets_.layout.one_page) {
        // (The items of the table asked for, in the order the lists show them.)
        std::vector<int> out;
        const auto want = resources ? trade::category::resources : trade::category::components;
        for (const auto& line : player_lines(s))
            if (line.item >= 0 && s.committed().items().category_of(line.item) == want)
                out.push_back(line.item);
        return out;
    }
    if (!assets_.layout.unwanted)
        return resources ? resource_items(s, false) : left_items(s);
    std::vector<int> out;
    for (const int i : s.committed().items().on_table(resources ? trade::category::resources
                                                                : trade::category::components))
        if (s.available(i) != 0)
            out.push_back(i);
    std::ranges::stable_partition(out, [&](int i) { return s.species_buys(i); });
    return out;
}

void trade_page::draw_held(render::renderer& r, const state& s, int item, int x, int y,
                           const trade_page_place& words, const std::string& format) const {
    const auto& l = assets_.layout;
    const auto v = whole_screen(l.space);
    const bool grey = l.unwanted && !s.session->species_buys(item);
    const auto at = static_cast<std::size_t>(l.item_picture[static_cast<std::size_t>(item)]);
    r.draw_sprite(v, x, y, grey ? greyed_pictures_[at] : pictures_[at]);
    render::text_style st;
    st.fg = render::ink(grey ? l.unwanted->text : l.colours.text);
    // (the original shows a price as a signed byte)
    const int price =
        static_cast<std::int8_t>(s.session->prices().buys[static_cast<std::size_t>(item)]);
    const bool own = grey && !assets_.unwanted_count_format.empty();
    r.draw_text(v, assets_.label_font, st, x + words.x, y + words.y,
                fill_trade_format(own ? assets_.unwanted_count_format : format,
                                  s.session->available(item), price));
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
    const auto picture = [&](int item) -> const content::image& {
        return pictures_[static_cast<std::size_t>(l.item_picture[static_cast<std::size_t>(item)])];
    };
    const auto sold = [&](int item, const trade_page_cut& slot) {
        const bool grey = s.session->refusal_of(item) != nullptr;
        r.draw_sprite(v, slot.x0, slot.y0,
                      grey ? greyed_pictures_[static_cast<std::size_t>(
                                 l.item_picture[static_cast<std::size_t>(item)])]
                           : picture(item));
        render::text_style st;
        st.fg = render::ink(grey ? grey_text_ : l.colours.text);
        r.draw_text(
            v, assets_.label_font, st, slot.x0 + l.list_text.x, slot.y0 + l.list_text.y,
            fill_trade_format(
                assets_.price_format,
                static_cast<std::int8_t>(s.session->prices().sells[static_cast<std::size_t>(item)]),
                0));
    };
    if (l.one_page) {
        // One page: the lines of each list, a heading for each family in the row it takes.
        for (const bool theirs : {false, true}) {
            const auto lines = theirs ? species_lines(*s.session) : player_lines(*s.session);
            const auto& column = theirs ? l.right_list : l.left_list;
            const auto& slots = theirs ? l.right_slots : l.left_slots;
            r.fill_rect(v, clear, column.clear);
            bar(column, static_cast<int>(lines.size()), theirs ? s.right_offset : s.left_offset);
            int shown = 0;
            for (std::size_t i =
                     static_cast<std::size_t>(std::max(theirs ? s.right_offset : s.left_offset, 0));
                 i < lines.size() && shown < l.list_rows &&
                 static_cast<std::size_t>(shown) < slots.size();
                 ++i, ++shown) {
                const auto& slot = slots[static_cast<std::size_t>(shown)];
                if (lines[i].item < 0) {
                    render::text_style st;
                    st.fg = render::ink(l.one_page->heading);
                    const int wide = r.text_width(assets_.label_font, lines[i].words);
                    const int x = l.one_page->centred ? slot.x0 + (slot.x1 - slot.x0 - wide) / 2
                                                      : slot.x0 + l.list_text.x;
                    r.draw_text(v, assets_.label_font, st, x, slot.y0 + l.list_text.y,
                                lines[i].words);
                } else if (theirs) {
                    sold(lines[i].item, slot);
                } else {
                    draw_held(r, s, lines[i].item, slot.x0, slot.y0, l.list_text,
                              assets_.count_format);
                }
            }
        }
        return;
    }
    const auto left = player_items(*s.session, false);
    r.fill_rect(v, clear, l.left_list.clear);
    bar(l.left_list, static_cast<int>(left.size()), s.left_offset);
    int shown = 0;
    for (std::size_t i = static_cast<std::size_t>(std::max(s.left_offset, 0));
         i < left.size() && shown < l.list_rows &&
         static_cast<std::size_t>(shown) < l.left_slots.size();
         ++i, ++shown) {
        const auto& slot = l.left_slots[static_cast<std::size_t>(shown)];
        draw_held(r, s, left[i], slot.x0, slot.y0, l.list_text, assets_.count_format);
    }
    const auto right = right_items(*s.session);
    r.fill_rect(v, clear, l.right_list.clear);
    bar(l.right_list, static_cast<int>(right.size()), s.right_offset);
    shown = 0;
    for (std::size_t i = static_cast<std::size_t>(std::max(s.right_offset, 0));
         i < right.size() && shown < l.list_rows &&
         static_cast<std::size_t>(shown) < l.right_slots.size();
         ++i, ++shown) {
        sold(right[i], l.right_slots[static_cast<std::size_t>(shown)]);
    }
}

void trade_page::draw_arrows(render::renderer& r, const state& s) const {
    const auto& l = assets_.layout;
    const auto first = l.page_buttons();
    if (!l.arrows || s.lists_covered || l.buttons.size() < first + 4)
        return;
    const auto v = whole_screen(l.space);
    const auto list = [&](std::size_t at, std::size_t count, int offset) {
        const int most = static_cast<int>(count) - l.list_rows;
        if (most <= 0)
            return;
        for (std::size_t k = 0; k < 2; ++k) {
            const auto& a = l.buttons[first + at + k].area;
            const bool up = k == 0, live = up ? offset > 0 : offset < most;
            // (An outline stays inside the area, so with a fill it is on the fill's edge.)
            if (l.arrows->fill >= 0)
                r.fill_rect(v, pen_of(l.arrows->fill),
                            {a.x0, a.y0, a.x1 - a.x0 + 1, a.y1 - a.y0 + 1});
            // (The head is about three times as wide as it is high: it is kept inside the area.)
            const int high = std::min(a.y1 - a.y0 + 1, (a.x1 - a.x0 + 1) / 2);
            const int top = a.y0 + (a.y1 - a.y0 + 1 - high) / 2;
            const auto head = pen_of(live ? l.arrows->arrow : l.arrows->dim);
            if (l.arrows->outline >= 0)
                draw_scroll_arrow_outlined(r, v, head, pen_of(l.arrows->outline), a.x0, top, a.x1,
                                           top + high - 1, up, {a.x0, a.y0, a.x1, a.y1});
            else
                draw_scroll_arrow(r, v, head, a.x0, top, a.x1, top + high - 1, up);
        }
    };
    if (l.one_page) {
        list(0, player_lines(*s.session).size(), s.left_offset);
        list(2, species_lines(*s.session).size(), s.right_offset);
        return;
    }
    list(0, player_items(*s.session, false).size(), s.left_offset);
    list(2, right_items(*s.session).size(), s.right_offset);
}

void trade_page::draw_value_bar(render::renderer& r, const state& s, trade::category c) const {
    const auto& l = assets_.layout;
    const auto& bar = l.value_bar;
    const auto v = whole_screen(l.space);
    const int offered = s.session->offered_value(c), requested = s.session->requested_value(c);
    const int marker_reach = static_cast<int>(l.marker_reach());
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
        light(l.colours.value_even, bar.marker_places[static_cast<std::size_t>(marker_reach)]);
    // (the original compares the two totals as unsigned words, so a negative one counts as a large
    // one)
    const auto o16 = static_cast<std::uint16_t>(offered),
               r16 = static_cast<std::uint16_t>(requested);
    if (o16 < r16)
        light(l.colours.value_short, at);
    if (r16 < o16)
        light(l.colours.value_over, at);
}

std::pair<int, int> trade_page::tile_size(const content::image& picture) const {
    const auto& l = assets_.layout;
    const int longer = std::max(picture.width, picture.height);
    if (!l.one_page || l.one_page->table_tile <= 0 || longer <= 0)
        return {picture.width, picture.height};
    const int tile = l.one_page->table_tile;
    return {std::max(1, picture.width * tile / longer),
            std::max(1, picture.height * tile / longer)};
}

void trade_page::draw_table(render::renderer& r, const state& s) const {
    const auto& l = assets_.layout;
    const auto v = whole_screen(l.space);
    auto put = [&](const std::vector<place>& slots, const std::vector<int>& items, bool asked) {
        for (std::size_t i = 0; i < items.size() && i < slots.size(); ++i) {
            const auto at =
                static_cast<std::size_t>(l.item_picture[static_cast<std::size_t>(items[i])]);
            const bool grey = asked && s.session->refusal_of(items[i]) != nullptr;
            const auto& picture = grey ? greyed_pictures_[at] : pictures_[at];
            const auto [w, h] = tile_size(picture);
            if (w == picture.width && h == picture.height)
                r.draw_sprite(v, slots[i].x, slots[i].y, picture);
            else
                r.draw_sprite_scaled(v, slots[i].x, slots[i].y, w, h, picture);
        }
    };
    put(l.offer_slots, table_entries(*s.session, false), false);
    put(l.request_slots, table_entries(*s.session, true), true);
    const auto& t = l.table_line;
    r.line(v, pen_of(l.colours.text), t.x0, t.y0, t.x1, t.y1);
}

int trade_page::table_hit(const trade::session& s, bool resources, bool requested, int x,
                          int y) const {
    const auto& l = assets_.layout;
    const auto c = resources ? trade::category::resources : trade::category::components;
    const auto& slots = resources
                            ? (requested ? l.resources.request_slots : l.resources.offer_slots)
                            : (requested ? l.request_slots : l.offer_slots);
    const auto items =
        resources ? (requested ? s.requested(c) : s.offered(c)) : table_entries(s, requested);
    for (std::size_t i = 0; i < items.size() && i < slots.size(); ++i) {
        const auto& picture =
            pictures_[static_cast<std::size_t>(l.item_picture[static_cast<std::size_t>(items[i])])];
        const auto [w, h] = tile_size(picture);
        if (slots[i].x <= x && x < slots[i].x + w && slots[i].y <= y && y < slots[i].y + h)
            return static_cast<int>(i);
    }
    return -1;
}

void trade_page::draw_table_mark(render::renderer& r, const state& s, trade::category c) const {
    const auto& l = assets_.layout;
    const bool resources = c == trade::category::resources;
    for (const bool requested : {false, true}) {
        const int at = requested ? s.marked_request : s.marked_offer;
        const auto& slots = resources
                                ? (requested ? l.resources.request_slots : l.resources.offer_slots)
                                : (requested ? l.request_slots : l.offer_slots);
        const auto items = resources ? (requested ? s.session->requested(c) : s.session->offered(c))
                                     : table_entries(*s.session, requested);
        if (at < 0 || static_cast<std::size_t>(at) >= std::min(items.size(), slots.size()))
            continue;
        const auto i = static_cast<std::size_t>(at);
        const auto& picture =
            pictures_[static_cast<std::size_t>(l.item_picture[static_cast<std::size_t>(items[i])])];
        const auto box = pen_of(s.box_alternate ? l.colours.mark_alternate : l.colours.mark);
        const auto v = whole_screen(l.space);
        const auto [w, h] = tile_size(picture);
        const int x0 = slots[i].x - 2, y0 = slots[i].y - 2, x1 = slots[i].x + w + 1,
                  y1 = slots[i].y + h + 1;
        r.line(v, box, x0, y0, x0, y1);
        r.line(v, box, x0, y1, x1, y1);
        r.line(v, box, x1, y1, x1, y0);
        r.line(v, box, x1, y0, x0, y0);
    }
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
    st.fg = render::ink(l.colours.text);
    r.draw_text(whole_screen(l.space), assets_.label_font, st,
                l.caption.x + (l.caption.width - r.text_width(assets_.label_font, caption)) / 2,
                l.caption.y, caption);
}

namespace {
/// The first and last rows (in the font's pixels) that the capital H inks: where the capitals of a
/// button's words stand in the line, for centring them.
std::pair<int, int> capital_rows(const content::font& font) {
    const int at = 'H' - font.first_char;
    if (at < 0 || at >= static_cast<int>(font.glyphs.size()) || font.row_bytes < 1)
        return {0, std::max(font.height - 1, 0)};
    const auto& rows = font.glyphs[static_cast<std::size_t>(at)];
    int first = -1, last = -1;
    for (std::size_t i = 0; i < rows.size(); ++i)
        if (rows[i] != 0) {
            const int row = static_cast<int>(i) / font.row_bytes;
            first = first < 0 ? row : first;
            last = row;
        }
    return first < 0 ? std::pair{0, std::max(font.height - 1, 0)} : std::pair{first, last};
}
} // namespace

void trade_page::draw_button(render::renderer& r, const button& b, const content::image& picture,
                             const std::string& words, bool barred) const {
    const auto& l = assets_.layout;
    const auto v = whole_screen(l.space);
    const auto& f = l.face;
    const int left = b.area.x0 + f.picture.x, top = b.area.y0 + f.picture.y;
    r.draw_sprite(v, left, top, picture);
    // (The words are set by the layout, or centred on the picture by the width of the words and
    // the height of the font's capitals.)
    int x = b.area.x0 + f.words.x, y = b.area.y0 + f.words.y;
    if (f.centre) {
        x = left + (picture.width - r.text_width(assets_.button_font, words)) / 2;
        const auto [first, last] = capital_rows(assets_.button_font);
        const int detail = std::max(assets_.button_font.detail, 1);
        y = top + (picture.height - (last - first + detail) / detail) / 2 - first / detail;
    }
    render::text_style st;
    st.fg = render::ink(l.colours.shadow);
    r.draw_text(v, assets_.button_font, st, x + f.shadow.x, y + f.shadow.y, words);
    st.fg = render::ink(barred ? grey_text_ : l.colours.button_text);
    r.draw_text(v, assets_.button_font, st, x, y, words);
}

trade_page_cut trade_page::extra_area(std::size_t k) const {
    const auto& e = assets_.layout.extra_buttons[k];
    const int x = e.at ? e.at->x : 0, y = e.at ? e.at->y : 0;
    const int w = e.size ? e.size->x : button_.width, h = e.size ? e.size->y : button_.height;
    return {x, y, x + w, y + h};
}

void trade_page::draw_extras(render::renderer& r, const state& s, std::size_t first) const {
    const auto& l = assets_.layout;
    for (std::size_t k = 0; k < l.extra_buttons.size(); ++k) {
        // (The page's buttons are placed by their click areas, with the picture a little off them:
        // an extra button is placed by its picture, so its click area is shifted the other way.)
        const auto area = extra_area(k);
        const button b{{area.x0 - l.face.picture.x, area.y0 - l.face.picture.y, 0, 0}, 0};
        draw_button(r, b, static_cast<int>(first + k) == s.selected_button ? marked(s) : button_,
                    l.extra_buttons[k].label);
    }
}

void trade_page::draw_resources(render::renderer& r, const state& s) const {
    const auto& l = assets_.layout;
    const auto& page = l.resources;
    const auto v = whole_screen(l.space);
    const auto black = pen_of(l.colours.background);
    const auto line = pen_of(l.colours.text);
    r.fill_rect(v, black, page.clear);
    for (const auto& more : page.clear_also)
        r.fill_rect(v, black, more);
    r.fill_rect(v, pen_of(l.colours.panel), page.panel); // (the panel under the buttons, cleared)
    for (std::size_t i = 0; i < l.buttons.size() && i < assets_.resource_labels.size(); ++i)
        draw_button(r, l.buttons[i], static_cast<int>(i) == s.selected_button ? marked(s) : button_,
                    assets_.resource_labels[i]);
    if (!s.lists_covered)
        draw_extras(r, s, std::min(l.buttons.size(), assets_.resource_labels.size()));
    render::text_style ts;
    ts.fg = render::ink(l.colours.text);
    r.draw_text(v, assets_.label_font, ts, page.title.x, page.title.y, assets_.resource_title);
    r.draw_text(v, assets_.label_font, ts, page.species.x, page.species.y, s.species_name);
    for (const auto& ln : page.lines)
        r.line(v, line, ln.x0, ln.y0, ln.x1, ln.y1);
    const auto picture = [&](int index) -> const content::image& {
        return pictures_[static_cast<std::size_t>(index)];
    };
    r.fill_rect(v, black, page.left_clear);
    std::size_t n = 0;
    const auto resource_items = s.session->committed().items().on_table(trade::category::resources);
    for (const int item : player_items(*s.session, true)) {
        if (n >= page.left_slots.size())
            break;
        const auto& at = page.left_slots[n++];
        draw_held(r, s, item, at.x, at.y, page.text, assets_.resource_count_format);
    }
    r.fill_rect(v, black, page.right_clear);
    n = 0;
    for (const int item : resource_items) {
        const int price =
            static_cast<std::int8_t>(s.session->prices().sells[static_cast<std::size_t>(
                item)]); // (a signed byte; only a positive one is on the page)
        if (price <= 0 || n >= page.right_slots.size())
            continue;
        const auto& at = page.right_slots[n++];
        r.draw_sprite(v, at.x, at.y, picture(l.item_picture[static_cast<std::size_t>(item)]));
        render::text_style t;
        t.fg = render::ink(l.colours.text);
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
    draw_table_mark(r, s, trade::category::resources);
    // The mark on the entry the pointer (or the keys) rests on, at its click area, and the name of
    // what is there.
    const int first_row = static_cast<int>(l.page_buttons());
    for (const int area :
         {s.hovered_left >= 0 && s.hovered_left < page.rows ? first_row + s.hovered_left : -1,
          s.hovered_right >= 0 && s.hovered_right < page.rows
              ? first_row + page.rows + s.hovered_right
              : -1})
        if (area >= 0 && static_cast<std::size_t>(area) < page.hits.size())
            draw_mark(r, page.hits[static_cast<std::size_t>(area)].area, s.box_alternate);
    if (s.hovered_left >= 0 || s.hovered_right >= 0 || s.marked_offer >= 0 || s.marked_request >= 0)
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
    t.fg = render::ink(l.colours.text);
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
    const auto& all_items = s.session->committed().items();
    for (const int item :
         all_items.on_table(resources ? trade::category::resources : trade::category::components)) {
        if (all_items.is_tank(item))
            continue;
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
        under.lists_covered = true;
        draw(r, under);
        draw_values(r, s);
        return;
    }
    if (s.resources) {
        state under = s;
        under.resources = false;
        under.lists_covered = true;
        under.marked_offer = under.marked_request = -1;
        draw(r, under);
        draw_resources(r, s);
        return;
    }
    r.clear(0, render::ink(l.colours.background));
    r.draw_sprite(v, l.backdrop_at.x, l.backdrop_at.y, *assets_.backdrop);
    // The buttons: a grey one each (the marked one red), the words beside.
    // (A page of one page has the one set of words, and all its buttons.)
    const int stride = static_cast<int>(l.page_buttons());
    const int mode = !l.one_page && s.deals_in_resources ? 1 : 0;
    const int count = l.one_page || s.deals_in_resources ? stride : stride - 1;
    for (int i = 0; i < count && i < static_cast<int>(l.buttons.size()); ++i) {
        // (The first is the deal, which is greyed while something refused is asked for.)
        const bool barred = i == 0 && s.session->refusal_on_table();
        draw_button(r, l.buttons[static_cast<std::size_t>(i)],
                    i == s.selected_button ? marked(s)
                    : barred               ? greyed_button_
                                           : button_,
                    assets_.labels[static_cast<std::size_t>(mode * stride + i)], barred);
    }
    if (!s.lists_covered)
        draw_extras(
            r, s,
            static_cast<std::size_t>(std::min<int>(count, static_cast<int>(l.buttons.size()))));
    r.draw_sprite(v, l.left_list.bar_at.x, l.left_list.bar_at.y, bar_);
    r.draw_sprite(v, l.right_list.bar_at.x, l.right_list.bar_at.y, bar_);
    render::text_style st;
    st.fg = render::ink(l.colours.text);
    r.draw_text(v, assets_.label_font, st, l.title.x, l.title.y, assets_.title);
    r.draw_text(v, assets_.label_font, st, l.species.x, l.species.y, s.species_name);
    const auto line = pen_of(l.colours.text);
    for (const auto& ln : l.heading_lines)
        r.line(v, line, ln.x0, ln.y0, ln.x1, ln.y1);
    draw_lists(r, s);
    draw_arrows(r, s);
    draw_value_bar(r, s, trade::category::components);
    draw_table(r, s);
    draw_table_mark(r, s, trade::category::components);
    // The mark on the row the pointer (or the keys) rests on, and the name of what is there.
    if (s.hovered_left >= 0 && s.hovered_left < l.list_rows &&
        static_cast<std::size_t>(s.hovered_left) < l.left_slots.size())
        draw_mark(r, l.left_slots[static_cast<std::size_t>(s.hovered_left)], s.box_alternate);
    if (s.hovered_right >= 0 && s.hovered_right < l.list_rows &&
        static_cast<std::size_t>(s.hovered_right) < l.right_slots.size())
        draw_mark(r, l.right_slots[static_cast<std::size_t>(s.hovered_right)], s.box_alternate);
    draw_caption(r, s.caption);
}

} // namespace starspeed::games::screens

namespace starspeed::games::screens {

original_trade_screen::original_trade_screen(
    std::shared_ptr<const trade_page> page, std::string species, const trade::price_row& prices,
    trade::ship_cargo& cargo, std::function<void(const trade::deal&)> on_deal,
    std::function<std::vector<known_species>()> known, int row,
    std::function<std::unique_ptr<ui::screen>()> engine, const trade::rule_numbers& numbers)
    : page_(std::move(page)), species_(std::move(species)), cargo_(&cargo),
      session_(prices, cargo.goods, cargo.fuel, numbers), on_deal_(std::move(on_deal)),
      known_(std::move(known)), engine_(std::move(engine)), row_(row) {
    if (page_->one_page()) {
        // (One deal for the whole table; the entry marked at first is the first item of the
        // player's list, which a heading may come before.)
        session_.set_one_table(true);
        const auto lines = page_->player_lines(session_);
        for (std::size_t i = 0; i < lines.size(); ++i)
            if (lines[i].item >= 0) {
                rest_left_ = static_cast<int>(i);
                break;
            }
    }
}

namespace {
bool deals_in_resources(const trade::price_row& p, const trade::item_table& items) {
    return trade_page::trades_resources(p, items);
}
} // namespace

std::vector<int> original_trade_screen::table_side(int side) const {
    if (page_->one_page())
        return page_->table_entries(session_, side == 2);
    const auto c = resources_ ? trade::category::resources : trade::category::components;
    return side == 2 ? session_.requested(c) : session_.offered(c);
}

void original_trade_screen::take_back(ui::screen_context& ctx, int side, int at) {
    auto c = resources_ ? trade::category::resources : trade::category::components;
    auto place = static_cast<std::size_t>(at);
    if (page_->one_page()) {
        // (The entries of the one table are the parts' and then the goods'.)
        const auto parts = (side == 2 ? session_.requested(trade::category::components)
                                      : session_.offered(trade::category::components))
                               .size();
        if (place >= parts)
            c = trade::category::resources, place -= parts;
    }
    if (!session_.take_back(c, side == 2, place))
        return;
    said_.clear();
    ctx.play(cues::confirm);
    const int left_on = static_cast<int>(table_side(side).size());
    if (left_on == 0)
        table_side_ = 0; // (the keys are back at the list of that side)
    else if (table_side_ == side)
        table_at_ = std::min(table_at_, left_on - 1);
}

void original_trade_screen::walk_columns(int by, bool left_filled, bool right_filled) {
    const std::array<bool, 4> filled{left_filled, !table_side(1).empty(), !table_side(2).empty(),
                                     right_filled};
    int to = table_side_ != 0 ? table_side_ : (right_ ? 3 : 0);
    do
        to += by;
    while (to >= 0 && to < 4 && !filled[static_cast<std::size_t>(to)]);
    if (to < 0 || to >= 4)
        return;
    if ((to >= 2) != right_)
        right_ = !right_, std::swap(cursor_, other_cursor_);
    table_side_ = to == 1 || to == 2 ? to : 0;
    table_at_ = 0;
}

void original_trade_screen::keys_to_buttons() {
    table_side_ = 0;
    on_buttons_ = mark_by_keys_ = true;
    keyed_ = false;
    marked_ = 0;
}

void original_trade_screen::keys_to_lists() {
    on_buttons_ = false;
    keyed_ = true;
    marked_ = -1;
    right_ = false;
    table_side_ = 0;
    cursor_ = left_offset_; // (the top row shown of each list)
    other_cursor_ = right_offset_;
}

std::vector<trade_page::button_action> original_trade_screen::actions() const {
    return trade_page::button_actions(
        resources_,
        !page_->one_page() &&
            trade_page::trades_resources(session_.prices(), session_.committed().items()),
        page_->data().layout.values_view);
}

int original_trade_screen::buttons_shown() const {
    return viewing_ ? 3 : static_cast<int>(actions().size());
}

ui::screen_action original_trade_screen::at_buttons(ui::screen_context& ctx) {
    using way = trade_page::way;
    mark_by_keys_ = true;
    for (const auto& [action, to] :
         {std::pair{"ui.up", way::up}, std::pair{"ui.down", way::down},
          std::pair{"ui.right", way::right}, std::pair{"ui.left", way::left}})
        if (ctx.input.pressed(action)) {
            const int shown = buttons_shown(), from = std::max(marked_, 0);
            const int extras =
                viewing_ ? 0 : static_cast<int>(page_->data().layout.extra_buttons.size());
            const bool onward = to == way::right || to == way::down;
            if (from >=
                shown) // (on a button a pack added: they go in order, and back to the way out)
                marked_ = onward          ? std::min(from + 1, shown + extras - 1)
                          : from == shown ? shown - 1
                                          : from - 1;
            else {
                marked_ =
                    trade_page::button_toward(page_->data().layout.button_moves, shown, from, to);
                // (Right and down from the way out go on to the first button a pack added, whatever
                // the page's own table does there: it leaves nowhere, or wraps round to the first
                // button.)
                if (from == shown - 1 && onward && extras > 0)
                    marked_ = shown;
            }
        }
    if (ctx.input.pressed("trade.choose"))
        return press(std::max(marked_, 0));
    return ui::screen_action::none();
}

void original_trade_screen::open_values(bool of_resources) {
    before_view_ = std::max(marked_, 0);
    marked_ = mark_by_keys_ ? 0 : -1; // (the view comes up with its first button marked)
    shown_ = known_ ? known_() : std::vector<known_species>{};
    std::erase_if(shown_, [&](const known_species& k) {
        return of_resources && !deals_in_resources(k.prices, session_.committed().items());
    });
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

void original_trade_screen::walk_list(int by, const std::vector<int>& items) {
    // (A heading, in a page of one page, is a line of the list the cursor passes over.)
    int to = cursor_ + by;
    while (to >= 0 && to < static_cast<int>(items.size()) &&
           items[static_cast<std::size_t>(to)] < 0)
        to += by;
    if (to < 0 || to >= static_cast<int>(items.size()))
        return;
    cursor_ = to;
    keyed_ = true;
    follow_cursor(items);
}

void original_trade_screen::follow_cursor(const std::vector<int>& items) {
    auto& offset = right_ ? right_offset_ : left_offset_;
    if (cursor_ < offset)
        offset = cursor_;
    const int rows = page_->data().layout.list_rows;
    if (cursor_ >= offset + rows)
        offset = cursor_ - rows + 1;
    // The heading of the family the cursor's item is the first of is kept in view with it, where
    // there is room for both.
    if (rows >= 2 && offset == cursor_ && cursor_ > 0 &&
        static_cast<std::size_t>(cursor_) < items.size() &&
        items[static_cast<std::size_t>(cursor_ - 1)] < 0)
        offset = cursor_ - 1;
}

int original_trade_screen::list_under(int x, int y) const {
    const auto& l = page_->data().layout;
    const auto first = l.page_buttons();
    if (l.buttons.size() < first + 4)
        return 0;
    for (std::size_t list = 0; list < 2; ++list) {
        const auto& column = list == 0 ? l.left_list : l.right_list;
        const auto& up = l.buttons[first + 2 * list].area;
        const auto& down = l.buttons[first + 2 * list + 1].area;
        const int x0 = std::min({column.clear.x, column.scroll.x, up.x0, down.x0});
        const int y0 = std::min({column.clear.y, column.scroll.y, up.y0, down.y0});
        const int x1 = std::max({column.clear.x + column.clear.w - 1,
                                 column.scroll.x + column.scroll.w - 1, up.x1, down.x1});
        const int y1 = std::max({column.clear.y + column.clear.h - 1,
                                 column.scroll.y + column.scroll.h - 1, up.y1, down.y1});
        if (x >= x0 && x <= x1 && y >= y0 && y <= y1)
            return static_cast<int>(list) + 1;
    }
    return 0;
}

void original_trade_screen::scroll_list(int list, int by, std::size_t count) {
    auto& offset = list == 1 ? left_offset_ : right_offset_;
    const int most = std::max(static_cast<int>(count) - page_->data().layout.list_rows, 0);
    const int to = std::clamp(offset + by, 0, most);
    if (to == offset)
        return;
    offset = to;
    keyed_ = mark_by_keys_ = on_buttons_ = false;
    marked_ = -1;
    table_side_ = 0;
    said_.clear();
    // (The row the pointer is on is the one marked, with what has come into it.)
    const int row = list == 1 ? hover_left_ : hover_right_;
    if (row >= 0)
        rest_left_ = list == 1 ? row : -1, rest_right_ = list == 1 ? -1 : row;
}

bool original_trade_screen::pointer_scrolls(const ui::screen_context& ctx, std::size_t left,
                                            std::size_t right) {
    const auto& layout = page_->data().layout;
    if (resources_ || layout.buttons.size() < layout.page_buttons() + 4)
        return false;
    const int px = ctx.input.pointer_x(), py = ctx.input.pointer_y();
    if (const int list = list_under(px, py); list != 0) {
        const int by = ctx.input.pressed("trade.choose") ? 0 : ui::list_notches(ctx.input);
        if (by != 0)
            scroll_list(list, by, list == 1 ? left : right);
    }
    // (Without arrows of its own the page takes a click on the four areas as the original does.)
    if (!layout.arrows || !ctx.input.code_pressed("mouse:left"))
        return false;
    for (std::size_t k = 0; k < 4; ++k) {
        const auto& a = layout.buttons[layout.page_buttons() + k].area;
        if (a.x0 < px && px < a.x1 && a.y0 < py && py < a.y1) {
            const int list = k < 2 ? 1 : 2;
            scroll_list(list, k % 2 == 0 ? -1 : 1, list == 1 ? left : right);
            return true;
        }
    }
    return false;
}

void original_trade_screen::step_values(int by) {
    if (viewing_ && !shown_.empty())
        viewing_ = (*viewing_ + shown_.size() +
                    static_cast<std::size_t>(by + static_cast<int>(shown_.size()))) %
                   shown_.size();
}

int original_trade_screen::row_at(const std::vector<trade_page::cut>& slots, int x, int y) const {
    // (The original's tests are strict: the border pixels belong to no row.)
    const auto rows = static_cast<std::size_t>(std::max(page_->data().layout.list_rows, 0));
    for (std::size_t i = 0; i < slots.size() && i < rows; ++i)
        if (slots[i].x0 < x && x < slots[i].x1 && slots[i].y0 < y && y < slots[i].y1)
            return static_cast<int>(i);
    return -1;
}

int original_trade_screen::resource_row_at(const std::vector<trade_page::place>& slots, int x,
                                           int y) const {
    const auto& page = page_->data().layout.resources;
    const auto rows = static_cast<std::size_t>(std::max(page.rows, 0));
    for (std::size_t i = 0; i < slots.size() && i < rows; ++i)
        if (slots[i].x < x && x < slots[i].x + page.hit.x && slots[i].y < y &&
            y < slots[i].y + page.hit.y)
            return static_cast<int>(i);
    return -1;
}

int original_trade_screen::extra_at(int x, int y) const {
    if (viewing_)
        return -1;
    for (std::size_t k = 0; k < page_->data().layout.extra_buttons.size(); ++k) {
        const auto a = page_->extra_area(k);
        if (a.x0 < x && x < a.x1 && a.y0 < y && y < a.y1)
            return buttons_shown() + static_cast<int>(k);
    }
    return -1;
}

int original_trade_screen::button_at(int x, int y) const {
    const int page_button = trade_page::button_hit(page_->data().layout.buttons,
                                                   static_cast<std::size_t>(buttons_shown()), x, y);
    return page_button >= 0 ? page_button : extra_at(x, y);
}

ui::screen_action original_trade_screen::press_extra(std::size_t k) {
    const auto& extras = page_->data().layout.extra_buttons;
    if (k >= extras.size())
        return ui::screen_action::none();
    said_.clear();
    table_side_ = 0;
    const auto& extra = extras[k];
    if (!extra.page.empty()) {
        auto page = ways_.open ? ways_.open(extra.page) : nullptr;
        if (!page)
            return ui::screen_action::none();
        engine_open_ = true; // (what the ship holds may have changed by the time the page is left)
        return ui::screen_action::push(std::move(page));
    }
    if (ways_.act)
        ways_.act(extra.action);
    session_.set_holdings(cargo_->goods);
    session_.set_fuel(cargo_->fuel);
    return ui::screen_action::none();
}

bool original_trade_screen::nothing_to_offer() const {
    if (!page_->one_page())
        return trade_page::left_items(session_).empty();
    for (const auto& line : page_->player_lines(session_))
        if (line.item >= 0 && session_.species_buys(line.item))
            return false;
    return true;
}

std::string original_trade_screen::why_refused(trade::category kind) const {
    const auto& says = page_->data().refusals;
    if (!says)
        return {};
    const int offered = session_.offered_value(kind), requested = session_.requested_value(kind);
    if (offered == 0 && requested == 0)
        return says->nothing;
    if (requested == 0)
        return says->nothing_asked;
    if (offered == 0) // (nothing to offer when the ship holds nothing they buy)
        return nothing_to_offer() ? says->no_use : says->nothing_offered;
    return offered < requested ? says->not_enough : says->too_much;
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
    const auto done = actions();
    if (button >= 0 && static_cast<std::size_t>(button) >= done.size())
        return press_extra(static_cast<std::size_t>(button) - done.size());
    if (button < 0)
        return ui::screen_action::none();
    said_.clear();
    table_side_ = 0; // (a button may empty the table or leave the page)
    switch (done[static_cast<std::size_t>(button)]) {
    case trade_page::button_action::deal: {
        const auto d = session_.accept(kind);
        if (d.accepted) {
            cargo_->goods = session_.committed();
            cargo_->fuel = session_.fuel_level();
            left_offset_ = right_offset_ = 0;
            if (on_deal_)
                on_deal_(d);
            // (Whoever was told of the deal may have changed what the ship holds.)
            const auto& kept = session_.committed();
            if (cargo_->goods.components != kept.components ||
                cargo_->goods.resources != kept.resources)
                session_.set_holdings(cargo_->goods);
            if (cargo_->fuel != session_.fuel_level())
                session_.set_fuel(cargo_->fuel);
        } else {
            const auto* barred = session_.refusal_on_table();
            said_ = barred ? *barred : why_refused(kind);
            if (ways_.refused)
                ways_.refused(-1, "deal");
        }
        break;
    }
    case trade_page::button_action::clear:
        session_.cancel(kind);
        left_offset_ = right_offset_ = 0; // (the lists come up from the top again)
        break;
    case trade_page::button_action::values:
        open_values(resources_);
        break;
    case trade_page::button_action::back: // back to the components
        resources_ = false;
        break;
    case trade_page::button_action::other_table: // to the resources: the keys start at its lists
        resources_ = true;
        if (mark_by_keys_)
            keys_to_lists();
        break;
    case trade_page::button_action::engine_room:
        if (engine_) {
            engine_open_ = true;
            return ui::screen_action::push(engine_());
        }
        break;
    case trade_page::button_action::leave:
        return ui::screen_action::pop();
    }
    return ui::screen_action::none();
}

ui::screen_action original_trade_screen::update(ui::screen_context& ctx) {
    if (auto filed = file_keys_.poll(ctx.input, name(), entt::null))
        return std::move(*filed);
    if (engine_open_) {
        // Back from the engine room: what the ship holds may have changed (the table is cleared).
        engine_open_ = false;
        session_.set_holdings(cargo_->goods);
        session_.set_fuel(cargo_->fuel);
    }
    const auto& layout = page_->data().layout;
    const bool paged = page_->one_page();
    // (A page of one page lists each family's items under a heading: a heading is a line of the
    // list that is no item, which is -1 here.)
    const auto item_numbers = [](const std::vector<trade_line>& lines) {
        std::vector<int> out;
        for (const auto& line : lines)
            out.push_back(line.item);
        return out;
    };
    if (paged) {
        left_lines_ = page_->player_lines(session_);
        right_lines_ = page_->species_lines(session_);
    }
    const auto left = paged ? item_numbers(left_lines_) : page_->player_items(session_, resources_);
    const auto right = paged        ? item_numbers(right_lines_)
                       : resources_ ? trade_page::resource_items(session_, true)
                                    : trade_page::right_items(session_);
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
    const int rows = layout.resources.rows, first_row = static_cast<int>(layout.page_buttons());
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
    if (paged) // (the pointer passes over a heading: it is no row to rest on, nor to choose)
        for (const bool theirs : {false, true}) {
            auto& hover = theirs ? hover_right_ : hover_left_;
            const auto& list = theirs ? right : left;
            const auto at =
                static_cast<std::size_t>(std::max(theirs ? right_offset_ : left_offset_, 0)) +
                static_cast<std::size_t>(std::max(hover, 0));
            if (hover >= 0 && at < list.size() && list[at] < 0)
                hover = -1;
        }
    // The entry of the table under the pointer (a page whose table gives entries back).
    int over_side = 0, over_at = -1;
    if (layout.table_takes_back && !viewing_)
        for (const int side : {1, 2})
            if (const int at = page_->table_hit(session_, resources_, side == 2, px, py); at >= 0)
                over_side = side, over_at = at;
    if (table_side_ != 0) { // (the table may have lost entries away from the page)
        const int on_it = static_cast<int>(table_side(table_side_).size());
        if (on_it == 0)
            table_side_ = 0;
        else
            table_at_ = std::clamp(table_at_, 0, on_it - 1);
    }
    if (moved)
        keyed_ = mark_by_keys_ = false;
    if (moved || ctx.input.pressed("ui.up") || ctx.input.pressed("ui.down") ||
        ctx.input.pressed("ui.left") || ctx.input.pressed("ui.right"))
        said_.clear();
    // The button the pointer reaches stays marked until it reaches another, a scroll arrow or an
    // entry of a list; the entry last reached is marked again when no button is.
    if (!keyed_ && moved) {
        const int on = button_at(px, py);
        const bool on_left = trade_page::row_filled(static_cast<int>(left.size()),
                                                    resources_ ? 0 : left_offset_, hover_left_);
        const bool on_right = trade_page::row_filled(static_cast<int>(right.size()),
                                                     resources_ ? 0 : right_offset_, hover_right_);
        bool on_arrow = false;
        const std::size_t first_arrow = page_->data().layout.page_buttons();
        for (std::size_t k = first_arrow;
             !resources_ && k < first_arrow + 4 && k < page_->data().layout.buttons.size(); ++k) {
            const auto& arrow = page_->data().layout.buttons[k].area;
            on_arrow =
                on_arrow || (arrow.x0 < px && px < arrow.x1 && arrow.y0 < py && py < arrow.y1);
        }
        if (on >= 0)
            marked_ = on, on_buttons_ = true, table_side_ = 0;
        else if (over_side != 0)
            marked_ = -1, on_buttons_ = false, table_side_ = over_side, table_at_ = over_at;
        else if (on_left || on_right)
            marked_ = -1, on_buttons_ = false, table_side_ = 0,
            rest_left_ = on_left ? hover_left_ : -1, rest_right_ = on_left ? -1 : hover_right_;
        else if (on_arrow)
            marked_ = -1, on_buttons_ = false, table_side_ = 0;
    } else if (keyed_) {
        marked_ = -1;
    }
    if (--box_wait_ <= 0)
        box_alternate_ = !box_alternate_, box_wait_ = 13;

    if (viewing_) {
        if (!mark_by_keys_)
            if (const int on = button_at(px, py);
                on >= 0) // (the view's button under the pointer is marked at once)
                marked_ = on, on_buttons_ = true;
        if (ctx.input.pressed("ui.back")) {
            viewing_.reset();
            if (mark_by_keys_)
                marked_ = before_view_;
            return ui::screen_action::none();
        }
        // (The view has no list: the keys are at its buttons.)
        if (ctx.input.pressed("ui.up") || ctx.input.pressed("ui.down") ||
            ctx.input.pressed("ui.left") || ctx.input.pressed("ui.right") ||
            ctx.input.pressed("trade.choose")) {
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
    if (pointer_scrolls(ctx, left.size(), right.size()))
        return ui::screen_action::none();
    if (ctx.input.pressed("trade.accept"))
        return press(0);
    if (ctx.input.pressed("trade.cancel"))
        return press(1);
    if (ctx.input.pressed(
            "trade.mode")) { // (the space bar: from the lists to the buttons, and back)
        if (on_buttons_)
            keys_to_lists();
        else
            keys_to_buttons();
        return ui::screen_action::none();
    }
    if (on_buttons_) {
        if (ctx.input.pressed("ui.up") || ctx.input.pressed("ui.down") ||
            ctx.input.pressed("ui.left") || ctx.input.pressed("ui.right") ||
            ctx.input.pressed("trade.choose")) {
            keyed_ = false;
            return at_buttons(ctx);
        }
        if (!ctx.input.pressed("ui.select")) // (what is left is a click)
            return ui::screen_action::none();
        if (const int button = button_at(px, py); button >= 0)
            return press(button);
    }
    // The keys at the lists: left and right change list (when both hold something), up and down
    // walk it. Where the table gives entries back, left and right pass over its two sides as well.
    if (layout.table_takes_back &&
        (ctx.input.pressed("ui.left") || ctx.input.pressed("ui.right"))) {
        walk_columns(ctx.input.pressed("ui.left") ? -1 : 1, !left.empty(), !right.empty());
        keyed_ = true;
    } else if ((ctx.input.pressed("ui.left") && right_) ||
               (ctx.input.pressed("ui.right") && !right_)) {
        if (!left.empty() && !right.empty())
            right_ = !right_, std::swap(cursor_, other_cursor_);
        keyed_ = true;
    } else if (ctx.input.pressed("ui.left") || ctx.input.pressed("ui.right")) {
        keyed_ = true;
    }
    auto& items = right_ ? right : left;
    if (ctx.input.pressed("trade.choose"))
        keyed_ =
            true; // (a key chooses the entry under the keys' cursor, wherever the pointer rests)
    if (table_side_ != 0 && (ctx.input.pressed("ui.up") || ctx.input.pressed("ui.down"))) {
        const int last = static_cast<int>(table_side(table_side_).size()) - 1;
        table_at_ = std::clamp(table_at_ + (ctx.input.pressed("ui.up") ? -1 : 1), 0, last);
        keyed_ = true;
    } else {
        if (ctx.input.pressed("ui.up") && cursor_ > 0)
            walk_list(-1, items);
        if (ctx.input.pressed("ui.down") && cursor_ + 1 < static_cast<int>(items.size()))
            walk_list(1, items);
    }
    if (!items.empty())
        cursor_ = std::clamp(cursor_, 0, static_cast<int>(items.size()) - 1);
    if (paged) { // (the cursor rests on an item: a heading it was left on moves it on)
        auto at = static_cast<std::size_t>(cursor_);
        settle_line_cursor(right_ ? right_lines_ : left_lines_, at);
        cursor_ = static_cast<int>(at);
    }
    if (keyed_) // (the list follows the keys' cursor; the pointer scrolls it by its arrows)
        follow_cursor(items);

    if (ctx.input.pressed("ui.select") && !resources_ && !keyed_ &&
        page_->data().layout.buttons.size() >= page_->data().layout.page_buttons() + 4) {
        // The arrows at the ends of the scroll bars move a list one row.
        const auto& arrows = page_->data().layout.buttons;
        const int first_arrow = static_cast<int>(page_->data().layout.page_buttons());
        for (int k = first_arrow; k < first_arrow + 4; ++k) {
            const auto& a = arrows[static_cast<std::size_t>(k)].area;
            if (a.x0 < px && px < a.x1 && a.y0 < py && py < a.y1) {
                const bool of_left = k - first_arrow < 2;
                auto& off = of_left ? left_offset_ : right_offset_;
                const int count = static_cast<int>(of_left ? left.size() : right.size());
                if ((k - first_arrow) % 2 == 0 && off > 0)
                    --off;
                if ((k - first_arrow) % 2 == 1 && count - off >= list_rows + 1)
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
            if (list[at] < 0)
                return; // (a heading: nothing to put on the table)
            // (The table's places are the page's: the parts and the goods share them.)
            if (paged && !(asking && session_.refusal_of(list[at])) &&
                page_->table_entries(session_, asking).size() >=
                    (asking ? layout.request_slots.size() : layout.offer_slots.size())) {
                ctx.play(cues::refused);
                if (ways_.refused)
                    ways_.refused(list[at], trade_refusal_word(trade::status::table_full));
                return;
            }
            const auto before = session_.refusals();
            const auto result = asking ? session_.request(list[at]) : session_.offer(list[at]);
            said_.clear();
            // (A refused item says the rule's words, and so does what has just made one refused,
            // or a table that already holds one.)
            if (result == trade::status::refused)
                said_ = *session_.refusal_of(list[at]);
            else if (const auto* why = session_.refusal_new_since(before))
                said_ = *why;
            else if (const auto* held = session_.refusal_on_table())
                said_ = *held;
            if (result != trade::status::ok && ways_.refused)
                ways_.refused(list[at], trade_refusal_word(result));
            if (result == trade::status::not_traded && !asking) {
                // (A greyed row has words of its own; without greying, the page can only say
                // that they have no use for what is held.)
                if (page_->data().layout.unwanted)
                    said_ = page_->data().not_bought;
                else if (page_->data().refusals)
                    said_ = page_->data().refusals->no_use;
            }
            ctx.play(result == trade::status::ok ? cues::confirm : cues::refused);
        };
        if (!keyed_ && over_side != 0)
            take_back(ctx, over_side, over_at);
        else if (keyed_ && table_side_ != 0)
            take_back(ctx, table_side_, table_at_);
        else if (!keyed_ && hover_left_ >= 0)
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
    page_->draw(ctx.renderer, shown_state());
}

trade_page::state original_trade_screen::shown_state() const {
    trade_page::state st;
    st.session = &session_;
    st.resources = resources_;
    st.box_alternate = box_alternate_;
    st.selected_button = marked_;
    st.species_name = species_;
    st.deals_in_resources =
        !page_->one_page() &&
        trade_page::trades_resources(session_.prices(), session_.committed().items());
    st.left_offset = left_offset_;
    st.right_offset = right_offset_;
    const bool paged = page_->one_page();
    const auto item_numbers = [](const std::vector<trade_line>& lines) {
        std::vector<int> out;
        for (const auto& line : lines)
            out.push_back(line.item);
        return out;
    };
    const auto left = paged ? item_numbers(page_->player_lines(session_))
                            : page_->player_items(session_, resources_);
    const auto right = paged        ? item_numbers(page_->species_lines(session_))
                       : resources_ ? trade_page::resource_items(session_, true)
                                    : trade_page::right_items(session_);
    int shown_item = -1;
    if (table_side_ != 0 && (keyed_ || marked_ < 0)) {
        const auto& side = table_side(table_side_);
        if (table_at_ >= 0 && table_at_ < static_cast<int>(side.size())) {
            (table_side_ == 2 ? st.marked_request : st.marked_offer) = table_at_;
            shown_item = side[static_cast<std::size_t>(table_at_)];
        }
    } else if (keyed_) {
        const auto& list = right_ ? right : left;
        const int offset = right_ ? right_offset_ : left_offset_;
        if (cursor_ < static_cast<int>(list.size()) &&
            list[static_cast<std::size_t>(cursor_)] >= 0) {
            (right_ ? st.hovered_right : st.hovered_left) = cursor_ - offset;
            shown_item = list[static_cast<std::size_t>(cursor_)];
        }
    } else if (marked_ < 0 && rest_left_ >= 0 &&
               left_offset_ + rest_left_ < static_cast<int>(left.size()) &&
               left[static_cast<std::size_t>(left_offset_ + rest_left_)] >= 0) {
        st.hovered_left = rest_left_;
        shown_item = left[static_cast<std::size_t>(left_offset_ + rest_left_)];
    } else if (marked_ < 0 && rest_right_ >= 0 &&
               right_offset_ + rest_right_ < static_cast<int>(right.size()) &&
               right[static_cast<std::size_t>(right_offset_ + rest_right_)] >= 0) {
        st.hovered_right = rest_right_;
        shown_item = right[static_cast<std::size_t>(right_offset_ + rest_right_)];
    }
    if (shown_item >= 0) {
        const auto at = static_cast<std::size_t>(shown_item);
        const auto& about = page_->data().item_about;
        if (at < about.size() && !about[at].empty())
            st.caption = about[at];
        else if (at < page_->data().item_names.size())
            st.caption = page_->data().item_names[at];
    }
    // (With the mark on the deal's button, why it cannot be pressed.)
    if (const auto* barred = session_.refusal_on_table(); barred && marked_ == 0 && !viewing_)
        st.caption = *barred;
    if (!said_.empty())
        st.caption = said_;
    if (viewing_) // (no entry of the lists is marked under the values view)
        st.hovered_left = st.hovered_right = st.marked_offer = st.marked_request = -1;
    if (viewing_ && *viewing_ < shown_.size())
        st.values = trade_page::values_view{shown_[*viewing_].name, &shown_[*viewing_].prices,
                                            values_of_resources_};
    return st;
}

// The formats take up to two numbers: "%d", "%2d", "%02d" among other words. (A width past the
// most is taken as the most, however many digits it is written with.)
std::string fill_trade_format(const std::string& pattern, int a, int b) {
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
            width = std::min(width * 10 + (pattern[i++] - '0'), most_format_width);
        if (i >= pattern.size() || pattern[i] != 'd')
            break;
        std::string digits = std::to_string(next++ == 0 ? a : b);
        while (static_cast<int>(digits.size()) < width)
            digits.insert(digits.begin(), zero ? '0' : ' ');
        out += digits;
    }
    return out;
}

std::string trade_format_problem(const std::string& pattern) {
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        if (pattern[i] != '%')
            continue;
        int width = 0;
        for (++i; i < pattern.size() && pattern[i] >= '0' && pattern[i] <= '9'; ++i)
            width = std::min(width * 10 + (pattern[i] - '0'), most_format_width + 1);
        if (width > most_format_width)
            return core::tr("trade_page.number_padded_most_places",
                            {std::to_string(most_format_width)});
    }
    return {};
}

} // namespace starspeed::games::screens
