#pragma once
// What the original games' side gives a campaign: the codec of the original's saved games, and
// (`campaign::load`, defined with it) a campaign loaded from the files of a release of an original.

#include "games/common/campaign/original_saves.h"

#include <memory>

namespace starspeed::games::common {

/// The codec of the original games' saved games (`*.SAV`).
std::unique_ptr<original_saves> make_original_saves();

} // namespace starspeed::games::common
