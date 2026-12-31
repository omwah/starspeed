#pragma once
// What the pages drawn in the cockpit's window are drawn over.

#include "content/content.h"
#include "games/common/screens/cockpit_panel.h"
#include "games/common/screens/window_layout.h"
#include "games/common/ui/scroll_bar.h"
#include "games/common/ui/ui.h"

#include <bitset>
#include <memory>

namespace starspeed::games::screens {

/// The picture behind a page, as large as the pages' space: the cockpit as `panel` composes it with
/// `readings` (when the layout is over the cockpit and there is a panel), or else the layout's
/// clear colour with `backdrop` (if any) at its top left corner.
content::image window_backdrop(const window_pages_layout& layout, cockpit_panel* panel,
                               const instrument_readings& readings,
                               const std::shared_ptr<const content::image>& backdrop);

/// Puts the colours of `layout` that are no entries in entries of `palette` that nothing on the
/// page uses, and the entries in the layout (a layout drawn in full colour keeps them). `also` are
/// entries the page draws in beside the cockpit or the backdrop; `planet`: it shows the status
/// page's planet, whose colours are written over the palette.
struct window_places {
    std::bitset<256> entries; ///< those the colours are in
    /// Whether the menu's `green`, which comes up from black in some pages, was one of the colours,
    /// and whether its entry is its alone, so that the page may change it.
    bool menu_own = false, menu_alone = false;
    bool page_own = false; ///< whether a mod page's `green` was one
};
window_places place_window_colours(window_pages_layout& layout, content::palette& palette,
                                   cockpit_panel* panel, const instrument_readings& readings,
                                   const std::shared_ptr<const content::image>& backdrop,
                                   const std::bitset<256>& also = {}, bool planet = false);

/// Clears the page, before its picture is drawn, to the layout's colour behind everything.
void clear_window(render::renderer& r, const window_pages_layout& layout,
                  const content::image* backdrop);

/// Draws `picture`, as `window_backdrop` made it: over the cockpit's picture in full colour where
/// the page is in the cockpit `panel` has, and that has one.
void draw_window_backdrop(render::renderer& r, const content::image& picture, cockpit_panel* panel);

/// Draws `view`, a picture in full colour, over the whole of `space`: nothing where there is none,
/// or where the renderer draws 256 colours (what is under it is seen there).
void draw_full_colour_view(render::renderer& r, const core::layout_space& space,
                           const content::image* view);

/// The panel of the cockpit a page shows, if its layout is over the cockpit and there is one.
std::unique_ptr<cockpit_panel> window_panel(const window_pages_layout& layout,
                                            const cockpit_panel::assets& cockpit,
                                            const content::palette& palette,
                                            const instrument_readings& readings);

/// The colours of a scroll bar in the window: its bright parts in `bright`, its dim ones in
/// `faint`, unless that is only the colour of the words (`words`: no faint one was to be had), when
/// they are the toolkit's where the page has its colours, and else left out.
inline ui::scroll_bar_look bar_colours(const window_pages_layout& l, const ui::theme& toolkit,
                                       int bright, int faint, int words) {
    return {bright, faint != words ? faint : l.over_cockpit() ? -1 : toolkit.dim.number()};
}

} // namespace starspeed::games::screens
