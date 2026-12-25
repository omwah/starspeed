#include "studio/core/commands.h"

#include "games/builtin_modules.h"
#include "games/wide/pack/pack_manifest.h"
#include "games/wide/room/room_set.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "pack/pack_tool.h"
#include "script/lua_runtime.h"
#include "studio/core/json_edit.h"
#include "studio/core/ownership.h"
#include "studio/core/preview.h"

#include <algorithm>
#include <cctype>
#include <chrono>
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
constexpr std::string_view own_index = "scripts/studio/scenes.lua";
constexpr std::string_view index_require = "require(\"scripts.studio.scenes\")";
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

core::result<std::string> text_of(const project& pack, const std::string& path) {
    auto text = pack.read(path);
    if (!text)
        return std::unexpected(text.error());
    if (!*text)
        return missing("the pack has no " + path);
    return std::move(**text);
}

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
                      "' is no name: 1 to 24 lower case letters, digits and '_', "
                      "starting with a letter");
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

/// Refused where the set file at `path` loses, in `after`, a name that the script of its scene
/// gives: the script would then not run. (A file the reader does not take is judged when held.)
core::result<void> keeps_names(const project& pack, const std::string& path,
                               const std::string& after) {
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
    const auto script = text_of(pack, found->second.script);
    if (!script)
        return std::unexpected(script.error());
    const auto kept = names_of_set(*is);
    for (const auto& name : names_of_set(*was))
        if (std::ranges::find(kept, name) == kept.end() &&
            (script->find("\"" + name + "\"") != std::string::npos ||
             script->find("'" + name + "'") != std::string::npos))
            return refuse("'" + name + "' is named in " + found->second.script +
                          ", which would then not run; it is kept");
    return {};
}

/// Holds the change of the files of `after` as one step, and says what it did.
result hold(studio_session& on, const std::string& command,
            std::vector<std::pair<std::string, std::string>> after) {
    step change{command, on.author, {}};
    for (auto& [path, text] : after)
        change.changes.push_back({path, std::nullopt, std::move(text)});
    for (const auto& file : change.changes)
        if (auto ok = keeps_names(on.pack, file.path, *file.after); !ok)
            return std::unexpected(ok.error());
    json changed = json::array();
    for (const auto& file : change.changes) {
        const auto before = on.pack.read(file.path);
        if (!before)
            return std::unexpected(before.error());
        if (*before != file.after)
            changed.push_back(file.path);
    }
    if (auto ok = on.pack.stage(std::move(change)); !ok)
        return std::unexpected(ok.error());
    return json{{"changed", changed}};
}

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
        return refuse("'" + id + "' is no name for one of a scene's " + list);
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
                return refuse("'" + key + "' cannot be changed here");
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
        return missing("the scene " + scene + " has no '" + id + "' among its " + list);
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

/// Where the long bracket that opens at `at` of `script` ("[[", "[=[") ends: past its closing
/// bracket, or the script's end. 0 where none opens there.
std::size_t past_long_bracket(std::string_view script, std::size_t at) {
    if (at >= script.size() || script[at] != '[')
        return 0;
    auto open = at + 1;
    while (open < script.size() && script[open] == '=')
        ++open;
    if (open >= script.size() || script[open] != '[')
        return 0;
    const std::string close = "]" + std::string(open - at - 1, '=') + "]";
    const auto found = script.find(close, open + 1);
    return found == std::string_view::npos ? script.size() : found + close.size();
}

/// Whether the Lua `script` has `call` in its code: not in a comment or a string.
bool calls(std::string_view script, std::string_view call) {
    for (std::size_t i = 0; i < script.size();) {
        const char c = script[i];
        if (script.substr(i).starts_with("--")) {
            const auto past = past_long_bracket(script, i + 2);
            const auto line = script.find('\n', i);
            i = past ? past : line == std::string_view::npos ? script.size() : line;
        } else if (const auto past = past_long_bracket(script, i)) {
            i = past;
        } else if (c == '"' || c == '\'') {
            for (++i; i < script.size() && script[i] != c && script[i] != '\n'; ++i)
                if (script[i] == '\\')
                    ++i;
            ++i;
        } else if (script.substr(i).starts_with(call) &&
                   (i == 0 ||
                    (!name_char(script[i - 1]) && script[i - 1] != '.' && script[i - 1] != ':'))) {
            return true;
        } else {
            ++i;
        }
    }
    return false;
}

/// Whether the pack's main script takes the studio's scenes.
core::result<bool> linked(const project& pack) {
    const auto manifest = manifest_of(pack);
    if (!manifest)
        return std::unexpected(manifest.error());
    if (manifest->script.empty())
        return false;
    const auto text = text_of(pack, manifest->script);
    if (!text)
        return std::unexpected(text.error());
    return calls(*text, index_require);
}

/// The change that makes the pack's main script take the studio's scenes: two lines at its end.
core::result<std::pair<std::string, std::string>> link_change(const project& pack) {
    const auto manifest = manifest_of(pack);
    if (!manifest)
        return std::unexpected(manifest.error());
    if (manifest->script.empty())
        return refuse("the pack's game.toml names no script, so no script of the studio's would "
                      "run: add `script = \"scripts/main.lua\"` and that file");
    auto text = text_of(pack, manifest->script);
    if (!text)
        return std::unexpected(text.error());
    if (!text->empty() && text->back() != '\n')
        *text += '\n';
    *text += "-- The scenes made in starspeed-studio.\n" + std::string(index_require) + "\n";
    // (A script that ends in a `return`, or in a comment or a string left open, would not run
    // with the lines added, or would not take the scenes.)
    const auto compiled = script::compiles(*text, "@" + manifest->script);
    if (!compiled || !calls(*text, index_require))
        return refuse(manifest->script + " cannot be given `" + std::string(index_require) +
                      "` at its end" +
                      (compiled ? std::string() : " (" + compiled.error().message + ")") +
                      "; add that line by hand where it runs");
    return std::pair{manifest->script, std::move(*text)};
}

result copy_scene(studio_session& on, const std::string& command, const std::string& from,
                  const std::string& to, std::int64_t ticks) {
    const auto source = set_of(from, false), target = set_of(to, false);
    if (!source || !target)
        return std::unexpected(!source ? source.error() : target.error());
    const std::string script = std::string(own_scripts) + to + ".lua";
    const auto scripts = definitions(on.pack);
    if (!scripts)
        return std::unexpected(scripts.error());
    for (const auto& path : {*target, script}) {
        const auto there = on.pack.read(path);
        if (!there)
            return std::unexpected(there.error());
        if (*there)
            return refuse("there is already a " + path);
    }
    if (scripts->contains(to) || std::string(own_index).ends_with("/" + to + ".lua"))
        return refuse("the name '" + to + "' is taken");
    const auto text = text_of(on.pack, *source);
    if (!text)
        return std::unexpected(text.error());
    const auto set = s3::read_set(*text, *source);
    if (!set)
        return std::unexpected(set.error());
    std::vector<shot> shots;
    for (const auto& camera : set->cameras)
        shots.push_back({camera.id, ticks});

    auto index = on.pack.read(std::string(own_index));
    if (!index)
        return std::unexpected(index.error());
    std::string body;
    if (*index) {
        if (owner_of(**index) != script_owner::studio)
            return refuse(std::string(own_index) +
                          " was changed by hand, so the studio only reads it");
        body = (*index)->substr((*index)->find('\n') + 1);
        std::erase(body, '\r');
    }
    body += "require(\"scripts.studio." + to + "\")\n";

    auto done = hold(on, command,
                     {{*target, *text},
                      {script, scene_script(to, shots)},
                      {std::string(own_index), owned_script(body)}});
    if (!done)
        return done;
    const auto taken = linked(on.pack);
    if (!taken)
        return std::unexpected(taken.error());
    (*done)["linked"] = *taken;
    (*done)["note"] = "the set file is copied; the movements of a hand-written script are not";
    if (!*taken)
        (*done)["next"] = "run script.link so that the game takes the scene";
    return done;
}

result shots_command(studio_session& on, const std::string& command, const std::string& scene,
                     const json* wanted) {
    if (!s3::scene_name(scene))
        return refuse("'" + scene + "' is no scene's name");
    const std::string script = std::string(own_scripts) + scene + ".lua";
    const auto text = text_of(on.pack, script);
    if (!text || owner_of(*text) != script_owner::studio)
        return refuse("the shots of '" + scene + "' are not the studio's to change (" + script +
                      " is not there, or was changed by hand); scene.copy makes a scene that is");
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
            return refuse("a shot is {\"camera\": <a camera of the set>, \"ticks\": <how long>}");
        shot made{one["camera"].get<std::string>(), one.value("ticks", shot_ticks)};
        if (std::ranges::none_of(set->cameras, [&](const auto& c) { return c.id == made.camera; }))
            return refuse("the set of '" + scene + "' has no camera '" + made.camera + "'");
        if (made.ticks < 1 || made.ticks > most_ticks)
            return refuse("a shot is held from 1 to " + std::to_string(most_ticks) + " ticks");
        shots.push_back(std::move(made));
    }
    return hold(on, command, {{script, scene_script(scene, shots)}});
}

// ---- looking -------------------------------------------------------------------------------

result info(const project& pack) {
    const auto manifest = manifest_of(pack);
    if (!manifest)
        return std::unexpected(manifest.error());
    const auto taken = linked(pack);
    if (!taken)
        return std::unexpected(taken.error());
    const auto dir = pack.dir().generic_u8string();
    return json{{"id", manifest->id},
                {"name", manifest->name},
                {"dir", std::string(dir.begin(), dir.end())},
                {"script", manifest->script},
                {"studio_scenes_linked", *taken},
                {"unsaved", pack.unsaved()}};
}

result list(const project& pack, const std::string& kind) {
    struct folder {
        std::string_view kind, dir, ending;
    };
    constexpr folder folders[] = {
        {"rooms", "rooms/", ".json"},        {"conversations", "dialog/", ".json"},
        {"scenes2d", "scenes/2d/", ".json"}, {"layouts", "layouts/", ".json"},
        {"scripts", "scripts/", ".lua"},     {"models", "models/", ".glb"},
        {"pictures", "pictures/", ".png"},   {"sprites", "sprites/", ".json"}};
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
        return refuse("there is no kind '" + kind +
                      "': scenes, rooms, conversations, scenes2d, "
                      "layouts, scripts, models, pictures, sprites");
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
    std::error_code error;
    const fs::path to =
        fs::temp_directory_path(error) /
        ("starspeed-studio-check-" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto copied = pack.copy_to(to);
    json out;
    if (copied)
        out = json{{"problems", problems_of(tools::pack::check_pack(to))}};
    fs::remove_all(to, error);
    if (!copied)
        return std::unexpected(copied.error());
    return out;
}

// ---- previews ------------------------------------------------------------------------------

core::result<preview_of> what_to_play(const json& args) {
    preview_of out;
    if (args.contains("scene") == args.contains("room"))
        return refuse("name a scene or a room, one of them");
    out.room = args.contains("room");
    out.name = args[out.room ? "room" : "scene"].get<std::string>();
    if (!s3::scene_name(out.name))
        return refuse("'" + out.name + "' is no name of a scene or a room");
    if (args.contains("args"))
        out.args = args["args"].dump();
    if (args.contains("answers"))
        for (const auto& one : args["answers"]) {
            if (!one.is_number_integer())
                return refuse("answers are whole numbers");
            out.answers.push_back(one.get<int>());
        }
    return out;
}

/// What a preview of a studio scene needs beside the pack as it is: the main script taking it.
core::result<std::vector<file_change>> preview_changes(const project& pack,
                                                       const preview_of& what) {
    std::vector<file_change> out;
    if (what.room)
        return out;
    const auto own = pack.read(std::string(own_scripts) + what.name + ".lua");
    const auto taken = linked(pack);
    if (!own || !taken)
        return std::unexpected(!own ? own.error() : taken.error());
    if (*own && !*taken) {
        auto change = link_change(pack);
        if (!change)
            return std::unexpected(change.error());
        out.push_back({change->first, std::nullopt, std::move(change->second)});
    }
    return out;
}

/// Whether `out` may be written as a picture: a .png file that is not one of the pack's, and is
/// not there or is a PNG already.
core::result<void> may_draw(const project& pack, const fs::path& out) {
    std::error_code error;
    const fs::path real = fs::weakly_canonical(fs::absolute(out, error), error);
    if (error || out.extension() != ".png")
        return refuse("the picture is written to a .png file");
    const auto inside = real.lexically_relative(pack.dir());
    if (!inside.empty() && *inside.begin() != "..")
        return refuse("a picture is not written into the pack");
    if (fs::exists(out, error)) {
        std::ifstream in(out, std::ios::binary);
        char head[8] = {};
        if (!in.read(head, 8) || std::string_view(head, 8) != "\x89PNG\r\n\x1a\n")
            return refuse(utf8(out) + " is there and is no PNG picture: it is not written over");
    }
    return {};
}

result draw(studio_session& on, const json& args) {
    const auto what = what_to_play(args);
    if (!what)
        return std::unexpected(what.error());
    std::vector<std::int64_t> ticks;
    const json& given = args.contains("tick") ? args["tick"] : json(0);
    for (const auto& one : given.is_array() ? given : json::array({given})) {
        if (!one.is_number_integer() || one.get<std::int64_t>() < 0 ||
            one.get<std::int64_t>() > most_ticks)
            return refuse("a tick is a whole number from 0 to " + std::to_string(most_ticks));
        ticks.push_back(one.get<std::int64_t>());
    }
    if (ticks.empty() || ticks.size() > 64)
        return refuse("name from 1 to 64 ticks");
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
    const auto changes = preview_changes(on.pack, *what);
    if (!changes)
        return std::unexpected(changes.error());
    if (auto ok = render(on.pack, on.game, *what, pictures, *changes); !ok)
        return std::unexpected(ok.error());
    return json{{"pictures", written}};
}

result log_of(studio_session& on, const json& args) {
    const auto what = what_to_play(args);
    if (!what)
        return std::unexpected(what.error());
    const auto changes = preview_changes(on.pack, *what);
    if (!changes)
        return std::unexpected(changes.error());
    const auto lines = timeline(on.pack, on.game, *what, most_ticks, *changes);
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

enum class type { text, whole, object, list, any };

struct argument {
    std::string_view name;
    type kind;
    bool required;
    std::string_view what;
};

struct command {
    std::string_view name;
    bool changes;
    std::string_view what;
    std::vector<argument> takes;
    result (*run)(studio_session&, const std::string&, const json&);
};

std::string text_arg(const json& args, const char* key) {
    return args.contains(key) ? args[key].get<std::string>() : std::string();
}

/// A change at a place of any set file.
result edit_set(studio_session& on, const std::string& name, const json& args, const json* value) {
    const std::string file = text_arg(args, "file");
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
        drawn.push_back({"tick", type::any, false, "the tick, or a list of them (70 a second)"});
        drawn.push_back(
            {"out", type::text, true, "the .png file (with several ticks, _<tick> is added)"});
        return std::vector<command>{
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
                     return refuse("ticks are from 1 to " + std::to_string(most_ticks));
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
            {"script.link",
             true,
             "makes the pack's main script take the studio's scenes",
             {},
             [](studio_session& on, const std::string& n, const json&) -> result {
                 const auto taken = linked(on.pack);
                 if (!taken)
                     return std::unexpected(taken.error());
                 if (*taken)
                     return json{{"changed", json::array()}};
                 const auto index = on.pack.read(std::string(own_index));
                 if (!index || !*index)
                     return refuse("the studio has made no scene here yet (scene.copy)");
                 auto change = link_change(on.pack);
                 if (!change)
                     return std::unexpected(change.error());
                 return hold(on, n, {std::move(*change)});
             }},
            {"check",
             false,
             "what the pack checker says of the pack",
             {},
             [](studio_session& on, const std::string&, const json&) { return check(on.pack); }},
            {"scene.log", false, "what a scene does, tick by tick, as the game plays it", play,
             [](studio_session& on, const std::string&, const json& a) { return log_of(on, a); }},
            {"render", false, "a picture of a scene or a room at a tick", drawn,
             [](studio_session& on, const std::string&, const json& a) { return draw(on, a); }},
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
    }();
    return all;
}

std::string_view type_words(type kind) {
    return kind == type::text     ? "text"
           : kind == type::whole  ? "whole number"
           : kind == type::object ? "object"
           : kind == type::list   ? "list"
                                  : "any";
}

bool is_of(const json& value, type kind) {
    return kind == type::text     ? value.is_string()
           : kind == type::whole  ? value.is_number_integer()
           : kind == type::object ? value.is_object()
           : kind == type::list   ? value.is_array()
                                  : true;
}

} // namespace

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
    return json{{"commands", out}};
}

result run_command(studio_session& on, const std::string& name, const json& args) {
    const auto& all = commands();
    const auto found = std::ranges::find_if(all, [&](const command& c) { return c.name == name; });
    if (found == all.end())
        return missing("there is no command '" + name + "' (describe lists them)");
    if (!args.is_object())
        return refuse("a command's arguments are an object");
    for (const auto& [key, value] : args.items()) {
        const auto takes =
            std::ranges::find_if(found->takes, [&](const argument& a) { return a.name == key; });
        if (takes == found->takes.end())
            return refuse(name + " takes no argument '" + key + "'");
        if (!is_of(value, takes->kind))
            return refuse(name + ": '" + key +
                          "' is to be: " + std::string(type_words(takes->kind)));
    }
    for (const auto& a : found->takes)
        if (a.required && !args.contains(std::string(a.name)))
            return refuse(name + " needs '" + std::string(a.name) + "': " + std::string(a.what));
    return found->run(on, name, args);
}

} // namespace starspeed::studio
