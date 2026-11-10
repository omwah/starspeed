#include "games/common/world/components.h"

namespace starspeed::games {

std::vector<entt::entity> spawn_cluster(entt::registry& registry, const content::cluster& cluster) {
    std::vector<entt::entity> out;
    for (const auto& s : cluster.systems) {
        const auto e = registry.create();
        star_system_info info;
        info.name = s.name;
        info.x = s.x, info.y = s.y, info.z = s.z;
        info.race = s.race;
        info.kind = s.kind();
        info.header_reserved = s.header_reserved;
        info.header_fields = s.header_fields;
        info.trailer = s.trailer;
        registry.emplace<star_system_info>(e, std::move(info));
        registry.emplace<system_deposits>(e, system_deposits{s.deposits});
        registry.emplace<system_state>(e, system_state{s.state});
        out.push_back(e);
    }
    return out;
}

entt::entity ensure_player(entt::registry& registry, entt::entity start) {
    auto view = registry.view<player_tag>();
    if (!view.empty())
        return *view.begin();
    const auto e = registry.create();
    registry.emplace<player_tag>(e);
    registry.emplace<location>(e, location{start});
    registry.emplace<variables>(e);
    return e;
}

} // namespace starspeed::games
