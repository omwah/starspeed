#include "studio/core/looks_edit.h"

#include "games/builtin_modules.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/pack_manifest.h"
#include "studio/core/json_edit.h"
#include "studio/core/strings.h"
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

const char* const not_asked = "looks_edit.not_asked";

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
    return refuse(tr("looks_edit.because_packs_game_toml_does", {why, needed}));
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
            return refuse(tr("looks_edit.studio_did_not_change_because", {file}));
        edit.made_from(file, **there);
        return {};
    }
    if (auto ok = has_lighting_format(game, tr("looks_edit.pack_has_no_studio_did", {file})); !ok)
        return ok;
    edit.make(file, text);
    edit.say(tr("looks_edit.studio_makes_new_file", {file}));
    return {};
}

core::result<void> is_a_model(const project& pack, const held_game& game, const std::string& name) {
    if (models_called(pack, game, name).empty()) {
        std::string have;
        const auto all = models_called(pack, game, "");
        for (std::size_t i = 0; i < all.size() && i < 12; ++i)
            have += (have.empty() ? "" : ", ") + all[i];
        return core::fail(core::errc::not_found,
                          tr("looks_edit.pack_has_no_model_named",
                             {name, (all.empty() ? tr("looks_edit.ships_tug") : all.front()),
                              (have.empty() ? tr("looks_edit.none") : have),
                              (all.size() > 12 ? tr("looks_edit.more") : ".")}));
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
                    const std::string& what) {
    const auto scenes = scenes_with(pack, model.models);
    edit.say(tr("looks_edit.belongs_model_change_shows_wherever",
                {std::string(what), model.entry,
                 (scenes.empty() ? tr("looks_edit.no_scenes_set_file_has")
                                 : tr("looks_edit.these_scenes_have_body", {listed(scenes)}))}));
}

const piece_words light_words{"light", "looks_edit.a_light", ":light(", light_clips};
const piece_words emitter_words{"emitter", "looks_edit.an_emitter", ":emit(", emitter_clips};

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
    edit.say(tr("looks_edit.model_had_no_s_script",
                {model.entry, words.one, tr(words.a_one), id, listed(names), scripts_of(named)}));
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
        return refuse(tr("looks_edit.not_removed_because_would_then",
                         {std::string(words.one), id, scripts_of(sure),
                          (several ? tr("looks_edit.name") : tr("looks_edit.names"))}));
    if (!perhaps.empty())
        edit.say(tr(
            "looks_edit.these_scripts_name_another_model",
            {std::string(tr(words.a_one)), id, scripts_of(perhaps), tr(words.a_one), model.entry}));
    return {};
}

std::vector<argument> with_preview(std::vector<argument> takes) {
    takes.push_back({"preview", type::flag, false, tr("looks_edit.true_only_tell_what_would")});
    return takes;
}

} // namespace starspeed::studio
