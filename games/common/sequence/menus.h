#pragma once
// A game's menus as its files describe them (`menus.json`): pages, the words and pictures on
// them, where their lines go, and what choosing each line does.

#include "core/error.h"
#include "core/layout.h"
#include "games/common/sequence/front_json.h"
#include "games/common/ui/talk_boxes.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::sequence {

/// Words put on a page.
struct page_words {
    std::string words;
    int x = 0, y = 0;
    int colour = 250; ///< (this and the others of a page as a layout holds them: colour_places.h)
    align place = align::left;
};

/// A line of a menu and what choosing it does.
struct menu_choice {
    enum class action {
        new_game,  ///< a new game, in cluster `cluster`
        load_game, ///< the list of saved games, one of which is loaded
        settings,  ///< the settings
        menu,      ///< the page `target`, over this one
        back,      ///< back to the page under this one
        sequence,  ///< the sequence `target`, over this page
        screen,    ///< the game's screen called `target` (see `hooks::screen_catalog`)
        quit,      ///< the question whether the game is to end
        scene3d,   ///< the 3D scene `target`, over this page (played with no arguments)
        room,      ///< the room `target`, entered over this page by `entry` (with no arguments)
    };
    std::string label;
    action what = action::back;
    int cluster = 1;
    std::string target;
    std::string entry; ///< for `room`: the entry it is entered by (empty: none)
    /// For `screen`: the numbers the screen is asked for with (`species`, `level`, ...), by name.
    std::map<std::string, int, std::less<>> with;
    /// A variable of the game that must be set (not zero) before the line can be chosen (empty:
    /// always); until then the line is greyed and reads `locked_says`, else its label.
    std::string locked_until;
    std::string locked_says;
};

/// One page of the menus.
struct menu_page {
    std::string name; ///< what the page's screen reports
    core::layout_space space;
    int clear = 0; ///< the colour of the page under everything
    /// A palette picture drawn at the page's corner, with its colours, or one in full colour drawn
    /// as large as the page (empty: none).
    std::string background;
    /// A picture in full colour drawn over it, as large as the page, where the game draws full
    /// colour (empty: none). The page's colours stay the background's.
    std::string full_colour;
    std::vector<page_words> words;
    /// Where the lines go: the first's corner, their width and the step from one to the next.
    int x = 100, y = 80, width = 120, step = 10;
    /// The chosen line's bar: `bar_height` rows high (0: `step`, so that the bars of the lines
    /// meet), from `bar_top` rows below the line's top (the words are drawn from there).
    int bar_top = -1, bar_height = 0;
    struct line_colours {
        int text = 250, dim = 247, highlight = 252, highlight_text = 240;
    };
    line_colours colours;
    align lines_place = align::left; ///< the words in the bar: at its left, or in its middle
    /// The lines are buttons on a panel, as those of Settings and Pause are, in the colours of
    /// those menus: a page that says neither where its lines go nor their colours. The panel is
    /// where `buttons_at` says; what that leaves out, the page chooses.
    bool buttons = false;
    struct button_place {
        std::optional<int> x, y, width;
    };
    button_place buttons_at;
    /// The room round a button's words, and about the panel's edge, with a font `rows` high.
    static int button_pad(int rows) { return std::max(4, rows / 3); }
    /// How wide a line's words may be, in a font `rows` high.
    int words_room(int rows) const {
        const int pad = button_pad(rows);
        return !buttons ? width
                        : std::min(space.width - 2 * pad, buttons_at.width.value_or(space.width)) -
                              4 * pad;
    }
    /// How the lines are drawn and pointed at (the menu box of `ui::menu_list`).
    ui::menu_list_look lines_look() const {
        const auto entry = [](int colour) { return static_cast<render::color_index>(colour); };
        ui::theme drawn;
        drawn.text = entry(colours.text), drawn.dim = entry(colours.dim);
        drawn.highlight = entry(colours.highlight);
        drawn.highlight_text = entry(colours.highlight_text);
        return {x,
                y,
                width,
                step,
                bar_top,
                bar_height,
                drawn,
                lines_room(),
                lines_place == align::centre};
    }
    /// How many lines there is room for, down to the page's bottom: more are scrolled. (A line of
    /// which two thirds are on the page is on it: the words stand in the upper part of their bar.)
    int lines_room() const {
        const int high = bar_height > 0 ? bar_height : step;
        const int over = space.height - (2 * high + 2) / 3;
        return over < y + bar_top ? 1 : (over - y - bar_top) / step + 1;
    }
    /// The bar of line `line`, in the page's units; the pointer is over the line where it is.
    render::rect bar_of(int line) const { return lines_look().bar_of(line); }
    std::vector<menu_choice> choices;
    /// Every colour the page is drawn in, to be put in entries of its palette before it is.
    std::vector<int*> drawn_colours();
    /// What backing out (Escape) does: ask whether to quit, go back to the page under, or nothing.
    enum class backing { quit, back, none };
    backing back = backing::back;
};

/// The menus of a game.
struct menus {
    std::string first = "main_menu"; ///< the page the game starts at, and comes back to
    std::map<std::string, menu_page, std::less<>> pages;

    const menu_page* page(std::string_view name) const {
        const auto at = pages.find(name);
        return at == pages.end() ? nullptr : &at->second;
    }
    /// The names the lines give of what the action `what` opens, once each.
    std::vector<std::string> targets(menu_choice::action what) const;
    /// The pictures the pages are drawn on, once each.
    std::vector<std::string> pictures() const;
};

/// Reads the menus from their JSON. `file` names it in errors, with the page and the line: a key
/// that is not known, a value of the wrong kind or out of range, a first page or a line's page that
/// is not there is refused.
/// `names` are the colours the pack names (see `json_reader`).
core::result<menus> read_menus(std::string_view text, const std::string& file,
                               const ui::colour_names* names = nullptr);

} // namespace starspeed::games::sequence
