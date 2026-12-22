#pragma once
// The original games' ending, laid out as they lay it out.

#include "games/common/campaign/ending_layout.h"

#include <vector>

namespace starspeed::games::supply {

/// The layout record of the originals' ending, with the colour fades their program holds.
common::ending_layout original_ending_layout(std::vector<common::ending_fade> fades);

} // namespace starspeed::games::supply
