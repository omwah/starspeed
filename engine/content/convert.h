#pragma once

#include "content/content.h"
#include "core/error.h"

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

} // namespace starspeed::content
