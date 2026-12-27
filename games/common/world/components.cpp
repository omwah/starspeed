#include "games/common/world/components.h"

#include <algorithm>

namespace starspeed::games {

std::vector<entt::entity> spawn_cluster(entt::registry& registry, const content::cluster& cluster) {
    std::vector<entt::entity> out;
    std::uint16_t next = 0;
    for (const auto& s : cluster.systems) {
        const auto number = next++;
        if (s.retired)
            continue;
        const auto e = registry.create();
        star_system_info info;
        info.name = s.name;
        info.id = s.id;
        info.x = s.x, info.y = s.y, info.z = s.z;
        info.species = s.species;
        info.kind = s.kind();
        info.header_reserved = s.header_reserved;
        info.header_fields = s.header_fields;
        info.trailer = s.trailer;
        info.index = number;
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

int number_of_system(entt::registry& registry, entt::entity system) {
    if (system == entt::null || !registry.valid(system))
        return -1;
    const auto* const info = registry.try_get<star_system_info>(system);
    if (!info)
        return -1;
    if (info->index != 0xFFFF)
        return info->index;
    // (A game saved before the numbers were kept has them by the order alone.)
    const auto all = systems_in_file_order(registry);
    return static_cast<int>(std::ranges::find(all, system) - all.begin());
}

entt::entity system_numbered(entt::registry& registry, std::int64_t number) {
    if (number >= 0)
        for (const auto e : systems_in_file_order(registry))
            if (number_of_system(registry, e) == number)
                return e;
    return entt::null;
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
