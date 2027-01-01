#pragma once
// Reading the pictures a model is painted with: PNG and JPEG files.

#include "content/content.h"
#include "core/error.h"

#include <cstdint>
#include <span>

namespace starspeed::formats {

/// Decodes a PNG file as `decode_png` does, or a JPEG file into an rgba8 image. Anything else, a
/// file cut short, and a picture larger than `decode_png` takes are refused, with a sentence that
/// says what the file is and what is read.
core::result<content::image> decode_picture(std::span<const std::uint8_t> file);

/// The same, always into an rgba8 image with the picture's own alpha (`decode_png_rgba`).
core::result<content::image> decode_picture_rgba(std::span<const std::uint8_t> file);

} // namespace starspeed::formats
