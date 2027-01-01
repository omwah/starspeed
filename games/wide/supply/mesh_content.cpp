#include "games/wide/supply/mesh_content.h"

#include "core/json_fault.h"
#include "core/words.h"

#include <algorithm>
#include <cctype>
#include <charconv>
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
        return std::unexpected(bad(where, core::tr("mesh_content.lamp_glow_must_object")));
    for (const auto& [key, value] : in.items()) {
        const auto whole = [&](int lo, int hi, int& into) -> core::result<void> {
            if (!value.is_number_integer() || value.get<long long>() < lo ||
                value.get<long long>() > hi)
                return std::unexpected(
                    bad(where, core::tr("mesh_content.lamp_glow_must_whole_number",
                                        {key, std::to_string(lo), std::to_string(hi)})));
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
                    bad(where, core::tr("mesh_content.lamp_glow_each_must_triangle")));
            out.each_lamp = value.get<std::string>() == "lamp";
        } else
            return std::unexpected(bad(where, core::tr("mesh_content.lamp_glow_not_key", {key})));
        if (!ok)
            return ok;
    }
    return {};
}

/// Reads a mesh's `levels` into `out`.
core::result<void> read_levels(const json& in, std::vector<mesh_level_entry>& out,
                               const std::string& where, const std::string& here) {
    const auto wrong = [&] {
        return std::unexpected(
            bad(where, core::tr("mesh_content.levels_must_list_most_8", {here})));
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
        return std::unexpected(
            bad(where, core::tr("mesh_content.not_json", {core::json_fault_note(text)})));
    if (!in.is_object() || !in.contains("meshes") || !in.at("meshes").is_array())
        return std::unexpected(bad(where, core::tr("mesh_content.must_meshes")));
    mesh_list out;
    for (const auto& [key, value] : in.items())
        if (key == "lamp_glow") {
            if (auto read = read_lamp_glow(value, out.lamp_glow, where); !read)
                return std::unexpected(read.error());
        } else if (key != "meshes")
            return std::unexpected(
                bad(where, core::tr("mesh_content.must_meshes_lamp_glow_neither", {key})));
    const auto& list = in.at("meshes");
    if (list.size() > mesh_list_most)
        return std::unexpected(bad(where, core::tr("mesh_content.meshes_has_more_than_128")));
    std::set<std::string> names;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const std::string here = "mesh " + std::to_string(i);
        const auto& entry = list[i];
        if (!entry.is_object())
            return std::unexpected(bad(where, core::tr("mesh_content.must_object", {here})));
        for (const auto& [key, value] : entry.items())
            if (key != "name" && key != "file" && key != "scale" && key != "radius" &&
                key != "decal_gap" && key != "closed" && key != "smooth" && key != "ball" &&
                key != "ball_night" && key != "levels")
                return std::unexpected(
                    bad(where, core::tr("mesh_content.not_key_mesh", {here, key})));
        mesh_entry made;
        if (!entry.contains("name") || !entry.at("name").is_string() ||
            entry.at("name").get<std::string>().empty() ||
            entry.at("name").get<std::string>().size() > 64)
            return std::unexpected(
                bad(where, core::tr("mesh_content.name_must_text_1_64", {here})));
        made.name = entry.at("name").get<std::string>();
        if (!names.insert(made.name).second)
            return std::unexpected(
                bad(where, core::tr("mesh_content.name_used_twice", {here, made.name})));
        if (!entry.contains("file") || !entry.at("file").is_string() ||
            !plain_file(entry.at("file").get<std::string>(), ".glb"))
            return std::unexpected(
                bad(where, core::tr("mesh_content.file_must_plain_name_glb", {here})));
        made.file = entry.at("file").get<std::string>();
        if (entry.contains("scale")) {
            const auto& s = entry.at("scale");
            if (!s.is_number() || !(s.get<double>() > 0.0) || s.get<double>() > 1000.0)
                return std::unexpected(
                    bad(where, core::tr("mesh_content.scale_must_number_above_0", {here})));
            made.scale = static_cast<float>(s.get<double>());
        }
        if (!entry.contains("radius") || !entry.at("radius").is_number_integer() ||
            entry.at("radius").get<long long>() < 1 || entry.at("radius").get<long long>() > 32767)
            return std::unexpected(
                bad(where, core::tr("mesh_content.radius_must_whole_number_from", {here})));
        made.radius = static_cast<int>(entry.at("radius").get<long long>());
        if (entry.contains("decal_gap")) {
            const auto& g = entry.at("decal_gap");
            if (!g.is_number() || !(g.get<double>() >= 0.0) || g.get<double>() > 1.0)
                return std::unexpected(
                    bad(where, core::tr("mesh_content.decal_gap_must_number_from", {here})));
            made.decal_gap = g.get<double>();
        }
        if (entry.contains("closed")) {
            if (!entry.at("closed").is_boolean())
                return std::unexpected(
                    bad(where, core::tr("mesh_content.closed_must_true_false_closed", {here})));
            made.closed = entry.at("closed").get<bool>();
        }
        if (entry.contains("smooth")) {
            if (!entry.at("smooth").is_boolean())
                return std::unexpected(
                    bad(where, core::tr("mesh_content.smooth_must_true_false_smooth", {here})));
            made.smooth = entry.at("smooth").get<bool>();
        }
        if (entry.contains("ball")) {
            if (!entry.at("ball").is_string() ||
                !plain_file(entry.at("ball").get<std::string>(), ".png"))
                return std::unexpected(
                    bad(where, core::tr("mesh_content.ball_must_plain_name_png", {here})));
            made.ball = entry.at("ball").get<std::string>();
        }
        if (entry.contains("ball_night")) {
            const auto& n = entry.at("ball_night");
            if (made.ball.empty() || !n.is_number_integer() || n.get<long long>() < 0 ||
                n.get<long long>() > 100)
                return std::unexpected(
                    bad(where, core::tr("mesh_content.ball_night_must_per_cent", {here})));
            made.ball_night = n.get<int>();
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
                                      core::tr("mesh_content.mesh_has_point_too_far", {mesh.name}));
    return model;
}

core::result<model_moves> read_model_moves(std::span<const std::uint8_t> file, float scale) {
    auto read = formats::decode_gltf_motion(file);
    if (!read)
        return std::unexpected(read.error());
    model_moves out;
    out.scale = scale;
    out.fault = std::move(read->motion_fault);
    out.motion = std::move(read->motion);
    if (!out.motion)
        return out;
    std::set<std::string_view> clips, parts;
    for (const auto& clip : out.motion->clips)
        if (clips.insert(clip.name).second)
            out.clips.push_back(
                {clip.name, static_cast<std::int64_t>(std::llround(clip.seconds * 1e6))});
    for (const auto& node : out.motion->nodes)
        if (!node.name.empty() && parts.insert(node.name).second)
            out.parts.push_back(node.name);
    return out;
}

const mesh_entry* mesh_called(const mesh_list& list, std::string_view name) {
    // (The last of a name twice given, as a scene finds its mesh.)
    const auto named =
        std::ranges::find(list.entries.rbegin(), list.entries.rend(), name, &mesh_entry::name);
    if (named != list.entries.rend())
        return &*named;
    std::size_t number = 0;
    const auto* const end = name.data() + name.size();
    const auto read = std::from_chars(name.data(), end, number);
    return read.ec == std::errc{} && read.ptr == end && number < list.entries.size()
               ? &list.entries[number]
               : nullptr;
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
