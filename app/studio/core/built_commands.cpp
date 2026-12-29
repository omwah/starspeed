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
#include "studio/core/strings.h"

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
        return refuse(tr("built.no_ship_pack_can_have"));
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
        return core::fail(core::errc::not_found,
                          (scripted ? tr("built.behaviour_written_script_studio_changes", {asked})
                                    : tr("built.pack_has_no_behaviour_made", {asked})) +
                              (names.empty() ? tr("built.none_made_phases_yet_behaviour")
                                             : tr("built.those_made_phases", {names})));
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
        return refuse(tr("built.nothing_written", {read.error().message}));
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
                    chosen.push_back(tr("built.has_several_choose_from_set",
                                        {kind, name, value.get<std::string>()}));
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
                return refuse(tr("built.nothing_written", {why.get<std::string>()}));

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
                    return refuse(tr("built.nothing_written", {*many}));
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
                     tr("built.about", {kind}));
        if (has.empty()) {
            const auto* const was = behaviour_of((*before)["behaviours"], whole);
            const auto* const is = behaviour_of((*after)["behaviours"], whole);
            if (is)
                new_ones(was ? (*was)["odd"] : json(), (*is)["odd"], "");
            to.say(tr("built.no_ship_has_behaviour_yet", {whole}));
        } else {
            std::vector<std::string> ships_with_it;
            for (const auto& [people, kind] : has)
                ships_with_it.push_back(people + "/" + kind);
            to.say(tr("built.these_ships_have_behaviour_every", {listed(ships_with_it)}));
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
                              tr("built.give_behaviour_ship_name_both",
                                 {ships.peoples.begin()->first,
                                  ships.peoples.begin()->second.ships.begin()->first}));
        ship = &found->second.ships.at(kind);
        if (!ship->behaviour)
            return refuse(tr("built.what_does_written_packs_script", {kind}));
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
            return refuse(tr("built.pack_has_behaviour_named_built", {name}));
        int n = 2;
        while (ships.behaviours.contains(name + "_" + std::to_string(n)))
            ++n;
        name += "_" + std::to_string(n);
    }
    if (ships.behaviours.size() >= combat::most_built_behaviours)
        return refuse(tr("built.pack_has_behaviours_made_phases",
                         {std::to_string(combat::most_built_behaviours)}));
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
            to.say(tr("built.behaviour_built_made", {now["title"].get<std::string>(), name}));
            if (given)
                to.say(tr("built.has_now_every_fight", {given->second}));
        },
        given);
}

result set_behaviour_words(studio_session& on, const std::string& command, const json& args) {
    const auto of = asked_for(on, args);
    if (!of)
        return std::unexpected(of.error());
    if (!args.contains("title") && !args.contains("about"))
        return refuse(tr("built.give_title_about_title_jab"));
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
        return refuse(tr("built.behaviour_built_cannot_removed_because", {of->name, listed(has)}));
    data_edit edit(on);
    if (const auto ok = edit.remove(ships_file, of->at(), true); !ok)
        return std::unexpected(ok.error());
    return edit.finish(command, args, of->game, [&](data_edit& to, const held_game&) {
        to.say(tr("built.behaviour_removed", {of->was["title"].get<std::string>()}));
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
                      tr("built.behaviour_built_has_no_phase",
                         {of.name, (asked.is_string() ? asked.get<std::string>() : asked.dump()),
                          listed(names)}));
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
    return tr("built.phase_must_do_one_behaviour", {all});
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
        return refuse(tr("built.must_whole_number_from_1", {std::to_string(count + 1)}));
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
                to.say(tr("built.what_led_from_last_phase", {one["name"].get<std::string>()}));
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
        return refuse(tr("built.say_what_change_phase_values"));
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
        return refuse(tr("built.phase_only_one_behaviour_behaviour"));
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
            to.say(tr("built.what_led_leads_now_phase", {name, next}));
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
        return refuse(tr("built.must_whole_number_from_1_place", {std::to_string(phases.size())}));
    const json moved = phases[*index];
    phases.erase(*index);
    phases.insert(phases.begin() + (args["to"].get<std::ptrdiff_t>() - 1), moved);
    return make(on, command, args, *of, now, phases_anew(*of, now), [&](data_edit& to) {
        to.say(tr("built.ship_begins_first_phase_end", {phases[0]["name"].get<std::string>()}));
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
    return json{{"phases", std::move(kinds)},
                {"ends", std::move(ends)},
                {"says",
                 {tr("built.ship_begins_first_phase_first"),
                  tr("built.distances_written_ships_own_numbers")}}};
}

} // namespace

void add_built_commands(std::vector<command>& all) {
    static const argument behaviour{"behaviour", type::text, true,
                                    tr("built.name_behaviour_list_tells_built")};
    static const argument phase{"phase", type::any, true, tr("built.phases_name_number_from_1")};
    constexpr const char* ends_words = "built.ends_words";
    all.push_back({"behaviour.phases", false, tr("built.what_ship_can_do_phase"), {}, tell_phases});
    all.push_back(
        {"behaviour.new", true, tr("built.makes_behaviour_phases_no_script"),
         with_data_arguments(
             {{"title", type::text, true, tr("built.what_person_calls_jab_break")},
              {"about", type::text, false, tr("built.sentence_says_what_does")},
              {"name", type::text, false, tr("built.name_file_left_out_made")},
              {"copy", type::text, false, tr("built.behaviour_made_phases_begin_from")},
              {"people", type::text, false, tr("built.kind_ship_give")},
              {"kind", type::text, false, tr("built.kind_ship_give_first_distances")},
              {"phases", type::list, false, tr("built.phases_each_name_close_do")},
              {"always", type::list, false, tr("built.ends_looked_whatever_phase_each")}}),
         new_behaviour});
    all.push_back({"behaviour.set", true, tr("built.changes_what_behaviour_made_phases"),
                   with_data_arguments(
                       {behaviour,
                        {"title", type::text, false, tr("built.what_person_calls")},
                        {"about", type::text, false, tr("built.sentence_says_what_does_empty")}}),
                   set_behaviour_words});
    all.push_back({"behaviour.remove", true, tr("built.removes_behaviour_made_phases_no"),
                   with_data_arguments({behaviour}), remove_behaviour});
    all.push_back(
        {"behaviour.add_phase", true, tr("built.adds_phase_behaviour_made_phases"),
         with_data_arguments({behaviour,
                              {"do", type::text, true, tr("built.what_ship_does_approach_circle")},
                              {"at", type::whole, false, tr("built.place_among_phases_from_1")},
                              {"name", type::text, false, tr("built.name_left_out_after_what")},
                              {"values", type::object, false, tr("built.values_not_usual_ones")},
                              {"ends", type::list, false, tr(ends_words)}}),
         add_phase});
    all.push_back({"behaviour.set_phase", true, tr("built.changes_values_phase_what_does"),
                   with_data_arguments(
                       {behaviour,
                        phase,
                        {"values", type::object, false, tr("built.values_change_speed_60_null")},
                        {"do", type::text, false, tr("built.what_ship_do_instead_usual")},
                        {"name", type::text, false, tr("built.another_name_phase")}}),
                   set_phase});
    all.push_back({"behaviour.set_ends", true, tr("built.says_what_ends_phase_what"),
                   with_data_arguments(
                       {behaviour,
                        {"phase", type::any, false, tr("built.phases_name_number_from_1_left")},
                        {"ends", type::list, true, tr(ends_words)}}),
                   set_ends});
    all.push_back({"behaviour.move_phase", true, tr("built.moves_phase_another_place_list"),
                   with_data_arguments(
                       {behaviour, phase, {"to", type::whole, true, tr("built.new_place_from_1")}}),
                   move_phase});
    all.push_back({"behaviour.remove_phase", true, tr("built.takes_phase_out_what_led"),
                   with_data_arguments({behaviour, phase}), remove_phase});
}

} // namespace starspeed::studio
