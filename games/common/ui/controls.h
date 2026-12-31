#pragma once
// A small set of controls for a page: words, buttons, switches, sliders, choices, lists, tables,
// text fields, pictures, tips and tabs, laid out in rows, columns, grids, scrolling areas and
// panels.
//
// A page is described afresh whenever it may have changed (`control_page`), with its present
// values; `control_set` lays it out, takes a tick's input and says what happened, and draws the
// page as it was last laid out. A click is judged by that last layout, and drawing changes nothing.
// Everything is decided in the tick, in whole units, from the input alone, so that a recording
// gives the same page every time. Looks come from a `control_skin` (control_skin.h).

#include "content/content.h"
#include "games/common/ui/scroll_bar.h"
#include "input/input.h"
#include "render/renderer.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::ui {

struct control_skin;

/// Where a control's own drawing is done (`control_options::paint`), and how the control is.
struct control_paint {
    render::renderer& r;
    const content::font& font;
    render::rect area{};
    int text = -1;        ///< the colour of its words (an entry of the page's palette; -1: none)
    bool focused = false; ///< it has the focus
    bool enabled = true;
};

/// How something that is on or off is drawn: a check box (what a skin that says nothing gives), a
/// small switch with "On" or "Off" beside it, or "Off" and "On" side by side with the one that
/// holds filled.
enum class toggle_style : std::uint8_t { check, toggle_switch, pair };

enum class control_kind {
    words,
    button,
    toggle,
    slider,
    choice,
    line,  ///< a line of a list or a table that can be chosen
    heads, ///< a table's headings
    text_field,
    picture,
    tabs,
    column,
    row,
    grid,
    scroll,
    panel,
};

/// Widths a control may ask for in a row (a number above 0 is that many units).
inline constexpr int fill_width = 0; ///< a share of what the others leave
inline constexpr int fit_width = -1; ///< as wide as its words

struct control_options {
    std::string id{}; ///< the name the page keeps it by, where its words repeat or change
    bool enabled =
        true; ///< a greyed control is skipped by the keys; a greyed container greys all in it
    std::string why{};  ///< why it is greyed, shown when it (or one in it) is pointed at
    std::string tip{};  ///< shown when it is pointed at, or after a while with the focus
    std::string look{}; ///< a variant of the skin's look for the kind ("danger")
    std::optional<toggle_style> style{}; ///< a toggle: its own drawing, over the skin's
    int width = fill_width;
    std::optional<render::rect> at{}; ///< an exact place, outside the rows and columns
    bool chosen = false; ///< a line: the one last taken, which stays marked without the focus
    std::string shows{}; ///< a slider: what is written for its value, in place of the number
    int value_room = 0;  ///< a slider: the units kept for that at its right (0: a number's)
    int label_room = 0;  ///< a slider: the units its words need at its left, where over half
    bool stops = false;  ///< a scrolling area: Up and Down stop at its ends, and do not go round
    /// The control a direction goes to from this one, by name, where the guess is not wanted.
    std::string up{}, down{}, left{}, right{};
    /// A button, a line or words: draws what is inside it, in place of its words; its box and the
    /// mark of the focus are drawn as any other's.
    std::function<void(const control_paint&)> paint{};
    /// A line whose good is given and taken: Left and Right on it, and a click in the left and the
    /// right half of as many units at its right end, are told as a change of -1 and of 1.
    int steps = 0;
    int line_height = 0;   ///< a scrolling area: how tall its lines are, one right under the other
                           ///< (0: as a control is, with the skin's gap between them)
    bool headings = false; ///< a scrolling area: a line scrolled to its top keeps the words over it
    /// Colours of its words in place of the skin's, as a layout holds colours (ui/colour_places.h;
    /// -1: the skin's). They are the words' at rest, and in every state whose words the skin leaves
    /// as they are at rest; a greyed control is greyed all the same.
    int colour = -1;
    int value_colour = -1; ///< of the value beside them (-1: as the words; of a text field, as the
                           ///< skin has what is typed)
    std::vector<int> part_colours{}; ///< a line's cells or a strip's tabs, each over `colour`
};

/// One control, or a container and what is in it, as a page describes it.
struct control_node {
    control_kind kind = control_kind::words;
    std::string name; ///< its words
    control_options options;
    int value = 0; ///< a switch: 0 or 1; a slider's value; a choice's or tab's number
    int low = 0, high = 0, step = 1; ///< a slider's range
    int count = 0;                  ///< a grid's columns, a scrolling area's lines, a text's length
    std::string text;               ///< a text field's words
    std::vector<std::string> parts; ///< a choice's or tabs' names, a line's cells
    std::vector<int> shares;        ///< how a line's cells share its width
    std::shared_ptr<const content::image> image;
    int image_w = 0, image_h = 0;
    std::vector<control_node> children;
};

/// A page as it is described: the controls with their present values, from the top. A control added
/// between `row` (or another container) and `end` is in that container.
class control_page {
public:
    control_page();

    void words(std::string text, control_options options = {});
    void button(std::string name, control_options options = {});
    void toggle(std::string name, bool on, control_options options = {});
    void slider(std::string name, int value, int low, int high, int step,
                control_options options = {});
    void choice(std::string name, std::vector<std::string> values, int current,
                control_options options = {});
    void text_field(std::string name, std::string value, int most, control_options options = {});
    void picture(std::shared_ptr<const content::image> image, int w, int h,
                 control_options options = {});
    void tabs(std::string name, std::vector<std::string> titles, int current,
              control_options options = {});
    /// A line of cells that can be chosen; `name` is its identity, `shares` how the cells divide
    /// it.
    void line(std::string name, std::vector<std::string> cells, std::vector<int> shares,
              control_options options = {});
    void heads(std::vector<std::string> cells, std::vector<int> shares);

    void column(control_options options = {});
    void row(control_options options = {});
    void grid(int columns, control_options options = {});
    /// Lines of one height, `lines` of them shown at once, with a scroll bar where there are more.
    void scroll(std::string name, int lines, control_options options = {});
    void panel(std::string title, control_options options = {});
    void end();

    const control_node& root() const { return root_; }

private:
    control_node& add(control_kind kind, std::string name, control_options options);
    void open(control_kind kind, std::string name, control_options options);

    control_node root_;
    std::vector<std::size_t> open_; ///< the way from the root to the container being filled
};

/// Something a tick's input did to a page.
struct control_event {
    enum class kind {
        chosen,  ///< a button or a line was taken
        changed, ///< a switch, slider, choice, tab or text field has a new value (`value`, `text`)
        back,    ///< the page was asked to be left
    };
    kind what = kind::chosen;
    std::string id;
    int value = 0;
    std::string text;
    friend bool operator==(const control_event&, const control_event&) = default;
};

/// Where the value of a control begins, from its left: the right half, past the gutter.
inline int value_column(int width, int gutter) {
    return width / 2 + gutter;
}

/// Where a slider's track begins: there too, or further along where its words need the room.
inline int slider_start(int width, int label_room, int gutter) {
    return std::max(value_column(width, gutter), label_room + gutter);
}

/// Where cell `i` of a line starts, and the most its words may take, for a line laid in `area`.
struct cell_place {
    int x = 0;
    int room = 0;
};
cell_place line_cell(const control_node& line, std::size_t i, const render::rect& area, int pad,
                     int gutter);

/// A control where it was laid out.
struct placed_control {
    const control_node* node = nullptr;
    std::string id;      ///< its group's names and its own, joined with '/'
    render::rect area{}; ///< empty for a line scrolled out of sight
    render::rect room{}; ///< what it is to lie in: the page's area, or the exact place it is in
    bool shown = true;
    bool focusable = false; ///< can have the focus (a greyed control cannot)
    bool enabled = true;    ///< (it and all it is in)
    std::string why{};    ///< why it is not: its own reason, or the nearest it is in that gives one
    int row_group = -1;   ///< the row it is in, if any (Left and Right go round in it)
    bool in_grid = false; ///< (a grid does not go round)
    int scroll_group = -1; ///< the scrolling area it is in, if any
    int line = 0;          ///< its number in that area
    render::rect mark{};   ///< a toggle: where its box, switch or pair is
    toggle_style style{};  ///< and which of those it is
    bool tip_repeats = false; ///< its tip says only what is on screen, whole: it is not shown
};

/// How long a direction is held before it repeats, and how often it then does, in ticks.
inline constexpr int repeat_after = 24, repeat_every = 5;
/// How long a control has the focus before its tip comes up, in ticks.
inline constexpr int tip_after = 40;

/// The controls of one page on display: what has the focus, what is scrolled where, what is being
/// typed. It holds no value of the page's: those are in what the page describes.
class control_set {
public:
    /// Lays `page` out in `area`, in the units of the page's space, with the font and the skin's
    /// measures. A page with a mistake (two controls of one name in a group, a slider with no
    /// range) is refused: `error` says what, and nothing is laid out.
    bool set(control_page page, const render::renderer& r, const content::font& font,
             const control_skin& skin, const render::rect& area);
    const std::string& error() const { return error_; }
    bool laid_out() const { return !placed_.empty(); }

    /// Takes a tick's input, judged by the page as last laid out, and says what happened. Lay the
    /// page out again after it.
    std::vector<control_event> handle(const input::input_state& in);

    /// Draws the page as last laid out.
    void draw(render::renderer& r, const content::font& font, const control_skin& skin) const;

    const std::vector<placed_control>& placed() const { return placed_; }
    /// The control of that id; a panel or a list only where no control the player works has it.
    const placed_control* find(std::string_view id) const;
    const std::string& focus() const { return focus_; }
    /// Gives the focus to `id`, if it can have it.
    void focus_on(std::string_view id);
    /// Whether a text field is being typed in.
    bool typing() const { return !typing_.empty(); }
    /// The first line shown of the scrolling area `id`.
    int scrolled(std::string_view id) const;
    /// The control whose tip or reason is up (empty: none).
    std::string tip_of() const;

private:
    struct area_state {
        int first = 0;
    };
    struct scroller {
        std::string id;
        render::rect area{};
        int shown = 1, count = 0, bar_w = 0;
        bool headings = false;
        std::size_t end = 0; ///< how many controls were placed when its lines had been
        bool stops = false;
    };
    enum class way { up, down, left, right };

    void lay_out(const render::renderer& r, const content::font& font, const control_skin& skin,
                 const render::rect& area);
    int height_of(const control_node& node, int width) const;
    int width_of(const control_node& node) const;
    /// How wide each control in a row is (0 for one with a place of its own, which takes no share).
    std::vector<int> widths_in_row(const control_node& row, int width) const;
    void place_mark(placed_control& c, const control_skin& skin) const;
    bool tip_repeats(const placed_control& c) const;
    void place(const control_node& node, const render::rect& area, const std::string& path,
               placed_control in);
    bool follow_focus();
    /// Gives the focus to what the pointer is on.
    void point_focus(std::string_view id);
    int index_of(std::string_view id) const;
    int under(int x, int y) const;
    /// Whether a control placed after the first `after` is drawn over (x, y).
    bool covered(std::size_t after, int x, int y) const;
    void move(way direction, bool fresh);
    int neighbour(int from, way direction, bool fresh) const;
    void activate(int at, std::vector<control_event>& out);
    void click(int at, int x, std::vector<control_event>& out);
    void change(const placed_control& c, int value, std::vector<control_event>& out);
    void slide(const placed_control& c, int x, std::vector<control_event>& out);
    void type(const input::input_state& in, std::vector<control_event>& out);
    void scroll_by(std::size_t area, int lines);
    bool scroll_input(const input::input_state& in);
    scroll_bar bar_of(const scroller& s) const;
    void drag_bar(int y);
    void release_button(const input::input_state& in, int pointed, std::vector<control_event>& out);

    std::unique_ptr<control_page> page_;
    std::vector<placed_control> placed_;
    std::vector<scroller> scrollers_;
    std::string error_;
    std::string focus_;
    std::string followed_; ///< the focus the scrolling areas last followed
    /// Whether the pointer gave the focus: a list then stays where it is, so that a click lands on
    /// the line that is under it.
    bool focus_by_pointer_ = false;
    int focus_index_ = 0;  ///< where the focus was among the controls (for one that has gone)
    std::map<std::string, area_state, std::less<>> scroll_;
    std::string typing_, dragging_, held_, hover_;
    std::string pressing_;    ///< the button the pointer went down on, until it is let go
    std::string bar_dragged_; ///< the scrolling area whose thumb the pointer has
    int bar_grab_ = 0;        ///< and how far down the thumb it took it
    int held_ticks_[4] = {-1, -1, -1, -1}; ///< since a direction went down here (-1: it did not)
    int erase_ticks_ = -1;                 ///< the same of Backspace, while typing
    int focus_ticks_ = 0;
    bool pointer_hover_ = false;
    // (The measures of the layout, from the skin and the font.)
    int row_ = 18, pad_ = 4, gap_ = 4, line_gap_ = 1, text_ = 12;
    int gutter_ = 0;
    render::rect whole_{};
    const render::renderer* measuring_ = nullptr;
    const content::font* font_ = nullptr;
    const control_skin* skin_ = nullptr; ///< (only while laying out)
};

} // namespace starspeed::games::ui
