#pragma once

#include "content/content.h"
#include "core/bytes.h"
#include "core/error.h"
#include "formats/original/pic.h"

#include <array>
#include <optional>
#include <vector>

namespace starspeed::formats {

/// A decoded `.PAN` animation file (magic "PANI").
///
/// Layout: magic and 4 version bytes; tagged blocks (palette `M0`, ...);
/// an 11-byte info block (min_x, min_y, max_x, max_y, one unknown word,
/// background type); an optional background (type 1: a PIC image; type 2: a
/// fill word); the 500-byte cel table (250 words); more tagged blocks (colour
/// remaps `E0` / `C0`, and the sprites `X0` / `X1`); and finally the control
/// data: a word count of 16-byte paragraphs and that many paragraphs of
/// animation bytecode. Sprites are 8-bit (`X0`) or 4-bit (`X1`) images.
///
/// This type only describes the container. Running the bytecode belongs to
/// the animation interpreter.
struct pan_file {
    std::array<std::uint8_t, 4> version{};
    std::optional<palette_range> palette;
    std::optional<std::array<std::uint8_t, 256>> remap_e0, remap_c0;
    int min_x = 0, min_y = 0, max_x = 0, max_y = 0;
    int background_type = 0; ///< 0 preserve screen, 1 image, 2 fill
    std::uint16_t background_fill = 0;
    std::optional<content::image> background;
    std::array<std::uint16_t, 250> cel_table{}; ///< non-zero entries are cel ids, in sprite order
    std::vector<content::image> sprites;        ///< in file order
    std::vector<bool> sprite_four_bit;          ///< parallel to `sprites`
    core::byte_vector control;                  ///< animation bytecode
    /// Whether it is known to go round and round, never ending by itself (a flip-book of a pack's;
    /// no original file says so).
    bool endless = false;

    int width() const { return max_x + 1; }
    int height() const { return max_y + 1; }
};

core::result<pan_file> parse_pan(core::byte_view file);

} // namespace starspeed::formats
