#include "studio/core/looks.h"

#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/supply/lighting_json.h"
#include "games/wide/supply/mesh_content.h"
#include "studio/core/held_game.h"
#include "studio/core/json_edit.h"
#include "studio/core/strings.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>
#include <string_view>
#include <system_error>

namespace starspeed::studio {

core::result<games::supply::model_looks> looks_of(const project& pack) {
    if (const auto ok = pack.spelled_so(looks_file); !ok)
        return std::unexpected(ok.error());
    const auto text = pack.read(looks_file);
    if (!text)
        return std::unexpected(text.error());
    if (!*text)
        return games::supply::model_looks{};
    return games::supply::read_model_looks_json(**text, looks_file);
}

std::vector<std::string> models_called(const project& pack, const held_game& game,
                                       const std::string& name) {
    const auto colon = name.find(':');
    const auto mesh = colon == std::string::npos ? name : name.substr(colon + 1);
    constexpr std::string_view folder = "models/", ending = ".json";
    std::vector<std::string> out;
    for (const auto& path : pack.files()) {
        if (!path.starts_with(folder) || !path.ends_with(ending) ||
            path.find('/', folder.size()) != std::string::npos)
            continue;
        const auto set = path.substr(folder.size(), path.size() - folder.size() - ending.size());
        if (colon != std::string::npos && set != name.substr(0, colon))
            continue;
        for (const auto& [entry, radius] : game.content->mesh_names(set))
            if (entry == mesh || name.empty())
                out.push_back(set + ":" + entry);
    }
    return out;
}

core::result<model_shape> shape_of(const held_game& game, const std::string& model) {
    const auto colon = model.find(':');
    const auto set = model.substr(0, colon);
    const auto meshes = game.content->meshes(set);
    if (!meshes)
        return std::unexpected(meshes.error());
    if (*meshes && colon != std::string::npos)
        for (const auto& one : (*meshes)->models) {
            if (one.name != model.substr(colon + 1))
                continue;
            model_shape out;
            out.radius = one.radius;
            for (const auto& mesh : one.model.meshes) {
                const bool lamp = std::ranges::any_of(mesh.emissive, [](float c) { return c > 0; });
                if (!mesh.material.empty() &&
                    std::ranges::none_of(out.parts, [&](const model_part& part) {
                        return part.name == mesh.material;
                    }))
                    out.parts.push_back({mesh.material, lamp});
                // (The file has x to the right, y up and z astern.)
                const auto at = [&](std::uint32_t index) {
                    const auto& p = mesh.positions[index];
                    return std::array<float, 3>{p[0] * one.scale, -p[2] * one.scale,
                                                p[1] * one.scale};
                };
                for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
                    out.faces.push_back(
                        {at(mesh.indices[i]), at(mesh.indices[i + 1]), at(mesh.indices[i + 2])});
            }
            return out;
        }
    return core::fail(core::errc::not_found, tr("looks.pack_has_no_model_named", {model}));
}

nlohmann::json models_of(const project& pack) {
    auto out = nlohmann::json::array();
    for (const auto& path : pack.files()) {
        constexpr std::string_view folder = "models/", ending = ".json";
        if (!path.starts_with(folder) || !path.ends_with(ending) ||
            path.find('/', folder.size()) != std::string::npos)
            continue;
        const auto text = pack.read(path);
        const auto list = text && *text ? games::supply::read_mesh_list_json(**text, path)
                                        : std::unexpected(core::error{});
        if (!list)
            continue; // (the pack check tells of it)
        const auto set =
            path.substr(folder.size(), path.size() - folder.size() - ending.size()) + ":";
        for (const auto& one : list->entries)
            out.push_back(set + one.name);
    }
    return out;
}

core::result<games::supply::model_moves> moves_of_model(const project& pack,
                                                        const std::string& model) {
    const auto colon = model.find(':');
    const auto path = "models/" + model.substr(0, colon) + ".json";
    const auto text = pack.read(path);
    if (!text)
        return std::unexpected(text.error());
    if (!*text || colon == std::string::npos)
        return games::supply::model_moves{};
    const auto list = games::supply::read_mesh_list_json(**text, path);
    if (!list)
        return std::unexpected(list.error());
    const auto* const mesh = games::supply::mesh_called(*list, model.substr(colon + 1));
    if (!mesh)
        return games::supply::model_moves{};
    return games::supply::moves_of_mesh(
        *list, *mesh, [&](const std::string& name) -> core::result<core::byte_vector> {
            const auto path_of_file = "models/" + name;
            const auto file = pack.read(path_of_file);
            if (!file)
                return std::unexpected(file.error());
            if (!*file)
                return core::fail(core::errc::not_found,
                                  tr("looks.no_model_file", {path, path_of_file}));
            return core::byte_vector((*file)->begin(), (*file)->end());
        });
}

std::optional<model_face> face_of_model(const project& pack, const std::string& model) {
    const auto colon = model.find(':');
    const auto path = "models/" + model.substr(0, colon) + ".json";
    const auto text = pack.read(path);
    if (!text || !*text || colon == std::string::npos)
        return std::nullopt;
    const auto list = games::supply::read_mesh_list_json(**text, path);
    const auto* const mesh =
        list ? games::supply::mesh_called(*list, model.substr(colon + 1)) : nullptr;
    const auto file = mesh ? pack.read("models/" + mesh->file) : decltype(pack.read(path)){};
    if (!file || !*file)
        return std::nullopt;
    const auto read = games::supply::read_mesh_file(
        {reinterpret_cast<const std::uint8_t*>((*file)->data()), (*file)->size()}, mesh->scale);
    if (!read)
        return std::nullopt;
    constexpr double far = std::numeric_limits<double>::max();
    std::array<double, 3> lo{far, far, far}, hi{-far, -far, -far};
    for (const auto& part : read->meshes)
        for (std::size_t n = 0; n + 1 < part.shifts_from.size(); ++n) {
            if (part.shifts_from[n] == part.shifts_from[n + 1])
                continue;
            // (The file has x to the left, y up and z ahead.)
            const auto& p = part.positions[n];
            const std::array<float, 3> at{-p[0], p[2], p[1]};
            for (std::size_t k = 0; k < 3; ++k) {
                lo[k] = std::min(lo[k], static_cast<double>(at[k] * mesh->scale));
                hi[k] = std::max(hi[k], static_cast<double>(at[k] * mesh->scale));
            }
        }
    if (lo[0] > hi[0])
        return std::nullopt;
    model_face out;
    for (std::size_t k = 0; k < 3; ++k)
        out.middle[k] = (lo[k] + hi[k]) / 2;
    out.radius = std::hypot(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]) / 2;
    return out;
}

nlohmann::ordered_json flight_of_model(const project& pack, const std::string& model) {
    const auto colon = model.find(':');
    const auto text = pack.read("models/" + model.substr(0, colon) + ".json");
    if (colon != std::string::npos && text && *text)
        if (auto moves =
                json_at(**text, "meshes/" + place_part(model.substr(colon + 1)) + "/moves");
            moves && moves->is_array())
            return std::move(*moves);
    return nlohmann::ordered_json::array();
}

int format_of(const project& pack) {
    const auto text = pack.read("game.toml");
    if (!text || !*text)
        return 0;
    // (A key of the file's own, before its first table.)
    const auto after_blanks = [](std::string_view line) {
        return line.substr(std::min(line.find_first_not_of(" \t"), line.size()));
    };
    constexpr std::string_view key = "format";
    for (std::string_view rest = **text; !rest.empty();) {
        const auto end = std::min(rest.find('\n'), rest.size());
        auto line = after_blanks(rest.substr(0, end));
        rest.remove_prefix(std::min(end + 1, rest.size()));
        if (line.starts_with('['))
            break;
        if (!line.starts_with(key))
            continue;
        line = after_blanks(line.substr(key.size()));
        if (!line.starts_with('='))
            continue;
        line = after_blanks(line.substr(1));
        int format = 0;
        if (std::from_chars(line.data(), line.data() + line.size(), format).ec == std::errc())
            return format;
    }
    return 0;
}

std::vector<std::pair<std::string, std::string>> bodies_of_scene(const project& pack,
                                                                 const std::string& scene) {
    std::vector<std::pair<std::string, std::string>> out;
    const auto path = games::scene3d::set_path(scene);
    if (const auto text = pack.read(path); text && *text)
        if (const auto set = games::scene3d::read_set(**text, path))
            for (const auto& body : set->bodies)
                out.emplace_back(body.id, body.set + ":" + body.entry);
    return out;
}

std::vector<std::string> scenes_with_sets(const project& pack) {
    constexpr std::string_view folder = "scenes/3d/", ending = ".json";
    std::vector<std::string> out;
    for (const auto& path : pack.files())
        if (path.starts_with(folder) && path.ends_with(ending) &&
            path.find('/', folder.size()) == std::string::npos)
            out.push_back(path.substr(folder.size(), path.size() - folder.size() - ending.size()));
    return out;
}

} // namespace starspeed::studio
