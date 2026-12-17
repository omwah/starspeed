#pragma once
// The pages a pack gets for a screen it gives no layout for. They are laid out from the frame the
// game runs at and the size of its body font, so that a 1920 by 1080 game is not drawn in the
// original games' 320 by 200 units scaled up. They are for packs only: the original games and
// games with their own module keep their own layouts.

#include "content/content.h"
#include "core/layout.h"
#include "games/common/screens/chart_layout.h"
#include "games/common/screens/system_view_layout.h"
#include "games/common/ui/talk_boxes.h"
#include "games/common/ui/ui.h"
#include "render/renderer.h"

#include <cctype>
#include <string>
#include <string_view>

namespace starspeed::games::screens {

/// The frame a game is drawn in: its reference picture, or the original games' 320 by 200 for a
/// game that does not draw in true colour.
struct default_page_frame {
    int width = core::layout_space::default_width;
    int height = core::layout_space::default_height;
    bool square = false; ///< square pixels (a true colour game), not the original games' tall ones
    friend constexpr bool operator==(const default_page_frame&, const default_page_frame&) = default;
};

/// The measures a default page is laid out with, in the units of its space.
struct default_metrics {
    core::layout_space space;
    int glyph = 8;  ///< how far one letter advances
    int text = 9;   ///< how tall a line of letters is
    int row = 10;   ///< the step from one line of a list to the next
    int margin = 6; ///< the room round a page
    int pad = 4;    ///< the room inside a frame
    /// Whether the space is wide enough to set a page's two parts side by side.
    bool wide() const { return space.width >= 480; }
};

/// The space and measures for `frame` and a game's body font: the space is the frame divided by
/// whole pixels to a unit, as many as set about thirty lines of the font to the frame's height (at
/// least what the font itself is drawn at). The original games' frame, 320 by 200, is its own space.
default_metrics default_metrics_for(const default_page_frame& frame, const content::font& body);

/// The words under a page that say its keys.
inline constexpr const char* system_hint = "UP DOWN MOVE   RETURN CHOOSE   ESC BACK";
inline constexpr const char* chart_hint = "UP DOWN CHOOSE   RETURN TRAVEL   ESC BACK";
inline constexpr const char* trade_hint = "ARROWS MOVE   RETURN CHOOSE   ESC BACK";

/// The system page's layout in `m`: the name above, the system's facts in a frame, the menu in a
/// frame under them, room for the six lines the page can have, and a line of keys. With `picture`
/// the facts take the left of their row and the system's picture, scaled to its area and framed,
/// the right (in a narrow space it is left out). `descriptions` says whether the game describes
/// its systems. With `fuel` the facts have a line more, for the fuel aboard.
system_view_layout default_system_view_layout(const default_metrics& m, bool descriptions,
                                              bool picture = false, bool fuel = false);

/// The star chart as a list in `m`: a heading, the systems one to a line (the list scrolls where
/// they are more than the page holds), and a line of keys. The chart is moved with the menu's keys.
chart_layout default_chart_layout(const default_metrics& m);

/// Where the default conversation page puts its parts, for `count` choices. The drawing and the
/// pointer both read it, so that what is shown and what is pointed at cannot disagree. In a wide
/// space the scene (a frame for the speaker's picture, or for the name where the pack has none)
/// is on the left over the words, which are in a frame on the right; the replies are buttons under
/// them, one to a row, with the scroll arrows to the left of the rows. In a narrow space the name
/// is a heading and the words take the whole width.
struct default_talk_geometry {
    int top = 0, hint_y = 0;
    int words_h = 0;     ///< the height of the scene and of the words
    int choice_rows = 1; ///< buttons the page holds at once
    int choices_y = 0, choices_h = 0;
    bool wide = false;   ///< the scene is drawn
    render::rect scene{}, words{};
    int button_h = 0, step = 0;      ///< a button's height, and from one button to the next
    int buttons_x = 0, buttons_w = 0;
    int arrow_w = 0;
    /// The words' box in `colours`: the panel, and the speaker's name over the words where the
    /// page is wide (the picture may not show it).
    ui::words_box_look words_look(const default_metrics& m, const ui::theme& colours) const;
    /// The replies' box in `colours`: the scroll arrows on the left, the buttons right of them.
    ui::answer_list_look answers_look(const default_metrics& m,
                                      const ui::theme& colours = {}) const;
    /// Where the choice `k` buttons from the top is: the button's rectangle, which is also what
    /// is lit when it is the chosen one.
    render::rect choice_band(const default_metrics& m, int k) const {
        return answers_look(m).band(k);
    }
    /// The scroll arrows (the first button's side up, the last one's down).
    render::rect up_arrow(const default_metrics& m) const { return answers_look(m).up_arrow(); }
    render::rect down_arrow(const default_metrics& m) const { return answers_look(m).down_arrow(); }
};
default_talk_geometry default_talk_geometry_for(const default_metrics& m, int count);

/// Where the default trade page puts its parts. In a wide space: the title in a bar, the two
/// lists with a panel for the table between them, a rule, the buttons, the message in a bar, and
/// the keys. In a narrow one: the title, the two lists, five lines of the table, the buttons.
struct default_trade_geometry {
    bool wide = false;
    int top = 0, hint_y = 0, info_y = 0;
    int button_y = 0, button_h = 0, button_w = 0;
    int frame_w = 0, frame_h = 0;
    int rows = 1; ///< lines of a list the frame holds
    int rule_y = 0;
    render::rect title_bar{}, middle{}, message_bar{}; ///< (wide only)
    int middle_w = 0;
    /// The left edge of the frame of the left list (`right` false) or the right one.
    int list_x(const default_metrics& m, bool right) const {
        if (!right)
            return m.margin;
        return m.margin + frame_w + m.margin + (wide ? middle_w + m.margin : 0);
    }
    /// The highlight's rectangle of the list's line `k` from its top, in the list at `x`.
    render::rect row_band(const default_metrics& m, int x, int k) const {
        return {x + m.pad, top + m.pad + m.row - 1 + k * m.row, frame_w - 2 * m.pad, m.row};
    }
    /// The rectangle of button `b` (0 to 2).
    render::rect button(const default_metrics& m, int b) const {
        return {m.margin + b * (button_w + m.margin), button_y, button_w, button_h};
    }
};
/// `buttons` is how many buttons the row under the lists holds: the deal, the clear and a pack's extra buttons; they are
/// as wide as three would be, or narrower where there are more.
default_trade_geometry default_trade_geometry_for(const default_metrics& m, int buttons = 2);

/// Draws a panel: `area` filled in the theme's panel colour and framed, in the frame colour or
/// (`lit`) the highlight.
void draw_default_panel(render::renderer& r, const ui::theme& colours, const render::rect& area,
                        bool lit = false);

/// Draws `picture` scaled to lie inside `area` (in proportion, in the middle), after the panel.
/// An indexed picture's colours are installed, and the toolkit's keep entries 240 to 255. False
/// (nothing drawn) for a picture that is not indexed.
bool draw_default_picture(render::renderer& r, const ui::theme& colours, const render::rect& area,
                          const content::image& picture);

/// Draws a scroll arrow (a solid triangle) in the middle of `area`, up or down.
void draw_default_arrow(render::renderer& r, const render::rect& area, bool up,
                        render::color_index colour);

/// The name of the picture a default page looks for: `folder`, then `name` in lower case (the
/// picture is pictures/<folder>/<name>.png of the pack).
inline std::string default_picture_name(std::string_view folder, std::string_view name) {
    std::string out(folder);
    out += '/';
    for (const char ch : name)
        out += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

/// Whether (x, y) lies inside `r`.
inline bool in_rect(const render::rect& r, int x, int y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

} // namespace starspeed::games::screens
