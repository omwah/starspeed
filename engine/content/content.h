#pragma once

// The neutral content model: what the game logic and renderers see.
//
// Nothing here knows about original file formats. Decoders for the original
// formats (engine/formats/original) and modern ones (engine/formats/modern)
// both produce these types, which is what lets a mod replace an original
// asset with a PNG, or a hi-res image, without the game noticing.

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::content {

struct rgb {
    std::uint8_t r = 0, g = 0, b = 0;
    friend constexpr bool operator==(const rgb&, const rgb&) = default;
};

/// 256 colours, 8 bits per channel. (The original VGA DAC has 6 bits per
/// channel; decoders scale those up with `from_vga6`.)
struct palette {
    std::array<rgb, 256> colors{};

    /// Converts a VGA DAC triple (each 0..63) to 8 bits per channel.
    static constexpr rgb from_vga6(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        auto up = [](std::uint8_t v) { return static_cast<std::uint8_t>((v << 2) | (v >> 4)); };
        return {up(r), up(g), up(b)};
    }
};

enum class pixel_format {
    indexed8, ///< one byte per pixel, an index into a palette
    rgba8,    ///< four bytes per pixel: r, g, b, a
};

/// A rectangular picture. Not limited to the original 320x200 / 256 colours.
struct image {
    int width = 0;
    int height = 0;
    pixel_format format = pixel_format::indexed8;
    std::vector<std::uint8_t> pixels; ///< row-major, top row first
    std::optional<palette> pal;       ///< present for indexed8 images that carry one
    /// The colours of `pal` that the image actually defines (picture files carry half a palette).
    int pal_first = 0, pal_last = 255;

    int bytes_per_pixel() const { return format == pixel_format::rgba8 ? 4 : 1; }
    bool valid() const {
        return width >= 0 && height >= 0 &&
               pixels.size() == static_cast<std::size_t>(width) * height * bytes_per_pixel();
    }
};

/// A bitmap font. Glyph shapes are 1 bit per pixel, so a font can be drawn in
/// any colour and at any scale; a mod can supply one from a PNG strip.
struct font {
    int first_char = 0; ///< code of the first glyph
    int glyph_count = 0;
    int height = 0;                   ///< rows drawn, from the top of a glyph's cell
    int descender = 0;                ///< more rows after them: drawn only if a text style asks
    int spacing = 0;                  ///< blank columns the original adds after each glyph
    int fixed_width = 0;              ///< advance for every glyph, or 0 if proportional
    std::vector<std::uint8_t> widths; ///< per-glyph pixel width (proportional fonts)
    /// One bitmap per glyph: `rows()` rows of `row_bytes` bytes each, most
    /// significant bit leftmost.
    int row_bytes = 1;
    std::vector<std::vector<std::uint8_t>> glyphs;
    /// Pixels of the glyphs to a unit of the screen's space, each way. A font of 1 is drawn as the
    /// original's driver draws (a pixel to a unit); a finer one has its measures (heights, widths,
    /// spacing) in its own pixels, and is drawn that fine where the picture has as many pixels to
    /// a unit. Text is still measured and placed in units.
    int detail = 1;
    /// Shades of a soft font: for each glyph, `rows()` rows of `coverage_stride` bytes, each how
    /// much of the pixel is ink, 0 to `full_coverage` (the bits of `glyphs` are the pixels at
    /// least half ink). Empty for a font whose pixels are ink or clear; the routines that cannot
    /// blend (the original driver's, the indexed renderer's) draw the bits.
    static constexpr int full_coverage = 16;
    int coverage_stride = 0;
    std::vector<std::vector<std::uint8_t>> coverage;
    bool soft() const { return !coverage.empty(); }
    /// The same face finished finer (a pack's own, see `fine_of` in the fonts' measures): on a
    /// picture of `fine->detail` pixels to a unit the truecolour renderer draws it in place of this
    /// font, pixel for pixel, where this one's pixels would each be a block. It measures as this
    /// font does (its heights and widths are `fine->detail` times this font's, which the loader
    /// checks), so nothing is laid out differently. Null: none, and the font is drawn as it is.
    std::shared_ptr<const font> fine;

    /// Rows above the baseline and below it, in the font's own pixels.
    int rows() const { return height + descender; }
    /// Whether the original driver's text routine cannot draw this font: it reads two bytes of a
    /// glyph's row, so a glyph wider than 16 columns (a font of a game's own) is drawn by the finer
    /// routine, which reads the whole row.
    bool needs_fine_text() const { return detail > 1 || row_bytes > 2; }
    /// The units `pixels` of the font take up (all of the last unit touched counts).
    int units(int pixels) const { return detail <= 1 ? pixels : (pixels + detail - 1) / detail; }
    /// The rows in units of the screen's space: what a line of it takes.
    int rows_in_units() const { return units(rows()); }
    bool has(int ch) const { return ch >= first_char && ch < first_char + glyph_count; }
    /// Horizontal advance of `ch` including spacing; 0 for characters not in the font.
    int advance(int ch) const {
        if (!has(ch))
            return 0;
        const int w = fixed_width ? fixed_width : widths[static_cast<std::size_t>(ch - first_char)];
        return w + spacing;
    }
};

/// Text keyed by a stable identifier, so dialog graphs and UI can refer to
/// strings without caring where they came from (the original EXE, a mod).
class string_table {
public:
    void set(std::string id, std::string text) { strings_[std::move(id)] = std::move(text); }
    const std::string* find(const std::string& id) const {
        auto it = strings_.find(id);
        return it == strings_.end() ? nullptr : &it->second;
    }
    /// The text for `id`, or `id` itself so a missing string is visible on screen.
    const std::string& get(const std::string& id) const {
        const auto* s = find(id);
        return s ? *s : id;
    }
    std::size_t size() const { return strings_.size(); }

    /// Entries of `other` replace entries here with the same id.
    void merge(const string_table& other) {
        for (const auto& [id, text] : other.strings_)
            strings_[id] = text;
    }

private:
    std::map<std::string, std::string> strings_;
};

} // namespace starspeed::content
