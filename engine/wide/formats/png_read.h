#pragma once
// Reading a PNG file.

#include "content/content.h"
#include "core/bytes.h"
#include "core/error.h"

#include <cstdint>
#include <span>

namespace starspeed::formats {

/// The most pixels (width times height) of a PNG file the game reads: a picture of 8192 by 8192.
inline constexpr std::uint64_t most_png_pixels = 64ull * 1024 * 1024;

/// Decodes a PNG file.
///
///  - A picture with a palette and at most 8 bits to a pixel becomes an indexed8 image of its
///    indices, with its palette (a colour the file gives twice stays two entries, so that a later
///    change of one entry changes only the pixels that name it); colours beyond the file's palette
///    are black;
///  - a grey picture becomes an indexed8 image of its values, without a palette;
///  - anything else becomes an rgba8 image.
///
/// A file that is no PNG, or is cut short, or larger than 16384 pixels either way or than
/// `most_png_pixels` in all, is refused.
core::result<content::image> decode_png(std::span<const std::uint8_t> file);

/// Decodes a PNG file as `decode_png` does, but always into an rgba8 image with the file's own
/// alpha, which an indexed8 one has no place for.
core::result<content::image> decode_png_rgba(std::span<const std::uint8_t> file);

/// The first `rows` rows of a PNG file, as `decode_png` gives them, for one who needs only the top
/// of a large picture: the rest is not unpacked where the file holds a palette of 8 bits or 8 bits
/// of red, green, blue (and alpha), its rows in order. What is wrong further down such a file is
/// not found.
core::result<content::image> decode_png_top(std::span<const std::uint8_t> file, int rows);

/// What `decode_png` would make of a PNG file, without its pixels (`pixels` is empty): its size,
/// its format and its palette, told in no time however large the picture is. A file that is no PNG,
/// is cut short or is too large is refused as there; what is wrong with the pixels is not found.
core::result<content::image> describe_png(std::span<const std::uint8_t> file);

} // namespace starspeed::formats
