#include "games/common/world/world_save.h"

#include "games/common/json_whole.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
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

/// Whether a game gave its own layout of systems (then a saved system is described by names).
bool described(const layout_source& layout) {
    return layout && layout().declared;
}

/// A system's deposits as a game of its own writes them: a list with one entry for each place, null
/// for an empty place, else the name of the kind and whether it is mined.
json deposits_by_name(const system_deposits& v, const system_layout& layout) {
    json arr = json::array();
    for (const auto b : v.slots) {
        if (b == 0xFF) {
            arr.push_back(nullptr);
            continue;
        }
        const auto kind = static_cast<std::size_t>(b & 0xF);
        if (kind >= layout.kinds.size())
            throw std::runtime_error("a system has a deposit of kind " + std::to_string(kind) +
                                     ", and the game declares only " +
                                     std::to_string(layout.kinds.size()) + " kinds of deposit");
        arr.push_back({{"kind", layout.kinds[kind].name}, {"mined", b >= 0x10}});
    }
    return arr;
}

/// The reverse of `deposits_by_name`: a kind the layout does not have, or a list longer than its
/// places, is refused naming it.
std::vector<std::uint8_t> deposits_from_names(const json& j, const system_layout& layout) {
    if (!j.is_array() || j.size() > layout.places)
        throw std::runtime_error("expected a list of at most " + std::to_string(layout.places) +
                                 " deposits");
    std::vector<std::uint8_t> out;
    for (const auto& d : j) {
        if (d.is_null()) {
            out.push_back(0xFF);
            continue;
        }
        if (d.is_number_integer()) { // (a byte, as a game of the originals' layout keeps them)
            if (!common::is_whole_in(d, 0, 255))
                throw std::runtime_error("a deposit is a whole number from 0 to 255");
            out.push_back(static_cast<std::uint8_t>(d.get<int>()));
            continue;
        }
        if (!d.is_object() || !d.contains("kind") || !d.at("kind").is_string())
            throw std::runtime_error("a deposit is null or an object with a 'kind'");
        const auto name = d.at("kind").get<std::string>();
        const int kind = layout.kind_named(name);
        if (kind < 0)
            throw std::runtime_error("the game has no kind of deposit '" + name + "'");
        const bool mined =
            d.contains("mined") && d.at("mined").is_boolean() && d.at("mined").get<bool>();
        out.push_back(static_cast<std::uint8_t>(kind | (mined ? 0x10 : 0)));
    }
    return out;
}

} // namespace

save::component_serializers world_serializers(layout_source layout) {
    save::component_serializers s;
    s.add<star_system_info>(
        "star_system_info",
        [layout](const star_system_info& v, const entity_index&) {
            json out{{"name", v.name},
                     {"x", v.x},
                     {"y", v.y},
                     {"z", v.z},
                     {"species", v.species},
                     {"kind", described(layout) ? v.trailer[5] : v.kind}};
            // (The original's blocks of unnamed bytes belong to a game of the originals' layout; a
            // game that described its systems keeps none, but what the ship has done there by
            // name.)
            if (!described(layout)) {
                out["header_reserved"] = bytes_to_json(v.header_reserved);
                out["header_fields"] = bytes_to_json(v.header_fields);
                out["trailer"] = bytes_to_json(v.trailer);
            } else {
                // (What the ship has been to, scanned and taken are kept by name.)
                out["visited"] = v.trailer[1] != 0;
                out["scanned"] = v.trailer[2] != 0;
                out["taken"] = v.trailer[3] != 0;
            }
            out["index"] = v.index;
            if (!v.id.empty())
                out["id"] = v.id;
            return out;
        },
        [](const json& j, const entity_index&) {
            star_system_info v;
            v.name = j.at("name").get<std::string>();
            v.id = j.value("id", std::string());
            v.x = j.at("x").get<std::int16_t>(), v.y = j.at("y").get<std::int16_t>(),
            v.z = j.at("z").get<std::int16_t>();
            v.species = j.at("species").get<std::uint8_t>(), v.kind = j.at("kind").get<std::uint8_t>();
            if (j.contains("header_reserved"))
                v.header_reserved = bytes_from_json<4>(j.at("header_reserved"));
            if (j.contains("header_fields"))
                v.header_fields = bytes_from_json<3>(j.at("header_fields"));
            if (j.contains("trailer"))
                v.trailer = bytes_from_json<6>(j.at("trailer"));
            else
                v.trailer[5] = v.kind; // (a described game keeps its home or colony as the kind)
            for (const auto& [key, at] :
                 {std::pair{"visited", 1}, std::pair{"scanned", 2}, std::pair{"taken", 3}})
                if (j.contains(key) && j.at(key).is_boolean())
                    v.trailer[static_cast<std::size_t>(at)] = j.at(key).get<bool>() ? 1 : 0;
            v.index = j.value("index", std::uint16_t{0xFFFF}); // (older saves keep the order they were written in)
            return v;
        });
    s.add<system_deposits>(
        "system_deposits",
        [layout](const system_deposits& v, const entity_index&) {
            if (described(layout))
                return deposits_by_name(v, layout());
            json arr = json::array();
            for (const auto b : v.slots)
                arr.push_back(b);
            return arr;
        },
        [layout](const json& j, const entity_index&) {
            if (described(layout))
                return system_deposits{deposits_from_names(j, layout())};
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
        [layout](const system_state& v, const entity_index&) {
            // (The 36 bytes of the original's state mean nothing to a game of its own.)
            return described(layout) ? json::object() : bytes_to_json(v.bytes);
        },
        [](const json& j, const entity_index&) {
            return j.is_object() && j.empty() ? system_state{}
                                              : system_state{bytes_from_json<36>(j)};
        });
    s.add<location>(
        "location",
        [](const location& v, const entity_index& idx) {
            return json{{"system", idx.index_of(v.system)}};
        },
        [](const json& j, const entity_index& idx) {
            return location{idx.entity_at(j.at("system").get<std::int64_t>())};
        });
    // The variables: a whole number or a text by name (a game without text writes what it always
    // did). A text is read as one a script may set: UTF-8, within the ceilings of one and of all.
    s.add<variables>(
        "variables",
        [](const variables& v, const entity_index&) {
            json out(v.values);
            for (const auto& [name, text] : v.texts)
                if (!v.values.contains(name))
                    out[name] = text;
            return out;
        },
        [](const json& j, const entity_index&) {
            if (!j.is_object())
                throw std::runtime_error("the variables must be an object of names");
            variables v;
            for (const auto& [k, val] : j.items()) {
                if (val.is_string()) {
                    if (const auto why = set_text(v.values, v.texts, k, val.get<std::string>());
                        !why.empty())
                        throw std::runtime_error("'" + k.substr(0, 64) + "': " + why);
                } else if (val.is_number_integer()) {
                    v.values[k] = val.get<std::int64_t>();
                } else {
                    throw std::runtime_error("'" + k.substr(0, 64) +
                                             "' must be a whole number or a text");
                }
            }
            return v;
        });
    s.add<player_tag>(
        "player_tag", [](const player_tag&, const entity_index&) { return json::object(); },
        [](const json&, const entity_index&) { return player_tag{}; });
    return s;
}

std::string world_texts_fault(const entt::registry& world) {
    std::size_t count = 0, bytes = 0;
    for (const auto [entity, held] : world.view<const variables>().each())
        for (const auto& [name, text] : held.texts)
            if (!held.values.contains(name))
                ++count, bytes += text_bytes(name, text);
    if (count > text_ceilings::count)
        return "the variables hold " + std::to_string(count) + " texts, and the game holds " +
               std::to_string(text_ceilings::count) + " at the most (a technical ceiling)";
    if (bytes > text_ceilings::all_bytes)
        return "the variables' texts come to " + std::to_string(bytes) + " bytes, and to " +
               std::to_string(text_ceilings::all_bytes >> 20) +
               " MiB at the most, their names and texts all together (a technical ceiling)";
    return {};
}

} // namespace starspeed::games
