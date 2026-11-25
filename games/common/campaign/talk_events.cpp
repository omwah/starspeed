#include "games/common/campaign/talk_events.h"

namespace starspeed::games::lightspeed {

void give_up_systems(entt::registry& world, int race, const emptied_system& left) {
    for (const auto e : world.view<star_system_info>()) {
        auto& info = world.get<star_system_info>(e);
        if (info.race != race)
            continue;
        info.race = 0;
        info.trailer[5] = 0xFF; // no longer a home or a colony
        info.kind = 0xFF;
        info.trailer[3] = 1;    // taken
        info.header_fields[2] = left.header_byte;
        info.name = left.name;
    }
}

} // namespace starspeed::games::lightspeed
