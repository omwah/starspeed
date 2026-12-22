#pragma once
// A font made of a picture of its glyphs and a file of its measures.

#include "content/content.h"
#include "core/error.h"

#include <string_view>

namespace starspeed::games::pack {

/// Makes a font from `atlas`, a picture of equal cells of glyphs left to right and then down, and
/// `measures`, the text of a JSON object:
///
///     {"first_char": 32, "glyphs": 95, "cell_width": 8, "cell_height": 10, "height": 8,
///     "descender": 2,
///      "spacing": 1, "fixed_width": 0, "widths": [..]}
///
/// `first_char`, `glyphs`, `cell_width`, `cell_height` and `height` are needed. `detail` (1 to
/// 16, default 1) is how many of the font's pixels make a unit of the screen's space each way: a
/// font finer than a unit, whose measures are all in its own pixels. `height` and
/// `descender` (default 0) together are at most `cell_height`; `widths` (one for each glyph, each
/// at most `cell_width`) is needed when `fixed_width` (default 0, which says each glyph has its
/// own) is not. A pixel of the picture is ink when its index is not 0 (a palette picture), its
/// value is not 0 (a grey one) or it is not clear (a colour one: its alpha is not 0). Anything
/// else, or a picture too small for the glyphs, is refused. With `soft` 1 a pixel's value (or a
/// colour picture's alpha, scaled) is instead how much of it is ink, 0 to 16, and the font keeps
/// those shades for the renderers that blend them (the font's bits are the pixels at least half
/// ink); a value above 16 is refused. `fine_of` (a place in the file's list) is accepted and left to
/// the loader of the file, which takes the font as a finer finish of another (see `fonts` of the
/// pack's content).
core::result<content::font> read_font_atlas(const content::image& atlas, std::string_view measures);

} // namespace starspeed::games::pack
