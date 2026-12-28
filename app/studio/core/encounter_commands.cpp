// The studio's commands for encounters, all named `encounter.`: see commands.h. An encounter is a
// file of its own (`encounters/<name>.json`). The studio changes one only if it wrote it
// (ownership.h); every change is read by the game's own reader, and the pack checker's rules say
// what is wrong with the result. A file a person wrote is made better by an improved version of it
// (encounter_base.h): a copy that stands in for it, with the version copied kept beside it.

#include "games/common/dialog/dialog.h"
#include "games/wide/supply/encounter_base.h"
#include "games/wide/supply/place_encounter_json.h"
#include "pack/pack_tool.h"
#include "studio/core/command_table.h"
#include "studio/core/commands.h"
#include "studio/core/encounter_look.h"
#include "studio/core/json_edit.h"
#include "studio/core/ownership.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace starspeed::studio {

namespace {

using json = nlohmann::ordered_json;
using result = core::result<json>;

constexpr std::string_view folder = "encounters/";

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

std::string text_arg(const json& args, const char* key) {
    return args.contains(key) ? args[key].get<std::string>() : std::string();
}

core::result<std::string> file_of(const std::string& name) {
    const bool plain = !name.empty() && name.size() <= 64 && name.front() != '.' &&
                       std::ranges::all_of(name, [](char c) {
                           return std::isalnum(static_cast<unsigned char>(c)) || c == '_' ||
                                  c == '-' || c == '.';
                       });
    if (!plain)
        return refuse("'" + name +
                      "' cannot be an encounter's name. Use letters, digits, '.', '-' and '_', at "
                      "most 64, for example slag_ambush.");
    return std::string(folder) + name + ".json";
}

/// The encounters there are, with the changes held.
std::vector<std::string> names_of(const project& pack) {
    std::vector<std::string> out;
    for (const auto& path : pack.files())
        if (path.starts_with(folder) && path.ends_with(".json") &&
            path.find('/', folder.size()) == std::string::npos)
            out.push_back(path.substr(folder.size(), path.size() - folder.size() - 5));
    return out;
}

struct loaded {
    std::string file, text;
    json doc; ///< without the key that says who wrote it
    script_owner owner = script_owner::hand;
};

core::result<loaded> load(const project& pack, const std::string& name) {
    const auto file = file_of(name);
    if (!file)
        return std::unexpected(file.error());
    const auto text = pack.read(*file);
    if (!text)
        return std::unexpected(text.error());
    if (!*text) {
        std::string known;
        for (const auto& one : names_of(pack))
            known += (known.empty() ? "" : ", ") + one;
        return core::fail(core::errc::not_found,
                          "The pack has no encounter named " + name + ". " +
                              (known.empty() ? "The command encounter.new makes one."
                                             : "Its encounters are: " + known + "."));
    }
    loaded out{*file, **text, {}, owner_of_encounter(**text)};
    // (Only what the game reads is taken in: the rest of the studio relies on its kinds.)
    if (const auto read = games::supply::read_place_encounter(out.text, name, *file); !read)
        return std::unexpected(read.error());
    auto doc = parse_json(out.text);
    if (!doc)
        return refuse("The studio cannot read " + *file +
                      " as JSON it can change. The reason is: " + doc.error().message +
                      ". Each key is written once in its object, and lists and objects go at most "
                      "256 deep inside each other.");
    out.doc = std::move(*doc);
    for (auto it = out.doc.begin(); it != out.doc.end();)
        if (it.key() == encounter_owner_key)
            it = out.doc.erase(it);
        else
            ++it;
    return out;
}

tools::pack::encounter_checker& checker_of(studio_session& on) {
    if (!on.encounters)
        on.encounters = std::make_shared<tools::pack::encounter_checker>(on.pack.dir());
    return *on.encounters;
}

/// What the checker says of the file, each with its place in it.
json problems_of(studio_session& on, const std::string& file, const std::string& text) {
    json out = json::array();
    for (const auto& one : checker_of(on).check(file, text))
        out.push_back({{"place", one.place}, {"what", one.what}, {"warning", one.warning}});
    return out;
}

std::string path_of_name(const std::string& name) {
    return std::string(folder) + name + ".json";
}

/// The text of a file of the pack with the changes held, if there is one.
std::optional<std::string> file_text(const project& pack, const std::string& file) {
    auto text = pack.read(file);
    return text ? std::move(*text) : std::nullopt;
}

bool same_name(const std::string& a, const std::string& b) {
    return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) {
        return std::tolower(x) == std::tolower(y);
    });
}

/// What the encounter's file `name` says it is an improved version of (empty: nothing).
std::string improves_of(const project& pack, const std::string& name) {
    const auto text = file_text(pack, path_of_name(name));
    if (!text)
        return {};
    const auto read = games::supply::read_place_encounter(*text, name, path_of_name(name));
    return read ? read->improves : std::string();
}

/// The improved versions of the encounter `name`, by their files' names.
std::vector<std::string> versions_of(const project& pack, const std::string& name) {
    std::vector<std::string> out;
    for (const auto& one : names_of(pack))
        if (same_name(improves_of(pack, one), name))
            out.push_back(one);
    return out;
}

/// The name of the pack's file that `name` names, whatever the case (empty: there is none).
std::string file_named(const project& pack, const std::string& name) {
    for (const auto& one : names_of(pack))
        if (same_name(one, name))
            return one;
    return {};
}

/// What an improved version's original has changed, if anything, and what there is to merge.
struct link {
    std::string original;                  ///< its file's name
    std::optional<std::string> now, base;  ///< the original now, and the version copied
};

link link_of(const project& pack, const std::string& name, const std::string& improves) {
    link out;
    out.original = file_named(pack, improves);
    if (!out.original.empty())
        out.now = file_text(pack, path_of_name(out.original));
    out.base = file_text(pack, path_of_name(name) + ".base");
    return out;
}

/// What merging the original's changes into an improved version would do, part by part: what was
/// not touched takes the original's, what was changed stays.
struct merge_plan {
    std::vector<std::pair<std::string, std::string>> takes; ///< part, its JSON (empty: taken away)
    std::vector<std::string> changed, added, removed, conflicts;

    json told() const {
        return {{"takes", changed},
                {"adds", added},
                {"takes_away", removed},
                {"conflicts", conflicts}};
    }
};

merge_plan plan_merge(const std::string& base, const std::string& mine, const std::string& now) {
    using games::supply::encounter_parts;
    const auto was = encounter_parts(base), yours = encounter_parts(mine),
               theirs = encounter_parts(now);
    const auto at = [](const std::map<std::string, std::string>& parts, const std::string& name) {
        const auto found = parts.find(name);
        return found == parts.end() ? std::string() : found->second;
    };
    std::set<std::string> names;
    for (const auto* parts : {&was, &theirs})
        for (const auto& [name, value] : *parts)
            names.insert(name);
    merge_plan plan;
    for (const auto& name : names) {
        const std::string before = at(was, name), own = at(yours, name), made = at(theirs, name);
        if (before == made || own == made)
            continue;
        if (own != before) {
            plan.conflicts.push_back(name);
            continue;
        }
        plan.takes.emplace_back(name, made);
        (made.empty() ? plan.removed : before.empty() ? plan.added : plan.changed)
            .push_back(name);
    }
    return plan;
}

/// Whether the original of `linked` is no longer the version that `doc` was copied from.
bool moved_on(const link& linked, const json& doc) {
    const std::string from = doc.value("base_print", std::string());
    return linked.now && !from.empty() && games::supply::encounter_print(*linked.now) != from;
}

/// Puts what files call a system in place of the name it is shown by, where the two differ: an
/// encounter finds its systems by the first.
void name_as_files_do(studio_session& on, json& at) {
    if (at.is_array())
        for (auto& one : at)
            name_as_files_do(on, one);
    if (!at.is_string())
        return;
    const auto& known = checker_of(on).facts().systems;
    if (std::ranges::none_of(known, [&](const auto& s) { return at == s.system; }))
        for (const auto& s : known)
            if (at == s.name) {
                at = s.system;
                return;
            }
}

/// Holds `doc` as the encounter `name`, as one step, and says what is wrong with it now.
result keep(studio_session& on, const std::string& command, const std::string& file, json doc) {
    if (doc.contains("at"))
        name_as_files_do(on, doc["at"]);
    const std::string text = owned_encounter(doc);
    auto held = hold(on, command, {{file, text}});
    if (held)
        (*held)["problems"] = problems_of(on, file, text);
    return held;
}

/// A change of an encounter the studio may write.
template <typename edit>
result change(studio_session& on, const std::string& command, const json& args, edit make) {
    auto found = load(on.pack, text_arg(args, "name"));
    if (!found)
        return std::unexpected(found.error());
    if (const core::result<void> made = make(found->doc); !made)
        return std::unexpected(made.error());
    return keep(on, command, found->file, found->doc);
}

/// The members of `values` put over `into`: null takes one away.
void merge(json& into, const json& values) {
    for (const auto& [key, value] : values.items())
        if (value.is_null())
            into.erase(key);
        else
            into[key] = value;
}

result list(studio_session& on, const std::string&, const json&) {
    json out = json::array();
    for (const auto& name : names_of(on.pack)) {
        json one{{"name", name}};
        const auto found = load(on.pack, name);
        if (!found) {
            one["editable"] = false;
            one["trouble"] = found.error().message;
        } else {
            one["at"] = found->doc.value("at", json());
            one["ships"] = found->doc.contains("ships") ? found->doc["ships"].size() : 0;
            one["editable"] = found->owner == script_owner::studio;
            if (const auto original = found->doc.value("improves", std::string());
                !original.empty())
                one["improves"] = original;
            else if (const auto versions = versions_of(on.pack, name); !versions.empty())
                one["replaced_by"] = versions.front();
        }
        out.push_back(std::move(one));
    }
    return json{{"encounters", out}};
}

result show(studio_session& on, const std::string&, const json& args) {
    const std::string name = text_arg(args, "name");
    const auto found = load(on.pack, name);
    if (!found)
        return std::unexpected(found.error());
    json problems = problems_of(on, found->file, found->text);
    const auto tell = [&](const std::string& place, const std::string& what, bool warning) {
        problems.push_back({{"place", place}, {"what", what}, {"warning", warning}});
    };
    json improves, replaced_by, merging;
    bool changed = false;
    const std::string original = found->doc.value("improves", std::string());
    const auto versions = versions_of(on.pack, original.empty() ? name : original);
    if (!original.empty()) {
        improves = original;
        const link linked = link_of(on.pack, name, original);
        if (!linked.now)
            tell("'improves'",
                 "The pack has no encounter " + path_of_name(original) +
                     ", so this file stands in for nothing and plays as an encounter of its own, "
                     "under the name '" + original + "'.",
                 true);
        else if (moved_on(linked, found->doc)) {
            changed = true;
            if (const auto told = games::supply::original_moved_on(
                    found->file, found->text, path_of_name(linked.original), *linked.now,
                    linked.base))
                tell("(file)", *told, true);
            // (What encounter.merge would do, told before anybody asks for it.)
            if (linked.base && games::supply::encounter_print(*linked.base) ==
                                   found->doc.value("base_print", std::string()))
                merging = plan_merge(*linked.base, found->text, *linked.now).told();
        }
    } else if (!versions.empty()) {
        replaced_by = versions.front();
    }
    if (versions.size() > 1)
        tell("'improves'",
             "There are " + std::to_string(versions.size()) +
                 " improved versions of this encounter, and the game can play only one in its "
                 "place, so it will not load the pack. Keep one of them.",
             false);
    return json{{"file", found->file},
                {"owner", owner_words(found->owner)},
                {"editable", found->owner == script_owner::studio},
                {"improves", improves},
                {"replaced_by", replaced_by},
                {"original_changed", changed},
                {"merge", merging},
                {"encounter", found->doc},
                {"problems", problems}};
}

result options(studio_session& on, const std::string&, const json&) {
    const auto& facts = checker_of(on).facts();
    json systems = json::array(), peoples = json::array(), bays = json::array();
    for (const auto& s : facts.systems)
        systems.push_back({{"name", s.system}, {"cluster", s.cluster}, {"called", s.name}});
    for (const auto& s : facts.peoples) {
        json kinds = json::array();
        for (const auto& k : s.kinds)
            kinds.push_back({{"kind", k.name}, {"size", k.size}, {"most", k.most}});
        peoples.push_back({{"species", s.name}, {"kinds", kinds}});
    }
    for (const auto& b : facts.bays)
        bays.push_back({{"name", b.name}, {"sockets", b.sockets}});
    return json{{"systems", systems},
                {"species", peoples},
                {"bays", bays},
                {"bodies", {"sys.world", "sys.second", "sys.sun"}},
                {"player_size", facts.player_radius},
                {"hull", facts.has_hull},
                {"thrust", facts.has_thrust},
                {"gravity", facts.has_gravity}};
}

/// The file a new encounter `name` goes to; refused where there is one already.
core::result<std::string> free_file(const project& pack, const std::string& name) {
    auto file = file_of(name);
    if (!file)
        return file;
    const auto there = pack.read(*file);
    if (!there)
        return std::unexpected(there.error());
    if (*there)
        return refuse("The pack has an encounter named " + name +
                      " already. Give the new one another name.");
    return file;
}

result make_new(studio_session& on, const std::string& command, const json& args) {
    const auto file = free_file(on.pack, text_arg(args, "name"));
    if (!file)
        return std::unexpected(file.error());
    return keep(on, command, *file, json{{"at", args["at"]}, {"ships", json::array()}});
}

result copy(studio_session& on, const std::string& command, const json& args) {
    const auto from = load(on.pack, text_arg(args, "name"));
    if (!from)
        return std::unexpected(from.error());
    const auto file = free_file(on.pack, text_arg(args, "to"));
    if (!file)
        return std::unexpected(file.error());
    json doc = from->doc;
    // (A copy is a new encounter, not another version of the same one.)
    doc.erase("improves");
    doc.erase("base_print");
    return keep(on, command, *file, doc);
}

result improve(studio_session& on, const std::string& command, const json& args) {
    const std::string name = text_arg(args, "name");
    const auto from = load(on.pack, name);
    if (!from)
        return std::unexpected(from.error());
    if (from->doc.contains("improves"))
        return refuse(name + " is itself an improved version, of " +
                      from->doc.value("improves", std::string()) +
                      ". The studio improves an original only; use encounter.copy for a new "
                      "encounter like this one.");
    if (from->owner == script_owner::studio)
        return refuse("The studio wrote " + name +
                      " and may change it as it is, so it needs no improved version. Use "
                      "encounter.set and the other commands on it.");
    if (const auto versions = versions_of(on.pack, name); !versions.empty())
        return refuse(name + " has an improved version already, " + versions.front() +
                      ", and the game can play only one in its place. Change that one.");
    const std::string to = args.contains("to") ? text_arg(args, "to") : name + "_improved";
    const auto file = free_file(on.pack, to);
    if (!file)
        return std::unexpected(file.error());
    json doc{{"improves", name}, {"base_print", games::supply::encounter_print(from->text)}};
    for (const auto& [key, value] : from->doc.items())
        doc[key] = value;
    const std::string text = owned_encounter(doc);
    auto held = hold(on, command, {{*file, text}, {*file + ".base", from->text}});
    if (held) {
        (*held)["name"] = to;
        (*held)["problems"] = problems_of(on, *file, text);
    }
    return held;
}

/// An improved version the studio may write, with what its original is now.
struct improved {
    loaded version;
    link linked;
};

core::result<improved> load_improved(const project& pack, const std::string& name) {
    auto found = load(pack, name);
    if (!found)
        return std::unexpected(found.error());
    const std::string original = found->doc.value("improves", std::string());
    if (original.empty())
        return refuse(name + " is not an improved version of another encounter, so it has no "
                             "original to compare with. The command encounter.improve makes one.");
    link linked = link_of(pack, name, original);
    if (!linked.now)
        return refuse("The pack has no encounter " + path_of_name(original) +
                      " any more, so there is nothing to compare " + name + " with.");
    return improved{std::move(*found), std::move(linked)};
}

result seen_new(studio_session& on, const std::string& command, const json& args) {
    auto found = load_improved(on.pack, text_arg(args, "name"));
    if (!found)
        return std::unexpected(found.error());
    json doc = found->version.doc;
    if (!moved_on(found->linked, doc))
        return refuse("The original has not changed since it was copied, so there is nothing new "
                      "to have looked at.");
    doc["base_print"] = games::supply::encounter_print(*found->linked.now);
    return hold(on, command,
                {{found->version.file, owned_encounter(doc)},
                 {found->version.file + ".base", *found->linked.now}});
}

result merge_new(studio_session& on, const std::string& command, const json& args) {
    auto found = load_improved(on.pack, text_arg(args, "name"));
    if (!found)
        return std::unexpected(found.error());
    const auto& [version, linked] = *found;
    json doc = version.doc;
    if (!moved_on(linked, doc))
        return refuse("There is nothing to merge: the original has not changed since it was "
                      "copied.");
    if (!linked.base || games::supply::encounter_print(*linked.base) !=
                            doc.value("base_print", std::string()))
        return refuse("Nothing was merged, because the version you copied was not kept in " +
                      version.file +
                      ".base, so what you changed cannot be told from what changed in the "
                      "original. Copy what you want by hand, then run encounter.seen_new.");
    const merge_plan plan = plan_merge(*linked.base, version.text, *linked.now);
    for (const auto& [part, value] : plan.takes) {
        const auto dot = part.find('.');
        // (`bodies.sys.world` is the member `sys.world` of `bodies`.)
        const bool inner = dot != std::string::npos;
        const std::string key = part.substr(0, dot);
        json& into = inner ? doc[key] : doc;
        const std::string member = inner ? part.substr(dot + 1) : key;
        if (value.empty()) {
            if (into.is_object())
                into.erase(member);
        } else {
            into[member] = json::parse(value);
        }
        if (inner && doc[key].empty())
            doc.erase(key);
    }
    doc["base_print"] = games::supply::encounter_print(*linked.now);
    const std::string text = owned_encounter(doc);
    if (const auto read = games::supply::read_place_encounter(text, text_arg(args, "name"),
                                                              version.file);
        !read)
        return refuse("Nothing was merged, because your changes and the original's do not fit "
                      "together: the game would not read the result (" + read.error().message +
                      "). Change your version first, or copy what you want by hand and run "
                      "encounter.seen_new.");
    auto held = hold(on, command, {{version.file, text}, {version.file + ".base", *linked.now}});
    if (held) {
        held->update(plan.told());
        (*held)["problems"] = problems_of(on, version.file, text);
    }
    return held;
}

result set(studio_session& on, const std::string& command, const json& args) {
    return change(on, command, args, [&](json& doc) -> core::result<void> {
        for (const auto& [key, value] : args["values"].items()) {
            if (key == "improves" || key == "base_print")
                return refuse("The key '" + key +
                              "' says which encounter a file is an improved version of. The "
                              "commands encounter.improve, encounter.merge and encounter.seen_new "
                              "write it.");
            if (key == "ships")
                return refuse("Ships are changed one at a time, with encounter.add_ship, "
                              "encounter.set_ship and encounter.remove_ship.");
            // (The player's numbers, what stays and the bodies are changed member by member.)
            if ((key == "player" || key == "keeps" || key == "bodies") && value.is_object()) {
                json into = doc.contains(key) && doc[key].is_object() ? doc[key] : json::object();
                // (A body's members one by one too: its pull and its place are set apart.)
                if (key == "bodies")
                    for (const auto& [id, given] : value.items()) {
                        if (!given.is_object()) {
                            merge(into, json{{id, given}});
                            continue;
                        }
                        if (!into.contains(id) || !into[id].is_object())
                            into[id] = json::object();
                        merge(into[id], given);
                        if (into[id].empty())
                            into.erase(id);
                    }
                else
                    merge(into, value);
                if (into.empty())
                    doc.erase(key);
                else
                    doc[key] = std::move(into);
            } else if (value.is_null()) {
                doc.erase(key);
            } else {
                doc[key] = value;
            }
        }
        return {};
    });
}

result add_ship(studio_session& on, const std::string& command, const json& args) {
    return change(on, command, args, [&](json& doc) -> core::result<void> {
        json ship{{"species", args["species"]}, {"kind", args["kind"]}, {"place", args["place"]}};
        for (const char* key : {"heading", "pitch"})
            if (args.contains(key))
                ship[key] = args[key];
        if (!doc.contains("ships"))
            doc["ships"] = json::array();
        doc["ships"].push_back(std::move(ship));
        return {};
    });
}

/// The index of the ship `args` names, counted from 1 as the checker counts.
core::result<std::size_t> ship_of(const json& doc, const json& args) {
    const std::size_t count = doc.contains("ships") ? doc["ships"].size() : 0;
    const auto number = args["ship"].get<std::int64_t>();
    if (number < 1 || static_cast<std::uint64_t>(number) > count)
        return refuse("There is no ship number " + std::to_string(number) + ". The encounter has " +
                      std::to_string(count) + ", counted from 1.");
    return static_cast<std::size_t>(number - 1);
}

result set_ship(studio_session& on, const std::string& command, const json& args) {
    return change(on, command, args, [&](json& doc) -> core::result<void> {
        const auto at = ship_of(doc, args);
        if (!at)
            return std::unexpected(at.error());
        merge(doc["ships"][*at], args["values"]);
        return {};
    });
}

result remove_ship(studio_session& on, const std::string& command, const json& args) {
    return change(on, command, args, [&](json& doc) -> core::result<void> {
        if (args.contains("ship") == args.contains("ships"))
            return refuse("Give either 'ship', the number of one ship, or 'ships', a list of "
                          "several, counted from 1, for example ship=2 or ships=[1,3].");
        // (The last first, so that the others keep their numbers.)
        std::set<std::size_t, std::greater<>> gone;
        for (const json& one :
             args.contains("ships") ? args["ships"] : json::array({args["ship"]})) {
            if (!one.is_number_integer())
                return refuse("Each entry of 'ships' must be a ship's number, counted from 1, for "
                              "example [1, 3]. The player's ship cannot be taken out.");
            const auto at = ship_of(doc, json{{"ship", one}});
            if (!at)
                return std::unexpected(at.error());
            gone.insert(*at);
        }
        if (gone.empty())
            return refuse("The list 'ships' is empty. Name at least one ship by its number, for "
                          "example ships=[1,3].");
        for (const auto at : gone)
            doc["ships"].erase(at);
        // (A hail cannot be answered by a species that has no ship there.)
        if (doc.contains("speaks") &&
            std::ranges::none_of(doc["ships"], [&](const json& ship) {
                return ship.value("species", json()) == doc["speaks"];
            }))
            doc.erase("speaks");
        return {};
    });
}

/// Moves several ships together, each as far as the others (0 is the player's).
result move_ships(studio_session& on, const std::string& command, const json& args) {
    return change(on, command, args, [&](json& doc) -> core::result<void> {
        const auto& by = args["by"];
        if (by.size() != 3 || !std::ranges::all_of(by, [](const json& v) {
                return v.is_number_integer();
            }))
            return refuse("'by' must be three whole numbers [across, ahead, up], for example "
                          "[100, 0, -50].");
        const auto moved = [&by](json& ship) {
            json place = ship.contains("place") ? ship["place"] : json{0, 0, 0};
            for (std::size_t i = 0; i < 3; ++i)
                place[i] = place[i].get<std::int64_t>() + by[i].get<std::int64_t>();
            ship["place"] = std::move(place);
        };
        for (const json& one : args["ships"]) {
            if (!one.is_number_integer())
                return refuse("Each entry of 'ships' must be a ship's number, counted from 1, "
                              "or 0 for the player's ship, for example [0, 2].");
            if (one.get<std::int64_t>() == 0) {
                if (!doc.contains("player"))
                    doc["player"] = json::object();
                moved(doc["player"]);
                continue;
            }
            const auto at = ship_of(doc, json{{"ship", one}});
            if (!at)
                return std::unexpected(at.error());
            moved(doc["ships"][*at]);
        }
        return {};
    });
}

core::result<std::array<double, 3>> place_arg(const json& args, const char* key) {
    const json& given = args[key];
    std::array<double, 3> out{};
    bool good = given.is_array() && given.size() == 3;
    for (std::size_t i = 0; good && i < 3; ++i) {
        good = given[i].is_number() && std::abs(given[i].get<double>()) <= farthest_look;
        if (good)
            out[i] = given[i].get<double>();
    }
    if (!good)
        return refuse("'" + std::string(key) +
                      "' must be a place [across, ahead, up]: three numbers, each from -" +
                      std::to_string(farthest_look) + " to " + std::to_string(farthest_look) +
                      ", which is as far as a scene of the game reaches, for example " + key +
                      "=[-4000,-2000,3000].");
    return out;
}

/// The composed view `from` (behind, cockpit or free, with `eye` and `aim`) of an encounter.
core::result<encounter_look> look_of(studio_session& on, const json& args, const std::string& name,
                                     const std::string& from) {
    encounter_look out;
    out.from = from;
    if (from != "behind" && from != "cockpit" && from != "free")
        return refuse("'" + from +
                      "' is not a way the composed view looks. The ways are behind, cockpit and "
                      "free, for example " +
                      (args.contains("of") ? "of" : "view") + "=cockpit.");
    for (const char* key : {"eye", "aim"})
        if (args.contains(key)) {
            if (from != "free")
                return refuse("'" + std::string(key) + "' is for the free view only: the view " +
                              from +
                              " has its place by the player's ship. Leave it out, or give "
                              "free, for example view=free eye=[-4000,-2000,3000] aim=[0,4000,0].");
            const auto at = place_arg(args, key);
            if (!at)
                return std::unexpected(at.error());
            (key == std::string("eye") ? out.eye : out.aim) = *at;
        }
    if (out.aim && !out.eye)
        return refuse("'aim' says what the free view looks at, and needs 'eye', the place it looks "
                      "from, for example eye=[-4000,-2000,3000].");
    if (out.eye && out.aim && *out.eye == *out.aim)
        return refuse(
            "'eye' and 'aim' are the same place, so the view has no way to look. Give two "
            "places, for example eye=[-4000,-2000,3000] aim=[0,4000,0].");
    auto shown = run_command(on, "encounter.show", {{"name", name}});
    if (!shown)
        return std::unexpected(shown.error());
    out.shown = std::move(*shown);
    auto known = run_command(on, "encounter.options", json::object());
    if (!known)
        return std::unexpected(known.error());
    out.options = std::move(*known);
    if (auto bodies = run_command(on, "body.list", {{"encounter", name}}))
        out.bodies = std::move(*bodies);
    if (!on.look_at_encounter)
        return core::fail(core::errc::unsupported,
                          "This copy of the studio was built without its window, so it cannot show "
                          "an encounter as the window does. Use a copy that has the window, or "
                          "leave 'view' out of render for the game's own picture.");
    return out;
}

result in_view(studio_session& on, const std::string&, const json& args) {
    const auto view = args.contains("view") ? text_arg(args, "view") : std::string("behind");
    auto look = look_of(on, args, text_arg(args, "name"), view);
    if (!look)
        return std::unexpected(look.error());
    look->view = view;
    return on.look_at_encounter(on.pack, *look, {});
}

/// Whether the encounter would happen, question by question, with the values given.
result why(studio_session& on, const std::string&, const json& args) {
    const std::string name = text_arg(args, "name");
    const auto found = load(on.pack, name);
    if (!found)
        return std::unexpected(found.error());
    const auto read = games::supply::read_place_encounter(found->text, name, found->file);
    if (!read)
        return std::unexpected(read.error());
    std::map<std::string, std::int64_t> values;
    if (args.contains("values"))
        for (const auto& [key, value] : args["values"].items()) {
            if (!value.is_number_integer())
                return refuse("Each value of 'values' must be a whole number, for example "
                              "{\"mod.long-ebb.day\": 12}.");
            values[key] = value.get<std::int64_t>();
        }
    const std::int64_t seen = args.value("seen", std::int64_t{0});
    const bool again = read->repeat == 0 || seen < read->repeat;
    // (An improved version goes by its original's name; an original that has one never happens.)
    const std::string known = read->improves.empty() ? name : read->improves;
    json replaced_by;
    if (read->improves.empty())
        if (const auto versions = versions_of(on.pack, name); !versions.empty())
            replaced_by = versions.front();
    json conditions = json::array();
    bool all = true;
    const json written = found->doc.value("when", json::array());
    for (std::size_t i = 0; i < read->when.size(); ++i) {
        const auto& one = read->when[i];
        const bool met = games::dialog::holds(one, values);
        all = all && met;
        conditions.push_back({{"condition", i < written.size() ? written[i] : json()},
                              {"variable", one.variable},
                              {"value", values[one.variable]},
                              {"holds", met}});
    }
    // (Those of the same places that are looked at first.)
    json before = json::array();
    for (const auto& other : names_of(on.pack)) {
        if (other == name || !versions_of(on.pack, other).empty())
            continue;
        const auto file = std::string(folder) + other + ".json";
        const auto text = on.pack.read(file);
        if (!text || !*text)
            continue;
        const auto them = games::supply::read_place_encounter(**text, other, file);
        if (!them)
            continue;
        const std::string theirs = them->improves.empty() ? other : them->improves;
        if (!same_name(theirs, known) &&
            std::ranges::find_first_of(them->at, read->at) != them->at.end() &&
            (them->priority > read->priority ||
             (them->priority == read->priority && theirs < known)))
            before.push_back(other);
    }
    return json{{"at", read->at},
                {"repeat", {{"most", read->repeat}, {"seen", seen}, {"holds", again}}},
                {"conditions", conditions},
                {"chance", read->chance},
                {"looked_at_first", before},
                {"replaced_by", replaced_by},
                {"could_happen", replaced_by.is_null() && again && all}};
}

} // namespace

result draw_encounter_view(studio_session& on, const json& args) {
    const auto view = args["view"].get<std::string>();
    const bool looks = view == "behind" || view == "cockpit" || view == "free";
    const bool box = view == "composed_edit" || view == "grid" || view == "above" ||
                     view == "side" || view == "front";
    if (!looks && !box)
        return refuse("'" + view +
                      "' is not a view of an encounter. The views are behind, cockpit, free, "
                      "composed_edit, grid, above, side and front, for example view=cockpit.");
    if (looks && args.contains("of"))
        return refuse("'of' says where the composed view looks from, for a picture of an editing "
                      "box: leave it out with view=" +
                      view + ", or give for example view=composed_edit of=cockpit.");
    if (looks && args.contains("select"))
        return refuse("'select' chooses a ship in an editing box only: leave it out with view=" +
                      view + ", or give for example view=grid select=ship:2.");
    for (const char* key : {"tick", "size", "lights", "args", "answers"})
        if (args.contains(key))
            return refuse("A view shows the ships where they are placed, before anything moves: "
                          "leave '" +
                          std::string(key) +
                          "' out, or leave 'view' out for the game's own picture.");
    const auto name = args["encounter"].get<std::string>();
    auto look = look_of(on, args, name,
                        looks                 ? view
                        : args.contains("of") ? args["of"].get<std::string>()
                                              : std::string("behind"));
    if (!look)
        return std::unexpected(look.error());
    look->view = view;
    if (args.contains("select")) {
        const auto select = args["select"].get<std::string>();
        const auto& doc = look->shown["encounter"];
        const std::size_t count = doc.contains("ships") ? doc["ships"].size() : 0;
        if (select == "player") {
            look->chosen = 0;
        } else {
            for (std::size_t i = 1; i <= count; ++i)
                if (select == "ship:" + std::to_string(i))
                    look->chosen = static_cast<int>(i);
            if (look->chosen < 0)
                return refuse("'" + select +
                              "' is no ship of the encounter. Give player, or ship: and a number "
                              "from 1 to " +
                              std::to_string(count) + ", for example select=ship:1.");
        }
    }
    const auto text = args["out"].get<std::string>();
    const std::filesystem::path out(std::u8string(text.begin(), text.end()));
    if (auto ok = may_draw(on.pack, out); !ok)
        return std::unexpected(ok.error());
    return on.look_at_encounter(on.pack, *look, out);
}

void add_encounter_commands(std::vector<command>& all) {
    static const argument name{"name", type::text, true, "the encounter's name"};
    static const argument ship{"ship", type::whole, true, "which ship, counted from 1"};
    static const argument values{"values", type::object, true,
                                 "the members to set; null takes one away"};
    all.push_back({"encounter.list", false, "the pack's encounters", {}, list});
    all.push_back({"encounter.show",
                   false,
                   "an encounter, whether the studio may change it and what is wrong with it",
                   {name},
                   show});
    all.push_back({"encounter.options",
                   false,
                   "what an encounter can name: systems, species and their kinds of ship, bays",
                   {},
                   options});
    all.push_back({"encounter.new",
                   true,
                   "makes an encounter with no ships at a system",
                   {name, {"at", type::any, true, "the system's name, or a list of them"}},
                   make_new});
    all.push_back({"encounter.copy",
                   true,
                   "copies an encounter as a new one the studio can change",
                   {name, {"to", type::text, true, "the new encounter's name"}},
                   copy});
    all.push_back({"encounter.improve",
                   true,
                   "makes an improved version of a hand-written encounter, which the game plays "
                   "in its place",
                   {name, {"to", type::text, false, "the new file's name (without it, the name followed by _improved)"}},
                   improve});
    all.push_back({"encounter.merge",
                   true,
                   "takes into an improved version what changed in its original and you did not "
                   "change (encounter.show says what it would do)",
                   {name},
                   merge_new});
    all.push_back({"encounter.seen_new",
                   true,
                   "says you have looked at what changed in an improved version's original",
                   {name},
                   seen_new});
    all.push_back({"encounter.set",
                   true,
                   "sets members of an encounter, such as chance, player or keeps",
                   {name, values},
                   set});
    all.push_back({"encounter.add_ship",
                   true,
                   "places one more enemy ship",
                   {name,
                    {"species", type::text, true, "whose ship"},
                    {"kind", type::text, true, "a kind its script names"},
                    {"place", type::list, true, "[across, ahead, up] in units"},
                    {"heading", type::whole, false, "16-bit angle: 0 ahead, 32768 back"},
                    {"pitch", type::whole, false, "16-bit angle, nose up or down"}},
                   add_ship});
    all.push_back({"encounter.set_ship",
                   true,
                   "changes a ship: species, kind, place, heading or pitch",
                   {name, ship, values},
                   set_ship});
    all.push_back({"encounter.remove_ship",
                   true,
                   "takes a ship out, or several as one step",
                   {name,
                    {"ship", type::whole, false, "which ship, counted from 1"},
                    {"ships", type::list, false, "or several, for example [1,3]"}},
                   remove_ship});
    all.push_back({"encounter.move",
                   true,
                   "moves ships together by the same distance, as one step",
                   {name,
                    {"ships", type::list, true, "their numbers from 1; 0 is the player's ship"},
                    {"by", type::list, true, "[across, ahead, up] in units"}},
                   move_ships});
    all.push_back(
        {"encounter.in_view",
         false,
         "whether each ship, the sun and the worlds are in the composed view, where in it, how "
         "large, how far off and which way",
         {name,
          {"view", type::text, false, "behind (as it comes), cockpit or free"},
          {"eye", type::list, false, "free: where it looks from, [across, ahead, up]"},
          {"aim", type::list, false, "free: what it looks at (the player's ship, left out)"}},
         in_view});
    all.push_back({"encounter.why",
                   false,
                   "whether an encounter would happen with these variables, question by question",
                   {name,
                    {"values", type::object, false, "the game's variables (0 where not given)"},
                    {"seen", type::whole, false, "how often it has happened already"}},
                   why});
}

} // namespace starspeed::studio
