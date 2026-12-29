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
    friend constexpr bool operator==(const default_page_frame&,
                                     const default_page_frame&) = default;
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
/// least what the font itself is drawn at). The original games' frame, 320 by 200, is its own
/// space.
default_metrics default_metrics_for(const default_page_frame& frame, const content::font& body);

/// The words under a page that say its keys.
inline constexpr const char* chart_hint = "default_pages.chart_hint";

/// What the default system page (`system_screen::set_default_page`) keeps of a layout's record: its
/// space, and that the menu leaves out what cannot apply. Its places are made from the words it has
/// to show (default_system_page.cpp).
system_view_layout default_system_view_layout(const default_metrics& m);

/// The star chart as a list in `m`: a heading, the systems one to a line (the list scrolls where
/// they are more than the page holds), and a line of keys. The chart is moved with the menu's keys.
chart_layout default_chart_layout(const default_metrics& m);

/// Where the default conversation page puts its parts, for `count` choices. The drawing and the
/// pointer both read it, so that what is shown and what is pointed at cannot disagree. In a wide
/// space the scene (a frame for the speaker's picture, or for the name where the pack has none)
/// is on the left over the words, which are in a frame on the right; the replies are buttons under
/// them, a menu as wide as they need in the middle of the page. In a narrow space the name is a
/// heading and the words take the whole width.
struct default_talk_geometry {
    int top = 0, hint_y = 0;
    int words_h = 0;     ///< the height of the scene and of the words
    int choice_rows = 1; ///< buttons the page holds at once
    int choices_y = 0, choices_h = 0;
    bool wide = false; ///< the scene is drawn
    render::rect scene{}, words{};
    int button_h = 0, step = 0; ///< a button's height, and from one button to the next
    /// The words' box in `colours`: the panel, and the speaker's name over the words where the
    /// page is wide (the picture may not show it).
    ui::words_box_look words_look(const default_metrics& m, const ui::theme& colours) const;
    /// The replies' menu and the room it has.
    ui::answer_list_look answers_look(const default_metrics& m) const;
};
/// `choices_h` is how tall the menu of the choices would be with room for them all (0: as tall as
/// that many of one line each).
default_talk_geometry default_talk_geometry_for(const default_metrics& m, int count,
                                                int choices_h = 0);
/// The page with the replies of `list`, and where they are on it, set in `font`.
struct default_talk_page {
    default_talk_geometry places;
    ui::placed_answers replies;
};
default_talk_page default_talk_page_for(const default_metrics& m, const render::renderer& r,
                                        const content::font& font, const ui::answer_list& list);

/// Draws a panel: `area` filled in the theme's panel colour and framed, in the frame colour or
/// (`lit`) the highlight.
void draw_default_panel(render::renderer& r, const ui::theme& colours, const render::rect& area,
                        bool lit = false);

/// Draws `picture` scaled to lie inside `area` (in proportion, in the middle), after the panel.
/// An indexed picture's colours are installed, and the toolkit's keep entries 240 to 255. False
/// (nothing drawn) for a picture that is not indexed.
bool draw_default_picture(render::renderer& r, const ui::theme& colours, const render::rect& area,
                          const content::image& picture);

/// Whether (x, y) lies inside `r`.
inline bool in_rect(const render::rect& r, int x, int y) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

} // namespace starspeed::games::screens
