#pragma once

#include "games/common/world/components.h"

#include <string_view>

namespace starspeed::games::common {

/// Whether winning a fight of this kind (0 and 1 are the fights against a base, the others a
/// fleet in space) with this species takes the system: a species that takes no system has no base.
constexpr bool fight_takes_system(int level, bool takes_no_system) {
    return level < 2 && !takes_no_system;
}

/// What it does to the system record: the flag set, no longer a home or colony, the state byte
/// cleared, and the name becomes `former` and the old name (without a leading `neu`).
void mark_taken(star_system_info& info, system_state* state, std::string_view former,
                std::string_view neu);

} // namespace starspeed::games::common
