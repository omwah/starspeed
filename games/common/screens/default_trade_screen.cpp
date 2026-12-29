// The trading page a pack gets when it gives no layout for it. Over a room it is one panel at the
// side, with every good on a line of its own, and the room stays in view; with no room behind it,
// it is a framed page of its own: what the ship has, the table, and what they have. (Where the page
// is too small for those three side by side, the frame holds the one list.) Everything the player
// works is a control of the interface (games/common/ui/controls.h); this file says what is on the
// page, draws what is inside the lines, and tells the session what was asked.

#include "games/common/art/builtin_art.h"
#include "games/common/screens/page_draw.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/controls.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <tuple>
#include <utility>

namespace starspeed::games::screens {

namespace {

using render::rect;

/// A good as the page tells it.
struct good {
    int item = -1;
    int aboard = 0;         ///< of it, not on the table
    int pays = 0, asks = 0; ///< 0: they do not buy it, or do not sell it
    int give = 0, take = 0; ///< on the table
    bool can_give = false, can_take = false;
};

/// The number after the ':' of a control's own name ("take:12"), and what is before it.
std::pair<std::string_view, int> parts_of(std::string_view id) {
    if (const auto at = id.rfind('/'); at != std::string_view::npos)
        id.remove_prefix(at + 1);
    const auto at = id.find(':');
    if (at == std::string_view::npos)
        return {id, -1};
    return {id.substr(0, at), std::atoi(std::string(id.substr(at + 1)).c_str())};
}

std::string named(std::string_view what, int number) {
    return std::string(what) + ":" + std::to_string(number);
}

/// Buttons of these widths laid in rows in `room`: alike in one row where they fit so, else as many
/// to a row as fit, each row filled. With `one_row` they are in one whatever they need.
struct button_rows {
    struct place {
        int x = 0, w = 0, row = 0;
    };
    int rows = 1;
    std::vector<place> at;
};
button_rows rows_of_buttons(const std::vector<int>& widths, int room, int gap, int most,
                            bool one_row) {
    const int n = static_cast<int>(widths.size());
    const int widest = widths.empty() ? 1 : *std::ranges::max_element(widths);
    const int alike = (room - (n - 1) * gap) / std::max(1, n);
    button_rows out;
    if (widest <= alike || one_row) {
        const int w = std::min(alike, std::max(most, widest));
        const int left = (room - n * w - (n - 1) * gap) / 2;
        for (int i = 0; i < n; ++i)
            out.at.push_back({left + i * (w + gap), w, 0});
        return out;
    }
    out.rows = 0;
    for (int from = 0; from < n;) {
        int to = from, used = 0;
        while (to < n && (to == from || used + gap + widths[static_cast<std::size_t>(to)] <= room))
            used += (to > from ? gap : 0) + std::min(room, widths[static_cast<std::size_t>(to)]),
                ++to;
        const int over = std::max(0, room - used), each = over / (to - from);
        int x = 0;
        for (int i = from; i < to; ++i) {
            const int own = std::min(room, widths[static_cast<std::size_t>(i)]);
            const int w = i + 1 == to ? room - x : own + each;
            out.at.push_back({x, w, out.rows});
            x += w + gap;
        }
        ++out.rows;
        from = to;
    }
    return out;
}

} // namespace

/// What the page keeps between the ticks.
struct trade_screen::pack_page {
    default_metrics metrics;
    ui::page_scheme scheme;
    ui::scheme_finder finder;
    std::optional<ui::screen_backdrop> under;
    supply::trade_page_words words;
    bool tells_fuel = true;
    std::function<std::shared_ptr<const content::image>(const trade::item&)> find_picture;
    std::map<int, std::shared_ptr<const content::image>> own_pictures;

    ui::control_set controls;
    kept_pictures kept;
    ui::control_theme theme = ui::default_theme(); ///< the colours it is being drawn in
    std::string list_focus; ///< the last good that had the focus, in a list or on the table
    std::string left_focus, right_focus; ///< the last of each of the two lists
    enum class tone : std::uint8_t { plain, good, bad } said_as = tone::plain;

    /// The page as it was last laid out.
    struct places {
        bool ledger = false; ///< one list, not two and a table
        bool framed = false; ///< the page has the display to itself
        /// What a page of very few lines goes without: 1, a sentence of more than two lines; 2, the
        /// totals; 3, the title; 4, more than one row of buttons.
        int without = 0;
        int text = 9, unit = 12, row = 19, gap = 4, corner = 12;
        rect panel{};
        int x = 0, w = 0; ///< inside the panel
        int title_y = 0, heads_y = 0, totals_y = 0, said_y = 0;
        std::vector<std::string> said;
        int said_rows = 1; ///< the lines kept for it, whatever it says, so that nothing moves
        // The one list: its columns end at these, and the last starts and is as wide as told.
        int aboard = 0, pays = 0, asks = 0, trade_x = 0, trade_w = 0, icon = 0;
        bool short_heads = false;
        rect list{};
        // The two lists and the table.
        rect left{}, right{}, middle{}, give{}, take{}, bar{};
        int head_h = 0, price_w = 0, fuel_y = 0;
        friend bool operator==(const places&, const places&) = default;
    } at;
    std::vector<good> goods; ///< by the item's number
    std::set<int> cut;       ///< the items whose names their lines have no room for
    int most_lines = 0; ///< the most lines the one list has had, which its panel stays as high as
    bool laid = false;
    /// Every refusal the page may have to say: those the game's rows have, and those met here.
    std::set<std::string> refusals;
    /// How many lines the longest of the page's sentences takes, by the room for it, the size of
    /// the words, how many refusals there are and the room the names have.
    std::map<std::tuple<int, int, std::size_t, int>, std::size_t> longest;
    std::pair<std::string, int> gone; ///< the good whose last was just taken off the table

    int u(int twelfths) const { return std::max(1, twelfths * at.unit / 12); }
};

void trade_screen::set_page_metrics(const default_metrics& metrics) {
    page_ = std::make_shared<pack_page>();
    page_->metrics = metrics;
    session_.set_one_table(true);
}
core::layout_space trade_screen::layout() const {
    return !page_         ? core::layout_space{}
           : page_->under ? page_->under->space
                          : page_->metrics.space;
}
void trade_screen::set_menu_scheme(ui::page_scheme scheme) {
    if (!page_)
        return;
    page_->finder = ui::scheme_finder(scheme);
    page_->scheme = std::move(scheme);
}
void trade_screen::set_words(const supply::trade_page_words& words) {
    if (page_)
        page_->words = words;
}
void trade_screen::set_tells_fuel(bool tells) {
    if (page_)
        page_->tells_fuel = tells;
}
void trade_screen::set_refusal_words(const std::vector<std::string>& words) {
    if (page_)
        page_->refusals.insert(words.begin(), words.end());
}
void trade_screen::set_item_pictures(
    std::function<std::shared_ptr<const content::image>(const trade::item&)> find) {
    if (page_)
        page_->find_picture = std::move(find);
}
void trade_screen::opens_over(ui::screen_backdrop under) {
    if (page_ && under.draw && under.font)
        page_->under = std::move(under);
}
const ui::control_set* trade_screen::controls() const {
    return page_ ? &page_->controls : nullptr;
}
bool trade_screen::one_list() const {
    return page_ && page_->at.ledger;
}
bool trade_screen::over_a_screen() const {
    return page_ && page_->under;
}

const content::image* trade_screen::picture_of(int item) {
    auto& page = *page_;
    const auto& one = session_.committed().items().at(item);
    auto [at, fresh] = page.own_pictures.try_emplace(item);
    if (fresh && page.find_picture)
        at->second = page.find_picture(one);
    if (at->second)
        return at->second.get();
    for (const auto& name : {one.id, one.family})
        if (const auto* built = art::builtin_picture("goods/" + name))
            return built;
    return art::builtin_picture(one.kind == trade::item_kind::tank     ? "goods/fuel"
                                : one.kind == trade::item_kind::fitted ? "goods/part"
                                                                       : "goods/crate");
}

std::vector<trade_screen::line> trade_screen::lines(bool right) const {
    const auto& items = session_.committed().items();
    auto out = trade_lines(items, [&](int item) {
        return right ? session_.prices().sells[static_cast<std::size_t>(item)] != 0
                     : session_.species_buys(item) && session_.committed().count(item) > 0;
    });
    name_headings(out);
    return out;
}

std::vector<trade_screen::line> trade_screen::all_lines() const {
    auto out = trade_lines(session_.committed().items(), [&](int item) {
        return session_.prices().sells[static_cast<std::size_t>(item)] != 0 ||
               (session_.species_buys(item) && session_.committed().count(item) > 0);
    });
    name_headings(out);
    return out;
}

void trade_screen::name_headings(std::vector<line>& lines) {
    // ("SHIP STORES", as the original games' kind of page has it, is "Ship stores" here.)
    for (auto& one : lines)
        if (one.item < 0)
            for (std::size_t i = 1; i < one.words.size(); ++i)
                one.words[i] =
                    static_cast<char>(std::tolower(static_cast<unsigned char>(one.words[i])));
}

std::vector<std::string> trade_screen::button_words() const {
    const supply::trade_page_words usual;
    const auto& words = page_ ? page_->words : usual;
    std::vector<std::string> out{words.deal, words.clear};
    for (const auto& extra : extras_)
        out.push_back(extra.label);
    out.push_back(words.leave);
    return out;
}

void trade_screen::say(std::string words, int as) {
    message_ = std::move(words);
    page_->said_as = static_cast<pack_page::tone>(as);
}

screen_action trade_screen::press_button(int button) {
    constexpr int plain = 0, good_news = 1, bad = 2;
    const auto& words = page_->words;
    const auto kind = trade::category::components; // (the two tables are one deal)
    if (button == 0) {
        const auto d = session_.accept(kind);
        if (d.accepted) {
            cargo_->goods = session_.committed();
            cargo_->fuel = session_.fuel_level();
            say(d.refilled_fuel ? words.done_filled : words.done, good_news);
            if (on_deal_)
                on_deal_(d);
            // (Whoever was told of the deal may have changed what the ship holds.)
            session_.set_holdings(cargo_->goods);
            session_.set_fuel(cargo_->fuel);
        } else {
            const auto* why = session_.refusal_on_table();
            say(why ? *why : state_words(), bad);
            if (ways_.refused)
                ways_.refused(-1, "deal");
        }
        return screen_action::none();
    }
    if (button == 1) {
        session_.cancel(kind);
        say({}, plain);
        return screen_action::none();
    }
    const auto k = static_cast<std::size_t>(button - 2);
    if (k >= extras_.size())
        return screen_action::pop();
    const auto& extra = extras_[k];
    say({}, plain);
    if (!extra.page.empty()) {
        auto page = ways_.open ? ways_.open(extra.page) : nullptr;
        if (!page) {
            say(words.no_page, bad);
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

bool trade_screen::take_back(int item, bool requested) {
    const auto kind = session_.committed().items().category_of(item);
    const auto& on = requested ? session_.requested(kind) : session_.offered(kind);
    const auto last = std::ranges::find(on.rbegin(), on.rend(), item);
    if (last == on.rend())
        return false;
    say({}, 0);
    return session_.take_back(kind, requested, static_cast<std::size_t>(on.rend() - last) - 1);
}

void trade_screen::put_on_table(int item, bool requested) {
    const auto before = session_.refusals();
    const auto status = requested ? session_.request(item) : session_.offer(item);
    const auto& w = page_->words;
    constexpr int plain = 0, bad = 2;
    switch (status) {
    case trade::status::ok:
        // (A good may make them refuse another that is on the table already.)
        if (const auto* why = session_.refusal_new_since(before))
            say(*why, bad);
        else
            say({}, plain);
        break;
    case trade::status::refused:
        say(*session_.refusal_of(item), bad);
        break;
    case trade::status::none_left:
        say(w.none_left, bad);
        break;
    case trade::status::table_full:
        say(w.table_full, bad);
        break;
    case trade::status::fuel_unavailable:
        say(w.tank_full, bad);
        break;
    default:
        say(requested ? w.not_sold : w.not_bought, bad);
        break;
    }
    if (status != trade::status::ok && ways_.refused)
        ways_.refused(item, trade_refusal_word(status));
}

void trade_screen::adjust(int item, int by) {
    // (One less asked for is one given back before it is one offered, and the other way round.)
    if (!take_back(item, by < 0))
        put_on_table(item, by > 0);
}

/// What one side of the table holds of an item.
static int count_on(const trade::session& s, int item, bool requested) {
    const auto kind = s.committed().items().category_of(item);
    const auto& on = requested ? s.requested(kind) : s.offered(kind);
    return static_cast<int>(std::ranges::count(on, item));
}

void trade_screen::one_more(int item) {
    if (count_on(session_, item, true) > 0)
        put_on_table(item, true);
    else if (count_on(session_, item, false) > 0)
        put_on_table(item, false);
    else
        put_on_table(item, !(session_.species_buys(item) && session_.available(item) > 0));
}

std::string trade_screen::state_words() const {
    const auto& w = page_->words;
    const auto kind = trade::category::components;
    const int give = session_.offered_value(kind), take = session_.requested_value(kind);
    const bool any = !table_items(false).empty() || !table_items(true).empty();
    if (!any)
        return w.choose;
    if (good_offer_)
        return w.fair;
    if (take > give)
        return w.offer_more + std::to_string(take - give) + w.offer_more_end;
    return table_items(true).empty() ? w.take_something : w.want_more;
}

std::vector<int> trade_screen::table_items(bool requested) const {
    // (With the tables one deal, the entries are still kept by category, parts first.)
    auto out = requested ? session_.requested(trade::category::components)
                         : session_.offered(trade::category::components);
    const auto& more = requested ? session_.requested(trade::category::resources)
                                 : session_.offered(trade::category::resources);
    out.insert(out.end(), more.begin(), more.end());
    return out;
}

std::string trade_screen::sentence(bool& bad) const {
    const auto& page = *page_;
    bad = false;
    if (!message_.empty()) {
        bad = page.said_as == pack_page::tone::bad;
        return message_;
    }
    if (const auto* why = session_.refusal_on_table()) {
        bad = true;
        return *why;
    }
    const auto [what, item] = parts_of(page.controls.focus());
    if (item < 0)
        return state_words();
    if (what == "give" || what == "take")
        return item_name(item) + ". " + page.words.take_back;
    if (const auto* why = session_.refusal_of(item)) {
        bad = true;
        return *why;
    }
    // (A name the line has no room for is told whole here.)
    return page.cut.contains(item) ? item_name(item) + ". " + state_words() : state_words();
}

int trade_screen::sentence_rows(const render::renderer& r, const content::font& font, int room,
                                int names_room, int most) {
    auto& page = *page_;
    for (const auto& one : session_.refusals())
        page.refusals.insert(one.message);
    const std::tuple key{room, font.rows_in_units(), page.refusals.size(), names_room};
    auto [at, fresh] = page.longest.try_emplace(key, 1);
    if (fresh) {
        const auto& w = page.words;
        const auto see = [&](const std::string& words) {
            at->second = std::max(at->second, ui::wrap_text(r, font, words, room).size());
        };
        const std::vector<std::string> states{w.choose, w.fair,
                                              w.offer_more + "9999" + w.offer_more_end,
                                              w.take_something, w.want_more};
        for (const auto* words : {&w.done, &w.done_filled, &w.none_left, &w.table_full,
                                  &w.tank_full, &w.not_sold, &w.not_bought, &w.no_page})
            see(*words);
        for (const auto& words : states)
            see(words);
        for (const auto& words : page.refusals)
            see(words);
        // (A name with no room on its line is told before how the deal stands.)
        for (const auto& g : page.goods) {
            if (g.pays == 0 && g.asks == 0)
                continue;
            const auto name = item_name(g.item) + ". ";
            if (!page.at.ledger)
                see(name + w.take_back);
            if (r.text_width(font, item_name(g.item)) > names_room)
                for (const auto& words : states)
                    see(name + words);
        }
    }
    return std::min(most, static_cast<int>(at->second));
}

const content::font& trade_screen::page_font(const screen_context& ctx) const {
    return page_->under ? page_->under->font(ctx) : ctx.font;
}

// ------------------------------------------------------------------------------------ laying out

void trade_screen::place_parts(const render::renderer& r, const content::font& font) {
    auto& page = *page_;
    auto& at = page.at;
    const auto space = layout();
    const int W = space.width, H = space.height;
    const auto wide = [&](std::string_view words) { return r.text_width(font, words); };
    at = {};
    at.text = std::max(1, font.rows_in_units());
    const int glyph = std::max(1, wide("M"));
    // (A page of few lines keeps less room round everything.)
    const bool tight = H < 24 * at.text;
    at.unit = tight ? std::max(6, at.text * 2 / 3) : at.text;
    at.row = at.text + (tight ? 4 : std::max(4, at.text * 7 / 12));
    at.gap = tight ? 3 : 5;
    at.framed = !page.under;
    at.ledger = page.under || W < 44 * glyph || H < 20 * at.text;
    at.corner = page.u(12);

    const auto& items = session_.committed().items();
    const auto& w = page.words;
    page.goods.assign(items.size(), {});
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        auto& g = page.goods[static_cast<std::size_t>(i)];
        g.item = i;
        g.aboard = items.is_tank(i) ? session_.fuel_level() : session_.available(i);
        g.pays = session_.prices().buys[static_cast<std::size_t>(i)];
        g.asks = session_.prices().sells[static_cast<std::size_t>(i)];
        g.give = count_on(session_, i, false), g.take = count_on(session_, i, true);
        g.can_give = session_.species_buys(i) && session_.available(i) > 0;
        g.can_take = session_.species_sells(i) && !session_.refusal_of(i);
    }
    const auto widest = [&](std::string_view head, auto&& number) {
        int out = wide(head);
        for (const auto& g : page.goods)
            out = std::max(out, wide(std::to_string(number(g))));
        return out;
    };

    // The buttons and the sentence, from the bottom.
    std::vector<int> labels;
    const int pad = std::max(3, at.text / 3);
    for (const auto& words : button_words())
        labels.push_back(wide(words) + 4 * pad + 2);
    const auto height_of = [&](const button_rows& b) {
        return b.rows * (at.row - 1) + (b.rows - 1) * at.gap;
    };
    bool bad = false;
    const auto sentence_in = [&](int room, std::size_t most) {
        return wrap_to(r, font, sentence(bad), room, most);
    };

    if (!at.ledger) {
        const int m = page.u(8);
        at.panel = {m, m, W - 2 * m, H - 2 * m};
        at.x = m + page.u(12), at.w = W - 2 * at.x;
        at.title_y = m + page.u(9);
        const int top = at.title_y + at.text + page.u(8);
        const auto buttons = rows_of_buttons(labels, at.w, at.gap + 3, 10 * at.text, false);
        const int button_y = m + at.panel.h - page.u(12) - height_of(buttons);
        const int lw = (at.w - 2 * page.u(8)) * 36 / 100, mw = at.w - 2 * page.u(8) - 2 * lw;
        at.price_w = widest("", [](const good& g) { return std::max(g.pays, g.asks); });
        // (The least a name can have: on a line with a count, beside a scroll bar.)
        const int names_room = lw - 2 * page.u(4) - ui::scroll_bar_width(at.row - 1, lw / 8) -
                               at.gap - at.row - at.price_w - wide("x99") - page.u(28);
        at.said_rows = sentence_rows(r, font, at.w, names_room, 4);
        at.said = sentence_in(at.w, static_cast<std::size_t>(at.said_rows));
        at.said_y = button_y - page.u(6) - at.said_rows * at.text;
        const int bottom = at.said_y - page.u(6), h = bottom - top;
        at.left = {at.x, top, lw, h};
        at.right = {at.x + at.w - lw, top, lw, h};
        at.middle = {at.x + lw + page.u(8), top, mw, h};
        at.head_h = at.text + page.u(6);
        // The table: a half for each side, the bar, and what is told of the ship under it.
        const auto& t = at.middle;
        const int foot = page.u(22) + (table_foot().empty() ? 0 : at.text);
        const int half = (h - at.head_h - foot) / 2, head = at.text + page.u(3);
        at.give = {t.x + page.u(7), top + at.head_h + head, mw - 2 * page.u(7),
                   std::max(1, half - head - page.u(5))};
        at.take = at.give;
        at.take.y += half;
        at.bar = {t.x + page.u(12), top + h - foot + page.u(4), mw - 2 * page.u(12), page.u(10)};
        at.fuel_y = at.bar.y + at.bar.h + page.u(4);
        return;
    }

    // The one list. Its columns are as wide as what is in them, and its page as its goods' names
    // need, up to about two thirds of a wide room; a page short of room does without the pictures
    // and the count aboard rather than without the names.
    const int edge = tight ? page.u(9) : page.u(12);
    const int most = at.framed         ? W - 2 * page.u(6)
                     : W >= 40 * glyph ? std::max(W * 68 / 100, std::min(W - 12, 36 * glyph))
                                       : W - 4;
    const auto lines = all_lines();
    int names = wide(w.goods);
    for (const auto& line : lines)
        names = std::max(names, line.item < 0 ? 0 : wide(item_name(line.item)));
    const int bar_w = ui::scroll_bar_width(at.row - 1, W / 8) + at.gap;
    int most_count = 9;
    for (const auto& g : page.goods)
        most_count = std::max({most_count, g.give, g.take});
    const auto amount = std::to_string(most_count);
    const int arrows = 2 * (page.u(4) + 4);
    at.trade_w =
        std::max({wide(w.trade), wide(w.give + amount) + arrows, wide(w.take + amount) + arrows});
    const int mark = page.u(9); // (where the mark of the focus is)
    struct shape {
        bool icons, long_heads, aboard, close;
    };
    const shape shapes[] = {{true, true, true, false},
                            {true, false, true, false},
                            {false, false, true, false},
                            {false, false, false, false},
                            {false, false, false, true}};
    int columns = 0, room = 0, between = 0;
    int aboard_w = 0, pays_w = 0, asks_w = 0;
    for (const auto& s : shapes) {
        between = s.close ? std::max(3, glyph / 2) : std::max(glyph, page.u(12));
        at.icon = s.icons ? at.row - 1 : 0;
        at.short_heads = !s.long_heads;
        aboard_w = s.aboard ? between + widest(s.long_heads ? w.aboard : w.aboard_short,
                                               [](const good& g) { return g.aboard; })
                            : 0;
        pays_w = between + widest(w.pays, [](const good& g) { return g.pays; });
        asks_w = between + widest(w.asks, [](const good& g) { return g.asks; });
        columns =
            mark + at.icon + aboard_w + pays_w + asks_w + between + at.trade_w + bar_w + page.u(4);
        room = most - 2 * edge - columns;
        if (room >= std::min(names, 9 * glyph))
            break;
    }
    at.w = std::min(most - 2 * edge, columns + std::max(names, 12 * glyph));
    if (at.framed)
        at.w = std::min(most - 2 * edge, std::max(at.w, W - 2 * page.u(6) - 2 * edge));
    const int margin = at.framed ? page.u(6) : tight ? 2 : page.u(12);
    button_rows buttons;
    int head = 0, foot = 0, rows = 0;
    for (at.without = 0; at.without <= 4; ++at.without) {
        buttons = rows_of_buttons(labels, at.w, at.gap, at.w, at.without >= 4);
        at.said_rows = sentence_rows(r, font, at.w - page.u(6), at.w - columns - page.u(9),
                                     at.without >= 1 ? 2 : 4);
        at.said = sentence_in(at.w - page.u(6), static_cast<std::size_t>(at.said_rows));
        head = edge + (at.without >= 3 ? 0 : at.text + page.u(4) + 1 + page.u(4)) + at.text +
               page.u(3);
        foot = page.u(4) + 1 + page.u(5) + (at.without >= 2 ? 0 : at.text + page.u(5)) +
               at.said_rows * at.text + page.u(6) + height_of(buttons) + edge;
        rows = (H - 2 * margin - head - foot) / at.row;
        if (rows >= std::min(2, static_cast<int>(lines.size())))
            break;
    }
    at.without = std::min(at.without, 4);
    page.most_lines = std::max(page.most_lines, static_cast<int>(lines.size()));
    rows = std::clamp(rows, 1, std::max(1, page.most_lines));
    at.panel = {at.framed                          ? (W - at.w - 2 * edge) / 2
                : W - at.w - 2 * edge < 2 * margin ? (W - at.w - 2 * edge) / 2
                                                   : margin,
                margin, at.w + 2 * edge, at.framed ? H - 2 * margin : head + rows * at.row + foot};
    at.x = at.panel.x + edge;
    at.title_y = at.panel.y + edge;
    at.heads_y = at.panel.y + head - page.u(3) - at.text;
    at.list = {at.x, at.panel.y + head, at.w, rows * at.row - 1};
    const int end = at.panel.y + at.panel.h;
    at.said_y = end - edge - height_of(buttons) - page.u(6) - at.said_rows * at.text;
    at.totals_y = at.said_y - (at.without >= 2 ? 0 : page.u(5) + at.text);
    at.trade_x = at.x + at.w - bar_w - at.trade_w - page.u(4);
    at.asks = at.trade_x - between;
    at.pays = at.asks - asks_w;
    at.aboard = aboard_w > 0 ? at.pays - pays_w : 0;
}

std::string trade_screen::table_foot() const {
    std::string out;
    const auto& items = session_.committed().items();
    if (const int money = items.currency_item(); money >= 0)
        out = item_name(money) + ": " + std::to_string(session_.available(money));
    if (page_->tells_fuel)
        out +=
            (out.empty() ? "" : "   ") + page_->words.fuel + std::to_string(session_.fuel_level());
    return out;
}

void trade_screen::add_buttons(ui::control_page& page, const render::renderer& r,
                               const content::font& font) {
    const auto& at = page_->at;
    const int pad = std::max(3, at.text / 3);
    const auto words = button_words();
    std::vector<int> labels;
    for (const auto& one : words)
        labels.push_back(r.text_width(font, one) + 4 * pad + 2);
    const int gap = at.ledger ? at.gap : at.gap + 3;
    const auto shape =
        rows_of_buttons(labels, at.w, gap, at.ledger ? at.w : 10 * at.text, at.without >= 4);
    const int high = at.row - 1;
    const int top = at.said_y + at.said_rows * at.text + page_->u(6);
    const bool barred = session_.refusal_on_table() != nullptr;
    const int n = static_cast<int>(words.size());
    for (int b = 0; b < n; ++b) {
        const auto& place = shape.at[static_cast<std::size_t>(b)];
        ui::control_options o;
        o.id = b == 0 ? "deal" : b == 1 ? "clear" : b == n - 1 ? "leave" : named("extra", b - 2);
        o.at = rect{at.x + place.x, top + place.row * (high + at.gap), place.w, high};
        if (labels[static_cast<std::size_t>(b)] > place.w)
            o.tip = words[static_cast<std::size_t>(b)];
        if (b == 0) {
            o.enabled = !barred;
            if (barred)
                o.why = *session_.refusal_on_table();
            else if (good_offer_)
                o.look = "good";
        }
        const auto name_of = [&](int k) {
            return k == 0       ? std::string("deal")
                   : k == 1     ? "clear"
                   : k == n - 1 ? "leave"
                                : named("extra", k - 2);
        };
        // (Along the buttons and round; up from the first row is the good the keys came from.)
        o.right = name_of((b + 1) % n);
        o.left = name_of((b + n - 1) % n);
        if (barred && b == n - 1)
            o.right = "clear";
        if (barred && b == 1)
            o.left = "leave";
        if (place.row == 0)
            o.up = page_->list_focus;
        page.button(words[static_cast<std::size_t>(b)], std::move(o));
    }
}

void trade_screen::add_one_list(ui::control_page& page) {
    auto& p = *page_;
    const auto lines = all_lines();
    int last = -1;
    for (const auto& line : lines)
        last = line.item >= 0 ? line.item : last;
    ui::control_options list;
    list.at = p.at.list;
    list.headings = true;
    page.scroll("goods", (p.at.list.h + 1) / p.at.row, std::move(list));
    for (const auto& line : lines) {
        ui::control_options o;
        if (line.item < 0) {
            o.paint = [this, words = line.words](const ui::control_paint& on) {
                const page_pen pen{on.r, on.font, page_->theme};
                const auto& a = on.area;
                const int x = a.x + page_->u(6);
                pen.text(x, a.y + (a.h - page_->at.text) / 2, words, "tab_text", a.w - page_->u(6));
                const int from = x + pen.width(words) + page_->u(6);
                pen.fill({from, a.y + a.h / 2, a.x + a.w - from, 1}, "panel_shade");
            };
            page.words(line.words, std::move(o));
            continue;
        }
        o.id = named("item", line.item);
        // (The arrows are in the last column, whether or not the list has a scroll bar.)
        const int bar = ui::scroll_bar_width(p.at.row - 1, p.at.w / 8) + p.at.gap;
        const bool scrolls = static_cast<int>(lines.size()) > (p.at.list.h + 1) / p.at.row;
        o.steps = p.at.x + p.at.w - p.at.trade_x - (scrolls ? bar : 0);
        if (line.item == last)
            o.down = "deal";
        o.paint = [this, item = line.item](const ui::control_paint& on) { draw_good(on, item); };
        page.line(item_name(line.item), {}, {}, std::move(o));
    }
    page.end();
}

void trade_screen::add_three_parts(ui::control_page& page) {
    auto& p = *page_;
    const auto& at = p.at;
    // The tiles on the table, a row of each side's as wide as it holds; smaller where there are
    // more than fit.
    struct tile {
        int item;
        bool taken;
        rect area;
        int column = 0, row = 0;
    };
    std::vector<tile> tiles;
    for (const bool taken : {false, true}) {
        std::vector<int> on;
        for (const auto& g : p.goods)
            if (taken ? g.take : g.give)
                on.push_back(g.item);
        const auto& tray = taken ? at.take : at.give;
        const int edge = 3, gap = 3;
        int size = std::min(tray.h - 2 * edge, 3 * at.text), across = 1;
        for (;; --size) {
            across = std::max(1, (tray.w - 2 * edge + gap) / (size + gap));
            const int down = std::max(1, (tray.h - 2 * edge + gap) / (size + gap));
            if (across * down >= static_cast<int>(on.size()) || size <= at.text)
                break;
        }
        for (int i = 0; i < static_cast<int>(on.size()); ++i)
            tiles.push_back({on[static_cast<std::size_t>(i)],
                             taken,
                             {tray.x + edge + i % across * (size + gap),
                              tray.y + edge + i / across * (size + gap), size, size},
                             i % across,
                             i / across + (taken ? 1000 : 0)});
    }
    const auto id_of = [](const tile& t) { return named(t.taken ? "take" : "give", t.item); };
    // Which line of each list Left and Right come to: the one shown nearest its top that can have
    // the focus, or the one it had.
    const auto line_of = [&](bool theirs) -> std::string {
        const auto all = lines(theirs);
        const std::string_view what = theirs ? "theirs" : "yours";
        const auto& held = theirs ? p.right_focus : p.left_focus;
        for (const auto& one : all)
            if (one.item >= 0 && named(what, one.item) == held)
                return held;
        for (const auto& one : all)
            if (one.item >= 0)
                return named(what, one.item);
        return {};
    };
    const std::string yours = line_of(false), theirs = line_of(true);
    for (const bool side : {false, true}) {
        const auto& box = side ? at.right : at.left;
        const auto all = lines(side);
        const int pad = p.u(4);
        const int rows = std::max(1, (box.h - at.head_h - 2 * pad + 1) / at.row);
        int last = -1;
        for (const auto& line : all)
            last = line.item >= 0 ? line.item : last;
        ui::control_options list;
        list.at = rect{box.x + pad, box.y + at.head_h + pad, box.w - 2 * pad, rows * at.row - 1};
        list.headings = true;
        page.scroll(side ? "theirs" : "yours", rows, std::move(list));
        for (const auto& line : all) {
            ui::control_options o;
            if (line.item < 0) {
                o.paint = [this, words = line.words](const ui::control_paint& on) {
                    const page_pen pen{on.r, on.font, page_->theme};
                    pen.text(on.area.x + page_->u(4), on.area.y + (on.area.h - page_->at.text) / 2,
                             words, "tab_text", on.area.w - page_->u(4));
                };
                page.words(line.words, std::move(o));
                continue;
            }
            o.id = named(side ? "theirs" : "yours", line.item);
            if (line.item == last)
                o.down = "deal";
            const std::string own = o.id;
            const std::string over = side ? yours : theirs;
            const std::string onto = tiles.empty() ? over
                                     : side        ? id_of(tiles.back())
                                                   : id_of(tiles.front());
            (side ? o.left : o.right) = onto.empty() ? own : onto;
            o.paint = [this, item = line.item, side](const ui::control_paint& on) {
                draw_shelf_line(on, item, side);
            };
            page.line(item_name(line.item), {}, {}, std::move(o));
        }
        page.end();
    }
    for (std::size_t i = 0; i < tiles.size(); ++i) {
        const auto& t = tiles[i];
        ui::control_options o;
        o.id = id_of(t);
        o.at = t.area;
        const bool first = t.column == 0, last = i + 1 == tiles.size() || tiles[i + 1].row != t.row;
        o.left = first ? (yours.empty() ? o.id : yours) : id_of(tiles[i - 1]);
        o.right = last ? (theirs.empty() ? o.id : theirs) : id_of(tiles[i + 1]);
        // (Up and down among the tiles, at the nearest column; down from the last, the buttons.)
        const auto nearest = [&](int way) -> std::string {
            const tile* best = nullptr;
            for (const auto& d : tiles) {
                if ((d.row - t.row) * way <= 0)
                    continue;
                if (!best || std::abs(d.row - t.row) < std::abs(best->row - t.row) ||
                    (d.row == best->row &&
                     std::abs(d.column - t.column) < std::abs(best->column - t.column)))
                    best = &d;
            }
            return best ? id_of(*best) : std::string();
        };
        const auto up = nearest(-1), down = nearest(1);
        o.up = up.empty() ? o.id : up;
        o.down = !down.empty()                 ? down
                 : session_.refusal_on_table() ? std::string("clear")
                                               : std::string("deal");
        o.paint = [this, item = t.item, taken = t.taken](const ui::control_paint& on) {
            draw_tile(on, item, taken);
        };
        page.button(item_name(t.item), std::move(o));
    }
}

void trade_screen::lay_out(const render::renderer& r, const content::font& font) {
    auto& p = *page_;
    // (Asked here rather than as the screen draws: a mod may be what decides.)
    good_offer_ = session_.acceptable(trade::category::components);
    place_parts(r, font);
    p.cut.clear();
    ui::control_page page;
    if (p.at.ledger)
        add_one_list(page);
    else
        add_three_parts(page);
    add_buttons(page, r, font);
    const auto space = layout();
    p.controls.set(std::move(page), r, font, page_skin(), {0, 0, space.width, space.height});
    // (Which names are cut short is told by the lines as they were laid.)
    for (const auto& c : p.controls.placed()) {
        const auto [what, item] = parts_of(c.id);
        if (c.node->kind == ui::control_kind::line && c.shown &&
            r.text_width(font, item_name(item)) >
                name_room(r, font, c.area, item, what == "theirs"))
            p.cut.insert(item);
    }
    p.laid = true;
}

ui::control_skin trade_screen::page_skin() const {
    const auto& at = page_->at;
    auto skin = ui::themed_skin(page_->theme);
    skin.row = at.row - 1;
    skin.line_gap = 1;
    skin.pad = std::max(3, at.text / 3);
    skin.gap = at.gap;
    // (The deal, while what is on the table would be taken.)
    const auto colour = [&](const char* name) { return page_->theme.at(name); };
    auto& good_look =
        skin.looks["button.good"][static_cast<std::size_t>(ui::control_state::normal)];
    good_look.text = colour("heading"), good_look.frame = colour("heading");
    return skin;
}

// --------------------------------------------------------------------------------------- the tick

screen_action trade_screen::update_pack_page(screen_context& ctx) {
    auto& p = *page_;
    if (page_pushed_) {
        // Back from a page a button opened: what the ship holds may have changed (the engine room).
        page_pushed_ = false;
        session_.set_holdings(cargo_->goods);
        session_.set_fuel(cargo_->fuel);
        p.laid = false;
    }
    const auto& font = page_font(ctx);
    if (!p.laid)
        lay_out(ctx.renderer, font);
    const auto was = p.controls.focus();
    const auto events = p.controls.handle(ctx.input);
    const auto keep_focus = [&] {
        const auto id = p.controls.focus();
        const auto [what, item] = parts_of(id);
        const std::string own = item < 0 ? std::string() : named(what, item);
        if (what == "yours")
            p.left_focus = own;
        if (what == "theirs")
            p.right_focus = own;
        if (what != "extra" && item >= 0)
            p.list_focus = own;
    };
    // (What was said is said until the player goes on to something else.)
    if (p.controls.focus() != was)
        say({}, 0);
    keep_focus();
    for (const auto& e : events) {
        if (e.what == ui::control_event::kind::back)
            return screen_action::pop();
        const auto [what, item] = parts_of(e.id);
        if (e.what == ui::control_event::kind::changed) {
            adjust(item, e.value);
        } else if (what == "item") {
            one_more(item);
        } else if (what == "yours" || what == "theirs") {
            put_on_table(item, what == "theirs");
        } else if (what == "give" || what == "take") {
            take_back(item, what == "take");
            if (count_on(session_, item, what == "take") == 0)
                p.gone = {std::string(what), item};
        } else {
            const int buttons = static_cast<int>(button_words().size());
            auto action = press_button(what == "deal"    ? 0
                                       : what == "clear" ? 1
                                       : what == "leave" ? buttons - 1
                                                         : 2 + item);
            if (action.what != screen_action::kind::none) {
                p.laid = false;
                return action;
            }
        }
    }
    lay_out(ctx.renderer, font);
    if (!p.gone.first.empty()) {
        // (The last of a good was taken back: the focus goes to another on that side of the table,
        // or to the good's line.)
        const auto [side, item] = std::exchange(p.gone, {});
        std::string to =
            side == "take" ? "theirs/" + named("theirs", item) : "yours/" + named("yours", item);
        for (const auto& c : p.controls.placed())
            if (parts_of(c.id).first == side) {
                to = c.id;
                break;
            }
        p.controls.focus_on(to);
        lay_out(ctx.renderer, font);
    }
    keep_focus();
    return screen_action::none();
}

// ---------------------------------------------------------------------------------------- drawing

void trade_screen::draw_item_picture(render::renderer& r, int item, const rect& area, bool dim) {
    const auto* picture = picture_of(item);
    if (!picture)
        return;
    picture_look look;
    look.strength = dim ? 35 : 100;
    look.tall = layout().shape == core::layout_space::pixel_shape::tall ? 120 : 100;
    look.clear_first = true;
    page_->kept.draw(r, *picture, area, look);
}

int trade_screen::name_room(const render::renderer& r, const content::font& font, const rect& a,
                            int item, bool theirs) const {
    const auto& p = *page_;
    const auto& at = p.at;
    if (at.ledger) {
        const int first = at.aboard > 0 ? at.aboard : at.pays;
        const auto& g = p.goods[static_cast<std::size_t>(item)];
        const auto number = std::to_string(at.aboard > 0 ? g.aboard : g.pays);
        return first - r.text_width(font, number) - p.u(6) - (a.x + p.u(9) + at.icon + p.u(3));
    }
    const int start = a.x + p.u(9) + a.h + p.u(3);
    int end = a.x + a.w - p.u(4) - at.price_w - p.u(6);
    if (!theirs)
        end -= r.text_width(font,
                            "x" + std::to_string(p.goods[static_cast<std::size_t>(item)].aboard)) +
               p.u(6);
    return end - start;
}

void trade_screen::draw_good(const ui::control_paint& on, int item) {
    auto& p = *page_;
    const auto& at = p.at;
    const auto& a = on.area;
    const auto& g = p.goods[static_cast<std::size_t>(item)];
    const page_pen pen{on.r, on.font, p.theme};
    const bool dim = !g.can_give && !g.can_take && g.give == 0 && g.take == 0;
    const int grey = pen.entry("text_greyed"), ink = dim ? grey : on.text;
    const int y = a.y + (a.h - at.text) / 2, name_x = a.x + p.u(9) + at.icon + p.u(3);
    if (at.icon > 0)
        draw_item_picture(on.r, item, {a.x + p.u(9), a.y + 1, at.icon - 2, a.h - 2}, dim);
    pen.text(name_x, y, item_name(item), ink, name_room(on.r, on.font, a, item, false));
    const auto number = [&](int right, int value, bool shown) {
        pen.right(right, y, shown ? std::to_string(value) : "-", shown ? ink : grey);
    };
    if (at.aboard > 0)
        number(at.aboard, g.aboard, g.aboard > 0 || g.give > 0);
    number(at.pays, g.pays, g.pays > 0);
    number(at.asks, g.asks, g.asks > 0);
    const int size = std::max(3, p.u(4)), middle = a.y + a.h / 2;
    const auto& w = p.words;
    const std::string words = g.give       ? w.give + std::to_string(g.give)
                              : g.take     ? w.take + std::to_string(g.take)
                              : on.focused ? "0"
                                           : "";
    pen.centre(at.trade_x + size, at.trade_w - 2 * size, y, words,
               g.give   ? pen.entry("heading")
               : g.take ? pen.entry("mark")
                        : ink);
    if (!on.focused)
        return;
    // (The arrows say which ways the good can still go.)
    pen.arrow(at.trade_x, middle, size, false, g.can_give || g.take ? pen.entry("mark") : grey);
    pen.arrow(at.trade_x + at.trade_w - size, middle, size, true,
              g.can_take || g.give ? pen.entry("mark") : grey);
}

void trade_screen::draw_shelf_line(const ui::control_paint& on, int item, bool theirs) {
    auto& p = *page_;
    const auto& at = p.at;
    const auto& a = on.area;
    const auto& g = p.goods[static_cast<std::size_t>(item)];
    const page_pen pen{on.r, on.font, p.theme};
    const bool dim = theirs ? !g.can_take : !g.can_give;
    const int ink = dim ? pen.entry("text_greyed") : on.text;
    const int y = a.y + (a.h - at.text) / 2;
    draw_item_picture(on.r, item, {a.x + p.u(9), a.y + 1, a.h - 2, a.h - 2}, dim);
    pen.text(a.x + p.u(9) + a.h + p.u(3), y, item_name(item), ink,
             name_room(on.r, on.font, a, item, theirs));
    const int end = a.x + a.w - p.u(4);
    pen.right(end, y, std::to_string(theirs ? g.asks : g.pays),
              dim ? pen.entry("text_greyed") : pen.entry("mark"));
    if (!theirs)
        pen.right(end - at.price_w - p.u(6), y, "x" + std::to_string(g.aboard), ink);
}

void trade_screen::draw_tile(const ui::control_paint& on, int item, bool taken) {
    auto& p = *page_;
    const auto& a = on.area;
    const auto& g = p.goods[static_cast<std::size_t>(item)];
    const page_pen pen{on.r, on.font, p.theme};
    const bool refused = taken && session_.refusal_of(item);
    draw_item_picture(on.r, item, {a.x + 2, a.y + 2, a.w - 4, a.h - 4}, refused);
    if (refused)
        pen.frame(a, "danger_edge");
    const int count = taken ? g.take : g.give;
    if (count < 2)
        return;
    const auto words = std::to_string(count);
    const int wide = pen.width(words) + 3, high = p.at.text;
    pen.fill({a.x + a.w - wide - 1, a.y + a.h - high - 1, wide, high}, "background");
    pen.right(a.x + a.w - 2, a.y + a.h - high - 1, words, "text");
}

void trade_screen::draw_default(screen_context& ctx) {
    auto& r = ctx.renderer;
    auto& p = *page_;
    const auto& font = page_font(ctx);
    if (p.under) {
        p.under->draw(ctx);
        p.theme = p.finder.in(r.palette());
    } else {
        p.theme = install_page_palette(r, p.scheme);
    }
    if (!p.laid)
        lay_out(r, font);
    const auto& at = p.at;
    const auto& w = p.words;
    const page_pen pen{r, font, p.theme};
    const auto kind = trade::category::components;
    const int give = session_.offered_value(kind), take = session_.requested_value(kind);
    if (!p.under)
        r.clear(0, static_cast<render::color_index>(std::max(0, pen.entry("background"))));
    pen.fill(at.panel, "panel");
    if (at.framed) {
        pen.frame(at.panel, "panel_edge");
        draw_page_frame(r, p.kept, {at.panel.x + 2, at.panel.y + 2, at.panel.w - 4, at.panel.h - 4},
                        pen.colour("mark"), at.corner);
    } else {
        pen.frame(at.panel, "panel_edge");
        draw_page_frame(r, p.kept, {at.panel.x + 2, at.panel.y + 2, at.panel.w - 4, at.panel.h - 4},
                        pen.colour("panel_edge"), at.corner * 5 / 6);
    }
    // Which way the deal leans, from the middle.
    const auto draw_bar = [&](const rect& a) {
        pen.fill(a, "slider_track");
        pen.frame(a, "slider_edge");
        const int middle = a.x + a.w / 2, half = a.w / 2 - 2, most = std::max({give, take, 1});
        const int left = half * give / most, right = half * take / most;
        pen.fill({middle - left, a.y + 2, left, a.h - 4}, good_offer_ ? "heading" : "mark");
        pen.fill({middle + 1, a.y + 2, right, a.h - 4}, "scroll_bar");
        pen.fill({middle, a.y - 2, 1, a.h + 4}, "text");
    };
    auto foot = table_foot();
    if (at.ledger) {
        // (The money and the fuel have two thirds of the line at the most where the title needs
        // it.)
        foot =
            cut_words(r, font, foot, std::max(at.w * 2 / 3, at.w - p.u(12) - pen.width(species_)));
        const int room = at.w - (foot.empty() ? 0 : pen.width(foot) + p.u(12));
        std::string title = w.title + species_;
        if (pen.width(title) > room)
            title = species_;
        if (at.without < 3) {
            pen.text(at.x, at.title_y, title, "mark", room);
            if (!foot.empty())
                pen.right(at.x + at.w, at.title_y, foot, "tab_text");
            pen.fill({at.x, at.title_y + at.text + p.u(4), at.w, 1}, "panel_edge");
        }
        const int first = at.aboard > 0
                              ? at.aboard - pen.width(at.short_heads ? w.aboard_short : w.aboard)
                              : at.pays - pen.width(w.pays);
        if (first - at.x - p.u(9) >= pen.width(w.goods))
            pen.text(at.x + p.u(6), at.heads_y, w.goods, "heading");
        if (at.aboard > 0)
            pen.right(at.aboard, at.heads_y, at.short_heads ? w.aboard_short : w.aboard, "heading");
        pen.right(at.pays, at.heads_y, w.pays, "heading");
        pen.right(at.asks, at.heads_y, w.asks, "heading");
        pen.centre(at.trade_x, at.trade_w, at.heads_y, w.trade, "heading");
        pen.fill({at.x, at.totals_y - p.u(5) - 1, at.w, 1}, "panel_edge");
        const auto gives = w.you_give + " " + std::to_string(give),
                   takes = w.you_take + " " + std::to_string(take);
        if (at.without < 2) {
            pen.text(at.x + p.u(6), at.totals_y, gives, "heading");
            pen.right(at.x + at.w - p.u(6), at.totals_y, takes, "mark");
        }
        const int side = std::max(pen.width(gives), pen.width(takes)) + p.u(18);
        if (at.without < 2 && at.w - 2 * side >= 6 * at.text)
            draw_bar({at.x + side, at.totals_y + 2, at.w - 2 * side, std::max(6, at.text - 3)});
        if (all_lines().empty())
            pen.text(at.x + p.u(6), at.list.y, w.nothing, "text_greyed");
    } else {
        const auto name = cut_words(r, font, species_, at.w * 6 / 10);
        const int middle = at.x + at.w / 2;
        pen.centre(at.x, at.w, at.title_y, name, "mark");
        draw_title_marks(r, p.kept, middle, at.title_y, pen.width(name), at.text, at.w,
                         pen.colour("mark"));
        const bool on_left = p.controls.focus().starts_with("yours/"),
                   on_right = p.controls.focus().starts_with("theirs/");
        for (const bool side : {false, true}) {
            const auto& box = side ? at.right : at.left;
            pen.fill(box, "background");
            pen.fill({box.x + 1, box.y + 1, box.w - 2, at.head_h - 1}, "panel_shade");
            pen.frame(box, (side ? on_right : on_left) ? "focus_edge" : "panel_edge");
            const auto& price = side ? w.asks : w.pays;
            const int y = box.y + (at.head_h - at.text) / 2 + 1;
            pen.text(box.x + p.u(7), y, side ? w.they_have : w.you_have, "heading",
                     box.w - 3 * p.u(7) - pen.width(price));
            pen.right(box.x + box.w - p.u(7), y, price, "heading");
            if (lines(side).empty())
                pen.text(box.x + p.u(8), box.y + at.head_h + p.u(8), w.nothing, "text_greyed");
        }
        r.fill_rect({}, {table_ground_entry, render::color_op::replace}, at.middle);
        pen.frame(at.middle, "panel_edge");
        pen.centre(at.middle.x, at.middle.w, at.middle.y + (at.head_h - at.text) / 2 + 1, w.table,
                   "heading");
        for (const bool taken : {false, true}) {
            const auto& tray = taken ? at.take : at.give;
            const int y = tray.y - at.text - p.u(2);
            pen.text(tray.x + 1, y, taken ? w.you_take : w.you_give, "text");
            pen.right(tray.x + tray.w - 1, y, std::to_string(taken ? take : give),
                      taken ? "mark" : "heading");
            pen.fill(tray, "panel");
            pen.frame(tray, "panel_edge");
            if (table_items(taken).empty())
                pen.centre(tray.x, tray.w, tray.y + (tray.h - at.text) / 2, w.nothing,
                           "text_greyed");
        }
        draw_bar(at.bar);
        if (!foot.empty())
            pen.centre(at.middle.x + 2, at.middle.w - 4, at.fuel_y, foot, "tab_text");
    }
    bool bad = false;
    (void)sentence(bad);
    const bool good_news =
        !bad && (message_.empty() ? good_offer_ : p.said_as == pack_page::tone::good);
    const auto* tone = bad ? "danger_edge" : good_news ? "heading" : "text";
    // (In the middle of the lines kept for it on the page of two lists, else in the first.)
    int y = at.said_y;
    if (!at.ledger)
        y += (at.said_rows - static_cast<int>(at.said.size())) * at.text / 2;
    for (const auto& line : at.said) {
        if (at.ledger)
            pen.text(at.x + p.u(6), y, line, tone);
        else
            pen.centre(at.x, at.w, y, line, tone);
        y += at.text;
    }
    p.controls.draw(r, font, page_skin());
}

} // namespace starspeed::games::screens
