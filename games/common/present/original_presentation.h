#pragma once
/// The original games' presentation: 320x200 pictures of palette indices, and the original's
/// software renderer for their 3D models (or, in the optional mode, their models drawn by the GPU:
/// original_meshes.h).

#include "games/common/present/presentation.h"
#include "games/common/space3d/trig.h"

#include <memory>

namespace starspeed::games::present {

/// The original games' presentation.
std::unique_ptr<presentation> make_original_presentation();

/// The original's software renderer as a painter.
std::unique_ptr<model_painter> make_original_painter(const space3d::trig& trig);

/// A painter of `from`'s, or the original's where there is none.
std::unique_ptr<model_painter> make_painter_or_original(presentation* from,
                                                        const space3d::trig& trig);

} // namespace starspeed::games::present
