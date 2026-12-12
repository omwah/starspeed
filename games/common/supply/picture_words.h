#pragma once
// The words a message uses of a picture that is not a palette picture, where a screen needs one.

#include "content/content.h"

#include <string>

namespace starspeed::games::supply {

/// What `image` is, in words, when it is not a palette picture with colours of its own: "a
/// full-colour picture" (red, green and blue, which the game reads as RGBA) or "a grey picture
/// with no palette" (8 bits to a pixel, but no colours).
inline std::string not_palette_words(const content::image& image) {
    return image.format == content::pixel_format::rgba8 ? "a full-colour picture"
                                                        : "a grey picture with no palette";
}

/// What to do about it, as the end of a message.
inline constexpr const char* make_palette_words =
    "an 8-bit palette PNG on the pack's palette, which starspeed-pack picture makes";

} // namespace starspeed::games::supply
