#include "games/common/campaign/talk_events.h"
#include "games/common/campaign/world_vars.h"

namespace starspeed::games::common {

void found_system(star_system_info& first, const founded_system& what) {
    first.species = 0x11;
    first.name = what.name;
    first.header_fields[2] = what.header_byte;
    first.trailer[5] = 1; // a colony
    first.kind = 1;
    first.trailer[3] = 0;
}

void found_base(star_system_info& first, const founded_system& what) {
    first.species = 7;
    first.name = what.name;
    first.header_fields[2] = what.header_byte;
    first.trailer[5] = 2; // a base
    first.kind = 2;
    first.trailer[3] = 0;
}

void settle_colony(star_system_info& system, int species, const founded_system& what) {
    system.species = static_cast<std::uint8_t>(species);
    system.name = what.name;
    system.header_fields[2] = what.header_byte;
    system.trailer[5] = 1; // a colony
    system.kind = 1;
    system.trailer[3] = 0;
}

void give_up_systems(entt::registry& world, int species, const emptied_system& left) {
    for (const auto e : world.view<star_system_info>()) {
        auto& info = world.get<star_system_info>(e);
        if (info.species != species)
            continue;
        abandon_system(info, left);
    }
}

void abandon_system(star_system_info& system, const emptied_system& left) {
    system.species = 0;
    system.trailer[5] = 0xFF; // no longer a home or a colony
    system.kind = 0xFF;
    system.trailer[3] = 1;    // taken
    system.header_fields[2] = left.header_byte;
    system.name = left.name;
}

void raise_the_counter(variables& vars) {
    auto& v = vars.values[world_var::event_counter];
    v = static_cast<std::int16_t>(v + 1);
}

ship_place random_ship_place(const std::vector<std::array<std::int16_t, 3>>& places, core::rng& rng) {
    ship_place out;
    if (places.empty())
        return out;
    out.system = rng.next15() % static_cast<int>(places.size());
    for (int axis = 0; axis < 3; ++axis)
        out.at[axis] = static_cast<std::int16_t>(rng.next15() % 100 + places[out.system][axis] - 50);
    return out;
}

} // namespace starspeed::games::common
