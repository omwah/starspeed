#pragma once
// The wide side's maker of what the wide world's fights are dressed with (see wide_fight_parts.h).

#include "games/common/screens/wide_fight_parts.h"

#include <memory>

namespace starspeed::games::screens {

std::unique_ptr<wide_fight_parts> make_wide_fight_parts();

} // namespace starspeed::games::screens
