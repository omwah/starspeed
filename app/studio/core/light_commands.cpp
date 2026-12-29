// The studio's commands for lighting: how strong a pack's or a scene's is (`lighting.`), the lamps
// of its models (`light.`) and which of their parts shine (`shine.`): see commands.h. What they
// write is said in docs/modding/experimental/lighting.md.

#include "games/wide/scene3d/scene3d_set.h"
#include "games/wide/supply/lighting_json.h"
#include "studio/core/data_edit.h"
#include "studio/core/json_edit.h"
#include "studio/core/looks_edit.h"
#include "studio/core/strings.h"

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

// (The last is the pack's alone: a scene has no flight.)
constexpr const char* flight_shade = "flight_shade";
constexpr const char* strengths[] = {"sun",       "shade",       "lamps",     "shine",
                                     "particles", "shadow_edge", flight_shade};

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

std::string text_arg(const json& args, const char* key) {
    return args.contains(key) ? args[key].get<std::string>() : std::string();
}

// ---- how strong it is ----------------------------------------------------------------------

/// The set file of the scene `scene`, read by the game's reader.
core::result<std::pair<std::string, s3::set_record>> scene_set(const project& pack,
                                                               const std::string& scene) {
    if (!s3::scene_name(scene))
        return refuse(tr("light.cannot_scenes_name_command_pack", {scene}));
    const auto path = s3::set_path(scene);
    const auto text = text_of(pack, path);
    if (!text)
        return std::unexpected(text.error());
    auto set = s3::read_set(*text, path);
    if (!set)
        return std::unexpected(set.error());
    return std::pair{*text, std::move(*set)};
}

/// The lamps and the emitters of a scene's bodies, each body that has any, and what the game leaves
/// out of them.
void tell_lamps(const project& pack, const supply::model_looks& looks, const std::string& scene,
                json& out) {
    std::size_t all = 0, giving = 0;
    json bodies = json::array();
    for (const auto& [id, model] : bodies_of_scene(pack, scene)) {
        const auto* const lamps = supply::look_of(looks.lamps, model);
        const auto* const emitters = supply::look_of(looks.emitters, model);
        json one{{"body", id}, {"model", model}, {"lights", json::array()}};
        if (lamps)
            for (const auto& lamp : *lamps)
                one["lights"].push_back(lamp.id);
        one["emitters"] = json::array();
        if (emitters)
            for (const auto& emitter : *emitters)
                one["emitters"].push_back(emitter.id);
        const std::size_t count = one["lights"].size();
        all += count;
        giving += one["emitters"].size();
        if (count > 0 || !one["emitters"].empty())
            bodies.push_back(std::move(one));
        if (count > lamps_a_body_medium)
            out["says"].push_back(
                tr("light.body_has_lamps_one_body",
                   {id, std::to_string(count), std::to_string(lamps_a_body_medium),
                    std::to_string(lamps_a_body_high)}));
    }
    out["bodies"] = bodies;
    if (all > lamps_a_picture)
        out["says"].push_back(tr("light.bodies_scene_have_lamps_together",
                                 {std::to_string(all), std::to_string(lamps_a_picture)}));
    if (giving > emitters_a_scene)
        out["says"].push_back(tr("light.bodies_scene_have_emitters_together",
                                 {std::to_string(giving), std::to_string(emitters_a_scene)}));
}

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
            return refuse(
                tr("light.studio_cannot_read_because",
                   {lighting_file, (read ? tr("light.no_object") : read.error().message)}));
        pack = std::move(*read);
    } else {
        out["says"].push_back(tr(not_asked));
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
        const bool strength = std::ranges::find(strengths, key) != std::end(strengths) &&
                              (key != flight_shade || scene.empty());
        if (!strength && key != "sun_from" && (key != "own_light" || !scene.empty()))
            return refuse(tr(
                "light.lighting_has_no_value_named",
                {std::string(scene.empty() ? tr("light.pack") : tr("light.scene")), key,
                 (scene.empty() ? tr("light.flight_shade_sun_from_own") : tr("light.sun_from"))}));
        if (strength && !value.is_null() && !whole_from(value, 0, 200))
            return refuse(tr("light.must_whole_number_from_0", {key}));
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
                return refuse(tr("light.own_light_pack_has_no", {name.get<std::string>()}));
    for (const auto& [key, value] : values.items())
        if (const auto ok = value.is_null() ? edit.remove(file, under + key, !scene.empty())
                                            : edit.set(file, under + key, value);
            !ok)
            return std::unexpected(ok.error());
    if (!scene.empty()) {
        // (Judged here, so that a change only told is judged too.)
        const auto now = edit.text(file);
        if (const auto read = s3::read_set(now.value_or(""), file); !read)
            return refuse(tr("light.studio_did_not_change_because", {file, read.error().message}));
        if (!game->content->lighting())
            edit.say(tr(not_asked));
    }
    return edit.finish(command, args, *game);
}

// ---- the lamps of a model ------------------------------------------------------------------

result list_lights(studio_session& on, const std::string&, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto looks = looks_of(on.pack);
    if (!looks)
        return std::unexpected(looks.error());
    json out{{"file", looks_file}, {"says", json::array()}};
    if (!game->content->lighting())
        out["says"].push_back(tr(not_asked));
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
    return core::fail(
        core::errc::not_found,
        tr("light.model_has_no_light_named",
           {entry, id,
            (have.empty() ? tr("light.has_none_command_light_add") : tr("light.lights", {have}))}));
}

/// The keys a light may have, as light.add and light.set take them.
core::result<void> known_keys(const json& of) {
    constexpr const char* known[] = {"id",       "at",   "colour", "reach",
                                     "strength", "cone", "facing", "halo"};
    for (const auto& [key, value] : of.items())
        if (std::ranges::find(known, key) == std::end(known))
            return refuse(tr("light.light_has_nothing_named_takes", {key}));
    return {};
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
            return refuse(tr("light.lights_id_name_text_stern"));
        id = given.value("id", std::string());
        for (std::size_t n = count + 1; id.empty(); ++n)
            if (const auto name = "lamp" + std::to_string(n); !taken(name))
                id = name;
        if (taken(id))
            return refuse(tr("light.model_already_has_light_named", {entry, id}));
        if (!given.contains("at"))
            return refuse(tr("light.light_needs_place_on_model"));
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
        if (count == 0)
            say_first(edit, on.pack, *model, id, light_words);
        if (count + 1 > lamps_a_body_medium)
            edit.say(tr("light.model_now_has_lamps_one",
                        {std::to_string(count + 1), std::to_string(lamps_a_body_medium),
                         std::to_string(lamps_a_body_high)}));
    } else {
        const auto at = place_of_lamp(*looks, entry, id);
        if (!at)
            return std::unexpected(at.error());
        if (command == "light.set") {
            const json& values = args["values"];
            if (const auto ok = known_keys(values); !ok)
                return std::unexpected(ok.error());
            if (values.contains("id") && values["id"] != id)
                return refuse(tr("light.lights_id_cannot_changed_because"));
            for (const auto& [key, value] : values.items()) {
                if (value.is_null() && (key == "at" || key == "colour" || key == "reach"))
                    return refuse(tr("light.light_must_have_cannot_taken", {key}));
                if (done)
                    done = value.is_null() ? edit.remove(looks_file, *at + "/" + key)
                                           : edit.set(looks_file, *at + "/" + key, value);
            }
        } else {
            const bool elsewhere = std::ranges::any_of(looks->lamps, [&](const auto& one) {
                return one.first != entry && std::ranges::any_of(one.second, [&](const auto& lamp) {
                           return lamp.id == id;
                       });
            });
            if (const auto ok =
                    not_named_by_scripts(edit, on.pack, *model, id, elsewhere, light_words);
                !ok)
                return std::unexpected(ok.error());
            // (With its last light the model's entry goes too.)
            done = edit.remove(looks_file, looks->lamps.at(entry).size() == 1
                                               ? "lamps/" + place_part(entry)
                                               : *at);
        }
    }
    if (!done)
        return std::unexpected(done.error());
    say_who_has_it(edit, on.pack, *model, tr("light.light"));
    if (!game->content->lighting())
        edit.say(tr(not_asked));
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
            one["why_not"] = tr("light.lamp_which_gives_light_itself");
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
        return refuse(tr("light.parts_can_shine_these",
                         {(found == parts->end()
                               ? tr("light.model_has_no_part_named", {model->entry, part})
                               : tr("light.part_model_lamp_which_gives", {part, model->entry})),
                          (can.empty() ? tr("light.none") : listed(can))}));
    }
    const auto& shine = args["shine"];
    if (!whole_from(shine, 0, 100))
        return refuse(tr("light.shine_must_whole_number_from"));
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
        if (const auto& look = has->second.at(part); look.texture || look.glass > 0) {
            // (The part wears a texture or is glass, which stays: its shine alone goes, where it
            // has one.)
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
    say_who_has_it(edit, on.pack, *model, tr("light.shine_part"));
    if (!game->content->lighting())
        edit.say(tr(not_asked));
    auto out = edit.finish(command, args, *game);
    if (out) {
        (*out)["model"] = model->entry;
        (*out)["part"] = part;
    }
    return out;
}

} // namespace

void add_light_commands(std::vector<command>& all) {
    const argument model{"model", type::text, true, tr("light.model_meshs_name_tug_set")};
    const argument id{"id", type::text, true, tr("light.lights_name")};
    all.push_back({"lighting.show",
                   false,
                   tr("light.how_strong_packs_lighting_scene"),
                   {{"scene", type::text, false, tr("light.3d_scenes_name")}},
                   show_lighting});
    all.push_back(
        {"lighting.set", true, tr("light.sets_strengths_packs_lighting_one"),
         with_preview({{"values", type::object, true, tr("light.sun_shade_lamps_shine_particles")},
                       {"scene", type::text, false, tr("light.3d_scene_they_else_whole")}}),
         set_lighting});
    all.push_back({"light.list",
                   false,
                   tr("light.lights_on_model_scenes_have"),
                   {{"model", type::text, false, tr("light.model_tug_ships_tug")}},
                   list_lights});
    all.push_back(
        {"light.add", true, tr("light.puts_light_on_model_every"),
         with_preview(
             {model, {"light", type::object, true, tr("light.right_ahead_up_colour_255")}}),
         change_light});
    all.push_back(
        {"light.set", true, tr("light.changes_light_model"),
         with_preview(
             {model, id, {"values", type::object, true, tr("light.keys_set_light_add_has")}}),
         change_light});
    all.push_back({"light.remove", true, tr("light.takes_light_off_model"),
                   with_preview({model, id}), change_light});
    all.push_back(
        {"shine.list", false, tr("light.parts_model_how_much_each"), {model}, list_shine});
    all.push_back(
        {"shine.set", true, tr("light.sets_how_much_part_model"),
         with_preview({model,
                       {"part", type::text, true, tr("light.parts_name_shine_list_tells")},
                       {"shine", type::whole, true, tr("light.0_dull_100")}}),
         set_shine});
}

} // namespace starspeed::studio
