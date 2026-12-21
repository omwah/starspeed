#pragma once

#include "core/error.h"

#include <entt/entt.hpp>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace starspeed::save {

using json = nlohmann::json;

/// Translates between entities and their positions in a save file, so components
/// that refer to other entities (a player's location) survive a save and load.
struct entity_index {
    std::map<entt::entity, std::int64_t> to_index;
    std::vector<entt::entity> to_entity;
    std::int64_t index_of(entt::entity e) const {
        auto it = to_index.find(e);
        return it == to_index.end() ? -1 : it->second;
    }
    entt::entity entity_at(std::int64_t i) const {
        return i >= 0 && static_cast<std::size_t>(i) < to_entity.size()
                   ? to_entity[static_cast<std::size_t>(i)]
                   : entt::null;
    }
};

/// How to write and read one component type. Extensions register serializers for
/// their own components so that their data is saved with the game.
class component_serializers {
public:
    template <class T>
    void add(std::string name, std::function<json(const T&, const entity_index&)> to_json,
             std::function<T(const json&, const entity_index&)> from_json) {
        entry e;
        e.has = [](const entt::registry& r, entt::entity en) { return r.all_of<T>(en); };
        e.write = [to_json](const entt::registry& r, entt::entity en, const entity_index& idx) {
            // EnTT keeps no storage for empty (tag) components, so `get` has nothing to return.
            if constexpr (std::is_empty_v<T>) {
                return to_json(T{}, idx);
            } else {
                return to_json(r.get<T>(en), idx);
            }
        };
        e.read = [from_json](entt::registry& r, entt::entity en, const json& j,
                             const entity_index& idx) {
            r.emplace_or_replace<T>(en, from_json(j, idx));
        };
        entries_[std::move(name)] = std::move(e);
    }

    bool knows(const std::string& name) const { return entries_.contains(name); }

private:
    friend struct save_access;
    struct entry {
        std::function<bool(const entt::registry&, entt::entity)> has;
        std::function<json(const entt::registry&, entt::entity, const entity_index&)> write;
        std::function<void(entt::registry&, entt::entity, const json&, const entity_index&)> read;
    };
    std::map<std::string, entry> entries_;
};

/// Data of components this build has no serializer for (typically from a mod that is not
/// loaded), kept as JSON so saving writes it back unchanged.
struct unknown_components {
    std::map<std::string, json> by_name;
};

/// A mod that was loaded when the game was saved.
struct mod_record {
    std::string id;
    std::string version;
};

/// The version of the saved game's form a game writes unless it holds what version 3 added: 2.
constexpr int save_format_plain = 2;
/// The newest version of the saved game's form, the highest this build reads. Version 3 is
/// written only by a game whose variables hold text; a build that reads up to 2 refuses it,
/// naming the version, rather than misreading it. Every other saved game is still version 2.
constexpr int save_format_version = 3;

/// Everything in a save besides the entities.
struct save_header {
    std::string game; ///< build id, e.g. "lightspeed-1990"
    std::uint64_t tick = 0;
    std::vector<mod_record> mods;
    int version = save_format_plain; ///< the version written, and the one read
};

/// Writes the world as a JSON document: every entity with the components that have a registered
/// serializer, plus the contents of `unknown_components` written back as they were read.
json write_save(const entt::registry& registry, const component_serializers& serializers,
                const save_header& header);

/// Rebuilds the world from a save document into the (empty) registry.
/// Components this build has no serializer for are kept in `unknown_components`.
/// @return the header, or an error for a file of the wrong kind or version.
core::result<save_header> read_save(const json& document, const component_serializers& serializers,
                                    entt::registry& registry);

/// The technical ceiling of the objects and lists inside each other in a saved game's text: a
/// deeper one is refused as it is read, before it is parsed (what reads and writes JSON goes into
/// each level in turn, and a text of millions would run out of the stack). A saved game the
/// program writes goes a few tens deep at the most.
constexpr int most_nesting = 256;

/// Text convenience wrappers. `parse_text` refuses a text whose objects and lists go deeper than
/// `most_nesting`, naming the ceiling.
std::string to_text(const json& document);
core::result<json> parse_text(std::string_view text);

} // namespace starspeed::save
