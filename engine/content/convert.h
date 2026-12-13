#pragma once

#include "content/content.h"
#include "core/error.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace starspeed::content {

/// Expands an image to rgba8. Indexed images use their own palette, or
/// `fallback` if they carry none; index 0 is opaque (the original has no
/// transparency in its palettes).
inline core::result<image> to_rgba(const image& src, const palette* fallback = nullptr) {
    if (!src.valid())
        return core::fail(core::errc::invalid, "image: pixel data does not match size");
    if (src.format == pixel_format::rgba8)
        return src;
    const palette* pal = src.pal ? &*src.pal : fallback;
    if (!pal)
        return core::fail(core::errc::invalid, "image: indexed image has no palette");
    image out;
    out.width = src.width;
    out.height = src.height;
    out.format = pixel_format::rgba8;
    out.pixels.reserve(src.pixels.size() * 4);
    for (const std::uint8_t index : src.pixels) {
        const rgb c = pal->colors[index];
        out.pixels.insert(out.pixels.end(), {c.r, c.g, c.b, std::uint8_t{255}});
    }
    return out;
}

/// Writes the pixels `to_rgba` gives for `src` straight into `dst`, rows `pitch` bytes apart (at
/// least the width times 4; what lies past a row's pixels is left as it was), with no picture in
/// between: an RGBA image a row at a time, an indexed one through a table of its palette's 256
/// colours, a 4-byte store to a pixel. Fails as `to_rgba` does, and on a pitch too small, before
/// anything is written.
inline core::result<void> write_rgba(const image& src, std::uint8_t* dst, std::size_t pitch,
                                     const palette* fallback = nullptr) {
    if (!src.valid())
        return core::fail(core::errc::invalid, "image: pixel data does not match size");
    const auto width = static_cast<std::size_t>(std::max(0, src.width));
    const auto height = static_cast<std::size_t>(std::max(0, src.height));
    if (pitch < width * 4)
        return core::fail(core::errc::invalid, "image: rows closer than a row of pixels");
    if (src.format == pixel_format::rgba8) {
        for (std::size_t y = 0; y < height; ++y)
            std::memcpy(dst + y * pitch, src.pixels.data() + y * width * 4, width * 4);
        return {};
    }
    const palette* pal = src.pal ? &*src.pal : fallback;
    if (!pal)
        return core::fail(core::errc::invalid, "image: indexed image has no palette");
    std::array<std::uint32_t, 256> table;
    for (std::size_t c = 0; c < table.size(); ++c) {
        const rgb colour = pal->colors[c];
        const std::uint8_t bytes[4] = {colour.r, colour.g, colour.b, std::uint8_t{255}};
        std::memcpy(&table[c], bytes, sizeof bytes);
    }
    for (std::size_t y = 0; y < height; ++y) {
        const std::uint8_t* from = src.pixels.data() + y * width;
        std::uint8_t* to = dst + y * pitch;
        for (std::size_t x = 0; x < width; ++x)
            std::memcpy(to + x * 4, &table[from[x]], 4);
    }
    return {};
}

} // namespace starspeed::content
