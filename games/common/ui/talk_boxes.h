#pragma once
// The talk page's boxes, standing on their own: the words in a panel (the speaker's name over them,
// pages of words turned with Left and Right), the answers as buttons one to a row (the chosen one
// lit, scroll arrows where there are more answers than rows, the keys, the pointer and the wheel),
// and a menu page's plain list of lines with the chosen line on a bar. None of them needs a
// conversation, a dialogue file or a speaker's picture: the default talk page and the menu pages
// are drawn with them, and a 3D scene can put them anywhere over its picture. What a box looks
// like and where it is comes in a "look", which a game's page makes from its own measures and a
// pack's `layouts/boxes.json` (see `box_record`) may change key by key.

#include "content/content.h"
#include "core/layout.h"
#include "games/common/ui/scroll_bar.h"
#include "games/common/ui/ui.h"
#include "input/input.h"
#include "render/renderer.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::ui {

/// Where a line of words stands in its box.
enum class box_align { left, centre, right };

/// Draws a scroll arrow (a solid triangle) in the middle of `area`, up or down.
void draw_arrow(render::renderer& r, const render::rect& area, bool up, render::color_index colour);

/// Whether (x, y) lies inside `r`.
inline bool inside(const render::rect& r, int x, int y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

/// How a words box is drawn: where, its measures and its colours. A colour of -1 is not drawn.
struct words_box_look {
    render::rect area{};
    int pad = 4;      ///< the room inside the frame (the words start one more in)
    int row = 10;     ///< from one line to the next
    int text = 9;     ///< how tall a line of letters is (the page count stands on the bottom one)
    int colour = 250; ///< the words
    int speaker_colour = 252; ///< the speaker's name
    int pages_colour = 247;   ///< the page count, "<  1/3  >"
    int panel = 242;          ///< the fill (-1: none, the words straight over what is under)
    int frame = 246;          ///< the frame (-1: none)
    bool speaker = true;      ///< the speaker's name is the first line
    box_align align = box_align::left;
};

/// The words a speaker says, in a box: wrapped to its width, in pages of as many lines as it holds.
class words_box {
public:
    /// Turns the pages with `ui.left` and `ui.right` (the page shown is held to the words' pages
    /// as they are drawn).
    void handle(const input::input_state& in);
    /// Back to the first page (new words).
    void first_page() { page_ = 0; }
    int page() const { return page_; }
    /// Holds the page shown to the words' `pages` (from 1), as drawing does.
    void hold(int pages) { page_ = std::clamp(page_, 0, std::max(1, pages) - 1); }
    /// How many pages `words` take in the box `look` (as `draw` sets them out).
    static int pages(const render::renderer& r, const content::font& font, const words_box_look& look,
                     std::string_view words);
    /// Draws the panel, the speaker's name (if the look has a line for it) and, if `words` are
    /// given, the page of them shown, with the page count where there is more than one page.
    void draw(render::renderer& r, const content::font& font, const words_box_look& look,
              std::string_view speaker, std::optional<std::string_view> words);
    /// The same with the words wrapped already (as `wrap` wraps them; null: no words), for a
    /// caller that keeps them from one picture to the next.
    void draw_lines(render::renderer& r, const content::font& font, const words_box_look& look,
                    std::string_view speaker, const std::vector<std::string>* lines);
    /// The lines `words` take in the box `look`, as `draw` sets them out.
    static std::vector<std::string> wrap(const render::renderer& r, const content::font& font,
                                         const words_box_look& look, std::string_view words);
    /// How many pages `lines` lines take in the box `look`.
    static int pages_of(const words_box_look& look, std::size_t lines);

private:
    int page_ = 0;
};

/// How an answers box is drawn. Its rectangle holds the scroll arrows on one side (as wide as a
/// button is high, `gap` from the buttons) and the buttons, one to a row, in the rest.
struct answer_list_look {
    int x = 0, y = 0, w = 0;      ///< the box: its left, its top and its width
    int rows = 1;                 ///< buttons shown at once
    int button_h = 14, step = 16; ///< a button's height, and from one button to the next
    int pad = 4;                  ///< an answer's words start `pad + 2` in from its button's left
    int text = 9; ///< how tall a line of letters is (the words are in the button's middle)
    int gap = 6;  ///< between the arrows and the buttons
    bool arrows_right = false; ///< the arrows on the right of the buttons, not the left
    int colour = 250, dim = 247, highlight = 252, highlight_text = 240;
    int button = 243; ///< the fill of a button that is not chosen (-1: none)
    int frame = 246;  ///< the frame of a button that is not chosen, and of an arrow (-1: none)

    int arrow_w() const { return button_h; }
    int buttons_x() const { return arrows_right ? x : x + arrow_w() + gap; }
    int buttons_w() const { return w - arrow_w() - gap; }
    /// How tall the box is: its rows of buttons.
    int height() const { return rows * step - (step - button_h); }
    /// The button `k` rows from the top: also what is lit when it is the chosen one.
    render::rect band(int k) const { return {buttons_x(), y + k * step, buttons_w(), button_h}; }
    render::rect up_arrow() const {
        return {arrow_x(), y, arrow_w(), rows > 1 ? button_h : button_h / 2};
    }
    render::rect down_arrow() const {
        const int h = rows > 1 ? button_h : button_h / 2;
        return {arrow_x(), y + height() - h, arrow_w(), h};
    }
    /// What is between the arrows: the thumb runs there, where there is room for it.
    render::rect track() const {
        const auto up = up_arrow(), down = down_arrow();
        const int gap = step - button_h > 1 ? step - button_h : 1, top = up.y + up.h + gap;
        return {up.x, top, up.w, down.y - gap - top > 0 ? down.y - gap - top : 0};
    }

private:
    int arrow_x() const { return arrows_right ? x + buttons_w() + gap : x; }
};

/// Answers to choose from, as buttons: the up and down keys (passing over an answer that cannot be
/// taken), the choosing key, the pointer over a button, a click, the wheel three answers a notch, a
/// click on a scroll arrow as a notch. The window of buttons shown follows the chosen answer.
class answer_list {
public:
    void set_items(std::vector<menu::item> items) { menu_.set_items(std::move(items)); }
    const std::vector<menu::item>& items() const { return menu_.items(); }
    int selected() const { return menu_.selected(); }
    void select(int index) { menu_.select(index); }
    /// The keys: up, down, the choosing key and backing out (see `ui::menu::handle`).
    menu::result handle(const input::input_state& in) { return menu_.handle(in); }
    /// The plain list the answers are kept in (a page that draws them otherwise).
    const menu& as_menu() const { return menu_; }

    /// The first answer shown when `rows` are.
    int first_shown(int rows) const { return selected() >= rows ? selected() + 1 - rows : 0; }
    /// The pointer: a move over a button that can be taken chooses it, a notch of the wheel moves
    /// three, and a click (with the choosing key) on such a button takes it (`chosen` is set) or
    /// on a scroll arrow moves three. True when there was a click, on a button or not: the keys
    /// are then not read this tick.
    bool point(const input::input_state& in, const answer_list_look& look, int& chosen);
    void draw(render::renderer& r, const content::font& font, const answer_list_look& look) const;

private:
    menu menu_;
};

/// How a menu box (a menu page's lines) is drawn: the first line's corner, the width and the step
/// of the lines, and the chosen line's bar, `bar_height` rows high (0: `step`) from `bar_top` rows
/// below the line's top, two columns left of its words.
struct menu_list_look {
    int x = 100, y = 80, width = 120, step = 10;
    int bar_top = -1, bar_height = 0;
    theme colours; ///< `text`, `dim`, `highlight` (the bar) and `highlight_text` are used
    int rows = 0;  ///< lines shown at once (0: all); the others are scrolled to
    /// The bar of line `line`; the pointer is over the line where it is.
    render::rect bar_of(int line) const {
        return {x - 2, y + line * step + bar_top, width, bar_height > 0 ? bar_height : step};
    }
};

/// A menu page's lines, chosen with the keys or the pointer. Of more lines than the look shows at
/// once a window is shown, which follows the line chosen, with a scroll bar beside it: the wheel
/// and a click on an arrow move the window three lines, Page Up and Page Down and a click beside
/// the thumb as many as are shown.
class menu_list {
public:
    void set_items(std::vector<menu::item> items) {
        menu_.set_items(std::move(items));
        followed_ = -1;
    }
    const std::vector<menu::item>& items() const { return menu_.items(); }
    int selected() const { return menu_.selected(); }
    void select(int index) { menu_.select(index); }
    menu::result handle(const input::input_state& in) { return menu_.handle(in); }

    /// The first line shown.
    int first_shown(const menu_list_look& look) const;
    /// The bar beside the lines, left of them where there is room and else at their right, in a
    /// space `space` (there is one only where the lines are more than are shown).
    scroll_bar scrolling(const menu_list_look& look, const core::layout_space& space) const;

    /// The line whose bar is under (x, y), if any.
    std::optional<int> line_at(const menu_list_look& look, int x, int y) const;
    /// What a tick's pointer did: a move over a line that can be chosen chooses it; a click (with
    /// the choosing key) is `clicked`, with the line it is on if any (it chooses only that line).
    struct pointing {
        bool clicked = false;
        std::optional<int> line;
    };
    pointing point(const input::input_state& in, const menu_list_look& look,
                   const core::layout_space& space = {});
    void draw(render::renderer& r, const content::font& font, const menu_list_look& look,
              const core::layout_space& space = {}) const;

private:
    void scroll(int by, const menu_list_look& look);

    menu menu_;
    int first_ = 0;     ///< the first line shown, when `followed_` was the line chosen
    int followed_ = -1; ///< the line chosen when the window last followed it (or was moved)
};

/// The kinds of box.
enum class box_kind { words, answers, menu };

/// What a file says of a box (a pack's `layouts/boxes.json`, a 3D scene's `boxes`): every key
/// may be left out, and what is left out is what is under it (the page's own look, or an earlier
/// record). Places are in the units of the space the box is drawn in; colours are palette entries,
/// -1 for none where a part may be left undrawn.
struct box_record {
    box_kind kind = box_kind::words;
    std::optional<int> x, y;
    std::optional<int> w, h;                ///< words: the box; answers: `w` only
    std::optional<int> width, step;         ///< menu: the lines' width; answers and menu: the step
    std::optional<int> rows, button_h;      ///< answers
    std::optional<int> bar_top, bar_height; ///< menu
    std::optional<int> padding;             ///< words and answers: `pad`
    std::optional<int> colour, dim, highlight, highlight_text;
    std::optional<int> speaker_colour, pages_colour; ///< words
    std::optional<int> panel;                        ///< words
    std::optional<int> button;                       ///< answers
    std::optional<int> frame;                        ///< words and answers
    std::optional<box_align> align;                  ///< words
    std::optional<bool> speaker;                     ///< words
    std::optional<bool> arrows_right;                ///< answers (`"arrows": "right"`)
    std::string font; ///< a font of the pack by name (empty: the page's)
    friend bool operator==(const box_record&, const box_record&) = default;
};

/// `over` laid on `under`, key by key (both of one kind).
box_record lay_over(box_record under, const box_record& over);

/// A look with what `record` gives put in place of its own.
words_box_look apply(words_box_look look, const box_record& record);
answer_list_look apply(answer_list_look look, const box_record& record);
menu_list_look apply(menu_list_look look, const box_record& record);

/// The boxes of a pack's `layouts/boxes.json`, or of a 3D scene, by name: `words`, `answers` and
/// `menu` are the boxes of those kinds a scene uses unless it names another.
struct boxes_layout {
    std::map<std::string, box_record, std::less<>> boxes;
    const box_record* find(std::string_view name) const {
        const auto at = boxes.find(name);
        return at == boxes.end() ? nullptr : &at->second;
    }
    friend bool operator==(const boxes_layout&, const boxes_layout&) = default;
};

/// `over` laid on `under` box by box (a scene's boxes over the pack's): a box both name, if of
/// one kind, is the two laid over each other key by key; of two kinds, the later one alone.
boxes_layout lay_over(boxes_layout under, const boxes_layout& over);

} // namespace starspeed::games::ui
