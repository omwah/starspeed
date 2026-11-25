#include "games/common/world/world_save.h"

#include "games/common/world/world_fields.h"

namespace starspeed::games {

using save::entity_index;
using save::json;

namespace {

template <std::size_t N> json bytes_to_json(const std::array<std::uint8_t, N>& a) {
    json arr = json::array();
    for (auto b : a)
        arr.push_back(b);
    return arr;
}

template <std::size_t N> std::array<std::uint8_t, N> bytes_from_json(const json& j) {
    if (!j.is_array() || j.size() != N)
        throw std::runtime_error("expected an array of " + std::to_string(N) + " bytes");
    std::array<std::uint8_t, N> a{};
    for (std::size_t i = 0; i < N; ++i)
        a[i] = j[i].get<std::uint8_t>();
    return a;
}

} // namespace

save::component_serializers world_serializers() {
    save::component_serializers s;
    s.add<star_system_info>(
        "star_system_info",
        [](const star_system_info& v, const entity_index&) {
            return json{{"name", v.name},
                        {"x", v.x},
                        {"y", v.y},
                        {"z", v.z},
                        {"race", v.race},
                        {"kind", v.kind},
                        {"header_reserved", bytes_to_json(v.header_reserved)},
                        {"header_fields", bytes_to_json(v.header_fields)},
                        {"trailer", bytes_to_json(v.trailer)},
                        {"index", v.index}};
        },
        [](const json& j, const entity_index&) {
            star_system_info v;
            v.name = j.at("name").get<std::string>();
            v.x = j.at("x").get<std::int16_t>(), v.y = j.at("y").get<std::int16_t>(),
            v.z = j.at("z").get<std::int16_t>();
            v.race = j.at("race").get<std::uint8_t>(), v.kind = j.at("kind").get<std::uint8_t>();
            v.header_reserved = bytes_from_json<4>(j.at("header_reserved"));
            v.header_fields = bytes_from_json<3>(j.at("header_fields"));
            v.trailer = bytes_from_json<6>(j.at("trailer"));
            v.index = j.value("index", std::uint16_t{0xFFFF}); // (older saves keep the order they were written in)
            return v;
        });
    s.add<system_deposits>(
        "system_deposits",
        [](const system_deposits& v, const entity_index&) { return bytes_to_json(v.slots); },
        [](const json& j, const entity_index&) { return system_deposits{bytes_from_json<11>(j)}; });
    s.add<system_state>(
        "system_state",
        [](const system_state& v, const entity_index&) { return bytes_to_json(v.bytes); },
        [](const json& j, const entity_index&) { return system_state{bytes_from_json<36>(j)}; });
    s.add<location>(
        "location",
        [](const location& v, const entity_index& idx) {
            return json{{"system", idx.index_of(v.system)}};
        },
        [](const json& j, const entity_index& idx) {
            return location{idx.entity_at(j.at("system").get<std::int64_t>())};
        });
    s.add<variables>(
        "variables", [](const variables& v, const entity_index&) { return json(v.values); },
        [](const json& j, const entity_index&) {
            variables v;
            for (const auto& [k, val] : j.items()) {
                // (A save from before the variables had names keeps the original's addresses: `raw.<hex>`.)
                const auto address = k.starts_with("raw.") ? common::variable_address(k) : std::nullopt;
                v.values[address ? common::variable_name(*address) : k] = val.get<std::int64_t>();
            }
            return v;
        });
    s.add<player_tag>(
        "player_tag", [](const player_tag&, const entity_index&) { return json::object(); },
        [](const json&, const entity_index&) { return player_tag{}; });
    return s;
}

} // namespace starspeed::games
