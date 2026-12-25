#pragma once
// The windows of a room (`windows` of its set file): a flat picture of what is outside
// (screens/outside_view.h) laid on the pane as the room's picture shows it, slanted by the pane's
// four corners, and cut to the glass by a mask, so that the window's bars and what stands before it
// stay in front.

#include "content/content.h"
#include "games/wide/room/room_set.h"

#include <array>
#include <utility>

namespace starspeed::games::room {

/// A window's pane as it is drawn over the room's backdrop, and where.
struct pane {
    content::image picture; ///< RGBA: clear where there is no glass
    int x = 0, y = 0;
};

/// The box about a window's corners, in the room's units: what its mask is the size of.
struct pane_box {
    int x = 0, y = 0, w = 0, h = 0;
};
pane_box box_of(const std::array<std::pair<int, int>, 4>& corners);

/// Why the corners are no pane (empty: they are one): four corners with no dent, in order from the
/// top left one to the right, down and back, with some width and height.
std::string corners_fault(const std::array<std::pair<int, int>, 4>& corners);

/// The size in pixels of the picture of what is outside that `window` wants: as wide as the longer
/// of its upper and lower edges, and as high as its `high` asks for (or, with none, as the longer
/// of its two sides).
std::pair<int, int> view_size(const window_record& window);

/// Why `mask` is no mask for `window` (empty: it is one): it must be a grey picture (no palette, no
/// colours) of the size of the box about the window's corners.
std::string mask_fault(const window_record& window, const content::image& mask);

/// `view` (RGBA) laid on the pane of `window` and cut to `mask` (null: the whole pane is glass),
/// white where the glass is, black where it is not, and the greys between partly.
pane glazed(const window_record& window, const content::image& view, const content::image* mask);

} // namespace starspeed::games::room
