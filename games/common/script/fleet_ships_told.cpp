#include "games/common/script/fleet_ships_told.h"

#include <utility>
#include <variant>

namespace starspeed::games::script {

nlohmann::json fleet_ships_told(const combat::fleet_people& people) {
    auto ships = nlohmann::json::object();
    for (const auto& [kind, ship] : people.ships) {
        auto weapons = nlohmann::json::object();
        for (const auto& [called, w] : ship.weapons)
            weapons[called] = {{"damage", w.damage}, {"reach", w.reach}, {"cooldown", w.cooldown},
                               {"speed", w.speed},   {"life", w.life},   {"model", w.model}};
        ships[kind] = {
            {"hull", ship.hull},   {"radius", ship.radius},       {"top_speed", ship.top_speed},
            {"accel", ship.accel}, {"turn_rate", ship.turn_rate}, {"model", ship.model},
            {"mass", ship.mass},   {"hold_mass", ship.hold_mass}, {"weapons", std::move(weapons)}};
        if (!ship.behaviour)
            continue;
        auto values = nlohmann::json::object();
        for (const auto& [called, value] : ship.behaviour->values)
            std::visit([&](const auto& v) { values[called] = v; }, value);
        ships[kind]["behaviour"] = {{"name", ship.behaviour->name},
                                    {"version", ship.behaviour->version},
                                    {"values", std::move(values)}};
    }
    return ships;
}

} // namespace starspeed::games::script
