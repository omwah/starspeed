#include "studio/core/looks_edit.h"

#include "games/builtin_modules.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/pack_manifest.h"
#include "studio/core/json_edit.h"
#include "studio/core/timeline_script.h"

#include <iterator>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

/// The scripts of `named`, each once.
std::string scripts_of(const std::vector<named_piece>& named) {
    std::vector<std::string> out;
    for (const auto& one : named)
        if (std::ranges::find(out, one.path) == out.end())
            out.push_back(one.path);
    return listed(out);
}

} // namespace

const char* const not_asked =
    "The pack does not ask for lighting, so its scenes are drawn without it. The command "
    "lighting.set values={} asks for the usual look.";

core::result<void> has_lighting_format(const held_game& game, const std::string& why) {
    std::vector<std::string_view> modules;
    for (const auto& module : games::builtin_modules())
        modules.emplace_back(module.id);
    const auto manifest = games::pack::read_manifest(*game.files, modules);
    if (!manifest)
        return std::unexpected(manifest.error());
    if (manifest->format >= games::pack::lighting_format)
        return {};
    const auto needed = std::to_string(games::pack::lighting_format);
    return refuse(why + ", because the pack's game.toml does not ask for format " + needed +
                  ", which brought lighting. Write format = " + needed +
                  " in game.toml, and run the command again. Nothing was written.");
}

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
    if (auto ok = has_lighting_format(game, "The pack has no " + file +
                                                ", and the studio did not make one");
        !ok)
        return ok;
    edit.make(file, text);
    edit.say("The studio makes the new file " + file + ".");
    return {};
}

core::result<void> is_a_model(const project& pack, const held_game& game, const std::string& name) {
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
    return {};
}

std::vector<std::string> scenes_with(const project& pack, const std::vector<std::string>& models) {
    std::vector<std::string> out;
    for (const auto& scene : scenes_with_sets(pack))
        if (std::ranges::any_of(bodies_of_scene(pack, scene), [&](const auto& body) {
                return std::ranges::find(models, body.second) != models.end();
            }))
            out.push_back(scene);
    return out;
}

void say_who_has_it(data_edit& edit, const project& pack, const chosen_model& model,
                    const char* what) {
    const auto scenes = scenes_with(pack, model.models);
    edit.say(std::string(what) + " belongs to the model " + model.entry +
             ", so the change shows wherever that model is drawn. " +
             (scenes.empty() ? "No scene's set file has a body of it."
                             : "These scenes have a body of it: " + listed(scenes) + "."));
}

const piece_words light_words{"light", "a light", ":light(", light_clips};
const piece_words emitter_words{"emitter", "an emitter", ":emit(", emitter_clips};

std::vector<named_piece> pieces_named(const project& pack, const std::vector<std::string>& models,
                                      const piece_words& words) {
    std::vector<named_piece> out;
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
            for (const auto& [body, id] : words.clips(*timeline))
                if (std::ranges::any_of(bodies, [&](const auto& one) {
                        return one.first == body &&
                               std::ranges::find(models, one.second) != models.end();
                    }))
                    out.push_back({path, id, true});
            continue;
        }
        for (auto at = (*text)->find(words.call); at != std::string::npos;
             at = (*text)->find(words.call, at + 1)) {
            const auto open = (*text)->find_first_not_of(" \t\r\n", at + words.call.size());
            if (open == std::string::npos || ((**text)[open] != '"' && (**text)[open] != '\''))
                continue;
            if (const auto close = (*text)->find((**text)[open], open + 1);
                close != std::string::npos)
                out.push_back({path, (*text)->substr(open + 1, close - open - 1), false});
        }
    }
    return out;
}

void say_first(data_edit& edit, const project& pack, const chosen_model& model,
               const std::string& id, const piece_words& words) {
    auto named = pieces_named(pack, model.models, words);
    std::erase_if(named, [&](const named_piece& one) { return one.id == id; });
    if (named.empty())
        return;
    std::vector<std::string> names;
    for (const auto& one : named)
        if (const auto name = "'" + one.id + "'"; std::ranges::find(names, name) == names.end())
            names.push_back(name);
    edit.say("The model " + model.entry + " had no " + words.one +
             "s, so a script could ask it for any. From now on a script that asks it for " +
             words.a_one + " it has not stops there. These scripts name other " + words.one +
             "s than '" + id + "' (" + listed(names) + "): " + scripts_of(named) +
             ". Check whether they mean this model.");
}

core::result<void> not_named_by_scripts(data_edit& edit, const project& pack,
                                        const chosen_model& model, const std::string& id,
                                        bool elsewhere, const piece_words& words) {
    auto sure = pieces_named(pack, model.models, words);
    std::erase_if(sure, [&](const named_piece& one) { return one.id != id; });
    std::vector<named_piece> perhaps;
    if (elsewhere) {
        std::ranges::copy_if(sure, std::back_inserter(perhaps),
                             [](const named_piece& one) { return !one.of_model; });
        std::erase_if(sure, [](const named_piece& one) { return !one.of_model; });
    }
    const bool several = std::ranges::any_of(
        sure, [&](const named_piece& one) { return one.path != sure.front().path; });
    if (!sure.empty())
        return refuse("The " + std::string(words.one) + " '" + id + "' was not removed, because " +
                      scripts_of(sure) + (several ? " name it" : " names it") +
                      " and would then not run. Take the clip or the call out first.");
    if (!perhaps.empty())
        edit.say("These scripts name " + std::string(words.a_one) + " '" + id +
                 "': " + scripts_of(perhaps) + ". Another model has " + words.a_one +
                 " of that name too, so the studio cannot tell which model they mean. Check "
                 "whether they mean " +
                 model.entry + ", which no longer has it.");
    return {};
}

std::vector<argument> with_preview(std::vector<argument> takes) {
    takes.push_back(
        {"preview", type::flag, false, "true: only tell what would change, and change nothing"});
    return takes;
}

} // namespace starspeed::studio
