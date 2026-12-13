#pragma once
// The readout's lines (the F3 overlay) as a picture, for a window presented without SDL's renderer
// (the GPU executor): what the renderer draws with its debug text, a box and the letters, made on
// the processor. It is drawn over the window, never into the game's picture. (Without SDL, so that
// it is testable everywhere.)

#include "content/content.h"

#include <cstdint>
#include <string>
#include <vector>

namespace starspeed::platform {

/// The box's coverage: black at this alpha, laid over the picture.
inline constexpr std::uint8_t box_alpha = 190;

/// `lines` as an RGBA picture: a box 8 pixels a character of the longest line and 10 a line wide
/// and high, and 2 more each side, black at `box_alpha`; the letters 8x8, white and opaque, 2
/// pixels in from its left and top, a line every 10 pixels. Characters other than '!' to '~' are
/// left blank. No lines: an empty picture.
content::image overlay_picture(const std::vector<std::string>& lines);

/// Where the box's top goes on a picture `picture_height` pixels high, its left being at 2: at 2,
/// or on a small picture (under 300 high, whose top rows are the game's own readouts) 2 above the
/// bottom.
int overlay_top(int picture_height, int overlay_height);

} // namespace starspeed::platform
