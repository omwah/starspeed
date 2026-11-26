#include "games/common/campaign/ship_mirror.h"

#include <algorithm>
#include <optional>

namespace starspeed::games::common {
namespace {

// The resources in the order the hold counts them.
constexpr const char* resource_names[trade::resource_count] = {"hs_radioactives", "hs_water", "hs_organics", "hs_metal"};

// The spare parts the talks name, by their row and place in the engine room's three rows of eleven.
struct spare_name {
    const char* name;
    std::size_t cell;
};
constexpr spare_name spare_names[] = {
    {"hs_spare.0.6", 3},  {"hs_spare.1.5", 8},  {"hs_spare.1.9", 10}, {"hs_spare.2.6", 14},
    {"hs_spare.2.8", 15}, {"hs_spare.3.5", 19}, {"hs_spare.3.7", 20}, {"hs_spare.4.2", 23},
    {"hs_spare.4.6", 25}, {"hs_spare.5.5", 30},
};

std::optional<std::size_t> component_at(const ship_stores& ship, std::size_t cell) {
    for (std::size_t item = 0; item < ship.spare_cells.size(); ++item)
        if (ship.spare_cells[item] == cell)
            return item;
    return std::nullopt;
}

std::int64_t spare(const ship_stores& ship, std::size_t cell) {
    const auto item = component_at(ship, cell);
    return item ? ship.cargo.goods.components[*item] : ship.spares[cell];
}

void set_spare(const ship_stores& ship, std::size_t cell, std::int64_t count) {
    if (const auto item = component_at(ship, cell))
        ship.cargo.goods.components[*item] = static_cast<std::int32_t>(count);
    ship.spares[cell] = static_cast<std::int16_t>(count);
}

} // namespace

void ship_mirror::load(variables& v, const ship_stores& ship) {
    seen_.clear();
    for (int r = 0; r < trade::resource_count; ++r)
        seen_[resource_names[r]] = ship.cargo.goods.resources[static_cast<std::size_t>(r)];
    for (const auto& s : spare_names)
        seen_[s.name] = spare(ship, s.cell);
    seen_["hs_fuel"] = ship.cargo.fuel & 0xff; // (the tank is kept as two bytes)
    seen_["hs_fuel_high"] = (ship.cargo.fuel >> 8) & 0xff;
    seen_["hs_missile_chassis"] = ship.cargo.missiles;
    seen_["hs_mining_colonies"] = ship.hold.pods;
    for (const auto& [name, value] : seen_)
        v[name] = value;
}

void ship_mirror::store(const variables& v, const ship_stores& ship) {
    const auto change = [&](const std::string& name) -> std::int64_t {
        const auto now = v.find(name);
        const auto was = seen_.find(name);
        if (now == v.end() || was == seen_.end())
            return 0;
        return now->second - was->second;
    };
    for (int r = 0; r < trade::resource_count; ++r)
        ship.cargo.goods.resources[static_cast<std::size_t>(r)] += static_cast<std::int32_t>(change(resource_names[r]));
    for (const auto& s : spare_names)
        if (const auto d = change(s.name); d != 0)
            set_spare(ship, s.cell, spare(ship, s.cell) + d);
    // A talk writes either both bytes of the tank or the whole figure into the low one.
    if (change("hs_fuel") != 0 || change("hs_fuel_high") != 0) {
        const auto low = v.at("hs_fuel");
        ship.cargo.fuel = static_cast<std::int32_t>(low > 0xff ? low : (v.at("hs_fuel_high") << 8) | (low & 0xff));
    }
    ship.cargo.missiles += static_cast<std::int32_t>(change("hs_missile_chassis"));
    ship.hold.pods += static_cast<decltype(ship.hold.pods)>(change("hs_mining_colonies"));
    // What the ship now holds is what the variables are compared with next.
    variables now = v;
    load(now, ship);
}

} // namespace starspeed::games::common
