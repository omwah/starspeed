// The trading page a pack gets when it gives no layout for it (see default_pages.h): one page, laid
// out for the frame the game runs at. Each list holds the items of every family of the game's list
// under a heading for the family, and the table holds items of any family.

#include "games/common/screens/screens.h"

#include <algorithm>
#include <cctype>

namespace starspeed::games::screens {

namespace {

using line = trade_screen::line;

void draw_text(screen_context& ctx, int x, int y, std::string_view text, render::color_index color) {
    render::text_style st;
    st.fg = color;
    ctx.renderer.draw_text({}, ctx.font, st, x, y, text);
}

/// A family's name as the heading over its items: in capitals, with the underscores spaces.
std::string heading_words(const std::string& family) {
    std::string out;
    for (const char ch : family)
        out += ch == '_' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return out;
}

bool is_item(const std::vector<line>& lines, std::size_t at) {
    return at < lines.size() && lines[at].item >= 0;
}

/// The item line nearest after (`by` 1) or before (`by` -1) `at`; `at` where there is none.
std::size_t next_item(const std::vector<line>& lines, std::size_t at, int by) {
    for (std::size_t i = at;;) {
        if (by > 0 ? i + 1 >= lines.size() : i == 0)
            return at;
        i = by > 0 ? i + 1 : i - 1;
        if (lines[i].item >= 0)
            return i;
    }
}

/// Puts a cursor on an item line: where it is, or the next one after it, or the last one before it.
void settle_cursor(const std::vector<line>& lines, std::size_t& cursor) {
    if (lines.empty()) {
        cursor = 0;
        return;
    }
    cursor = std::min(cursor, lines.size() - 1);
    if (is_item(lines, cursor))
        return;
    for (std::size_t i = cursor; i < lines.size(); ++i)
        if (lines[i].item >= 0) {
            cursor = i;
            return;
        }
    for (std::size_t i = cursor; i-- > 0;)
        if (lines[i].item >= 0) {
            cursor = i;
            return;
        }
}

/// Scrolls a list's first line so that its cursor is among the `rows` shown, with the heading of the
/// family the cursor is the first item of shown above it (where the page has room for both).
void keep_in_view(std::size_t& first, std::size_t cursor, int rows, const std::vector<line>& lines) {
    const auto shown = static_cast<std::size_t>(std::max(rows, 1));
    if (cursor < first)
        first = cursor;
    if (cursor >= first + shown)
        first = cursor + 1 - shown;
    if (shown >= 2 && first == cursor && cursor > 0 && !is_item(lines, cursor - 1))
        first = cursor - 1;
    first = std::min(first, lines.size() > shown ? lines.size() - shown : 0);
}

bool has_item(const std::vector<line>& lines) {
    return std::ranges::any_of(lines, [](const line& l) { return l.item >= 0; });
}

} // namespace

std::vector<trade_screen::line> trade_screen::lines(bool right) const {
    const auto& items = session_.committed().items();
    std::vector<line> out;
    for (const auto& family : items.families()) {
        bool headed = false;
        for (const int item : items.in_family(family)) {
            const bool listed = right ? session_.prices().sells[static_cast<std::size_t>(item)] != 0
                                      : session_.species_buys(item) && session_.committed().count(item) > 0;
            if (!listed)
                continue;
            if (!headed)
                out.push_back({-1, heading_words(family)});
            headed = true;
            out.push_back({item, {}});
        }
    }
    return out;
}

std::vector<int> trade_screen::table_items(bool requested) const {
    // (With the tables one deal, either category's call gives the same value; the entries are kept
    // by category, parts first.)
    auto out = requested ? session_.requested(trade::category::components)
                         : session_.offered(trade::category::components);
    const auto& more = requested ? session_.requested(trade::category::resources)
                                 : session_.offered(trade::category::resources);
    out.insert(out.end(), more.begin(), more.end());
    return out;
}

std::vector<std::string> trade_screen::button_words() const {
    std::vector<std::string> out{"DEAL", "CLEAR"};
    for (const auto& extra : extras_)
        out.push_back(extra.label);
    return out;
}

screen_action trade_screen::press_button(int button) {
    if (button == 0) {
        const auto d = session_.accept(trade::category::components);
        if (d.accepted) {
            cargo_->goods = session_.committed();
            cargo_->fuel = session_.fuel_level();
            message_ = d.refilled_fuel ? "DEAL DONE - TANK FILLED" : "DEAL DONE";
            if (on_deal_)
                on_deal_(d);
        } else {
            message_ = "THE OFFER MUST BE WORTH AT LEAST THE REQUEST";
        }
        return screen_action::none();
    }
    if (button == 1) {
        session_.cancel(trade::category::components);
        message_ = "TABLE CLEARED";
        return screen_action::none();
    }
    const auto k = static_cast<std::size_t>(button - 2);
    if (k >= extras_.size())
        return screen_action::none();
    const auto& extra = extras_[k];
    message_.clear();
    if (!extra.page.empty()) {
        auto page = ways_.open ? ways_.open(extra.page) : nullptr;
        if (!page) {
            message_ = "THAT PAGE CANNOT BE OPENED HERE";
            return screen_action::none();
        }
        page_pushed_ = true;
        return screen_action::push(std::move(page));
    }
    if (ways_.act)
        ways_.act(extra.action);
    session_.set_holdings(cargo_->goods);
    session_.set_fuel(cargo_->fuel);
    return screen_action::none();
}

void trade_screen::place_cursors() {
    const auto left = lines(false), right = lines(true);
    if (!placed_) {
        // (The page opens on the first heading's rows: the first of the two lists that has any.)
        placed_ = true;
        on_right_ = !has_item(left) && has_item(right);
    }
    settle_cursor(left, left_cursor_);
    settle_cursor(right, right_cursor_);
}

screen_action trade_screen::update_pack_page(screen_context& ctx) {
    if (page_pushed_) {
        // Back from a page a button opened: what the ship holds may have changed (the engine room).
        page_pushed_ = false;
        session_.set_holdings(cargo_->goods);
        session_.set_fuel(cargo_->fuel);
    }
    const auto& m = *metrics_;
    const int buttons = static_cast<int>(2 + extras_.size());
    const auto g = default_trade_geometry_for(m, buttons);
    place_cursors();
    const auto left = lines(false);
    const auto right = lines(true);
    auto& cursor = on_right_ ? right_cursor_ : left_cursor_;
    const auto& list = on_right_ ? right : left;

    const auto put = [&] {
        // (Read again: the pointer may have moved the cursor to the other list.)
        const auto& now = on_right_ ? right : left;
        const auto at = on_right_ ? right_cursor_ : left_cursor_;
        if (!is_item(now, at))
            return;
        const int item = now[at].item;
        const auto status = on_right_ ? session_.request(item) : session_.offer(item);
        message_ = trade_status_message(status);
    };

    const auto& in = ctx.input;
    if (in.pressed("ui.back"))
        return screen_action::pop();
    // The page is moved with the arrows alone: up and down in a list (down from its last entry
    // reaches the buttons under the lists; headings are passed over), left and right between the
    // lists, or between the buttons, and the choosing key does what the entry or the button says.
    if (in.pressed("ui.up")) {
        if (in_buttons_)
            in_buttons_ = false;
        else
            cursor = next_item(list, cursor, -1);
    }
    if (in.pressed("ui.down")) {
        if (!in_buttons_ && next_item(list, cursor, 1) == cursor)
            in_buttons_ = true;
        else if (!in_buttons_)
            cursor = next_item(list, cursor, 1);
    }
    if (in.pressed("ui.left")) {
        if (in_buttons_)
            button_ = std::max(button_ - 1, 0);
        else
            on_right_ = false;
    }
    if (in.pressed("ui.right")) {
        if (in_buttons_)
            button_ = std::min(button_ + 1, buttons - 1);
        else
            on_right_ = true;
    }
    // The pointer: over a line of a list or a button it points there, and a click does what the
    // choosing key does there; a click anywhere else (on a heading too) does nothing, and a notch of
    // the wheel moves the list under the pointer three lines.
    const bool moved = in.pointer_dx() != 0 || in.pointer_dy() != 0;
    const bool click = in.code_pressed("mouse:left") && in.pressed("ui.select");
    bool over = false, on_heading = false;
    for (int b = 0; b < buttons && !over; ++b)
        if (in_rect(g.button(m, b), in.pointer_x(), in.pointer_y())) {
            over = true;
            if (moved || click)
                in_buttons_ = true, button_ = b;
        }
    for (const bool side : {false, true}) {
        if (over)
            break;
        const auto& rows = side ? right : left;
        auto& at = side ? right_cursor_ : left_cursor_;
        auto& first = side ? right_first_ : left_first_;
        const int x = g.list_x(m, side);
        const int wheel = static_cast<int>(in.code_pressed("mouse:wheel_down")) -
                          static_cast<int>(in.code_pressed("mouse:wheel_up"));
        if (wheel != 0 && in_rect({x, g.top, g.frame_w, g.frame_h}, in.pointer_x(), in.pointer_y())) {
            in_buttons_ = false;
            on_right_ = side;
            for (int step = 0; step < 3; ++step)
                at = next_item(rows, at, wheel);
        }
        for (int k = 0; k < g.rows && first + static_cast<std::size_t>(k) < rows.size(); ++k)
            if (in_rect(g.row_band(m, x, k), in.pointer_x(), in.pointer_y())) {
                over = true;
                const auto row = first + static_cast<std::size_t>(k);
                on_heading = !is_item(rows, row);
                if (!on_heading && (moved || click)) {
                    in_buttons_ = false;
                    on_right_ = side;
                    at = row;
                }
                break;
            }
    }
    if (in.pressed("ui.select") && !(click && (!over || on_heading))) {
        if (!in_buttons_)
            put();
        else
            return press_button(button_);
    }
    keep_in_view(left_first_, left_cursor_, g.rows, left);
    keep_in_view(right_first_, right_cursor_, g.rows, right);
    // (Asked here rather than as the screen draws: a mod may be what decides.)
    good_offer_ = session_.acceptable(trade::category::components);
    return screen_action::none();
}

void trade_screen::draw_default(screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& m = *metrics_;
    const int W = m.space.width, mg = m.margin, pd = m.pad, row = m.row, text = m.text;
    const auto& c = ctx.colors;
    r.clear(0, c.background);
    place_cursors();
    const auto title = "TRADE WITH " + species_;
    const int buttons = static_cast<int>(2 + extras_.size());
    const auto g = default_trade_geometry_for(m, buttons);
    const int top = g.top, hint_y = g.hint_y, button_y = g.button_y, button_h = g.button_h,
              frame_h = g.frame_h, rows = g.rows, frame_w = g.frame_w;
    if (g.wide) {
        draw_default_panel(r, c, g.title_bar);
        draw_text(ctx,
                  g.title_bar.x + std::max(pd, (g.title_bar.w - r.text_width(ctx.font, title)) / 2),
                  g.title_bar.y + pd, title, c.highlight);
    } else {
        draw_text(ctx, std::max(mg, (W - r.text_width(ctx.font, title)) / 2), mg, title, c.highlight);
    }
    const int indent = m.glyph;
    const auto draw_list = [&](const std::vector<line>& lines, std::size_t cursor, std::size_t first,
                               bool active, int x, bool selling) {
        const bool lit = active && !in_buttons_;
        draw_default_panel(r, c, {x, top, frame_w, frame_h}, active);
        draw_text(ctx, x + pd + 1, top + pd, selling ? "THEY SELL" : "YOU OFFER", c.dim);
        const auto shown = static_cast<std::size_t>(rows);
        for (std::size_t i = first; i < lines.size() && i < first + shown; ++i) {
            const int y = top + pd + row + static_cast<int>(i - first) * row;
            if (lines[i].item < 0) {
                // (A heading: not a line to choose, so no highlight, and the words in the title's colour.)
                draw_text(ctx, x + pd + 1, y, lines[i].words, c.highlight);
                continue;
            }
            const int item = lines[i].item;
            const int price = selling ? session_.prices().sells[static_cast<std::size_t>(item)]
                                      : session_.prices().buys[static_cast<std::size_t>(item)];
            const std::string tail = selling ? " " + std::to_string(price)
                                             : " x" + std::to_string(session_.available(item)) + " " +
                                                   std::to_string(price);
            const bool usable = selling ? session_.species_sells(item) : session_.available(item) > 0;
            const bool here = lit && i == cursor;
            if (here)
                r.fill_rect({}, {c.highlight, render::color_op::replace},
                            {x + pd, y - 1, frame_w - 2 * pd, row});
            render::text_style st;
            st.fg = here ? c.highlight_text : usable ? c.text : c.dim;
            const int tail_w = r.text_width(ctx.font, tail);
            std::string name = item_name(item);
            const int room = (frame_w - 2 * pd - 2 - indent - tail_w) / std::max(1, m.glyph);
            if (static_cast<int>(name.size()) > room)
                name.resize(static_cast<std::size_t>(std::max(0, room)));
            r.draw_text({}, ctx.font, st, x + pd + 1 + indent, y, name);
            r.draw_text({}, ctx.font, st, x + frame_w - pd - 1 - tail_w, y, tail);
        }
        if (!has_item(lines))
            draw_text(ctx, x + pd + 1, top + pd + row, "NOTHING", c.dim);
        // Arrow heads at the right of the panel's heading line say that the list goes on: the one at the
        // right up, the one before it down (kept out of the rows, whose figures run to the frame).
        const int head = std::max(m.glyph, row);
        if (first > 0)
            draw_default_arrow(r, {x + frame_w - pd - head, top + pd, head, row}, true, c.dim);
        if (first + shown < lines.size())
            draw_default_arrow(r, {x + frame_w - pd - 2 * head - pd, top + pd, head, row}, false, c.dim);
    };
    draw_list(lines(false), left_cursor_, left_first_, !on_right_, g.list_x(m, false), false);
    draw_list(lines(true), right_cursor_, right_first_, on_right_, g.list_x(m, true), true);

    const auto kind = trade::category::components;
    const int offered = session_.offered_value(kind), requested = session_.requested_value(kind);
    const auto names = [&](const std::vector<int>& items) {
        std::string out;
        for (int item : items)
            out += (out.empty() ? "" : ", ") + item_name(item);
        return out.empty() ? std::string("-") : out;
    };
    const int currency = session_.committed().items().currency_item();
    const std::string casings =
        "CASINGS: " + std::to_string(currency < 0 ? 0 : session_.available(currency));
    const std::string fuel = "FUEL: " + std::to_string(session_.fuel_level());
    const std::string table_line = "TABLE: YOU OFFER " + std::to_string(offered) + "  THEY ASK " +
                                   std::to_string(requested);
    if (g.wide) {
        // The table between the lists: what is offered and asked for, what is on it, and what the
        // ship holds, as many lines as the panel has room for.
        draw_default_panel(r, c, g.middle);
        const int mx = g.middle.x + pd + 1, inner = g.middle.w - 2 * pd - 2;
        int y = g.middle.y + pd;
        const int bottom = g.middle.y + g.middle.h - pd - 2 * row;
        draw_text(ctx, mx, y, "ON THE TABLE", c.dim);
        y += row;
        draw_text(ctx, mx, y, "YOU OFFER " + std::to_string(offered), good_offer_ ? c.highlight : c.text);
        y += row;
        draw_text(ctx, mx, y, "THEY ASK " + std::to_string(requested), good_offer_ ? c.highlight : c.text);
        y += 2 * row;
        for (const auto& [heading, items] :
             {std::pair{"GIVE", table_items(false)}, std::pair{"GET", table_items(true)}}) {
            draw_text(ctx, mx, y, heading, c.dim);
            y += row;
            for (const auto& words : ui::wrap_text(r, ctx.font, names(items), inner)) {
                if (y + row > bottom)
                    break;
                draw_text(ctx, mx, y, words, c.text);
                y += row;
            }
            y += row / 2;
        }
        draw_text(ctx, mx, g.middle.y + g.middle.h - pd - 2 * row, casings, c.text);
        draw_text(ctx, mx, g.middle.y + g.middle.h - pd - row, fuel, c.text);
    } else {
        const int chars = std::max(8, (W - 2 * mg) / std::max(1, m.glyph));
        const auto fit = [&](std::string words) {
            if (static_cast<int>(words.size()) > chars)
                words.resize(static_cast<std::size_t>(chars));
            return words;
        };
        const int info_y = g.info_y;
        draw_text(ctx, mg, info_y, fit(table_line), good_offer_ ? c.highlight : c.text);
        draw_text(ctx, mg, info_y + row, fit("GIVE: " + names(table_items(false))), c.dim);
        draw_text(ctx, mg, info_y + 2 * row, fit("GET: " + names(table_items(true))), c.dim);
        draw_text(ctx, mg, info_y + 3 * row, fit(casings + "   " + fuel), c.text);
        draw_text(ctx, mg, info_y + 4 * row, fit(message_), c.highlight);
    }

    if (g.wide) {
        r.fill_rect({}, {c.frame, render::color_op::replace}, {mg, g.rule_y, W - 2 * mg, 1});
        draw_default_panel(r, c, g.message_bar);
        std::string words = message_;
        const int room = (g.message_bar.w - 2 * pd - 2) / std::max(1, m.glyph);
        if (static_cast<int>(words.size()) > room)
            words.resize(static_cast<std::size_t>(std::max(0, room)));
        draw_text(ctx, g.message_bar.x + pd + 1, g.message_bar.y + (g.message_bar.h - text) / 2, words,
                  c.highlight);
    }
    const auto labels = button_words();
    const int button_w = g.button_w;
    for (int b = 0; b < buttons; ++b) {
        const int x = g.button(m, b).x;
        const bool here = in_buttons_ && b == button_;
        if (here) {
            r.fill_rect({}, {c.highlight, render::color_op::replace}, {x, button_y, button_w, button_h});
        } else {
            r.fill_rect({}, {c.button, render::color_op::replace}, {x, button_y, button_w, button_h});
            ui::draw_frame(r, {}, {x, button_y, button_w, button_h}, c.frame);
        }
        std::string words = labels[static_cast<std::size_t>(b)];
        // (Words wider than the button are cut at its edge.)
        while (words.size() > 1 && r.text_width(ctx.font, words) > button_w - 2)
            words.pop_back();
        const int w = r.text_width(ctx.font, words);
        render::text_style st;
        st.fg = here ? c.highlight_text : (b == 0 && good_offer_ ? c.highlight : c.text);
        r.draw_text({}, ctx.font, st, x + std::max(0, (button_w - w) / 2), button_y + (button_h - text) / 2,
                    words);
    }
    draw_text(ctx, mg, hint_y, trade_hint, c.dim);
}

} // namespace starspeed::games::screens
