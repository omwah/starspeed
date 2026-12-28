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
#include "studio/core/preview.h"
#include "studio/core/scratch.h"
#include "studio/core/sounds.h"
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
        return missing("The pack has no file named " + path + ".");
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
        return refuse("'" + name +
                      "' cannot be used as a name. A name has 1 to 24 lower case letters, digits "
                      "and '_', and starts with a letter, for example quiet_hail.");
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
                return refuse("The body '" + body + "' was not given the model " + after +
                              ", because " + path + " has a clip of the " + one + " '" + id +
                              "', which that model has not. Take the clip out first with "
                              "clip.remove, or put " +
                              (one == "light" ? "a light" : "an emitter") +
                              " of that name on the model with " + command + ".");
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
            return refuse("'" + name + "' was not removed, because " + found->second.script +
                          " names it and would then not run. Take the name out of the script "
                          "first.");
    return keeps_pieces(pack, *was, *is, found->second.script, *script);
}

} // namespace

result hold(studio_session& on, const std::string& command,
            std::vector<std::pair<std::string, std::string>> after,
            const project::texts_before& made_from) {
    step change{command, on.author, {}};
    for (auto& [path, text] : after)
        change.changes.push_back({path, std::nullopt, std::move(text)});
    for (const auto& file : change.changes)
        if (auto ok = keeps_names(on.pack, file, change); !ok)
            return std::unexpected(ok.error());
    json changed = json::array();
    for (const auto& file : change.changes) {
        const auto before = on.pack.read(file.path);
        if (!before)
            return std::unexpected(before.error());
        if (*before != file.after)
            changed.push_back(file.path);
    }
    if (auto ok = on.pack.stage(std::move(change), made_from); !ok)
        return std::unexpected(ok.error());
    return json{{"changed", changed}};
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
        return refuse("'" + id + "' cannot be used as a name among a scene's " + list +
                      ". Use lower case letters, digits and '_', for example wide_view.");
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
                return refuse("'" + key +
                              "' cannot be changed with this command. Remove the member and add "
                              "it again under the new value.");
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
        return missing("The scene " + scene + " has no '" + id + "' among its " + list +
                       ". The command scene.show lists what it has.");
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
        return refuse("'" + to +
                      "' cannot be a new scene's name, because names that start with room_ are "
                      "kept for the scripts of rooms. Choose another, for example quiet_hail.");
    const std::string script = std::string(own_scripts) + to + ".lua";
    const auto scripts = definitions(on.pack);
    if (!scripts)
        return std::unexpected(scripts.error());
    for (const auto& path : {*target, script}) {
        const auto there = on.pack.read(path);
        if (!there)
            return std::unexpected(there.error());
        if (*there)
            return refuse("The pack already has a file named " + path +
                          ". Choose another name for the new scene.");
    }
    if (scripts->contains(to))
        return refuse("A script already registers a scene named '" + to +
                      "'. Choose another name for the new scene.");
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
    (*done)["note"] = "the set file is copied; the movements of a hand-written script are not";
    return done;
}

result shots_command(studio_session& on, const std::string& command, const std::string& scene,
                     const json* wanted) {
    if (!s3::scene_name(scene))
        return refuse("'" + scene +
                      "' cannot be a scene's name. The command pack.list shows the pack's scenes.");
    const std::string script = std::string(own_scripts) + scene + ".lua";
    const auto text = text_of(on.pack, script);
    if (!text || owner_of(*text) != script_owner::studio)
        return refuse("The studio cannot change the shots of '" + scene + "', because " + script +
                      " is not there or was changed by hand. The command scene.copy makes a new "
                      "scene whose shots the studio can change.");
    // (The studio writes timelines and rooms into the same folder: a shots script is one that
    // writing its own shots again gives back.)
    std::string plain = *text;
    std::erase(plain, '\r');
    if (scene_script(scene, shots_of(plain)) != plain)
        return refuse("The studio cannot change the shots of '" + scene + "', because " + script +
                      " is not a script of shots: it is a timeline or a room's script. The "
                      "commands timeline.show and room.info show those, and scene.copy makes a "
                      "new scene of shots.");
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
            return refuse(
                "Each shot must be an object with a \"camera\" of the set and, if wanted, "
                "\"ticks\" as a whole number, for example {\"camera\": \"wide\", "
                "\"ticks\": 210}.");
        shot made{one["camera"].get<std::string>(), one.value("ticks", shot_ticks)};
        if (std::ranges::none_of(set->cameras, [&](const auto& c) { return c.id == made.camera; }))
            return refuse("The set of '" + scene + "' has no camera named '" + made.camera +
                          "'. The command scene.show lists its cameras.");
        if (made.ticks < 1 || made.ticks > most_ticks)
            return refuse("A shot's ticks must be a whole number from 1 to " +
                          std::to_string(most_ticks) + ", for example 210 for three seconds.");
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
        return refuse("There is no kind named '" + kind +
                      "'. The kinds are scenes, rooms, conversations, encounters, bodies, "
                      "scenes2d, layouts, scripts, models, pictures and sprites.");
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
    if (auto ok = pack.copy_to(to); !ok)
        return std::unexpected(ok.error());
    return json{{"problems", problems_of(tools::pack::check_pack(to))}};
}

// ---- previews ------------------------------------------------------------------------------

core::result<preview_of> what_to_play(const json& args) {
    preview_of out;
    if (args.contains("scene") + args.contains("room") + args.contains("encounter") != 1)
        return refuse("Give one of scene, room and encounter, for example scene=quiet_hail.");
    out.room = args.contains("room");
    out.encounter = args.contains("encounter");
    out.name = args[out.encounter ? "encounter" : out.room ? "room" : "scene"].get<std::string>();
    if (!s3::scene_name(out.name))
        return refuse("'" + out.name +
                      "' cannot be the name of a scene or a room. The command pack.list shows "
                      "the pack's scenes and rooms.");
    if (args.contains("args"))
        out.args = args["args"].dump();
    if (args.contains("answers"))
        for (const auto& one : args["answers"]) {
            if (!one.is_number_integer())
                return refuse(
                    "The answers must be a list of whole numbers, one for each choice, for "
                    "example [1,2].");
            out.answers.push_back(one.get<int>());
        }
    return out;
}

core::result<void> video_size_is_known(const std::string& size) {
    if (size == "720p" || size == "1080p" || size == "1440p" || size == "4k")
        return {};
    return core::fail(core::errc::invalid,
                      "'" + size +
                          "' is not a size. The sizes are 720p, 1080p, 1440p and 4k, for example "
                          "size=1080p.");
}

/// Takes `lights` of the arguments, which is for a 3D scene.
core::result<void> take_lights(const json& args, preview_of& what) {
    if (!args.contains("lights"))
        return {};
    what.lights = args["lights"].get<std::string>();
    if (what.lights != "off" && what.lights != "medium" && what.lights != "high" &&
        what.lights != "no-card")
        return refuse("'" + what.lights +
                      "' is not a way to draw the lighting. The ways are off, medium, high and "
                      "no-card, which is what a computer without a graphics card draws, for "
                      "example lights=high.");
    if (what.room || what.encounter)
        return refuse("Lighting is for the pictures of a 3D scene only: leave lights out for a "
                      "room or an encounter.");
    return {};
}

result draw(studio_session& on, const json& args) {
    if (args.contains("encounter") && args.contains("view") && !args.contains("scene") &&
        !args.contains("room"))
        return draw_encounter_view(on, args);
    for (const char* key : {"view", "of", "eye", "aim", "select"})
        if (args.contains(key))
            return refuse("'" + std::string(key) +
                          "' is for a view of an encounter: give encounter and view too, for "
                          "example encounter=slag_ambush view=cockpit.");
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
            return refuse("A tick must be a whole number from 0 to " + std::to_string(most_ticks) +
                          ", for example 70 for one second.");
        ticks.push_back(one.get<std::int64_t>());
    }
    // (Lighting is drawn at a size only.)
    const std::string size = args.contains("size")  ? args["size"].get<std::string>()
                             : what->lights.empty() ? ""
                                                    : "1080p";
    if (!size.empty() && (what->room || what->encounter))
        return refuse("A size is for the pictures of a 3D scene only: leave size out for a room "
                      "or an encounter.");
    if (args.contains("size"))
        if (auto ok = video_size_is_known(size); !ok)
            return std::unexpected(ok.error());
    if (ticks.empty() || ticks.size() > 64)
        return refuse("Give from 1 to 64 ticks, for example tick=70 or tick=[0,70].");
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
        done["says"].push_back("The pack does not ask for lighting, so the picture is the same "
                               "whatever lights is. The command lighting.set values={} asks for "
                               "it.");
    else if ((what->lights == "medium" || what->lights == "high") &&
             !by->starts_with("the graphics card"))
        done["says"].push_back("The picture was drawn without a graphics card, so it has no "
                               "lighting, though lights is " +
                               what->lights + ".");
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
        return core::fail(core::errc::invalid,
                          "A video has 30 or 60 frames a second, for example fps=30.");
    const fs::path out = path_of(args["out"].get<std::string>());
    const auto ending = utf8(out.extension());
    if (ending != ".mp4" && ending != ".mkv" && ending != ".mov")
        return core::fail(core::errc::invalid,
                          "The video's file must end in .mp4, .mkv or .mov, for example "
                          "out=launch.mp4.");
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
        return refuse("scene.video_start is for a studio that stays open, an agent's or a "
                      "session's. Use scene.video, which waits until the video is made.");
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
                          file + " is part of a conversation, which this command does not write. "
                                 "Use the talk. commands, such as talk.set_words.");
    if (file == cues_file)
        return core::fail(core::errc::invalid,
                          file + " says what the sounds are, which this command does not write. "
                                 "Use sound.set, for example sound.set name=effect.ui.confirm "
                                 "values={\"volume\": 0.7}.");
    // (A data file's own commands say what a change does to saved games.)
    if (is_data_file(file))
        return core::fail(core::errc::invalid,
                          file +
                              " is a data file, which this command does not write. Use data.set, "
                              "for example data.set file=rules/fight.json at=player_hull "
                              "value=900.");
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
    static const argument scene{"scene", type::text, true, "the 3D scene's name"};
    static const argument id{"id", type::text, true, "the body's or camera's name"};
    static const argument values{"values", type::object, true,
                                 "the keys to set, as the set file has them; null takes one away"};
    static const argument file{"file", type::text, true, "the set file, as a path in the pack"};
    static const argument at{"at", type::text, true,
                             "the place, as bodies/tug/at: keys, and in a list an index or an id"};
    static const std::vector<argument> play{
        {"scene", type::text, false, "a 3D scene's name"},
        {"room", type::text, false, "or a room's"},
        {"args", type::object, false, "what the script is given"},
        {"answers", type::list, false, "the answers taken at its choices"}};
    static const std::vector<command> all = [] {
        std::vector<argument> drawn = play;
        drawn.push_back({"encounter", type::text, false,
                         "an encounter's name: its cockpit as the game draws it, 140 ticks in"});
        drawn.push_back({"view", type::text, false,
                         "an encounter only: the ships where they are placed, as the window shows "
                         "them: behind, cockpit or free (the composed view), or grid, above, side, "
                         "front or composed_edit (an editing box)"});
        drawn.push_back({"of", type::text, false,
                         "an editing box: where the composed view looks from, behind, cockpit or "
                         "free"});
        drawn.push_back(
            {"eye", type::list, false, "free: where it looks from, [across, ahead, up]"});
        drawn.push_back(
            {"aim", type::list, false, "free: what it looks at (the player's ship, left out)"});
        drawn.push_back({"select", type::text, false,
                         "an editing box: the ship chosen in it, player or ship:N"});
        drawn.push_back({"tick", type::any, false, "the tick, or a list of them (70 a second)"});
        drawn.push_back(
            {"out", type::text, true, "the .png file (with several ticks, _<tick> is added)"});
        drawn.push_back({"size", type::text, false,
                         "a 3D scene only: 720p, 1080p, 1440p or 4k, drawn by the graphics card "
                         "where there is one, with the bodies' edges smoothed"});
        const argument lights{"lights", type::text, false,
                              "a 3D scene only: how its lighting is drawn, off, medium, high or "
                              "no-card (as a computer without a graphics card draws it)"};
        drawn.push_back(lights);
        std::vector<argument> filmed{{"scene", type::text, true, "the 3D scene's name"}};
        filmed.insert(filmed.end(),
                      {{"out", type::text, true, "the .mp4, .mkv or .mov file"},
                       {"size", type::text, false, "720p, 1080p (the usual), 1440p or 4k"},
                       {"fps", type::whole, false, "frames a second: 30 or 60 (the usual)"},
                       {"args", type::object, false, "what the script is given"},
                       {"answers", type::list, false, "the answers taken at its choices"},
                       lights});
        std::vector<command> made{
            {"describe",
             false,
             "the commands and their arguments",
             {},
             [](studio_session&, const std::string&, const json&) -> result {
                 return command_list();
             }},
            {"pack.info",
             false,
             "the pack's name, script and state",
             {},
             [](studio_session& on, const std::string&, const json&) { return info(on.pack); }},
            {"pack.list",
             false,
             "what the pack holds",
             {{"kind", type::text, false, "one kind only, as scenes or rooms"}},
             [](studio_session& on, const std::string&, const json& a) {
                 return list(on.pack, text_arg(a, "kind"));
             }},
            {"scene.show",
             false,
             "a 3D scene: its set and whose its script is",
             {scene},
             [](studio_session& on, const std::string&, const json& a) {
                 return show(on.pack, text_arg(a, "scene"), false);
             }},
            {"room.show",
             false,
             "a room's set",
             {{"room", type::text, true, "the room's name"}},
             [](studio_session& on, const std::string&, const json& a) {
                 return show(on.pack, text_arg(a, "room"), true);
             }},
            {"set.get",
             false,
             "the value at a place of a set file",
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
             "sets the value at a place of a set file",
             {file, at, {"value", type::any, true, "the value, as JSON"}},
             [](studio_session& on, const std::string& n, const json& a) {
                 return edit_set(on, n, a, &a["value"]);
             }},
            {"set.remove",
             true,
             "takes away a place of a set file",
             {file, at},
             [](studio_session& on, const std::string& n, const json& a) {
                 return edit_set(on, n, a, nullptr);
             }},
            {"scene.set_body",
             true,
             "changes or adds a body of a scene",
             {scene, id, values},
             [](studio_session& on, const std::string& n, const json& a) {
                 return change_member(on, n, text_arg(a, "scene"), "bodies", text_arg(a, "id"),
                                      a["values"]);
             }},
            {"scene.set_camera",
             true,
             "changes or adds a camera of a scene",
             {scene, id, values},
             [](studio_session& on, const std::string& n, const json& a) {
                 return change_member(on, n, text_arg(a, "scene"), "cameras", text_arg(a, "id"),
                                      a["values"]);
             }},
            {"scene.remove_body",
             true,
             "takes a body out of a scene",
             {scene, id},
             [](studio_session& on, const std::string& n, const json& a) {
                 return remove_member(on, n, text_arg(a, "scene"), "bodies", text_arg(a, "id"));
             }},
            {"scene.remove_camera",
             true,
             "takes a camera out of a scene",
             {scene, id},
             [](studio_session& on, const std::string& n, const json& a) {
                 return remove_member(on, n, text_arg(a, "scene"), "cameras", text_arg(a, "id"));
             }},
            {"scene.copy",
             true,
             "copies a scene's set as a new scene the studio owns",
             {scene,
              {"to", type::text, true, "the new scene's name"},
              {"ticks", type::whole, false, "how long each camera is held (210)"}},
             [](studio_session& on, const std::string& n, const json& a) -> result {
                 const std::int64_t ticks = a.value("ticks", shot_ticks);
                 if (ticks < 1 || ticks > most_ticks)
                     return refuse("The number of ticks must be a whole number from 1 to " +
                                   std::to_string(most_ticks) + ", for example 210.");
                 return copy_scene(on, n, text_arg(a, "scene"), text_arg(a, "to"), ticks);
             }},
            {"scene.shots",
             true,
             "the shots of a studio scene, or sets them",
             {scene, {"shots", type::list, false, "[{\"camera\": name, \"ticks\": n}, ...]"}},
             [](studio_session& on, const std::string& n, const json& a) {
                 return shots_command(on, n, text_arg(a, "scene"),
                                      a.contains("shots") ? &a["shots"] : nullptr);
             }},
            {"check",
             false,
             "what the pack checker says of the pack",
             {},
             [](studio_session& on, const std::string&, const json&) { return check(on.pack); }},
            {"scene.log", false, "what a scene does, tick by tick, as the game plays it", play,
             [](studio_session& on, const std::string&, const json& a) { return log_of(on, a); }},
            {"render", false, "a picture of a scene, a room or an encounter at a tick", drawn,
             [](studio_session& on, const std::string&, const json& a) { return draw(on, a); }},
            {"scene.video", false,
             "a video of a 3D scene with its sound, drawn frame by frame by the graphics card "
             "where there is one; it takes minutes, and needs the FFmpeg program",
             filmed,
             [](studio_session& on, const std::string&, const json& a) { return film(on, a); }},
            {"scene.video_start", false,
             "starts a video as scene.video makes it and answers at once with its job number, so "
             "that a long one can be waited for",
             filmed,
             [](studio_session& on, const std::string&, const json& a) {
                 return film_start(on, a);
             }},
            {"scene.video_status",
             false,
             "how a video started has got on: making (with the seconds made), done, failed or "
             "stopped",
             {{"job", type::whole, true, "the number scene.video_start gave"}},
             [](studio_session& on, const std::string&, const json& a) {
                 return film_of(on, a, false);
             }},
            {"scene.video_stop",
             false,
             "gives up a video started; no file is written",
             {{"job", type::whole, true, "the number scene.video_start gave"}},
             [](studio_session& on, const std::string&, const json& a) {
                 return film_of(on, a, true);
             }},
            {"history",
             false,
             "the changes saved, oldest first",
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
             "takes back the last change",
             {},
             [](studio_session& on, const std::string&, const json&) -> result {
                 const auto done = on.pack.undo();
                 if (!done)
                     return std::unexpected(done.error());
                 return json{{"undone", names_of(*done)}};
             }},
            {"redo",
             false,
             "makes it again",
             {},
             [](studio_session& on, const std::string&, const json&) -> result {
                 const auto done = on.pack.redo();
                 if (!done)
                     return std::unexpected(done.error());
                 return json{{"redone", names_of(*done)}};
             }},
            {"save",
             false,
             "writes the changes held, and checks the pack",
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
             "drops the changes held",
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
        return refuse("The picture can only be written to a file whose name ends in .png.");
    const auto inside = real.lexically_relative(pack.dir());
    if (!inside.empty() && *inside.begin() != "..")
        return refuse("The studio does not write a picture into the pack.");
    if (fs::exists(out, error)) {
        std::ifstream in(out, std::ios::binary);
        char head[8] = {};
        if (!in.read(head, 8) || std::string_view(head, 8) != "\x89PNG\r\n\x1a\n")
            return refuse("The studio did not write " + utf8(out) +
                          ", because a file is already there and it is not a PNG picture.");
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
        return missing("There is no command named '" + name +
                       "'. The command describe lists the commands.");
    if (!args.is_object())
        return refuse("A command's arguments must be a JSON object, for example "
                      "{\"scene\": \"quiet_hail\"}.");
    for (const auto& [key, value] : args.items()) {
        const auto takes =
            std::ranges::find_if(found->takes, [&](const argument& a) { return a.name == key; });
        if (takes == found->takes.end())
            return refuse("The command " + name + " takes no argument named '" + key +
                          "'. The command describe lists what each command takes.");
        if (!is_of(value, takes->kind))
            return refuse("The argument '" + key + "' of " + name +
                          " must be of this kind: " + std::string(type_words(takes->kind)) +
                          ". The command describe lists what each command takes.");
    }
    for (const auto& a : found->takes)
        if (a.required && !args.contains(std::string(a.name)))
            return refuse("The command " + name + " needs the argument '" + std::string(a.name) +
                          "', which is " + std::string(a.what) + ".");
    return found->run(on, name, args);
}

} // namespace starspeed::studio
