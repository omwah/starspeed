// The studio's commands for encounters, all named `encounter.`: see commands.h. An encounter is a
// file of its own (`encounters/<name>.json`). The studio changes one only if it wrote it
// (ownership.h); every change is read by the game's own reader, and the pack checker's rules say
// what is wrong with the result.

#include "games/common/dialog/dialog.h"
#include "games/wide/supply/place_encounter_json.h"
#include "pack/pack_tool.h"
#include "studio/core/command_table.h"
#include "studio/core/json_edit.h"
#include "studio/core/ownership.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <map>
#include <memory>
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
        return refuse(*file + ": " + doc.error().message);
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

/// Holds `doc` as the encounter `name`, as one step, and says what is wrong with it now.
result keep(studio_session& on, const std::string& command, const std::string& file,
            const json& doc) {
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
        }
        out.push_back(std::move(one));
    }
    return json{{"encounters", out}};
}

result show(studio_session& on, const std::string&, const json& args) {
    const auto found = load(on.pack, text_arg(args, "name"));
    if (!found)
        return std::unexpected(found.error());
    return json{{"file", found->file},
                {"owner", owner_words(found->owner)},
                {"editable", found->owner == script_owner::studio},
                {"encounter", found->doc},
                {"problems", problems_of(on, found->file, found->text)}};
}

result options(studio_session& on, const std::string&, const json&) {
    const auto& facts = checker_of(on).facts();
    json systems = json::array(), peoples = json::array(), bays = json::array();
    for (const auto& s : facts.systems)
        systems.push_back({{"name", s.system}, {"cluster", s.cluster}});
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
    return keep(on, command, *file, from->doc);
}

result set(studio_session& on, const std::string& command, const json& args) {
    return change(on, command, args, [&](json& doc) -> core::result<void> {
        for (const auto& [key, value] : args["values"].items()) {
            if (key == "ships")
                return refuse("Ships are changed one at a time, with encounter.add_ship, "
                              "encounter.set_ship and encounter.remove_ship.");
            // (The player's numbers, what stays and the bodies are changed member by member.)
            if ((key == "player" || key == "keeps" || key == "bodies") && value.is_object()) {
                json into = doc.contains(key) && doc[key].is_object() ? doc[key] : json::object();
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
        const auto at = ship_of(doc, args);
        if (!at)
            return std::unexpected(at.error());
        doc["ships"].erase(*at);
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
        if (other == name)
            continue;
        const auto file = std::string(folder) + other + ".json";
        const auto text = on.pack.read(file);
        if (!text || !*text)
            continue;
        const auto them = games::supply::read_place_encounter(**text, other, file);
        if (them &&
            std::ranges::find_first_of(them->at, read->at) != them->at.end() &&
            (them->priority > read->priority ||
             (them->priority == read->priority && other < name)))
            before.push_back(other);
    }
    return json{{"at", read->at},
                {"repeat", {{"most", read->repeat}, {"seen", seen}, {"holds", again}}},
                {"conditions", conditions},
                {"chance", read->chance},
                {"looked_at_first", before},
                {"could_happen", again && all}};
}

} // namespace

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
    all.push_back({"encounter.remove_ship", true, "takes a ship out", {name, ship}, remove_ship});
    all.push_back({"encounter.move",
                   true,
                   "moves ships together by the same distance, as one step",
                   {name,
                    {"ships", type::list, true, "their numbers from 1; 0 is the player's ship"},
                    {"by", type::list, true, "[across, ahead, up] in units"}},
                   move_ships});
    all.push_back({"encounter.why",
                   false,
                   "whether an encounter would happen with these variables, question by question",
                   {name,
                    {"values", type::object, false, "the game's variables (0 where not given)"},
                    {"seen", type::whole, false, "how often it has happened already"}},
                   why});
}

} // namespace starspeed::studio
