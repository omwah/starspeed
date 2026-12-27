// The studio's commands for lighting: how strong a pack's or a scene's is (`lighting.`), the lamps
// of its models (`light.`) and which of their parts shine (`shine.`): see commands.h. What they
// write is said in docs/modding/experimental/lighting.md.

#include "games/builtin_modules.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/pack_manifest.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/supply/lighting_json.h"
#include "studio/core/data_edit.h"
#include "studio/core/json_edit.h"
#include "studio/core/looks.h"
#include "studio/core/timeline_script.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <optional>
#include <string_view>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

namespace s3 = games::scene3d;
namespace supply = games::supply;

constexpr const char* strengths[] = {"sun", "shade", "lamps", "shine", "particles", "shadow_edge"};

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

std::string text_arg(const json& args, const char* key) {
    return args.contains(key) ? args[key].get<std::string>() : std::string();
}

/// Has `edit` make the file `file` with `text` where the pack has none, which only a pack whose
/// format has lighting may have.
core::result<void> made_ready(studio_session& on, const held_game& game, data_edit& edit,
                              const std::string& file, const char* text) {
    if (auto ok = on.pack.spelled_so(file); !ok)
        return ok;
    const auto there = on.pack.read(file);
    if (!there)
        return std::unexpected(there.error());
    if (*there) {
        // (What the command goes by was read before.)
        if (!game.texts->contains(file))
            return refuse("The studio did not change " + file +
                          ", because it was made by something else while the command ran. Nothing "
                          "was written. Run the command again.");
        edit.made_from(file, **there);
        return {};
    }
    std::vector<std::string_view> modules;
    for (const auto& module : games::builtin_modules())
        modules.emplace_back(module.id);
    const auto manifest = games::pack::read_manifest(*game.files, modules);
    if (!manifest)
        return std::unexpected(manifest.error());
    if (manifest->format < games::pack::lighting_format) {
        const auto needed = std::to_string(games::pack::lighting_format);
        return refuse("The pack has no " + file +
                      ", and the studio did not make one, because the "
                      "pack's game.toml does not ask for format " +
                      needed + ", which brought lighting. Write format = " + needed +
                      " in game.toml, and run the command again. Nothing was written.");
    }
    edit.make(file, text);
    edit.say("The studio makes the new file " + file + ".");
    return {};
}

// ---- how strong it is ----------------------------------------------------------------------

/// The set file of the scene `scene`, read by the game's reader.
core::result<std::pair<std::string, s3::set_record>> scene_set(const project& pack,
                                                               const std::string& scene) {
    if (!s3::scene_name(scene))
        return refuse("'" + scene +
                      "' cannot be a scene's name. The command pack.list shows the pack's scenes.");
    const auto path = s3::set_path(scene);
    const auto text = text_of(pack, path);
    if (!text)
        return std::unexpected(text.error());
    auto set = s3::read_set(*text, path);
    if (!set)
        return std::unexpected(set.error());
    return std::pair{*text, std::move(*set)};
}

/// The lamps of a scene's bodies, each body that has any, and what the game leaves out of them.
void tell_lamps(const project& pack, const supply::model_looks& looks, const std::string& scene,
                json& out) {
    std::size_t all = 0;
    json bodies = json::array();
    for (const auto& [id, model] : bodies_of_scene(pack, scene)) {
        const auto* const lamps = supply::look_of(looks.lamps, model);
        if (!lamps || lamps->empty())
            continue;
        all += lamps->size();
        bodies.push_back({{"body", id}, {"model", model}, {"lights", json::array()}});
        for (const auto& lamp : *lamps)
            bodies.back()["lights"].push_back(lamp.id);
        if (lamps->size() > lamps_a_body_medium)
            out["says"].push_back("The body '" + id + "' has " + std::to_string(lamps->size()) +
                                  " lamps. One body is lit by the " +
                                  std::to_string(lamps_a_body_medium) +
                                  " strongest lamps near it at Medium and by the " +
                                  std::to_string(lamps_a_body_high) + " strongest at High.");
    }
    out["bodies"] = bodies;
    if (all > lamps_a_picture)
        out["says"].push_back("The bodies of the scene have " + std::to_string(all) +
                              " lamps together. A picture is lit by the " +
                              std::to_string(lamps_a_picture) + " strongest of them.");
}

constexpr const char* not_asked =
    "The pack does not ask for lighting, so its scenes are drawn without it. The command "
    "lighting.set values={} asks for the usual look.";

result show_lighting(studio_session& on, const std::string&, const json& args) {
    if (const auto ok = on.pack.spelled_so(lighting_file); !ok)
        return std::unexpected(ok.error());
    const auto text = on.pack.read(lighting_file);
    if (!text)
        return std::unexpected(text.error());
    json out{{"asks", text->has_value()}, {"file", lighting_file}, {"says", json::array()}};
    json pack = json::object(), own = json::object();
    if (*text) {
        if (const auto judged = supply::read_lighting_json(**text, lighting_file); !judged)
            return std::unexpected(judged.error());
        auto read = parse_json(**text);
        if (!read || !read->is_object())
            return refuse(std::string("The studio cannot read ") + lighting_file + ", because it " +
                          (read ? "is no object" : read.error().message) + ".");
        pack = std::move(*read);
    } else {
        out["says"].push_back(not_asked);
    }
    const std::string scene = text_arg(args, "scene");
    if (!scene.empty()) {
        const auto set = scene_set(on.pack, scene);
        if (!set)
            return std::unexpected(set.error());
        if (const auto light = json_at(set->first, "light"))
            own = *light;
        out["scene"] = scene;
        out["file"] = s3::set_path(scene);
        const auto looks = looks_of(on.pack);
        if (!looks)
            return std::unexpected(looks.error());
        tell_lamps(on.pack, *looks, scene, out);
    }
    for (const char* key : strengths) {
        const bool here = own.contains(key), there = pack.contains(key);
        out["strengths"][key] = {{"value", here    ? own[key]
                                           : there ? pack[key]
                                                   : json(100)},
                                 {"from", here    ? "scene"
                                          : there ? "pack"
                                                  : "usual"}};
        if (!scene.empty())
            out["strengths"][key]["of_pack"] = there ? pack[key] : json(100);
    }
    for (const char* key : {"sun_from", "own_light"})
        if (const json& from = own.contains(key) ? own : pack; from.contains(key))
            out[key] = from[key];
    return out;
}

result set_lighting(studio_session& on, const std::string& command, const json& args) {
    const json& values = args["values"];
    const std::string scene = text_arg(args, "scene");
    for (const auto& [key, value] : values.items()) {
        const bool strength = std::ranges::find(strengths, key) != std::end(strengths);
        if (!strength && key != "sun_from" && (key != "own_light" || !scene.empty()))
            return refuse("The lighting of a " + std::string(scene.empty() ? "pack" : "scene") +
                          " has no value named '" + key +
                          "'. It takes sun, shade, lamps, shine, particles, shadow_edge" +
                          (scene.empty() ? ", sun_from and own_light" : " and sun_from") +
                          ", for example values={\"shade\": 140}. Null takes a value away.");
        if (strength && !value.is_null() && !whole_from(value, 0, 200))
            return refuse("'" + key +
                          "' must be a whole number from 0 to 200, in per cent of the "
                          "usual strength, for example values={\"" +
                          key + "\": 140}, or null, which takes it away.");
    }
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    data_edit edit(on);
    std::string file = lighting_file, under;
    if (!scene.empty()) {
        const auto set = scene_set(on.pack, scene);
        if (!set)
            return std::unexpected(set.error());
        file = s3::set_path(scene);
        under = "light/";
        edit.made_from(file, set->first);
    } else if (const auto ok = made_ready(on, *game, edit, file, "{}\n"); !ok) {
        return std::unexpected(ok.error());
    }
    if (values.contains("own_light") && values["own_light"].is_array())
        for (const auto& name : values["own_light"])
            if (name.is_string() &&
                (name.get<std::string>().find(':') == std::string::npos ||
                 models_called(on.pack, *game, name.get<std::string>()).empty()))
                return refuse("'own_light': the pack has no model named " +
                              name.get<std::string>() +
                              ". Name a model as <set>:<mesh>, for example ships:far_world.");
    for (const auto& [key, value] : values.items())
        if (const auto ok = value.is_null() ? edit.remove(file, under + key, !scene.empty())
                                            : edit.set(file, under + key, value);
            !ok)
            return std::unexpected(ok.error());
    if (!scene.empty()) {
        // (Judged here, so that a change only told is judged too.)
        const auto now = edit.text(file);
        if (const auto read = s3::read_set(now.value_or(""), file); !read)
            return refuse("The studio did not change " + file + ", because " +
                          read.error().message + ". Nothing was written.");
        if (!game->content->lighting())
            edit.say(not_asked);
    }
    return edit.finish(command, args, *game);
}

// ---- the lamps of a model ------------------------------------------------------------------

/// A model as a command names it.
struct chosen_model {
    std::string entry;               ///< the name the file has its looks under, or is to have
    std::vector<std::string> models; ///< the models that take them, as <set>:<mesh>
};

template <class Look>
core::result<chosen_model> model_named(const project& pack, const held_game& game,
                                       const std::map<std::string, Look>& looks,
                                       const std::string& name) {
    if (models_called(pack, game, name).empty()) {
        std::string have;
        const auto all = models_called(pack, game, "");
        for (std::size_t i = 0; i < all.size() && i < 12; ++i)
            have += (have.empty() ? "" : ", ") + all[i];
        return core::fail(core::errc::not_found, "The pack has no model named '" + name +
                                                     "'. Name a mesh of one of its "
                                                     "sets, for example model=" +
                                                     (all.empty() ? "ships:tug" : all.front()) +
                                                     ". It has " + (have.empty() ? "none" : have) +
                                                     (all.size() > 12 ? " and more." : "."));
    }
    chosen_model out;
    out.entry = entry_of(looks, name);
    if (out.entry.empty())
        out.entry = name;
    // (A model with an entry of its own takes nothing from the one by the mesh's name alone.)
    for (const auto& model : models_called(pack, game, out.entry))
        if (model == out.entry || !looks.contains(model))
            out.models.push_back(model);
    return out;
}

/// The scenes whose set files have a body of one of the models.
std::vector<std::string> scenes_with(const project& pack, const std::vector<std::string>& models) {
    std::vector<std::string> out;
    for (const auto& scene : scenes_with_sets(pack))
        if (std::ranges::any_of(bodies_of_scene(pack, scene), [&](const auto& body) {
                return std::ranges::find(models, body.second) != models.end();
            }))
            out.push_back(scene);
    return out;
}

/// Says what else a change to the model's looks changes.
void say_who_has_it(data_edit& edit, const project& pack, const chosen_model& model,
                    const char* what) {
    const auto scenes = scenes_with(pack, model.models);
    edit.say(std::string(what) + " belongs to the model " + model.entry +
             ", so the change shows wherever that model is drawn. " +
             (scenes.empty() ? "No scene's set file has a body of it."
                             : "These scenes have a body of it: " + listed(scenes) + "."));
}

result list_lights(studio_session& on, const std::string&, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto looks = looks_of(on.pack);
    if (!looks)
        return std::unexpected(looks.error());
    json out{{"file", looks_file}, {"says", json::array()}};
    if (!game->content->lighting())
        out["says"].push_back(not_asked);
    const std::string name = text_arg(args, "model");
    if (name.empty()) {
        out["with_lights"] = json::array();
        for (const auto& [entry, lamps] : looks->lamps) {
            json one{{"model", entry}, {"lights", json::array()}};
            for (const auto& lamp : lamps)
                one["lights"].push_back(lamp.id);
            out["with_lights"].push_back(std::move(one));
        }
        out["models"] = models_called(on.pack, *game, "");
        return out;
    }
    const auto model = model_named(on.pack, *game, looks->lamps, name);
    if (!model)
        return std::unexpected(model.error());
    out["model"] = model->entry;
    out["stands_for"] = model->models;
    // (As the file has them.)
    out["lights"] = json::array();
    if (looks->lamps.contains(model->entry))
        if (const auto text = text_of(on.pack, looks_file))
            if (auto lights = json_at(*text, "lamps/" + place_part(model->entry) + "/lights"))
                out["lights"] = std::move(*lights);
    out["scenes"] = scenes_with(on.pack, model->models);
    return out;
}

/// The lamp `id` of `entry`: its place in the file, by its number in the list (an id may be a
/// number too, and would be taken for one).
core::result<std::string> place_of_lamp(const supply::model_looks& looks, const std::string& entry,
                                        const std::string& id) {
    std::string have;
    if (const auto found = looks.lamps.find(entry); found != looks.lamps.end())
        for (std::size_t i = 0; i < found->second.size(); ++i) {
            if (found->second[i].id == id)
                return "lamps/" + place_part(entry) + "/lights/" + std::to_string(i);
            have += (have.empty() ? "" : ", ") + found->second[i].id;
        }
    return core::fail(core::errc::not_found,
                      "The model " + entry + " has no light named '" + id + "'. " +
                          (have.empty() ? "It has none. The command light.add adds one."
                                        : "Its lights are " + have + "."));
}

/// The keys a light may have, as light.add and light.set take them.
core::result<void> known_keys(const json& of) {
    constexpr const char* known[] = {"id",       "at",   "colour", "reach",
                                     "strength", "cone", "facing", "halo"};
    for (const auto& [key, value] : of.items())
        if (std::ranges::find(known, key) == std::end(known))
            return refuse("A light has nothing named '" + key +
                          "'. It takes id, at, colour, reach, strength, cone, facing and halo, for "
                          "example {\"at\": [0, 530, 60], \"reach\": 900}.");
    return {};
}

/// A light a script names, on a body of the model or on one that may be of it.
struct named_light {
    std::string path, id;
    bool of_model; ///< a clip's body is known; a hand-written call is on any body
};

/// The lights the pack's scripts name on bodies of the models, and in hand-written calls.
std::vector<named_light> lights_named(const project& pack, const std::vector<std::string>& models) {
    std::vector<named_light> out;
    for (const auto& path : pack.files()) {
        if (!path.ends_with(".lua"))
            continue;
        const auto text = pack.read(path);
        if (!text || !*text)
            continue;
        if (const auto timeline = read_timeline_script(**text)) {
            constexpr std::string_view folder = "scripts/studio/";
            if (!path.starts_with(folder))
                continue;
            const auto bodies =
                bodies_of_scene(pack, path.substr(folder.size(), path.size() - folder.size() - 4));
            for (const auto& [body, light] : light_clips(*timeline))
                if (std::ranges::any_of(bodies, [&](const auto& one) {
                        return one.first == body &&
                               std::ranges::find(models, one.second) != models.end();
                    }))
                    out.push_back({path, light, true});
            continue;
        }
        constexpr std::string_view call = ":light(";
        for (auto at = (*text)->find(call); at != std::string::npos;
             at = (*text)->find(call, at + 1)) {
            const auto open = (*text)->find_first_not_of(" \t\r\n", at + call.size());
            if (open == std::string::npos || ((**text)[open] != '"' && (**text)[open] != '\''))
                continue;
            if (const auto close = (*text)->find((**text)[open], open + 1);
                close != std::string::npos)
                out.push_back({path, (*text)->substr(open + 1, close - open - 1), false});
        }
    }
    return out;
}

/// The scripts of `named`, each once.
std::string scripts_of(const std::vector<named_light>& named) {
    std::vector<std::string> out;
    for (const auto& one : named)
        if (std::ranges::find(out, one.path) == out.end())
            out.push_back(one.path);
    return listed(out);
}

result change_light(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto looks = looks_of(on.pack);
    if (!looks)
        return std::unexpected(looks.error());
    const auto model = model_named(on.pack, *game, looks->lamps, args["model"].get<std::string>());
    if (!model)
        return std::unexpected(model.error());
    const std::string& entry = model->entry;
    data_edit edit(on);
    if (const auto ok = made_ready(on, *game, edit, looks_file, "{\"lamps\": {}}\n"); !ok)
        return std::unexpected(ok.error());
    std::string id = text_arg(args, "id");
    core::result<void> done{};
    if (command == "light.add") {
        const json& given = args["light"];
        if (const auto ok = known_keys(given); !ok)
            return std::unexpected(ok.error());
        const auto found = looks->lamps.find(entry);
        const std::size_t count = found == looks->lamps.end() ? 0 : found->second.size();
        const auto taken = [&](const std::string& name) {
            return count > 0 && std::ranges::any_of(found->second, [&](const auto& lamp) {
                       return lamp.id == name;
                   });
        };
        if (given.contains("id") && (!given["id"].is_string() || given["id"] == ""))
            return refuse("A light's 'id' is its name, as text, for example \"stern\".");
        id = given.value("id", std::string());
        for (std::size_t n = count + 1; id.empty(); ++n)
            if (const auto name = "lamp" + std::to_string(n); !taken(name))
                id = name;
        if (taken(id))
            return refuse("The model " + entry + " already has a light named '" + id +
                          "'. Give the new one another 'id', or change that one with light.set.");
        if (!given.contains("at"))
            return refuse("A light needs 'at', its place on the model as three numbers (right, "
                          "ahead, up), for example light={\"at\": [0, 530, 60]}.");
        // (What is not given: a warm white that reaches as far as the model is large.)
        int radius = 0;
        for (const auto& name : model->models)
            for (const auto& [mesh, size] :
                 game->content->mesh_names(name.substr(0, name.find(':'))))
                if (name.ends_with(":" + mesh))
                    radius = std::max(radius, size);
        json light{{"id", id},
                   {"at", given["at"]},
                   {"colour", {255, 236, 200}},
                   {"reach", std::clamp(radius, 100, 1000000)}};
        for (const auto& [key, value] : given.items())
            if (!value.is_null())
                light[key] = value;
        const std::string list = "lamps/" + place_part(entry) + "/lights";
        done = found == looks->lamps.end() ? edit.set(looks_file, "lamps/" + place_part(entry),
                                                      json{{"lights", json::array({light})}})
                                           : edit.set(looks_file, list + "/-", light);
        if (count == 0) {
            // (A body of a model with no lights takes a call for any light as nothing.)
            auto named = lights_named(on.pack, model->models);
            std::erase_if(named, [&](const named_light& one) { return one.id == id; });
            if (!named.empty()) {
                std::vector<std::string> names;
                for (const auto& one : named)
                    if (const auto name = "'" + one.id + "'";
                        std::ranges::find(names, name) == names.end())
                        names.push_back(name);
                edit.say("The model " + entry +
                         " had no lights, so a script could ask it for any. From now on a script "
                         "that asks it for a light it has not stops there. These scripts name "
                         "other lights than '" +
                         id + "' (" + listed(names) + "): " + scripts_of(named) +
                         ". Check whether they mean this model.");
            }
        }
        if (count + 1 > lamps_a_body_medium)
            edit.say("The model now has " + std::to_string(count + 1) +
                     " lamps. One body is lit by the " + std::to_string(lamps_a_body_medium) +
                     " strongest lamps near it at Medium and by the " +
                     std::to_string(lamps_a_body_high) + " strongest at High.");
    } else {
        const auto at = place_of_lamp(*looks, entry, id);
        if (!at)
            return std::unexpected(at.error());
        if (command == "light.set") {
            const json& values = args["values"];
            if (const auto ok = known_keys(values); !ok)
                return std::unexpected(ok.error());
            if (values.contains("id") && values["id"] != id)
                return refuse("A light's id cannot be changed, because scripts name it by that. "
                              "Remove the light and add it again under the other name.");
            for (const auto& [key, value] : values.items()) {
                if (value.is_null() && (key == "at" || key == "colour" || key == "reach"))
                    return refuse("A light must have '" + key + "', so it cannot be taken away.");
                if (done)
                    done = value.is_null() ? edit.remove(looks_file, *at + "/" + key)
                                           : edit.set(looks_file, *at + "/" + key, value);
            }
        } else {
            // (A hand-written script is searched for the call, whatever body it is made on: where
            // another model has a light of the name, that may be the one meant.)
            const bool elsewhere = std::ranges::any_of(looks->lamps, [&](const auto& one) {
                return one.first != entry && std::ranges::any_of(one.second, [&](const auto& lamp) {
                           return lamp.id == id;
                       });
            });
            auto sure = lights_named(on.pack, model->models);
            std::erase_if(sure, [&](const named_light& one) { return one.id != id; });
            std::vector<named_light> perhaps;
            if (elsewhere) {
                std::ranges::copy_if(sure, std::back_inserter(perhaps),
                                     [](const named_light& one) { return !one.of_model; });
                std::erase_if(sure, [](const named_light& one) { return !one.of_model; });
            }
            if (!sure.empty())
                return refuse("The light '" + id + "' was not removed, because " +
                              scripts_of(sure) +
                              " names it and would then not run. Take the clip or the call out "
                              "first.");
            if (!perhaps.empty())
                edit.say("These scripts name a light '" + id + "': " + scripts_of(perhaps) +
                         ". Another model has a light of that name too, so the studio cannot tell "
                         "which model they mean. Check whether they mean " +
                         entry + ", which no longer has it.");
            // (With its last light the model's entry goes too.)
            done = edit.remove(looks_file, looks->lamps.at(entry).size() == 1
                                               ? "lamps/" + place_part(entry)
                                               : *at);
        }
    }
    if (!done)
        return std::unexpected(done.error());
    say_who_has_it(edit, on.pack, *model, "A light");
    if (!game->content->lighting())
        edit.say(not_asked);
    auto out = edit.finish(command, args, *game);
    if (out) {
        (*out)["model"] = entry;
        (*out)["id"] = id;
    }
    return out;
}

// ---- the parts that shine ------------------------------------------------------------------

/// The parts of the models, by name: whether each can shine in any of them.
core::result<std::map<std::string, bool>> parts_of_models(const held_game& game,
                                                          const std::vector<std::string>& models) {
    std::map<std::string, bool> out;
    for (const auto& name : models) {
        const auto shape = shape_of(game, name);
        if (!shape)
            return std::unexpected(shape.error());
        for (const auto& part : shape->parts)
            out[part.name] = out[part.name] || !part.lamp;
    }
    return out;
}

result list_shine(studio_session& on, const std::string&, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto looks = looks_of(on.pack);
    if (!looks)
        return std::unexpected(looks.error());
    const auto model = model_named(on.pack, *game, looks->parts, args["model"].get<std::string>());
    if (!model)
        return std::unexpected(model.error());
    const auto parts = parts_of_models(*game, model->models);
    if (!parts)
        return std::unexpected(parts.error());
    const auto found = looks->parts.find(model->entry);
    json out{{"file", looks_file},
             {"model", model->entry},
             {"stands_for", model->models},
             {"parts", json::array()}};
    for (const auto& [name, shines] : *parts) {
        json one{{"part", name}};
        if (shines)
            one["shine"] = found != looks->parts.end() && found->second.contains(name)
                               ? found->second.at(name).shine
                               : 0;
        else
            one["why_not"] = "It is a lamp, which gives light itself and cannot shine.";
        out["parts"].push_back(std::move(one));
    }
    return out;
}

result set_shine(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto looks = looks_of(on.pack);
    if (!looks)
        return std::unexpected(looks.error());
    const auto model = model_named(on.pack, *game, looks->parts, args["model"].get<std::string>());
    if (!model)
        return std::unexpected(model.error());
    const auto parts = parts_of_models(*game, model->models);
    if (!parts)
        return std::unexpected(parts.error());
    const std::string part = text_arg(args, "part");
    const auto found = parts->find(part);
    if (found == parts->end() || !found->second) {
        std::vector<std::string> can;
        for (const auto& [name, shines] : *parts)
            if (shines)
                can.push_back(name);
        return refuse(
            (found == parts->end()
                 ? "The model " + model->entry + " has no part named '" + part + "'."
                 : "The part '" + part + "' of the model " + model->entry +
                       " is a lamp, which gives light itself and cannot shine.") +
            " The parts that can shine are these: " + (can.empty() ? "none" : listed(can)) + ".");
    }
    const auto& shine = args["shine"];
    if (!whole_from(shine, 0, 100))
        return refuse("'shine' must be a whole number from 0 (dull) to 100, for example 40.");
    data_edit edit(on);
    const std::string under = "parts/" + place_part(model->entry);
    const auto has = looks->parts.find(model->entry);
    core::result<void> done{};
    // (A part of a pack with no such file is dull as it is.)
    if (shine != 0 || has != looks->parts.end())
        done = made_ready(on, *game, edit, looks_file, "{\"parts\": {}}\n");
    if (done && shine != 0)
        done = edit.set(looks_file, under + "/" + place_part(part) + "/shine", shine);
    else if (done && has != looks->parts.end() && has->second.contains(part)) {
        const auto at = under + "/" + place_part(part);
        if (has->second.at(part).texture) {
            // (The part wears a texture, which stays: its shine alone goes, where it has one.)
            const auto text = text_of(on.pack, looks_file);
            if (text && json_at(*text, at + "/shine"))
                done = edit.remove(looks_file, at + "/shine");
        } else {
            // (A dull part is one the file does not name, and a model with none is not named.)
            done = edit.remove(looks_file, has->second.size() == 1 ? under : at);
        }
    }
    if (!done)
        return std::unexpected(done.error());
    say_who_has_it(edit, on.pack, *model, "The shine of a part");
    if (!game->content->lighting())
        edit.say(not_asked);
    auto out = edit.finish(command, args, *game);
    if (out) {
        (*out)["model"] = model->entry;
        (*out)["part"] = part;
    }
    return out;
}

/// The arguments of a change to looks or strengths: no saved game depends on one.
std::vector<argument> with_preview(std::vector<argument> takes) {
    takes.push_back(
        {"preview", type::flag, false, "true: only tell what would change, and change nothing"});
    return takes;
}

} // namespace

void add_light_commands(std::vector<command>& all) {
    const argument model{"model", type::text, true,
                         "the model: a mesh's name, as tug, or <set>:<mesh>, as ships:tug"};
    const argument id{"id", type::text, true, "the light's name"};
    all.push_back({"lighting.show",
                   false,
                   "how strong the pack's lighting is; with scene, the scene's, which values are "
                   "its own, and the lights its bodies have",
                   {{"scene", type::text, false, "a 3D scene's name"}},
                   show_lighting});
    all.push_back(
        {"lighting.set", true,
         "sets strengths of the pack's lighting, or of one scene's. A pack that has no lighting "
         "yet asks for it from then on",
         with_preview(
             {{"values", type::object, true,
               "sun, shade, lamps, shine, particles and shadow_edge in per cent (100 is the usual "
               "look), sun_from, and for the pack own_light; null takes one away, so that a scene "
               "has the pack's"},
              {"scene", type::text, false, "the 3D scene they are for (else the whole pack)"}}),
         set_lighting});
    all.push_back({"light.list",
                   false,
                   "the lights on a model and the scenes that have it; or, without model, every "
                   "model with lights",
                   {{"model", type::text, false, "the model, as tug or ships:tug"}},
                   list_lights});
    all.push_back(
        {"light.add", true, "puts a light on a model, in every scene that has it",
         with_preview({model,
                       {"light", type::object, true,
                        "as {\"at\": [right, ahead, up], \"colour\": [255, 236, 200], \"reach\": "
                        "900, \"strength\": 100, \"cone\": 40, \"facing\": [0, 1, 0], \"halo\": "
                        "8, \"id\": \"work\"}; only at is needed"}}),
         change_light});
    all.push_back({"light.set", true, "changes a light of a model",
                   with_preview({model,
                                 id,
                                 {"values", type::object, true,
                                  "the keys to set, as light.add has them; null takes one away"}}),
                   change_light});
    all.push_back({"light.remove", true, "takes a light off a model", with_preview({model, id}),
                   change_light});
    all.push_back({"shine.list",
                   false,
                   "the parts of a model and how much each shines",
                   {model},
                   list_shine});
    all.push_back(
        {"shine.set", true, "sets how much a part of a model catches the light",
         with_preview({model,
                       {"part", type::text, true, "the part's name, as shine.list tells it"},
                       {"shine", type::whole, true, "0 (dull) to 100"}}),
         set_shine});
}

} // namespace starspeed::studio
