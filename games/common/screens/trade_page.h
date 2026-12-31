#pragma once

#include "content/content.h"
#include "games/common/screens/file_keys.h"
#include "games/common/screens/trade_extras.h"
#include "games/common/screens/trade_lines.h"
#include "games/common/screens/trade_page_layout.h"
#include "games/common/trade/trade.h"
#include "games/common/trade/trade_components.h"
#include "games/common/ui/screen.h"
#include "render/renderer.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

/// The trading page of the original: a full screen with the player's items on the left, the
/// species' on the right, the table between them with the value bar under it, and the buttons
/// below. This draws it from the trade model; where each piece goes, what it is cut from and its
/// colours are its layout record's.
class trade_page {
public:
    using cut = trade_page_cut;
    using place = trade_page_place;
    using button = trade_page_button;
    /// The button the point is inside (not on the edge), looking at the first `shown` of them in order; -1 for none.
    static int button_hit(const std::vector<button>& buttons, std::size_t shown, int x, int y) {
        for (std::size_t i = 0; i < buttons.size() && i < shown; ++i)
            if (buttons[i].area.x0 < x && x < buttons[i].area.x1 && buttons[i].area.y0 < y && y < buttons[i].area.y1)
                return static_cast<int>(i);
        return -1;
    }
    /// What a button of the page does.
    enum class button_action { deal, clear, other_table, engine_room, values, leave, back };
    /// What each button does, in order, on the components page (`resources_page` false: with the
    /// button to the other table where the species has goods for it, `resources_too`) or on the
    /// resources page. The values view's buttons are the view's own. The original games' page has
    /// the values view; a page without it has one button less.
    static std::vector<button_action> button_actions(bool resources_page, bool resources_too,
                                                     bool values_view) {
        using a = button_action;
        std::vector<a> out;
        if (resources_page) {
            out = {a::deal, a::clear};
            if (values_view)
                out.push_back(a::values);
            out.push_back(a::back);
            return out;
        }
        out = {a::deal, a::clear};
        if (resources_too)
            out.push_back(a::other_table);
        out.push_back(a::engine_room);
        if (values_view)
            out.push_back(a::values);
        out.push_back(a::leave);
        return out;
    }
    /// A key's way between the buttons.
    enum class way { up, down, right, left };
    /// The button an arrow moves the mark to from `from` on a page of `shown` buttons (2 to 6); `from` where the table
    /// says nothing.
    static int button_toward(const std::vector<std::uint8_t>& moves, int shown, int from, way to) {
        if (shown < 2 || shown > 6 || from < 0 || from >= shown)
            return from;
        const auto at = static_cast<std::size_t>(((shown - 2) * 6 + from) * 4 + static_cast<int>(to));
        if (at >= moves.size() || moves[at] == 0 || moves[at] > shown)
            return from;
        return moves[at] - 1;
    }
    /// Whether the species buys or sells any resource (the page then has its resources view).
    static bool trades_resources(const trade::price_row& prices,
                                 const trade::item_table& items = *trade::item_table::original()) {
        for (const int i : items.on_table(trade::category::resources))
            if (prices.sells[static_cast<std::size_t>(i)] != 0 || prices.buys[static_cast<std::size_t>(i)] != 0)
                return true;
        return false;
    }
    /// The resources the species sells (`selling`) or the player has to give, in item order: the rows of the resources view's lists.
    static std::vector<int> resource_items(const trade::session& session, bool selling) {
        std::vector<int> out;
        for (const int i : session.committed().items().on_table(trade::category::resources))
            if (selling ? session.prices().sells[static_cast<std::size_t>(i)] != 0 : session.available(i) != 0)
                out.push_back(i);
        return out;
    }
    /// Whether the row of a list (counted from its first shown) holds an entry: the list has `count`, `offset` of them scrolled off.
    static bool row_filled(int count, int offset, int row) { return row >= 0 && row < count - offset; }
    struct assets {
        std::shared_ptr<const content::image> sheet;    ///< the sheet the pieces are cut from
        std::shared_ptr<const content::image> backdrop; ///< the page's picture
        content::palette palette;
        /// Whether the display is in full colour, on which colours that are no entries are drawn as
        /// they are.
        bool in_full_colour = false;
        content::font label_font, button_font;
        trade_page_layout layout;        ///< where everything goes, and what it is cut from
        std::vector<std::string> labels; ///< the buttons' words: two sets of six
        std::vector<std::string> value_labels; ///< the values view's buttons (four words)
        std::string value_trade_words, value_other, value_resource_words, value_valued, value_offered;
        std::vector<std::string> resource_labels; ///< the resources page's four buttons
        std::string title, resource_title, count_format, price_format, resource_count_format;
        std::vector<std::string> item_names; ///< what is said of each item below the table
        /// A line about each item, said below the table in its name's place (empty, or an item's
        /// line empty: the name).
        std::vector<std::string> item_about;
        /// What the page says under the value bar when a deal is refused (none: it says nothing).
        struct refusal_words {
            std::string nothing;         ///< nothing is on the table
            std::string nothing_asked;   ///< something is offered, nothing asked
            std::string nothing_offered; ///< something is asked, nothing offered
            std::string not_enough;      ///< the offer is worth less than what is asked
            std::string too_much;        ///< the offer is worth more than the game's rule allows
            std::string no_use;          ///< the people buy nothing the ship holds
        };
        std::optional<refusal_words> refusals;
        /// With the layout's `unwanted`: the format of a greyed row's words (the count; empty:
        /// the list's own, whose price is then 0), and what is said when one is chosen.
        std::string unwanted_count_format, not_bought;
    };
    /// What a species pays and asks for, for the values view.
    struct values_view {
        std::string species_name;
        const trade::price_row* prices = nullptr;
        bool of_resources = false; ///< the resources' values, not the components'
    };
    struct state {
        std::optional<values_view> values; ///< the values view is up over the page
        const trade::session* session = nullptr;
        std::string species_name;
        bool deals_in_resources = false; ///< the species has resources too (the page has another button)
        int left_offset = 0, right_offset = 0; ///< how far each list is scrolled
        int hovered_left = -1, hovered_right = -1; ///< the row the pointer is on, if any
        bool resources = false;                    ///< the resources page is up (the components page under it)
        int selected_button = -1;                  ///< the button marked (the keys move it)
        std::string caption;                       ///< what is said under the value bar
        bool box_alternate = false;                ///< the mark on the resting row is in its other colour (it blinks)
        int marked_offer = -1, marked_request = -1; ///< the entry of the table marked, if any
        bool lists_covered = false; ///< another page lies over the lists: their arrows are left out
    };

    explicit trade_page(assets a);
    const assets& data() const { return assets_; }
    /// The page's palette (the picture's own colours over the game's).
    const content::palette& palette() const { return assets_.palette; }
    void draw(render::renderer& r, const state& s) const;

    /// The click area of the layout's `extra_buttons[k]`: from its place, of its size (the size of the page's
    /// button picture where it gives none). The picture goes at the place; the area is `at` to `at + size`.
    trade_page_cut extra_area(std::size_t k) const;

    /// The items the lists show, in order.
    static std::vector<int> left_items(const trade::session& s);
    static std::vector<int> right_items(const trade::session& s);
    /// The rows of the player's list on this page, of the components or of the resources: what is
    /// held and can be put on the table; with the layout's `unwanted`, everything held, what the
    /// species buys first.
    std::vector<int> player_items(const trade::session& s, bool resources) const;
    /// Whether the layout is of one page (`"one_page"`): the lists hold the items of every family
    /// under a heading for the family, and the table takes items of any family.
    bool one_page() const { return assets_.layout.one_page.has_value(); }
    /// For a page of one page: the lines of the player's list (every item held, the ones the species
    /// buys first with the layout's `unwanted`, else only those it buys) and of the species' list
    /// (every item it sells), each family's items under a heading.
    std::vector<trade_line> player_lines(const trade::session& s) const;
    std::vector<trade_line> species_lines(const trade::session& s) const;
    /// What is on a side of the table: the parts and then the goods on a page of one page, else the
    /// components' table (the page that is up has the table).
    std::vector<int> table_entries(const trade::session& s, bool requested) const;
    /// The size an item's picture is drawn at on the table: its own, or (a page of one page with
    /// `table_tile`) scaled so that its longer side is that.
    std::pair<int, int> tile_size(const content::image& picture) const;
    /// The place of the table, on the side asked for (`requested`), whose entry's picture the
    /// point is on, of the table of the components or of the resources; -1 for none.
    int table_hit(const trade::session& s, bool resources, bool requested, int x, int y) const;

private:
    assets assets_;
    std::vector<content::image> pictures_;
    std::vector<content::image> greyed_pictures_; ///< (with `unwanted`, or a page of one page)
    content::image greyed_button_;                ///< (likewise)
    int grey_text_ = 0;                           ///< the words of what is greyed
    /// A row of a player's list: the item's picture and its words, greyed where it is not bought.
    void draw_held(render::renderer& r, const state& s, int item, int x, int y,
                   const trade_page_place& words, const std::string& format) const;
    content::image button_, marked_button_, blinked_button_, marker_, bar_;
    const content::image& marked(const state& s) const { return s.box_alternate ? blinked_button_ : marked_button_; }
    void draw_lists(render::renderer& r, const state& s) const;
    /// The lists' scroll arrows, for a layout that shows them.
    void draw_arrows(render::renderer& r, const state& s) const;
    /// The buttons a pack adds, after the `first` buttons the page has up (the marked one, if it is among
    /// them, is `state::selected_button` counted on from the page's own).
    void draw_extras(render::renderer& r, const state& s, std::size_t first) const;
    void draw_value_bar(render::renderer& r, const state& s, trade::category c) const;
    void draw_resources(render::renderer& r, const state& s) const;
    void draw_values(render::renderer& r, const state& s) const;
    void draw_table(render::renderer& r, const state& s) const;
    /// The box round the marked entry of the table of `c`.
    void draw_table_mark(render::renderer& r, const state& s, trade::category c) const;
    void draw_mark(render::renderer& r, const cut& at, bool alternate) const;
    void draw_caption(render::renderer& r, const std::string& caption) const;
    /// A button's picture and its words (in their shadow, then over it); a `barred` one's words
    /// are greyed.
    void draw_button(render::renderer& r, const button& b, const content::image& picture,
                     const std::string& words, bool barred = false) const;
};

/// The trading page as a screen: the original's, played with the pointer (click an item to put it on the
/// table, a button to press it) or with the keys. The arrows walk the lists and select puts the item on the
/// table; the space bar moves the keys to the buttons, where the arrows move the mark, select presses the
/// marked button and the space bar goes back to the lists. Accept, cancel and back are shortcuts for buttons.
class original_trade_screen final : public ui::screen {
public:
    std::string_view name() const override { return "trade"; }
    /// The page's space, as its layout says.
    core::layout_space layout() const override { return page_->data().layout.space; }
    /// A species the ship has traded with, for the values view's "next" and "previous".
    struct known_species {
        int row = 0;
        std::string name;
        trade::price_row prices;
    };
    original_trade_screen(std::shared_ptr<const trade_page> page, std::string species,
                          const trade::price_row& prices, trade::ship_cargo& cargo,
                          std::function<void(const trade::deal&)> on_deal = nullptr,
                          std::function<std::vector<known_species>()> known = nullptr, int row = 0,
                          std::function<std::unique_ptr<ui::screen>()> engine = nullptr,
                          const trade::rule_numbers& numbers = {});

    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;
    const trade::session& session() const { return session_; }
    /// The rows of the player's list, of the components or of the resources.
    std::vector<int> player_rows(bool resources) const {
        return page_->player_items(session_, resources);
    }
    /// For a page of one page: the lines of the player's list and of the species', headings among
    /// the items, as the page lists them now.
    std::vector<trade_line> player_lines() const { return page_->player_lines(session_); }
    std::vector<trade_line> species_lines() const { return page_->species_lines(session_); }
    /// What the page says of a refused deal, in place of the name of the item marked (until
    /// something else is done); empty when it says nothing.
    const std::string& said() const { return said_; }
    /// The words below the table now: what is said, or else those of the item marked.
    std::string caption() const { return shown_state().caption; }
    /// What the page is drawn from.
    const trade_page::assets& page_assets() const { return page_->data(); }
    /// What decides whether a deal is made, in place of the original's test.
    void set_deal_rule(trade::deal_rule rule) { session_.set_rule(std::move(rule)); }
    /// Whether both tables are one deal (see `trade::session::set_one_table`).
    void set_one_table(bool one) { session_.set_one_table(one || page_->one_page()); }
    /// What the species will not trade, by what is on the table (a page of one page only).
    void set_refusals(trade::refusal_rule rule) {
        if (page_->one_page())
            session_.set_refusals(std::move(rule));
    }
    /// Lets the keys of the save and load dialog work on the page.
    void set_file_dialog(file_keys::opener open, std::string refusal = {}) {
        file_keys_.set(std::move(open), std::move(refusal));
    }
    /// What the buttons the layout's `extra_buttons` add do: open a page, or tell an action.
    void set_extra_ways(trade_extra_ways ways) { ways_ = std::move(ways); }

private:
    file_keys file_keys_;
    trade_extra_ways ways_;
    /// The extra button the point is inside (not on the edge), counted on from the page's own buttons up;
    /// -1 for none, and always none while the values view is up.
    int extra_at(int x, int y) const;
    ui::screen_action press_extra(std::size_t k);
    int row_at(const std::vector<trade_page::cut>& slots, int x, int y) const;
    int button_at(int x, int y) const;
    int resource_row_at(const std::vector<trade_page::place>& slots, int x, int y) const;
    ui::screen_action press(int button);
    /// Why the deal for `kind` is refused, in the page's words (empty: it has none).
    std::string why_refused(trade::category kind) const;
    /// Whether the species buys nothing the ship holds (of any family, on a page of one page).
    bool nothing_to_offer() const;
    int buttons_shown() const; ///< how many buttons the page has up
    /// What each button the page has up does (the page's, not the values view's).
    std::vector<trade_page::button_action> actions() const;
    /// The keys go to the buttons, the first of them marked; or to the lists, at the top of the left one.
    void keys_to_buttons();
    void keys_to_lists();
    /// What the keys do while they are at the buttons.
    ui::screen_action at_buttons(ui::screen_context& ctx);

    std::shared_ptr<const trade_page> page_;
    std::string species_;
    trade::ship_cargo* cargo_;
    trade::session session_;
    std::function<void(const trade::deal&)> on_deal_;
    std::function<std::vector<known_species>()> known_;
    std::function<std::unique_ptr<ui::screen>()> engine_;
    bool engine_open_ = false;
    int row_ = 0;
    std::string said_;                     ///< the refusal being told
    std::optional<std::size_t> viewing_;   ///< the values view is up: which of `shown_` it shows
    std::vector<known_species> shown_;
    bool values_of_resources_ = false;
    void open_values(bool of_resources);
    void step_values(int by);
    /// The keys' cursor one entry up or down a list of `count`; the list scrolls to keep it among the rows shown.
    void walk_list(int by, const std::vector<int>& items);
    void follow_cursor(const std::vector<int>& items);
    /// The list the point is over (1 the player's, 2 the species', 0 neither): from its first
    /// scroll area to its last, and from its scroll bar to its far side.
    int list_under(int x, int y) const;
    /// The wheel over a list, a row a notch, or a click on one of its arrows on a page that draws
    /// them: true if it was a click on an arrow, which is then used up.
    bool pointer_scrolls(const ui::screen_context& ctx, std::size_t left, std::size_t right);
    /// Moves a list (1 or 2) of `count` entries by rows, as far as it goes; the pointer then has
    /// the page, not the keys' cursor, which the list would else follow back.
    void scroll_list(int list, int by, std::size_t count);
    /// The entry of the table that is marked, by the pointer or the keys (only a page whose table
    /// gives entries back): the side (0 none, 1 what is offered, 2 what is requested) and the
    /// place on it.
    int table_side_ = 0, table_at_ = 0;
    /// What the page shows now.
    trade_page::state shown_state() const;
    /// The entries of the table's side on the page that is up.
    std::vector<int> table_side(int side) const;
    /// Takes the entry at `at` of a side back off the table.
    void take_back(ui::screen_context& ctx, int side, int at);
    /// The keys one column left or right among the player's list, the offer, the request and the
    /// species' list, passing over what is empty.
    void walk_columns(int by, bool left_filled, bool right_filled);
    bool right_ = false, keyed_ = false, resources_ = false;
    int cursor_ = 0, left_offset_ = 0, right_offset_ = 0;
    int other_cursor_ = 0;      ///< the cursor of the list the keys are not on
    bool on_buttons_ = false;   ///< the keys are at the buttons
    bool mark_by_keys_ = false; ///< the keys placed the mark: a resting pointer does not take it
    int before_view_ = 0;       ///< the button marked when the values view came up
    int hover_left_ = -1, hover_right_ = -1;
    /// The lines of the two lists of a page of one page, as the last look at the page found them.
    std::vector<trade_line> left_lines_, right_lines_;
    int rest_left_ = 0, rest_right_ = -1; ///< the entry marked: the one the pointer was last on (at first the top of the left list)
    int marked_ = -1;            ///< the button marked: the one the pointer was last on
    bool box_alternate_ = false; ///< the resting row's mark is in its other colour
    int box_wait_ = 13;          ///< ticks until the mark changes colour (the original waits more than 10 of its 60 Hz clock; ours is 70 Hz)
};

/// The most places a number of the trading page's words is padded to.
inline constexpr int most_format_width = 32;
/// `pattern` with its numbers ("%d", "%2d", "%02d": padded to at most `most_format_width`
/// places) filled with `a`, then `b`.
std::string fill_trade_format(const std::string& pattern, int a, int b);
/// What is wrong with `pattern` as a format of the trading page's words (empty: nothing).
std::string trade_format_problem(const std::string& pattern);

} // namespace starspeed::games::screens
