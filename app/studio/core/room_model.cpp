#include "studio/core/room_model.h"

#include "games/common/screens/sprite_draw.h"
#include "games/wide/room/room_base.h"
#include "games/wide/room/room_director.h"
#include "studio/core/held_game.h"
#include "studio/core/json_edit.h"
#include "studio/core/strings.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>
#include <vector>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

constexpr std::string_view data_line = "-- data: ";

/// `text` as a Lua string.
std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (byte < 32 || byte == 127) {
            char code[8];
            std::snprintf(code, sizeof code, "\\%03u", byte);
            out += code;
        } else {
            out += c;
        }
    }
    return out + "\"";
}

/// A value of JSON as a Lua value on one line.
///
/// (Here and in the steps below, `dump()` writes numbers and true and false only, which read the
/// same in Lua: texts go through `quoted`, and the commands judge the kinds before a script is
/// written.)
std::string lua_value(const json& value) {
    if (value.is_string())
        return quoted(value.get<std::string>());
    if (value.is_array()) {
        std::string out = "{ ";
        for (std::size_t i = 0; i < value.size(); ++i)
            out += (i ? ", " : "") + lua_value(value[i]);
        return out + " }";
    }
    if (value.is_object()) {
        std::string out = "{ ";
        bool first = true;
        for (const auto& [key, held] : value.items()) {
            out += (first ? "" : ", ") + std::string("[") + quoted(key) + "] = " + lua_value(held);
            first = false;
        }
        return out + " }";
    }
    return value.is_null() ? std::string("nil") : value.dump();
}

struct writer {
    const std::vector<std::string>& actors;
    bool player;
    std::string out;
    /// The talks the steps have: who says each one's words, whose conversation it is (a species'
    /// number, or a name), and its name in the script.
    struct named_talk {
        std::string with;
        json whose;
        std::string name;
        bool says_by = false; ///< the call says who it is with, as its registration does not
    };
    std::vector<named_talk> talks;

    static json whose_talk(const json& one) {
        return one.contains("talk") ? one["talk"] : json(one.value("species", 0));
    }
    const named_talk* talk_of(const json& one, const std::string& thing) const {
        const auto found = std::ranges::find_if(talks, [&](const named_talk& t) {
            return t.with == talk_with(one, thing) && t.whose == whose_talk(one);
        });
        return found == talks.end() ? nullptr : &*found;
    }
    /// Gives each of the talks a name: the speaker's, and for another talk with the same speaker
    /// one that no thing that talks has.
    void name_talks() {
        std::set<std::string> taken;
        for (const auto& one : talks)
            taken.insert(one.with);
        std::set<std::string> met;
        int number = 2;
        for (auto& one : talks) {
            one.name = one.with;
            if (met.insert(one.with).second)
                continue;
            do
                one.name = "talk_" + std::to_string(number++);
            while (!taken.insert(one.name).second);
        }
    }

    void line(int depth, const std::string& words) {
        out += std::string(static_cast<std::size_t>(depth) * 2, ' ') + words + "\n";
    }

    /// The handle of the thing `id`; `thing` is the one clicked.
    std::string handle(const std::string& id, const std::string& thing) const {
        if (id == "pilot" && !std::ranges::count(actors, id) && player)
            return "r.player()";
        if ((id.empty() || id == "thing") && !thing.empty())
            return handle(thing, "");
        const bool actor = std::ranges::count(actors, id) > 0;
        return std::string(actor ? "r.actor(" : "r.object(") + quoted(id) + ")";
    }

    /// Where the words of a step are said from: the place it gives, or who says them.
    std::string from_whom(const json& one, const std::string& thing) const {
        if (one.contains("at"))
            return "at = " + lua_value(one["at"]);
        const auto by = one.value("by", std::string(player ? "pilot" : "thing"));
        return "by = " + handle(by.empty() ? std::string(player ? "pilot" : "thing") : by, thing);
    }

    /// A call that goes to a room, by an entry where the step names one.
    static std::string room_asked(const json& one) {
        return "(" + quoted(one.value("room", std::string())) +
               (one.contains("entry")
                    ? ", { entry = " + quoted(one.value("entry", std::string())) + " }"
                    : std::string()) +
               ")";
    }

    std::string condition(const json& when) const {
        const auto name = when.value("var", std::string());
        const std::string held = name.find('.') == std::string::npos ? "r.var(" + quoted(name) + ")"
                                                                     : "var(" + quoted(name) + ")";
        for (const auto& [key, op] : {std::pair{"is", "=="}, std::pair{"not", "~="},
                                      std::pair{"at_least", ">="}, std::pair{"below", "<"}})
            if (when.contains(key))
                return held + " " + op + " " + when[key].dump();
        return held + " ~= 0";
    }

    /// The step's calls. `blocks`: the thread may wait for words and answers.
    void step(int depth, const json& one, const std::string& thing, bool blocks) {
        const auto what = one.value("do", std::string());
        if (one.contains("if") && one["if"].is_object()) {
            line(depth, "if " + condition(one["if"]) + " then");
            json without = one;
            without.erase("if");
            step(depth + 1, without, thing, blocks);
            line(depth, "end");
            return;
        }
        const auto text = [&](const char* key) { return one.value(key, std::string()); };
        const auto of = [&] { return handle(text("of"), thing); };
        const auto who = [&] {
            const auto id = text("who");
            return handle(id.empty() ? std::string("pilot") : id, thing);
        };
        if (what == "say") {
            line(depth,
                 std::string(blocks ? "r.say" : "r.say_background") + "({ " +
                     from_whom(one, thing) + ", text = " + quoted(text("text")) +
                     (one.contains("box") ? ", box = " + lua_value(one["box"]) : std::string()) +
                     " })");
        } else if (what == "choice") {
            line(depth, "r.set_var(" + quoted(text("var")) + ", r.choice({ " +
                            from_whom(one, thing) + ", words = " + quoted(text("text")) +
                            ", answers = " + lua_value(one["answers"]) +
                            ", default = " + std::to_string(one.value("default", 1)) + " }))");
        } else if (what == "caption") {
            const auto words = text("text");
            line(
                depth,
                "r.caption({ text = " + quoted(words) + ", x = " + one["at"][0].dump() +
                    ", y = " + one["at"][1].dump() +
                    (one.contains("align") ? ", align = " + quoted(text("align")) : std::string()) +
                    ", ticks = " +
                    std::to_string(one.value("ticks", games::room::speaking_ticks(
                                                          games::screens::spoken_letters(words)))) +
                    " })");
        } else if (what == "action") {
            line(depth, "r.action(" + quoted(text("action")) + ")");
        } else if (what == "face") {
            line(depth, who() + ":face(" + quoted(text("facing")) + ")");
        } else if (what == "walk") {
            line(depth,
                 who() + ":walk_to(" + one["to"][0].dump() + ", " + one["to"][1].dump() + ")");
        } else if (what == "state") {
            line(depth, of() + ":set_state(" + quoted(text("state")) + ")");
        } else if (what == "play") {
            line(depth, of() + ":play(" + quoted(text("tag")) + ")");
            if (one.value("wait", false))
                line(depth, of() + ":wait_tag()");
        } else if (what == "show" || what == "hide") {
            line(depth, of() + ":" + what + "()");
        } else if (what == "sound") {
            line(depth, "r.sound(" + quoted(text("cue")) + ")");
        } else if (what == "wait") {
            line(depth, "r.wait(" + one["ticks"].dump() + ")");
        } else if (what == "set") {
            line(depth, "r.set_var(" + quoted(text("var")) + ", " + one["to"].dump() + ")");
        } else if (what == "go") {
            line(depth, "r.go_to" + room_asked(one));
        } else if (what == "visit") {
            line(depth, "r.visit" + room_asked(one));
        } else if (what == "leave") {
            line(depth, "r.leave()");
        } else if (what == "talk") {
            const auto* const talk = talk_of(one, thing);
            line(depth, "r.talk(" + quoted(talk ? talk->name : text("with")) +
                            (talk && talk->says_by ? ", { by = " + quoted(talk->with) + " }" : "") +
                            ")");
        }
    }
};

/// Whether `text` registers the room `name` (`room("name"`, not `room_add(` and the like).
bool registers(const std::string& text, const std::string& name) {
    constexpr std::string_view call = "room(";
    for (auto at = text.find(call); at != std::string::npos; at = text.find(call, at + 1)) {
        if (at > 0 &&
            (std::isalnum(static_cast<unsigned char>(text[at - 1])) || text[at - 1] == '_'))
            continue;
        const auto line = text.rfind('\n', at);
        const auto from = line == std::string::npos ? 0 : line + 1;
        if (text.substr(from, at - from).find("--") != std::string::npos)
            continue;
        auto open = at + call.size();
        while (open < text.size() && std::isspace(static_cast<unsigned char>(text[open])))
            ++open;
        if (open + name.size() + 1 < text.size() && (text[open] == '"' || text[open] == '\'') &&
            text.compare(open + 1, name.size(), name) == 0 &&
            text[open + name.size() + 1] == text[open])
            return true;
    }
    return false;
}

/// Whether `text` has the word `name`, with no letter, digit or `_` beside it.
bool has_word(const std::string& text, const std::string& name) {
    const auto part_of_word = [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
    };
    for (auto at = text.find(name); at != std::string::npos; at = text.find(name, at + 1)) {
        const auto end = at + name.size();
        if ((at == 0 || !part_of_word(text[at - 1])) &&
            (end == text.size() || !part_of_word(text[end])))
            return true;
    }
    return false;
}

/// Puts the scripts of `written` (path, text) that answer for the room `name`, which a function
/// registers, into `out`: those that name it, the one that most looks to register it first.
void find_hands(const std::vector<std::pair<std::string, std::string>>& written,
                const std::string& name, room_scripts_of& out) {
    int best = -1;
    for (const auto& [path, text] : written) {
        if (!has_word(text, name))
            continue;
        out.hands.push_back(path);
        const bool quoted = text.find("\"" + name + "\"") != std::string::npos ||
                            text.find("'" + name + "'") != std::string::npos;
        const int fits = (quoted ? 2 : 0) + (has_word(text, "room") ? 1 : 0);
        if (fits > best) {
            best = fits;
            out.hand = path;
        }
    }
    // (A name the script puts together is in none of them.)
    if (out.hands.empty())
        for (const auto& [path, text] : written)
            if (has_word(text, "room"))
                out.hands.push_back(path);
    if (out.hand.empty() && !out.hands.empty())
        out.hand = out.hands.front();
}

} // namespace

std::string room_script_path(const std::string& name) {
    return "scripts/studio/room_" + name + ".lua";
}

std::optional<std::string> room_made_by(const project& pack, const std::string& path,
                                        std::string_view text) {
    const auto set = parse_json(text);
    if (set && set->is_object()) {
        if (set->contains("improved_from") || games::room::changed_since_made(text))
            return std::nullopt;
        if (set->contains("made_by") && (*set)["made_by"].is_string())
            return (*set)["made_by"].get<std::string>();
    }
    constexpr std::string_view ending = ".json";
    if (!path.ends_with(ending))
        return std::nullopt;
    const std::string map = path.substr(0, path.size() - ending.size()) + ".tmj";
    const auto there = pack.read(map);
    if (there && *there)
        return map;
    return std::nullopt;
}

std::string why_not_the_studios(const std::string& path, const std::string& made_by) {
    const bool tiled = made_by.ends_with(".tmj");
    return tr("room_model.studio_did_not_change_because",
              {path, (tiled ? tr("room_model.from_tiled_map") : tr("room_model.by")), made_by,
               (tiled ? tr("room_model.change_tiled_import_again")
                      : tr("room_model.change_generator_run_again"))});
}

core::result<room_scripts_of> scripts_of_room(const project& pack, const std::string& name) {
    room_scripts_of out;
    out.data = json::object();
    const std::string own = room_script_path(name);
    std::vector<std::pair<std::string, std::string>> written; // (by a person)
    for (const auto& path : pack.files()) {
        if (!path.ends_with(".lua"))
            continue;
        const auto text = pack.read(path);
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            continue;
        if (path == own) {
            out.studio = owner_of(**text);
            if (*out.studio != script_owner::studio)
                continue;
            // (The line after the one that says the studio wrote the file.)
            const auto first = (*text)->find('\n');
            const auto unreadable = [&]() {
                return core::fail(core::errc::bad_format,
                                  tr("room_model.studio_cannot_read_rooms_script", {own, name}));
            };
            if (first == std::string::npos ||
                !std::string_view(**text).substr(first + 1).starts_with(data_line))
                return unreadable();
            const auto from = first + 1 + data_line.size();
            const auto end = (*text)->find_first_of("\r\n", from);
            auto data = parse_json(std::string_view(**text).substr(
                from, end == std::string::npos ? std::string::npos : end - from));
            if (!data || !data->is_object())
                return unreadable();
            out.data = std::move(*data);
        } else if (out.hand.empty() && registers(**text, name)) {
            out.hand = path;
            out.hands = {path};
        } else if (!path.starts_with("scripts/studio/")) {
            written.emplace_back(path, **text);
        }
    }
    // (A function may be given the name and register the room, which only the game can tell.)
    if (out.hand.empty() && std::ranges::any_of(written, [](const auto& one) {
            return has_word(one.second, "room");
        })) {
        const auto registered = rooms_registered(pack);
        if (!registered)
            out.unsure = registered.error().message;
        else if (std::ranges::count(*registered, name))
            find_hands(written, name, out);
    }
    return out;
}

std::string talk_with(const json& step, const std::string& clicked) {
    const auto with = step.value("with", std::string());
    return with == "thing" && !clicked.empty() ? clicked : with;
}

const offered_talk* talk_offered(const std::vector<offered_talk>& talks, const json& step,
                                 const std::string& with) {
    const offered_talk* found = nullptr;
    for (const auto& one : talks) {
        const bool same = step.contains("talk")
                              ? one.talk == step.value("talk", std::string())
                              : one.talk.empty() && one.species == step.value("species", 0);
        if (same && (!found || (one.by == with && found->by != with)))
            found = &one;
    }
    return found;
}

void take_answer_out(json& steps, std::size_t at, std::size_t answer) {
    json& choice = steps[at];
    choice["answers"].erase(answer);
    const auto gone = static_cast<std::int64_t>(answer) + 1; // (as the variable counts them)
    // (The answer chosen first is still the same one, or the one before where it was taken out.)
    if (const auto first = choice.value("default", std::int64_t{1}); first >= gone && first > 1)
        choice["default"] = first - 1;
    const auto var = choice.value("var", std::string());
    for (std::size_t i = at + 1; i < steps.size(); ++i) {
        json& step = steps[i];
        if (step.contains("if") && step["if"].value("var", std::string()) == var)
            for (const char* const op : {"is", "not", "at_least", "below"}) {
                if (!step["if"].contains(op))
                    continue;
                const auto number = step["if"][op].get<std::int64_t>();
                const bool one = op == std::string_view("is") || op == std::string_view("not");
                if (number > gone)
                    step["if"][op] = number - 1;
                else if (number == gone && one)
                    step["if"][op] = 0;
            }
        const auto what = step.value("do", std::string());
        if ((what == "choice" || what == "set") && !step.contains("if") &&
            step.value("var", std::string()) == var)
            return;
    }
}

std::string room_script(const std::string& name, const json& data, bool added,
                        const std::vector<std::string>& actors, bool player,
                        const std::vector<offered_talk>& offered) {
    writer w{actors, player, {}, {}};
    w.out = std::string(data_line) + one_line(data) + "\n";
    w.line(0, "local ss = starspeed");

    const auto objects = data.value("objects", json::array());
    const auto clicks = data.value("clicks", json::object());
    const auto triggers = data.value("triggers", json::array());

    // the steps' needs: the game's variables, and the talks
    bool variables = false;
    const auto look = [&](const json& steps, const std::string& thing) {
        for (const auto& one : steps) {
            if (one.contains("if") &&
                one["if"].value("var", std::string()).find('.') != std::string::npos)
                variables = true;
            if (one.value("do", std::string()) == "talk" && !w.talk_of(one, thing))
                w.talks.push_back({talk_with(one, thing), writer::whose_talk(one), {}});
        }
    };
    for (const auto& [id, steps] : clicks.items())
        look(steps, id);
    for (const auto& one : triggers)
        look(one.value("steps", json::array()), "");
    w.name_talks();
    if (added)
        for (auto& one : w.talks) {
            const json step{{one.whose.is_string() ? "talk" : "species", one.whose}};
            if (const auto* const theirs = talk_offered(offered, step, one.with)) {
                one.name = theirs->name;
                one.says_by = theirs->by != one.with;
            }
        }
    if (variables) {
        w.line(0, "local function var(name)");
        w.line(1, "return ss.game.playing() and ss.vars.get(name) or 0");
        w.line(0, "end");
    }
    w.line(0, "");

    std::string options;
    if (!added) {
        const auto option = [&](const std::string& one) {
            options += (options.empty() ? "" : ", ") + one;
        };
        for (const char* key : {"music", "music_after", "leave"})
            if (data.contains(key))
                option(std::string(key) + " = " + lua_value(data[key]));
        if (!w.talks.empty()) {
            std::string held;
            for (const auto& [with, whose, name, says_by] : w.talks)
                held += (held.empty() ? "" : ", ") + std::string("[") + quoted(name) +
                        "] = { by = " + quoted(with) +
                        (whose.is_string() ? ", talk = " + quoted(whose.get<std::string>())
                                           : ", species = " + whose.dump()) +
                        " }";
            option("talks = { " + held + " }");
        }
    }
    w.line(0, std::string(added ? "ss.room_add(" : "ss.room(") + quoted(name) + ", " +
                  (options.empty() ? std::string() : "{ " + options + " }, ") + "function(r)");

    for (const auto& one : objects)
        w.line(1, "r.object(" + lua_value(one) + ")");

    for (const auto& [id, steps] : clicks.items()) {
        if (steps.empty())
            continue;
        w.line(1, w.handle(id, "") + ".on_click = function()");
        for (const auto& one : steps)
            w.step(2, one, id, true);
        w.line(1, "end");
    }

    // (What happens by itself comes last: it may wait.)
    for (const auto& one : triggers) {
        if (one.value("when", std::string()) != "every")
            continue;
        w.line(1, "r.thread(function()");
        w.line(2, "while true do");
        w.line(3, "r.wait(" + std::to_string(one.value("ticks", 700)) + ")");
        for (const auto& step : one.value("steps", json::array()))
            w.step(3, step, "", false);
        w.line(2, "end");
        w.line(1, "end)");
    }
    // (What happens at the first entry is asked before any of it marks the entry as seen, so
    // that two triggers of one entry both happen.)
    std::vector<std::string> asked;
    for (const auto& one : triggers) {
        if (one.value("when", std::string()) != "enter" || !one.value("first", false))
            continue;
        const std::string seen = "seen_" + one.value("entry", std::string("any"));
        if (std::ranges::count(asked, seen))
            continue;
        asked.push_back(seen);
        w.line(1, "local un" + seen + " = not r.loaded() and r.var(" + quoted(seen) + ") == 0");
    }
    for (const auto& one : triggers) {
        if (one.value("when", std::string()) != "enter")
            continue;
        std::string when = "not r.loaded()";
        if (one.contains("entry"))
            when += " and r.entry() == " + quoted(one.value("entry", std::string()));
        const bool first = one.value("first", false);
        const std::string seen = "seen_" + one.value("entry", std::string("any"));
        if (first)
            when += " and un" + seen;
        w.line(1, "if " + when + " then");
        if (first)
            w.line(2, "r.set_var(" + quoted(seen) + ", 1)");
        for (const auto& step : one.value("steps", json::array()))
            w.step(2, step, "", true);
        w.line(1, "end");
    }
    w.line(0, "end)");
    return owned_script(w.out);
}

bool on_floor(const json& set, double x, double y) {
    const auto areas = set.find("walkable");
    if (areas == set.end() || !areas->is_array())
        return true;
    const auto inside = [&](const json& ring) {
        bool in = false;
        for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
            const double ax = ring[i][0].get<double>(), ay = ring[i][1].get<double>();
            const double bx = ring[j][0].get<double>(), by = ring[j][1].get<double>();
            // (A place on an edge is on the floor.)
            const double cross = (bx - ax) * (y - ay) - (by - ay) * (x - ax);
            if (cross == 0 && x >= std::min(ax, bx) && x <= std::max(ax, bx) &&
                y >= std::min(ay, by) && y <= std::max(ay, by))
                return true;
            if ((ay > y) != (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax)
                in = !in;
        }
        return in;
    };
    for (const auto& area : *areas) {
        if (!inside(area.value("outline", json::array())))
            continue;
        const auto holes = area.value("holes", json::array());
        if (std::ranges::none_of(holes, inside))
            return true;
    }
    return false;
}

} // namespace starspeed::studio
