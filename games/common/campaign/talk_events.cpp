#include "games/common/campaign/talk_events.h"

#include "games/common/campaign/world_vars.h"

#include <charconv>
#include <string_view>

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

void apply_system_changes(entt::registry& world, std::map<std::string, std::int64_t>& vars) {
    std::vector<entt::entity> systems; // (found only when there is something to change)
    for (auto it = vars.begin(); it != vars.end();) {
        std::string_view name = it->first;
        if (name.starts_with("hs_"))
            name.remove_prefix(3);
        std::size_t index = 0;
        const char* end = name.data() + name.size();
        const auto number = name.starts_with("system.")
                                ? std::from_chars(name.data() + 7, end, index)
                                : std::from_chars_result{end, std::errc::invalid_argument};
        const std::string_view field(number.ptr, static_cast<std::size_t>(end - number.ptr));
        const bool known = field == ".species" || field == ".color" || field == ".visited" ||
                           field == ".surveyed" || field == ".taken" || field == ".kind";
        if (number.ec != std::errc{} || !known) {
            ++it;
            continue;
        }
        if (systems.empty())
            systems = systems_in_file_order(world);
        if (index >= systems.size()) {
            ++it;
            continue;
        }
        auto& system = world.get<star_system_info>(systems[index]);
        const auto value = static_cast<std::uint8_t>(it->second);
        if (field == ".species")
            system.species = value;
        else if (field == ".color")
            system.header_fields[2] = value;
        else if (field == ".visited")
            system.trailer[1] = value;
        else if (field == ".surveyed")
            system.trailer[2] = value;
        else if (field == ".taken")
            system.trailer[3] = value;
        else
            system.trailer[5] = system.kind = value;
        it = vars.erase(it);
    }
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
