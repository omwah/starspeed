// The studio's commands for star systems, all named `system.`: see commands.h. A system is an entry
// of its cluster's file (`clusters/<n>.json`); what else there is of it lies in other files, which
// `system.show` names.

#include "games/common/campaign/travel.h"
#include "games/common/supply/screen_words.h"
#include "games/wide/supply/body_layout_json.h"
#include "games/wide/supply/place_encounter_json.h"
#include "games/wide/supply/ports_json.h"
#include "studio/core/data_edit.h"
#include "studio/core/file_words.h"
#include "studio/core/game_words.h"
#include "studio/core/json_edit.h"
#include "studio/core/made_files.h"
#include "studio/core/system_file.h"
#include "studio/core/system_journeys.h"

#include <algorithm>
#include <cctype>
#include <optional>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

constexpr const char* screen_words_file = "content/screen_words.json";
constexpr const char* second_words_file = "words/screens.json";

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

const char* kind_words(const content::star_system& system) {
    return system.trailer[5] == 2 ? "home" : system.trailer[5] == 1 ? "colony" : "empty";
}

/// The deposits of a system as its file is to give them.
json deposits_of(const held_game& game, const content::star_system& system) {
    const auto& layout = game.data().systems;
    json out = json::array();
    for (const auto one : system.deposits) {
        if (one == 0xFF) {
            out.push_back(nullptr);
            continue;
        }
        const std::size_t kind = one & 0x0F;
        json type = kind;
        if (layout.declared && kind < layout.kinds.size())
            type = layout.kinds[kind].name;
        out.push_back({{"type", type}, {"mined", (one & 0x10) != 0}});
    }
    return out;
}

/// Whether `text` has the number `number` as a word of its own.
bool has_number(std::string_view text, int number) {
    const auto word = std::to_string(number);
    const auto letter = [&](std::size_t at) {
        return at < text.size() && std::isalnum(static_cast<unsigned char>(text[at]));
    };
    for (auto at = text.find(word); at != std::string_view::npos; at = text.find(word, at + 1))
        if ((at == 0 || !letter(at - 1)) && !letter(at + word.size()))
            return true;
    return false;
}

/// The systems of other clusters whose pages have the same line, by name: the lines go by a
/// system's place in its own cluster's list.
std::vector<std::string> same_line(const held_game& game, const system_place& place) {
    std::vector<std::string> out;
    for (const auto& one : systems_of(game))
        if (one.index == place.index && one.cluster != place.cluster)
            out.push_back(one.in(game).name);
    return out;
}

struct about {
    held_game game;
    system_place place;
};

core::result<about> read_system(studio_session& on, const json& args) {
    auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    auto place = system_asked(*game, args);
    if (!place)
        return std::unexpected(place.error());
    return about{std::move(*game), std::move(*place)};
}

result list(studio_session& on, const std::string&, const json&) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    json out = json::array();
    for (const auto& one : systems_of(*game)) {
        const auto& system = one.in(*game);
        json entry{{"system", system.name},
                   {"cluster", one.cluster},
                   {"number", one.index},
                   {"position", {system.x, system.y, system.z}},
                   {"holder", people_words(*game, system.species)},
                   {"kind", kind_words(system)},
                   {"deposits", std::ranges::count_if(
                                    system.deposits, [](auto deposit) { return deposit != 0xFF; })},
                   {"file", one.file}};
        if (!system.id.empty())
            entry["id"] = system.id;
        if (system.retired)
            entry["retired"] = true;
        for (const auto& [name, value] : system.fields)
            entry["fields"][name] = value;
        out.push_back(std::move(entry));
    }
    return json{{"systems", out}};
}

/// A value of the answer of `system.show`: where it lies and which command changes it.
json told(json value, const std::string& file, const std::string& at, const std::string& command) {
    return {{"value", std::move(value)}, {"file", file}, {"at", at}, {"change_with", command}};
}

json only_read(json value, const std::string& file, const std::string& why) {
    return {{"value", std::move(value)}, {"file", file}, {"change_with", nullptr}, {"why", why}};
}

result show(studio_session& on, const std::string&, const json& args) {
    const auto found = read_system(on, args);
    if (!found)
        return std::unexpected(found.error());
    const auto& [game, place] = *found;
    const auto& system = place.in(game);
    const auto key = in_small_letters(system.key());
    const std::string at = place.at() + "/";
    json out{{"system", system.name}, {"cluster", place.cluster}, {"number", place.index}};
    json values;
    if (system.retired)
        out["retired"] = true;
    values["name"] = told(system.name, place.file, at + "name", "system.rename");
    if (!system.id.empty())
        values["id"] = only_read(system.id, place.file,
                                 "Other files find the system by its id, so the studio does not "
                                 "change it.");
    values["position"] =
        told({system.x, system.y, system.z}, place.file, at + "position", "system.set");
    values["holder"] =
        told(game.species_name(system.species), place.file, at + "species", "system.set");
    values["holder"]["called"] = people_words(game, system.species);
    values["kind"] = told(kind_words(system), place.file, at + "kind", "system.set");
    for (const auto& [name, byte] :
         {std::pair{"surveyed", 2}, std::pair{"visited", 1}, std::pair{"taken", 3}})
        values[name] = told(system.trailer[static_cast<std::size_t>(byte)] != 0, place.file,
                            at + name, "system.set");
    for (const auto& field : game.data().systems.fields) {
        const auto held = system.fields.find(field.name);
        auto one = told(held != system.fields.end() ? json(held->second) : json(nullptr),
                        place.file, at + "fields/" + place_part(field.name), "system.set");
        one["least"] = field.least;
        one["most"] = field.most;
        values[field.name] = std::move(one);
    }
    values["deposits"] =
        told(deposits_of(game, system), place.file, at + "deposits", "system.set_deposits");
    values["deposits"]["places"] = game.data().systems.places;
    for (const auto& kind : game.data().systems.kinds)
        values["deposits"]["kinds"].push_back(game.data().systems.declared
                                                  ? json(kind.name)
                                                  : json(values["deposits"]["kinds"].size()));
    values["words"] =
        told(page_line(game, place.index), screen_words_file,
             "system_page/descriptions/" + std::to_string(place.index), "system.set_words");
    if (const auto second = on.pack.read(second_words_file);
        second && *second && is_system_words_file(second_words_file, **second))
        values["words"]["also_in"] = second_words_file;
    if (const auto others = same_line(game, place); !others.empty())
        values["words"]["also_of"] = others;
    out["values"] = std::move(values);

    // What is sold and bought there.
    const auto& people = game.species_name(system.species);
    json trade{{"people", people}, {"file", "prices.json"}, {"change_with", "price.set"}};
    trade["traded"] = game.data().prices.contains(people);
    const auto own = game.data().system_prices.find(games::trade::system_key(system.key()));
    trade["own_prices"] = own != game.data().system_prices.end();
    tell_source(trade, game, "prices.json");
    trade["see"] = "price.show system=" + system.name;
    out["trade"] = std::move(trade);

    json journeys = json::array();
    for (const auto& other : systems_of(game)) {
        if (other.cluster != place.cluster || other.index == place.index || other.in(game).retired)
            continue;
        const auto& to = other.in(game);
        journeys.push_back({{"to", to.name},
                            {"length", journey_length(system, to)},
                            {"legs", journey_legs_between(game, place.cluster, system, to)}});
    }
    out["journeys"] = std::move(journeys);

    // What lies in other files: who may change it, and how.
    json elsewhere = json::array();
    const auto there = [&](const std::string& what, const std::string& file,
                           const std::string& how) {
        elsewhere.push_back({{"what", what}, {"file", file}, {"how", how}});
    };
    if (const auto cockpit = on.pack.read("content/cockpit.json");
        cockpit && *cockpit &&
        in_small_letters(**cockpit).find('"' + key + '"') != std::string::npos)
        there("Its worlds, sun and stations", "content/cockpit.json",
              "Change single numbers with data.set.");
    for (const auto& file : on.pack.files()) {
        const auto text = file.ends_with(".json") &&
                                  (file.starts_with("bodies/") || file.starts_with("encounters/"))
                              ? on.pack.read(file)
                              : core::result<std::optional<std::string>>(std::nullopt);
        if (!text || !*text)
            continue;
        if (file.starts_with("bodies/")) {
            const auto read = games::supply::read_body_layout(**text, file);
            if (read && in_small_letters(read->system) == key)
                there("Where its bodies stand", file, "Use body.move system=" + system.name + ".");
        } else {
            const auto name = file.substr(11, file.size() - 16);
            const auto read = games::supply::read_place_encounter(**text, name, file);
            if (read && std::ranges::any_of(read->at, [&](const std::string& one) {
                    return in_small_letters(one) == key;
                }))
                there("The encounter " + name, file, "Use encounter.show name=" + name + ".");
        }
    }
    if (const auto ports = on.pack.read(std::string(games::supply::ports_path));
        ports && *ports && in_small_letters(**ports).find('"' + key + '.') != std::string::npos)
        there("Its docking places", std::string(games::supply::ports_path),
              "Change single numbers with data.set.");
    if (const auto picture = page_picture_of(on.pack, game, key); picture.there)
        there("Its picture", picture.path, "The picture is made in another program.");
    out["elsewhere"] = std::move(elsewhere);
    return out;
}

/// Says where the words of a system still give a number of a field that is another now.
void say_old_numbers(data_edit& edit, const std::string& system, const std::string& line,
                     const std::string& field, const json& was, const json& now) {
    if (was.is_number_integer() && now.is_number_integer() && was != now &&
        has_number(line, was.get<int>()))
        edit.say("The line on " + system + "'s page still has the number " +
                 std::to_string(was.get<int>()) + ", which " + field + " was: \"" + line +
                 "\" The line was not changed.");
}

result set(studio_session& on, const std::string& command, const json& args) {
    const auto found = read_system(on, args);
    if (!found)
        return std::unexpected(found.error());
    const auto& [game, place] = *found;
    const auto& system = place.in(game);
    const auto& values = args["values"];
    const auto& layout = game.data().systems;
    std::vector<std::string> fields;
    for (const auto& field : layout.fields)
        fields.push_back(field.name);
    const std::string takes = "position, holder, kind, surveyed, visited, taken" +
                              (fields.empty() ? std::string() : ", " + listed(fields));
    if (values.empty())
        return refuse("Give at least one value of the system, for example values={\"position\": "
                      "[95, 70, 10]}. The values are: " +
                      takes + ".");
    data_edit edit(on);
    for (const auto& [name, value] : values.items()) {
        core::result<void> ok;
        if (name == "position") {
            if (!value.is_array() || value.size() != 3 ||
                !std::ranges::all_of(value,
                                     [](const json& v) { return whole_from(v, -32768, 32767); }))
                return refuse("The position must be three whole numbers from -32768 to 32767, "
                              "across, down and up on the chart, for example [95, 70, 10].");
            // (Only the numbers that change are written.)
            for (std::size_t i = 0; i < 3 && ok; ++i)
                ok = edit.set(place.file, place.at() + "/position/" + std::to_string(i), value[i]);
        } else if (name == "holder" || name == "species") {
            const auto people = people_called(game, value);
            if (!people)
                return std::unexpected(people.error());
            if (*people != system.species)
                ok = edit.set(place.file, place.at() + "/species", *people);
        } else if (name == "kind") {
            if (value != "home" && value != "colony" && value != "empty")
                return refuse("The kind must be home, colony or empty, for example kind=colony.");
            if (value != kind_words(system))
                ok = edit.set(place.file, place.at() + "/kind", value);
        } else if (name == "surveyed" || name == "visited" || name == "taken") {
            if (!value.is_boolean())
                return refuse("The value of " + name + " must be true or false.");
            const std::size_t byte = name == "visited" ? 1 : name == "surveyed" ? 2 : 3;
            if (value.get<bool>() != (system.trailer[byte] != 0))
                ok = edit.set(place.file, place.at() + "/" + name, value);
        } else if (const auto* const field = layout.field(name)) {
            if (!whole_from(value, field->least, field->most))
                return refuse("The value of " + name + " must be a whole number from " +
                              std::to_string(field->least) + " to " + std::to_string(field->most) +
                              ", as rules/systems.json says.");
            ok = edit.set(place.file, place.at() + "/fields/" + place_part(name), value);
            const auto was = system.fields.find(name);
            if (was != system.fields.end())
                say_old_numbers(edit, system.name, page_line(game, place.index), name, was->second,
                                value);
        } else if (name == "name") {
            return refuse("The name has a command of its own, system.rename, for example "
                          "system.rename system=" +
                          system.name + " name=\"Far Reach\".");
        } else if (name == "deposits") {
            return refuse("The deposits have a command of their own, system.set_deposits, for "
                          "example system.set_deposits system=" +
                          system.name + " deposits=[].");
        } else {
            return refuse("A system has no value named " + name + ". Its values are: " + takes +
                          ".");
        }
        if (!ok)
            return std::unexpected(ok.error());
    }
    return edit.finish(command, args, game, [&](data_edit& to, const held_game& after) {
        for (const auto& line : journeys_changed(game, after))
            to.say(line);
        // (Any words of the pack that say a day the system no longer has.)
        if (const auto were = words_of(on.pack, game), are = words_of(on.pack, after);
            were && are) {
            const auto before = days_wrong(*were, system.name);
            // (The line on its own page is told of with its other numbers.)
            const auto own = "\"" + shortened(page_line(after, place.index)) + "\"";
            for (const auto& line : days_wrong(*are, system.name))
                if (std::ranges::find(before, line) == before.end() &&
                    line.find(own) == std::string::npos)
                    to.say(line);
        }
        for (const auto& line : costs_changed(game, after))
            to.say(line);
        const int holder = place.in(after).species;
        if (holder != system.species && holder > 1 &&
            !after.data().prices.contains(after.species_name(holder)))
            to.say("The " + people_words(after, holder) +
                   " have no prices in prices.json, so nothing is traded there until you give them "
                   "some.");
    });
}

result set_deposits(studio_session& on, const std::string& command, const json& args) {
    const auto found = read_system(on, args);
    if (!found)
        return std::unexpected(found.error());
    const auto& [game, place] = *found;
    const auto& layout = game.data().systems;
    std::string kinds;
    for (const auto& kind : layout.kinds)
        kinds += (kinds.empty() ? "" : ", ") + kind.name;
    const std::string how =
        layout.declared
            ? "This pack's kinds are: " + kinds +
                  " (rules/systems.json), and a system has at most " +
                  std::to_string(layout.places) + " deposits. For example, deposits=[\"" +
                  layout.kinds.front().name + "\"] is one deposit, and deposits=[] is none."
            : "This pack has no rules/systems.json, so a kind is a number from 0 to 4 and null is "
              "an empty place, and a system has at most 11 places. For example, deposits=[0, 0, 3] "
              "is three deposits, and deposits=[] is none.";
    json made = json::array();
    for (const auto& one : args["deposits"]) {
        json type = one, mined = false;
        if (one.is_object()) {
            for (const auto& [key, value] : one.items())
                if (key != "type" && key != "mined")
                    return refuse("A deposit has a type and may be mined, and has no \"" + key +
                                  "\". " + how);
            type = one.value("type", json(nullptr));
            mined = one.value("mined", json(false));
            if (!mined.is_boolean() || type.is_null())
                return refuse("A deposit given as an object has its type and, if you like, mined, "
                              "which is true or false. " +
                              how);
        }
        if (type.is_null() && !layout.declared) {
            made.push_back(nullptr);
            continue;
        }
        const bool known = layout.declared
                               ? type.is_string() && layout.kind_named(type.get<std::string>()) >= 0
                               : whole_from(type, 0, 4);
        if (!known)
            return refuse(one_line(type) + " is not a kind of deposit. " + how);
        made.push_back({{"type", type}, {"mined", mined}});
    }
    if (made.size() > layout.places)
        return refuse("There are " + std::to_string(made.size()) +
                      " deposits, which are too many. " + how);
    if (!layout.declared && !made.empty())
        while (made.size() < layout.places)
            made.push_back(nullptr);
    data_edit edit(on);
    const auto at = place.at() + "/deposits";
    // (Without rules/systems.json a system with no deposits has no list.)
    const auto done = !layout.declared && made.empty()            ? edit.remove(place.file, at)
                      : deposits_of(game, place.in(game)) == made ? core::result<void>{}
                                                                  : edit.set(place.file, at, made);
    if (!done)
        return std::unexpected(done.error());
    return edit.finish(command, args, game);
}

result set_words(studio_session& on, const std::string& command, const json& args) {
    const auto found = read_system(on, args);
    if (!found)
        return std::unexpected(found.error());
    const auto& [game, place] = *found;
    const std::string line = args["text"].get<std::string>();
    if (line.empty() || line.find_first_of("\r\n") != std::string::npos)
        return refuse("The text must be one line that is not empty, for example text=\"A quiet "
                      "harbour under a pale moon.\"");
    data_edit edit(on);
    if (const auto ok = write_page_line(on, edit, place.index, line); !ok)
        return std::unexpected(ok.error());
    if (const auto others = same_line(game, place); !others.empty())
        edit.say("The same line is on the page of " + listed(others) +
                 " too, because a line goes by the system's place in its cluster's file. The "
                 "change shows there as well.");
    return edit.finish(command, args, game);
}

} // namespace

std::string page_line(const held_game& game, std::size_t index) {
    const auto& lines = game.content->screens().system_page.descriptions;
    return index < lines.size() ? lines[index] : std::string();
}

core::result<void> write_page_line(studio_session& on, data_edit& edit, std::size_t index,
                                   const std::string& line) {
    const std::string list = "system_page/descriptions";
    if (!edit.text(screen_words_file))
        return refuse("The pack has no content/screen_words.json, so there is no line to change. "
                      "Make the file with the text {} in it, and run the command again.");
    json lines = edit.value(screen_words_file, list);
    core::result<void> ok;
    if (lines.is_array() && index == lines.size()) {
        ok = edit.append(screen_words_file, list, line);
    } else if (lines.is_array() && index < lines.size()) {
        ok = edit.set(screen_words_file, list + "/" + std::to_string(index), line);
    } else {
        // (The lines go by the systems' numbers, so those before it get empty ones.)
        if (!lines.is_array())
            lines = json::array();
        while (lines.size() < index)
            lines.push_back("");
        lines.push_back(line);
        ok = edit.set(screen_words_file, list, lines);
    }
    if (!ok)
        return ok;
    if (const auto second = on.pack.read(second_words_file);
        second && *second && is_system_words_file(second_words_file, **second))
        if (const auto held = edit.value(second_words_file, "systems"); held.is_array()) {
            if (index == held.size())
                return edit.append(second_words_file, "systems", line);
            if (index < held.size())
                return edit.set(second_words_file, "systems/" + std::to_string(index), line);
        }
    return {};
}

bool has_layout_of(const project& pack, const std::string& path, const std::string& key) {
    const auto text = pack.read(path);
    if (!text || !*text)
        return false;
    const auto read = games::supply::read_body_layout(**text, path);
    return read && in_small_letters(read->system) == key;
}

std::vector<system_place> systems_of(const held_game& game) {
    std::vector<system_place> out;
    for (const auto& [number, cluster] : game.clusters)
        for (std::size_t i = 0; i < cluster.systems.size(); ++i)
            out.push_back({"clusters/" + std::to_string(number) + ".json", number, i});
    return out;
}

core::result<system_place> system_called(const held_game& game, const std::string& name,
                                         std::optional<long long> cluster) {
    const auto wanted = in_small_letters(name);
    std::vector<system_place> by_key, by_name;
    std::vector<std::string> known;
    for (const auto& one : systems_of(game)) {
        if (cluster && one.cluster != *cluster)
            continue;
        const auto& system = one.in(game);
        known.push_back(system.name);
        if (in_small_letters(system.key()) == wanted)
            by_key.push_back(one);
        else if (in_small_letters(system.name) == wanted)
            by_name.push_back(one);
    }
    const auto& found = by_key.empty() ? by_name : by_key;
    if (found.empty()) {
        if (cluster && known.empty())
            return refuse("The pack has no cluster " + std::to_string(*cluster) + " with systems.");
        return core::fail(core::errc::not_found,
                          (cluster ? "Cluster " + std::to_string(*cluster) : "The pack") +
                              " has no system named " + name +
                              ". Its systems are: " + listed(known) + ".");
    }
    if (found.back().cluster != found.front().cluster) {
        std::vector<std::string> in;
        for (const auto& one : found)
            if (const auto number = std::to_string(one.cluster);
                std::ranges::find(in, number) == in.end())
                in.push_back(number);
        return refuse("More than one cluster has a system called " + name + ": " + listed(in) +
                      ". Say which is meant with cluster, for example cluster=" + in.back() + ".");
    }
    return found.front();
}

core::result<system_place> system_asked(const held_game& game, const json& args) {
    return system_called(game, args["system"].get<std::string>(),
                         args.contains("cluster") ? std::optional(args["cluster"].get<long long>())
                                                  : std::nullopt);
}

std::vector<int> clusters_with_another(const held_game& game, const system_place& place) {
    std::vector<int> out;
    for (const auto& one : systems_of(game))
        if (one.cluster != place.cluster && (out.empty() || out.back() != one.cluster) &&
            in_small_letters(one.in(game).key()) == in_small_letters(place.in(game).key()))
            out.push_back(one.cluster);
    return out;
}

core::result<int> people_called(const held_game& game, const json& name) {
    std::vector<std::string> known;
    for (const auto& one : game.data().species_list) {
        if ((name.is_number_integer() && name.get<long long>() == one.number) ||
            (name.is_string() && (in_small_letters(name.get<std::string>()) == one.name ||
                                  in_small_letters(name.get<std::string>()) ==
                                      in_small_letters(people_words(game, one.number)))))
            return one.number;
        known.push_back(one.name);
    }
    if (name == 0 || name == "nobody" || name.is_null())
        return 0;
    if (name == 1 || name == "player" || name == "the player's people")
        return 1;
    return core::fail(core::errc::not_found,
                      "The pack has no people named " +
                          (name.is_string() ? name.get<std::string>() : one_line(name)) +
                          ". Its peoples are: " + listed(known) +
                          ". A system may also be held by nobody, or by player, the player's own "
                          "people.");
}

int journey_length(const content::star_system& a, const content::star_system& b) {
    return games::common::system_distance(a.x - b.x, a.y - b.y, a.z - b.z);
}

int journey_legs_between(const held_game& game, int cluster, const content::star_system& a,
                         const content::star_system& b) {
    int legs = 0;
    for (const auto& [length, count] : game.leg_lengths(cluster, journey_length(a, b)))
        legs += count;
    return legs;
}

std::vector<std::string> journeys_changed(const held_game& before, const held_game& after) {
    std::vector<std::string> out;
    const auto places = systems_of(after);
    const auto count = [](int legs) {
        return std::to_string(legs) + (legs == 1 ? " leg" : " legs");
    };
    int longest_was = 0, longest = 0;
    std::string from_to;
    for (std::size_t i = 0; i < places.size(); ++i)
        for (std::size_t j = i + 1; j < places.size(); ++j) {
            const auto &a = places[i], &b = places[j];
            if (a.cluster != b.cluster)
                continue;
            // (0: a new game had no such journey, or has none.)
            const auto held = before.clusters.find(a.cluster);
            const bool there = held != before.clusters.end() &&
                               held->second.systems.size() > b.index && !a.in(before).retired &&
                               !b.in(before).retired;
            const int was =
                there ? journey_legs_between(before, a.cluster, a.in(before), b.in(before)) : 0;
            const int now = a.in(after).retired || b.in(after).retired
                                ? 0
                                : journey_legs_between(after, a.cluster, a.in(after), b.in(after));
            longest_was = std::max(longest_was, was);
            const auto way = a.in(after).name + " to " + b.in(after).name;
            if (now > longest)
                longest = now, from_to = way;
            if (was != now && was != 0 && now != 0)
                out.push_back(way + ": " + count(was) + ", now " + std::to_string(now) + ".");
        }
    if (longest != longest_was && longest != 0 && longest_was != 0)
        out.push_back("The longest journey was " + count(longest_was) + " and is now " +
                      std::to_string(longest) + " (" + from_to + ").");
    return out;
}

void add_system_commands(std::vector<command>& all) {
    static const argument system{"system", type::text, true, "the system's name"};
    static const argument cluster{"cluster", type::whole, false,
                                  "the cluster the system is in, needed only where two clusters "
                                  "have a system of that name"};
    all.push_back({"system.list",
                   false,
                   "the star systems: where each is, who holds it, its deposits and fields",
                   {},
                   list});
    all.push_back({"system.show",
                   false,
                   "everything there is of a star system: each value with its file and the command "
                   "that changes it, the journeys from it, and what lies in other files",
                   {system, cluster},
                   show});
    all.push_back({"system.set", true,
                   "changes values of a star system, and says how the journeys change. It reaches "
                   "new games only",
                   with_data_arguments(
                       {system,
                        cluster,
                        {"values", type::object, true,
                         "the values to change: position [across, down, up], holder (a people's "
                         "name, nobody or player), kind (home, colony, empty), surveyed, visited, "
                         "taken, and the game's own fields by name"}}),
                   set});
    all.push_back({"system.set_deposits", true,
                   "sets what can be mined at a star system. It reaches new games only",
                   with_data_arguments({system,
                                        cluster,
                                        {"deposits", type::list, true,
                                         "the kinds of the deposits, one for each, as [\"ice\", "
                                         "\"ice\"]; system.show lists the kinds"}}),
                   set_deposits});
    all.push_back({"system.set_words", true, "sets the line on a star system's page",
                   with_data_arguments({system, cluster, {"text", type::text, true, "the line"}}),
                   set_words});
}

} // namespace starspeed::studio
