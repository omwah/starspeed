#pragma once

#include "games/common/screens/cockpit_menu.h"

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

/// The colours the words of a mod's page may have.
enum class page_colour { green, white, red, yellow, blue, grey };

struct page_words {
    std::string text;
    bool bold = false;
    page_colour colour = page_colour::green;
};

/// What a mod's page shows, as plain data: the program draws it in the cockpit's dark view.
struct page_content {
    enum class kind { text, list, table, free };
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
};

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
};

/// A page a mod has made: words, a list of choices, a table, or words placed on a grid of cells.
/// Words wrap, and the page scrolls up and down. Escape leaves it.
class mod_page_screen final : public screen {
public:
    /// The width of a cell and the height of a row of the grid, in the picture's pixels.
    static constexpr int cell_width = 6, row_height = 9;
    /// How many cells fit across the view, and how many rows below the title.
    static constexpr int columns = 40, rows = 9;
    /// What stands at the end of a table's cell that did not fit.
    static constexpr std::string_view cut_mark = "..";
    /// How many rows a notch of the mouse's wheel scrolls.
    static constexpr int wheel_rows = 3;

    mod_page_screen(cockpit_menu_screen::assets a, page_source source);

    std::string_view name() const override { return source_.name; }
    core::layout_space layout() const override { return assets_.layout.space; }
    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;
    screen_action old_update(screen_context& ctx);
    void old_draw(screen_context& ctx);
    bool old_path = false; ///< (temporary: draws and runs as before the layout)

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

private:
    void lay_out(render::renderer& r);
    bool refresh(render::renderer& r);
    void follow_selection();
    /// On a list, a line wholly on the page is chosen in place of one the page has scrolled away
    /// from: the nearest to it.
    void keep_selection_shown();
    /// The arrow head a click at `x`, `y` (pixels of the picture) is on: -1 the one above, 1 the
    /// one below, 0 none (a head that is not shown is not there to click).
    int arrow_at(int x, int y) const;
    int old_arrow_at(int x, int y) const;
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
    std::vector<row> laid_;
    std::optional<row> heading_; ///< a table's column titles, which do not scroll
    std::size_t first_ = 0, selected_ = 0;
    bool shown_ = false;
    bool covered_ = false; ///< a page opened from this one is over it
};

} // namespace starspeed::games::screens
