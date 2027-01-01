// The commands of rooms: what a room holds, what a click on a thing does and what happens by
// itself. A set file made by something else is left as it is (studio/core/room_model.h).

#include "games/wide/pack/pack_manifest.h"
#include "games/wide/room/room_base.h"
#include "games/wide/room/room_figure.h"
#include "games/wide/room/room_set.h"
#include "games/wide/supply/boxes_layout_json.h"
#include "games/wide/supply/mesh_content.h"
#include "games/wide/supply/pack_colours.h"
#include "studio/core/command_table.h"
#include "studio/core/held_game.h"
#include "studio/core/json_edit.h"
#include "studio/core/looks.h"
#include "studio/core/preview.h"
#include "studio/core/room_model.h"
#include "studio/core/strings.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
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
    /// What the game's scripts offer its steps. (They are run to tell, so once and where a step
    /// asks for it.)
    const core::result<script_offers>& offers(const project& pack) const {
        if (!offers_)
            offers_ = offers_to_room(pack, name);
        return *offers_;
    }

private:
    mutable std::optional<core::result<script_offers>> offers_;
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
        return refuse(tr("room.cannot_rooms_name_name_has", {name}));
    room_view out;
    out.name = name;
    out.path = rooms::set_path(name);
    const auto text = pack.read(out.path);
    if (!text)
        return std::unexpected(text.error());
    if (!*text)
        return core::fail(core::errc::not_found, tr("room.pack_has_no_room_named", {name}));
    out.text = **text;
    // (Only a set the game reads: what follows relies on its values being of their kinds.)
    if (const auto read = rooms::read_set(out.text, out.path); !read)
        return refuse(tr("room.room_cannot_shown_because_game", {read.error().message}));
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
    if (held->contains("says"))
        more["says"] = (*held)["says"];
    return more;
}

/// Each step of the clicks and triggers of `data`, with the thing clicked (empty: a trigger's).
void each_step(const json& data,
               const std::function<void(const json& step, const std::string& clicked)>& take) {
    for (const auto clicks = data.value("clicks", json::object());
         const auto& [id, steps] : clicks.items())
        for (const auto& step : steps)
            take(step, id);
    for (const auto& one : data.value("triggers", json::array()))
        for (const auto& step : one.value("steps", json::array()))
            take(step, "");
}

/// `all` as they are told in a sentence: "a, b" (`none` where there are none).
std::string in_words(const std::vector<std::string>& all, const std::string& none) {
    std::string out;
    for (const auto& one : all)
        out += (out.empty() ? "" : ", ") + one;
    return out.empty() ? none : out;
}

/// What begins a sentence about a step that the room has already.
std::string about_step(const json& step, const std::string& clicked) {
    return tr(clicked.empty() ? "room.step_by_itself" : "room.step_of_click",
              {step.value("do", std::string()), clicked});
}

/// Refused where the talk step `step` with `with` asks for a talk that the room's own script does
/// not let it show. `where` begins the sentence.
core::result<void> judge_talk(const project& pack, const room_view& room, const json& step,
                              const std::string& with, const std::string& where) {
    if (!room.added())
        return {}; // (the studio's script registers the room, and its talks with it)
    const auto& offers = room.offers(pack);
    if (!offers)
        return refuse(tr("room.cannot_tell_what_scripts_offer", {where, offers.error().message}));
    if (talk_offered(offers->talks, step, with))
        return {};
    std::vector<std::string> has;
    for (const auto& one : offers->talks)
        has.push_back(one.talk.empty() ? "species " + std::to_string(one.species)
                                       : "talk \"" + one.talk + "\"");
    const std::string whose = step.contains("talk")
                                  ? "talk = " + json(step["talk"]).dump()
                                  : "species = " + std::to_string(step.value("species", 0));
    return refuse(tr("room.talk_not_among_rooms",
                     {where, room.scripts.hand, in_words(has, tr("room.none")),
                      "ss.room(\"" + room.name + "\", { talks = { " + with + " = { by = \"" + with +
                          "\", " + whose + " } } }, ...)"}));
}

/// The studio's script of the room as `data` says, to be held.
core::result<std::pair<std::string, std::string>>
script_of(const project& pack, const room_view& room, const json& data) {
    const std::string path = room_script_path(room.name);
    if (room.scripts.studio && *room.scripts.studio != script_owner::studio)
        return refuse(tr("room.studio_did_not_change_because", {path}));
    if (!room.scripts.unsure.empty())
        return refuse(tr("room.cannot_tell_who_registers", {path, room.name, room.scripts.unsure}));
    // (The steps given now were judged. One the room has already may ask for a talk that its own
    // script no longer lets it show: room.info tells of it, and it does not keep the other steps
    // from being changed.)
    std::vector<offered_talk> talks;
    std::string untold;
    each_step(data, [&](const json& step, const std::string& clicked) {
        if (!room.added() || step.value("do", std::string()) != "talk" || !untold.empty())
            return;
        if (const auto& offers = room.offers(pack))
            talks = offers->talks;
        else
            untold = tr("room.cannot_tell_what_scripts_offer",
                        {about_step(step, clicked), offers.error().message});
    });
    if (!untold.empty())
        return refuse(untold);
    return std::pair{
        path, room_script(room.name, data, room.added(), actor_ids(room), has_player(room), talks)};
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
    const auto any = [&set](const char* list, std::initializer_list<const char*> keys) {
        return std::ranges::any_of(set.value(list, json::array()), [&](const json& one) {
            return std::ranges::any_of(keys, [&](const char* key) { return one.contains(key); });
        });
    };
    if (set.contains("arrows") || set.contains("font") || set.contains("people") ||
        set.contains("lamps") || any("objects", {"scaled", "shadow", "light"}) ||
        any("actors", {"shadow", "light"}))
        need = 6;
    const auto of_models = [&](const char* list) {
        return std::ranges::any_of(set.value(list, json::array()), [](const json& one) {
            for (const char* key : {"sprite", "costume"})
                if (one.contains(key) && one[key].is_string() &&
                    rooms::names_model(one[key].get<std::string>()))
                    return true;
            return false;
        });
    };
    if (set.contains("camera") || set.contains("light") ||
        (set.contains("arrows") && set["arrows"] == "play") || of_models("objects") ||
        of_models("actors"))
        need = rooms::models_format;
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
    return why_not_the_studios(room.path, *room.made_by);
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
        return refuse(tr("room.cannot_things_name_name_has", {id}));
    if (values.contains("id"))
        return refuse(tr("room.things_id_cannot_changed_remove"));
    const std::string in = entry ? list_of(room.set, id, {"entries"}) : list_of(room.set, id);

    // (Into the studio's script, where the set file is not the studio's to change, or where the
    // studio added the thing there.)
    const bool in_script =
        !entry && in.empty() && std::ranges::any_of(room.extra(), [&](const json& one) {
            return one.value("id", std::string()) == id;
        });
    if (room.made_by || in_script) {
        if (!in.empty() || entry || values.contains("costume") || values.contains("exit"))
            return refuse(tr("room.studio_can_add_new_objects", {not_the_studios(room)}));
        json data = room.scripts.data;
        json extra = room.extra();
        auto found = std::ranges::find_if(
            extra, [&](const json& one) { return one.value("id", std::string()) == id; });
        json one = found == extra.end() ? json{{"id", id}} : *found;
        one = laid_over(one, values);
        if (const auto read = rooms::read_object(nlohmann::json::parse(one.dump()), room.path, id);
            !read)
            return refuse(tr("room.object_not_changed", {read.error().message}));
        if (found == extra.end())
            extra.push_back(one);
        else
            *found = one;
        data["objects"] = extra;
        const auto script = script_of(on.pack, room, data);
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
                return refuse(tr("room.not_key_rooms_object", {key}));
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
                         ((what == "say" || what == "choice") && !step.contains("by") &&
                          !step.contains("at")));
    };
    const auto judge = [&](const json& steps, const std::string& where,
                           const char* command) -> core::result<void> {
        for (std::size_t i = 0; i < steps.size(); ++i)
            if (names(steps[i]))
                return refuse(tr("room.not_removed_because_step_names",
                                 {id, std::to_string(i + 1), where, command}));
        return {};
    };
    for (const auto whole = data.value("clicks", json::object());
         const auto& [clicked, steps] : whole.items())
        if (auto ok = judge(steps, tr("room.what_click_on_does", {clicked}), "room.click"); !ok)
            return ok;
    const json triggers = data.value("triggers", json::array());
    for (std::size_t i = 0; i < triggers.size(); ++i)
        if (auto ok = judge(triggers[i].value("steps", json::array()),
                            tr("room.trigger", {std::to_string(i + 1)}), "room.triggers");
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
                return refuse(tr("room.not_removed_because_names_would", {id, own}));
        }
    }
    if (in.empty()) {
        json extra = room.extra();
        const auto found = std::ranges::find_if(
            extra, [&](const json& one) { return one.value("id", std::string()) == id; });
        if (found == extra.end() || entry)
            return core::fail(core::errc::not_found,
                              tr("room.room_has_nothing_named_command", {room.name, id}));
        extra.erase(found);
        data["objects"] = extra;
        const auto script = script_of(on.pack, room, data);
        if (!script)
            return std::unexpected(script.error());
        return hold_room(on, command, {*script});
    }
    if (room.made_by)
        return refuse(not_the_studios(room));
    for (const auto& hand : room.scripts.hands) {
        const auto script = on.pack.read(hand);
        if (!script)
            return std::unexpected(script.error());
        if (*script && ((*script)->find("\"" + id + "\"") != std::string::npos ||
                        (*script)->find("'" + id + "'") != std::string::npos))
            return refuse(tr("room.not_removed_because_names_would", {id, hand}));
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
        const auto script = script_of(on.pack, room, data);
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
        {"say", {{"text", true}, {"by", false}, {"at", false}, {"box", false}}},
        {"choice",
         {{"text", true},
          {"answers", true},
          {"var", true},
          {"default", false},
          {"by", false},
          {"at", false}}},
        {"caption", {{"text", true}, {"at", true}, {"align", false}, {"ticks", false}}},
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
        {"visit", {{"room", true}, {"entry", false}}},
        {"leave", {}},
        {"action", {{"action", true}}},
        {"talk", {{"with", true}, {"species", false}, {"talk", false}}}};
    return kinds;
}

/// Whether `value` is a place of a room: two whole numbers the game takes.
bool is_place(const json& value) {
    return value.is_array() && value.size() == 2 && std::ranges::all_of(value, [](const json& one) {
               return one.is_number_integer() && one >= -rooms::ceilings::place &&
                      one <= rooms::ceilings::place;
           });
}

/// The names of the boxes for words that the pack lays out (none where it cannot be read, of
/// which the check tells).
std::vector<std::string> words_boxes(const project& pack) {
    std::vector<std::string> out;
    const auto text = pack.read(std::string(games::supply::boxes_layout_path));
    const auto read = text && *text ? parse_json(**text) : core::result<json>(json());
    if (read && read->is_object())
        for (const auto& [name, box] : read->items())
            if (box.is_object() && box.value("kind", json(name)) == "words")
                out.push_back(name);
    return out;
}

/// Refused where the game would not take `box` for the words of a step.
core::result<void> judge_box(const project& pack, const json& box, const std::string& where) {
    if (box.is_string()) {
        const auto known = words_boxes(pack);
        if (std::ranges::count(known, box.get<std::string>()))
            return {};
        return refuse(tr("room.no_box_for_words",
                         {where, box.get<std::string>(), in_words(known, tr("room.none"))}));
    }
    if (!box.is_object())
        return refuse(tr("room.box_must_be", {where}));
    games::ui::colour_names names;
    if (const auto text = pack.read(games::supply::colours_file); text && *text)
        if (const auto read = games::supply::read_pack_colours(**text, games::supply::colours_file))
            for (const auto& one : read->colours)
                names.emplace(one.name, one.colour);
    const auto read = games::supply::read_box(nlohmann::json::parse(box.dump()),
                                              games::ui::box_kind::words, "say", "box", &names);
    if (!read)
        return refuse(tr("room.box_not_read", {where, read.error().message}));
    if (const auto font = box.value("font", std::string()); !font.empty()) {
        const auto there = pack.read("fonts/" + font + ".json");
        if (there && !*there)
            return refuse(tr("room.box_has_no_font", {where, font}));
    }
    return {};
}

/// Refused where the values of a choice will not do.
core::result<void> judge_choice(const json& one, const std::string& where) {
    const auto& answers = one["answers"];
    std::size_t bytes = 0;
    const bool formed =
        answers.is_array() && !answers.empty() &&
        answers.size() <= static_cast<std::size_t>(rooms::ceilings::answers) &&
        std::ranges::all_of(answers, [&](const json& answer) {
            if (!answer.is_string() || answer.get<std::string>().empty())
                return false;
            bytes += answer.get<std::string>().size();
            return rooms::letters_within(answer.get<std::string>(), rooms::ceilings::letters);
        });
    if (!formed || bytes > rooms::ceilings::answer_bytes)
        return refuse(tr("room.answers_must_be_list", {where}));
    if (one.contains("default") && (!one["default"].is_number_integer() || one["default"] < 1 ||
                                    one["default"] > static_cast<std::int64_t>(answers.size())))
        return refuse(
            tr("room.default_must_be_an_answer", {where, std::to_string(answers.size())}));
    return {};
}

/// Refused where the action step `one` names none the pack's own script offers.
core::result<void> judge_action(const project& pack, const room_view& room, const json& one,
                                const std::string& where) {
    if (format_of(pack) < games::pack::animation_format)
        return refuse(
            tr("room.action_needs_format", {where, std::to_string(games::pack::animation_format)}));
    const auto& offers = room.offers(pack);
    if (!offers)
        return refuse(tr("room.cannot_tell_what_scripts_offer", {where, offers.error().message}));
    const auto given = one["action"].get<std::string>();
    if (std::ranges::count(offers->actions, given.substr(0, given.find(':'))))
        return {};
    return refuse(
        tr("room.no_action_of_name", {where, given, in_words(offers->actions, tr("room.none"))}));
}

/// Refused where `steps` are not steps the room's script can take. `clicked` is the thing whose
/// click they are (empty: a trigger's).
core::result<void> judge_steps(const project& pack, const room_view& room, const json& steps,
                               const std::string& clicked, bool every) {
    if (!steps.is_array() || steps.size() > 200)
        return refuse(tr("room.steps_must_list_most_200"));
    const bool player = has_player(room);
    const auto known = [&](const std::string& id) {
        return (id == "pilot" && player) || (id == "thing" && !clicked.empty()) ||
               !thing(room, id).is_null();
    };
    for (std::size_t i = 0; i < steps.size(); ++i) {
        const auto& one = steps[i];
        const std::string where = tr("room.step", {std::to_string(i + 1)});
        const auto kinds = step_kinds();
        const auto kind = one.is_object() && one.contains("do") && one["do"].is_string()
                              ? kinds.find(one["do"].get<std::string>())
                              : kinds.end();
        if (kind == kinds.end())
            return refuse(tr("room.each_step_object_whose_do", {where}));
        const std::string what(kind->first);
        for (const auto& [key, value] : one.items())
            if (key != "do" && key != "if" &&
                std::ranges::none_of(kind->second,
                                     [&](const step_key& k) { return k.name == key; }))
                return refuse(tr("room.step_has_nothing_called", {where, what, key}));
        for (const auto& key : kind->second)
            if (key.needed && !one.contains(std::string(key.name)))
                return refuse(tr("room.step_needs", {where, what, std::string(key.name)}));
        for (const char* key : {"text", "by", "facing", "who", "of", "state", "tag", "cue", "var",
                                "room", "entry", "with", "talk", "align", "action"})
            if (one.contains(key) && !one[key].is_string())
                return refuse(tr("room.must_text", {where, key}));
        for (const char* key : {"ticks", "species"})
            if (one.contains(key) &&
                (!one[key].is_number_integer() || one[key] < 0 || one[key] > 1000000))
                return refuse(tr("room.must_whole_number_from_0", {where, key}));
        if (what == "set" && !one["to"].is_number_integer())
            return refuse(tr("room.must_whole_number", {where}));
        if (one.contains("wait") && !one["wait"].is_boolean())
            return refuse(tr("room.wait_must_true_false", {where}));
        for (const char* key : {"by", "who", "of", "with"})
            if (one.contains(key) && !known(one[key].get<std::string>()))
                return refuse(tr("room.room_has_nothing_named_command_room",
                                 {where, one[key].get<std::string>()}));
        // (Nobody talks with the pilot, who is the one that talks.)
        if (what == "talk" && one["with"] != "thing" &&
            thing(room, one["with"].get<std::string>()).is_null())
            return refuse(tr("room.room_has_nothing_named_command_room",
                             {where, one["with"].get<std::string>()}));
        if (one.contains("text") &&
            (one["text"].get<std::string>().empty() ||
             !rooms::letters_within(one["text"].get<std::string>(), rooms::ceilings::letters)))
            return refuse(tr("room.words_must_1", {where, rooms::text_ceiling()}));
        if (one.contains("at") && !is_place(one["at"]))
            return refuse(tr("room.at_must_be_place", {where}));
        if (one.contains("at") && one.contains("by"))
            return refuse(tr("room.by_or_at", {where, what}));
        if ((what == "say" || what == "choice") && !one.contains("by") && !one.contains("at") &&
            !player && clicked.empty())
            return refuse(tr("room.room_has_no_pilot_say", {where}));
        if (one.contains("box"))
            if (auto ok = judge_box(pack, one["box"], where); !ok)
                return ok;
        if (what == "choice")
            if (auto ok = judge_choice(one, where); !ok)
                return ok;
        if (one.contains("align") && one["align"] != "left" && one["align"] != "centre" &&
            one["align"] != "right")
            return refuse(tr("room.align_must_be", {where}));
        // (A room's variable: what r.set_var refuses would end the room as it is played.)
        if (one.contains("var") &&
            (!rooms::room_name(one["var"].get<std::string>()) || one["var"] == "entered"))
            return refuse(tr("room.var_must_be_rooms", {where, one["var"].get<std::string>()}));
        for (const char* key : {"room", "entry"})
            if (one.contains(key) && !rooms::room_name(one[key].get<std::string>()))
                return refuse(
                    tr("room.no_name_of_room_or_entry", {where, key, one[key].get<std::string>()}));
        if (one.contains("who") == false && (what == "face" || what == "walk") && !player)
            return refuse(tr("room.room_has_no_pilot_name", {where}));
        if (what == "face" && !rooms::facing_of(one["facing"].get<std::string>()))
            return refuse(tr("room.facing_must_one_s_sw", {where}));
        if (what == "walk" &&
            (!one["to"].is_array() || one["to"].size() != 2 || !one["to"][0].is_number_integer() ||
             !one["to"][1].is_number_integer()))
            return refuse(tr("room.must_two_whole_numbers_400", {where}));
        if (what == "state") {
            const json of =
                thing(room, one["of"].get<std::string>() == "thing" ? clicked
                                                                    : one["of"].get<std::string>());
            const auto name = one["state"].get<std::string>();
            if (!of.contains("states") || !of["states"].contains(name))
                return refuse(
                    tr("room.has_no_state_named", {where, one["of"].get<std::string>(), name}));
        }
        if (what == "talk" && one.contains("species") == one.contains("talk"))
            return refuse(tr("room.talk_species_or_name", {where}));
        if (every && (what == "talk" || what == "leave" || what == "go" || what == "walk" ||
                      what == "choice" || what == "visit"))
            return refuse(tr("room.what_happens_again_again_cannot", {where, what}));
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
                return refuse(tr("room.if_must_var_name_one", {where}));
            if (const auto var = when["var"].get<std::string>();
                var.find('.') == std::string::npos && !rooms::room_name(var))
                return refuse(tr("room.if_var_must_be_name", {where, var}));
        }
        // (Last, as the game's scripts are run to tell.)
        if (what == "talk")
            if (auto ok = judge_talk(pack, room, one, talk_with(one, clicked), where); !ok)
                return ok;
        if (what == "action")
            if (auto ok = judge_action(pack, room, one, where); !ok)
                return ok;
    }
    return {};
}

result click(studio_session& on, const std::string& command, const room_view& room,
             const std::string& id, const json* steps) {
    const json of = thing(room, id);
    if (of.is_null())
        return core::fail(core::errc::not_found,
                          tr("room.room_has_nothing_named_command", {room.name, id}));
    json data = room.scripts.data;
    if (!steps)
        return json{{"steps", data.value("clicks", json::object()).value(id, json::array())}};
    if (auto ok = judge_steps(on.pack, room, *steps, id, false); !ok)
        return std::unexpected(ok.error());
    if (!steps->empty() && !of.contains("name"))
        return refuse(tr("room.has_no_name_pointer_does", {id}));
    if (!steps->empty() && of.contains("exit"))
        return refuse(tr("room.way_out_exit_which_game", {id}));
    if (!data.contains("clicks"))
        data["clicks"] = json::object();
    if (steps->empty())
        data["clicks"].erase(id);
    else
        data["clicks"][id] = *steps;
    const auto script = script_of(on.pack, room, data);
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
        return refuse(tr("room.room_takes_most_64_triggers"));
    for (const auto& one : *wanted) {
        const std::string forms = tr("room.trigger_when_enter_entry_name");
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
            return refuse(tr("room.trigger_first_true_takes_entry"));
        if (auto ok = judge_steps(on.pack, room, one["steps"], "", every); !ok)
            return std::unexpected(ok.error());
    }
    data["triggers"] = *wanted;
    const auto script = script_of(on.pack, room, data);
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
            judge(list, id, (list == "entries" ? tr("room.entry") : "") + id);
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
            judge("", key, tr("room.rooms", {key}));
    return plan;
}

result info(const project& pack, const room_view& room) {
    std::string hand;
    for (const auto& path : room.scripts.hands) {
        const auto text = pack.read(path);
        if (!text)
            return std::unexpected(text.error());
        hand += text->value_or(std::string()) + "\n";
    }
    const json clicks = room.scripts.data.value("clicks", json::object());
    json things = json::array(), problems = json::array();
    const bool changed = room.scripts.studio && *room.scripts.studio != script_owner::studio;
    if (changed)
        problems.push_back(
            tr("room.changed_hand_studio_only_reads", {room_script_path(room.name)}));
    if (!room.scripts.unsure.empty())
        problems.push_back(tr("room.cannot_tell_who_registers",
                              {room_script_path(room.name), room.name, room.scripts.unsure}));
    else if (room.scripts.hand.empty() && !room.scripts.studio)
        problems.push_back(tr("room.no_script_registers_room_game"));
    const auto reach = [&](const json& at, const std::string& who) {
        if (at.is_array() && at.size() == 2 &&
            !on_floor(room.set, at[0].get<double>(), at[1].get<double>()))
            problems.push_back(tr("room.not_on_floor_pilot_cannot", {who}));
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
            problems.push_back(tr("room.can_pointed_does_nothing", {id}));
        }
        out["does"] = does;
        if (one.contains("walk_to"))
            reach(one["walk_to"], tr("room.where_pilot_stands_use", {id}));
        if (one.contains("exit") && one["exit"].is_object()) {
            const std::string to = one["exit"].value("room", std::string());
            const auto there = pack.read(rooms::set_path(to));
            if (there && !*there)
                problems.push_back(tr("room.leads_room_which_pack_has", {id, to}));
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
        reach(one.value("at", json()), tr("room.entry_2", {one.value("id", std::string())}));

    // What the steps ask of other rooms and of the game's scripts.
    each_step(room.scripts.data, [&](const json& step, const std::string& clicked) {
        const auto what = step.value("do", std::string());
        const auto tell = [&](const std::string& problem) {
            if (std::ranges::find(problems, json(problem)) == problems.end())
                problems.push_back(problem);
        };
        const std::string where = about_step(step, clicked);
        if (what == "go" || what == "visit") {
            const auto to = step.value("room", std::string());
            const auto scripts = scripts_of_room(pack, to);
            if (scripts && scripts->hand.empty() && !scripts->studio && scripts->unsure.empty())
                tell(tr("room.step_leads_nowhere", {where, to}));
        } else if (what == "talk") {
            if (const auto ok = judge_talk(pack, room, step, talk_with(step, clicked), where); !ok)
                tell(ok.error().message);
        } else if (what == "action") {
            if (const auto ok = judge_action(pack, room, step, where); !ok)
                tell(ok.error().message);
        }
    });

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
    script["studio_is"] =
        room.scripts.studio ? std::string(owner_words(*room.scripts.studio)) : "not there";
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
                {"models", models_of(pack)},
                {"boxes", words_boxes(pack)},
                {"clicks", clicks},
                {"triggers", room.scripts.data.value("triggers", json::array())},
                {"problems", problems}};
}

/// What the game's scripts offer the room's steps: talks and actions.
result offers(const project& pack, const room_view& room) {
    const auto& told = room.offers(pack);
    if (!told)
        return refuse(tr("room.cannot_tell_what_scripts_offer",
                         {tr("room.about_room", {room.name}), told.error().message}));
    json talks = json::array();
    for (const auto& one : told->talks) {
        json out{{"name", one.name}};
        if (!one.by.empty())
            out["by"] = one.by;
        if (one.talk.empty())
            out["species"] = one.species;
        else
            out["talk"] = one.talk;
        talks.push_back(std::move(out));
    }
    return json{{"room", room.name},
                {"talks", talks},
                {"any_talk", !room.added()},
                {"actions", told->actions}};
}

// ---- new rooms -----------------------------------------------------------------------------

/// Refused where the pack has a room, a set file or a script of the name already.
core::result<void> free_name(const project& pack, const std::string& to) {
    if (!rooms::room_name(to))
        return refuse(tr("room.cannot_rooms_name_name_has_1", {to}));
    for (const auto& path : {rooms::set_path(to), room_script_path(to)}) {
        const auto there = pack.read(path);
        if (!there)
            return std::unexpected(there.error());
        if (*there)
            return refuse(tr("room.pack_already_has_file_named", {path}));
    }
    const auto scripts = scripts_of_room(pack, to);
    if (!scripts)
        return std::unexpected(scripts.error());
    if (!scripts->hand.empty())
        return refuse(tr("room.already_registers_room_named_choose", {scripts->hand, to}));
    if (!scripts->unsure.empty())
        return refuse(
            tr("room.cannot_tell_who_registers", {room_script_path(to), to, scripts->unsure}));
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
        return refuse(tr("room.room_already_yours_change_nothing", {room.name, room.path}));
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
        const auto script = script_of(on.pack, room, data);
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
        return refuse(tr("room.room_not_marked_improved_version", {room.name}));
    auto now = beside(on.pack, room.path + ".new");
    if (!now)
        return std::unexpected(now.error());
    if (!*now)
        return refuse(tr("room.there_no_new_have_looked", {room.path}));
    auto marked = json_set(room.text, "base_print", rooms::version_of(**now));
    if (!marked)
        return std::unexpected(marked.error());
    return hold_room(on, command,
                     {{room.path, std::move(*marked)}, {room.path + ".base", std::move(**now)}});
}

/// Merges what the generator makes now into a person's own version, thing by thing.
result merge_new(studio_session& on, const std::string& command, const room_view& room) {
    if (!room.set.contains("improved_from"))
        return refuse(tr("room.room_not_marked_improved_version_there", {room.name}));
    auto now = beside(on.pack, room.path + ".new");
    auto base = beside(on.pack, room.path + ".base");
    if (!now)
        return std::unexpected(now.error());
    if (!base)
        return std::unexpected(base.error());
    if (!*now)
        return refuse(tr("room.there_no_new_merge_generator", {room.path}));
    if (!*base || rooms::version_of(**base) != room.set.value("base_print", std::string()))
        return refuse(tr("room.nothing_merged_because_version_you", {room.path}));
    if (rooms::version_of(**now) == rooms::version_of(**base))
        return refuse(tr("room.there_nothing_merge_what_generator"));
    const auto was = parse_json(**base), made = parse_json(**now);
    if (!was || !made)
        return refuse(
            tr("room.nothing_merged_because_not_json", {room.path, (was ? ".new" : ".base")}));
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
        more["note"] = tr("room.things_moved_may_need_rooms");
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
        more["note"] = tr("room.set_file_copied_what_does", {room.scripts.hand});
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
        return refuse(tr("room.pack_has_no_picture_give", {picture}));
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
            return refuse(tr("room.changed_commands_room_set_thing", {key}));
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
    what.no_particles = !args.value("particles", true);
    // (Drawn without a graphics card, the game leaves particles out unless it is asked for them.)
    if (!what.no_particles && !room.set.value("emitters", json::array()).empty())
        what.lights = "medium";
    if (!what.entry.empty() && !rooms::room_name(what.entry))
        return refuse(tr("room.entrys_name_has_lower_case"));
    const std::string id = text_arg(args, "id");
    if (!id.empty()) {
        const json one = thing(room, id);
        if (one.is_null())
            return core::fail(core::errc::not_found, tr("room.room_has_nothing_named", {id}));
        const auto [x, y] = middle_of(one);
        what.clicks = std::to_string(x) + "," + std::to_string(y);
    }
    const std::int64_t tick = args.value("tick", std::int64_t{id.empty() ? 1 : 420});
    if (tick < 0 || tick > 360000)
        return refuse(tr("room.tick_must_whole_number_from"));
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
    if (name == "room.offers")
        return offers(on.pack, *room);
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
    const argument room{"room", type::text, true, tr("room.rooms_name")};
    const argument id{"id", type::text, true, tr("room.things_name")};
    const argument entry{"entry", type::flag, false, tr("room.true_entry")};
    all.insert(
        all.end(),
        {{"room.info", false, tr("room.room_set_things_what_they"), {room}, run_room},
         {"room.offers", false, tr("room.what_scripts_offer_steps"), {room}, run_room},
         {"room.set_thing",
          true,
          tr("room.changes_adds_object_actor_has"),
          {room, id, {"values", type::object, true, tr("room.keys_set_set_file_has")}, entry},
          run_room},
         {"room.remove_thing",
          true,
          tr("room.takes_object_actor_entry_away"),
          {room, id, entry},
          run_room},
         {"room.set",
          true,
          tr("room.sets_rooms_own_values_outline"),
          {room, {"values", type::object, true, tr("room.keys_set_file_null_takes")}},
          run_room},
         {"room.click",
          true,
          tr("room.what_click_on_thing_does"),
          {room, id, {"steps", type::list, false, tr("room.do_say_text_words")}},
          run_room},
         {"room.triggers",
          true,
          tr("room.what_happens_itself_room_sets"),
          {room, {"triggers", type::list, false, tr("room.when_enter_steps")}},
          run_room},
         {"room.take_over", true, tr("room.makes_generated_room_yours_change"), {room}, run_room},
         {"room.seen_new", true, tr("room.says_you_have_looked_what"), {room}, run_room},
         {"room.merge", true, tr("room.takes_into_improved_room_what"), {room}, run_room},
         {"room.copy",
          true,
          tr("room.copies_room_new_room_studio"),
          {room, {"to", type::text, true, tr("room.new_rooms_name")}},
          run_room},
         {"room.new",
          true,
          tr("room.new_room_on_picture"),
          {room, {"backdrop", type::text, true, tr("room.picture_pictures_without_png")}},
          run_room},
         {"room.try",
          false,
          tr("room.picture_room_after_click_on"),
          {room,
           {"out", type::text, true, tr("room.png_file")},
           {"id", type::text, false, tr("room.thing_clicked_none_room_entered")},
           {"entry", type::text, false, tr("room.entry_entered")},
           {"tick", type::whole, false, tr("room.tick_picture")},
           {"particles", type::flag, false, tr("room.false_room_without_what_emitters")}},
          run_room}});
}

} // namespace starspeed::studio
