#include "games/common/campaign/ship_mirror.h"

#include <algorithm>
#include <optional>
#include <string>

namespace starspeed::games::common {
namespace {

// The resources in the order the hold counts them.
constexpr const char* resource_names[trade::resource_count] = {"hs_radioactives", "hs_water", "hs_organics", "hs_metal"};

// A game with its own list of items may hold fewer components or resources than the originals'
// eighteen and four: what the hold lacks is not counted.
std::size_t resources_held(const ship_stores& ship) {
    return std::min<std::size_t>(trade::resource_count, ship.cargo.goods.resources.size());
}

// A talk names a spare part by its place in the engine room's three rows of eleven: two bytes each,
// so the name's two numbers are the part's offset over eleven and the remainder.
std::string spare_name(std::size_t cell) {
    return "hs_spare." + std::to_string(2 * cell / 11) + "." + std::to_string(2 * cell % 11);
}

std::optional<std::size_t> component_at(const ship_stores& ship, std::size_t cell) {
    const auto held = std::min(ship.spare_cells.size(), ship.cargo.goods.components.size());
    for (std::size_t item = 0; item < held; ++item)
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
    for (std::size_t r = 0; r < resources_held(ship); ++r)
        seen_[resource_names[r]] = ship.cargo.goods.resources[r];
    for (std::size_t cell = 0; cell < ship.spares.size(); ++cell)
        seen_[spare_name(cell)] = spare(ship, cell);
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
    for (std::size_t r = 0; r < resources_held(ship); ++r)
        ship.cargo.goods.resources[r] += static_cast<std::int32_t>(change(resource_names[r]));
    for (std::size_t cell = 0; cell < ship.spares.size(); ++cell)
        if (const auto d = change(spare_name(cell)); d != 0)
            set_spare(ship, cell, spare(ship, cell) + d);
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
