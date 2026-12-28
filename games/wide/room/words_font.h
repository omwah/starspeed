// The size of a room's words. A game's own pages (the talk, the trade, the menus' settings) are
// laid out in a space where its body font is a comfortable size; a room may be laid out finer, a
// pixel to a unit, for the sake of its picture. Its words are to be as large as the pages' all the
// same.
#pragma once

#include "content/content.h"
#include "games/common/screens/default_pages.h"

namespace starspeed::games::room {

/// How much larger than it is cut a room's words are drawn: `times` / `over`, in lowest terms (1 /
/// 1: as the font is cut).
struct words_scale {
    int times = 1, over = 1;
    bool as_cut() const { return times == over; }
    friend constexpr bool operator==(const words_scale&, const words_scale&) = default;
};

/// The scale at which words in `body` are shown as high in a room of `space` as on the pages of a
/// game drawn in `frame`, each filling it, to the nearest quarter: never smaller than the font is
/// cut, so a room as coarse as the pages, or coarser, keeps its words as they are.
words_scale words_scale_for(const screens::default_page_frame& frame, const content::font& body,
                            const core::layout_space& space);

/// `font` that much larger, measured and drawn so in units. A finer finish of the font (`fine`) is
/// used where it has the pixels; else a font finer than a unit is drawn at more units to its
/// pixels, and one with no pixels to spare has each made a block.
content::font enlarged(const content::font& font, const words_scale& scale);

} // namespace starspeed::games::room
