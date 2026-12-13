#pragma once
/// A picture written into the window's texture, as the present does it.

#include "content/content.h"
#include "core/error.h"

struct SDL_Texture;

namespace starspeed::platform {

/// Writes `frame` (RGBA, or indexed with its palette) into `texture`, a streaming RGBA32 texture of
/// the frame's size: straight into the texture's own memory where it can be locked (the rows of
/// an RGBA frame copied, an indexed one's pixels looked up in a table of its palette), else
/// through an RGBA copy of the frame and SDL_UpdateTexture. The texture holds the same bytes either
/// way. Fails on a frame `content::to_rgba` refuses.
core::result<void> write_frame(SDL_Texture* texture, const content::image& frame);

} // namespace starspeed::platform
