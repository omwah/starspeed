#include "games/wide/supply/mesh_content.h"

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

/// A plain file name ending in `ending`: letters, digits, '.', '-' and '_', not beginning with '.'.
bool plain_file(const std::string& name, std::string_view ending) {
    return name.size() > 4 && name.size() <= 64 && name.front() != '.' && name.ends_with(ending) &&
           std::ranges::all_of(name, [](char c) {
               return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ||
                      c == '_';
           });
}

/// Reads `lamp_glow` (see `read_mesh_list_json`) into `out`.
core::result<void> read_lamp_glow(const json& in, mesh_lamp_glow& out, const std::string& where) {
    if (!in.is_object())
        return std::unexpected(bad(where, "'lamp_glow' must be an object"));
    for (const auto& [key, value] : in.items()) {
        const auto whole = [&](int lo, int hi, int& into) -> core::result<void> {
            if (!value.is_number_integer() || value.get<long long>() < lo ||
                value.get<long long>() > hi)
                return std::unexpected(
                    bad(where, "lamp_glow: '" + key + "' must be a whole number from " +
                                   std::to_string(lo) + " to " + std::to_string(hi)));
            into = static_cast<int>(value.get<long long>());
            return {};
        };
        core::result<void> ok;
        if (key == "strength")
            ok = whole(0, 100, out.look.strength);
        else if (key == "reach")
            ok = whole(10, 400, out.look.reach);
        else if (key == "most")
            ok = whole(0, 1000, out.look.most);
        else if (key == "each") {
            if (!value.is_string() ||
                (value.get<std::string>() != "triangle" && value.get<std::string>() != "lamp"))
                return std::unexpected(
                    bad(where, "lamp_glow: 'each' must be \"triangle\" or \"lamp\""));
            out.each_lamp = value.get<std::string>() == "lamp";
        } else
            return std::unexpected(bad(where, "lamp_glow: '" + key + "' is not a key of it"));
        if (!ok)
            return ok;
    }
    return {};
}

/// Reads a mesh's `levels` into `out`.
core::result<void> read_levels(const json& in, std::vector<mesh_level_entry>& out,
                               const std::string& where, const std::string& here) {
    const auto wrong = [&] {
        return std::unexpected(bad(
            where, here + ": 'levels' must be a list of at most 8 coarser forms, each with the "
                          "plain name of a .glb file and a whole number of pixels from 1 to 100000 "
                          "less than the one before, for example \"levels\": [{\"file\": "
                          "\"hull_mid.glb\", \"under\": 120}, {\"file\": \"hull_far.glb\", "
                          "\"under\": 40}]"));
    };
    if (!in.is_array() || in.size() > mesh_levels_most)
        return wrong();
    for (const auto& one : in) {
        if (!one.is_object() || one.size() != 2 || !one.contains("file") ||
            !one.contains("under") || !one.at("file").is_string() ||
            !plain_file(one.at("file").get<std::string>(), ".glb") ||
            !one.at("under").is_number_integer() || one.at("under").get<long long>() < 1 ||
            one.at("under").get<long long>() > 100000 ||
            (!out.empty() && one.at("under").get<long long>() >= out.back().under))
            return wrong();
        out.push_back({one.at("file").get<std::string>(),
                       static_cast<int>(one.at("under").get<long long>())});
    }
    return {};
}

} // namespace

core::result<mesh_list> read_mesh_list_json(std::string_view text, const std::string& where) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return std::unexpected(bad(where, "is not JSON" + core::json_fault_note(text)));
    if (!in.is_object() || !in.contains("meshes") || !in.at("meshes").is_array())
        return std::unexpected(bad(where, "must be {\"meshes\": [...]}"));
    mesh_list out;
    for (const auto& [key, value] : in.items())
        if (key == "lamp_glow") {
            if (auto read = read_lamp_glow(value, out.lamp_glow, where); !read)
                return std::unexpected(read.error());
        } else if (key != "meshes")
            return std::unexpected(
                bad(where,
                    "must be {\"meshes\": [...]} and its \"lamp_glow\": '" + key + "' is neither"));
    const auto& list = in.at("meshes");
    if (list.size() > mesh_list_most)
        return std::unexpected(bad(where, "'meshes' has more than 128 meshes"));
    std::set<std::string> names;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const std::string here = "mesh " + std::to_string(i);
        const auto& entry = list[i];
        if (!entry.is_object())
            return std::unexpected(bad(where, here + " must be an object"));
        for (const auto& [key, value] : entry.items())
            if (key != "name" && key != "file" && key != "scale" && key != "radius" &&
                key != "decal_gap" && key != "closed" && key != "smooth" && key != "ball" &&
                key != "levels")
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
            !plain_file(entry.at("file").get<std::string>(), ".glb"))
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
        if (entry.contains("closed")) {
            if (!entry.at("closed").is_boolean())
                return std::unexpected(bad(
                    where, here + ": 'closed' must be true or false, for example \"closed\": true "
                                  "for a mesh whose surface closes on itself everywhere"));
            made.closed = entry.at("closed").get<bool>();
        }
        if (entry.contains("smooth")) {
            if (!entry.at("smooth").is_boolean())
                return std::unexpected(
                    bad(where, here + ": 'smooth' must be true or false, for example \"smooth\": "
                                      "true for a world, over which the light moves evenly and "
                                      "not in steps"));
            made.smooth = entry.at("smooth").get<bool>();
        }
        if (entry.contains("ball")) {
            if (!entry.at("ball").is_string() ||
                !plain_file(entry.at("ball").get<std::string>(), ".png"))
                return std::unexpected(bad(
                    where, here + ": 'ball' must be the plain name of a .png file, the picture the "
                                  "ball is painted from, for example \"ball\": \"world.png\""));
            made.ball = entry.at("ball").get<std::string>();
        }
        if (entry.contains("levels"))
            if (auto read = read_levels(entry.at("levels"), made.levels, where, here); !read)
                return std::unexpected(read.error());
        out.entries.push_back(std::move(made));
    }
    return out;
}

core::result<formats::gltf_model> read_mesh_file(std::span<const std::uint8_t> file, float scale) {
    auto model = formats::decode_gltf(file);
    if (!model)
        return model;
    for (const auto& mesh : model->meshes)
        for (const auto& point : mesh.positions)
            for (const float v : point)
                if (!(std::abs(static_cast<double>(v) * scale) <= farthest_point))
                    return core::fail(core::errc::bad_format,
                                      "the mesh '" + mesh.name +
                                          "' has a point too far from the model's middle: times "
                                          "the list's 'scale' no coordinate may pass a million "
                                          "million (1000000000000). Make the model or its 'scale' "
                                          "smaller, for example \"scale\": 100");
    return model;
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
