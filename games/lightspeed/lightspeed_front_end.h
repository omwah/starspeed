#pragma once
#include "games/common/hooks/front_end.h"

#include <memory>

namespace starspeed::games::lightspeed {

/// Lightspeed's start: the logos and the movie, then the title.
std::unique_ptr<hooks::front_end> make_front_end();

} // namespace starspeed::games::lightspeed
