#pragma once
// The pages a pack gets for a screen it gives no layout for. They are laid out from the frame the
// game runs at and the size of its body font, so that a 1920 by 1080 game is not drawn in the
// original games' 320 by 200 units scaled up. They are for packs only: the original games and
// games with their own module keep their own layouts.

#include "content/content.h"
#include "core/layout.h"
#include "games/common/screens/chart_layout.h"
#include "games/common/screens/system_view_layout.h"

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
/// frame (beside the facts in a wide space, under them in a narrow one), room for the six lines the
/// page can have, and a line of keys. `descriptions` says whether the game describes its systems.
system_view_layout default_system_view_layout(const default_metrics& m, bool descriptions);

/// The star chart as a list in `m`: a heading, the systems one to a line (the list scrolls where
/// they are more than the page holds), and a line of keys. The chart is moved with the menu's keys.
chart_layout default_chart_layout(const default_metrics& m);

/// Where the default conversation page puts its parts, for `count` choices. The drawing and the
/// pointer both read it, so that what is shown and what is pointed at cannot disagree.
struct default_talk_geometry {
    int top = 0, hint_y = 0;
    int words_h = 0;
    int choice_rows = 1; ///< lines of choices the frame holds
    int choices_y = 0, choices_h = 0;
    /// Where the choice `k` lines from the top of the frame is: its highlight's rectangle.
    render::rect choice_band(const default_metrics& m, int k) const {
        return {m.margin + m.pad, choices_y + m.pad - 1 + k * m.row, m.space.width - 2 * m.margin - 2 * m.pad,
                m.row};
    }
};
default_talk_geometry default_talk_geometry_for(const default_metrics& m, int count);

/// Where the default trade page puts its parts.
struct default_trade_geometry {
    int top = 0, hint_y = 0, info_y = 0;
    int button_y = 0, button_h = 0, button_w = 0;
    int frame_w = 0, frame_h = 0;
    int rows = 1; ///< lines of a list the frame holds
    /// The left edge of the frame of the left list (`right` false) or the right one.
    int list_x(const default_metrics& m, bool right) const {
        return right ? m.margin + frame_w + m.margin : m.margin;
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
default_trade_geometry default_trade_geometry_for(const default_metrics& m);

/// Whether (x, y) lies inside `r`.
inline bool in_rect(const render::rect& r, int x, int y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

} // namespace starspeed::games::screens
