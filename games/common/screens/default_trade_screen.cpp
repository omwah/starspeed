// The trading page a pack gets when it gives no layout for it (see default_pages.h): one page, laid
// out for the frame the game runs at. Each list holds the items of every family of the game's list
// under a heading for the family, and the table holds items of any family.

#include "games/common/screens/screens.h"

#include <algorithm>
#include <cstdlib>

namespace starspeed::games::screens {

namespace {

using line = trade_screen::line;

void draw_text(screen_context& ctx, int x, int y, std::string_view text, render::color_index color) {
    render::text_style st;
    st.fg = color;
    ctx.renderer.draw_text({}, ctx.font, st, x, y, text);
}

} // namespace

std::vector<trade_screen::line> trade_screen::lines(bool right) const {
    const auto& items = session_.committed().items();
    return trade_lines(items, [&](int item) {
        return right ? session_.prices().sells[static_cast<std::size_t>(item)] != 0
                     : session_.species_buys(item) && session_.committed().count(item) > 0;
    });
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
            const auto* why = session_.refusal_on_table();
            message_ = why ? *why : "THE OFFER MUST BE WORTH AT LEAST THE REQUEST";
            if (ways_.refused)
                ways_.refused(-1, "deal");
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
        on_right_ = !has_item_line(left) && has_item_line(right);
    }
    settle_line_cursor(left, left_cursor_);
    settle_line_cursor(right, right_cursor_);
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
        if (!is_item_line(now, at))
            return;
        const int item = now[at].item;
        const auto before = session_.refusals();
        const auto status = on_right_ ? session_.request(item) : session_.offer(item);
        message_ = trade_status_message(status);
        // (A refused item says the rule's words, and so does what has just made one refused.)
        if (status == trade::status::refused)
            message_ = *session_.refusal_of(item);
        else if (const auto* why = session_.refusal_new_since(before))
            message_ = *why;
        if (status != trade::status::ok && ways_.refused)
            ways_.refused(item, trade_refusal_word(status));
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
            cursor = next_item_line(list, cursor, -1);
    }
    if (in.pressed("ui.down")) {
        if (!in_buttons_ && next_item_line(list, cursor, 1) == cursor)
            in_buttons_ = true;
        else if (!in_buttons_)
            cursor = next_item_line(list, cursor, 1);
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
    // A click on a list's scroll bar moves the list as a notch of the wheel does, or a page.
    const auto walk = [&](bool side, int way, int lines_moved) {
        auto& at = side ? right_cursor_ : left_cursor_;
        in_buttons_ = false;
        on_right_ = side;
        for (int step = 0; step < lines_moved; ++step)
            at = next_item_line(side ? right : left, at, way);
    };
    constexpr int lines_a_notch = 3;
    bool on_bar = false;
    for (const bool side : {false, true}) {
        const auto bar = list_bar(g, side, side ? right.size() : left.size());
        if (!bar.on(in.pointer_x(), in.pointer_y()))
            continue;
        on_bar = true;
        if (const int press =
                in.code_pressed("mouse:left") ? bar.press(in.pointer_x(), in.pointer_y()) : 0;
            press != 0)
            walk(side, press < 0 ? -1 : 1, press == 2 || press == -2 ? g.rows : lines_a_notch);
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
        const int wheel = ui::list_notches(in);
        if (wheel != 0 && in_rect({x, g.top, g.frame_w, g.frame_h}, in.pointer_x(), in.pointer_y()))
            walk(side, wheel < 0 ? -1 : 1, std::abs(wheel) * lines_a_notch);
        for (int k = 0; !on_bar && k < g.rows && first + static_cast<std::size_t>(k) < rows.size();
             ++k)
            if (in_rect(g.row_band(m, x, k), in.pointer_x(), in.pointer_y())) {
                over = true;
                const auto row = first + static_cast<std::size_t>(k);
                on_heading = !is_item_line(rows, row);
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
    keep_line_in_view(left_first_, left_cursor_, g.rows, left);
    keep_line_in_view(right_first_, right_cursor_, g.rows, right);
    // (Asked here rather than as the screen draws: a mod may be what decides.)
    good_offer_ = session_.acceptable(trade::category::components);
    return screen_action::none();
}

ui::scroll_bar trade_screen::list_bar(const default_trade_geometry& g, bool right,
                                      std::size_t count) const {
    // (Inside the list's panel, at the right of its rows.)
    const auto& m = *metrics_;
    const int w = ui::scroll_bar_width(m.row, 0);
    return {{g.list_x(m, right) + g.frame_w - m.pad - w, g.top + m.pad + m.row, w, g.rows * m.row},
            static_cast<int>(right ? right_first_ : left_first_),
            g.rows,
            static_cast<int>(count)};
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
        // (The rows end short of the scroll bar, where the list has one.)
        const auto bar = list_bar(g, selling, lines.size());
        const int right = bar.needed() ? bar.area.x - 2 : x + frame_w - pd;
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
            const bool usable = selling ? session_.species_sells(item) && !session_.refusal_of(item)
                                        : session_.available(item) > 0;
            const bool here = lit && i == cursor;
            if (here)
                r.fill_rect({}, {c.highlight, render::color_op::replace},
                            {x + pd, y - 1, right - x - pd, row});
            render::text_style st;
            st.fg = here ? c.highlight_text : usable ? c.text : c.dim;
            const int tail_w = r.text_width(ctx.font, tail);
            std::string name = item_name(item);
            const int room = (right - x - pd - 2 - indent - tail_w) / std::max(1, m.glyph);
            if (static_cast<int>(name.size()) > room)
                name.resize(static_cast<std::size_t>(std::max(0, room)));
            r.draw_text({}, ctx.font, st, x + pd + 1 + indent, y, name);
            r.draw_text({}, ctx.font, st, right - 1 - tail_w, y, tail);
        }
        if (!has_item_line(lines))
            draw_text(ctx, x + pd + 1, top + pd + row, "NOTHING", c.dim);
        bar.draw(r, {c.highlight, c.dim});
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
    // A side of the table as words from `x`, broken between items as the room asks, an item the
    // species refuses in the colour of what cannot be had.
    const auto any_refused = [&](const std::vector<int>& items) {
        return std::ranges::any_of(items, [&](int item) { return session_.refusal_of(item); });
    };
    const auto draw_named = [&](const std::vector<int>& items, int x, int& y, int width, int bottom,
                                int lines_left) {
        int at = x;
        for (std::size_t i = 0; i < items.size(); ++i) {
            const auto color = session_.refusal_of(items[i]) ? c.dim : c.text;
            const std::string words = item_name(items[i]) + (i + 1 < items.size() ? ", " : "");
            for (auto part : ui::wrap_text(r, ctx.font, words, width)) {
                if (i + 1 < items.size() && part.ends_with(','))
                    part += ' ';
                if (at > x && at + r.text_width(ctx.font, part) > x + width) {
                    if (--lines_left <= 0)
                        return;
                    at = x, y += row;
                }
                if (y + row > bottom)
                    return;
                draw_text(ctx, at, y, part, color);
                at += r.text_width(ctx.font, part);
            }
        }
        y += row;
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
            if (any_refused(items)) {
                draw_named(items, mx, y, inner, bottom, rows);
                y += row / 2;
                continue;
            }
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
        if (any_refused(table_items(true))) {
            // (One line: what does not fit is left out, as a long line is cut.)
            draw_text(ctx, mg, info_y + 2 * row, "GET: ", c.dim);
            const int from = mg + r.text_width(ctx.font, "GET: ");
            int y = info_y + 2 * row;
            draw_named(table_items(true), from, y, W - mg - from, y + row, 1);
        } else {
            draw_text(ctx, mg, info_y + 2 * row, fit("GET: " + names(table_items(true))), c.dim);
        }
        draw_text(ctx, mg, info_y + 3 * row, fit(casings + "   " + fuel), c.text);
        draw_text(ctx, mg, info_y + 4 * row, fit(said()), c.highlight);
    }

    if (g.wide) {
        r.fill_rect({}, {c.frame, render::color_op::replace}, {mg, g.rule_y, W - 2 * mg, 1});
        draw_default_panel(r, c, g.message_bar);
        std::string words = said();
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
        // (The deal is greyed while something refused is asked for.)
        const bool barred = b == 0 && session_.refusal_on_table();
        st.fg = here     ? c.highlight_text
                : barred ? c.dim
                         : (b == 0 && good_offer_ ? c.highlight : c.text);
        r.draw_text({}, ctx.font, st, x + std::max(0, (button_w - w) / 2), button_y + (button_h - text) / 2,
                    words);
    }
    draw_text(ctx, mg, hint_y, trade_hint, c.dim);
}

} // namespace starspeed::games::screens
