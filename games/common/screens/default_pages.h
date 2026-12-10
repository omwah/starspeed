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

} // namespace starspeed::games::screens
