#include "games/common/campaign/talk_events.h"

#include "games/common/campaign/world_vars.h"

#include <charconv>
#include <optional>
#include <string_view>

namespace starspeed::games::common {

void found_system(star_system_info& first, int species, const founded_system& what) {
    first.species = static_cast<std::uint8_t>(species);
    first.name = what.name;
    first.header_fields[2] = what.header_byte;
    first.trailer[5] = 1; // a colony
    first.kind = 1;
    first.trailer[3] = 0;
}

void found_base(star_system_info& first, int species, const founded_system& what) {
    first.species = static_cast<std::uint8_t>(species);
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

namespace {

struct system_variable {
    std::size_t index = 0; ///< the system's place in the cluster file
    std::string_view field;
};

std::optional<system_variable> as_system_variable(std::string_view name) {
    if (name.starts_with("hs_"))
        name.remove_prefix(3);
    if (!name.starts_with("system."))
        return std::nullopt;
    name.remove_prefix(7);
    system_variable v;
    const char* end = name.data() + name.size();
    const auto number = std::from_chars(name.data(), end, v.index);
    if (number.ec != std::errc{})
        return std::nullopt;
    v.field = std::string_view(number.ptr, static_cast<std::size_t>(end - number.ptr));
    for (const std::string_view field :
         {".species", ".color", ".visited", ".surveyed", ".taken", ".kind"})
        if (v.field == field)
            return v;
    return std::nullopt;
}

} // namespace

void apply_system_changes(entt::registry& world, std::map<std::string, std::int64_t>& vars) {
    std::vector<entt::entity> systems; // (found only when there is something to change)
    for (auto it = vars.begin(); it != vars.end();) {
        const auto change = as_system_variable(it->first);
        if (!change) {
            ++it;
            continue;
        }
        if (systems.empty())
            systems = systems_in_file_order(world);
        if (change->index < systems.size()) {
            auto& system = world.get<star_system_info>(systems[change->index]);
            const auto value = static_cast<std::uint8_t>(it->second);
            if (change->field == ".species")
                system.species = value;
            else if (change->field == ".color")
                system.header_fields[2] = value;
            else if (change->field == ".visited")
                system.trailer[1] = value;
            else if (change->field == ".surveyed")
                system.trailer[2] = value;
            else if (change->field == ".taken")
                system.trailer[3] = value;
            else
                system.trailer[5] = system.kind = value;
        }
        it = vars.erase(it);
    }
}

void drop_system_changes(std::map<std::string, std::int64_t>& vars) {
    std::erase_if(vars, [](const auto& v) { return as_system_variable(v.first).has_value(); });
}

bool rename_system(entt::registry& world, std::string_view action,
                   const std::map<std::string, std::string>& names) {
    constexpr std::string_view prefix = "rename_system:";
    if (!action.starts_with(prefix))
        return false;
    action.remove_prefix(prefix.size());
    std::size_t index = 0;
    const char* end = action.data() + action.size();
    const auto number = std::from_chars(action.data(), end, index);
    if (number.ec != std::errc{} || number.ptr == end || *number.ptr != ':')
        return true;
    const auto name = names.find(std::string(number.ptr + 1, end));
    const auto systems = systems_in_file_order(world);
    if (name != names.end() && index < systems.size())
        world.get<star_system_info>(systems[index]).name = name->second;
    return true;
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
