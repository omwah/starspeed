#pragma once
/// A picture written into the window's texture, as the present does it.

#include "content/content.h"
#include "core/error.h"

struct SDL_Texture;

namespace starspeed::platform {

/// Writes `frame` (RGBA, or indexed with its palette) into `texture`, a streaming RGBA32 texture of
/// the frame's size, with no RGBA copy of it made first: an RGBA frame's own pixels are handed to
/// SDL_UpdateTexture; an indexed one is written into the texture's memory, locked, through a table
/// of its palette (through an RGBA copy where the texture cannot be locked). The texture holds the
/// bytes `content::to_rgba` gives either way. Fails on a frame `to_rgba` refuses.
core::result<void> write_frame(SDL_Texture* texture, const content::image& frame);

} // namespace starspeed::platform
