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

nlohmann::json built_behaviours_told(const combat::built_behaviours& all, int damage_per_hull) {
    if (all.empty())
        return nullptr;
    const auto ends_told = [](const std::vector<combat::built_end>& ends) {
        auto out = nlohmann::json::array();
        for (const auto& end : ends) {
            out.push_back({{"when", end.when}, {"value", end.value}});
            if (!end.go.empty())
                out.back()["go"] = end.go;
        }
        return out;
    };
    auto behaviours = nlohmann::json::object();
    for (const auto& [name, one] : all) {
        auto phases = nlohmann::json::array();
        for (const auto& phase : one.phases) {
            auto values = nlohmann::json::object();
            for (const auto& [called, value] : phase.values)
                std::visit([&, &at = called](const auto& v) { values[at] = v; }, value);
            phases.push_back({{"name", phase.name},
                              {"does", phase.does},
                              {"values", std::move(values)},
                              {"ends", ends_told(phase.ends)}});
        }
        behaviours[name] = {
            {"title", one.title}, {"phases", std::move(phases)}, {"always", ends_told(one.always)}};
        if (!one.about.empty())
            behaviours[name]["about"] = one.about;
    }
    return {{"behaviours", std::move(behaviours)}, {"damage_per_hull", damage_per_hull}};
}

} // namespace starspeed::games::script
