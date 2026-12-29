#pragma once
// The words a message uses of a picture that is not a palette picture, where a screen needs one.

#include "content/content.h"
#include "core/words.h"

#include <string>

namespace starspeed::games::supply {

/// What `image` is, in words, when it is not a palette picture with colours of its own: "a
/// full-colour picture" (red, green and blue, which the game reads as RGBA) or "a grey picture
/// with no palette" (8 bits to a pixel, but no colours).
inline std::string not_palette_words(const content::image& image) {
    return image.format == content::pixel_format::rgba8
               ? core::tr("picture_words.full_colour_picture")
               : core::tr("picture_words.grey_picture_no_palette");
}

/// What to do about it, as the end of a message.
inline constexpr const char* make_palette_words = "picture_words.make_palette";

} // namespace starspeed::games::supply
