#pragma once

#include "games/common/screens/cockpit_menu.h"

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace starspeed::games::screens {

struct form_sources;
class form_view;

/// The colours the words of a mod's page may have.
enum class page_colour { green, white, red, yellow, blue, grey };

struct page_words {
    std::string text;
    bool bold = false;
    page_colour colour = page_colour::green;
};

/// What a mod's page shows, as plain data: the program draws it in the cockpit's dark view.
struct page_content {
    enum class kind { text, list, table, free, form };
    kind what = kind::text;
    std::string title;
    std::vector<page_words> lines; ///< `text` and `list`
    struct column {
        std::string title;
        int width = 8; ///< in cells of the lettering
    };
    std::vector<column> columns;               ///< `table`
    std::vector<std::vector<page_words>> rows; ///< `table`
    struct placed {
        int row = 0, column = 0; ///< cells, from the top left of the view below the title
        page_words words;
    };
    std::vector<placed> cells; ///< `free`
    /// `form`: the script's table, each function in it as a number (form_json.h). The program lays
    /// it out as a page of the interface's controls.
    std::shared_ptr<const nlohmann::json> form;
};

/// What the function of a form's item is given: a switch's true or false, a slider's number, which
/// name or row, from 1, a text field's words, or nothing (a button).
using form_value = std::variant<std::monostate, bool, int, std::string>;

/// What a choice on a list asks for.
struct page_answer {
    enum class what { stay, close, open };
    what then = what::stay;
    std::unique_ptr<screen> next; ///< for `open`
};

/// Where a page gets what it shows.
struct page_source {
    /// The screen's name: a mod's page is `mod.<id>.<page>`.
    std::string name;
    /// What to show now (nothing: the page closes). Asked as the page opens, again after a choice
    /// that stays, and as a page it opened is left.
    std::function<std::optional<page_content>()> show;
    /// Line `index` of a list has been chosen.
    std::function<page_answer(std::size_t index)> choose;
    /// An item of a form was worked: runs its function, by its number.
    std::function<page_answer(int function, const form_value& value)> act;
    /// A form cannot be shown, and why: the page closes.
    std::function<void(const std::string& why)> refuse;
    /// A form names a picture that cannot be shown, and why: the page says so in the form's place.
    std::function<void(const std::string& why)> tell;
    /// The action whose key opened the page, if one did: pressing it again (with no Alt held, as it
    /// opens the page) closes the page, as Escape does.
    std::string close_action;
    /// The Pause menu to put over a form that keeps the player on it (`hold`), for Escape (null, or
    /// none made: Escape leaves the page).
    std::function<std::unique_ptr<screen>()> pause;
    /// It was opened from a line of the first menus or of Pause: Escape goes back there, whatever a
    /// form of it asks.
    bool over_menu = false;
    /// Set once `show` had nothing to show because the script chose so, and not for a fault (null:
    /// not told).
    std::shared_ptr<const bool> closed_by_choice{};
};

/// A page a mod has made: words, a list of choices, a table, words placed on a grid of cells, or a
/// form of the interface's controls. Words wrap, and the page scrolls up and down. Escape leaves
/// it, and so does the key that opened it (but not while words are typed in a form). A form may
/// keep Escape for the Pause menu.
class mod_page_screen final : public screen {
public:
    // (The grid's cells and rows, and the view's room, are the layout's: `page_layout`.)
    /// What stands at the end of a table's cell that did not fit.
    static constexpr std::string_view cut_mark = "..";
    /// How many rows a notch of the mouse's wheel scrolls.
    static constexpr int wheel_rows = 3;

    /// `forms` is what a form is read from (its own palette and space left out: those of `a` are
    /// the ones a form has that names none).
    mod_page_screen(cockpit_menu_screen::assets a, page_source source);
    mod_page_screen(cockpit_menu_screen::assets a, page_source source, form_sources forms);
    ~mod_page_screen() override;

    std::string_view name() const override { return source_.name; }
    /// Whether the script closed the page by its own choice, to be looked at after the page has
    /// gone (null: not told).
    std::shared_ptr<const bool> closed_by_choice() const { return source_.closed_by_choice; }
    core::layout_space layout() const override;
    /// (Until its first tick, in which the script may close it, it stands in the space of what is
    /// on display: that would be blanked for one of another size.)
    bool keeps_layout() const override { return !shown_; }
    bool asks_player() const override { return shows_form(); }
    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;

    /// Words on one row of the laid-out page.
    struct piece {
        int x = 0; ///< pixels from the view's left edge
        page_words words;
    };
    struct row {
        std::vector<piece> pieces;
        int choice = -1; ///< the line of a list it belongs to
    };
    /// The page as it is laid out, every row of it (for tests).
    const std::vector<row>& laid_out() const { return laid_; }
    std::size_t first_row() const { return first_; }
    std::size_t selected() const { return selected_; }
    const std::string& title() const { return content_.title; }
    /// The form on show, or null.
    const form_view* form() const { return shows_form() ? form_.get() : nullptr; }
    /// Why the page's form is not shown and the page says so in its place (empty: it is shown).
    const std::string& not_shown() const { return not_shown_; }

private:
    void lay_out(render::renderer& r);
    bool refresh(render::renderer& r);
    bool shows_form() const { return content_.what == page_content::kind::form; }
    screen_action update_form(screen_context& ctx);
    void follow_selection();
    /// On a list, a line wholly on the page is chosen in place of one the page has scrolled away
    /// from: the nearest to it.
    void keep_selection_shown();
    /// The bar beside the rows (there is one only while there are more than the page shows).
    ui::scroll_bar bar() const;
    /// Rows below the title, and the room across them, as the layout has them.
    std::size_t page_rows() const {
        return static_cast<std::size_t>(std::max(1, assets_.layout.page.rows));
    }
    int view_width() const { return assets_.layout.page.columns * assets_.layout.page.cell_width; }
    std::size_t last_first() const {
        return laid_.size() > page_rows() ? laid_.size() - page_rows() : 0;
    }
    /// How many rows scroll below the title (a table's headings take one).
    std::size_t rows_shown() const { return heading_ ? page_rows() - 1 : page_rows(); }

    cockpit_menu_screen::assets assets_;
    page_source source_;
    page_content content_;
    std::unique_ptr<cockpit_panel> panel_;
    window_places placed_; ///< where the layout's colours are that were given as no entries
    std::vector<row> laid_;
    std::optional<row> heading_; ///< a table's column titles, which do not scroll
    std::size_t first_ = 0, selected_ = 0;
    std::unique_ptr<form_view> form_;
    std::string not_shown_;
    bool shown_ = false;
    bool covered_ = false; ///< a page opened from this one is over it
};

} // namespace starspeed::games::screens
