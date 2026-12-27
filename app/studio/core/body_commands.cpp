// The studio's commands for where the bodies of a system stand, all named `body.`: see commands.h.
// A system's own layout is a file (`bodies/<name>.json`); an encounter's places are `bodies` of its
// file. The studio changes either only if it wrote the file (ownership.h). Every place is in whole
// units from the middle of the space, across, ahead and up, as an encounter places its ships.

#include "games/wide/supply/body_layout_json.h"
#include "games/wide/supply/place_encounter_json.h"
#include "pack/pack_tool.h"
#include "studio/core/command_table.h"
#include "studio/core/json_edit.h"
#include "studio/core/ownership.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace starspeed::studio {

namespace {

using json = nlohmann::ordered_json;
using result = core::result<json>;
using places = games::supply::body_places;

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

std::string small_letters(std::string_view text) {
    std::string out(text);
    for (auto& c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

tools::pack::encounter_checker& checker_of(studio_session& on) {
    if (!on.encounters)
        on.encounters = std::make_shared<tools::pack::encounter_checker>(on.pack.dir());
    return *on.encounters;
}

json problems_of(studio_session& on, const std::string& file, const std::string& text) {
    json out = json::array();
    for (const auto& one : checker_of(on).check(file, text))
        out.push_back({{"place", one.place}, {"what", one.what}, {"warning", one.warning}});
    return out;
}

/// The system of the pack's clusters that `name` names, spelled as they spell it.
core::result<std::string> system_named(studio_session& on, const std::string& name) {
    std::string known;
    for (const auto& s : checker_of(on).facts().systems) {
        if (small_letters(s.system) == small_letters(name))
            return s.system;
        known += (known.empty() ? "" : ", ") + s.name;
    }
    for (const auto& s : checker_of(on).facts().systems)
        if (small_letters(s.name) == small_letters(name))
            return s.system;
    return core::fail(core::errc::not_found,
                      "The pack has no system named " + name + ". Its systems are: " + known + ".");
}

struct layout_file {
    std::string path, text; ///< `text` empty: there is no such file yet
    json doc;               ///< without the key that says who wrote it
    script_owner owner = script_owner::studio;
};

/// The file that gives the layout of `system`, or the one a new layout of it goes to.
core::result<layout_file> layout_of(const project& pack, const std::string& system) {
    constexpr std::string_view folder = "bodies/";
    std::vector<std::string> taken;
    for (const auto& path : pack.files()) {
        if (!path.starts_with(folder) || !path.ends_with(".json") ||
            path.find('/', folder.size()) != std::string::npos)
            continue;
        taken.push_back(path);
        const auto text = pack.read(path);
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            continue;
        const auto read = games::supply::read_body_layout(**text, path);
        if (!read)
            return std::unexpected(read.error());
        if (small_letters(read->system) != small_letters(system))
            continue;
        layout_file out{path, **text, {}, owner_of_encounter(**text)};
        auto doc = parse_json(out.text);
        if (!doc)
            return refuse(path + ": " + doc.error().message);
        out.doc = std::move(*doc);
        out.doc.erase(std::string(encounter_owner_key));
        return out;
    }
    std::string stem = small_letters(system);
    for (auto& c : stem)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_')
            c = '_';
    stem.resize(std::min<std::size_t>(stem.size(), 48));
    std::string path = std::string(folder) + stem + ".json";
    for (int n = 2; std::ranges::find(taken, path) != taken.end(); ++n)
        path = std::string(folder) + stem + "_" + std::to_string(n) + ".json";
    return layout_file{
        path, {}, {{"system", system}, {"bodies", json::object()}}, script_owner::studio};
}

struct encounter_file {
    std::string path, text;
    json doc;
    std::vector<std::string> at;
    places moved;
    std::array<int, 3> arrival{};
    script_owner owner = script_owner::hand;
};

core::result<encounter_file> encounter_named(const project& pack, const std::string& name) {
    encounter_file out;
    out.path = "encounters/" + name + ".json";
    const auto files = pack.files();
    if (std::ranges::find(files, out.path) == files.end())
        return core::fail(core::errc::not_found,
                          "The pack has no encounter named " + name +
                              ". The command encounter.list names those it has.");
    const auto text = pack.read(out.path);
    if (!text || !*text)
        return text ? refuse("The encounter " + name + " is not there.")
                    : std::unexpected(text.error());
    out.text = **text;
    const auto read = games::supply::read_place_encounter(out.text, name, out.path);
    if (!read)
        return std::unexpected(read.error());
    out.at = read->at;
    out.moved = read->numbers.body_place;
    if (read->player)
        out.arrival = read->player->at;
    out.owner = owner_of_encounter(out.text);
    auto doc = parse_json(out.text);
    if (!doc)
        return refuse(out.path + ": " + doc.error().message);
    out.doc = std::move(*doc);
    out.doc.erase(std::string(encounter_owner_key));
    return out;
}

/// What a `body.` command is about.
struct subject {
    std::string system;
    layout_file layout;
    std::optional<encounter_file> encounter;
};

core::result<subject> subject_of(studio_session& on, const json& args) {
    subject out;
    std::string system = args.value("system", std::string());
    if (args.contains("encounter")) {
        auto found = encounter_named(on.pack, args["encounter"].get<std::string>());
        if (!found)
            return std::unexpected(found.error());
        out.encounter = std::move(*found);
        if (system.empty())
            system = out.encounter->at.front();
        else if (std::ranges::none_of(out.encounter->at, [&](const std::string& one) {
                     return small_letters(one) == small_letters(system);
                 }))
            return refuse("The encounter " + args["encounter"].get<std::string>() +
                          " does not happen at " + system + ". It happens at " +
                          out.encounter->at.front() + ", for example.");
    }
    if (system.empty())
        return refuse("Give the system's name as 'system', for example system=Harbour.");
    const auto named = system_named(on, system);
    if (!named)
        return std::unexpected(named.error());
    out.system = *named;
    auto layout = layout_of(on.pack, out.system);
    if (!layout)
        return std::unexpected(layout.error());
    out.layout = std::move(*layout);
    return out;
}

places places_of(const layout_file& layout) {
    if (layout.text.empty())
        return {};
    const auto read = games::supply::read_body_layout(layout.text, layout.path);
    return read ? read->places : places{};
}

result list(studio_session& on, const std::string&, const json& args) {
    if (!args.contains("system") && !args.contains("encounter")) {
        json systems = json::array();
        for (const auto& s : checker_of(on).facts().systems)
            if (!checker_of(on).bodies(s.system, {}).empty())
                systems.push_back(s.system);
        return json{{"systems", systems}};
    }
    const auto found = subject_of(on, args);
    if (!found)
        return std::unexpected(found.error());
    const auto own = places_of(found->layout);
    places all = found->encounter ? found->encounter->moved : places{};
    all.insert(own.begin(), own.end());
    const auto usual = checker_of(on).bodies(found->system, {});
    json bodies = json::array();
    for (const auto& body : checker_of(on).bodies(found->system, all)) {
        const auto was = std::ranges::find(usual, body.id, &tools::pack::body_fact::id);
        bodies.push_back(
            {{"id", body.id},
             {"place", body.place},
             {"radius", body.radius},
             {"usual", was != usual.end() ? was->place : body.place},
             {"from", found->encounter && found->encounter->moved.contains(body.id) ? "encounter"
                      : own.contains(body.id)                                       ? "layout"
                                                                                    : "scenery"}});
    }
    json out{{"system", found->system},
             {"bodies", bodies},
             {"arrival", found->encounter ? found->encounter->arrival : std::array<int, 3>{}}};
    const auto file = [](const std::string& path, script_owner owner) {
        return json{{"file", path},
                    {"owner", owner_words(owner)},
                    {"editable", owner == script_owner::studio}};
    };
    out["layout"] = file(found->layout.path, found->layout.owner);
    out["layout"]["there"] = !found->layout.text.empty();
    if (found->encounter)
        out["encounter"] = file(found->encounter->path, found->encounter->owner);
    json problems = json::array();
    if (found->encounter)
        problems = problems_of(on, found->encounter->path, found->encounter->text);
    else if (!found->layout.text.empty())
        problems = problems_of(on, found->layout.path, found->layout.text);
    out["problems"] = problems;
    return out;
}

/// Holds `doc` as the file `path` and says what is wrong with it now.
result keep(studio_session& on, const std::string& command, const std::string& path,
            const json& doc) {
    const std::string text = owned_encounter(doc);
    auto held = hold(on, command, {{path, text}});
    if (held)
        (*held)["problems"] = problems_of(on, path, text);
    return held;
}

/// Refused unless the studio may write the file the subject's places go to.
core::result<void> may_write(const subject& on_what) {
    if (on_what.encounter) {
        if (on_what.encounter->owner != script_owner::studio)
            return refuse(on_what.encounter->path +
                          " was written or changed by hand, so the studio only reads it. The "
                          "command encounter.improve makes an improved version of it the studio "
                          "can change, and encounter.copy a copy.");
    } else if (on_what.layout.owner != script_owner::studio) {
        return refuse(on_what.layout.path +
                      " was written or changed by hand, so the studio only reads it. Change the "
                      "place in that file, or move the file out of the pack and the studio "
                      "writes one of its own.");
    }
    return {};
}

result move(studio_session& on, const std::string& command, const json& args) {
    auto found = subject_of(on, args);
    if (!found)
        return std::unexpected(found.error());
    if (const auto may = may_write(*found); !may)
        return std::unexpected(may.error());
    const std::string id = args["body"].get<std::string>();
    const auto there = checker_of(on).bodies(found->system, {});
    if (std::ranges::find(there, id, &tools::pack::body_fact::id) == there.end()) {
        std::string has;
        for (const auto& one : there)
            has += (has.empty() ? "" : ", ") + one.id;
        return refuse(has.empty() ? "The system " + found->system +
                                        " shows no bodies, so there is nothing to move. The "
                                        "pack's content/cockpit.json gives them under 'scenery'."
                                  : "The system " + found->system + " has no body named " + id +
                                        ". Its bodies are: " + has + ".");
    }
    json& doc = found->encounter ? found->encounter->doc : found->layout.doc;
    if (!doc.contains("bodies"))
        doc["bodies"] = json::object();
    doc["bodies"][id]["place"] = args["place"];
    const std::string path = found->encounter ? found->encounter->path : found->layout.path;
    // (The reader says what is wrong with a place.)
    const std::string text = owned_encounter(doc);
    if (found->encounter) {
        const auto name = args["encounter"].get<std::string>();
        if (const auto read = games::supply::read_place_encounter(text, name, path); !read)
            return std::unexpected(read.error());
    } else if (const auto read = games::supply::read_body_layout(text, path); !read) {
        return std::unexpected(read.error());
    }
    return keep(on, command, path, doc);
}

result reset(studio_session& on, const std::string& command, const json& args) {
    auto found = subject_of(on, args);
    if (!found)
        return std::unexpected(found.error());
    if (const auto may = may_write(*found); !may)
        return std::unexpected(may.error());
    json& doc = found->encounter ? found->encounter->doc : found->layout.doc;
    const std::string one = args.value("body", std::string());
    bool changed = false;
    if (doc.contains("bodies")) {
        json left = json::object();
        for (const auto& [id, body] : doc["bodies"].items()) {
            json kept = body;
            if ((one.empty() || id == one) && kept.contains("place")) {
                kept.erase("place");
                changed = true;
            }
            if (!kept.empty())
                left[id] = kept;
        }
        doc["bodies"] = std::move(left);
        if (found->encounter && doc["bodies"].empty())
            doc.erase("bodies");
    }
    if (!changed)
        return refuse("Nothing is moved there, so there is nothing to put back.");
    return keep(on, command, found->encounter ? found->encounter->path : found->layout.path, doc);
}

} // namespace

void add_body_commands(std::vector<command>& all) {
    static const argument system{"system", type::text, false,
                                 "the system's name (with encounter, its first where left out)"};
    static const argument encounter{"encounter", type::text, false,
                                    "an encounter's name: its own places, while it lasts"};
    all.push_back({"body.list",
                   false,
                   "the bodies of a system and where they stand; with neither argument, the "
                   "systems that have bodies",
                   {system, encounter},
                   list});
    all.push_back({"body.move",
                   true,
                   "puts a body at a place, in the system's layout or in an encounter",
                   {{"body", type::text, true, "sys.world, sys.second or sys.sun"},
                    {"place", type::list, true, "[across, ahead, up] in units"},
                    system,
                    encounter},
                   move});
    all.push_back(
        {"body.reset",
         true,
         "puts a moved body, or all of them, back",
         {{"body", type::text, false, "which one (all where left out)"}, system, encounter},
         reset});
}

} // namespace starspeed::studio
