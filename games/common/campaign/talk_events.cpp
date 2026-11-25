#include "games/common/campaign/talk_events.h"

namespace starspeed::games::lightspeed {

void found_system(star_system_info& first, const founded_system& what) {
    first.race = 0x11;
    first.name = what.name;
    first.header_fields[2] = what.header_byte;
    first.trailer[5] = 1; // a colony
    first.kind = 1;
    first.trailer[3] = 0;
}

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

void break_a_control(variables& vars, core::rng& rng) {
    for (int tries = 0; tries < 20; ++tries) {
        const int slot = rng.next15() % 8;
        auto& value = vars.values["balath.slot." + std::to_string(slot)];
        if (value == 0) {
            value = 1;
            auto& count = vars.values["panels_broken"];
            count = (count + 1) & 0xFF;
            return;
        }
    }
}

void mend_the_controls(variables& vars) {
    for (int slot = 0; slot < 8; ++slot)
        vars.values["balath.slot." + std::to_string(slot)] = 0;
    vars.values["panels_broken"] = 0;
    vars.values["panels_mended"] = 1;
}

void raise_the_counter(variables& vars) {
    auto& v = vars.values["event_counter"];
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

} // namespace starspeed::games::lightspeed
