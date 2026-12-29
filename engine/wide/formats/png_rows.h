#pragma once
// A PNG file's pixels a row at a time, so that a large picture is never held whole: a figure's
// sheet of 4000 by 4000 in full colour is 61 MB unpacked, and what is kept of it far less.

#include "content/content.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace starspeed::formats {

/// Unpacks a PNG file from its first row down. It reads the usual files alone (8 bits of palette,
/// or of red, green, blue and perhaps alpha, not interlaced), with some 200 KB of its own; the
/// others, and one that turns out bad, are for `decode_png`, which also says what is wrong.
class png_rows {
public:
    /// The rows of `file`, which is to stay where it is, or null where it is no such file.
    static std::unique_ptr<png_rows> open(std::span<const std::uint8_t> file);
    ~png_rows();
    png_rows(const png_rows&) = delete;
    png_rows& operator=(const png_rows&) = delete;

    int width() const { return width_; }
    int height() const { return height_; }
    /// rgba8, or indexed8 for a palette picture.
    content::pixel_format format() const { return format_; }
    /// The file's colours (a palette picture alone has them).
    const std::optional<content::palette>& palette() const { return palette_; }

    /// The next row's pixels, four bytes or one to each, good until the next call. Null after the
    /// last row, or where the file is bad (`bad`); the last row is given only once the file's own
    /// checksum of the pixels is found right.
    const std::uint8_t* next();
    bool bad() const { return bad_; }

private:
    class inflater;
    png_rows();
    int width_ = 0, height_ = 0, row_ = 0;
    std::size_t pixel_ = 0, line_ = 0; ///< bytes of a pixel and of a row, as the file has them
    content::pixel_format format_ = content::pixel_format::rgba8;
    std::optional<content::palette> palette_;
    std::unique_ptr<inflater> packed_;
    std::vector<std::uint8_t> above_, now_, wide_;
    bool bad_ = false;
};

} // namespace starspeed::formats
