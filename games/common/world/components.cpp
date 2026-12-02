#include "games/common/world/components.h"

#include <algorithm>

namespace starspeed::games {

std::vector<entt::entity> spawn_cluster(entt::registry& registry, const content::cluster& cluster) {
    std::vector<entt::entity> out;
    std::uint16_t next = 0;
    for (const auto& s : cluster.systems) {
        const auto e = registry.create();
        star_system_info info;
        info.name = s.name;
        info.x = s.x, info.y = s.y, info.z = s.z;
        info.species = s.species;
        info.kind = s.kind();
        info.header_reserved = s.header_reserved;
        info.header_fields = s.header_fields;
        info.trailer = s.trailer;
        info.index = next++;
        registry.emplace<star_system_info>(e, std::move(info));
        registry.emplace<system_deposits>(e, system_deposits{s.deposits});
        registry.emplace<system_state>(e, system_state{s.state});
        if (!s.fields.empty())
            registry.emplace<system_fields>(e, system_fields{s.fields});
        out.push_back(e);
    }
    return out;
}

std::vector<entt::entity> systems_in_file_order(entt::registry& registry) {
    std::vector<entt::entity> out;
    for (const auto e : registry.view<star_system_info>())
        out.push_back(e);
    std::sort(out.begin(), out.end(), [&](entt::entity a, entt::entity b) {
        const auto ia = registry.get<star_system_info>(a).index, ib = registry.get<star_system_info>(b).index;
        return ia != ib ? ia < ib : entt::to_integral(a) < entt::to_integral(b);
    });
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
