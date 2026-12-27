// The studio's commands that change which star systems a pack has: `system.add`, `system.rename`,
// `system.mentions`, `system.remove` and `system.restore`. A system's number, its place in its
// cluster's file, never changes: a new one goes to the end, and one taken out is marked `retired`
// and stays in the file.

#include "games/wide/supply/ports_json.h"
#include "studio/core/data_edit.h"
#include "studio/core/json_edit.h"
#include "studio/core/system_file.h"
#include "studio/core/system_mentions.h"

#include <algorithm>
#include <optional>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

constexpr const char* cockpit_file = "content/cockpit.json";

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

struct about {
    held_game game;
    system_place place;
};

core::result<about> read_system(studio_session& on, const json& args) {
    auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    auto place = system_called(*game, args["system"].get<std::string>());
    if (!place)
        return std::unexpected(place.error());
    return about{std::move(*game), std::move(*place)};
}

/// Why `name` cannot be a system's name; `but` is the system that is to have it, if it is there.
std::optional<std::string> name_fault(const held_game& game, const std::string& name,
                                      const std::optional<system_place>& but) {
    if (name.empty() || name.front() == ' ' || name.back() == ' ' ||
        std::ranges::any_of(name, [](char c) { return static_cast<unsigned char>(c) < 0x20; }))
        return "The name must be one line of text without spaces at its ends, for example "
               "name=\"Far Reach\".";
    for (const auto& one : systems_of(game)) {
        if (but && one.cluster == but->cluster && one.index == but->index)
            continue;
        const auto& system = one.in(game);
        const auto wanted = in_small_letters(name);
        if (wanted != in_small_letters(system.name) && wanted != in_small_letters(system.key()))
            continue;
        return "The pack has a system called " + system.name +
               (system.name == system.key() ? std::string()
                                            : " already, which its files call " + system.key()) +
               (system.retired ? ", which was taken out of new games and is still in begun ones"
                               : std::string()) +
               ". Capital letters do not count. Give another name.";
    }
    return std::nullopt;
}

/// What files are to call a new system shown as `name`: the name in small letters where that can
/// stand in every file, else a plain one made from it (`far_reach`).
std::string plain_key(const held_game& game, const std::string& name) {
    std::string made;
    for (const char c : in_small_letters(name))
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')
            made += c;
        else if (!made.empty() && made.back() != '_')
            made += '_';
    while (!made.empty() && made.back() == '_')
        made.pop_back();
    if (made.empty())
        made = "system";
    for (int n = 2;; ++n) {
        const auto key = n == 2 ? made : made + "_" + std::to_string(n - 1);
        if (std::ranges::none_of(systems_of(game), [&](const system_place& one) {
                return in_small_letters(one.in(game).key()) == key ||
                       in_small_letters(one.in(game).name) == key;
            }))
            return key;
    }
}

json told(const std::vector<system_mention>& all) {
    json out = json::array();
    for (const auto& one : all)
        out.push_back({{"file", one.file}, {"line", one.line}, {"text", one.text}});
    return out;
}

/// The mentions for a sentence: `scripts/main.lua line 12 ("haven")`.
std::string places_of(const std::vector<system_mention>& all) {
    constexpr std::size_t most = 12;
    std::vector<std::string> out;
    for (const auto& one : all)
        if (out.size() < most)
            out.push_back(one.file + " line " + std::to_string(one.line) + " (" + one.text + ")");
    return listed(out) + (all.size() > most ? ", and " + std::to_string(all.size() - most) + " more"
                                            : std::string());
}

struct sorted_mentions {
    std::vector<system_mention> names, prose, own, own_prose, numbers;
};

core::result<sorted_mentions> look(studio_session& on, const about& what) {
    auto found = mentions_of(on.pack, what.game, what.place);
    if (!found)
        return std::unexpected(found.error());
    sorted_mentions out;
    for (auto& one : found->named) {
        auto& to =
            one.own ? (one.prose ? out.own_prose : out.own) : (one.prose ? out.prose : out.names);
        to.push_back(std::move(one));
    }
    out.numbers = std::move(found->numbers);
    return out;
}

result mentions(studio_session& on, const std::string&, const json& args) {
    const auto what = read_system(on, args);
    if (!what)
        return std::unexpected(what.error());
    const auto found = look(on, *what);
    if (!found)
        return std::unexpected(found.error());
    const auto& system = what->place.in(what->game);
    auto own = found->own;
    own.insert(own.end(), found->own_prose.begin(), found->own_prose.end());
    json out{{"system", system.name},
             {"called_in_files", system.key()},
             {"number", what->place.index},
             {"found_by", told(found->names)},
             {"said_in_words", told(found->prose)},
             {"its_own", told(own)},
             {"numbers", told(found->numbers)}};
    const bool first = what->place.index == 0;
    out["can_be_removed"] =
        !first && !system.retired && found->names.empty() && found->prose.empty();
    json says = json::array();
    if (first)
        says.push_back("A game begins at " + system.name + ", so it cannot be removed.");
    if (system.retired)
        says.push_back(system.name +
                       " has been removed already. The command system.restore system=" +
                       system.name + " brings it back.");
    if (!found->numbers.empty())
        says.push_back(
            "The lines under numbers give a system by a bare number, or compare one with "
            "it. A program cannot tell which system is meant: " +
            system.name + " is number " + std::to_string(what->place.index) +
            ", counted from 0. A variable of the pack's own may count from 1, so that no system is "
            "0, "
            "and there it is " +
            std::to_string(what->place.index + 1) + ". In a script, ss.system(\"" +
            in_small_letters(system.key()) + "\") says it by name.");
    out["says"] = std::move(says);
    return out;
}

/// Gives the system `to` what `content/cockpit.json` has under the name of `from`: its worlds, its
/// second body, its sky and where its sun stands. Whether there was anything.
core::result<bool> copy_look(data_edit& edit, const std::string& from, const std::string& to) {
    if (!edit.text(cockpit_file))
        return false;
    bool any = false;
    const auto scenery = edit.value(cockpit_file, "scenery");
    if (!scenery.is_object())
        return false;
    for (const auto& [part, held] : scenery.items()) {
        if (!held.is_object())
            continue;
        for (const auto& [list, places] : held.items()) {
            if (!places.is_object())
                continue;
            for (const auto& [name, look] : places.items()) {
                if (in_small_letters(name) != from)
                    continue;
                const auto ok = edit.set(cockpit_file,
                                         "scenery/" + place_part(part) + "/" + place_part(list) +
                                             "/" + place_part(to),
                                         look);
                if (!ok)
                    return std::unexpected(ok.error());
                any = true;
            }
        }
    }
    return any;
}

/// Gives the system `to` docking places on the terms of those of `from`; their names.
core::result<std::vector<std::string>> copy_ports(data_edit& edit, const std::string& from,
                                                  const std::string& to) {
    std::vector<std::string> out;
    const std::string file(games::supply::ports_path);
    if (!edit.text(file))
        return out;
    const auto ports = edit.value(file, "ports");
    if (ports.is_object())
        for (const auto& [name, terms] : ports.items()) {
            if (!in_small_letters(name).starts_with(from + "."))
                continue;
            const auto port = to + name.substr(from.size());
            if (const auto ok = edit.set(file, "ports/" + place_part(port), terms); !ok)
                return std::unexpected(ok.error());
            out.push_back(port);
        }
    return out;
}

result add(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    if (game->clusters.empty())
        return refuse("The pack has no clusters/<n>.json, so there is no list to add a system to.");
    const auto name = args["name"].get<std::string>();
    if (const auto fault = name_fault(*game, name, std::nullopt))
        return refuse(*fault);
    const auto& position = args["position"];
    if (position.size() != 3 ||
        !std::ranges::all_of(position, [](const json& v) { return whole_from(v, -32768, 32767); }))
        return refuse("The position must be three whole numbers from -32768 to 32767, across, down "
                      "and up on the chart, for example [95, 70, 10].");
    std::optional<system_place> like;
    if (args.contains("like")) {
        const auto found = system_called(*game, args["like"].get<std::string>());
        if (!found)
            return std::unexpected(found.error());
        like = *found;
    }
    int cluster = like ? like->cluster : game->clusters.begin()->first;
    if (args.contains("cluster")) {
        const auto asked = args["cluster"].get<long long>();
        std::vector<std::string> known;
        for (const auto& [number, held] : game->clusters)
            known.push_back(std::to_string(number));
        if (std::ranges::find(known, std::to_string(asked)) == known.end())
            return refuse("The pack has no cluster " + std::to_string(asked) +
                          ". Its clusters are: " + listed(known) + ".");
        cluster = static_cast<int>(asked);
    }
    const system_place made{"clusters/" + std::to_string(cluster) + ".json", cluster,
                            game->clusters.at(cluster).systems.size()};
    const auto key = plain_key(*game, name);
    json entry{{"name", name}};
    if (key != in_small_letters(name))
        entry["id"] = key;
    entry["position"] = position;
    entry["kind"] = "empty";

    data_edit edit(on);
    if (const auto ok = edit.append(made.file, "systems", entry); !ok)
        return std::unexpected(ok.error());
    edit.say(name + " is system " + std::to_string(made.index) +
             " of the cluster. Nobody holds it and nothing can be mined there. Change that with "
             "system.set and system.set_deposits.");
    if (like) {
        const auto& from = like->in(*game);
        const auto from_key = in_small_letters(from.key());
        const auto look = copy_look(edit, from_key, key);
        if (!look)
            return std::unexpected(look.error());
        const auto ports = copy_ports(edit, from_key, key);
        if (!ports)
            return std::unexpected(ports.error());
        edit.say(*look
                     ? name + " looks like " + from.name + " from a ship there."
                     : from.name + " has no look of its own in content/cockpit.json, so there was "
                                   "none to copy.");
        if (!ports->empty())
            edit.say("Its docking places have the terms of those of " + from.name + ": " +
                     listed(*ports) + ".");
        if (const auto line = page_line(*game, like->index); !line.empty()) {
            // (Another cluster's system of the same number has the line already.)
            if (!page_line(*game, made.index).empty())
                edit.say("Its page has the line \"" + page_line(*game, made.index) +
                         "\", because a line goes by the system's place in its cluster's file and "
                         "another cluster has one there.");
            else if (const auto ok = write_page_line(on, edit, made.index, line); !ok)
                return std::unexpected(ok.error());
            else
                edit.say("Its page has the line of " + from.name +
                         ". Change it with system.set_words.");
        }
        for (const auto& path : on.pack.files())
            if (path.starts_with("bodies/") && path.ends_with(".json") &&
                has_layout_of(on.pack, path, from_key))
                edit.say("Where the bodies of " + from.name + " stand is changed by " + path +
                         ", which was not copied. Place those of " + name + " with body.move.");
    }
    if (entry.contains("id"))
        edit.say("The pack's files and scripts find it as " + key +
                 ", which is its id, because what files find a system by has only letters, digits, "
                 "- and _.");
    edit.say("The studio makes no picture for its page. To give it one, save it as "
             "pictures/systems/" +
             key + ".png.");
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        for (const auto& line : journeys_changed(*game, after))
            to.say(line);
    });
}

result rename(studio_session& on, const std::string& command, const json& args) {
    const auto what = read_system(on, args);
    if (!what)
        return std::unexpected(what.error());
    const auto& [game, place] = *what;
    const auto& system = place.in(game);
    const auto name = args["name"].get<std::string>();
    if (const auto fault = name_fault(game, name, place))
        return refuse(*fault);
    const auto found = look(on, *what);
    if (!found)
        return std::unexpected(found.error());
    data_edit edit(on);
    core::result<void> ok;
    if (name != system.name) {
        if (system.id.empty())
            ok = edit.set(place.file, place.at() + "/id", system.name);
        else if (system.id == name) // (its first name again)
            ok = edit.remove(place.file, place.at() + "/id");
        if (ok)
            ok = edit.set(place.file, place.at() + "/name", name);
        if (!ok)
            return std::unexpected(ok.error());
    }
    auto prose = found->prose;
    prose.insert(prose.end(), found->own_prose.begin(), found->own_prose.end());
    auto out = edit.finish(command, args, game, [&](data_edit& to, const held_game& after) {
        const auto& now = place.in(after);
        if (now.name != now.key())
            to.say("The pack's files and scripts still find the system as " + now.key() +
                   ", so nothing else in them has to change.");
        if (!prose.empty())
            to.say("The words listed under still_say still have the name " + system.name +
                   ". They were not changed.");
    });
    if (out && name != system.name)
        (*out)["still_say"] = told(prose);
    return out;
}

result remove(studio_session& on, const std::string& command, const json& args) {
    const auto what = read_system(on, args);
    if (!what)
        return std::unexpected(what.error());
    const auto& [game, place] = *what;
    const auto& system = place.in(game);
    if (system.retired)
        return refuse(system.name +
                      " has been removed already. The command system.restore system=" +
                      system.name + " brings it back.");
    if (place.index == 0)
        return refuse("A game begins at " + system.name +
                      ", the first system of its cluster's file, so it cannot be removed. Nothing "
                      "was written.");
    const auto found = look(on, *what);
    if (!found)
        return std::unexpected(found.error());
    auto named = found->names;
    named.insert(named.end(), found->prose.begin(), found->prose.end());
    if (!named.empty())
        return refuse("The studio did not remove " + system.name +
                      ", because the pack still mentions it: " + places_of(named) +
                      ". Change these first. The command system.mentions system=" + system.name +
                      " lists them all. Nothing was written.");
    if (!found->numbers.empty() && !args.value("numbers_checked", false))
        return refuse("The studio did not remove " + system.name + ", which is system " +
                      std::to_string(place.index) +
                      ", because these lines give a system by a bare number and may mean it: " +
                      places_of(found->numbers) +
                      ". The command system.mentions system=" + system.name +
                      " lists them all. Look at them, and if none means " + system.name +
                      ", run the command again with numbers_checked=true. Nothing was written.");
    data_edit edit(on);
    if (const auto ok = edit.set(place.file, place.at() + "/retired", true); !ok)
        return std::unexpected(ok.error());
    return edit.finish(command, args, game, [&](data_edit& to, const held_game& after) {
        to.say("New games leave out " + system.name +
               ". It stays in the file, so the other systems keep their numbers. The command "
               "system.restore system=" +
               system.name + " brings it back.");
        for (const auto& line : journeys_changed(game, after))
            to.say(line);
    });
}

result restore(studio_session& on, const std::string& command, const json& args) {
    const auto what = read_system(on, args);
    if (!what)
        return std::unexpected(what.error());
    const auto& [game, place] = *what;
    const auto& system = place.in(game);
    if (!system.retired)
        return refuse(system.name + " has not been removed, so there is nothing to bring back.");
    data_edit edit(on);
    if (const auto ok = edit.remove(place.file, place.at() + "/retired"); !ok)
        return std::unexpected(ok.error());
    return edit.finish(command, args, game, [&](data_edit& to, const held_game& after) {
        to.say("New games have " + system.name + " again.");
        for (const auto& line : journeys_changed(game, after))
            to.say(line);
    });
}

} // namespace

void add_system_list_commands(std::vector<command>& all) {
    static const argument system{"system", type::text, true, "the system's name"};
    all.push_back(
        {"system.add", true,
         "adds a star system at the end of a cluster's list, so that no other system's number "
         "changes. It reaches new games only",
         with_data_arguments(
             {{"name", type::text, true, "the new system's name"},
              {"position", type::list, true, "where it is on the chart: [across, down, up]"},
              {"like", type::text, false,
               "a system whose look, docking terms and page line it gets a copy of; left out, it "
               "has none"},
              {"cluster", type::whole, false,
               "the cluster it is in; left out, that of like, or the pack's first"}}),
         add});
    all.push_back(
        {"system.rename", true,
         "changes the name a star system is shown by. The pack's files and scripts still "
         "find it by its first name, which is kept as its id. It lists the words that "
         "still say the old name. It reaches new games only",
         with_data_arguments({system, {"name", type::text, true, "the name it is to be shown by"}}),
         rename});
    all.push_back({"system.mentions",
                   false,
                   "where the pack's files mention a star system, by file and line: what finds it "
                   "by its name, words that say it, what is its own, and lines that give a system "
                   "by a bare number",
                   {system},
                   mentions});
    all.push_back({"system.remove", true,
                   "takes a star system out of new games. It is refused while anything in the pack "
                   "mentions the system. Games already begun keep it, and system.restore brings it "
                   "back",
                   with_data_arguments(
                       {system,
                        {"numbers_checked", type::flag, false,
                         "true: a person has looked at the lines that give a system by a bare "
                         "number (system.mentions lists them), and none means this one. Ask the "
                         "person whose pack it is before giving it"}}),
                   remove});
    all.push_back({"system.restore", true,
                   "brings back a star system that system.remove took out of new games",
                   with_data_arguments({system}), restore});
}

} // namespace starspeed::studio
