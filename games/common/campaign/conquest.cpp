#include "games/common/campaign/conquest.h"

#include <string>

namespace starspeed::games::lightspeed {

void mark_taken(star_system_info& info, system_state* state, std::string_view former,
                std::string_view neu) {
    info.trailer[3] = 1;    // taken
    info.trailer[5] = 0xFF; // no longer a home or a colony
    info.kind = 0xFF;
    if (state)
        state->bytes[0x22] = 0xFF;
    std::string old = info.name;
    if (!neu.empty() && old.starts_with(neu))
        old.erase(0, neu.size());
    info.name = (std::string(former) + old).substr(0, 29);
}

} // namespace starspeed::games::lightspeed
