// The commands of rooms: what a room holds, what a click on a thing does and what happens by
// itself. A set file made by something else is left as it is (studio/core/room_model.h).

#include "games/wide/room/room_base.h"
#include "games/wide/room/room_set.h"
#include "studio/core/command_table.h"
#include "studio/core/json_edit.h"
#include "studio/core/preview.h"
#include "studio/core/room_model.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::studio {

namespace fs = std::filesystem;
namespace rooms = games::room;
using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

std::string text_arg(const json& args, const char* key) {
    return args.contains(key) && args[key].is_string() ? args[key].get<std::string>()
                                                       : std::string();
}

/// A room's set, script and things, as the commands look at them.
struct room_view {
    std::string name, path, text;
    json set;
    std::optional<std::string> made_by;
    room_scripts_of scripts;
    bool added() const { return !scripts.hand.empty(); }
    /// The things the studio's script adds.
    json extra() const { return scripts.data.value("objects", json::array()); }
};

/// The list of `set` (objects, actors or entries) that has `id` (empty: none).
std::string list_of(const json& set, const std::string& id,
                    std::initializer_list<const char*> lists = {"objects", "actors"}) {
    for (const char* list : lists)
        for (const auto& one : set.value(list, json::array()))
            if (one.value("id", std::string()) == id)
                return list;
    return {};
}

core::result<room_view> look(const project& pack, const std::string& name) {
    if (!rooms::room_name(name))
        return refuse("'" + name +
                      "' cannot be a room's name. A name has 1 to 24 lower case letters, digits "
                      "and '_', and starts with a letter, for example chandlery.");
    room_view out;
    out.name = name;
    out.path = rooms::set_path(name);
    const auto text = pack.read(out.path);
    if (!text)
        return std::unexpected(text.error());
    if (!*text)
        return core::fail(core::errc::not_found,
                          "The pack has no room named " + name +
                              ". The command pack.list kind=rooms shows the rooms it has.");
    out.text = **text;
    // (Only a set the game reads: what follows relies on its values being of their kinds.)
    if (const auto read = rooms::read_set(out.text, out.path); !read)
        return refuse("The room cannot be shown, because the game does not read its set file. " +
                      read.error().message);
    auto set = parse_json(out.text);
    if (!set)
        return refuse(out.path + ": " + set.error().message);
    out.set = std::move(*set);
    out.made_by = room_made_by(pack, out.path, out.text);
    auto scripts = scripts_of_room(pack, name);
    if (!scripts)
        return std::unexpected(scripts.error());
    out.scripts = std::move(*scripts);
    return out;
}

std::vector<std::string> actor_ids(const room_view& room) {
    std::vector<std::string> out;
    for (const auto& one : room.set.value("actors", json::array()))
        out.push_back(one.value("id", std::string()));
    return out;
}

bool has_player(const room_view& room) {
    return std::ranges::any_of(room.set.value("actors", json::array()),
                               [](const json& one) { return one.value("player", false); });
}

/// The object or actor `id`, of the set or added by the studio (null: none).
json thing(const room_view& room, const std::string& id) {
    for (const char* list : {"objects", "actors"})
        for (const auto& one : room.set.value(list, json::array()))
            if (one.value("id", std::string()) == id)
                return one;
    for (const auto& one : room.extra())
        if (one.value("id", std::string()) == id)
            return one;
    return {};
}

/// Holds the changed files as one step, and says which changed, after what `more` says.
result hold_room(studio_session& on, const std::string& command,
                 std::vector<std::pair<std::string, std::string>> after,
                 json more = json::object()) {
    auto held = hold(on, command, std::move(after));
    if (!held)
        return held;
    more["changed"] = (*held)["changed"];
    return more;
}

/// The studio's script of the room as `data` says, to be held.
core::result<std::pair<std::string, std::string>> script_of(const room_view& room,
                                                            const json& data) {
    const std::string path = room_script_path(room.name);
    if (room.scripts.studio && *room.scripts.studio != script_owner::studio)
        return refuse("The studio did not change " + path +
                      ", because it was changed by hand. To have the studio write it again, move "
                      "the file away; what it held is then gone from the room.");
    return std::pair{path,
                     room_script(room.name, data, room.added(), actor_ids(room), has_player(room))};
}

/// The format a set file needs for what it holds.
int format_needed(const json& set) {
    int need = 1;
    if (set.contains("walkable") || set.contains("walk_behinds") || set.contains("scale") ||
        set.contains("actors"))
        need = 2;
    for (const auto& one : set.value("objects", json::array())) {
        if (one.contains("walk_to") || one.contains("facing") || one.contains("baseline"))
            need = std::max(need, 2);
        if (one.contains("exit"))
            need = 3;
    }
    if (set.contains("entries"))
        need = 3;
    if (set.contains("windows"))
        need = 4;
    if (set.contains("emitters"))
        need = 5;
    return need;
}

core::result<std::string> with_format(std::string text) {
    const auto set = parse_json(text);
    if (!set)
        return std::unexpected(set.error());
    const int need = format_needed(*set);
    if (set->value("format", 1) >= need)
        return text;
    return json_set(text, "format", need);
}

std::string not_the_studios(const room_view& room) {
    const bool tiled = room.made_by && room.made_by->ends_with(".tmj");
    return "The studio did not change " + room.path + ", because it is made " +
           (tiled ? "from the Tiled map " : "by ") + *room.made_by + ". " +
           (tiled ? "Change it in Tiled and import it again"
                  : "Change the generator and run it again") +
           ". Or take this file over with the command room.take_over, which marks it as improved "
           "so that it is not made again over your changes, or make a copy with room.copy.";
}

/// `values` laid over the record `one`; a value of null takes its key away.
json laid_over(json one, const json& values) {
    for (const auto& [key, value] : values.items())
        if (value.is_null())
            one.erase(key);
        else
            one[key] = value;
    return one;
}

/// Adds or changes an object, an actor (it has a `costume`) or, with `entry`, an entry.
result set_thing(studio_session& on, const std::string& command, const room_view& room,
                 const std::string& id, const json& values, bool entry) {
    if (!rooms::room_name(id))
        return refuse("'" + id +
                      "' cannot be a thing's name. A name has 1 to 24 lower case letters, digits "
                      "and '_', and starts with a letter, for example brass_lamp.");
    if (values.contains("id"))
        return refuse("A thing's id cannot be changed. Remove it and add it under the new name.");
    const std::string in = entry ? list_of(room.set, id, {"entries"}) : list_of(room.set, id);

    // (Into the studio's script, where the set file is not the studio's to change, or where the
    // studio added the thing there.)
    const bool in_script =
        !entry && in.empty() && std::ranges::any_of(room.extra(), [&](const json& one) {
            return one.value("id", std::string()) == id;
        });
    if (room.made_by || in_script) {
        if (!in.empty() || entry || values.contains("costume") || values.contains("exit"))
            return refuse(not_the_studios(room) +
                          " The studio can add new objects to this room, and say what a click on "
                          "them does.");
        json data = room.scripts.data;
        json extra = room.extra();
        auto found = std::ranges::find_if(
            extra, [&](const json& one) { return one.value("id", std::string()) == id; });
        json one = found == extra.end() ? json{{"id", id}} : *found;
        one = laid_over(one, values);
        if (const auto read = rooms::read_object(nlohmann::json::parse(one.dump()), room.path, id);
            !read)
            return refuse("The object was not changed. " + read.error().message);
        if (found == extra.end())
            extra.push_back(one);
        else
            *found = one;
        data["objects"] = extra;
        const auto script = script_of(room, data);
        if (!script)
            return std::unexpected(script.error());
        return hold_room(on, command, {*script}, {{"in", "script"}});
    }

    std::string text = room.text;
    const std::string list = !in.empty()                  ? in
                             : entry                      ? "entries"
                             : values.contains("costume") ? "actors"
                                                          : "objects";
    if (in.empty()) {
        json added = laid_over(json{{"id", id}}, values);
        if (!room.set.contains(list)) {
            auto made = json_set(text, list, json::array());
            if (!made)
                return std::unexpected(made.error());
            text = std::move(*made);
        }
        auto made = json_set(text, list + "/-", added);
        if (!made)
            return std::unexpected(made.error());
        text = std::move(*made);
    } else {
        for (const auto& [key, value] : values.items()) {
            if (key.find('/') != std::string::npos)
                return refuse("'" + key + "' is not a key of a room's object.");
            const std::string place = list + "/" + id + "/" + key;
            if (value.is_null() && !json_at(text, place))
                continue;
            auto made = value.is_null() ? json_remove(text, place) : json_set(text, place, value);
            if (!made)
                return std::unexpected(made.error());
            text = std::move(*made);
        }
    }
    auto formed = with_format(std::move(text));
    if (!formed)
        return std::unexpected(formed.error());
    return hold_room(on, command, {{room.path, std::move(*formed)}}, {{"in", "set"}});
}

/// Refused where a click or a trigger the studio wrote names `id`, which is to be taken away:
/// the room's script would then not run.
core::result<void> not_named_in_steps(const room_view& room, const json& data,
                                      const std::string& id) {
    // (The pilot is also named by "pilot", and by saying nothing about who.)
    const json of = thing(room, id);
    const bool pilot = of.is_object() && of.value("player", false);
    const auto names = [&](const json& step) {
        for (const char* key : {"by", "who", "of", "with"}) {
            const std::string named = step.value(key, std::string());
            if (named == id || (pilot && named == "pilot"))
                return true;
        }
        const std::string what = step.value("do", std::string());
        return pilot && (((what == "face" || what == "walk") && !step.contains("who")) ||
                         (what == "say" && !step.contains("by")));
    };
    const auto judge = [&](const json& steps, const std::string& where,
                           const char* command) -> core::result<void> {
        for (std::size_t i = 0; i < steps.size(); ++i)
            if (names(steps[i]))
                return refuse("'" + id + "' was not removed, because step " +
                              std::to_string(i + 1) + " of " + where +
                              " names it and the room's script would then not run. Take that "
                              "step out first with " +
                              command + ".");
        return {};
    };
    for (const auto& [clicked, steps] : data.value("clicks", json::object()).items())
        if (auto ok = judge(steps, "what a click on '" + clicked + "' does", "room.click"); !ok)
            return ok;
    const json triggers = data.value("triggers", json::array());
    for (std::size_t i = 0; i < triggers.size(); ++i)
        if (auto ok = judge(triggers[i].value("steps", json::array()),
                            "trigger " + std::to_string(i + 1), "room.triggers");
            !ok)
            return ok;
    return {};
}

result remove_thing(studio_session& on, const std::string& command, const room_view& room,
                    const std::string& id, bool entry) {
    json data = room.scripts.data;
    const bool said = data.contains("clicks") && data["clicks"].contains(id);
    if (said)
        data["clicks"].erase(id);
    const std::string in = entry ? list_of(room.set, id, {"entries"}) : list_of(room.set, id);
    if (!entry) {
        if (auto ok = not_named_in_steps(room, data, id); !ok)
            return std::unexpected(ok.error());
        // (A script of the studio's that was changed by hand is not read step by step.)
        if (!in.empty() && room.scripts.studio && *room.scripts.studio != script_owner::studio) {
            const std::string own = room_script_path(room.name);
            const auto script = on.pack.read(own);
            if (!script)
                return std::unexpected(script.error());
            if (*script && ((*script)->find("\"" + id + "\"") != std::string::npos ||
                            (*script)->find("'" + id + "'") != std::string::npos))
                return refuse("'" + id + "' was not removed, because " + own +
                              " names it and would then not run. Take the name out of the script "
                              "first.");
        }
    }
    if (in.empty()) {
        json extra = room.extra();
        const auto found = std::ranges::find_if(
            extra, [&](const json& one) { return one.value("id", std::string()) == id; });
        if (found == extra.end() || entry)
            return core::fail(core::errc::not_found,
                              "The room " + room.name + " has nothing named '" + id +
                                  "'. The command room.info lists what it has.");
        extra.erase(found);
        data["objects"] = extra;
        const auto script = script_of(room, data);
        if (!script)
            return std::unexpected(script.error());
        return hold_room(on, command, {*script});
    }
    if (room.made_by)
        return refuse(not_the_studios(room));
    if (!room.scripts.hand.empty()) {
        const auto script = on.pack.read(room.scripts.hand);
        if (!script)
            return std::unexpected(script.error());
        if (*script && ((*script)->find("\"" + id + "\"") != std::string::npos ||
                        (*script)->find("'" + id + "'") != std::string::npos))
            return refuse("'" + id + "' was not removed, because " + room.scripts.hand +
                          " names it and would then not run. Take the name out of the script "
                          "first.");
    }
    auto made = json_remove(room.text, in + "/" + id);
    if (!made)
        return std::unexpected(made.error());
    // (A list of entries may not be empty.)
    if (in == "entries" && room.set["entries"].size() == 1) {
        made = json_remove(room.text, "entries");
        if (!made)
            return std::unexpected(made.error());
    }
    std::vector<std::pair<std::string, std::string>> after{{room.path, std::move(*made)}};
    if (said) {
        const auto script = script_of(room, data);
        if (!script)
            return std::unexpected(script.error());
        after.push_back(*script);
    }
    return hold_room(on, command, std::move(after));
}

// ---- steps ---------------------------------------------------------------------------------

struct step_key {
    std::string_view name;
    bool needed;
};

const std::map<std::string_view, std::vector<step_key>>& step_kinds() {
    static const std::map<std::string_view, std::vector<step_key>> kinds{
        {"say", {{"text", true}, {"by", false}}},
        {"face", {{"facing", true}, {"who", false}}},
        {"walk", {{"to", true}, {"who", false}}},
        {"state", {{"of", true}, {"state", true}}},
        {"play", {{"of", true}, {"tag", true}, {"wait", false}}},
        {"show", {{"of", true}}},
        {"hide", {{"of", true}}},
        {"sound", {{"cue", true}}},
        {"wait", {{"ticks", true}}},
        {"set", {{"var", true}, {"to", true}}},
        {"go", {{"room", true}, {"entry", false}}},
        {"leave", {}},
        {"talk", {{"with", true}, {"species", true}}}};
    return kinds;
}

/// Refused where `steps` are not steps the room's script can take. `clicked` is the thing whose
/// click they are (empty: a trigger's).
core::result<void> judge_steps(const room_view& room, const json& steps, const std::string& clicked,
                               bool every) {
    if (!steps.is_array() || steps.size() > 200)
        return refuse("The steps must be a list of at most 200 steps, for example "
                      "[{\"do\": \"say\", \"text\": \"A brass lamp.\"}].");
    const bool player = has_player(room);
    const auto known = [&](const std::string& id) {
        return (id == "pilot" && player) || (id == "thing" && !clicked.empty()) ||
               !thing(room, id).is_null();
    };
    for (std::size_t i = 0; i < steps.size(); ++i) {
        const auto& one = steps[i];
        const std::string where = "Step " + std::to_string(i + 1) + ": ";
        const auto kinds = step_kinds();
        const auto kind = one.is_object() && one.contains("do") && one["do"].is_string()
                              ? kinds.find(one["do"].get<std::string>())
                              : kinds.end();
        if (kind == kinds.end())
            return refuse(where + "each step is an object whose \"do\" is one of say, face, walk, "
                                  "state, play, show, hide, sound, wait, set, go, leave and talk, "
                                  "for example {\"do\": \"wait\", \"ticks\": 70}.");
        const std::string what(kind->first);
        for (const auto& [key, value] : one.items())
            if (key != "do" && key != "if" &&
                std::ranges::none_of(kind->second,
                                     [&](const step_key& k) { return k.name == key; }))
                return refuse(where + "a " + what + " step has nothing called '" + key + "'.");
        for (const auto& key : kind->second)
            if (key.needed && !one.contains(std::string(key.name)))
                return refuse(where + "a " + what + " step needs '" + std::string(key.name) + "'.");
        for (const char* key : {"text", "by", "facing", "who", "of", "state", "tag", "cue", "var",
                                "room", "entry", "with"})
            if (one.contains(key) && !one[key].is_string())
                return refuse(where + "'" + key + "' must be text.");
        for (const char* key : {"ticks", "species"})
            if (one.contains(key) &&
                (!one[key].is_number_integer() || one[key] < 0 || one[key] > 1000000))
                return refuse(where + "'" + key + "' must be a whole number from 0 to 1000000.");
        if (what == "set" && !one["to"].is_number_integer())
            return refuse(where + "'to' must be a whole number.");
        if (one.contains("wait") && !one["wait"].is_boolean())
            return refuse(where + "'wait' must be true or false.");
        for (const char* key : {"by", "who", "of", "with"})
            if (one.contains(key) && !known(one[key].get<std::string>()))
                return refuse(where + "the room has nothing named '" + one[key].get<std::string>() +
                              "'. The command room.info lists what it has.");
        if (what == "say" &&
            (one["text"].get<std::string>().empty() ||
             !rooms::letters_within(one["text"].get<std::string>(), rooms::ceilings::letters)))
            return refuse(where + "the words must be 1 to " + rooms::text_ceiling() + ".");
        if (what == "say" && !one.contains("by") && !player && clicked.empty())
            return refuse(where + "the room has no pilot, so say who speaks with 'by'.");
        if (one.contains("who") == false && (what == "face" || what == "walk") && !player)
            return refuse(where + "the room has no pilot, so name an actor with 'who'.");
        if (what == "face" && !rooms::facing_of(one["facing"].get<std::string>()))
            return refuse(where + "'facing' must be one of s, sw, w, nw, n, ne, e and se.");
        if (what == "walk" &&
            (!one["to"].is_array() || one["to"].size() != 2 || !one["to"][0].is_number_integer() ||
             !one["to"][1].is_number_integer()))
            return refuse(where + "'to' must be two whole numbers, for example [400, 300].");
        if (what == "state") {
            const json of =
                thing(room, one["of"].get<std::string>() == "thing" ? clicked
                                                                    : one["of"].get<std::string>());
            const auto name = one["state"].get<std::string>();
            if (!of.contains("states") || !of["states"].contains(name))
                return refuse(where + "'" + one["of"].get<std::string>() +
                              "' has no state named '" + name + "'.");
        }
        if ((what == "talk") && room.added())
            return refuse(where + "the talks of this room are its own script's (" +
                          room.scripts.hand + "), so the studio cannot add one to it.");
        if (every && (what == "talk" || what == "leave" || what == "go" || what == "walk"))
            return refuse(where + "what happens again and again cannot " + what +
                          ". It may say, face, change states, show, hide, play sounds and wait.");
        if (one.contains("if")) {
            const auto& when = one["if"];
            const bool formed =
                when.is_object() && when.contains("var") && when["var"].is_string() &&
                when.size() == 2 &&
                std::ranges::any_of(
                    std::initializer_list<const char*>{"is", "not", "at_least", "below"},
                    [&](const char* op) {
                        return when.contains(op) && when[op].is_number_integer();
                    });
            if (!formed)
                return refuse(where + "'if' must be {\"var\": name, and one of \"is\", \"not\", "
                                      "\"at_least\" or \"below\": a whole number}, for example "
                                      "{\"var\": \"mod.long-ebb.day\", \"at_least\": 30}.");
        }
    }
    return {};
}

result click(studio_session& on, const std::string& command, const room_view& room,
             const std::string& id, const json* steps) {
    const json of = thing(room, id);
    if (of.is_null())
        return core::fail(core::errc::not_found, "The room " + room.name + " has nothing named '" +
                                                     id +
                                                     "'. The command room.info lists what it has.");
    json data = room.scripts.data;
    if (!steps)
        return json{{"steps", data.value("clicks", json::object()).value(id, json::array())}};
    if (auto ok = judge_steps(room, *steps, id, false); !ok)
        return std::unexpected(ok.error());
    if (!steps->empty() && !of.contains("name"))
        return refuse("'" + id +
                      "' has no name, so the pointer does not find it and a click cannot reach it. "
                      "Give it a name first.");
    if (!steps->empty() && of.contains("exit"))
        return refuse("'" + id +
                      "' is a way out (exit), which the game takes before any script. "
                      "Take the exit away first.");
    if (!data.contains("clicks"))
        data["clicks"] = json::object();
    if (steps->empty())
        data["clicks"].erase(id);
    else
        data["clicks"][id] = *steps;
    const auto script = script_of(room, data);
    if (!script)
        return std::unexpected(script.error());
    return hold_room(on, command, {*script});
}

result triggers(studio_session& on, const std::string& command, const room_view& room,
                const json* wanted) {
    json data = room.scripts.data;
    if (!wanted)
        return json{{"triggers", data.value("triggers", json::array())}};
    if (wanted->size() > 64)
        return refuse("A room takes at most 64 triggers from the studio.");
    for (const auto& one : *wanted) {
        const std::string forms =
            "A trigger is {\"when\": \"enter\", \"entry\": name (may be left out), \"first\": "
            "true (may be left out), \"steps\": [...]} or {\"when\": \"every\", \"ticks\": 700, "
            "\"steps\": [...]}.";
        if (!one.is_object() || !one.contains("steps"))
            return refuse(forms);
        const bool every = one.value("when", json()) == json("every");
        if (!every && one.value("when", json()) != json("enter"))
            return refuse(forms);
        for (const auto& [key, value] : one.items()) {
            const bool right = key == "when" || key == "steps" ||
                               (!every && key == "entry" && value.is_string() &&
                                rooms::room_name(value.get<std::string>())) ||
                               (!every && key == "first" && value.is_boolean()) ||
                               (every && key == "ticks" && value.is_number_integer() &&
                                value >= 1 && value <= 1000000);
            if (!right)
                return refuse(forms);
        }
        // (The game's name of the mark, "seen_" and the entry, has at most 24 letters.)
        if (one.value("first", false) && one.value("entry", std::string()).size() > 19)
            return refuse("A trigger with \"first\": true takes an entry whose name has at most "
                          "19 letters, for example \"from_dock\". Give the entry a shorter name, "
                          "or leave \"first\" out.");
        if (auto ok = judge_steps(room, one["steps"], "", every); !ok)
            return std::unexpected(ok.error());
    }
    data["triggers"] = *wanted;
    const auto script = script_of(room, data);
    if (!script)
        return std::unexpected(script.error());
    return hold_room(on, command, {*script});
}

// ---- looking -------------------------------------------------------------------------------

/// Whether a person's script names `id`, and so may answer a click on it.
bool named_in(const std::string& script, const std::string& id) {
    return script.find("\"" + id + "\"") != std::string::npos ||
           script.find("'" + id + "'") != std::string::npos;
}

/// The file `path` of the pack, if it is there.
core::result<std::optional<std::string>> beside(const project& pack, const std::string& path) {
    auto there = pack.read(path);
    if (!there)
        return std::unexpected(there.error());
    return std::move(*there);
}

/// What merging the new version of a generated set file into a person's own would do.
struct merge_plan {
    struct take {
        std::string list, id; ///< a thing of a list; or, with no list, the room's own value `id`
        json value;           ///< what it becomes (null: taken away)
    };
    std::vector<take> takes;
    std::vector<std::string> changed, added, removed; ///< what is taken from the new version
    std::vector<std::string> conflicts;               ///< changed on both sides: yours stay
    bool moved = false; ///< something that is drawn somewhere is elsewhere in the new version

    json told() const {
        return {{"takes", changed},
                {"adds", added},
                {"takes_away", removed},
                {"conflicts", conflicts},
                {"pictures", moved}};
    }
};

/// The thing `id` of the list `list` of `set`, or its own value `id` (null: not there).
json part_of(const json& set, const std::string& list, const std::string& id) {
    if (list.empty())
        return set.value(id, json());
    for (const auto& one : set.value(list, json::array()))
        if (one.value("id", std::string()) == id)
            return one;
    return {};
}

/// The same in meaning, whatever the order of the keys.
bool same(const json& a, const json& b) {
    return nlohmann::json::parse(a.dump()) == nlohmann::json::parse(b.dump());
}

/// Thing by thing: what you did not touch takes the new version; what you changed stays.
merge_plan plan_merge(const json& base, const json& mine, const json& now) {
    merge_plan plan;
    const auto judge = [&](const std::string& list, const std::string& id,
                           const std::string& name) {
        const json was = part_of(base, list, id), yours = part_of(mine, list, id),
                   made = part_of(now, list, id);
        if (same(was, made))
            return;
        for (const char* key : {"at", "area", "baseline", "layer", "walk_to"})
            if (!list.empty() && (was.is_object() || made.is_object()) &&
                !same(was.is_object() ? was.value(key, json()) : json(),
                      made.is_object() ? made.value(key, json()) : json()))
                plan.moved = true;
        if (list.empty() && (id == "walkable" || id == "walk_behinds" || id == "scale"))
            plan.moved = true;
        if (same(yours, made))
            return;
        if (!same(was, yours)) {
            plan.conflicts.push_back(name);
            return;
        }
        plan.takes.push_back({list, id, made});
        (made.is_null() ? plan.removed : was.is_null() ? plan.added : plan.changed).push_back(name);
    };
    for (const std::string list : {"objects", "actors", "entries"}) {
        std::vector<std::string> ids;
        for (const auto* set : {&base, &now, &mine})
            for (const auto& one : set->value(list, json::array()))
                if (const auto id = one.value("id", std::string());
                    std::ranges::find(ids, id) == ids.end())
                    ids.push_back(id);
        for (const auto& id : ids)
            judge(list, id, (list == "entries" ? "the entry " : "") + id);
    }
    std::vector<std::string> keys;
    for (const auto* set : {&base, &now, &mine})
        for (const auto& [key, value] : set->items())
            if (std::ranges::find(keys, key) == keys.end())
                keys.push_back(key);
    for (const auto& key : keys)
        if (key != "format" && key != "objects" && key != "actors" && key != "entries" &&
            key != "made_by" && key != "made_print" && key != "improved_from" &&
            key != "base_print")
            judge("", key, "the room's " + key);
    return plan;
}

result info(const project& pack, const room_view& room) {
    std::string hand;
    if (!room.scripts.hand.empty()) {
        const auto text = pack.read(room.scripts.hand);
        if (!text)
            return std::unexpected(text.error());
        hand = text->value_or(std::string());
    }
    const json clicks = room.scripts.data.value("clicks", json::object());
    json things = json::array(), problems = json::array();
    const bool changed = room.scripts.studio && *room.scripts.studio != script_owner::studio;
    if (changed)
        problems.push_back(room_script_path(room.name) +
                           " was changed by hand, so the studio only reads the room's script.");
    if (room.scripts.hand.empty() && !room.scripts.studio)
        problems.push_back("No script registers this room, so the game cannot enter it. The "
                           "studio writes one as soon as a click or a trigger is given to it.");
    const auto reach = [&](const json& at, const std::string& who) {
        if (at.is_array() && at.size() == 2 &&
            !on_floor(room.set, at[0].get<double>(), at[1].get<double>()))
            problems.push_back(who + " is not on the floor, so the pilot cannot get there.");
    };
    const auto take = [&](const json& one, const char* kind, const char* in) {
        const std::string id = one.value("id", std::string());
        json out{{"id", id}, {"kind", kind}, {"in", in}, {"record", one}};
        json does = json::array();
        if (one.contains("exit"))
            does.push_back("exit");
        if (clicks.contains(id))
            does.push_back("steps");
        if (!hand.empty() && named_in(hand, id))
            does.push_back("script");
        if (one.contains("name") && does.empty()) {
            out["warning"] = "does_nothing";
            problems.push_back("'" + id + "' can be pointed at and does nothing.");
        }
        out["does"] = does;
        if (one.contains("walk_to"))
            reach(one["walk_to"], "Where the pilot stands to use '" + id + "'");
        if (one.contains("exit") && one["exit"].is_object()) {
            const std::string to = one["exit"].value("room", std::string());
            const auto there = pack.read(rooms::set_path(to));
            if (there && !*there)
                problems.push_back("'" + id + "' leads to the room '" + to +
                                   "', which the pack has not.");
        }
        things.push_back(std::move(out));
    };
    for (const auto& one : room.set.value("objects", json::array()))
        take(one, "object", "set");
    for (const auto& one : room.set.value("actors", json::array()))
        take(one, "actor", "set");
    for (const auto& one : room.extra())
        take(one, "object", "script");
    for (const auto& one : room.set.value("entries", json::array()))
        reach(one.value("at", json()), "The entry '" + one.value("id", std::string()) + "'");

    const auto now = beside(pack, room.path + ".new");
    const auto base = beside(pack, room.path + ".base");
    // (What room.merge would do, told before anybody asks for it.)
    json merging;
    if (room.set.contains("improved_from") && now && *now && base && *base &&
        rooms::version_of(**now) != room.set.value("base_print", std::string())) {
        const auto was = parse_json(**base), made = parse_json(**now);
        if (was && made)
            merging = plan_merge(*was, room.set, *made).told();
    }
    if (now && *now && base)
        if (const auto told = rooms::generated_moved_on(room.path, room.text, *base, **now))
            problems.push_back(*told);
    json script{{"hand", room.scripts.hand}, {"studio", room_script_path(room.name)}};
    script["studio_is"] = room.scripts.studio ? std::string(owner_words(*room.scripts.studio))
                                              : std::string("not there");
    return json{{"room", room.name},
                {"file", room.path},
                {"made_by", room.made_by ? json(*room.made_by) : json()},
                {"improved_from", room.set.value("improved_from", json())},
                {"changed_by_hand", rooms::changed_since_made(room.text)},
                {"generated_changed",
                 now && *now && base &&
                     rooms::generated_moved_on(room.path, room.text, *base, **now).has_value()},
                {"script", script},
                {"merge", merging},
                {"set", room.set},
                {"things", things},
                {"clicks", clicks},
                {"triggers", room.scripts.data.value("triggers", json::array())},
                {"problems", problems}};
}

// ---- new rooms -----------------------------------------------------------------------------

/// Refused where the pack has a room, a set file or a script of the name already.
core::result<void> free_name(const project& pack, const std::string& to) {
    if (!rooms::room_name(to))
        return refuse("'" + to +
                      "' cannot be a room's name. A name has 1 to 24 lower case letters, digits "
                      "and '_', and starts with a letter, for example back_room.");
    for (const auto& path : {rooms::set_path(to), room_script_path(to)}) {
        const auto there = pack.read(path);
        if (!there)
            return std::unexpected(there.error());
        if (*there)
            return refuse("The pack already has a file named " + path + ". Choose another name.");
    }
    const auto scripts = scripts_of_room(pack, to);
    if (!scripts)
        return std::unexpected(scripts.error());
    if (!scripts->hand.empty())
        return refuse(scripts->hand + " already registers a room named '" + to +
                      "'. Choose another name.");
    return {};
}

/// The set file `text` without the marks of what made it.
core::result<std::string> without_marks(std::string text, const json& set) {
    for (const char* key : {"made_by", "made_print", "improved_from", "base_print"}) {
        if (!set.contains(key))
            continue;
        auto made = json_remove(text, key);
        if (!made)
            return std::unexpected(made.error());
        text = std::move(*made);
    }
    return text;
}

/// The set file `text` with the things the studio's script adds to the room.
core::result<std::string> with_extras(std::string text, const room_view& room) {
    for (const auto& one : room.extra()) {
        const auto set = parse_json(text);
        if (!set)
            return std::unexpected(set.error());
        if (!set->contains("objects")) {
            auto made = json_set(text, "objects", json::array());
            if (!made)
                return std::unexpected(made.error());
            text = std::move(*made);
        }
        auto made = json_set(text, "objects/-", one);
        if (!made)
            return std::unexpected(made.error());
        text = std::move(*made);
    }
    return text;
}

/// Makes a generated set file a person's: marked as an improved version of what made it, which
/// is then not to write over it. The version it started from is kept beside it.
result take_over(studio_session& on, const std::string& command, const room_view& room) {
    const bool edited = rooms::changed_since_made(room.text);
    const std::string from = room.made_by ? *room.made_by
                             : edited     ? room.set.value("made_by", std::string())
                                          : std::string();
    if (from.empty())
        return refuse("The room " + room.name + " is already yours to change: nothing makes " +
                      room.path + " again.");
    // (Changed by hand before it was taken over: the version it started from is the one its
    // fingerprint names, and is kept only where a copy of that is still about.)
    const std::string origin =
        edited ? room.set.value("made_print", std::string()) : rooms::version_of(room.text);
    std::optional<std::string> base;
    if (!edited)
        base = room.text;
    else
        for (const char* ending : {".base", ".new"}) {
            auto there = beside(on.pack, room.path + ending);
            if (!there)
                return std::unexpected(there.error());
            if (*there && rooms::version_of(**there) == origin) {
                base = std::move(*there);
                break;
            }
        }
    // (Added first, so that the marks stand where the old ones stood or after them.)
    auto marked = json_set(room.text, "improved_from", from);
    if (marked)
        marked = json_set(*marked, "base_print", origin);
    if (!marked)
        return std::unexpected(marked.error());
    for (const char* key : {"made_by", "made_print"}) {
        if (!room.set.contains(key))
            continue;
        auto made = json_remove(*marked, key);
        if (!made)
            return std::unexpected(made.error());
        marked = std::move(*made);
    }
    auto merged = with_extras(std::move(*marked), room);
    if (!merged)
        return std::unexpected(merged.error());
    auto formed = with_format(std::move(*merged));
    if (!formed)
        return std::unexpected(formed.error());
    std::vector<std::pair<std::string, std::string>> after{{room.path, std::move(*formed)}};
    if (base)
        after.emplace_back(room.path + ".base", std::move(*base));
    if (!room.extra().empty()) {
        json data = room.scripts.data;
        data.erase("objects");
        const auto script = script_of(room, data);
        if (!script)
            return std::unexpected(script.error());
        after.push_back(*script);
    }
    return hold_room(on, command, std::move(after), {{"improved_from", from}});
}

/// The person has looked at what the generator makes now: that is the version their own is
/// compared with from here on.
result seen_new(studio_session& on, const std::string& command, const room_view& room) {
    if (!room.set.contains("improved_from"))
        return refuse("The room " + room.name +
                      " is not marked as an improved version. The command room.take_over marks "
                      "it.");
    auto now = beside(on.pack, room.path + ".new");
    if (!now)
        return std::unexpected(now.error());
    if (!*now)
        return refuse("There is no " + room.path +
                      ".new to have looked at. The generator writes it when it is run.");
    auto marked = json_set(room.text, "base_print", rooms::version_of(**now));
    if (!marked)
        return std::unexpected(marked.error());
    return hold_room(on, command,
                     {{room.path, std::move(*marked)}, {room.path + ".base", std::move(**now)}});
}

/// Merges what the generator makes now into a person's own version, thing by thing.
result merge_new(studio_session& on, const std::string& command, const room_view& room) {
    if (!room.set.contains("improved_from"))
        return refuse("The room " + room.name +
                      " is not marked as an improved version, so there is nothing to merge into. "
                      "The command room.take_over marks it.");
    auto now = beside(on.pack, room.path + ".new");
    auto base = beside(on.pack, room.path + ".base");
    if (!now)
        return std::unexpected(now.error());
    if (!base)
        return std::unexpected(base.error());
    if (!*now)
        return refuse("There is no " + room.path +
                      ".new to merge. The generator writes it when it is run.");
    if (!*base || rooms::version_of(**base) != room.set.value("base_print", std::string()))
        return refuse("Nothing was merged, because the version you started from was not kept in " +
                      room.path +
                      ".base, so what you changed cannot be told from what the generator changed. "
                      "Copy what you want by hand, then run room.seen_new.");
    if (rooms::version_of(**now) == rooms::version_of(**base))
        return refuse("There is nothing to merge: what the generator makes is still the version "
                      "you started from.");
    const auto was = parse_json(**base), made = parse_json(**now);
    if (!was || !made)
        return refuse("Nothing was merged, because " + room.path + (was ? ".new" : ".base") +
                      " is not JSON that can be read.");
    const merge_plan plan = plan_merge(*was, room.set, *made);
    std::string text = room.text;
    for (const auto& one : plan.takes) {
        const bool there = !part_of(room.set, one.list, one.id).is_null();
        if (!one.list.empty() && !there) {
            const auto set = parse_json(text);
            if (set && !set->contains(one.list)) {
                auto started = json_set(text, one.list, json::array());
                if (!started)
                    return std::unexpected(started.error());
                text = std::move(*started);
            }
        }
        const std::string place = one.list.empty() ? one.id
                                  : there          ? one.list + "/" + one.id
                                                   : one.list + "/-";
        auto done =
            one.value.is_null() ? json_remove(text, place) : json_set(text, place, one.value);
        if (!done)
            return std::unexpected(done.error());
        text = std::move(*done);
    }
    // (A list of entries may not be empty.)
    if (const auto set = parse_json(text);
        set && set->contains("entries") && (*set)["entries"].empty()) {
        auto done = json_remove(text, "entries");
        if (!done)
            return std::unexpected(done.error());
        text = std::move(*done);
    }
    auto marked = json_set(text, "base_print", rooms::version_of(**now));
    if (!marked)
        return std::unexpected(marked.error());
    auto formed = with_format(std::move(*marked));
    if (!formed)
        return std::unexpected(formed.error());
    json more = plan.told();
    if (plan.moved)
        more["note"] = "Things that moved may need the room's pictures made again: merging "
                       "changes the set file only.";
    return hold_room(on, command,
                     {{room.path, std::move(*formed)}, {room.path + ".base", std::move(**now)}},
                     std::move(more));
}

result copy_room(studio_session& on, const std::string& command, const room_view& room,
                 const std::string& to) {
    if (auto ok = free_name(on.pack, to); !ok)
        return std::unexpected(ok.error());
    auto text = without_marks(room.text, room.set);
    if (!text)
        return std::unexpected(text.error());
    // (The things the studio added go into the copy's set file.)
    auto merged = with_extras(std::move(*text), room);
    if (!merged)
        return std::unexpected(merged.error());
    json data = room.scripts.data;
    data.erase("objects");
    auto formed = with_format(std::move(*merged));
    if (!formed)
        return std::unexpected(formed.error());
    const auto script = std::pair{room_script_path(to),
                                  room_script(to, data, false, actor_ids(room), has_player(room))};
    json more = json::object();
    if (room.added())
        more["note"] =
            "the set file is copied; what " + room.scripts.hand + " does in the room is not";
    return hold_room(on, command, {{rooms::set_path(to), std::move(*formed)}, script},
                     std::move(more));
}

result new_room(studio_session& on, const std::string& command, const std::string& name,
                const std::string& backdrop) {
    if (auto ok = free_name(on.pack, name); !ok)
        return std::unexpected(ok.error());
    const std::string picture = "pictures/" + backdrop + ".png";
    const auto files = on.pack.files();
    if (!std::ranges::binary_search(files, picture))
        return refuse("The pack has no picture " + picture +
                      ". Give backdrop the name of a picture in pictures/, without .png.");
    const std::string set = "{\n  \"format\": 1,\n  \"backdrop\": " + json(backdrop).dump() +
                            ",\n  \"objects\": []\n}\n";
    return hold_room(
        on, command,
        {{rooms::set_path(name), set},
         {room_script_path(name), room_script(name, json::object(), false, {}, false)}});
}

result set_room(studio_session& on, const std::string& command, const room_view& room,
                const json& values) {
    if (room.made_by)
        return refuse(not_the_studios(room));
    std::string text = room.text;
    for (const auto& [key, value] : values.items()) {
        if (key == "format" || key == "objects" || key == "actors" || key == "entries")
            return refuse("'" + key +
                          "' is changed with the commands room.set_thing and room.remove_thing.");
        if (value.is_null() && !json_at(text, key))
            continue;
        auto made = value.is_null() ? json_remove(text, key) : json_set(text, key, value);
        if (!made)
            return std::unexpected(made.error());
        text = std::move(*made);
    }
    auto formed = with_format(std::move(text));
    if (!formed)
        return std::unexpected(formed.error());
    return hold_room(on, command, {{room.path, std::move(*formed)}});
}

/// The place a pointer finds `one` at: the middle of its area, or a little above its place.
std::pair<int, int> middle_of(const json& one) {
    const json at = one.value("at", json::array({0, 0}));
    double x = at[0].get<double>(), y = at[1].get<double>();
    const json area = one.value("area", json::object());
    if (area.contains("box")) {
        x += area["box"][0].get<double>() + area["box"][2].get<double>() / 2;
        y += area["box"][1].get<double>() + area["box"][3].get<double>() / 2;
    } else if (area.contains("poly")) {
        double sx = 0, sy = 0;
        for (const auto& point : area["poly"])
            sx += point[0].get<double>(), sy += point[1].get<double>();
        x += sx / static_cast<double>(area["poly"].size());
        y += sy / static_cast<double>(area["poly"].size());
    } else {
        y -= 12;
    }
    return {static_cast<int>(x), static_cast<int>(y)};
}

result try_room(studio_session& on, const room_view& room, const json& args) {
    preview_of what;
    what.room = true;
    what.name = room.name;
    what.entry = text_arg(args, "entry");
    if (!what.entry.empty() && !rooms::room_name(what.entry))
        return refuse("An entry's name has lower case letters, digits and '_'.");
    const std::string id = text_arg(args, "id");
    if (!id.empty()) {
        const json one = thing(room, id);
        if (one.is_null())
            return core::fail(core::errc::not_found, "The room has nothing named '" + id + "'.");
        const auto [x, y] = middle_of(one);
        what.clicks = std::to_string(x) + "," + std::to_string(y);
    }
    const std::int64_t tick = args.value("tick", std::int64_t{id.empty() ? 1 : 420});
    if (tick < 0 || tick > 360000)
        return refuse("A tick must be a whole number from 0 to 360000, for example 70 for one "
                      "second.");
    const std::string named = text_arg(args, "out");
    const fs::path out(std::u8string(named.begin(), named.end()));
    if (auto ok = may_draw(on.pack, out); !ok)
        return std::unexpected(ok.error());
    if (auto ok = render(on.pack, on.game, what, {{tick, out}}); !ok)
        return std::unexpected(ok.error());
    return json{{"pictures", json::array({named})}};
}

// ---- the table -----------------------------------------------------------------------------

/// Runs the room command `name`, whose arguments are of the kinds it takes.
result run_room(studio_session& on, const std::string& name, const json& args) {
    const std::string room_name = text_arg(args, "room");
    if (name == "room.new")
        return new_room(on, name, room_name, text_arg(args, "backdrop"));
    const auto room = look(on.pack, room_name);
    if (!room)
        return std::unexpected(room.error());
    const bool entry = args.value("entry", json(false)) == json(true);
    if (name == "room.info")
        return info(on.pack, *room);
    if (name == "room.set_thing")
        return set_thing(on, name, *room, text_arg(args, "id"), args["values"], entry);
    if (name == "room.remove_thing")
        return remove_thing(on, name, *room, text_arg(args, "id"), entry);
    if (name == "room.set")
        return set_room(on, name, *room, args["values"]);
    if (name == "room.click")
        return click(on, name, *room, text_arg(args, "id"),
                     args.contains("steps") ? &args["steps"] : nullptr);
    if (name == "room.triggers")
        return triggers(on, name, *room, args.contains("triggers") ? &args["triggers"] : nullptr);
    if (name == "room.take_over")
        return take_over(on, name, *room);
    if (name == "room.seen_new")
        return seen_new(on, name, *room);
    if (name == "room.merge")
        return merge_new(on, name, *room);
    if (name == "room.copy")
        return copy_room(on, name, *room, text_arg(args, "to"));
    return try_room(on, *room, args);
}

} // namespace

void add_room_commands(std::vector<command>& all) {
    const argument room{"room", type::text, true, "the room's name"};
    const argument id{"id", type::text, true, "the thing's name"};
    const argument entry{"entry", type::flag, false, "true for an entry"};
    all.insert(
        all.end(),
        {{"room.info",
          false,
          "a room: its set, its things, what they do and what is wrong",
          {room},
          run_room},
         {"room.set_thing",
          true,
          "changes or adds an object, an actor (it has a costume) or an entry",
          {room,
           id,
           {"values", type::object, true, "the keys to set, as the set file has them"},
           entry},
          run_room},
         {"room.remove_thing",
          true,
          "takes an object, an actor or an entry away",
          {room, id, entry},
          run_room},
         {"room.set",
          true,
          "sets the room's own values, as outline or walkable",
          {room, {"values", type::object, true, "the keys of the set file; null takes one away"}},
          run_room},
         {"room.click",
          true,
          "what a click on a thing does, or sets it",
          {room, id, {"steps", type::list, false, "[{\"do\": \"say\", \"text\": words}, ...]"}},
          run_room},
         {"room.triggers",
          true,
          "what happens by itself in a room, or sets it",
          {room, {"triggers", type::list, false, "[{\"when\": \"enter\", \"steps\": [...]}]"}},
          run_room},
         {"room.take_over",
          true,
          "makes a generated room yours to change, marked as an improved version",
          {room},
          run_room},
         {"room.seen_new",
          true,
          "says you have looked at what the generator makes now for an improved room",
          {room},
          run_room},
         {"room.merge",
          true,
          "takes into an improved room what the generator changed and you did not (room.info "
          "shows what it would do)",
          {room},
          run_room},
         {"room.copy",
          true,
          "copies a room as a new room the studio owns",
          {room, {"to", type::text, true, "the new room's name"}},
          run_room},
         {"room.new",
          true,
          "a new room on a picture",
          {room, {"backdrop", type::text, true, "a picture of pictures/, without .png"}},
          run_room},
         {"room.try",
          false,
          "a picture of the room after a click on a thing, as the game plays it",
          {room,
           {"out", type::text, true, "the .png file"},
           {"id", type::text, false, "the thing clicked (none: the room as entered)"},
           {"entry", type::text, false, "the entry it is entered by"},
           {"tick", type::whole, false, "the tick of the picture"}},
          run_room}});
}

} // namespace starspeed::studio
