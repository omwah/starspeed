#pragma once

#include <array>
#include <optional>

#include "content/content.h"
#include "core/bytes.h"
#include "core/error.h"

namespace starspeed::formats {

/// A partial palette from an `M0` block: colours `first..last` only.
/// (Scene pictures carry the upper half of the palette and animation files
/// the lower half; the game combines them at run time.)
struct palette_range {
    int first = 0;
    int last = -1;
    content::palette colors;  ///< only entries first..last are meaningful
};

/// A decoded `.PIC` file. Everything is optional because files differ:
/// backgrounds have a palette and an image, sprite sheets may have only an image.
struct pic_file {
    std::optional<palette_range> palette;
    /// Colour-remap tables from `E0` / `C0` blocks (index -> index).
    std::optional<std::array<std::uint8_t, 256>> remap_e0, remap_c0;
    std::optional<content::image> image;
};

/// Decodes one `X0` / `X1` image-block body: `width:u16 height:u16 max_bits:u8`
/// followed by the LZW+RLE stream. `X1` blocks hold 4-bit pixels, two per
/// byte, low nibble first. The result is an 8-bit indexed image without palette.
core::result<content::image> decode_image_block(core::byte_view body, bool four_bit);

/// Parses a `.PIC` file: a run of tagged blocks (`tag:2 chars, length:u16,
/// body`), each padded to an even size. Recognised tags: `M0` palette
/// (6-bit VGA values), `E0` and `C0` remap tables, `X0` / `X1` image.
/// Unknown tags end the walk. Pixel index 0 is transparent in sprites.
core::result<pic_file> parse_pic(core::byte_view file);

/// Convenience: the image of a `.PIC` file with its own palette (VGA 6-bit
/// scaled to 8-bit) attached. Fails if the file has no image.
core::result<content::image> load_pic_image(core::byte_view file);

}  // namespace starspeed::formats
