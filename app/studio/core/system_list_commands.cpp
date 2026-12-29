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
#include "studio/core/strings.h"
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
        return tr("system_list.name_must_one_line_text");
    if (const auto fault = letters_fault(name, tr("system_list.name_far_reach")))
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
        return tr("system_list.pack_has_system_called_capital",
                  {system.name,
                   (system.name == system.key()
                        ? std::string()
                        : tr("system_list.already_which_files_call", {system.key()})),
                   (system.retired ? tr("system_list.which_taken_out_new_games") : std::string())});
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
            out.push_back(tr("system_list.line", {one.file, std::to_string(one.line), one.text}));
    return listed(out) + (all.size() > most
                              ? tr("system_list.more", {std::to_string(all.size() - most)})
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
    return tr(
        "system_list.too_mention_may_mean_one",
        {(numbers.size() == 1 ? tr("system_list.cluster_has_system_called", {numbers[0]})
                              : tr("system_list.clusters_have_system_called", {listed(numbers)})),
         key, plain_form(key)});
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
        says.push_back(tr("system_list.game_begins_cannot_removed", {system.name}));
    if (system.retired)
        says.push_back(tr("system_list.has_been_removed_already_command", {system.name}));
    if (!found->numbers.empty())
        says.push_back(tr("system_list.lines_under_numbers_give_system",
                          {system.name, std::to_string(what->place.index),
                           std::to_string(what->place.index + 1), in_small_letters(system.key())}));
    if (only_numbers && !found->numbers.empty())
        says.push_back(tr("system_list.nothing_else_hinders_removal_when", {system.name}));
    if (!found->made.empty())
        says.push_back(
            tr("system_list.what_listed_under_written_tools", {listed(tools_of(found->made))}));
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
            return tr("system_list.has_look_already_kept_not",
                      {std::string(file), name, from_name});
    for (const auto& [name, look] : systems.items())
        if (in_small_letters(name) == from) {
            const auto ok = edit.set(file, "systems/" + place_part(to), look);
            if (!ok)
                return std::unexpected(ok.error());
            return tr("system_list.on_star_map_looks_does", {from_name});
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
        edit.say(tr("system_list.page_has_place_picture_pack", {name, picture.path}));
    else
        edit.say(tr("system_list.studio_makes_no_picture_page", {picture.path}));
}

result add(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    if (game->clusters.empty())
        return refuse(tr("system_list.pack_has_no_clusters_n"));
    const auto name = args["name"].get<std::string>();
    if (const auto fault = name_fault(*game, name, std::nullopt))
        return refuse(*fault);
    const auto& position = args["position"];
    if (position.size() != 3 ||
        !std::ranges::all_of(position, [](const json& v) { return whole_from(v, -32768, 32767); }))
        return refuse(tr("system_list.position_must_three_whole_numbers"));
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
            return refuse(tr("system_list.pack_has_no_cluster_clusters",
                             {std::to_string(asked), listed(known)}));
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
    edit.say(
        tr("system_list.system_cluster_nobody_holds_nothing", {name, std::to_string(made.index)}));
    if (like) {
        const auto& from = like->in(*game);
        const auto from_key = in_small_letters(from.key());
        const auto look = copy_look(edit, from_key, key);
        if (!look)
            return std::unexpected(look.error());
        const auto ports = copy_ports(edit, from_key, key);
        if (!ports)
            return std::unexpected(ports.error());
        edit.say(*look ? tr("system_list.looks_like_from_ship_there", {name, from.name})
                       : tr("system_list.has_no_look_own_content", {from.name}));
        const auto on_map = copy_map_look(edit, from_key, from.name, in_small_letters(key));
        if (!on_map)
            return std::unexpected(on_map.error());
        if (!on_map->empty())
            edit.say(*on_map);
        if (!ports->empty())
            edit.say(
                tr("system_list.docking_places_have_terms_those", {from.name, listed(*ports)}));
        if (const auto line = page_line(*game, like->index); !line.empty()) {
            // (Another cluster's system of the same number has the line already.)
            if (!page_line(*game, made.index).empty())
                edit.say(
                    tr("system_list.page_has_line_because_line", {page_line(*game, made.index)}));
            else if (const auto ok = write_page_line(on, edit, made.index, line); !ok)
                return std::unexpected(ok.error());
            else
                edit.say(tr("system_list.page_has_line_until_you", {from.name}));
        }
        for (const auto& path : on.pack.files())
            if (path.starts_with("bodies/") && path.ends_with(".json") &&
                has_layout_of(on.pack, path, from_key))
                edit.say(
                    tr("system_list.where_bodies_stand_changed_which", {from.name, path, name}));
    }
    if (entry.contains("id"))
        edit.say(tr("system_list.packs_files_scripts_find_which", {key}));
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
            edit.say(tr("system_list.name_kept_file_under_formerly", {system.name}));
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
            to.say(tr("system_list.packs_files_scripts_still_find", {now.key()}));
        // (The other places of the same words have the new name by now.)
        std::erase_if(prose, [&](const system_mention& one) {
            return to.changed_text(one.file, shortened(one.text));
        });
        if (!prose.empty())
            to.say(tr("system_list.some_words_still_have_old"));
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
        return refuse(tr("system_list.has_been_removed_already_command", {system.name}));
    if (place.index == 0)
        return refuse(tr("system_list.game_begins_first_system_clusters", {system.name}));
    const auto found = look(on, *what);
    if (!found)
        return std::unexpected(found.error());
    auto named = found->names;
    named.insert(named.end(), found->prose.begin(), found->prose.end());
    if (!named.empty())
        return refuse(tr("system_list.studio_did_not_remove_because",
                         {system.name, places_of(named), with_blank(another_has_it(*what))}));
    if (!found->numbers.empty() && !args.value("numbers_checked", false))
        return refuse(tr("system_list.studio_did_not_remove_which",
                         {system.name, std::to_string(place.index), places_of(found->numbers)}));
    data_edit edit(on);
    if (const auto ok = edit.set(place.file, place.at() + "/retired", true); !ok)
        return std::unexpected(ok.error());
    if (!found->made.empty())
        edit.say(tr("system_list.files_packs_tools_write_still",
                    {system.name, places_of(found->made), listed(tools_of(found->made))}));
    edit.say(not_looked_for());
    return edit.finish(command, args, game, [&](data_edit& to, const held_game& after) {
        to.say(tr("system_list.new_games_leave_out_stays", {system.name}));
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
        return refuse(tr("system_list.has_not_been_removed_there", {system.name}));
    data_edit edit(on);
    if (const auto ok = edit.remove(place.file, place.at() + "/retired"); !ok)
        return std::unexpected(ok.error());
    return edit.finish(command, args, game, [&](data_edit& to, const held_game& after) {
        to.say(tr("system_list.new_games_have_again", {system.name}));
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
    static const argument system{"system", type::text, true, tr("system_list.systems_name")};
    static const argument cluster{"cluster", type::whole, false,
                                  tr("system_list.cluster_system_needed_only_where")};
    all.push_back(
        {"system.add", true, tr("system_list.adds_star_system_end_clusters"),
         with_data_arguments(
             {{"name", type::text, true, tr("system_list.new_systems_name")},
              {"position", type::list, true, tr("system_list.where_on_chart_across_down")},
              {"like", type::text, false, tr("system_list.system_whose_look_docking_terms")},
              {"cluster", type::whole, false, tr("system_list.cluster_left_out_like_packs")}}),
         add});
    all.push_back({"system.rename", true, tr("system_list.changes_name_star_system_shown"),
                   with_data_arguments(
                       {system, cluster, {"name", type::text, true, tr("system_list.name_shown")}}),
                   rename});
    all.push_back({"system.mentions",
                   false,
                   tr("system_list.where_packs_files_mention_star"),
                   {system, cluster},
                   mentions});
    all.push_back({"system.remove", true, tr("system_list.takes_star_system_out_new"),
                   with_data_arguments({system,
                                        cluster,
                                        {"numbers_checked", type::flag, false,
                                         tr("system_list.true_person_has_looked_lines")}}),
                   remove});
    all.push_back({"system.restore", true, tr("system_list.brings_back_star_system_system"),
                   with_data_arguments({system, cluster}), restore});
}

} // namespace starspeed::studio
