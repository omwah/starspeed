// The studio's commands that make behaviours of phases, in the pack's rules/fleet_ships.json, with
// no script. Each change is judged whole before it is held: by the game's reader, and for every
// ship that has the behaviour by the library that flies it. See commands.h.

#include "studio/core/behaviours.h"
#include "studio/core/built_behaviours.h"
#include "studio/core/command_table.h"
#include "studio/core/data_edit.h"
#include "studio/core/held_game.h"
#include "studio/core/json_edit.h"
#include "studio/core/ship_facts.h"

#include <algorithm>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;
namespace combat = games::combat;

namespace {

constexpr const char* ships_file = "rules/fleet_ships.json";

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

/// A behaviour being changed: the game as it is, and the behaviour as the file has it.
struct building {
    held_game game;
    std::string name;
    json was;                                    ///< null: it is being made
    std::optional<combat::built_behaviour> read; ///< none: it is being made
    std::string at() const { return "behaviours/" + place_part(name); }
};

std::string names_there(const held_game& game) {
    std::vector<std::string> names;
    for (const auto& [name, one] : game.data().fleet_ships.behaviours)
        names.push_back(std::string(combat::built_prefix) + name);
    return listed(names);
}

/// The game, where its ships can have behaviours made of phases.
core::result<held_game> game_for(studio_session& on) {
    auto game = read_game(on.pack);
    if (!game)
        return game;
    const auto& peoples = game->data().fleet_ships.peoples;
    if (std::ranges::none_of(peoples,
                             [](const auto& one) { return flown_by_behaviours(one.second); }))
        return refuse(
            "No ship of this pack can have a behaviour built here, because the pack's script flies "
            "its ships itself. A script that flies them by behaviours lets the studio choose and "
            "build them: docs/modding/experimental/packs.md says how to write one.");
    if (from_program(*game, ships_file))
        return refuse(copy_it_first(*game, ships_file));
    return game;
}

core::result<building> asked_for(studio_session& on, const json& args) {
    auto game = game_for(on);
    if (!game)
        return std::unexpected(game.error());
    const auto asked = args["behaviour"].get<std::string>();
    const auto name = built_name(asked);
    const auto& all = game->data().fleet_ships.behaviours;
    const auto found = all.find(name);
    if (found == all.end()) {
        const auto names = names_there(*game);
        const bool scripted =
            asked.find('.') != std::string::npos && !asked.starts_with(combat::built_prefix);
        return core::fail(
            core::errc::not_found,
            (scripted ? "The behaviour " + asked +
                            " is written in a script, so the studio changes only its values, with "
                            "fleet.set_behaviour. "
                      : "The pack has no behaviour made of phases named " + asked + ". ") +
                (names.empty() ? "None is made of phases yet: behaviour.new makes one."
                               : "Those made of phases are: " + names + "."));
    }
    building out{std::move(*game), name, {}, found->second};
    const auto text = text_of(on.pack, ships_file);
    if (!text)
        return std::unexpected(text.error());
    const auto held = json_at(*text, out.at());
    if (!held)
        return std::unexpected(held.error());
    out.was = *held;
    return out;
}

/// Puts `text`, laid out over lines, at `at` of the ships' file, where the value is to be `now`.
core::result<void> put_laid_out(data_edit& edit, const std::string& at, const json& now,
                                const std::string& text) {
    // (A mark goes in by the careful edit, and the text in the mark's place.)
    constexpr const char* mark = "@@ what the studio lays out itself @@";
    const auto held = edit.text(ships_file);
    if (!held)
        return std::unexpected(held.error());
    const json was = edit.value(ships_file, at);
    auto made = json_set(*held, at, mark);
    if (!made)
        return core::fail(made.error().code,
                          std::string(ships_file) + ": " + made.error().message + ".");
    const std::string quoted = json(mark).dump();
    made->replace(made->find(quoted), quoted.size(), text);
    edit.put(ships_file, std::move(*made), at, was, now);
    return {};
}

/// The ship that `kind` of `people` is in `ships`.
combat::fleet_ship_kind& ship_in(combat::fleet_ships& ships, const std::string& people,
                                 const std::string& kind) {
    return ships.peoples.at(people).ships.at(kind);
}

using step = std::function<core::result<void>(data_edit&)>;
using more = std::function<void(data_edit&)>;

/// Makes the change `write` does, after which the behaviour is `now`, once it is known that the
/// game takes it and that every ship that has it can fly by it. `given` is the ship it is given to
/// as well, by people and kind.
result make(studio_session& on, const std::string& command, const json& args, const building& of,
            const json& now, const step& write, const more& say = {},
            const std::optional<std::pair<std::string, std::string>>& given = {}) {
    const auto read = read_built(of.name, now);
    if (!read)
        return refuse(read.error().message + " Nothing was written.");
    const std::string whole = std::string(combat::built_prefix) + of.name;
    auto ships = of.game.data().fleet_ships;
    ships.behaviours[of.name] = *read;
    if (given)
        ship_in(ships, given->first, given->second).behaviour =
            combat::fleet_behaviour{whole, 1, {}};

    // The ships that have it keep of their own values what it still takes.
    std::vector<std::pair<std::string, std::string>> has;
    for (auto& [people, its] : ships.peoples)
        for (auto& [kind, ship] : its.ships)
            if (ship.behaviour && ship.behaviour->name == whole) {
                has.emplace_back(people, kind);
                auto& values = ship.behaviour->values;
                if (!read->fires())
                    values.erase("weapon");
                if (!read->follows())
                    values.erase("follow");
            }
    const auto before = read_behaviours(on.pack, of.game, of.game.data().fleet_ships);
    if (!before)
        return std::unexpected(before.error());
    auto after = read_behaviours(on.pack, of.game, ships);
    if (!after)
        return std::unexpected(after.error());
    const auto told = [](const json& reading, const std::string& people, const char* what,
                         const std::string& kind) {
        const auto& all = reading["peoples"];
        return all.contains(people) && all[people][what].contains(kind) ? all[people][what][kind]
                                                                        : json();
    };
    // (Where there are several weapons or ships to choose from now, one is named to begin with.)
    std::vector<std::string> chosen;
    for (const auto& [people, kind] : has) {
        if (told(*after, people, "wrong", kind).is_null())
            continue;
        for (const auto& one : told(*after, people, "can", kind))
            if (one["name"] == whole && one.contains("values"))
                for (const auto& [name, value] : one["values"].items()) {
                    auto& values = ship_in(ships, people, kind).behaviour->values;
                    if (values.contains(name))
                        continue;
                    values[name] = value.get<std::string>();
                    chosen.push_back("The " + kind + " has several to choose from for " + name +
                                     ", and it was set to " + value.get<std::string>() +
                                     ". Change it with fleet.set_behaviour if you want another.");
                }
    }
    if (!chosen.empty())
        after = read_behaviours(on.pack, of.game, ships);
    if (!after)
        return std::unexpected(after.error());
    for (const auto& [people, its] : (*after)["peoples"].items())
        for (const auto& [kind, why] : its["wrong"].items())
            if (told(*before, people, "wrong", kind).is_null() ||
                std::ranges::find(has, std::pair(people, kind)) != has.end())
                return refuse(why.get<std::string>() + " Nothing was written.");

    data_edit edit(on);
    if (const auto ok = write(edit); !ok)
        return std::unexpected(ok.error());
    for (const auto& [people, kind] : has) {
        const std::string at =
            "peoples/" + place_part(people) + "/ships/" + place_part(kind) + "/behaviour";
        const auto& ship = *ship_in(ships, people, kind).behaviour;
        json values = json::object();
        for (const auto& [name, value] : ship.values)
            std::visit([&, &key = name](const auto& v) { values[key] = v; }, value);
        core::result<void> ok;
        if (given && std::pair(people, kind) == *given) {
            json own{{"name", whole}};
            if (!values.empty())
                own["values"] = values;
            ok = edit.set(ships_file, at, own);
        } else {
            for (const char* const name : {"weapon", "follow"}) {
                const auto place = at + "/values/" + name;
                if (values.contains(name))
                    ok = edit.set(ships_file, place, values[name]);
                else if (!edit.value(ships_file, place).is_null())
                    ok = edit.remove(ships_file, place, true);
                if (!ok)
                    break;
            }
        }
        if (!ok)
            return std::unexpected(ok.error());
    }
    if (read->follows()) {
        // (A ship that another goes with may be in a fleet once only.)
        const auto text = edit.text(ships_file);
        if (!text)
            return std::unexpected(text.error());
        if (const auto then = read_held_game(on.pack, {{ships_file, *text}}))
            for (const auto& [people, kind] : has)
                if (const auto many = fleets_too_large_now(on, of.game, *then, people))
                    return refuse(*many + " Nothing was written.");
    }
    return edit.finish(command, args, of.game, [&](data_edit& to, const held_game&) {
        if (say)
            say(to);
        for (const auto& one : chosen)
            to.say(one);
        // What is odd about it now and was not before: of each ship that has it, else by itself.
        const auto new_ones = [&](const json& was, const json& is, const std::string& start) {
            for (const auto& note : is)
                if (!was.is_array() || std::ranges::find(was, note) == was.end())
                    to.say(start + note.get<std::string>());
        };
        const auto notes = [&](const json& reading, const std::string& people,
                               const std::string& kind) {
            const auto ship = told(reading, people, "ships", kind);
            return ship.is_object() && ship["name"] == whole ? ship["notes"] : json();
        };
        for (const auto& [people, kind] : has)
            new_ones(notes(*before, people, kind), notes(*after, people, kind),
                     "About the " + kind + ": ");
        if (has.empty()) {
            const auto* const was = behaviour_of((*before)["behaviours"], whole);
            const auto* const is = behaviour_of((*after)["behaviours"], whole);
            if (is)
                new_ones(was ? (*was)["odd"] : json(), (*is)["odd"], "");
            to.say("No ship has the behaviour yet. fleet.set_behaviour behaviour=" + whole +
                   " gives it to one.");
        } else {
            std::vector<std::string> ships_with_it;
            for (const auto& [people, kind] : has)
                ships_with_it.push_back(people + "/" + kind);
            to.say("These ships have the behaviour, in every fight: " + listed(ships_with_it) +
                   ".");
        }
    });
}

result new_behaviour(studio_session& on, const std::string& command, const json& args) {
    auto game = game_for(on);
    if (!game)
        return std::unexpected(game.error());
    const auto& ships = game->data().fleet_ships;
    json now{{"title", args["title"]}};
    if (args.contains("copy")) {
        const auto from = asked_for(on, {{"behaviour", args["copy"]}});
        if (!from)
            return std::unexpected(from.error());
        now = from->was;
        now["title"] = args["title"];
    }
    if (args.contains("about"))
        now["about"] = args["about"];
    std::optional<std::pair<std::string, std::string>> given;
    const combat::fleet_ship_kind* ship = nullptr;
    if (args.contains("people") || args.contains("kind")) {
        const auto people = args.value("people", std::string()),
                   kind = args.value("kind", std::string());
        const auto found = ships.peoples.find(people);
        if (found == ships.peoples.end() || !found->second.ships.contains(kind))
            return core::fail(core::errc::not_found,
                              "To give the behaviour to a ship, name both its people and its kind "
                              "as fleet.list tells them, for example people=" +
                                  ships.peoples.begin()->first + " kind=" +
                                  ships.peoples.begin()->second.ships.begin()->first + ".");
        ship = &found->second.ships.at(kind);
        if (!ship->behaviour)
            return refuse("What the " + kind +
                          " does is written in the pack's script, so it cannot be given a "
                          "behaviour. Leave out people and kind to make the behaviour alone.");
        given.emplace(people, kind);
    }
    if (args.contains("phases"))
        now["phases"] = args["phases"];
    else if (!now.contains("phases"))
        now["phases"] = first_phases(ship);
    if (args.contains("always")) {
        if (args["always"].empty())
            now.erase("always");
        else
            now["always"] = args["always"];
    }
    std::string name = args.contains("name") ? built_name(args["name"].get<std::string>())
                                             : name_from_title(args["title"].get<std::string>());
    if (ships.behaviours.contains(name)) {
        if (args.contains("name"))
            return refuse("The pack has a behaviour named built." + name +
                          " already. Give another name.");
        int n = 2;
        while (ships.behaviours.contains(name + "_" + std::to_string(n)))
            ++n;
        name += "_" + std::to_string(n);
    }
    if (ships.behaviours.size() >= combat::most_built_behaviours)
        return refuse("The pack has " + std::to_string(combat::most_built_behaviours) +
                      " behaviours made of phases, and no more fit. Remove one first.");
    const bool first = ships.behaviours.empty();
    const building of{std::move(*game), name, {}, {}};
    return make(
        on, command, args, of, now,
        [&](data_edit& edit) -> core::result<void> {
            if (first)
                return put_laid_out(edit, "behaviours", json{{name, now}},
                                    "{\n    " + json(name).dump() + ": " + built_text(now, "    ") +
                                        "\n  }");
            return put_laid_out(edit, of.at(), now, built_text(now, "    "));
        },
        [&](data_edit& to) {
            to.say("The behaviour \"" + now["title"].get<std::string>() + "\" (built." + name +
                   ") was made.");
            if (given)
                to.say("The " + given->second + " has it now, in every fight.");
        },
        given);
}

result set_behaviour_words(studio_session& on, const std::string& command, const json& args) {
    const auto of = asked_for(on, args);
    if (!of)
        return std::unexpected(of.error());
    if (!args.contains("title") && !args.contains("about"))
        return refuse("Give a title or an about, for example title=\"Jab and break away\".");
    json now = of->was;
    for (const char* const key : {"title", "about"})
        if (args.contains(key))
            now[key] = args[key];
    // (No words about it are none, and not empty ones.)
    if (now.contains("about") && now["about"] == "")
        now.erase("about");
    return make(on, command, args, *of, now, [&](data_edit& edit) -> core::result<void> {
        core::result<void> ok;
        for (const char* const key : {"title", "about"}) {
            if (ok && args.contains(key))
                ok = now.contains(key) ? edit.set(ships_file, of->at() + "/" + key, now[key])
                                       : edit.remove(ships_file, of->at() + "/" + key);
        }
        return ok;
    });
}

result remove_behaviour(studio_session& on, const std::string& command, const json& args) {
    const auto of = asked_for(on, args);
    if (!of)
        return std::unexpected(of.error());
    std::vector<std::string> has;
    for (const auto& [people, its] : of->game.data().fleet_ships.peoples)
        for (const auto& [kind, ship] : its.ships)
            if (ship.behaviour &&
                ship.behaviour->name == std::string(combat::built_prefix) + of->name)
                has.push_back(people + "/" + kind);
    if (!has.empty())
        return refuse("The behaviour built." + of->name +
                      " cannot be removed, because ships have "
                      "it: " +
                      listed(has) +
                      ". Give them another with fleet.set_behaviour first. Nothing was written.");
    data_edit edit(on);
    if (const auto ok = edit.remove(ships_file, of->at(), true); !ok)
        return std::unexpected(ok.error());
    return edit.finish(command, args, of->game, [&](data_edit& to, const held_game&) {
        to.say("The behaviour \"" + of->was["title"].get<std::string>() + "\" was removed.");
    });
}

// ---- its phases --------------------------------------------------------------------------------

/// The place in the list of the phase that `asked` names, or has the number of from 1.
core::result<std::size_t> phase_asked(const building& of, const json& asked) {
    const auto& phases = of.was["phases"];
    std::vector<std::string> names;
    for (std::size_t i = 0; i < phases.size(); ++i) {
        names.push_back(phases[i]["name"].get<std::string>());
        if (asked == phases[i]["name"] || asked == i + 1 || asked == std::to_string(i + 1))
            return i;
    }
    return core::fail(core::errc::not_found,
                      "The behaviour built." + of.name + " has no phase " +
                          (asked.is_string() ? asked.get<std::string>() : asked.dump()) +
                          ". Its phases are: " + listed(names) + ".");
}

/// Every list of ends of the behaviour: of each phase, then the one looked at in all.
void each_ends(json& behaviour, const std::function<void(json& holder, const char* key)>& does) {
    for (auto& phase : behaviour["phases"])
        if (phase.contains("ends"))
            does(phase, "ends");
    if (behaviour.contains("always"))
        does(behaviour, "always");
}

/// The phases, and what is looked at in all of them, laid out anew.
step phases_anew(const building& of, const json& now) {
    return [&of, &now](data_edit& edit) -> core::result<void> {
        if (now["phases"] != of.was["phases"])
            if (const auto ok = put_laid_out(edit, of.at() + "/phases", now["phases"],
                                             phases_text(now["phases"], "      "));
                !ok)
                return ok;
        const auto always = now.value("always", json());
        if (always == of.was.value("always", json()))
            return {};
        return always.is_null() ? edit.remove(ships_file, of.at() + "/always")
                                : edit.set(ships_file, of.at() + "/always", always);
    };
}

std::string does_asked(const json& does) {
    std::string all;
    for (const auto& kind : combat::phase_kinds()) {
        if (does == std::string(kind.name))
            return {};
        all += (all.empty() ? "" : ", ") + std::string(kind.name);
    }
    return "A phase must do one of: " + all + ". behaviour.phases tells what each is.";
}

result add_phase(studio_session& on, const std::string& command, const json& args) {
    const auto of = asked_for(on, args);
    if (!of)
        return std::unexpected(of.error());
    if (const auto why = does_asked(args["do"]); !why.empty())
        return refuse(why);
    json now = of->was;
    auto& phases = now["phases"];
    const auto count = phases.size();
    if (args.contains("at") && !whole_from(args["at"], 1, static_cast<long long>(count) + 1))
        return refuse("at must be a whole number from 1 to " + std::to_string(count + 1) +
                      ", the place of the new phase among the others.");
    json one = new_phase(args["do"].get<std::string>(), phases);
    for (const char* const key : {"name", "values", "ends"})
        if (args.contains(key))
            one[key] = args[key];
    const auto at = args.contains("at") ? args["at"].get<std::size_t>() - 1 : count;
    // (A ship that ran after the last of its phases would never come round again: what led from
    // there to the first by leaving go out goes on leading there.)
    bool kept = false;
    if (at == count && one["do"] == "run") {
        auto& last = phases.back();
        const json first = phases[0]["name"];
        if (last["do"] == "keep_formation" &&
            std::ranges::none_of(last.value("ends", json::array()),
                                 [](const json& end) { return end["when"] == "leader_gone"; }) &&
            last.value("ends", json::array()).size() < combat::most_phase_ends)
            last["ends"].push_back({{"when", "leader_gone"}});
        if (last.contains("ends"))
            for (auto& end : last["ends"])
                if (!end.contains("go")) {
                    end["go"] = first;
                    kept = true;
                }
    }
    phases.insert(phases.begin() + static_cast<std::ptrdiff_t>(at), one);
    // (At the end it is one more line of the file, and the others stay as they are written.)
    const auto anew = phases_anew(*of, now);
    return make(
        on, command, args, *of, now,
        [&](data_edit& edit) {
            return at == count && !kept ? edit.append(ships_file, of->at() + "/phases", one)
                                        : anew(edit);
        },
        [&](data_edit& to) {
            if (kept)
                to.say("What led from the last phase to the first still does. To have the ship "
                       "run, name " +
                       one["name"].get<std::string>() + " as the phase that an end goes on to.");
        });
}

result set_phase(studio_session& on, const std::string& command, const json& args) {
    const auto of = asked_for(on, args);
    if (!of)
        return std::unexpected(of.error());
    const auto index = phase_asked(*of, args["phase"]);
    if (!index)
        return std::unexpected(index.error());
    if (!args.contains("do") && !args.contains("name") &&
        (!args.contains("values") || args["values"].empty()))
        return refuse("Say what to change of the phase: values, for example values={\"speed\": "
                      "60}, do (what it does) or name.");
    json now = of->was;
    auto& phase = now["phases"][*index];
    const auto old_name = phase["name"].get<std::string>();
    const bool other = args.contains("do") && args["do"] != phase["do"];
    if (other) {
        if (const auto why = does_asked(args["do"]); !why.empty())
            return refuse(why);
        // (Its ends stay where the new kind can have them. Its values are the new kind's own.)
        const auto fresh = new_phase(args["do"].get<std::string>(), json::array());
        // (A name that only said what it did goes with it.)
        const bool named_so = old_name.starts_with(phase["do"].get<std::string>());
        if (named_so && !args.contains("name")) {
            json others = now["phases"];
            others.erase(*index);
            phase["name"] = new_phase(args["do"].get<std::string>(), others)["name"];
        }
        phase["do"] = args["do"];
        phase.erase("values");
        if (args["do"] == "run") {
            phase.erase("ends");
        } else if (phase.contains("ends")) {
            auto& ends = phase["ends"];
            for (std::size_t i = ends.size(); i-- > 0;)
                if (ends[i]["when"] == "leader_gone")
                    ends.erase(i);
            if (ends.empty())
                phase.erase("ends");
        }
        if (!phase.contains("ends") && fresh.contains("ends"))
            phase["ends"] = fresh["ends"];
    }
    if (args.contains("name"))
        phase["name"] = args["name"];
    if (phase["name"] != old_name) {
        const json name = phase["name"];
        each_ends(now, [&](json& holder, const char* key) {
            for (auto& end : holder[key])
                if (end.contains("go") && end["go"] == old_name)
                    end["go"] = name;
        });
    }
    auto& changed = now["phases"][*index];
    const auto* const kind = combat::phase_kind_named(changed["do"].get<std::string>());
    const json given = args.value("values", json::object());
    for (const auto& [name, value] : given.items()) {
        const auto* const known = combat::phase_value_named(*kind, name);
        json usual;
        if (known)
            std::visit([&](const auto& v) { usual = v; }, combat::usual_setting(*known));
        // (One that is as usual need not be in the file.)
        if (known && (value.is_null() || value == usual)) {
            if (changed.contains("values"))
                changed["values"].erase(name);
        } else {
            changed["values"][name] = value;
        }
    }
    if (changed.contains("values") && changed["values"].empty())
        changed.erase("values");
    const auto anew = phases_anew(*of, now);
    return make(on, command, args, *of, now, [&](data_edit& edit) -> core::result<void> {
        if (other || phase["name"] != old_name)
            return anew(edit);
        // (Only the values given are written.)
        const auto place = of->at() + "/phases/" + place_part(old_name) + "/values";
        for (const auto& [name, value] : given.items()) {
            const auto own = place + "/" + place_part(name);
            const auto& values = changed.value("values", json::object());
            const auto ok = values.contains(name) ? edit.set(ships_file, own, values[name])
                            : edit.value(ships_file, own).is_null()
                                ? core::result<void>()
                                : edit.remove(ships_file, own, true);
            if (!ok)
                return ok;
        }
        return {};
    });
}

result remove_phase(studio_session& on, const std::string& command, const json& args) {
    const auto of = asked_for(on, args);
    if (!of)
        return std::unexpected(of.error());
    const auto index = phase_asked(*of, args["phase"]);
    if (!index)
        return std::unexpected(index.error());
    if (of->was["phases"].size() == 1)
        return refuse("The phase is the only one of the behaviour, and a behaviour needs one. Add "
                      "another first, or remove the behaviour with behaviour.remove.");
    json now = of->was;
    const auto name = now["phases"][*index]["name"].get<std::string>();
    now["phases"].erase(*index);
    // What led to it leads to what comes after it now.
    const auto next = now["phases"][*index % now["phases"].size()]["name"].get<std::string>();
    bool led = false;
    each_ends(now, [&](json& holder, const char* key) {
        for (auto& end : holder[key])
            if (end.contains("go") && end["go"] == name) {
                end["go"] = next;
                led = true;
            }
    });
    return make(on, command, args, *of, now, phases_anew(*of, now), [&](data_edit& to) {
        if (led)
            to.say("What led to " + name + " leads to " + next + " now, the phase after it.");
    });
}

result move_phase(studio_session& on, const std::string& command, const json& args) {
    const auto of = asked_for(on, args);
    if (!of)
        return std::unexpected(of.error());
    const auto index = phase_asked(*of, args["phase"]);
    if (!index)
        return std::unexpected(index.error());
    json now = of->was;
    auto& phases = now["phases"];
    if (!whole_from(args["to"], 1, static_cast<long long>(phases.size())))
        return refuse("to must be a whole number from 1 to " + std::to_string(phases.size()) +
                      ", the place the phase is to have among the others.");
    const json moved = phases[*index];
    phases.erase(*index);
    phases.insert(phases.begin() + (args["to"].get<std::ptrdiff_t>() - 1), moved);
    return make(on, command, args, *of, now, phases_anew(*of, now), [&](data_edit& to) {
        to.say("A ship begins in the first phase, " + phases[0]["name"].get<std::string>() +
               ". An end that names no phase leads to the next in the list.");
    });
}

result set_ends(studio_session& on, const std::string& command, const json& args) {
    const auto of = asked_for(on, args);
    if (!of)
        return std::unexpected(of.error());
    json now = of->was;
    const json ends = args["ends"];
    std::string at = of->at();
    if (args.contains("phase")) {
        const auto index = phase_asked(*of, args["phase"]);
        if (!index)
            return std::unexpected(index.error());
        auto& phase = now["phases"][*index];
        at += "/phases/" + place_part(phase["name"].get<std::string>()) + "/ends";
        if (ends.empty())
            phase.erase("ends");
        else
            phase["ends"] = ends;
    } else {
        at += "/always";
        if (ends.empty())
            now.erase("always");
        else
            now["always"] = ends;
    }
    return make(on, command, args, *of, now, [&](data_edit& edit) {
        return ends.empty() ? edit.remove(ships_file, at) : edit.set(ships_file, at, ends);
    });
}

/// What phases and ends there are.
result tell_phases(studio_session&, const std::string&, const json&) {
    json kinds = json::array(), ends = json::array();
    for (const auto& kind : combat::phase_kinds()) {
        json values = json::array();
        for (const auto& value : kind.values) {
            json one{{"name", value.name}, {"title", value.title}, {"about", value.about}};
            std::visit([&](const auto& v) { one["usual"] = v; }, combat::usual_setting(value));
            if (value.kind == combat::phase_value::type::number) {
                one["min"] = value.least;
                one["max"] = value.most;
                one["unit"] = value.unit;
            } else if (value.kind == combat::phase_value::type::side) {
                one["choices"] = combat::phase_sides;
            }
            values.push_back(std::move(one));
        }
        kinds.push_back({{"do", kind.name},
                         {"title", kind.title},
                         {"about", kind.about},
                         {"values", std::move(values)}});
    }
    for (const auto& kind : combat::phase_end_kinds()) {
        json one{{"when", kind.name}, {"title", kind.title}, {"about", kind.about}};
        if (!kind.unit.empty()) {
            one["min"] = kind.least;
            one["max"] = kind.most;
            one["unit"] = kind.unit;
        }
        ends.push_back(std::move(one));
    }
    return json{
        {"phases", std::move(kinds)},
        {"ends", std::move(ends)},
        {"says",
         {"A ship begins in the first phase. The first of its phase's ends to come true leads to "
          "the phase it names under go, or to the next in the list, from the last to the first.",
          "Distances are written as the ships' own numbers are, and flown at the pace of the "
          "fights. An angle is 65536 to the whole turn, and 15 frames are a second."}}};
}

} // namespace

void add_built_commands(std::vector<command>& all) {
    static const argument behaviour{"behaviour", type::text, true,
                                    "its name, as behaviour.list tells it, for example built.jab"};
    static const argument phase{"phase", type::any, true, "the phase's name, or its number from 1"};
    constexpr const char* ends_words =
        "every end, each {\"when\": \"nearer_than\", \"value\": 1400, \"go\": \"break_away\"}; "
        "behaviour.phases tells what there is. go is the phase it leads to (left out: the next)";
    all.push_back(
        {"behaviour.phases",
         false,
         "what a ship can do in a phase of a behaviour, with its values, and what can end "
         "a phase",
         {},
         tell_phases});
    all.push_back(
        {"behaviour.new", true,
         "makes a behaviour of phases, with no script: the usual ones to begin with, those given, "
         "or a copy of another's",
         with_data_arguments(
             {{"title", type::text, true, "what a person calls it, for example Jab and break away"},
              {"about", type::text, false, "a sentence that says what it does"},
              {"name", type::text, false, "its name in the file (left out: made from the title)"},
              {"copy", type::text, false, "a behaviour made of phases to begin from"},
              {"people", type::text, false, "with kind: the ship to give it to"},
              {"kind", type::text, false,
               "the kind of ship to give it to. Its first distances are within the ship's reach"},
              {"phases", type::list, false,
               "the phases, each {\"name\": \"close_in\", \"do\": \"approach\", \"values\": {}, "
               "\"ends\": []}; behaviour.phases tells what there is"},
              {"always", type::list, false,
               "ends that are looked at whatever the phase is; each needs go"}}),
         new_behaviour});
    all.push_back({"behaviour.set", true,
                   "changes what a behaviour made of phases is called, or the sentence about it",
                   with_data_arguments({behaviour,
                                        {"title", type::text, false, "what a person calls it"},
                                        {"about", type::text, false,
                                         "a sentence that says what it does (empty: none)"}}),
                   set_behaviour_words});
    all.push_back({"behaviour.remove", true, "removes a behaviour made of phases that no ship has",
                   with_data_arguments({behaviour}), remove_behaviour});
    all.push_back(
        {"behaviour.add_phase", true, "adds a phase to a behaviour made of phases",
         with_data_arguments(
             {behaviour,
              {"do", type::text, true,
               "what the ship does: approach, circle, dart, break_away, keep_formation, hold_off "
               "or run"},
              {"at", type::whole, false, "its place among the phases, from 1 (left out: the last)"},
              {"name", type::text, false, "its name (left out: after what it does)"},
              {"values", type::object, false, "its values that are not the usual ones"},
              {"ends", type::list, false, ends_words}}),
         add_phase});
    all.push_back(
        {"behaviour.set_phase", true, "changes the values of a phase, what it does or its name",
         with_data_arguments(
             {behaviour,
              phase,
              {"values", type::object, false,
               "the values to change, for example {\"speed\": 60}. null puts one back to the "
               "usual"},
              {"do", type::text, false, "what the ship is to do instead, with the usual values"},
              {"name", type::text, false, "another name for the phase"}}),
         set_phase});
    all.push_back({"behaviour.set_ends", true,
                   "says what ends a phase, or what is looked at whatever the phase is",
                   with_data_arguments({behaviour,
                                        {"phase", type::any, false,
                                         "the phase's name, or its number from 1 (left out: "
                                         "whatever the phase is)"},
                                        {"ends", type::list, true, ends_words}}),
                   set_ends});
    all.push_back({"behaviour.move_phase", true, "moves a phase to another place in the list",
                   with_data_arguments(
                       {behaviour, phase, {"to", type::whole, true, "its new place, from 1"}}),
                   move_phase});
    all.push_back({"behaviour.remove_phase", true,
                   "takes a phase out. What led to it leads to the phase after it",
                   with_data_arguments({behaviour, phase}), remove_phase});
}

} // namespace starspeed::studio
