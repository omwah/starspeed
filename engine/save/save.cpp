#include "save/save.h"

#include <algorithm>

namespace starspeed::save {

using core::errc;
using core::fail;

struct save_access {
    static const auto& entries(const component_serializers& s) { return s.entries_; }
};

json write_save(const entt::registry& registry, const component_serializers& serializers,
                const save_header& header) {
    // Entities are written in id order: EnTT iterates newest first, and a canonical order makes
    // saving a loaded game reproduce the same document.
    entity_index index;
    for (const auto e : registry.view<entt::entity>())
        index.to_entity.push_back(e);
    std::sort(index.to_entity.begin(), index.to_entity.end(), [](entt::entity a, entt::entity b) {
        return entt::to_integral(a) < entt::to_integral(b);
    });
    for (std::size_t i = 0; i < index.to_entity.size(); ++i)
        index.to_index[index.to_entity[i]] = static_cast<std::int64_t>(i);

    json doc;
    doc["format"] = "starspeed-save";
    doc["version"] = header.version;
    doc["game"] = header.game;
    doc["tick"] = header.tick;
    json mods = json::array();
    for (const auto& m : header.mods)
        mods.push_back({{"id", m.id}, {"version", m.version}});
    doc["mods"] = std::move(mods);

    json entities = json::array();
    for (const auto e : index.to_entity) {
        json components = json::object();
        for (const auto& [name, entry] : save_access::entries(serializers)) {
            if (entry.has(registry, e))
                components[name] = entry.write(registry, e, index);
        }
        if (const auto* unknown = registry.try_get<unknown_components>(e)) {
            for (const auto& [name, data] : unknown->by_name) {
                if (!components.contains(name))
                    components[name] = data;
            }
        }
        entities.push_back(std::move(components));
    }
    doc["entities"] = std::move(entities);
    return doc;
}

core::result<save_header> read_save(const json& doc, const component_serializers& serializers,
                                    entt::registry& registry) {
    if (!doc.is_object() || doc.value("format", "") != "starspeed-save") {
        return fail(errc::bad_format, "save: not a starspeed save file");
    }
    const int version = doc.value("version", 0);
    if (version < 1)
        return fail(errc::bad_format, "save: missing format version");
    if (version > save_format_version) {
        return fail(errc::unsupported, "save: written by a newer version of the game (format " +
                                           std::to_string(version) + ", this build reads up to " +
                                           std::to_string(save_format_version) + ")");
    }
    if (!doc.contains("entities") || !doc["entities"].is_array())
        return fail(errc::bad_format, "save: no entity list");

    save_header header;
    header.game = doc.value("game", "");
    header.tick = doc.value("tick", std::uint64_t{0});
    header.version = version;
    if (doc.contains("mods") && doc["mods"].is_array()) {
        for (const auto& m : doc["mods"])
            header.mods.push_back({m.value("id", ""), m.value("version", "")});
    }

    const auto& entities = doc["entities"];
    entity_index index;
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const auto e = registry.create();
        index.to_index[e] = static_cast<std::int64_t>(i);
        index.to_entity.push_back(e);
    }
    const auto& table = save_access::entries(serializers);
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const auto& components = entities[i];
        if (!components.is_object())
            return fail(errc::bad_format,
                        "save: entity " + std::to_string(i) + " is not an object");
        const auto e = index.to_entity[i];
        for (const auto& [name, data] : components.items()) {
            auto it = table.find(name);
            if (it == table.end()) {
                registry.get_or_emplace<unknown_components>(e).by_name[name] = data;
                continue;
            }
            try {
                it->second.read(registry, e, data, index);
            } catch (const std::exception& ex) {
                return fail(errc::bad_format, "save: entity " + std::to_string(i) +
                                                  ", component '" + name + "': " + ex.what());
            }
        }
    }
    return header;
}

std::string to_text(const json& document) {
    return document.dump(2);
}

core::result<json> parse_text(std::string_view text) {
    // (How deep its objects and lists go, counted on the text, strings left out, before it is
    // parsed.)
    int depth = 0;
    bool in_string = false, escaped = false;
    for (const char c : text) {
        if (in_string) {
            if (escaped)
                escaped = false;
            else if (c == '\\')
                escaped = true;
            else if (c == '"')
                in_string = false;
            continue;
        }
        if (c == '"')
            in_string = true;
        else if ((c == '{' || c == '[') && ++depth > most_nesting)
            return fail(errc::bad_format, "save: its objects and lists go more than " +
                                              std::to_string(most_nesting) +
                                              " deep inside each other (a technical ceiling)");
        else if ((c == '}' || c == ']') && depth > 0)
            --depth;
    }
    auto doc = json::parse(text, nullptr, false);
    if (doc.is_discarded())
        return fail(errc::bad_format, "save: the file is not valid JSON");
    return doc;
}

} // namespace starspeed::save
