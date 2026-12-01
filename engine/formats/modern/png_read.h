#pragma once
// Reading a PNG file.

#include "content/content.h"
#include "core/bytes.h"
#include "core/error.h"

#include <span>

namespace starspeed::formats {

/// Decodes a PNG file.
///
///  - A picture with a palette and at most 8 bits to a pixel becomes an indexed8 image of its
///  indices, with its
///    palette (a colour the file gives twice stays two entries, so that a later change of one entry
///    changes only the pixels that name it); colours beyond the file's palette are black;
///  - a grey picture becomes an indexed8 image of its values, without a palette;
///  - anything else becomes an rgba8 image.
///
/// A file that is no PNG, or is cut short, or larger than 16384 pixels either way, is refused.
core::result<content::image> decode_png(std::span<const std::uint8_t> file);

} // namespace starspeed::formats
