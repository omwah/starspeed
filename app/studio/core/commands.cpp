#include "studio/core/commands.h"

#include "games/builtin_modules.h"
#include "games/wide/pack/pack_manifest.h"
#include "games/wide/room/room_set.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "pack/pack_tool.h"
#include "studio/core/command_table.h"
#include "studio/core/held_game.h"
#include "studio/core/json_edit.h"
#include "studio/core/looks.h"
#include "studio/core/ownership.h"
#include "studio/core/pack_lists.h"
#include "studio/core/preview.h"
#include "studio/core/scratch.h"
#include "studio/core/sounds.h"
#include "studio/core/strings.h"
#include "studio/core/talk.h"
#include "studio/core/talk_commands.h"
#include "studio/core/timeline_script.h"
#include "studio/core/video_jobs.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <map>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace starspeed::studio {

namespace fs = std::filesystem;
namespace s3 = games::scene3d;
using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

/// Where the studio keeps the scripts it makes, and the script that takes them all.
constexpr std::string_view own_scripts = "scripts/studio/";
/// How long a shot of a new copy is held, when none is said: 3 seconds of the game's clock.
constexpr std::int64_t shot_ticks = 210;
/// The most ticks a preview is played to.
constexpr std::int64_t most_ticks = 360000;

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

std::unexpected<core::error> missing(std::string why) {
    return core::fail(core::errc::not_found, std::move(why));
}

fs::path path_of(std::string_view text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

std::string utf8(const fs::path& path) {
    const auto text = path.generic_u8string();
    return {text.begin(), text.end()};
}

// ---- what the pack holds -------------------------------------------------------------------

} // namespace

core::result<std::string> text_of(const project& pack, const std::string& path) {
    auto text = pack.read(path);
    if (!text)
        return std::unexpected(text.error());
    if (!*text)
        return missing(tr("commands.pack_has_no_file_named", {path}));
    return std::move(**text);
}

namespace {

/// The manifest of the pack.
core::result<games::pack::pack_manifest> manifest_of(const project& pack) {
    const auto text = text_of(pack, "game.toml");
    if (!text)
        return std::unexpected(text.error());
    std::vector<std::string_view> modules;
    for (const auto& module : games::builtin_modules())
        modules.emplace_back(module.id);
    return games::pack::read_pack_manifest(*text, modules);
}

/// A 3D scene a script of the pack registers.
struct definition {
    std::string script;
    script_owner owner = script_owner::hand;
};

bool name_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

/// The scenes the pack's scripts register, by the calls `scene3d("name"` in them (a name made
/// while the script runs is not found).
core::result<std::map<std::string, definition>> definitions(const project& pack) {
    std::map<std::string, definition> out;
    for (const auto& path : pack.files()) {
        if (!path.ends_with(".lua"))
            continue;
        const auto text = text_of(pack, path);
        if (!text)
            return std::unexpected(text.error());
        constexpr std::string_view call = "scene3d(";
        for (auto at = text->find(call); at != std::string::npos; at = text->find(call, at + 1)) {
            if (at > 0 && name_char((*text)[at - 1]))
                continue; // (play_scene3d and the like)
            const auto line = text->rfind('\n', at);
            const auto from = line == std::string::npos ? 0 : line + 1;
            if (text->substr(from, at - from).find("--") != std::string::npos)
                continue; // (in a comment)
            auto open = at + call.size();
            while (open < text->size() && std::isspace(static_cast<unsigned char>((*text)[open])))
                ++open;
            if (open >= text->size() || ((*text)[open] != '"' && (*text)[open] != '\''))
                continue;
            const auto close = text->find((*text)[open], open + 1);
            if (close == std::string::npos)
                continue;
            const std::string name = text->substr(open + 1, close - open - 1);
            if (s3::scene_name(name))
                out.emplace(name, definition{path, owner_of(*text)});
        }
    }
    return out;
}

/// The names of the files `<folder><name><ending>` of the pack.
std::vector<std::string> names_in(const project& pack, std::string_view folder,
                                  std::string_view ending) {
    std::vector<std::string> out;
    for (const auto& path : pack.files())
        if (path.starts_with(folder) && path.ends_with(ending) &&
            path.find('/', folder.size()) == std::string::npos)
            out.push_back(path.substr(folder.size(), path.size() - folder.size() - ending.size()));
    return out;
}

/// The path of the set file of the scene or the room `name`.
core::result<std::string> set_of(const std::string& name, bool room) {
    if (!s3::scene_name(name))
        return refuse(tr("commands.cannot_used_name_name_has", {name}));
    return room ? games::room::set_path(name) : s3::set_path(name);
}

json problems_of(const std::vector<tools::pack::problem>& found) {
    json out = json::array();
    for (const auto& p : found)
        out.push_back(tools::pack::format(p));
    return out;
}

// ---- changes -------------------------------------------------------------------------------

/// The names a set file gives its bodies, cameras, cockpits and paths.
std::vector<std::string> names_of_set(const s3::set_record& set) {
    std::vector<std::string> out;
    for (const auto& one : set.bodies)
        out.push_back(one.id);
    for (const auto& one : set.cameras)
        out.push_back(one.id);
    for (const auto& one : set.cockpits)
        out.push_back(one.id);
    for (const auto& [name, points] : set.paths)
        out.push_back(name);
    return out;
}

/// Refuses a change of a set that gives a body a model without a light or an emitter the scene's
/// timeline names: the scene would stop at that clip, or play it as nothing where the model has
/// none at all.
core::result<void> keeps_pieces(const project& pack, const s3::set_record& was,
                                const s3::set_record& is, const std::string& path,
                                const std::string& script) {
    const auto timeline = read_timeline_script(script);
    const auto looks = looks_of(pack);
    if (!timeline || !looks)
        return {};
    const auto model_in = [](const s3::set_record& set, const std::string& id) {
        const auto found =
            std::ranges::find_if(set.bodies, [&](const auto& b) { return b.id == id; });
        return found == set.bodies.end() ? std::string() : found->set + ":" + found->entry;
    };
    const auto kept = [&](const auto& pieces, const auto& clips, const std::string& one,
                          const std::string& command) -> core::result<void> {
        const auto has = [&](const std::string& model, const std::string& id) {
            const auto* const all = games::supply::look_of(pieces, model);
            return all && std::ranges::any_of(*all, [&](const auto& p) { return p.id == id; });
        };
        for (const auto& [body, id] : clips) {
            const auto before = model_in(was, body), after = model_in(is, body);
            if (before != after && !after.empty() && has(before, id) && !has(after, id))
                return refuse(tr("commands.body_not_given_model_because",
                                 {body, after, path, one, id,
                                  (one == "light" ? tr("commands.light") : tr("commands.emitter")),
                                  command}));
        }
        return {};
    };
    if (auto ok = kept(looks->lamps, light_clips(*timeline), "light", "light.add"); !ok)
        return ok;
    return kept(looks->emitters, emitter_clips(*timeline), "emitter", "emitter.add");
}

/// Refused where the set file `file` loses a name that the script of its scene gives, as `change`
/// leaves that script: it would then not run. (A file the reader does not take is judged when
/// held.)
core::result<void> keeps_names(const project& pack, const file_change& file, const step& change) {
    const std::string& path = file.path;
    const std::string& after = *file.after;
    constexpr std::string_view folder = "scenes/3d/", ending = ".json";
    if (!path.starts_with(folder) || !path.ends_with(ending))
        return {};
    const auto before = pack.read(path);
    if (!before)
        return std::unexpected(before.error());
    if (!*before)
        return {};
    const auto was = s3::read_set(**before, path), is = s3::read_set(after, path);
    if (!was || !is)
        return {};
    const auto scripts = definitions(pack);
    if (!scripts)
        return std::unexpected(scripts.error());
    const auto found =
        scripts->find(path.substr(folder.size(), path.size() - folder.size() - ending.size()));
    if (found == scripts->end())
        return {};
    auto script = text_of(pack, found->second.script);
    if (!script)
        return std::unexpected(script.error());
    for (const auto& other : change.changes)
        if (other.path == found->second.script && other.after)
            script = *other.after;
    const auto kept = names_of_set(*is);
    for (const auto& name : names_of_set(*was))
        if (std::ranges::find(kept, name) == kept.end() &&
            (script->find("\"" + name + "\"") != std::string::npos ||
             script->find("'" + name + "'") != std::string::npos))
            return refuse(
                tr("commands.not_removed_because_names_would", {name, found->second.script}));
    return keeps_pieces(pack, *was, *is, found->second.script, *script);
}

} // namespace

result hold_step(studio_session& on, step change, const project::texts_before& made_from) {
    for (auto& file : change.changes) {
        auto before = on.pack.read(file.path);
        if (!before)
            return std::unexpected(before.error());
        file.before = std::move(*before);
    }
    auto lists = ledgers_after(on.pack, change.changes);
    if (!lists)
        return std::unexpected(lists.error());
    std::ranges::move(lists->ledgers, std::back_inserter(change.changes));
    json changed = json::array();
    for (const auto& file : change.changes)
        if (file.before != file.after)
            changed.push_back(file.path);
    if (auto ok = on.pack.stage(std::move(change), made_from); !ok)
        return std::unexpected(ok.error());
    json out{{"changed", changed}};
    if (!lists->says.empty())
        out["says"] = lists->says;
    return out;
}

result hold(studio_session& on, const std::string& command,
            std::vector<std::pair<std::string, std::string>> after,
            const project::texts_before& made_from) {
    step change{command, on.author, {}};
    for (auto& [path, text] : after)
        change.changes.push_back({path, std::nullopt, std::move(text)});
    for (const auto& file : change.changes)
        if (auto ok = keeps_names(on.pack, file, change); !ok)
            return std::unexpected(ok.error());
    return hold_step(on, std::move(change), made_from);
}

namespace {

/// The place in a set file of the body or camera `id` (empty: the set has none).
core::result<std::string> member_of(std::string_view text, const std::string& list,
                                    const std::string& id) {
    const std::string at = list + "/" + id;
    const auto found = json_at(text, at);
    if (found)
        return at;
    if (found.error().code != core::errc::not_found)
        return std::unexpected(found.error());
    return std::string();
}

/// `values` laid over the body or camera `id` of the scene `scene`; a value of null takes its key
/// away. One the set has not is added.
result change_member(studio_session& on, const std::string& command, const std::string& scene,
                     const std::string& list, const std::string& id, const json& values) {
    const auto path = set_of(scene, false);
    if (!path)
        return std::unexpected(path.error());
    auto text = text_of(on.pack, *path);
    if (!text)
        return std::unexpected(text.error());
    if (!s3::scene_name(id))
        return refuse(tr("commands.cannot_used_name_among_scenes", {id, list}));
    const auto at = member_of(*text, list, id);
    if (!at)
        return std::unexpected(at.error());
    if (at->empty()) {
        json added = json::object();
        if (list == "bodies")
            added["id"] = id;
        for (const auto& [key, value] : values.items())
            if (!value.is_null())
                added[key] = value;
        // (The list itself is made if the set has none.)
        if (!json_at(*text, list)) {
            auto made = json_set(*text, list, list == "bodies" ? json::array() : json::object());
            if (!made)
                return std::unexpected(made.error());
            text = std::move(*made);
        }
        auto made = json_set(*text, list + "/" + (list == "bodies" ? std::string("-") : id), added);
        if (!made)
            return std::unexpected(made.error());
        text = std::move(*made);
    } else {
        for (const auto& [key, value] : values.items()) {
            if (key == "id" || key.find('/') != std::string::npos)
                return refuse(tr("commands.cannot_changed_command_remove_member", {key}));
            const std::string place = *at + "/" + key;
            if (value.is_null() && !json_at(*text, place))
                continue;
            auto made = value.is_null() ? json_remove(*text, place) : json_set(*text, place, value);
            if (!made)
                return std::unexpected(made.error());
            text = std::move(*made);
        }
    }
    return hold(on, command, {{*path, std::move(*text)}});
}

result remove_member(studio_session& on, const std::string& command, const std::string& scene,
                     const std::string& list, const std::string& id) {
    const auto path = set_of(scene, false);
    if (!path)
        return std::unexpected(path.error());
    const auto text = text_of(on.pack, *path);
    if (!text)
        return std::unexpected(text.error());
    const auto at = member_of(*text, list, id);
    if (!at)
        return std::unexpected(at.error());
    if (at->empty())
        return missing(tr("commands.scene_has_no_among_command", {scene, id, list}));
    auto made = json_remove(*text, *at);
    if (!made)
        return std::unexpected(made.error());
    return hold(on, command, {{*path, std::move(*made)}});
}

// ---- the studio's own scenes ---------------------------------------------------------------

/// One shot of a studio scene: a camera of its set, held for some ticks.
struct shot {
    std::string camera;
    std::int64_t ticks = shot_ticks;
};

std::string scene_script(const std::string& name, const std::vector<shot>& shots) {
    std::string body = "local shots = {\n";
    for (const auto& one : shots)
        body +=
            "  { camera = \"" + one.camera + "\", ticks = " + std::to_string(one.ticks) + " },\n";
    body += "}\n\n"
            "starspeed.scene3d(\"" +
            name +
            "\", { skip = \"escape\" }, function(s)\n"
            "  for _, shot in ipairs(shots) do\n"
            "    s.view(s.camera(shot.camera))\n"
            "    s.wait(shot.ticks)\n"
            "  end\n"
            "end)\n";
    return owned_script(body);
}

/// The shots of a script `scene_script` wrote.
std::vector<shot> shots_of(std::string_view script) {
    std::vector<shot> out;
    constexpr std::string_view start = "  { camera = \"", middle = "\", ticks = ";
    for (auto at = script.find(start); at != std::string_view::npos;
         at = script.find(start, at + 1)) {
        const auto from = at + start.size();
        const auto to = script.find(middle, from);
        if (to == std::string_view::npos)
            break;
        shot one{std::string(script.substr(from, to - from)), 0};
        for (auto i = to + middle.size();
             i < script.size() && std::isdigit(static_cast<unsigned char>(script[i])); ++i)
            one.ticks = one.ticks * 10 + (script[i] - '0');
        out.push_back(std::move(one));
    }
    return out;
}

result copy_scene(studio_session& on, const std::string& command, const std::string& from,
                  const std::string& to, std::int64_t ticks) {
    const auto source = set_of(from, false), target = set_of(to, false);
    if (!source || !target)
        return std::unexpected(!source ? source.error() : target.error());
    if (to.starts_with("room_"))
        return refuse(tr("commands.cannot_new_scenes_name_because", {to}));
    const std::string script = std::string(own_scripts) + to + ".lua";
    const auto scripts = definitions(on.pack);
    if (!scripts)
        return std::unexpected(scripts.error());
    for (const auto& path : {*target, script}) {
        const auto there = on.pack.read(path);
        if (!there)
            return std::unexpected(there.error());
        if (*there)
            return refuse(tr("commands.pack_already_has_file_named", {path}));
    }
    if (scripts->contains(to))
        return refuse(tr("commands.script_already_registers_scene_named", {to}));
    const auto text = text_of(on.pack, *source);
    if (!text)
        return std::unexpected(text.error());
    const auto set = s3::read_set(*text, *source);
    if (!set)
        return std::unexpected(set.error());
    std::vector<shot> shots;
    for (const auto& camera : set->cameras)
        shots.push_back({camera.id, ticks});

    auto done = hold(on, command, {{*target, *text}, {script, scene_script(to, shots)}});
    if (!done)
        return done;
    (*done)["note"] = tr("commands.set_file_copied_movements_hand");
    return done;
}

result shots_command(studio_session& on, const std::string& command, const std::string& scene,
                     const json* wanted) {
    if (!s3::scene_name(scene))
        return refuse(tr("commands.cannot_scenes_name_command_pack", {scene}));
    const std::string script = std::string(own_scripts) + scene + ".lua";
    const auto text = text_of(on.pack, script);
    if (!text || owner_of(*text) != script_owner::studio)
        return refuse(tr("commands.studio_cannot_change_shots_because", {scene, script}));
    // (The studio writes timelines and rooms into the same folder: a shots script is one that
    // writing its own shots again gives back.)
    std::string plain = *text;
    std::erase(plain, '\r');
    if (scene_script(scene, shots_of(plain)) != plain)
        return refuse(tr("commands.studio_cannot_change_shots_because_not", {scene, script}));
    if (!wanted) {
        json out = json::array();
        for (const auto& one : shots_of(*text))
            out.push_back({{"camera", one.camera}, {"ticks", one.ticks}});
        return json{{"shots", out}};
    }
    const auto path = set_of(scene, false);
    const auto set_text = text_of(on.pack, *path);
    if (!set_text)
        return std::unexpected(set_text.error());
    const auto set = s3::read_set(*set_text, *path);
    if (!set)
        return std::unexpected(set.error());
    std::vector<shot> shots;
    for (const auto& one : *wanted) {
        if (!one.is_object() || !one.contains("camera") || !one["camera"].is_string() ||
            (one.contains("ticks") && !one["ticks"].is_number_integer()) ||
            one.size() > (one.contains("ticks") ? 2u : 1u))
            return refuse(tr("commands.each_shot_must_object_camera"));
        shot made{one["camera"].get<std::string>(), one.value("ticks", shot_ticks)};
        if (std::ranges::none_of(set->cameras, [&](const auto& c) { return c.id == made.camera; }))
            return refuse(tr("commands.set_has_no_camera_named", {scene, made.camera}));
        if (made.ticks < 1 || made.ticks > most_ticks)
            return refuse(
                tr("commands.shots_ticks_must_whole_number", {std::to_string(most_ticks)}));
        shots.push_back(std::move(made));
    }
    return hold(on, command, {{script, scene_script(scene, shots)}});
}

// ---- looking -------------------------------------------------------------------------------

result info(const project& pack) {
    const auto manifest = manifest_of(pack);
    if (!manifest)
        return std::unexpected(manifest.error());
    const auto dir = pack.dir().generic_u8string();
    return json{{"id", manifest->id},
                {"name", manifest->name},
                {"dir", std::string(dir.begin(), dir.end())},
                {"script", manifest->script},
                {"unsaved", pack.unsaved()}};
}

result list(const project& pack, const std::string& kind) {
    struct folder {
        std::string_view kind, dir, ending;
    };
    constexpr folder folders[] = {
        {"rooms", "rooms/", ".json"},           {"conversations", "dialog/", ".json"},
        {"encounters", "encounters/", ".json"}, {"bodies", "bodies/", ".json"},
        {"scenes2d", "scenes/2d/", ".json"},    {"layouts", "layouts/", ".json"},
        {"scripts", "scripts/", ".lua"},        {"models", "models/", ".glb"},
        {"pictures", "pictures/", ".png"},      {"sprites", "sprites/", ".json"}};
    json out = json::object();
    bool known = kind.empty();
    if (kind.empty() || kind == "scenes") {
        known = true;
        const auto scripts = definitions(pack);
        if (!scripts)
            return std::unexpected(scripts.error());
        std::map<std::string, json> scenes;
        for (const auto& name : names_in(pack, "scenes/3d/", ".json"))
            scenes[name] = json{{"name", name}, {"set", "scenes/3d/" + name + ".json"}};
        for (const auto& [name, made] : *scripts) {
            json& one = scenes[name];
            one["name"] = name;
            one["script"] = made.script;
            one["script_is"] = owner_words(made.owner);
        }
        out["scenes"] = json::array();
        for (auto& [name, one] : scenes)
            out["scenes"].push_back(std::move(one));
    }
    for (const auto& f : folders)
        if (kind.empty() || kind == f.kind) {
            known = true;
            out[std::string(f.kind)] = names_in(pack, f.dir, f.ending);
        }
    if (!known)
        return refuse(tr("commands.there_no_kind_named_kinds", {kind}));
    return out;
}

result show(const project& pack, const std::string& name, bool room) {
    const auto path = set_of(name, room);
    if (!path)
        return std::unexpected(path.error());
    const auto text = text_of(pack, *path);
    if (!text)
        return std::unexpected(text.error());
    const auto set = parse_json(*text);
    if (!set)
        return refuse(*path + ": " + set.error().message);
    json out{{"file", *path}, {"set", *set}};
    if (!room) {
        const auto scripts = definitions(pack);
        if (!scripts)
            return std::unexpected(scripts.error());
        if (const auto found = scripts->find(name); found != scripts->end()) {
            out["script"] = found->second.script;
            out["script_is"] = owner_words(found->second.owner);
        }
    }
    return out;
}

result check(const project& pack) {
    if (!pack.unsaved())
        return json{{"problems", problems_of(tools::pack::check_pack(pack.dir()))}};
    const scratch room(pack.dir());
    if (!room.made())
        return std::unexpected(room.made().error());
    const fs::path to = room.dir() / "pack";
    if (auto ok = pack.copy_to(to, project::copied::to_be_read); !ok)
        return std::unexpected(ok.error());
    return json{{"problems", problems_of(tools::pack::check_pack(to))}};
}

// ---- previews ------------------------------------------------------------------------------

core::result<preview_of> what_to_play(const json& args) {
    preview_of out;
    if (args.contains("scene") + args.contains("room") + args.contains("encounter") != 1)
        return refuse(tr("commands.give_one_scene_room_encounter"));
    out.room = args.contains("room");
    out.encounter = args.contains("encounter");
    out.name = args[out.encounter ? "encounter" : out.room ? "room" : "scene"].get<std::string>();
    if (!s3::scene_name(out.name))
        return refuse(tr("commands.cannot_name_scene_room_command", {out.name}));
    if (args.contains("args"))
        out.args = args["args"].dump();
    if (args.contains("answers"))
        for (const auto& one : args["answers"]) {
            if (!one.is_number_integer())
                return refuse(tr("commands.answers_must_list_whole_numbers"));
            out.answers.push_back(one.get<int>());
        }
    return out;
}

core::result<void> video_size_is_known(const std::string& size) {
    if (size == "720p" || size == "1080p" || size == "1440p" || size == "4k")
        return {};
    return core::fail(core::errc::invalid, tr("commands.not_size_sizes_720p_1080p", {size}));
}

/// Takes `lights` of the arguments, which is for a 3D scene.
core::result<void> take_lights(const json& args, preview_of& what) {
    if (!args.contains("lights"))
        return {};
    what.lights = args["lights"].get<std::string>();
    if (what.lights != "off" && what.lights != "medium" && what.lights != "high" &&
        what.lights != "no-card")
        return refuse(tr("commands.not_way_draw_lighting_ways", {what.lights}));
    if (what.room || what.encounter)
        return refuse(tr("commands.lighting_pictures_3d_scene_only"));
    return {};
}

result draw(studio_session& on, const json& args) {
    if (args.contains("encounter") && args.contains("view") && !args.contains("scene") &&
        !args.contains("room"))
        return draw_encounter_view(on, args);
    for (const char* key : {"view", "of", "eye", "aim", "select"})
        if (args.contains(key))
            return refuse(tr("commands.view_encounter_give_encounter_view", {std::string(key)}));
    auto what = what_to_play(args);
    if (what)
        if (auto ok = take_lights(args, *what); !ok)
            return std::unexpected(ok.error());
    if (!what)
        return std::unexpected(what.error());
    std::vector<std::int64_t> ticks;
    const json& given = args.contains("tick") ? args["tick"] : json(what->encounter ? 140 : 0);
    for (const auto& one : given.is_array() ? given : json::array({given})) {
        if (!one.is_number_integer() || one.get<std::int64_t>() < 0 ||
            one.get<std::int64_t>() > most_ticks)
            return refuse(tr("commands.tick_must_whole_number_from", {std::to_string(most_ticks)}));
        ticks.push_back(one.get<std::int64_t>());
    }
    // (Lighting is drawn at a size only.)
    const std::string size = args.contains("size")  ? args["size"].get<std::string>()
                             : what->lights.empty() ? ""
                                                    : "1080p";
    if (!size.empty() && (what->room || what->encounter))
        return refuse(tr("commands.size_pictures_3d_scene_only"));
    if (args.contains("size"))
        if (auto ok = video_size_is_known(size); !ok)
            return std::unexpected(ok.error());
    if (ticks.empty() || ticks.size() > 64)
        return refuse(tr("commands.give_from_1_64_ticks"));
    const fs::path out = path_of(args["out"].get<std::string>());
    std::vector<std::pair<std::int64_t, fs::path>> pictures;
    json written = json::array();
    for (const auto tick : ticks) {
        fs::path file = out;
        if (ticks.size() > 1)
            file.replace_filename(path_of(utf8(out.stem()) + "_" + std::to_string(tick) + ".png"));
        if (auto ok = may_draw(on.pack, file); !ok)
            return std::unexpected(ok.error());
        written.push_back(utf8(file));
        pictures.emplace_back(tick, std::move(file));
    }
    const auto by = render(on.pack, on.game, *what, pictures, size);
    if (!by)
        return std::unexpected(by.error());
    json done{{"pictures", written}};
    if (!by->empty())
        done["drawn_by"] = *by;
    if (what->lights.empty())
        return done;
    const auto asks = on.pack.read(lighting_file);
    if (asks && !*asks)
        done["says"].push_back(tr("commands.pack_does_not_ask_lighting"));
    else if ((what->lights == "medium" || what->lights == "high") &&
             !by->starts_with("the graphics card"))
        done["says"].push_back(tr("commands.picture_drawn_without_graphics_card", {what->lights}));
    return done;
}

/// The video `args` ask for, made ready.
core::result<std::unique_ptr<video_job>> video_asked(studio_session& on, const json& args) {
    auto what = what_to_play(args);
    if (!what)
        return std::unexpected(what.error());
    if (auto ok = take_lights(args, *what); !ok)
        return std::unexpected(ok.error());
    const std::string size = args.contains("size") ? args["size"].get<std::string>() : "1080p";
    if (auto ok = video_size_is_known(size); !ok)
        return std::unexpected(ok.error());
    const std::int64_t fps = args.contains("fps") ? args["fps"].get<std::int64_t>() : 60;
    if (fps != 30 && fps != 60)
        return core::fail(core::errc::invalid, tr("commands.video_has_30_60_frames"));
    const fs::path out = path_of(args["out"].get<std::string>());
    const auto ending = utf8(out.extension());
    if (ending != ".mp4" && ending != ".mkv" && ending != ".mov")
        return core::fail(core::errc::invalid, tr("commands.videos_file_must_end_mp4"));
    return video_job::prepare(on.pack, on.game, *what, size, static_cast<int>(fps), out);
}

result film(studio_session& on, const json& args) {
    auto job = video_asked(on, args);
    if (!job)
        return std::unexpected(job.error());
    const auto said = (*job)->run();
    if (!said)
        return std::unexpected(said.error());
    return json{{"video", utf8(path_of(args["out"].get<std::string>()))}, {"says", *said}};
}

json told(int number, const video_progress& one) {
    json out{{"job", number}, {"video", utf8(one.out)}, {"state", one.state}};
    if (one.state == "making")
        out["seconds"] = one.seconds;
    else if (!one.says.empty())
        out["says"] = one.says;
    return out;
}

result film_start(studio_session& on, const json& args) {
    if (!on.stays)
        return refuse(tr("commands.scene_video_start_studio_stays"));
    auto job = video_asked(on, args);
    if (!job)
        return std::unexpected(job.error());
    if (!on.videos)
        on.videos = std::make_shared<video_jobs>();
    const auto out = path_of(args["out"].get<std::string>());
    const auto number = on.videos->start(std::move(*job), out);
    if (!number)
        return std::unexpected(number.error());
    return told(*number, *on.videos->progress(*number));
}

result film_of(studio_session& on, const json& args, bool stop) {
    const auto number = static_cast<int>(args["job"].get<std::int64_t>());
    if (!on.videos)
        on.videos = std::make_shared<video_jobs>();
    const auto one = stop ? on.videos->stop(number) : on.videos->progress(number);
    if (!one)
        return std::unexpected(one.error());
    return told(number, *one);
}

result log_of(studio_session& on, const json& args) {
    const auto what = what_to_play(args);
    if (!what)
        return std::unexpected(what.error());
    const auto lines = timeline(on.pack, on.game, *what, most_ticks);
    if (!lines)
        return std::unexpected(lines.error());
    return json{{"lines", *lines}};
}

json names_of(const step& s) {
    json files = json::array();
    for (const auto& file : s.changes)
        files.push_back(file.path);
    return json{{"command", s.command}, {"author", s.author}, {"files", files}};
}

// ---- the table -----------------------------------------------------------------------------

std::string text_arg(const json& args, const char* key) {
    return args.contains(key) ? args[key].get<std::string>() : std::string();
}

/// A change at a place of any set file.
result edit_set(studio_session& on, const std::string& name, const json& args, const json* value) {
    const std::string file = text_arg(args, "file");
    // (A conversation is two files that must agree: only its own commands write them.)
    if (talk::is_talk_file(file))
        return core::fail(core::errc::invalid,
                          tr("commands.part_conversation_which_command_does", {file}));
    if (file == cues_file)
        return core::fail(core::errc::invalid,
                          tr("commands.says_what_sounds_which_command", {file}));
    // (A data file's own commands say what a change does to saved games.)
    if (is_data_file(file))
        return core::fail(core::errc::invalid, tr("commands.data_file_which_command_does", {file}));
    const auto text = text_of(on.pack, file);
    if (!text)
        return std::unexpected(text.error());
    auto made = value ? json_set(*text, text_arg(args, "at"), *value)
                      : json_remove(*text, text_arg(args, "at"));
    if (!made)
        return std::unexpected(made.error());
    return hold(on, name, {{file, std::move(*made)}});
}

const std::vector<command>& commands() {
    static const argument scene{"scene", type::text, true, tr("commands.3d_scenes_name")};
    static const argument id{"id", type::text, true, tr("commands.bodys_cameras_name")};
    static const argument values{"values", type::object, true,
                                 tr("commands.keys_set_set_file_has")};
    static const argument file{"file", type::text, true, tr("commands.set_file_path_pack")};
    static const argument at{"at", type::text, true, tr("commands.place_bodies_tug_keys_list")};
    static const std::vector<argument> play{
        {"scene", type::text, false, tr("commands.3d_scenes_name_2")},
        {"room", type::text, false, tr("commands.rooms")},
        {"args", type::object, false, tr("commands.what_script_given")},
        {"answers", type::list, false, tr("commands.answers_taken_choices")}};
    static const std::vector<command> all = [] {
        std::vector<argument> drawn = play;
        drawn.push_back(
            {"encounter", type::text, false, tr("commands.encounters_name_cockpit_game_draws")});
        drawn.push_back(
            {"view", type::text, false, tr("commands.encounter_only_ships_where_they")});
        drawn.push_back({"of", type::text, false, tr("commands.editing_box_where_composed_view")});
        drawn.push_back({"eye", type::list, false, tr("commands.free_where_looks_from_across")});
        drawn.push_back({"aim", type::list, false, tr("commands.free_what_looks_players_ship")});
        drawn.push_back(
            {"select", type::text, false, tr("commands.editing_box_ship_chosen_player")});
        drawn.push_back({"tick", type::any, false, tr("commands.tick_list_them_70_second")});
        drawn.push_back({"out", type::text, true, tr("commands.png_file_several_ticks_tick")});
        drawn.push_back({"size", type::text, false, tr("commands.3d_scene_only_720p_1080p")});
        const argument lights{"lights", type::text, false,
                              tr("commands.3d_scene_only_how_lighting")};
        drawn.push_back(lights);
        std::vector<argument> filmed{{"scene", type::text, true, tr("commands.3d_scenes_name")}};
        filmed.insert(filmed.end(),
                      {{"out", type::text, true, tr("commands.mp4_mkv_mov_file")},
                       {"size", type::text, false, tr("commands.720p_1080p_usual_1440p_4k")},
                       {"fps", type::whole, false, tr("commands.frames_second_30_60_usual")},
                       {"args", type::object, false, tr("commands.what_script_given")},
                       {"answers", type::list, false, tr("commands.answers_taken_choices")},
                       lights});
        std::vector<command> made{
            {"describe",
             false,
             tr("commands.commands_their_arguments"),
             {},
             [](studio_session&, const std::string&, const json&) -> result {
                 return command_list();
             }},
            {"pack.info",
             false,
             tr("commands.packs_name_script_state"),
             {},
             [](studio_session& on, const std::string&, const json&) { return info(on.pack); }},
            {"pack.list",
             false,
             tr("commands.what_pack_holds"),
             {{"kind", type::text, false, tr("commands.one_kind_only_scenes_rooms")}},
             [](studio_session& on, const std::string&, const json& a) {
                 return list(on.pack, text_arg(a, "kind"));
             }},
            {"scene.show",
             false,
             tr("commands.3d_scene_set_whose_script"),
             {scene},
             [](studio_session& on, const std::string&, const json& a) {
                 return show(on.pack, text_arg(a, "scene"), false);
             }},
            {"room.show",
             false,
             tr("commands.rooms_set"),
             {{"room", type::text, true, tr("commands.rooms_name")}},
             [](studio_session& on, const std::string&, const json& a) {
                 return show(on.pack, text_arg(a, "room"), true);
             }},
            {"set.get",
             false,
             tr("commands.value_place_set_file"),
             {file, at},
             [](studio_session& on, const std::string&, const json& a) -> result {
                 const auto text = text_of(on.pack, text_arg(a, "file"));
                 if (!text)
                     return std::unexpected(text.error());
                 const auto found = json_at(*text, text_arg(a, "at"));
                 if (!found)
                     return std::unexpected(found.error());
                 return json{{"value", *found}};
             }},
            {"set.set",
             true,
             tr("commands.sets_value_place_set_file"),
             {file, at, {"value", type::any, true, tr("commands.value_json")}},
             [](studio_session& on, const std::string& n, const json& a) {
                 return edit_set(on, n, a, &a["value"]);
             }},
            {"set.remove",
             true,
             tr("commands.takes_away_place_set_file"),
             {file, at},
             [](studio_session& on, const std::string& n, const json& a) {
                 return edit_set(on, n, a, nullptr);
             }},
            {"scene.set_body",
             true,
             tr("commands.changes_adds_body_scene"),
             {scene, id, values},
             [](studio_session& on, const std::string& n, const json& a) {
                 return change_member(on, n, text_arg(a, "scene"), "bodies", text_arg(a, "id"),
                                      a["values"]);
             }},
            {"scene.set_camera",
             true,
             tr("commands.changes_adds_camera_scene"),
             {scene, id, values},
             [](studio_session& on, const std::string& n, const json& a) {
                 return change_member(on, n, text_arg(a, "scene"), "cameras", text_arg(a, "id"),
                                      a["values"]);
             }},
            {"scene.remove_body",
             true,
             tr("commands.takes_body_out_scene"),
             {scene, id},
             [](studio_session& on, const std::string& n, const json& a) {
                 return remove_member(on, n, text_arg(a, "scene"), "bodies", text_arg(a, "id"));
             }},
            {"scene.remove_camera",
             true,
             tr("commands.takes_camera_out_scene"),
             {scene, id},
             [](studio_session& on, const std::string& n, const json& a) {
                 return remove_member(on, n, text_arg(a, "scene"), "cameras", text_arg(a, "id"));
             }},
            {"scene.copy",
             true,
             tr("commands.copies_scenes_set_new_scene"),
             {scene,
              {"to", type::text, true, tr("commands.new_scenes_name")},
              {"ticks", type::whole, false, tr("commands.how_long_each_camera_held")}},
             [](studio_session& on, const std::string& n, const json& a) -> result {
                 const std::int64_t ticks = a.value("ticks", shot_ticks);
                 if (ticks < 1 || ticks > most_ticks)
                     return refuse(tr("commands.number_ticks_must_whole_number",
                                      {std::to_string(most_ticks)}));
                 return copy_scene(on, n, text_arg(a, "scene"), text_arg(a, "to"), ticks);
             }},
            {"scene.shots",
             true,
             tr("commands.shots_studio_scene_sets_them"),
             {scene, {"shots", type::list, false, tr("commands.camera_name_ticks_n")}},
             [](studio_session& on, const std::string& n, const json& a) {
                 return shots_command(on, n, text_arg(a, "scene"),
                                      a.contains("shots") ? &a["shots"] : nullptr);
             }},
            {"check",
             false,
             tr("commands.what_pack_checker_says_pack"),
             {},
             [](studio_session& on, const std::string&, const json&) { return check(on.pack); }},
            {"scene.log", false, tr("commands.what_scene_does_tick_tick"), play,
             [](studio_session& on, const std::string&, const json& a) { return log_of(on, a); }},
            {"render", false, tr("commands.picture_scene_room_encounter_tick"), drawn,
             [](studio_session& on, const std::string&, const json& a) { return draw(on, a); }},
            {"scene.video", false, tr("commands.video_3d_scene_sound_drawn"), filmed,
             [](studio_session& on, const std::string&, const json& a) { return film(on, a); }},
            {"scene.video_start", false, tr("commands.starts_video_scene_video_makes"), filmed,
             [](studio_session& on, const std::string&, const json& a) {
                 return film_start(on, a);
             }},
            {"scene.video_status",
             false,
             tr("commands.how_video_started_has_got"),
             {{"job", type::whole, true, tr("commands.number_scene_video_start_gave")}},
             [](studio_session& on, const std::string&, const json& a) {
                 return film_of(on, a, false);
             }},
            {"scene.video_stop",
             false,
             tr("commands.gives_up_video_started_no"),
             {{"job", type::whole, true, tr("commands.number_scene_video_start_gave")}},
             [](studio_session& on, const std::string&, const json& a) {
                 return film_of(on, a, true);
             }},
            {"history",
             false,
             tr("commands.changes_saved_oldest_first"),
             {},
             [](studio_session& on, const std::string&, const json&) -> result {
                 const auto done = on.pack.history();
                 if (!done)
                     return std::unexpected(done.error());
                 json out = json::array();
                 for (const auto& s : *done)
                     out.push_back(names_of(s));
                 return json{{"steps", out}};
             }},
            {"undo",
             false,
             tr("commands.takes_back_last_change"),
             {},
             [](studio_session& on, const std::string&, const json&) -> result {
                 const auto done = on.pack.undo();
                 if (!done)
                     return std::unexpected(done.error());
                 return json{{"undone", names_of(*done)}};
             }},
            {"redo",
             false,
             tr("commands.makes_again"),
             {},
             [](studio_session& on, const std::string&, const json&) -> result {
                 const auto done = on.pack.redo();
                 if (!done)
                     return std::unexpected(done.error());
                 return json{{"redone", names_of(*done)}};
             }},
            {"save",
             false,
             tr("commands.writes_changes_held_checks_pack"),
             {},
             [](studio_session& on, const std::string&, const json&) -> result {
                 const auto written = on.pack.save();
                 if (!written)
                     return std::unexpected(written.error());
                 json out{{"written", *written}};
                 if (!written->empty())
                     out["problems"] = problems_of(tools::pack::check_pack(on.pack.dir()));
                 return out;
             }},
            {"discard",
             false,
             tr("commands.drops_changes_held"),
             {},
             [](studio_session& on, const std::string&, const json&) -> result {
                 on.pack.discard();
                 return json::object();
             }}};
        add_timeline_commands(made);
        add_room_commands(made);
        add_encounter_commands(made);
        add_body_commands(made);
        add_system_commands(made);
        add_system_list_commands(made);
        add_system_move_commands(made);
        add_star_map_commands(made);
        add_price_commands(made);
        add_people_commands(made);
        add_ship_commands(made);
        add_part_commands(made);
        add_part_list_commands(made);
        add_item_commands(made);
        add_fleet_commands(made);
        add_behaviour_commands(made);
        add_built_commands(made);
        add_ship_tool_commands(made);
        add_word_commands(made);
        add_feel_commands(made);
        add_data_commands(made);
        add_light_commands(made);
        add_particle_commands(made);
        add_resource_commands(made);
        add_sprite_commands(made);
        add_model_commands(made);
        add_sound_commands(made);
        return made;
    }();
    return all;
}

std::string_view type_words(type kind) {
    return kind == type::text     ? "text"
           : kind == type::whole  ? "whole number"
           : kind == type::object ? "object"
           : kind == type::list   ? "list"
           : kind == type::flag   ? "true or false"
                                  : "any";
}

bool is_of(const json& value, type kind) {
    return kind == type::text     ? value.is_string()
           : kind == type::whole  ? value.is_number_integer()
           : kind == type::object ? value.is_object()
           : kind == type::list   ? value.is_array()
           : kind == type::flag   ? value.is_boolean()
                                  : true;
}

} // namespace

core::result<void> may_draw(const project& pack, const fs::path& out) {
    std::error_code error;
    const fs::path real = fs::weakly_canonical(fs::absolute(out, error), error);
    if (error || out.extension() != ".png")
        return refuse(tr("commands.picture_can_only_written_file"));
    const auto inside = real.lexically_relative(pack.dir());
    if (!inside.empty() && *inside.begin() != "..")
        return refuse(tr("commands.studio_does_not_write_picture"));
    if (fs::exists(out, error)) {
        std::ifstream in(out, std::ios::binary);
        char head[8] = {};
        if (!in.read(head, 8) || std::string_view(head, 8) != "\x89PNG\r\n\x1a\n")
            return refuse(tr("commands.studio_did_not_write_because", {utf8(out)}));
    }
    return {};
}

json command_list() {
    json out = json::array();
    for (const auto& c : commands()) {
        json takes = json::array();
        for (const auto& a : c.takes)
            takes.push_back({{"name", a.name},
                             {"type", type_words(a.kind)},
                             {"required", a.required},
                             {"what", a.what}});
        out.push_back(
            {{"command", c.name}, {"changes", c.changes}, {"what", c.what}, {"args", takes}});
    }
    for (auto& one : talk::command_list())
        out.push_back(std::move(one));
    return json{{"commands", out}};
}

result run_command(studio_session& on, const std::string& name, const json& args) {
    if (name.starts_with("talk."))
        return talk::run_command(on, name, args);
    const auto& all = commands();
    const auto found = std::ranges::find_if(all, [&](const command& c) { return c.name == name; });
    if (found == all.end())
        return missing(tr("commands.there_no_command_named_command", {name}));
    if (!args.is_object())
        return refuse(tr("commands.commands_arguments_must_json_object"));
    for (const auto& [key, value] : args.items()) {
        const auto takes =
            std::ranges::find_if(found->takes, [&](const argument& a) { return a.name == key; });
        if (takes == found->takes.end())
            return refuse(tr("commands.command_takes_no_argument_named", {name, key}));
        if (!is_of(value, takes->kind))
            return refuse(tr("commands.argument_must_kind_command_describe",
                             {key, name, std::string(type_words(takes->kind))}));
    }
    for (const auto& a : found->takes)
        if (a.required && !args.contains(std::string(a.name)))
            return refuse(tr("commands.command_needs_argument_which",
                             {name, std::string(a.name), std::string(a.what)}));
    return found->run(on, name, args);
}

} // namespace starspeed::studio
