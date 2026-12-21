#include "games/common/supply/mesh_content.h"

#include "core/json_fault.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <nlohmann/json.hpp>
#include <set>
#include <utility>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;

core::error bad(const std::string& where, const std::string& why) {
    return core::error{core::errc::invalid, where + ": " + why};
}

/// A plain file name ending in `.glb`: letters, digits, '.', '-' and '_', not beginning with '.'.
bool plain_glb(const std::string& name) {
    return name.size() > 4 && name.size() <= 64 && name.front() != '.' && name.ends_with(".glb") &&
           std::ranges::all_of(name, [](char c) {
               return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ||
                      c == '_';
           });
}

} // namespace

core::result<mesh_list> read_mesh_list_json(std::string_view text, const std::string& where) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return std::unexpected(bad(where, "is not JSON" + core::json_fault_note(text)));
    if (!in.is_object() || in.size() != 1 || !in.contains("meshes") || !in.at("meshes").is_array())
        return std::unexpected(bad(where, "must be {\"meshes\": [...]}"));
    const auto& list = in.at("meshes");
    if (list.size() > mesh_list_most)
        return std::unexpected(bad(where, "'meshes' has more than 128 meshes"));
    mesh_list out;
    std::set<std::string> names;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const std::string here = "mesh " + std::to_string(i);
        const auto& entry = list[i];
        if (!entry.is_object())
            return std::unexpected(bad(where, here + " must be an object"));
        for (const auto& [key, value] : entry.items())
            if (key != "name" && key != "file" && key != "scale" && key != "radius" &&
                key != "decal_gap")
                return std::unexpected(bad(where, here + ": '" + key + "' is not a key of a mesh"));
        mesh_entry made;
        if (!entry.contains("name") || !entry.at("name").is_string() ||
            entry.at("name").get<std::string>().empty() ||
            entry.at("name").get<std::string>().size() > 64)
            return std::unexpected(bad(where, here + ": 'name' must be a text of 1 to 64 letters"));
        made.name = entry.at("name").get<std::string>();
        if (!names.insert(made.name).second)
            return std::unexpected(
                bad(where, here + ": the name '" + made.name + "' is used twice"));
        if (!entry.contains("file") || !entry.at("file").is_string() ||
            !plain_glb(entry.at("file").get<std::string>()))
            return std::unexpected(
                bad(where, here + ": 'file' must be the plain name of a .glb file"));
        made.file = entry.at("file").get<std::string>();
        if (entry.contains("scale")) {
            const auto& s = entry.at("scale");
            if (!s.is_number() || !(s.get<double>() > 0.0) || s.get<double>() > 1000.0)
                return std::unexpected(
                    bad(where, here + ": 'scale' must be a number above 0 and at most 1000"));
            made.scale = static_cast<float>(s.get<double>());
        }
        if (!entry.contains("radius") || !entry.at("radius").is_number_integer() ||
            entry.at("radius").get<long long>() < 1 || entry.at("radius").get<long long>() > 32767)
            return std::unexpected(
                bad(where, here + ": 'radius' must be a whole number from 1 to 32767"));
        made.radius = static_cast<int>(entry.at("radius").get<long long>());
        if (entry.contains("decal_gap")) {
            const auto& g = entry.at("decal_gap");
            if (!g.is_number() || !(g.get<double>() >= 0.0) || g.get<double>() > 1.0)
                return std::unexpected(
                    bad(where, here + ": 'decal_gap' must be a number from 0 to 1"));
            made.decal_gap = g.get<double>();
        }
        out.entries.push_back(std::move(made));
    }
    return out;
}

std::shared_ptr<const formats::model_catalog> stand_in_catalog(const mesh_list& list,
                                                               const std::string& name) {
    auto catalog = std::make_shared<formats::model_catalog>();
    catalog->name = name;
    for (const auto& entry : list.entries) {
        formats::model_lod lod;
        lod.limit = 0xFFFF;
        lod.body.radius = static_cast<std::uint16_t>(entry.radius);
        lod.body.part_count = 1;
        lod.body.lists.push_back(
            {}); // (one empty drawing list: the original's renderer draws nothing)
        catalog->objects.push_back({{std::move(lod)}});
    }
    return catalog;
}

} // namespace starspeed::games::supply
