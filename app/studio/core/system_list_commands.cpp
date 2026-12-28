// The studio's commands that change which star systems a pack has: `system.add`, `system.rename`,
// `system.mentions`, `system.remove` and `system.restore`. A system's number, its place in its
// cluster's file, never changes: a new one goes to the end, and one taken out is marked `retired`
// and stays in the file.

#include "games/builtin_modules.h"
#include "games/common/campaign/subsystem.h"
#include "games/common/screens/system_view_layout.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/supply/ports_json.h"
#include "studio/core/data_edit.h"
#include "studio/core/file_words.h"
#include "studio/core/game_words.h"
#include "studio/core/json_edit.h"
#include "studio/core/system_file.h"
#include "studio/core/system_mentions.h"

#include <algorithm>
#include <optional>
#include <string_view>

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
    auto place = system_asked(*game, args);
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
    if (const auto fault = letters_fault(name, "name=\"Far Reach\""))
        return fault;
    const auto wanted = in_small_letters(name);
    for (const auto& one : systems_of(game)) {
        if (but && one.cluster == but->cluster && one.index == but->index)
            continue;
        // (A system may have the name back that files call it by, though another cluster's has it.)
        if (but && one.cluster != but->cluster && wanted == in_small_letters(but->in(game).key()))
            continue;
        const auto& system = one.in(game);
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

/// `name` as every file can have it: small letters, digits, `-` and `_` (`far_reach`).
std::string plain_form(const std::string& name) {
    std::string made;
    for (const char c : in_small_letters(name))
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')
            made += c;
        else if (!made.empty() && made.back() != '_')
            made += '_';
    while (!made.empty() && made.back() == '_')
        made.pop_back();
    return made.empty() ? "system" : made;
}

/// What files are to call a new system shown as `name`: its plain form, or that and a number where
/// a system is called so already.
std::string plain_key(const held_game& game, const std::string& name) {
    const auto made = plain_form(name);
    for (int n = 2;; ++n) {
        const auto key = n == 2 ? made : made + "_" + std::to_string(n - 1);
        if (std::ranges::none_of(systems_of(game), [&](const system_place& one) {
                return in_small_letters(one.in(game).key()) == key ||
                       in_small_letters(one.in(game).name) == key;
            }))
            return key;
    }
}

std::string with_blank(const std::string& sentence) {
    return sentence.empty() ? sentence : " " + sentence;
}

json told(const std::vector<system_mention>& all) {
    json out = json::array();
    for (const auto& one : all)
        out.push_back(one.made_by.empty()
                          ? json{{"file", one.file}, {"line", one.line}, {"text", one.text}}
                          : json{{"file", one.file},
                                 {"line", one.line},
                                 {"text", one.text},
                                 {"written_by", one.made_by}});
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
    std::vector<system_mention> made; ///< those in what the pack's tools write
};

/// How the tools are run that write what mentions the system.
std::vector<std::string> tools_of(const std::vector<system_mention>& made) {
    std::vector<std::string> out;
    for (const auto& one : made)
        if (std::ranges::find(out, one.made_by) == out.end())
            out.push_back(one.made_by);
    return out;
}

/// That files may mean another cluster's system by the name of this one; empty where none has it.
std::string another_has_it(const about& what) {
    const auto others = clusters_with_another(what.game, what.place);
    if (others.empty())
        return {};
    std::vector<std::string> numbers;
    for (const int one : others)
        numbers.push_back(std::to_string(one));
    const auto& key = what.place.in(what.game).key();
    return (numbers.size() == 1 ? "Cluster " + numbers[0] + " has a system called "
                                : "Clusters " + listed(numbers) + " have a system called ") +
           key +
           " too, and a mention may mean that one. To tell them apart, give one of them an id of "
           "its own in its cluster's file, for example \"id\": \"" +
           plain_form(key) + "_2\", and use the id where that system is meant.";
}

core::result<sorted_mentions> look(studio_session& on, const about& what) {
    auto found = mentions_of(on.pack, what.game, what.place);
    if (!found)
        return std::unexpected(found.error());
    sorted_mentions out;
    for (auto& one : found->named) {
        auto& to = one.own                ? (one.prose ? out.own_prose : out.own)
                   : !one.made_by.empty() ? out.made
                   : one.prose            ? out.prose
                                          : out.names;
        to.push_back(std::move(one));
    }
    for (auto& one : found->numbers)
        (one.made_by.empty() ? out.numbers : out.made).push_back(std::move(one));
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
             {"numbers", told(found->numbers)},
             {"written_by_tools", told(found->made)}};
    const bool first = what->place.index == 0;
    const bool only_numbers =
        !first && !system.retired && found->names.empty() && found->prose.empty();
    out["can_be_removed"] = only_numbers && found->numbers.empty();
    out["needs_numbers_checked"] = only_numbers && !found->numbers.empty();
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
    if (only_numbers && !found->numbers.empty())
        says.push_back("Nothing else hinders the removal of " + system.name +
                       ". When a person has looked at those lines and none means it, "
                       "system.remove takes numbers_checked=true.");
    if (!found->made.empty())
        says.push_back("What is listed under written_by_tools does not hinder a removal, because "
                       "the pack's tools write it. After the removal run them again: " +
                       listed(tools_of(found->made)) + ".");
    if (const auto line = another_has_it(*what); !line.empty())
        says.push_back(line);
    says.push_back(not_looked_for());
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

/// Gives the system `to` the look on the star map (`content/star_map.json`) that `from` has there.
/// What there is to say of it (empty: `from` has none, and nothing is changed). A look the file has
/// for `to` already, as for a system of that name taken out by hand, is kept.
core::result<std::string> copy_map_look(data_edit& edit, const std::string& from,
                                        const std::string& from_name, const std::string& to) {
    constexpr const char* file = "content/star_map.json";
    if (!edit.text(file))
        return std::string{};
    const auto systems = edit.value(file, "systems");
    if (!systems.is_object())
        return std::string{};
    for (const auto& [name, look] : systems.items())
        if (in_small_letters(name) == to)
            return std::string(file) + " has a look for " + name +
                   " already. It is kept, and that of " + from_name + " is not copied.";
    for (const auto& [name, look] : systems.items())
        if (in_small_letters(name) == from) {
            const auto ok = edit.set(file, "systems/" + place_part(to), look);
            if (!ok)
                return std::unexpected(ok.error());
            return "On the star map it looks as " + from_name + " does.";
        }
    return std::string{};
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

/// Says what picture the page of a new system would show, and that the pack is not whole without it
/// where the pack's own page has a place for one (what `starspeed-pack check` says too).
void say_picture(data_edit& edit, const studio_session& on, const held_game& game,
                 const std::string& name, const std::string& key) {
    const auto picture = page_picture_of(on.pack, game, key);
    if (picture.there)
        return;
    if (picture.needed)
        edit.say("The page of " + name +
                 " has a place for a picture and the pack has none for it. Until it is saved as " +
                 picture.path +
                 ", the pack check says that the pack is at fault. The studio makes no picture.");
    else
        edit.say("The studio makes no picture for its page. To give it one, save it as " +
                 picture.path + ".");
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
        const auto wanted = args["like"].get<std::string>();
        auto found = system_called(*game, wanted);
        // (Two clusters may have one: that of the cluster given is meant.)
        if (args.contains("cluster"))
            if (auto there = system_called(*game, wanted, args["cluster"].get<long long>()))
                found = std::move(there);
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
             " of the cluster. Nobody holds it and nothing can be mined there until you change "
             "that.");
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
        const auto on_map = copy_map_look(edit, from_key, from.name, in_small_letters(key));
        if (!on_map)
            return std::unexpected(on_map.error());
        if (!on_map->empty())
            edit.say(*on_map);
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
                         " until you give it one of its own.");
        }
        for (const auto& path : on.pack.files())
            if (path.starts_with("bodies/") && path.ends_with(".json") &&
                has_layout_of(on.pack, path, from_key))
                edit.say("Where the bodies of " + from.name + " stand is changed by " + path +
                         ", which was not copied. Those of " + name +
                         " stand where its look puts them until you move them.");
    }
    if (entry.contains("id"))
        edit.say("The pack's files and scripts find it as " + key +
                 ", which is its id, because what files find a system by has only letters, digits, "
                 "- and _.");
    say_picture(edit, on, *game, name, key);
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
        // (A game saved before the system had its id knows it by the name alone.)
        const auto called = in_small_letters(system.name), id = in_small_letters(system.id);
        if (!id.empty() && called != id && plain_form(system.name) != id &&
            std::ranges::find(system.formerly, system.name) == system.formerly.end()) {
            if (system.formerly.empty())
                ok = edit.set(place.file, place.at() + "/formerly", json::array({system.name}));
            else
                ok = edit.append(place.file, place.at() + "/formerly", system.name);
            if (!ok)
                return std::unexpected(ok.error());
            edit.say("The name " + system.name +
                     " is kept in the file under formerly, so that a game saved before the system "
                     "had an id still finds its look.");
        }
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
        // (The other places of the same words have the new name by now.)
        std::erase_if(prose, [&](const system_mention& one) {
            return to.changed_text(one.file, shortened(one.text));
        });
        if (!prose.empty())
            to.say(
                "Some words still have the old name. They are listed with this answer and were not "
                "changed.");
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
                      " lists them all. Nothing was written." + with_blank(another_has_it(*what)));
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
    if (!found->made.empty())
        edit.say("Files that the pack's tools write still mention " + system.name + ": " +
                 places_of(found->made) +
                 ". Run the tools again: " + listed(tools_of(found->made)) +
                 ". A mention that is still there after that is in the tool itself or in what it "
                 "reads.");
    edit.say(not_looked_for());
    return edit.finish(command, args, game, [&](data_edit& to, const held_game& after) {
        to.say("New games leave out " + system.name +
               ". It stays in the file, so the other systems keep their numbers, and it can be "
               "brought back.");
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

page_picture page_picture_of(const project& pack, const held_game& game, const std::string& key) {
    const auto& content = *game.content;
    std::vector<std::string_view> modules;
    for (const auto& module : games::builtin_modules())
        modules.emplace_back(module.id);
    const auto manifest = games::pack::read_manifest(*game.files, modules);
    const auto page = std::string(games::common::owner_of_screen("system_view"));
    const bool has_page =
        manifest && (!manifest->subsystems ||
                     std::ranges::find(*manifest->subsystems, page) != manifest->subsystems->end());
    page_picture out;
    out.needed = has_page && content.gives_system_view() && content.system_view().picture;
    const std::string folder =
        "pictures/" + (out.needed ? content.system_view().picture->folder : "systems") + "/";
    out.path = folder + in_small_letters(key) + ".png";
    for (const auto& one : games::screens::system_picture_names(key))
        if (const auto held = pack.read(folder + one + ".png"); held && *held) {
            out.path = folder + one + ".png";
            out.there = true;
            break;
        }
    return out;
}

void add_system_list_commands(std::vector<command>& all) {
    static const argument system{"system", type::text, true, "the system's name"};
    static const argument cluster{"cluster", type::whole, false,
                                  "the cluster the system is in, needed only where two clusters "
                                  "have a system of that name"};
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
         with_data_arguments(
             {system, cluster, {"name", type::text, true, "the name it is to be shown by"}}),
         rename});
    all.push_back({"system.mentions",
                   false,
                   "where the pack's files mention a star system, by file and line: what finds it "
                   "by its name, words that say it, what is its own, and lines that give a system "
                   "by a bare number",
                   {system, cluster},
                   mentions});
    all.push_back({"system.remove", true,
                   "takes a star system out of new games. It is refused while anything in the pack "
                   "mentions the system. Games already begun keep it, and system.restore brings it "
                   "back",
                   with_data_arguments(
                       {system,
                        cluster,
                        {"numbers_checked", type::flag, false,
                         "true: a person has looked at the lines that give a system by a bare "
                         "number (system.mentions lists them), and none means this one. Ask the "
                         "person whose pack it is before giving it"}}),
                   remove});
    all.push_back({"system.restore", true,
                   "brings back a star system that system.remove took out of new games",
                   with_data_arguments({system, cluster}), restore});
}

} // namespace starspeed::studio
