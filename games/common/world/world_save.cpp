#include "games/common/world/world_save.h"

#include "games/common/json_whole.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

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

/// A system's deposits: a list of bytes (whole numbers from 0 to 255), as many as the game's
/// layout has places: exactly that many in the original games' form, up to that many in a game's
/// own. Without a layout, up to the most a game may declare.
std::vector<std::uint8_t> deposits_from_json(const json& j, const system_layout* layout) {
    const std::size_t most = layout ? layout->places : system_layout::most_places;
    const bool exactly = layout && !layout->declared;
    if (!j.is_array() || j.size() > most || (exactly && j.size() != most))
        throw std::runtime_error(std::string("expected an array of ") +
                                 (exactly ? "" : "at most ") + std::to_string(most) + " bytes");
    std::vector<std::uint8_t> out;
    for (const auto& b : j) {
        if (!common::is_whole_in(b, 0, 255))
            throw std::runtime_error("a deposit is a whole number from 0 to 255");
        out.push_back(static_cast<std::uint8_t>(b.get<int>()));
    }
    return out;
}

} // namespace

save::component_serializers world_serializers(layout_source layout) {
    save::component_serializers s;
    s.add<star_system_info>(
        "star_system_info",
        [](const star_system_info& v, const entity_index&) {
            return json{{"name", v.name},
                        {"x", v.x},
                        {"y", v.y},
                        {"z", v.z},
                        {"species", v.species},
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
            v.species = j.at("species").get<std::uint8_t>(), v.kind = j.at("kind").get<std::uint8_t>();
            v.header_reserved = bytes_from_json<4>(j.at("header_reserved"));
            v.header_fields = bytes_from_json<3>(j.at("header_fields"));
            v.trailer = bytes_from_json<6>(j.at("trailer"));
            v.index = j.value("index", std::uint16_t{0xFFFF}); // (older saves keep the order they were written in)
            return v;
        });
    s.add<system_deposits>(
        "system_deposits",
        [](const system_deposits& v, const entity_index&) {
            json arr = json::array();
            for (const auto b : v.slots)
                arr.push_back(b);
            return arr;
        },
        [layout](const json& j, const entity_index&) {
            return system_deposits{deposits_from_json(j, layout ? &layout() : nullptr)};
        });
    s.add<system_fields>(
        "system_fields",
        [](const system_fields& v, const entity_index&) {
            json object = json::object();
            for (const auto& [name, value] : v.values)
                object[name] = value;
            return object;
        },
        [layout](const json& j, const entity_index&) {
            if (!j.is_object() || j.size() > 16)
                throw std::runtime_error("expected an object of at most 16 fields");
            // (A game that declared its fields has those and no others, each within its range.)
            const system_layout* declared = layout && layout().declared ? &layout() : nullptr;
            system_fields out;
            for (const auto& [name, value] : j.items()) {
                const auto* field = declared ? declared->field(name) : nullptr;
                if (declared && !field)
                    throw std::runtime_error("the game has no field '" + name + "'");
                if (!common::is_whole_in(value, field ? field->least : -2147483647 - 1,
                                         field ? field->most : 2147483647))
                    throw std::runtime_error("the field '" + name + "' is not a whole number" +
                                             (field ? " from " + std::to_string(field->least) +
                                                          " to " + std::to_string(field->most)
                                                    : std::string()));
                out.values[name] = value.get<int>();
            }
            return out;
        });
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
            for (const auto& [k, val] : j.items())
                v.values[k] = val.get<std::int64_t>();
            return v;
        });
    s.add<player_tag>(
        "player_tag", [](const player_tag&, const entity_index&) { return json::object(); },
        [](const json&, const entity_index&) { return player_tag{}; });
    return s;
}

} // namespace starspeed::games
