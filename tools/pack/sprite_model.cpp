#include "pack/sprite_model.h"

#include "core/words.h"
#include "games/wide/supply/mesh_content.h"

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>

namespace starspeed::tools::pack {

namespace supply = games::supply;

namespace {

constexpr std::string_view folder = "models/", ending = ".json";

/// A list of models, as the file `path` has it.
struct named_list {
    std::string path, set;
    supply::mesh_list list;
};

core::result<named_list> list_in(const model_files& files, const std::string& path) {
    const auto bytes = files.read(path);
    if (!bytes)
        return std::unexpected(bytes.error());
    auto list = supply::read_mesh_list_json(
        {reinterpret_cast<const char*>(bytes->data()), bytes->size()}, path);
    if (!list)
        return std::unexpected(list.error());
    return named_list{path, path.substr(folder.size(), path.size() - folder.size() - ending.size()),
                      std::move(*list)};
}

const supply::model_moves::clip* clip_drawn(const sprite_model& model, const std::string& name) {
    const auto at = std::ranges::find(model.clips, name, &supply::model_moves::clip::name);
    return name.empty() || at == model.clips.end() ? nullptr : &*at;
}

} // namespace

core::result<sprite_model> model_for_sprite(const model_files& files, const std::string& file,
                                            const std::string& mesh) {
    sprite_model out;
    out.file = file;
    const auto bytes = files.read(file);
    if (!bytes)
        return std::unexpected(bytes.error());
    auto model = formats::decode_gltf(*bytes);
    if (!model)
        return core::fail(model.error().code, file + ": " + model.error().message);
    out.model = std::move(*model);

    std::vector<std::string> paths;
    for (const auto& path : files.paths)
        if (path.starts_with(folder) && path.ends_with(ending) &&
            path.find('/', folder.size()) == std::string::npos)
            paths.push_back(path);
    std::ranges::sort(paths);
    const auto colon = mesh.find(':');
    const std::string asked_set = mesh.substr(0, colon);
    const auto of_file = [&](const supply::mesh_entry& one) {
        return std::string(folder) + one.file == file;
    };
    std::optional<named_list> taken;
    supply::mesh_entry entry;
    std::string usual;
    bool set_there = false;
    for (const auto& path : paths) {
        auto one = list_in(files, path);
        if (!one) {
            // (Where another list was asked for, this one has no say in the sprite.)
            if (!mesh.empty() && path == std::string(folder) + asked_set + std::string(ending))
                return std::unexpected(one.error());
            if (mesh.empty())
                out.says.push_back(
                    core::tr("sprite_render.list_not_read", {path, one.error().message}));
            continue;
        }
        const auto first = std::ranges::find_if(one->list.entries, of_file);
        const bool named = first != one->list.entries.end();
        if (mesh.empty())
            for (const auto& other : one->list.entries)
                if (of_file(other) && (taken || &other != &*first))
                    out.others.push_back(one->set + ":" + other.name);
        if (named && usual.empty())
            usual = one->set + ":" + first->name;
        if (mesh.empty() ? named && !taken : one->set == asked_set) {
            set_there = true;
            const auto* const found =
                mesh.empty() ? &*first
                : colon == std::string::npos
                    ? nullptr
                    : supply::mesh_called(one->list, std::string_view(mesh).substr(colon + 1));
            if (!found)
                continue;
            entry = *found;
            taken = std::move(*one);
        }
    }
    if (!mesh.empty() && !taken)
        return core::fail(core::errc::not_found, core::tr(set_there ? "sprite_render.no_such_mesh"
                                                                    : "sprite_render.no_such_set",
                                                          {mesh, asked_set}));
    if (taken && !of_file(entry))
        return core::fail(core::errc::invalid,
                          core::tr("sprite_render.mesh_of_another_file",
                                   {mesh, std::string(folder) + entry.file, file}));
    if (!taken)
        return out;
    out.list = taken->path;
    out.mesh = taken->set + ":" + entry.name;
    out.usual = out.mesh == usual;
    // (Its face has no part in a sprite, and what is wrong with it is not told here.)
    entry.expressions.clear();
    entry.mouth.reset();
    auto moves = supply::moves_of_mesh(taken->list, entry, [&](const std::string& name) {
        return files.read(std::string(folder) + name);
    });
    if (!moves)
        return std::unexpected(moves.error());
    if (moves->motion)
        out.model.motion = moves->motion;
    out.clips = std::move(moves->clips);
    out.says.insert(out.says.end(), moves->left_out.begin(), moves->left_out.end());
    return out;
}

void add_marked_moments(games::present::model_sprite_order& order, const sprite_model& model) {
    for (auto& asked : order.clips)
        if (const auto* const clip = clip_drawn(model, asked.clip))
            for (const auto& mark : clip->marks)
                asked.moments.push_back({static_cast<double>(mark.at) / 1e6, mark.name});
}

core::result<games::present::model_sprite>
drawn_sprite(const sprite_model& model, const games::present::model_sprite_order& order) {
    auto made = games::present::sprite_of_model(model.model, order);
    if (!made) {
        // (A clip may be missing for what a list says wrongly.)
        std::string why = model.file + ": " + made.error().message;
        for (const auto& line : model.says)
            why += "\n" + line;
        if (!model.others.empty() &&
            std::ranges::any_of(order.clips, [&](const games::present::sprite_clip& asked) {
                return !asked.clip.empty() && !clip_drawn(model, asked.clip);
            })) {
            std::string names;
            for (const auto& name : model.others)
                names += (names.empty() ? "" : ", ") + name;
            why += "\n" + core::tr("sprite_render.other_meshes",
                                   {model.mesh, names, model.others.front()});
        }
        return core::fail(made.error().code, std::move(why));
    }
    made->says.insert(made->says.begin(), model.says.begin(), model.says.end());
    return made;
}

std::vector<std::string> inputs_of(const games::present::model_sprite_order& order,
                                   const sprite_model& model) {
    std::vector<std::string> out{model.file};
    bool of_list = false;
    for (const auto& asked : order.clips) {
        const auto* const clip = clip_drawn(model, asked.clip);
        if (!clip)
            continue;
        of_list = of_list || !clip->file.empty() || !asked.moments.empty();
        const auto path = std::string(folder) + clip->file;
        if (!clip->file.empty() && !std::ranges::contains(out, path))
            out.push_back(path);
    }
    if (of_list)
        out.push_back(model.list);
    return out;
}

} // namespace starspeed::tools::pack
