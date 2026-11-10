#pragma once

#include "content/content.h"
#include "core/bytes.h"
#include "core/error.h"

namespace starspeed::formats {

/// Encodes an image as a PNG file.
///
///  - rgba8 images become 8-bit RGBA;
///  - indexed8 images with a palette become 8-bit palette PNGs (index 0 stays
///    opaque), which keeps the original colour numbers editable;
///  - indexed8 images without a palette become 8-bit grayscale (value = index).
///
/// The pixel data is stored uncompressed (valid deflate "stored" blocks): the
/// files are larger than necessary but every PNG reader accepts them, and the
/// encoder needs no compression library.
core::result<core::byte_vector> encode_png(const content::image& image);

}  // namespace starspeed::formats
