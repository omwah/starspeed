#pragma once
// Pictures the pack-tool tests write: a palette picture, a full-colour one, one with alpha.

#include "content/content.h"
#include "formats/modern/png.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>

namespace starspeed::test_files {

/// A palette whose entry `i` is (i, 255 - i, (i * 7) % 256), so every entry is its own colour.
inline content::palette spread_palette() {
    content::palette pal{};
    for (int i = 0; i < 256; ++i)
        pal.colors[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i),
                                                   static_cast<std::uint8_t>(255 - i),
                                                   static_cast<std::uint8_t>((i * 7) % 256)};
    return pal;
}

inline void write_png(const std::filesystem::path& path, const content::image& image) {
    const auto bytes = formats::encode_png(image);
    ASSERT_TRUE(bytes);
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes->data()),
              static_cast<std::streamsize>(bytes->size()));
}

/// Writes a palette picture of `width` by `height` on `pal`, with entry `index(x, y)` at each
/// place.
inline void write_palette_picture(const std::filesystem::path& path, int width, int height,
                                  const content::palette& pal,
                                  const std::function<int(int, int)>& index) {
    content::image image;
    image.width = width;
    image.height = height;
    image.format = content::pixel_format::indexed8;
    image.pal = pal;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            image.pixels.push_back(static_cast<std::uint8_t>(index(x, y)));
    write_png(path, image);
}

/// Writes a full-colour picture (RGBA; with alpha 255 everywhere it has no transparency) of
/// `width` by `height`, with the colour `colour(x, y)` as red, green, blue, alpha.
inline void write_rgba_picture(const std::filesystem::path& path, int width, int height,
                               const std::function<std::array<int, 4>(int, int)>& colour) {
    content::image image;
    image.width = width;
    image.height = height;
    image.format = content::pixel_format::rgba8;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            for (const int c : colour(x, y))
                image.pixels.push_back(static_cast<std::uint8_t>(c));
    write_png(path, image);
}

} // namespace starspeed::test_files
