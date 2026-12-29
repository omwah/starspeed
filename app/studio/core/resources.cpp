#include "studio/core/resources.h"

#include "studio/core/commands.h"
#include "studio/core/json_edit.h"
#include "studio/core/looks.h"
#include "studio/core/movements.h"
#include "studio/core/particles.h"
#include "studio/core/sounds.h"
#include "studio/core/talk.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <optional>
#include <random>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace starspeed::studio {

namespace fs = std::filesystem;
using json = nlohmann::ordered_json;

namespace {

/// The most ids kept as looked at last.
constexpr std::size_t most_recent = 24;

bool in_folder(std::string_view path, std::string_view folder, std::string_view ending) {
    return path.starts_with(folder) && path.ends_with(ending) &&
           path.size() > folder.size() + ending.size();
}

std::string stem_in(std::string_view path, std::string_view folder, std::string_view ending) {
    return std::string(path.substr(folder.size(), path.size() - folder.size() - ending.size()));
}

std::string leaf(const std::string& path) {
    const auto slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string text_in(const json& of, const char* key) {
    const auto found = of.is_object() ? of.find(key) : of.end();
    return of.is_object() && found != of.end() && found->is_string() ? found->get<std::string>()
                                                                     : std::string();
}

/// The JSON of the pack's file `path` (null: it is not there or cannot be read).
json doc_of(const project& pack, const std::string& path) {
    const auto text = pack.read(path);
    if (!text || !*text)
        return json();
    auto read = parse_json(**text);
    return read ? std::move(*read) : json();
}

// ---- the lists -----------------------------------------------------------------------------

void add_models(const project& pack, const std::set<std::string>& files, resource_list& out) {
    for (const auto& path : files) {
        if (!in_folder(path, "models/", ".json"))
            continue;
        const auto set = stem_in(path, "models/", ".json");
        const json doc = doc_of(pack, path);
        const json meshes = doc.is_object() ? doc.value("meshes", json()) : json();
        if (set.find('/') != std::string::npos || !meshes.is_array())
            continue;
        for (const auto& mesh : meshes) {
            const auto name = text_in(mesh, "name");
            if (name.empty())
                continue;
            resource one{"model", set + ":" + name, name, {}, 0, {}, {}};
            for (const char* key : {"file", "ball"})
                if (const auto file = text_in(mesh, key);
                    !file.empty() && files.contains("models/" + file))
                    one.files.push_back("models/" + file);
            one.files.push_back(path);
            if (mesh.contains("radius") && mesh["radius"].is_number())
                one.radius = static_cast<int>(
                    std::clamp(mesh["radius"].get<double>(), 0.0, 1'000'000'000.0));
            out.all.push_back(std::move(one));
        }
    }
}

void add_sounds(studio_session& on, const std::set<std::string>& files, resource_list& out) {
    const auto list = run_command(on, "sound.list", json::object());
    if (!list)
        out.troubles.push_back(list.error().message);
    const json doc = doc_of(on.pack, "cues.json");
    const json cues = doc.is_object() ? doc.value("cues", json()) : json();
    std::set<std::string> named;
    for (const char* key : {"sounds", "music"})
        for (const auto& cue : list ? (*list)[key] : json::array()) {
            const auto name = cue.get<std::string>();
            resource one{key[0] == 'm' ? "music" : "sound", name, name, {}, 0, {}, {}};
            const json sources = cues.is_object() && cues.contains(name) && cues[name].is_object()
                                     ? cues[name].value("sources", json())
                                     : json();
            if (sources.is_array())
                for (const auto& source : sources)
                    for (const char* from : {"recording", "midi", "mt32"})
                        if (const auto file = text_in(source, from); files.contains(file)) {
                            one.files.push_back(file);
                            named.insert(file);
                        }
            one.files.push_back("cues.json");
            out.all.push_back(std::move(one));
        }
    // (A recording no cue names is no sound of the game's yet, but it can be heard.)
    for (const auto& path : files)
        for (const char* ending : {".wav", ".ogg", ".flac", ".mp3"})
            if (path.ends_with(ending) && !path.starts_with("tools/") &&
                !path.starts_with("tests/") && !named.contains(path))
                out.all.push_back({path.starts_with("music/") ? "music" : "sound",
                                   path,
                                   leaf(path),
                                   {path},
                                   0,
                                   {},
                                   {}});
}

void add_movements(const project& pack, const std::set<std::string>& files, resource_list& out) {
    const auto list = movement_list(pack);
    if (!list) {
        out.troubles.push_back(list.error().message);
        return;
    }
    std::map<std::string, resource> newest; // (a later version stands in for the earlier ones)
    for (const auto& one : *list) {
        const auto name = text_in(one, "name"), title = text_in(one, "title");
        newest[name] = {
            "movement", name, title.empty() ? name : title, {}, 0, text_in(one, "moves"), {}};
    }
    for (auto& [name, one] : newest) {
        if (!name.starts_with("starspeed."))
            for (const auto& path : files)
                if (in_folder(path, "scripts/movements/", ".lua"))
                    if (const auto text = pack.read(path);
                        text && *text && (*text)->find("\"" + name + "\"") != std::string::npos)
                        one.files.push_back(path);
        out.all.push_back(std::move(one));
    }
}

void add_particles(const project& pack, resource_list& out) {
    const json doc = doc_of(pack, particles_file);
    if (doc.is_object())
        for (const auto& [name, kind] : doc.items())
            out.all.push_back({"particle", name, name, {particles_file}, 0, {}, {}});
}

void add_systems(const project& pack, const std::set<std::string>& files, resource_list& out) {
    std::set<std::string> known;
    for (const auto& path : files) {
        if (!in_folder(path, "clusters/", ".json"))
            continue;
        const json doc = doc_of(pack, path);
        const json systems = doc.is_object() ? doc.value("systems", json()) : json();
        if (systems.is_array())
            for (const auto& system : systems)
                if (const auto title = text_in(system, "name"), id = text_in(system, "id"),
                    name = id.empty() ? title : id;
                    !name.empty() && known.insert(name).second)
                    out.all.push_back({"system", name, title, {path}, 0, {}, {}});
    }
}

// ---- what names what -------------------------------------------------------------------------

/// The texts of one file: each value with the key it is under (Lua's: what is before its `=`).
struct named_in {
    std::unordered_map<std::string, std::set<std::string>> values;
    bool lua = false;
};

void collect(const json& of, const std::string& key, named_in& out) {
    if (of.is_object())
        for (const auto& [inner, value] : of.items()) {
            out.values[inner].insert("/key");
            collect(value, inner, out);
        }
    else if (of.is_array())
        for (const auto& value : of)
            collect(value, key, out);
    else if (of.is_string())
        out.values[of.get<std::string>()].insert(key);
}

/// The key of the `effect` a Lua script gives to a call of `burst`.
constexpr const char* burst_key = "/burst";

/// What is called with the bracket at `at` of a Lua script, as `burst` in `s.burst{` (empty:
/// nothing is).
std::string called_at(std::string_view text, std::size_t at) {
    while (at > 0 && std::isspace(static_cast<unsigned char>(text[at - 1])))
        --at;
    const auto end = at;
    while (at > 0 &&
           (std::isalnum(static_cast<unsigned char>(text[at - 1])) || text[at - 1] == '_'))
        --at;
    return std::string(text.substr(at, end - at));
}

/// The name in `NAME = ` right before `at` of a Lua script (empty: something else is there).
std::string key_before(std::string_view text, std::size_t at) {
    const auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    const auto back = [&] {
        while (at > 0 && blank(text[at - 1]))
            --at;
    };
    back();
    if (at == 0 || text[at - 1] != '=')
        return {};
    --at;
    back();
    const auto end = at;
    while (at > 0 &&
           (std::isalnum(static_cast<unsigned char>(text[at - 1])) || text[at - 1] == '_'))
        --at;
    return std::string(text.substr(at, end - at));
}

/// The texts between quotes of a Lua script, what is said in comments left out.
void collect_lua(std::string_view text, named_in& out) {
    out.lua = true;
    // (What each bracket not yet closed belongs to; a table alone in brackets is the call's too.)
    std::vector<std::string> calls;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '-' && text.substr(i, 4) == "--[[") {
            i = std::min(text.find("]]", i), text.size() - 1);
        } else if (c == '-' && text.substr(i, 2) == "--") {
            i = std::min(text.find('\n', i), text.size() - 1);
        } else if (c == '(' || c == '{') {
            auto called = called_at(text, i);
            if (c == '{' && called.empty() && !calls.empty() &&
                text.substr(0, i).find_last_not_of(" \t\r\n") != std::string_view::npos &&
                text[text.substr(0, i).find_last_not_of(" \t\r\n")] == '(')
                called = calls.back();
            calls.push_back(std::move(called));
        } else if (c == ')' || c == '}') {
            if (!calls.empty())
                calls.pop_back();
        } else if (c == '"' || c == '\'') {
            const std::string key = key_before(text, i);
            std::string held;
            for (++i; i < text.size() && text[i] != c && text[i] != '\n'; ++i) {
                if (text[i] == '\\' && i + 1 < text.size())
                    ++i;
                held += text[i];
            }
            out.values[held].insert(key);
            if (key == "effect" && !calls.empty() && calls.back() == "burst")
                out.values[held].insert(burst_key);
        }
    }
}

bool one_of(const std::string& key, std::initializer_list<std::string_view> keys) {
    return std::ranges::find(keys, key) != keys.end();
}

/// Whether the file `path` with the texts `in` names `what`.
bool names(const named_in& in, const std::string& path, const resource& what) {
    const auto under = [&](const std::string& value, const auto& takes) {
        const auto found = in.values.find(value);
        return found != in.values.end() && (in.lua || std::ranges::any_of(found->second, takes));
    };
    const auto anywhere = [](const std::string&) { return true; };
    // (Words that are another thing's own name, or are for the player to read, name no file.)
    const auto a_file = [](const std::string& key) {
        return !one_of(key, {"/key", "id", "name", "text", "words", "species", "say", "title"});
    };
    if (what.kind == "model") {
        if (under(what.name, anywhere))
            return true;
        const auto colon = what.name.find(':');
        const auto set = what.name.substr(0, colon), mesh = what.name.substr(colon + 1);
        if (in.lua)
            return false;
        if (set.starts_with("fleet.") &&
            under(set.substr(6), [](const std::string& key) { return key == "fleet_files"; }))
            return true;
        // (The game's own tables call a model by its mesh alone.)
        return (path.starts_with("content/") || path.starts_with("rules/") ||
                path.starts_with("layouts/")) &&
               under(mesh, [&](const std::string& key) {
                   return key == "/key" ? path.starts_with("content/") : a_file(key);
               });
    }
    if (what.kind == "picture") {
        const auto bare = what.name.substr(0, what.name.size() - 4);
        if (under(what.name, a_file) || under(bare, a_file))
            return true;
        if (!what.name.starts_with("pictures/"))
            // (A 2D scene names the picture beside it.)
            return path.starts_with("scenes/2d/") && under(leaf(what.name), a_file);
        const auto inside = bare.substr(9);
        return !path.starts_with("scenes/2d/") && !path.starts_with("sprites/") &&
               !path.starts_with("dialog/") &&
               (under(inside, a_file) || under(inside + ".png", a_file));
    }
    if (what.kind == "particle") {
        const auto found = in.values.find(what.name);
        return found != in.values.end() && found->second.contains(in.lua ? burst_key : "effect");
    }
    if (what.kind == "sprite")
        return under(what.name, [&](const std::string& key) {
            return key.find("sprite") != std::string::npos || key == "costume";
        });
    if (what.kind == "room")
        return under(what.name,
                     [](const std::string& key) { return one_of(key, {"room", "rooms"}); });
    if (what.kind == "scene")
        return under(what.name, [](const std::string& key) {
            return one_of(key, {"scene", "scene3d", "scenes", "opening"});
        });
    if (what.kind == "conversation")
        return path == "dialog/conversations.json"
                   ? under(what.name, [](const std::string& key) { return key == "graph"; })
                   : in.lua && under(what.name, anywhere);
    if (what.kind == "encounter")
        return under(what.name,
                     [](const std::string& key) { return one_of(key, {"encounter", "improves"}); });
    if (what.kind == "script") {
        auto module = what.name.substr(0, what.name.size() - 4);
        std::ranges::replace(module, '/', '.');
        return under(what.name, anywhere) || (in.lua && under(module, anywhere));
    }
    return under(what.name, anywhere); // (cues, movements and systems have names of their own)
}

/// The files the marks are in, each a list of ids. (Two, so that looking at a resource never writes
/// over a star given meanwhile by an agent or another window.)
constexpr const char* starred_file = "starred.json";
constexpr const char* recent_file = "recent.json";

/// Writes one of them.
core::result<void> write_ids(const project& pack, const char* name,
                             const std::vector<std::string>& ids) {
    const auto to = pack.state_dir() / name;
    std::error_code error;
    fs::create_directories(to.parent_path(), error);
    // (Written beside it first, so that it is never half there, under a name no other program
    // writes to.)
    auto beside = to;
    beside += "." + std::to_string(std::random_device{}()) + ".new";
    {
        std::ofstream out(beside, std::ios::binary);
        out << json(ids).dump(2, ' ', false, json::error_handler_t::replace) << "\n";
        out.close();
        if (!out)
            error = std::make_error_code(std::errc::io_error);
    }
    if (!error)
        fs::rename(beside, to, error);
    if (error) {
        std::error_code ignored;
        fs::remove(beside, ignored);
        const auto told = to.u8string();
        return core::fail(core::errc::io,
                          "The studio could not write down what is starred and what was looked at, "
                          "in " +
                              std::string(told.begin(), told.end()) +
                              ". Check that you may write to that folder.");
    }
    return {};
}

} // namespace

bool is_read(const std::string& path) {
    if (path.find('/') == std::string::npos)
        return path.ends_with(".lua") || (path.ends_with(".json") && path != "cues.json");
    if (path.ends_with(".lua"))
        return !path.starts_with("tools/") && !path.starts_with("tests/");
    if (!path.ends_with(".json"))
        return false;
    for (const std::string_view folder :
         {"content/", "rules/", "layouts/", "scenes/2d/", "scenes/3d/", "rooms/", "dialog/",
          "words/", "encounters/", "sequences/", "clusters/", "sprites/", "bodies/", "fonts/"})
        if (path.starts_with(folder))
            return true;
    return false;
}

const resource* resource_list::find(std::string_view id) const {
    const auto found = std::ranges::find_if(all, [&](const resource& r) { return r.id() == id; });
    return found == all.end() ? nullptr : &*found;
}

resource_list resources_of(studio_session& on) {
    resource_list out;
    const project& pack = on.pack;
    const auto listed = pack.files();
    const std::set<std::string> files(listed.begin(), listed.end());

    if (const auto scenes = run_command(on, "pack.list", {{"kind", "scenes"}}); !scenes) {
        out.troubles.push_back(scenes.error().message);
    } else {
        for (const auto& scene : (*scenes)["scenes"]) {
            const auto name = text_in(scene, "name");
            resource one{"scene", name, name, {}, 0, {}, {}};
            for (const char* key : {"set", "script"})
                if (const auto file = text_in(scene, key); !file.empty())
                    one.files.push_back(file);
            out.all.push_back(std::move(one));
        }
    }
    add_models(pack, files, out);
    add_particles(pack, out);
    for (const auto& path : files)
        if (in_folder(path, "pictures/", ".png") || in_folder(path, "scenes/2d/", ".png"))
            out.all.push_back({"picture", path, leaf(path), {path}, 0, {}, {}});
    for (const auto& path : files)
        if (in_folder(path, "sprites/", ".json")) {
            const auto name = stem_in(path, "sprites/", ".json");
            resource one{"sprite", name, name, {path}, 0, {}, {}};
            const auto doc = doc_of(pack, path);
            for (const char* key : {"sheet", "dye_mask"})
                if (const auto picture = "sprites/" + text_in(doc, key); files.contains(picture))
                    one.files.push_back(picture);
            out.all.push_back(std::move(one));
        }
    add_sounds(on, files, out);
    add_movements(pack, files, out);
    for (const auto& path : files)
        if (in_folder(path, "rooms/", ".json")) {
            const auto name = stem_in(path, "rooms/", ".json");
            resource one{"room", name, name, {path}, 0, {}, {}};
            if (const auto script = "scripts/studio/room_" + name + ".lua"; files.contains(script))
                one.files.push_back(script);
            const auto picture = "pictures/" + text_in(doc_of(pack, path), "backdrop") + ".png";
            if (files.contains(picture))
                one.backdrop = picture;
            out.all.push_back(std::move(one));
        }
    if (const auto talks = talk::list(pack); !talks) {
        out.troubles.push_back(talks.error().message);
    } else {
        for (const auto& talk : *talks) {
            resource one{"conversation", talk.name, talk.name, {}, 0, {}, {}};
            for (const auto& file : {talk.graph_file, talk.words_file})
                if (files.contains(file))
                    one.files.push_back(file);
            out.all.push_back(std::move(one));
        }
    }
    for (const auto& path : files)
        if (in_folder(path, "encounters/", ".json")) {
            const auto name = stem_in(path, "encounters/", ".json");
            out.all.push_back({"encounter", name, name, {path}, 0, {}, {}});
        }
    add_systems(pack, files, out);
    for (const auto& path : files)
        if (path.ends_with(".lua") && !path.starts_with("tools/") && !path.starts_with("tests/"))
            out.all.push_back({"script", path, leaf(path), {path}, 0, {}, {}});

    const auto rank = [](const resource& r) {
        return std::ranges::find(resource_kinds, r.kind) - std::begin(resource_kinds);
    };
    std::ranges::stable_sort(out.all, [&](const resource& a, const resource& b) {
        return std::pair(rank(a), a.name) < std::pair(rank(b), b.name);
    });
    return out;
}

core::result<resource> resource_called(const resource_list& list, const std::string& name) {
    if (const auto* const found = list.find(name))
        return *found;
    std::vector<const resource*> same;
    for (const auto& one : list.all)
        if (one.name == name || (one.kind == "model" && one.title == name))
            same.push_back(&one);
    if (same.size() == 1)
        return *same.front();
    if (same.empty())
        return core::fail(core::errc::not_found,
                          "The pack has nothing called '" + name +
                              "'. A resource is called by its kind and its name, for example "
                              "model:ships:tug. The command resource.list lists them.");
    std::string ids;
    for (const auto* const one : same)
        ids += (ids.empty() ? "" : ", ") + one->id();
    return core::fail(core::errc::invalid, "The pack has more than one thing called '" + name +
                                               "'. Say which of these is meant: " + ids + ".");
}

namespace {

/// Whose each file is: a script that registers scenes is theirs.
std::map<std::string, std::vector<std::string>> owners_of(const resource_list& list) {
    std::map<std::string, std::vector<std::string>> owners;
    for (const auto& one : list.all)
        if (one.kind == "scene" || one.kind == "room" || one.kind == "conversation" ||
            one.kind == "encounter" || one.kind == "sprite")
            for (const auto& file : one.files)
                owners[file].push_back(one.id());
    for (const auto& one : list.all)
        if (one.kind == "script" && !owners.contains(one.name))
            owners[one.name].push_back(one.id());
    return owners;
}

/// The texts of one of the pack's files (none: the game does not read it, or it cannot be read).
std::optional<named_in> texts_of(const project& pack, const std::string& path) {
    if (!is_read(path))
        return std::nullopt;
    const auto text = pack.read(path);
    if (!text || !*text)
        return std::nullopt;
    named_in in;
    if (path.ends_with(".lua")) {
        collect_lua(**text, in);
    } else {
        const auto read = parse_json(**text);
        if (!read)
            return std::nullopt;
        collect(*read, {}, in);
    }
    return in;
}

} // namespace

std::map<std::string, std::vector<std::string>> sounds_named(const project& pack,
                                                             const resource_list& list) {
    const auto owners = owners_of(list);
    std::map<std::string, std::vector<std::string>> out;
    for (const auto& path : pack.files()) {
        const auto in = texts_of(pack, path);
        if (!in)
            continue;
        for (const auto& [text, keys] : in->values) {
            // (A key of an object is no sound's name: only what it holds is.)
            if (kind_of_sound(text).empty() || (keys.size() == 1 && keys.contains("/key")))
                continue;
            auto& users = out[text];
            const auto owned = owners.find(path);
            for (const auto& user :
                 owned == owners.end() ? std::vector<std::string>{path} : owned->second)
                if (std::ranges::find(users, user) == users.end())
                    users.push_back(user);
        }
    }
    for (auto& [name, users] : out)
        std::ranges::sort(users);
    return out;
}

std::map<std::string, std::vector<std::string>> uses_of(const project& pack,
                                                        const resource_list& list) {
    const auto owners = owners_of(list);
    std::map<std::string, std::vector<std::string>> out;
    for (const auto& path : pack.files()) {
        const auto texts = texts_of(pack, path);
        if (!texts)
            continue;
        const auto& in = *texts;
        for (const auto& one : list.all) {
            if (std::ranges::find(one.files, path) != one.files.end() || !names(in, path, one))
                continue;
            auto& users = out[one.id()];
            const auto owned = owners.find(path);
            for (const auto& user :
                 owned == owners.end() ? std::vector<std::string>{path} : owned->second)
                if (std::ranges::find(users, user) == users.end())
                    users.push_back(user);
        }
    }
    // (The models' looks say which of them gives which particles off.)
    if (const auto looks = looks_of(pack))
        for (const auto& [entry, emitters] : looks->emitters)
            for (const auto& emitter : emitters) {
                const auto kind = out.find("particle:" + emitter.effect);
                if (kind == out.end())
                    continue;
                auto& users = kind->second;
                std::erase(users, looks_file);
                for (const auto& one : list.all)
                    if (one.kind == "model" && entry_of(looks->emitters, one.name) == entry &&
                        std::ranges::find(users, one.id()) == users.end())
                        users.push_back(one.id());
            }
    for (auto& [id, users] : out)
        std::ranges::sort(users);
    return out;
}

std::set<std::string> bursts_in(std::string_view script) {
    named_in in;
    collect_lua(script, in);
    std::set<std::string> out;
    for (const auto& [value, keys] : in.values)
        if (keys.contains(burst_key))
            out.insert(value);
    return out;
}

bool can_be_marked(const std::string& id) {
    try {
        static_cast<void>(json(id).dump());
        return true;
    } catch (const json::exception&) {
        return false;
    }
}

core::result<resource_marks> read_marks(const project& pack) {
    resource_marks out;
    for (const auto& [name, list] :
         {std::pair{starred_file, &out.starred}, std::pair{recent_file, &out.recent}}) {
        const auto text = read_text(pack.state_dir() / name);
        if (!text)
            return std::unexpected(text.error());
        const json doc = *text ? json::parse(**text, nullptr, false) : json();
        if (doc.is_array())
            for (const auto& one : doc)
                if (one.is_string())
                    list->push_back(one.get<std::string>());
    }
    return out;
}

core::result<void> write_starred(const project& pack, const std::vector<std::string>& ids) {
    return write_ids(pack, starred_file, ids);
}

core::result<resource_marks> looked_at(const project& pack, const std::string& id) {
    auto marks = read_marks(pack);
    if (!marks || !can_be_marked(id))
        return marks;
    std::erase(marks->recent, id);
    marks->recent.insert(marks->recent.begin(), id);
    marks->recent.resize(std::min(marks->recent.size(), most_recent));
    if (const auto ok = write_ids(pack, recent_file, marks->recent); !ok)
        return std::unexpected(ok.error());
    return marks;
}

} // namespace starspeed::studio
