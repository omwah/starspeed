#pragma once

#include <vector>

#include "content/content.h"
#include "core/bytes.h"
#include "core/error.h"

namespace starspeed::formats {

/// Parses a `.FNT` file, which holds several fonts.
///
/// Layout (little-endian):
///   u16 count, then `count` u16 offsets (one per font, each pointing at that
///   font's glyph data). Directly before each font's glyph data is an 8-byte
///   header:
///       first_char, last_char, bytes_per_row, fixed_width (0 = proportional),
///       height, spacing, descender_rows, (unused)
///   and, for proportional fonts, directly before the header a table of
///   `last_char - first_char + 1` glyph widths.
///   Glyph data is stored scanline by scanline: for each of the
///   `height + descender_rows` rows, the `bytes_per_row` bytes of every glyph
///   in character order. Bits are most significant first.
///
/// A header of all zeros marks an empty slot (SPACE.FNT has one, which the game
/// fills with a font from ALIENS.FNT); it is returned as a font with no glyphs.
///
/// The returned fonts are in file order; the game numbers them from 1.
core::result<std::vector<content::font>> parse_fnt(core::byte_view file);

}  // namespace starspeed::formats
