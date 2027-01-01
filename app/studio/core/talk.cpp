#include "studio/core/talk.h"

#include "games/builtin_modules.h"
#include "games/common/dialog/dialog.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/pack_manifest.h"
#include "games/wide/room/live_speaker.h"
#include "games/wide/supply/dialogue_json.h"
#include "games/wide/supply/sprite_json.h"
#include "render/raster.h"
#include "studio/core/json_edit.h"
#include "studio/core/looks.h"
#include "studio/core/strings.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cstdint>
#include <set>
#include <utility>

namespace starspeed::studio::talk {

namespace dialog = games::dialog;

namespace {

/// The longest line the studio writes into a file before it breaks a value over several.
constexpr std::size_t widest_line = 100;
/// The words of a node are broken at this many letters where the node had no longer line.
constexpr std::size_t usual_line = 48;
/// More captions than this for one thing said are told of.
constexpr std::size_t many_captions = 3;
/// The most steps one playing takes.
constexpr std::size_t most_picks = 200;

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

std::unexpected<core::error> missing(std::string why) {
    return core::fail(core::errc::not_found, std::move(why));
}

core::result<std::string> text_of(const project& pack, const std::string& path) {
    auto text = pack.read(path);
    if (!text)
        return std::unexpected(text.error());
    if (!*text)
        return missing(tr("talk.pack_has_no_file_named", {path}));
    return std::move(**text);
}

/// Whether `value` is a list of conversations: each of a species, or of a name of its own.
bool is_index(const json& value) {
    return value.is_array() && std::ranges::any_of(value, [](const json& one) {
               return one.is_object() && one.contains("graph") &&
                      (one.contains("species") || one.contains("name"));
           });
}

std::string string_of(const json& in, const char* key) {
    const auto found = in.find(key);
    return found != in.end() && found->is_string() ? found->get<std::string>() : std::string();
}

int whole_of(const json& in, const char* key, int otherwise) {
    const auto found = in.find(key);
    return found != in.end() && found->is_number_integer() ? found->get<int>() : otherwise;
}

// ---- writing a value into a text ---------------------------------------------------------------

/// `value` as it is written at a line indented by `indent`: on one line where it fits.
std::string laid_out(const json& value, const std::string& indent, std::size_t taken) {
    std::string line = one_line(value);
    if (indent.size() + taken + line.size() <= widest_line ||
        !(value.is_object() || value.is_array()) || value.empty())
        return line;
    const std::string inner = indent + "  ";
    std::string out = value.is_object() ? "{" : "[";
    bool first = true;
    for (const auto& [key, held] : value.items()) {
        const std::string name = value.is_object() ? json(key).dump() + ": " : std::string();
        out += (first ? "\n" : ",\n") + inner + name + laid_out(held, inner, name.size());
        first = false;
    }
    return out + "\n" + indent + (value.is_object() ? "}" : "]");
}

/// Makes the value at `at` of `text` be `value` (null takes it away), leaving the rest as it was.
core::result<void> put(std::string& text, const std::string& at, const json& value) {
    if (value.is_null()) {
        if (!json_at(text, at))
            return {};
        auto made = json_remove(text, at);
        if (!made)
            return std::unexpected(made.error());
        text = std::move(*made);
        return {};
    }
    if (const auto now = json_at(text, at); now && *now == value)
        return {};
    const json marker = "\x01studio value\x01";
    auto made = json_set(text, at, marker);
    if (!made)
        return std::unexpected(made.error());
    const std::string written = one_line(marker);
    const auto where = made->find(written);
    const auto line = made->rfind('\n', where);
    const auto from = line == std::string::npos ? 0 : line + 1;
    auto indent_end = from;
    while (indent_end < where && ((*made)[indent_end] == ' ' || (*made)[indent_end] == '\t'))
        ++indent_end;
    const std::string indent = made->substr(from, indent_end - from);
    made->replace(where, written.size(), laid_out(value, indent, where - indent_end));
    text = std::move(*made);
    return {};
}

// ---- words -------------------------------------------------------------------------------------

/// Refused where `text` has a character the game cannot show.
core::result<void> showable(const std::string& text) {
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if ((c >= 32 && c <= 126) || c == '\n')
            continue;
        std::size_t end = i + 1;
        while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
            ++end;
        return refuse(tr("talk.words_have_character_game_cannot", {text.substr(i, end - i)}));
    }
    return {};
}

std::vector<std::string> broken(const std::string& text, std::size_t width) {
    std::vector<std::string> lines;
    std::string line, word;
    const auto take = [&] {
        if (word.empty())
            return;
        if (!line.empty() && line.size() + 1 + word.size() > width) {
            lines.push_back(line);
            line.clear();
        }
        line += (line.empty() ? "" : " ") + word;
        word.clear();
    };
    for (const char c : text) {
        if (c != ' ' && c != '\n') {
            word += c;
            continue;
        }
        take();
        if (c == '\n') {
            lines.push_back(line);
            line.clear();
        }
    }
    take();
    if (!line.empty() || lines.empty())
        lines.push_back(line);
    return lines;
}

/// A node's words: its lines with "\n" between.
std::string prose_of(const json& node) {
    const auto said = node.find("prose");
    if (said == node.end())
        return {};
    if (said->is_string()) {
        auto text = said->get<std::string>();
        std::replace(text.begin(), text.end(), '\r', '\n');
        return text;
    }
    std::string out;
    for (const auto& line : *said)
        if (line.is_string())
            out += (out.empty() ? "" : "\n") + line.get<std::string>();
    return out;
}

/// The same as one paragraph, as the captions read it.
std::string flowing(std::string text) {
    std::replace(text.begin(), text.end(), '\n', ' ');
    return text;
}

/// `text` as a node's `prose`: broken at the length of the lines it replaces, unless it comes
/// broken already.
json prose_for(const std::string& text, const std::string& was) {
    std::size_t width = usual_line, from = 0;
    while (from <= was.size()) {
        auto to = was.find('\n', from);
        if (to == std::string::npos)
            to = was.size();
        width = std::max(width, to - from);
        from = to + 1;
    }
    std::vector<std::string> lines;
    if (text.find('\n') != std::string::npos) {
        for (std::size_t at = 0; at <= text.size();) {
            auto to = text.find('\n', at);
            if (to == std::string::npos)
                to = text.size();
            lines.push_back(text.substr(at, to - at));
            at = to + 1;
        }
    } else {
        lines = broken(text, width);
    }
    return lines;
}

/// The reply a node's `left` or `right` entry names: its number, or nothing.
std::optional<std::size_t> label_number(const json& named, const json& labels) {
    if (named.is_number_integer()) {
        const auto k = named.get<std::int64_t>();
        if (k >= 0 && k < static_cast<std::int64_t>(labels.size()))
            return static_cast<std::size_t>(k);
        return std::nullopt;
    }
    for (std::size_t i = 0; i < labels.size(); ++i)
        if (labels[i] == named)
            return i;
    return std::nullopt;
}

/// The text of the pool a list line's `text` numbers: the replies first, then each node's words.
std::string pool_text(const json& words, std::int64_t number) {
    const json& labels = words.at("labels");
    if (number >= 0 && number < static_cast<std::int64_t>(labels.size()))
        return labels[static_cast<std::size_t>(number)].get<std::string>();
    const auto node = number - static_cast<std::int64_t>(labels.size());
    const json& nodes = words.at("nodes");
    if (node >= 0 && node < static_cast<std::int64_t>(nodes.size()))
        return flowing(prose_of(nodes[static_cast<std::size_t>(node)]));
    return {};
}

json side_of(const json& node, const char* side) {
    const auto found = node.find(side);
    return found != node.end() && found->is_array() ? *found : json::array();
}

// ---- the graph ---------------------------------------------------------------------------------

const json* state_of(const json& graph, const std::string& name) {
    const auto states = graph.find("states");
    if (states == graph.end() || !states->contains(name))
        return nullptr;
    return &states->at(name);
}

/// The words node a state shows, or -1.
std::int64_t node_of(const conversation& talk, const json& state) {
    const int node = whole_of(state, "node", -1);
    return node >= 0 && node < static_cast<int>(talk.words.at("nodes").size()) ? node : -1;
}

/// One thing the player can answer in a state.
struct answer {
    bool line = true;        ///< on the left (the list, or the node's own choices)
    bool listed = false;     ///< a line of the state's own list
    std::size_t place = 0;   ///< in the list, or on its side of the node
    std::size_t choice = 0;  ///< in the state's `choices`
    bool has_choice = false; ///< the state says what taking it does
    std::string text;
    std::string from;           ///< the script's function that gives the answers that stand here
    json does = json::object(); ///< `target`, `actions`, `effects`, `when`
};

/// The answers of a state: the lines, then the buttons.
std::vector<answer> answers_of(const conversation& talk, const json& state) {
    std::vector<answer> out;
    const auto node = node_of(talk, state);
    if (node < 0)
        return out;
    const json& held = talk.words.at("nodes")[static_cast<std::size_t>(node)];
    const json& labels = talk.words.at("labels");
    const json choices = side_of(state, "choices");
    const bool listed = state.contains("list");
    const auto reply = [&](const json& named) {
        const auto k = label_number(named, labels);
        return k ? labels[*k].get<std::string>() : std::string();
    };
    const auto with_choice = [&](answer made) {
        made.has_choice = made.choice < choices.size();
        if (made.has_choice)
            made.does = choices[made.choice];
        out.push_back(std::move(made));
    };
    std::size_t left = 0;
    if (listed) {
        const json& list = state.at("list");
        for (std::size_t i = 0; i < list.size(); ++i)
            out.push_back({true, true, i, 0, true,
                           pool_text(talk.words, whole_of(list[i], "text", -1)),
                           string_of(list[i], "from"), list[i]});
    } else {
        const json named = side_of(held, "left");
        left = named.size();
        for (std::size_t i = 0; i < named.size(); ++i)
            with_choice({true, false, i, i, false, reply(named[i]), {}});
    }
    const json buttons = side_of(held, "right");
    for (std::size_t i = 0; i < buttons.size(); ++i)
        with_choice({false, false, i, left + i, false, reply(buttons[i]), {}});
    return out;
}

/// The states a state may lead to, `$end` and `$previous` among them.
std::vector<std::string> targets_of(const json& state) {
    std::vector<std::string> out;
    for (const char* list : {"switch", "list", "choices"})
        for (const auto& one : side_of(state, list))
            out.push_back(string_of(one, "target"));
    if (const auto then = string_of(state, "continue"); !then.empty())
        out.push_back(then);
    return out;
}

bool names_a_state(const std::string& target) {
    return !target.empty() && target.front() != '$';
}

std::vector<std::string> states_naming(const conversation& talk, const std::string& name) {
    std::vector<std::string> out;
    for (const auto& [id, state] : talk.graph.at("states").items()) {
        const auto targets = targets_of(state);
        if (std::ranges::find(targets, name) != targets.end())
            out.push_back(id);
    }
    return out;
}

std::vector<std::string> states_saying(const conversation& talk, std::int64_t node) {
    std::vector<std::string> out;
    for (const auto& [id, state] : talk.graph.at("states").items())
        if (whole_of(state, "node", -1) == node)
            out.push_back(id);
    return out;
}

std::string joined(const std::vector<std::string>& names) {
    std::string out;
    for (std::size_t i = 0; i < names.size(); ++i)
        out += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
    return out;
}

core::result<const json*> need_state(const conversation& talk, const std::string& name) {
    if (const auto* const state = state_of(talk.graph, name))
        return state;
    return missing(tr("talk.conversation_has_no_state_named", {talk.at.name, name}));
}

bool state_name(const std::string& name) {
    return !name.empty() && name.size() <= 40 && name.front() != '$' && name.front() != '_' &&
           std::ranges::all_of(name, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
           });
}

core::result<void> good_target(const conversation& talk, const std::string& target,
                               const std::string& also = {}) {
    if (target.empty() || target == "$end" || target == "$previous" || target == also ||
        state_of(talk.graph, target))
        return {};
    return refuse(tr("talk.there_no_state_named_lead", {target}));
}

// ---- making a change ---------------------------------------------------------------------------

/// A change under way: the two texts, and the conversation read again from them.
struct work {
    conversation talk;

    core::result<void> graph(const std::string& at, const json& value) {
        if (auto ok = put(talk.graph_text, at, value); !ok)
            return ok;
        return read(talk.graph_text, talk.graph);
    }
    core::result<void> words(const std::string& at, const json& value) {
        if (auto ok = put(talk.words_text, at, value); !ok)
            return ok;
        return read(talk.words_text, talk.words);
    }
    static core::result<void> read(const std::string& text, json& into) {
        auto value = parse_json(text);
        if (!value)
            return std::unexpected(value.error());
        into = std::move(*value);
        return {};
    }

    /// The number of the reply `text`, which is added to the pool where it is not there. A list
    /// line that numbers a node's words is moved on with it.
    core::result<std::int64_t> reply(const std::string& text) {
        if (auto ok = showable(text); !ok)
            return std::unexpected(ok.error());
        if (text.empty() || text.find('\n') != std::string::npos)
            return refuse(tr("talk.reply_one_line_words_cannot"));
        const json& labels = talk.words.at("labels");
        for (std::size_t i = 0; i < labels.size(); ++i)
            if (labels[i] == text)
                return static_cast<std::int64_t>(i);
        const auto number = static_cast<std::int64_t>(labels.size());
        const json states = talk.graph.at("states");
        for (const auto& [id, state] : states.items()) {
            const json list = side_of(state, "list");
            for (std::size_t i = 0; i < list.size(); ++i)
                if (const auto at = list[i].value("text", std::int64_t{-1}); at >= number)
                    if (auto ok =
                            graph("states/" + id + "/list/" + std::to_string(i) + "/text", at + 1);
                        !ok)
                        return std::unexpected(ok.error());
        }
        if (auto ok = words("labels/-", text); !ok)
            return std::unexpected(ok.error());
        return number;
    }

    core::result<edited> done(json note = json::object()) {
        if (const auto why = unreadable(talk.at.graph_file, talk.graph_text))
            return refuse(tr("talk.change_not_made_because_game", {*why}));
        if (const auto why = unreadable(talk.at.words_file, talk.words_text))
            return refuse(tr("talk.change_not_made_because_game_would", {*why}));
        return edited{std::move(talk.graph_text), std::move(talk.words_text), std::move(note)};
    }
};

/// Room for one more answer on its side of the state.
core::result<void> has_room(const conversation& talk, std::size_t there, bool line) {
    const int most = line ? talk.most_lines : talk.most_buttons;
    if (static_cast<int>(there) < most)
        return {};
    return refuse(
        tr("talk.answer_not_added_because_packs",
           {std::to_string(most), (line ? tr("talk.lines_on_left") : tr("talk.buttons_on_right")),
            (line ? tr("talk.add_button_2") : ".")}));
}

/// The state's answers moved into a list of its own, so that a line can be added: the node's own
/// left-hand choices become lines, and `choices` keeps the buttons.
core::result<void> make_list(work& on, const std::string& name) {
    const json state = *state_of(on.talk.graph, name);
    if (state.contains("list"))
        return {};
    json list = json::array(), buttons = json::array();
    for (const auto& one : answers_of(on.talk, state)) {
        if (!one.line) {
            if (one.has_choice)
                buttons.push_back(one.does);
            continue;
        }
        const auto number = on.reply(one.text);
        if (!number)
            return std::unexpected(number.error());
        json made{{"text", *number}};
        for (const auto& [key, value] : one.does.items())
            made[key] = value;
        list.push_back(std::move(made));
    }
    if (auto ok = on.graph("states/" + name + "/list", list); !ok)
        return ok;
    return on.graph("states/" + name + "/choices", buttons.empty() ? json() : buttons);
}

/// A state whose node is only read is given an answer of its own for each button, leading where
/// reading it led.
core::result<void> end_continue(work& on, const std::string& name) {
    const json state = *state_of(on.talk.graph, name);
    const std::string then = string_of(state, "continue");
    if (then.empty())
        return {};
    json choices = json::array();
    for (std::size_t i = 0, n = answers_of(on.talk, state).size(); i < n; ++i)
        choices.push_back(json{{"target", then}});
    // (One that waits for an answer goes on by itself no more.)
    if (state.contains("goes_on"))
        if (auto ok = on.graph("states/" + name + "/goes_on", json()); !ok)
            return ok;
    if (auto ok = on.graph("states/" + name + "/choices", choices); !ok)
        return ok;
    return on.graph("states/" + name + "/continue", json());
}

core::result<void> known_keys(const json& values, std::initializer_list<std::string_view> keys,
                              const std::string& what) {
    for (const auto& [key, value] : values.items())
        if (std::ranges::find(keys, std::string_view(key)) == keys.end()) {
            std::string all;
            for (const auto one : keys)
                all += (all.empty() ? "" : ", ") + std::string(one);
            return refuse(tr("talk.has_no_key_keys", {what, key, all}));
        }
    return {};
}

} // namespace

bool is_talk_file(std::string_view path) {
    const auto in = [&](std::string_view folder) {
        return path.starts_with(folder) && path.ends_with(".json") &&
               path.find('/', folder.size()) == std::string_view::npos;
    };
    return in("dialog/") || in("words/");
}

namespace {

/// The most letters in the name of a new conversation. (Windows takes paths of 259 letters, in
/// which the pack's folder and what the studio adds while it writes a file have to fit as well.)
constexpr std::size_t longest_new_name = 64;

/// Whether a conversation can belong to the name `name`, or its files have it.
bool talk_name(const std::string& name, bool first_letter = true) {
    return !name.empty() && (!first_letter || (name.front() >= 'a' && name.front() <= 'z')) &&
           std::ranges::all_of(name, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
           });
}

/// Whether the files of a new conversation can be called `name` on every system the game runs on,
/// whichever one the studio runs on. Systems allow file names, or whole paths, of different
/// lengths, and Windows keeps some names for its devices, whatever ending a file has (`con.json`).
bool file_name_everywhere(const std::string& name) {
    if (name.size() > longest_new_name)
        return false;
    for (const char* const device : {"con", "prn", "aux", "nul"})
        if (name == device)
            return false;
    return !(name.size() == 4 && (name.starts_with("com") || name.starts_with("lpt")) &&
             name.back() >= '0' && name.back() <= '9');
}

/// Why the game would not read the entry `at` of the index `all`; nothing where it would.
std::optional<std::string> entry_fault(const json& all, std::size_t at) {
    const std::string number = std::to_string(at);
    const auto& one = all[at];
    if (!one.is_object())
        return tr("talk.entry_not_object", {number});
    for (const char* key : {"cluster", "species", "terrain_number", "font"})
        if (one.contains(key) && !one[key].is_number_integer())
            return tr("talk.entry_key_number", {number, key});
    for (const char* key : {"graph", "bin", "pan", "terrain", "ship_terrain"})
        if (one.contains(key) && !one[key].is_string())
            return tr("talk.entry_key_text", {number, key});
    if (!one.contains("species") && one.contains("name") &&
        (!one["name"].is_string() || !talk_name(one["name"].get<std::string>())))
        return tr("talk.entry_name", {number, one["name"].dump()});
    if (!string_of(one, "ship_terrain").empty() && string_of(one, "terrain").empty())
        return tr("talk.entry_ship_terrain", {number});
    for (std::size_t other = 0; other < all.size(); ++other) {
        if (other == at || !all[other].is_object() || one.contains("species") ||
            all[other].contains("species"))
            continue;
        if (!string_of(one, "name").empty() &&
            string_of(one, "name") == string_of(all[other], "name"))
            return tr("talk.entry_name_twice", {string_of(one, "name")});
    }
    return std::nullopt;
}

} // namespace

std::optional<std::string> unreadable(const std::string& path, std::string_view text) {
    const auto value = parse_json(text);
    if (!value)
        return path + ": " + value.error().message;
    if (path.starts_with("dialog/") && value->is_array()) {
        for (std::size_t i = 0; i < value->size(); ++i)
            if (const auto why = entry_fault(*value, i))
                return path + ": " + *why;
        return std::nullopt;
    }
    if (path.starts_with("words/")) {
        const auto read = games::supply::read_dialogue_json(text, path);
        if (!read)
            return read.error().message;
        return std::nullopt;
    }
    const auto read = dialog::parse_conversation(nlohmann::json::parse(text, nullptr, false));
    if (!read)
        return path + ": " + read.error().message;
    return std::nullopt;
}

std::string index_path(const project& pack) {
    const auto text = pack.read("game.toml");
    if (!text || !*text)
        return {};
    std::vector<std::string_view> modules;
    for (const auto& module : games::builtin_modules())
        modules.emplace_back(module.id);
    const auto manifest = games::pack::read_pack_manifest(**text, modules);
    games::hooks::game_data data;
    if (!manifest || !games::pack::apply_pack_options(data, *manifest) ||
        data.program.conversations.empty())
        return {};
    return "dialog/" + data.program.conversations + ".json";
}

core::result<std::vector<entry>> entries(const project& pack) {
    std::vector<std::string> indexes;
    if (const auto named = index_path(pack); !named.empty())
        indexes.push_back(named);
    if (const std::string usual{"dialog/conversations.json"};
        std::ranges::find(indexes, usual) == indexes.end())
        indexes.push_back(usual);
    for (const auto& path : pack.files())
        if (path.starts_with("dialog/") && path.ends_with(".json") &&
            std::ranges::find(indexes, path) == indexes.end())
            indexes.push_back(path);
    std::vector<entry> out;
    for (const auto& path : indexes) {
        const auto text = pack.read(path);
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            continue;
        const auto value = parse_json(**text);
        if (!value) {
            if (path == indexes.front())
                return refuse(path + ": " + value.error().message);
            continue;
        }
        if (!is_index(*value))
            continue;
        for (std::size_t at = 0; at < value->size(); ++at) {
            const auto& one = (*value)[at];
            if (!one.is_object())
                continue;
            entry made;
            made.name = string_of(one, "graph");
            made.species = whole_of(one, "species", 0);
            made.of = one.contains("species") ? std::string() : string_of(one, "name");
            made.cluster = whole_of(one, "cluster", 1);
            made.graph_file = "dialog/" + made.name + ".json";
            made.words_file = string_of(one, "bin");
            if (made.words_file.find('/') == std::string::npos)
                made.words_file = "words/" + made.words_file;
            made.font = whole_of(one, "font", std::max(0, made.species - 2));
            made.place = at;
            made.keys = one;
            out.push_back(std::move(made));
        }
        break;
    }
    return out;
}

json entries_of(const project& pack, const std::string& name) {
    json out = json::array();
    if (const auto all = entries(pack))
        for (const auto& one : *all)
            if (one.name == name)
                out.push_back({{"entry", one.place}, {"values", one.keys}});
    return out;
}

core::result<std::vector<entry>> list(const project& pack) {
    auto all = entries(pack);
    if (!all)
        return all;
    std::vector<entry> out;
    for (auto& one : *all)
        if (std::ranges::none_of(out, [&](const entry& e) { return e.name == one.name; }))
            out.push_back(std::move(one));
    return out;
}

namespace {

/// The index the studio changes, as it is: its path, its text (empty: it is not there yet) and
/// what it holds.
struct held_index {
    std::string path, text;
    json all = json::array();
};

core::result<held_index> index_of(const project& pack) {
    held_index out;
    out.path = index_path(pack);
    if (out.path.empty())
        return refuse(tr("talk.game_names_no_list"));
    const auto text = pack.read(out.path);
    if (!text)
        return std::unexpected(text.error());
    if (!*text)
        return out;
    out.text = **text;
    auto value = parse_json(out.text);
    if (!value)
        return refuse(out.path + ": " + value.error().message);
    if (!value->is_array())
        return refuse(tr("talk.list_not_a_list", {out.path}));
    out.all = std::move(*value);
    return out;
}

/// Refused where the values given to the entry `at` of `all`, already in it, are none that the
/// game can use.
core::result<void> judge_entry(const project& pack, const json& all, std::size_t at,
                               const json& values) {
    const auto& one = all[at];
    const auto given = [&](const char* key) {
        return values.contains(key) && !values.at(key).is_null();
    };
    if (const auto why = entry_fault(all, at))
        return refuse(*why);
    if (!one.contains("species") && !one.contains("name"))
        return refuse(tr("talk.entry_needs_whose"));
    if (given("name") && one.contains("species"))
        return refuse(tr("talk.entry_species_and_name"));
    if (given("species") && (whole_of(one, "species", 0) < 2 || whole_of(one, "species", 0) > 99))
        return refuse(tr("talk.entry_species_number"));
    for (const auto& [key, least] : {std::pair{"cluster", 0}, {"font", 0}})
        if (given(key) && whole_of(one, key, least) < least)
            return refuse(tr("talk.entry_least", {key, std::to_string(least)}));
    if ((given("species") || given("cluster")) && one.contains("species"))
        for (std::size_t other = 0; other < all.size(); ++other)
            if (other != at && all[other].is_object() && all[other].contains("species") &&
                all[other]["species"] == one["species"] &&
                whole_of(all[other], "cluster", 1) == whole_of(one, "cluster", 1))
                return refuse(
                    tr("talk.entry_species_twice", {std::to_string(whole_of(one, "species", 0)),
                                                    std::to_string(whole_of(one, "cluster", 1)),
                                                    string_of(all[other], "graph")}));
    for (const char* key : {"pan", "terrain", "ship_terrain"})
        if (given(key)) {
            const auto file = "scenes/2d/" + string_of(one, key) + ".json";
            const auto there = pack.read(file);
            if (!there || !*there)
                return refuse(tr("talk.entry_no_scene", {key, string_of(one, key), file}));
        }
    return {};
}

core::result<void> entry_keys(const json& values) {
    return known_keys(
        values,
        {"species", "name", "cluster", "pan", "terrain", "terrain_number", "ship_terrain", "font"},
        tr("talk.index_entry"));
}

} // namespace

core::result<std::vector<file_text>> create(const project& pack, const std::string& name,
                                            const std::string& speaker, const std::string& text,
                                            const json& values) {
    if (!talk_name(name, false))
        return refuse(tr("talk.cannot_be_a_talks_name", {name}));
    if (!file_name_everywhere(name))
        return refuse(
            tr("talk.cannot_name_files_everywhere", {name, std::to_string(longest_new_name)}));
    if (auto ok = entry_keys(values); !ok)
        return std::unexpected(ok.error());
    auto index = index_of(pack);
    if (!index)
        return std::unexpected(index.error());
    const std::string graph_file = "dialog/" + name + ".json",
                      words_file = "words/" + name + ".json";
    for (const auto& file : {graph_file, words_file}) {
        const auto there = pack.read(file);
        if (!there)
            return std::unexpected(there.error());
        if (*there || file == index->path)
            return refuse(tr("talk.file_is_there", {name, file}));
    }
    for (const auto* const words : {&speaker, &text})
        if (auto ok = showable(*words); !ok)
            return std::unexpected(ok.error());
    if (text.find_first_not_of(" \n") == std::string::npos)
        return refuse(tr("talk.new_talk_needs_words"));
    if (speaker.find('\n') != std::string::npos)
        return refuse(tr("talk.speaker_one_line"));

    json entry = json::object();
    for (const char* key : {"cluster", "species", "name"})
        if (values.contains(key) && !values.at(key).is_null())
            entry[key] = values.at(key);
    if (!entry.contains("species") && !entry.contains("name"))
        entry["name"] = name;
    entry["graph"] = name;
    entry["bin"] = words_file;
    for (const auto& [key, value] : values.items())
        if (!value.is_null())
            entry[key] = value;
    json all = index->all;
    all.push_back(entry);
    if (auto ok = judge_entry(pack, all, all.size() - 1, entry); !ok)
        return std::unexpected(ok.error());
    std::string listed;
    if (index->all.empty()) {
        listed = "[\n " + one_line(entry) + "\n]\n";
    } else {
        auto made = json_set(index->text, "-", entry);
        if (!made)
            return std::unexpected(made.error());
        listed = std::move(*made);
    }

    const std::string graph = "{\n  \"bin\": " + json(words_file).dump() +
                              ",\n  \"start\": [{\"state\": \"first\"}],\n  \"states\": {\n"
                              "    \"first\": {\"node\": 0, \"continue\": \"$end\"}\n  }\n}\n";
    const json node{{"name", "first"}, {"prose", prose_for(text, {})}, {"right", {"Go on"}}};
    const std::string words = "{\n  \"speaker\": " + json(speaker.empty() ? name : speaker).dump() +
                              ",\n  \"labels\": [\"Go on\"],\n  \"nodes\": [\n    " +
                              laid_out(node, "    ", 0) + "\n  ]\n}\n";
    for (const auto& [file, held] : {std::pair{&graph_file, &graph}, {&words_file, &words}})
        if (const auto why = unreadable(*file, *held))
            return refuse(tr("talk.change_not_made_because_game", {*why}));
    return std::vector<file_text>{
        {words_file, words}, {graph_file, graph}, {index->path, std::move(listed)}};
}

bool entry_key_is_number(std::string_view key) {
    return key == "species" || key == "cluster" || key == "terrain_number" || key == "font";
}

core::result<file_text> set_entry(const project& pack, const std::string& name,
                                  std::optional<std::size_t> place, const json& values) {
    if (auto ok = entry_keys(values); !ok)
        return std::unexpected(ok.error());
    auto index = index_of(pack);
    if (!index)
        return std::unexpected(index.error());
    std::vector<std::size_t> places;
    for (std::size_t i = 0; i < index->all.size(); ++i)
        if (index->all[i].is_object() && string_of(index->all[i], "graph") == name)
            places.push_back(i);
    if (places.empty())
        return missing(tr("talk.list_has_no_talk", {index->path, name}));
    if (place && std::ranges::find(places, *place) == places.end()) {
        std::vector<std::string> numbers;
        for (const auto one : places)
            numbers.push_back(std::to_string(one));
        return refuse(tr("talk.entry_is_another", {std::to_string(*place), name, joined(numbers)}));
    }
    const std::size_t at = place.value_or(places.front());
    std::string text = index->text;
    for (const auto& [key, value] : values.items())
        if (auto ok = put(text, std::to_string(at) + "/" + key, value); !ok)
            return std::unexpected(ok.error());
    const auto now = parse_json(text);
    if (!now)
        return std::unexpected(now.error());
    if (auto ok = judge_entry(pack, *now, at, values); !ok)
        return std::unexpected(ok.error());
    return file_text{index->path, std::move(text)};
}

namespace {

/// The scene that the first entry of the conversation `name` with a `pan` gives.
std::string scene_of(const project& pack, const std::string& name) {
    for (const auto& entry : entries_of(pack, name))
        if (const auto scene = string_of(entry.value("values", json::object()), "pan");
            !scene.empty())
            return scene;
    return {};
}

std::string scene_file(const std::string& scene) {
    return "scenes/2d/" + scene + ".json";
}

/// Why the game cannot show the speaker `text` of `file` (none: it can).
std::optional<std::string> speaker_fault(const project& pack, const std::string& file,
                                         const std::string& text) {
    const auto bytes = [&](const std::string& path) -> core::result<core::byte_vector> {
        const auto held = text_of(pack, path);
        if (!held)
            return std::unexpected(held.error());
        return core::byte_vector(held->begin(), held->end());
    };
    if (games::room::is_model_speaker(text)) {
        games::room::figure_store models(
            [&](const std::string& one) { return bytes("models/" + one); });
        const auto made = games::room::read_model_speaker(text, file, models);
        return made ? std::nullopt : std::optional(made.error().message);
    }
    if (const auto key = games::room::key_of_a_model(text); !key.empty())
        return file + ": " + tr("talk.key_of_a_model", {key});
    // (Of a sprite its keys and that it is there are judged here; its tags the pack check judges.)
    const auto doc = nlohmann::json::parse(text, nullptr, false);
    const auto sprite = string_of(doc, "sprite");
    for (const char* ending : {".json", ".ase"})
        if (const auto there = pack.read("sprites/" + sprite + ending); there && *there)
            return std::nullopt;
    return tr("talk.no_such_sprite", {sprite});
}

} // namespace

json look_of(const project& pack, const std::string& name) {
    json out{{"models", models_of(pack)}, {"sprites", json::array()}};
    std::set<std::string> sprites;
    for (const auto& path : pack.files())
        for (const std::string_view ending : {".json", ".ase"})
            if (constexpr std::string_view folder = "sprites/";
                path.starts_with(folder) && path.ends_with(ending) &&
                path.find('/', folder.size()) == std::string::npos)
                sprites.insert(
                    path.substr(folder.size(), path.size() - folder.size() - ending.size()));
    out["sprites"] = sprites;
    const auto scene = scene_of(pack, name);
    if (scene.empty())
        return out;
    out["scene"] = scene, out["file"] = scene_file(scene);
    const auto text = pack.read(scene_file(scene));
    if (!text || !*text || !games::supply::is_sprite_scene(**text))
        return out;
    const auto keys = nlohmann::json::parse(**text, nullptr, false);
    out["keys"] = keys;
    const auto model = string_of(keys, "sprite");
    if (model.find(':') == std::string::npos)
        return out;
    out["expressions"] = json::array();
    if (const auto moves = moves_of_model(pack, model))
        for (const auto& look : moves->expressions)
            out["expressions"].push_back(look.name);
    return out;
}

core::result<std::vector<file_text>> set_look(const project& pack, const std::string& name,
                                              const json& values) {
    if (const auto talk = load(pack, name); !talk)
        return std::unexpected(talk.error());
    if (auto ok = known_keys(values,
                             {"sprite", "at", "space", "idle", "talk", "talk_ticks", "height",
                              "origin", "turn", "expression", "camera", "light"},
                             tr("talk.look"));
        !ok)
        return std::unexpected(ok.error());
    std::vector<file_text> out;
    auto scene = scene_of(pack, name);
    std::string text;
    if (!scene.empty()) {
        const auto held = text_of(pack, scene_file(scene));
        if (held && games::supply::is_sprite_scene(*held))
            text = *held;
    }
    if (text.empty()) {
        if (string_of(values, "sprite").empty())
            return refuse(tr("talk.look_needs_sprite"));
        // (A flip-book that is there stays as it is, in its own file.)
        const auto taken = [&](const std::string& one) {
            const auto there = pack.read(scene_file(one));
            return !there || there->has_value();
        };
        scene = name;
        for (int n = 2; taken(scene); ++n)
            scene = name + "_" + std::to_string(n);
        text = "{\n  \"kind\": \"sprite\"\n}\n";
        auto entry = set_entry(pack, name, std::nullopt, json::object());
        if (!entry)
            return std::unexpected(entry.error());
        const auto all = parse_json(entry->second);
        if (!all)
            return std::unexpected(all.error());
        for (std::size_t i = 0; i < all->size(); ++i)
            if ((*all)[i].is_object() && string_of((*all)[i], "graph") == name)
                if (auto ok = put(entry->second, std::to_string(i) + "/pan", json(scene)); !ok)
                    return std::unexpected(ok.error());
        out.push_back(std::move(*entry));
    }
    for (const auto& [key, value] : values.items())
        if (auto ok = put(text, key, value); !ok)
            return std::unexpected(ok.error());
    const auto doc = nlohmann::json::parse(text, nullptr, false);
    if (string_of(doc, "sprite").find(':') == std::string::npos) {
        for (const char* key : {"height", "origin", "turn", "expression", "camera", "light"})
            if (doc.contains(key) && !values.contains(key))
                if (auto ok = put(text, key, json()); !ok)
                    return std::unexpected(ok.error());
        // (A sprite has a place of its own on the scene: in the middle of its foot, to begin with.)
        if (!doc.contains("at")) {
            const auto space = doc.value("space", json::array({320, 200}));
            if (space.is_array() && space.size() == 2 && space[0].is_number_integer() &&
                space[1].is_number_integer())
                if (auto ok = put(text, "at",
                                  json::array({space[0].get<int>() / 2, space[1].get<int>()}));
                    !ok)
                    return std::unexpected(ok.error());
        }
    }
    const auto file = scene_file(scene);
    if (const auto why = speaker_fault(pack, file, text))
        return refuse(tr("talk.change_not_made_because_game", {*why}));
    out.emplace_back(file, std::move(text));
    return out;
}

core::result<file_text> set_speaker(const project& pack, const std::string& name,
                                    const std::string& speaker) {
    const auto talk = load(pack, name);
    if (!talk)
        return std::unexpected(talk.error());
    if (auto ok = showable(speaker); !ok)
        return std::unexpected(ok.error());
    if (speaker.empty() || speaker.find('\n') != std::string::npos)
        return refuse(tr("talk.speaker_one_line"));
    work on{*talk};
    if (auto ok = on.words("speaker", speaker); !ok)
        return std::unexpected(ok.error());
    auto made = on.done();
    if (!made)
        return std::unexpected(made.error());
    return file_text{talk->at.words_file, std::move(made->words)};
}

core::result<conversation> load(const project& pack, const std::string& name) {
    const auto all = list(pack);
    if (!all)
        return std::unexpected(all.error());
    const auto found = std::ranges::find_if(*all, [&](const entry& e) { return e.name == name; });
    if (found == all->end()) {
        std::vector<std::string> names;
        for (const auto& one : *all)
            names.push_back(one.name);
        return missing(tr("talk.pack_has_no_conversation_named",
                          {name, (names.empty() ? tr("talk.has_no_conversations")
                                                : tr("talk.conversations_2", {joined(names)}))}));
    }
    conversation out;
    out.at = *found;
    if (!is_talk_file(out.at.graph_file) || !out.at.words_file.ends_with(".json") ||
        !is_talk_file(out.at.words_file))
        return refuse(tr("talk.studio_cannot_edit_because_words", {name}));
    auto graph = text_of(pack, out.at.graph_file);
    if (!graph)
        return std::unexpected(graph.error());
    auto words = text_of(pack, out.at.words_file);
    if (!words)
        return std::unexpected(words.error());
    out.graph_text = std::move(*graph);
    out.words_text = std::move(*words);
    for (const auto& [path, text] : {std::pair{out.at.graph_file, &out.graph_text},
                                     std::pair{out.at.words_file, &out.words_text}})
        if (const auto why = unreadable(path, *text))
            return refuse(tr("talk.studio_cannot_open_because_game", {name, *why}));
    out.graph = *parse_json(out.graph_text);
    out.words = *parse_json(out.words_text);
    out.speaker = string_of(out.words, "speaker");
    if (out.speaker.empty())
        out.speaker = name;
    out.talk_font = out.at.font;
    if (const auto layout = pack.read("layouts/talk.json"); layout && *layout)
        if (const auto value = parse_json(**layout); value && value->is_object()) {
            out.most_lines = whole_of(*value, "choices", 6);
            out.most_buttons = std::min(whole_of(*value, "buttons", 2), 2);
            if (value->contains("captions") && value->at("captions").is_object())
                out.caption_width = whole_of(value->at("captions"), "width", 0);
        }
    return out;
}

namespace {

/// The speaker's lettering, or none.
std::optional<content::font> lettering(const project& pack, const conversation& talk) {
    vfs::vfs files;
    auto source = vfs::directory_source::open(pack.dir());
    if (!source)
        return std::nullopt;
    files.mount("pack", std::move(*source));
    const auto content = games::pack::open_pack_content(files);
    const auto fonts = content->fonts("talk");
    if (!fonts || fonts->empty())
        return std::nullopt;
    return (
        *fonts)[std::min<std::size_t>(static_cast<std::size_t>(talk.talk_font), fonts->size() - 1)];
}

/// `words` broken at `width` units as the game breaks captions.
std::vector<std::string> wrapped(const content::font& font, const std::string& words, int width) {
    std::vector<std::string> lines;
    std::string line, word;
    const auto take = [&] {
        if (word.empty())
            return;
        const std::string both = line.empty() ? word : line + " " + word;
        if (!line.empty() && render::raster::text_width(font, both) > width) {
            lines.push_back(line);
            line = word;
        } else {
            line = both;
        }
        word.clear();
    };
    for (const char c : words)
        if (c == ' ' || c == '\n' || c == '\r')
            take();
        else
            word += c;
    take();
    if (!line.empty())
        lines.push_back(line);
    return lines;
}

} // namespace

std::vector<std::string> captions_of(const project& pack, const conversation& talk,
                                     const std::string& words) {
    if (talk.caption_width <= 0)
        return {};
    const auto font = lettering(pack, talk);
    return font ? wrapped(*font, words, talk.caption_width) : std::vector<std::string>();
}

std::vector<std::string> variables_of(const conversation& talk) {
    std::set<std::string> out;
    const auto read =
        dialog::parse_conversation(nlohmann::json::parse(talk.graph_text, nullptr, false));
    if (read)
        for (const auto& use : dialog::variable_uses(*read)) {
            out.insert(use.variable);
            if (!use.other.empty())
                out.insert(use.other);
        }
    // (A derived variable is computed from another, so only that other is one to set.)
    if (talk.graph.contains("derived") && talk.graph.at("derived").is_object())
        for (const auto& [name, rule] : talk.graph.at("derived").items()) {
            out.erase(name);
            if (rule.is_object() && rule.contains("of") && rule.at("of").is_string())
                out.insert(rule.at("of").get<std::string>());
        }
    // (And what the names in braces stand for.)
    if (talk.graph.contains("inserts") && talk.graph.at("inserts").is_object())
        for (const auto& held : talk.graph.at("inserts"))
            if (const auto name =
                    held.is_string() ? held.get<std::string>() : string_of(held, "var");
                !name.empty())
                out.insert(name);
    return {out.begin(), out.end()};
}

namespace {

/// The names `words` has in braces, but the pilot's.
std::set<std::string> names_in(const std::string& words) {
    std::set<std::string> out;
    for (auto open = words.find('{'); open != std::string::npos; open = words.find('{', open + 1)) {
        const auto close = words.find('}', open);
        if (close == std::string::npos)
            break;
        const auto name = words.substr(open + 1, close - open - 1);
        if (!name.empty() && name != "pilot" && std::ranges::all_of(name, [](char c) {
                return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
            }))
            out.insert(name);
    }
    return out;
}

} // namespace

json describe(const conversation& talk) {
    json states = json::array();
    for (const auto& [name, state] : talk.graph.at("states").items()) {
        json one{{"name", name}};
        for (const char* key : {"continue", "goes_on", "speaker", "expression", "switch", "end",
                                "remember", "on_enter", "actions", "entry"})
            if (state.contains(key))
                one[key] = state.at(key);
        if (const auto node = node_of(talk, state); node >= 0) {
            const json& held = talk.words.at("nodes")[static_cast<std::size_t>(node)];
            one["node"] = node;
            one["text"] = flowing(prose_of(held));
            one["lines"] = prose_of(held);
        }
        json answers = json::array();
        for (const auto& a : answers_of(talk, state)) {
            json made{
                {"answer", answers.size()}, {"kind", a.line ? "line" : "button"}, {"text", a.text}};
            if (!a.from.empty())
                made["from"] = a.from;
            for (const char* key : {"target", "actions", "effects", "when"})
                if (a.does.contains(key))
                    made[key] = a.does.at(key);
            const auto then = string_of(state, "continue");
            if (!then.empty())
                made["target"] = then;
            answers.push_back(std::move(made));
        }
        one["answers"] = answers;
        states.push_back(std::move(one));
    }
    json boxes = json::object();
    if (talk.graph.contains("_studio") && talk.graph.at("_studio").is_object())
        boxes = talk.graph.at("_studio").value("boxes", json::object());
    return json{{"talk", talk.at.name},
                {"speaker", talk.speaker},
                {"species", talk.at.species},
                {"of", talk.at.of},
                {"entry", talk.at.keys},
                {"graph_file", talk.at.graph_file},
                {"words_file", talk.at.words_file},
                {"most_lines", talk.most_lines},
                {"most_buttons", talk.most_buttons},
                {"start", talk.graph.value("start", json::array())},
                {"inserts", talk.graph.value("inserts", json::object())},
                {"speakers", talk.graph.value("speakers", json::object())},
                {"states", states},
                {"replies", talk.words.at("labels")},
                {"variables", variables_of(talk)},
                {"boxes", boxes}};
}

json warnings(const project& pack, const conversation& talk) {
    json out = json::array();
    // (`detail` is what the sentence names besides the state: the window says it in its own words.)
    const auto warn = [&](const std::string& state, const std::string& kind,
                          const std::string& what, const std::string& detail = {}) {
        out.push_back({{"state", state}, {"kind", kind}, {"what", what}, {"detail", detail}});
    };
    const json& states = talk.graph.at("states");
    // (A script's answers may lead to any state.)
    bool asks = false;
    for (const auto& state : states)
        for (const auto& line : side_of(state, "list"))
            asks = asks || !string_of(line, "from").empty();
    const json inserts = talk.graph.value("inserts", json::object());
    const json speakers = talk.graph.value("speakers", json::object());

    // (Names in braces over the words, which are of no one state.)
    std::string named = string_of(talk.words, "speaker");
    for (const auto& name : speakers)
        if (name.is_string())
            named += " " + name.get<std::string>();
    for (const auto& word : names_in(named))
        if (!inserts.contains(word))
            warn("", "no_speaker_insert", tr("talk.speaker_has_no_insert", {word}), word);

    // never reached
    std::set<std::string> reached;
    std::vector<std::string> pending;
    for (const auto& rule : side_of(talk.graph, "start"))
        pending.push_back(string_of(rule, "state"));
    while (!pending.empty()) {
        const auto name = pending.back();
        pending.pop_back();
        const auto* const state = state_of(talk.graph, name);
        if (!state || !reached.insert(name).second)
            continue;
        for (const auto& target : targets_of(*state))
            if (names_a_state(target))
                pending.push_back(target);
    }
    // from which states the talk can be brought to its end
    std::set<std::string> ending;
    for (bool more = true; more;) {
        more = false;
        for (const auto& [name, state] : states.items()) {
            if (ending.contains(name))
                continue;
            bool can = state.value("end", false) || state.contains("switch");
            for (const auto& line : side_of(state, "list"))
                can = can || !string_of(line, "from").empty();
            for (const auto& target : targets_of(state))
                can = can || target == "$end" || target.empty() || target == "$previous" ||
                      ending.contains(target);
            if (can)
                more = ending.insert(name).second || more;
        }
    }

    const auto font = talk.caption_width > 0 ? lettering(pack, talk) : std::nullopt;
    std::set<std::int64_t> nodes_used;
    std::set<std::size_t> replies_used;
    const json& labels = talk.words.at("labels");
    for (const auto& [name, state] : states.items()) {
        if (!reached.contains(name) && !asks)
            warn(name, "unreached", tr("talk.no_start_rule_no_answer", {name}));
        const int node = whole_of(state, "node", -1);
        if (node < 0)
            continue;
        if (node_of(talk, state) < 0) {
            warn(name, "no_words",
                 tr("talk.shows_node_which_words_file", {name, std::to_string(node)}),
                 std::to_string(node));
            continue;
        }
        nodes_used.insert(node);
        // (Whom one written with a "{name}" is, and so its name, is known only as the game runs.)
        if (const auto by = string_of(state, "speaker");
            !by.empty() && !speakers.contains(by) &&
            (by.find('{') == std::string::npos || speakers.empty()))
            warn(name, "no_speaker_name", tr("talk.speaker_has_no_name", {name, by}), by);
        std::string all = flowing(prose_of(talk.words.at("nodes")[static_cast<std::size_t>(node)]));
        for (const auto& one : answers_of(talk, state))
            all += " " + one.text;
        all += " " + string_of(state, "speaker");
        for (const auto& word : names_in(all))
            if (!inserts.contains(word))
                warn(name, "no_insert", tr("talk.name_has_no_insert", {name, word}), word);
        const auto answers = answers_of(talk, state);
        const bool only_read = !string_of(state, "continue").empty();
        bool always = only_read;
        for (const auto& one : answers) {
            if (const auto k = label_number(json(one.text), labels))
                replies_used.insert(*k);
            if (only_read) {
                continue;
            } else if (!one.has_choice) {
                warn(name, "does_nothing",
                     tr("talk.answer_does_nothing_when_taken", {one.text, name}), one.text);
            } else if (one.from.empty() && !one.does.contains("when")) {
                always = true;
            }
        }
        if (answers.empty() && (only_read || !side_of(state, "choices").empty()))
            always = true; // (the game gives such a node a key to go on by)
        if (!always)
            warn(name, "dead_end",
                 answers.empty() ? tr("talk.has_no_answer_nothing_go", {name})
                                 : tr("talk.every_answer_has_condition_player", {name}),
                 std::to_string(answers.size()));
        else if (!ending.contains(name))
            warn(name, "no_way_out", tr("talk.from_talk_can_never_brought", {name}));
        std::size_t lines = 0;
        for (const auto& one : answers)
            lines += one.line;
        if (static_cast<int>(lines) > talk.most_lines)
            warn(name, "too_many_lines",
                 tr("talk.has_lines_talk_screen_shows",
                    {name, std::to_string(lines), std::to_string(talk.most_lines)}),
                 std::to_string(lines));
        if (font) {
            const auto words =
                flowing(prose_of(talk.words.at("nodes")[static_cast<std::size_t>(node)]));
            const auto captions = (wrapped(*font, words, talk.caption_width).size() + 1) / 2;
            if (captions > many_captions)
                warn(name, "many_captions",
                     tr("talk.what_says_takes_captions_which", {name, std::to_string(captions)}),
                     std::to_string(captions));
        }
    }
    for (std::size_t n = 0; n < talk.words.at("nodes").size(); ++n) {
        const json& node = talk.words.at("nodes")[n];
        for (const char* side : {"left", "right"})
            for (const auto& named : side_of(node, side))
                if (const auto k = label_number(named, labels))
                    replies_used.insert(*k);
        const auto number = static_cast<std::int64_t>(n);
        if (!nodes_used.contains(number) &&
            std::ranges::none_of(states, [](const json& s) { return s.contains("node_var"); }))
            warn("", "unused_words",
                 tr("talk.no_state_says_node_words", {std::to_string(n), string_of(node, "name")}),
                 std::to_string(n));
    }
    for (std::size_t i = 0; i < labels.size(); ++i)
        if (!replies_used.contains(i))
            warn("", "unused_reply",
                 tr("talk.reply_not_offered_anywhere", {labels[i].get<std::string>()}),
                 labels[i].get<std::string>());
    return out;
}

// ---- playing -----------------------------------------------------------------------------------

namespace {

std::string told(const dialog::condition& c, const std::map<std::string, std::int64_t>& vars) {
    static constexpr const char* signs[] = {"==", "!=", "<", "<=", ">", ">="};
    const auto found = vars.find(c.variable);
    return c.variable + " " + signs[static_cast<int>(c.comparison)] + " " +
           (c.of_text          ? "\"" + c.text + "\""
            : !c.other.empty() ? c.other
                               : std::to_string(c.value)) +
           (c.of_text
                ? std::string()
                : tr("talk.it_is", {std::to_string(found == vars.end() ? 0 : found->second)}));
}

} // namespace

core::result<json> play(const conversation& talk, const played_from& how) {
    const auto read =
        dialog::parse_conversation(nlohmann::json::parse(talk.graph_text, nullptr, false));
    if (!read)
        return std::unexpected(read.error());
    if (how.picks.size() > most_picks)
        return refuse(tr("talk.give_most_picks", {std::to_string(most_picks)}));
    std::map<std::string, std::int64_t> given;
    games::text_map given_texts;
    for (const auto& [name, value] : how.values.items()) {
        if (value.is_number_integer())
            given[name] = value.get<std::int64_t>();
        else if (value.is_string())
            given_texts[name] = value.get<std::string>();
        else
            return refuse(tr("talk.value_must_whole_number_text", {name}));
    }
    if (!how.state.empty()) {
        const auto state = need_state(talk, how.state);
        if (!state)
            return std::unexpected(state.error());
    }

    json actions = json::array();
    std::map<std::string, std::int64_t> vars = given;
    games::text_map texts = given_texts;
    dialog::conversation_runner runner(
        *read, vars,
        [&](const std::string& action, std::map<std::string, std::int64_t>&) {
            actions.push_back(action);
        },
        &texts);
    if (!how.state.empty()) {
        // (Put there as a loaded game is: the opening is not done again, and the values are the
        // ones given.)
        actions = json::array();
        vars = given;
        texts = given_texts;
        if (!runner.resume(how.state, {}))
            runner.jump(how.state);
    }

    json steps = json::array();
    const auto here = [&]() -> core::result<bool> {
        const auto* const at = runner.current();
        if (!at) {
            steps.push_back({{"ended", true}});
            return false;
        }
        const json& state = *state_of(talk.graph, at->id);
        json step{{"state", at->id}};
        const int node = runner.node();
        const json& nodes = talk.words.at("nodes");
        json offers = json::array(), left_out = json::array();
        if (node >= 0 && node < static_cast<int>(nodes.size())) {
            const json& held = nodes[static_cast<std::size_t>(node)];
            const auto names = runner.names_now();
            step["text"] = dialog::fill_names(flowing(runner.filled(prose_of(held), true)), names);
            if (!runner.speaker().empty())
                step["speaker"] = runner.speaker_name().empty()
                                      ? runner.speaker()
                                      : dialog::fill_names(runner.speaker_name(), names);
            if (at->goes_on)
                step["goes_on_after"] =
                    *at->goes_on > 0
                        ? *at->goes_on
                        : dialog::reading_ticks(static_cast<int>(std::ranges::count_if(
                              step["text"].get<std::string>(), [](char c) { return c != ' '; })));
            const auto answers = answers_of(talk, state);
            std::vector<std::size_t> shown;
            for (std::size_t i = 0; i < answers.size(); ++i) {
                const auto& one = answers[i];
                if (!one.from.empty()) {
                    left_out.push_back({{"answer", i},
                                        {"text", one.from},
                                        {"why", tr("talk.answers_are_a_scripts")}});
                    continue;
                }
                if (!one.listed ||
                    std::ranges::find(runner.lines(), one.place) != runner.lines().end()) {
                    shown.push_back(i);
                    continue;
                }
                std::string why;
                for (const auto& c : at->list[one.place].when)
                    if (!dialog::holds(c, vars, &texts))
                        why += (why.empty() ? "needs " : " and ") + told(c, vars);
                left_out.push_back({{"answer", i}, {"text", one.text}, {"why", why}});
            }
            for (const auto i : shown) {
                const auto& one = answers[i];
                json made{{"pick", offers.size()},
                          {"answer", i},
                          {"text", dialog::fill_names(one.text, names)}};
                const auto then = string_of(state, "continue");
                made["target"] = then.empty() ? string_of(one.does, "target") : then;
                if (then.empty() && !one.has_choice)
                    made["does_nothing"] = true;
                if (one.does.contains("actions"))
                    made["actions"] = one.does.at("actions");
                offers.push_back(std::move(made));
            }
        }
        // (A state with no answer of its own is left by one key.)
        if (offers.empty() && (!at->continue_to.empty() || !at->choices.empty()))
            offers.push_back({{"pick", 0}, {"text", "CONTINUE"}});
        step["offers"] = std::move(offers);
        if (!left_out.empty())
            step["left_out"] = std::move(left_out);
        steps.push_back(std::move(step));
        return true;
    };
    auto going = here();
    for (const int pick : how.picks) {
        if (!going || !*going)
            break;
        const std::size_t offered = steps.back().at("offers").size();
        if (pick < 0 || static_cast<std::size_t>(pick) >= offered)
            return refuse(tr("talk.pick_not_offered_which_has",
                             {std::to_string(pick), steps.back().at("state").get<std::string>(),
                              std::to_string(offered)}));
        steps.back()["taken"] = pick;
        if (!runner.choose(static_cast<std::size_t>(pick)))
            break;
        going = here();
    }
    json out_vars = json::object();
    for (const auto& [name, value] : vars)
        out_vars[name] = value;
    for (const auto& [name, value] : texts)
        out_vars[name] = value;
    return json{{"steps", steps}, {"actions", actions}, {"values", out_vars}};
}

/// What a change says of the buttons it has turned from doing nothing into ending the talk.
void tell_ending(json& note, const std::vector<std::string>& buttons) {
    if (buttons.empty())
        return;
    std::string named;
    for (const auto& text : buttons)
        named += (named.empty() ? "\"" : ", \"") + text + "\"";
    note["now_end_the_talk"] = buttons;
    note["warning"] = tr("talk.these_buttons_did_nothing_before", {named});
}

// ---- changes -----------------------------------------------------------------------------------

core::result<edited> set_words(const conversation& talk, const std::string& name,
                               const std::string& text) {
    const auto state = need_state(talk, name);
    if (!state)
        return std::unexpected(state.error());
    const auto node = node_of(talk, **state);
    if (node < 0)
        return refuse(tr("talk.says_nothing_only_branches_ends", {name}));
    if (auto ok = showable(text); !ok)
        return std::unexpected(ok.error());
    if (text.find_first_not_of(" \n") == std::string::npos)
        return refuse(tr("talk.what_state_says_cannot_empty"));
    work on{talk};
    const json& held = talk.words.at("nodes")[static_cast<std::size_t>(node)];
    const std::string was = prose_of(held);
    if (flowing(text) != flowing(was) || text.find('\n') != std::string::npos) {
        json lines = prose_for(text, was);
        // (A node that gave one text keeps giving one.)
        if (held.at("prose").is_string() && lines.size() == 1)
            lines = lines[0];
        if (auto ok = on.words("nodes/" + std::to_string(node) + "/prose", lines); !ok)
            return std::unexpected(ok.error());
    }
    json note = json::object();
    if (const auto shared = states_saying(talk, node); shared.size() > 1)
        note["also_said_by"] = shared;
    return on.done(std::move(note));
}

core::result<std::string> with_said(const std::string& words, std::size_t node,
                                    const std::string& text) {
    if (auto ok = showable(text); !ok)
        return std::unexpected(ok.error());
    const auto at = "nodes/" + std::to_string(node);
    const auto held = json_at(words, at);
    if (!held || !held->is_object() || !held->contains("prose"))
        return refuse(tr("talk.conversation_says_nothing", {at}));
    json lines = prose_for(text, prose_of(*held));
    if (held->at("prose").is_string() && lines.size() == 1)
        lines = lines[0];
    std::string out = words;
    if (auto ok = put(out, at + "/prose", lines); !ok)
        return std::unexpected(ok.error());
    return out;
}

core::result<std::string> with_reply(const std::string& words, std::size_t label,
                                     const std::string& text) {
    if (auto ok = showable(text); !ok)
        return std::unexpected(ok.error());
    const auto at = "labels/" + std::to_string(label);
    const auto was = json_at(words, at);
    const auto nodes = json_at(words, "nodes");
    if (!was || !was->is_string() || !nodes)
        return refuse(tr("talk.conversation_has_no_reply", {at}));
    std::string out = words;
    if (auto ok = put(out, at, text); !ok)
        return std::unexpected(ok.error());
    for (std::size_t n = 0; n < nodes->size(); ++n)
        for (const char* side : {"left", "right"}) {
            const json named = side_of((*nodes)[n], side);
            for (std::size_t i = 0; i < named.size(); ++i)
                if (named[i] == *was)
                    if (auto ok =
                            put(out,
                                "nodes/" + std::to_string(n) + "/" + side + "/" + std::to_string(i),
                                text);
                        !ok)
                        return std::unexpected(ok.error());
        }
    return out;
}

core::result<edited> set_answer(const conversation& talk, const std::string& name,
                                std::size_t answer_at, const json& values) {
    const auto state = need_state(talk, name);
    if (!state)
        return std::unexpected(state.error());
    if (auto ok = known_keys(values, {"text", "from", "target", "actions", "effects", "when"},
                             tr("talk.answer"));
        !ok)
        return std::unexpected(ok.error());
    auto answers = answers_of(talk, **state);
    if (answer_at >= answers.size())
        return missing(
            tr("talk.has_answers_numbered_from_0", {name, std::to_string(answers.size())}));
    work on{talk};
    const bool changes_what_it_does = values.contains("target") || values.contains("actions") ||
                                      values.contains("effects") || values.contains("when") ||
                                      values.contains("from");
    if (values.contains("from")) {
        if (!values.at("from").is_string() || values.at("from").get<std::string>().empty() ||
            values.contains("text"))
            return refuse(tr("talk.from_names_a_script"));
        if (!answers[answer_at].line)
            return refuse(tr("talk.button_has_no_script"));
    }
    if (changes_what_it_does) {
        // (A condition can only be on a line of the list, and a state that is only read has one
        // way on for all.)
        if (auto ok = end_continue(on, name); !ok)
            return std::unexpected(ok.error());
        if (values.contains("when") && !values.at("when").is_null()) {
            if (!answers[answer_at].line)
                return refuse(tr("talk.button_always_offered_cannot_have"));
            if (auto ok = make_list(on, name); !ok)
                return std::unexpected(ok.error());
        }
        if (values.contains("from"))
            if (auto ok = make_list(on, name); !ok)
                return std::unexpected(ok.error());
        if (values.contains("target") && values.at("target").is_string())
            if (auto ok = good_target(talk, values.at("target").get<std::string>()); !ok)
                return std::unexpected(ok.error());
    }
    const auto now = answers_of(on.talk, *state_of(on.talk.graph, name));
    const answer one = now[answer_at];
    const std::string in_graph = "states/" + name +
                                 (one.listed ? "/list/" + std::to_string(one.place)
                                             : "/choices/" + std::to_string(one.choice));
    json note = json::object();
    if (changes_what_it_does) {
        if (!one.listed && !one.has_choice) {
            // (The choices are by place: those before this one that are not there do nothing.)
            json choices = side_of(*state_of(on.talk.graph, name), "choices");
            // (The places filled end the talk; this button's own does too unless it is given a
            // target.)
            std::vector<std::string> ending;
            for (const auto& other : now)
                if (!other.listed && !other.has_choice && other.choice >= choices.size() &&
                    (other.choice < one.choice ||
                     (other.choice == one.choice && !values.contains("target"))))
                    ending.push_back(other.text);
            tell_ending(note, ending);
            while (choices.size() <= one.choice)
                choices.push_back(json{{"target", "$end"}});
            if (auto ok = on.graph("states/" + name + "/choices", choices); !ok)
                return std::unexpected(ok.error());
        }
        for (const char* key : {"target", "actions", "effects", "when"})
            if (values.contains(key))
                if (auto ok = on.graph(in_graph + "/" + key, values.at(key)); !ok)
                    return std::unexpected(ok.error());
        if (values.contains("from")) {
            if (auto ok = on.graph(in_graph + "/from", values.at("from")); !ok)
                return std::unexpected(ok.error());
            if (one.from.empty())
                if (auto ok = on.graph(in_graph + "/text", json()); !ok)
                    return std::unexpected(ok.error());
        }
    }
    if (values.contains("text")) {
        if (!values.at("text").is_string())
            return refuse(tr("talk.text_answer_must_text_not"));
        const auto text = values.at("text").get<std::string>();
        if (text != one.text) {
            const auto number = on.reply(text);
            if (!number)
                return std::unexpected(number.error());
            if (one.listed) {
                if (auto ok = on.graph(in_graph + "/text", *number); !ok)
                    return std::unexpected(ok.error());
                if (!one.from.empty())
                    if (auto ok = on.graph(in_graph + "/from", json()); !ok)
                        return std::unexpected(ok.error());
            } else {
                // (The node's words are shared by the states that say them.)
                const auto node = node_of(on.talk, *state_of(on.talk.graph, name));
                const std::string at = "nodes/" + std::to_string(node) +
                                       (one.line ? "/left/" : "/right/") +
                                       std::to_string(one.place);
                const auto was = json_at(on.talk.words_text, at);
                if (!was)
                    return std::unexpected(was.error());
                // (A place that names its reply by its words keeps doing so.)
                if (auto ok = on.words(at, was->is_string() ? json(text) : json(*number)); !ok)
                    return std::unexpected(ok.error());
            }
        }
    }
    return on.done(std::move(note));
}

core::result<edited> add_answer(const conversation& talk, const std::string& name,
                                const std::string& kind, const json& values) {
    const auto state = need_state(talk, name);
    if (!state)
        return std::unexpected(state.error());
    if (kind != "line" && kind != "button")
        return refuse(tr("talk.kind_answer_line_list_on"));
    const bool line = kind == "line";
    if (node_of(talk, **state) < 0)
        return refuse(tr("talk.says_nothing_can_offer_no", {name}));
    if (auto ok = known_keys(values, {"text", "from", "target", "actions", "effects", "when"},
                             tr("talk.answer"));
        !ok)
        return std::unexpected(ok.error());
    const bool scripted = values.contains("from");
    if (scripted) {
        if (!values.at("from").is_string() || values.at("from").get<std::string>().empty() ||
            values.contains("text"))
            return refuse(tr("talk.from_names_a_script"));
        if (!line)
            return refuse(tr("talk.button_has_no_script"));
    } else if (!values.contains("text") || !values.at("text").is_string()) {
        return refuse(tr("talk.new_answer_needs_text_text"));
    }
    if (!line && values.contains("when"))
        return refuse(tr("talk.button_always_offered_cannot_have"));
    const std::string target = values.contains("target") && values.at("target").is_string()
                                   ? values.at("target").get<std::string>()
                                   : "$end";
    if (auto ok = good_target(talk, target); !ok)
        return std::unexpected(ok.error());
    const auto answers = answers_of(talk, **state);
    std::size_t lines = 0;
    for (const auto& one : answers)
        lines += one.line;
    if (auto ok = has_room(talk, line ? lines : answers.size() - lines, line); !ok)
        return std::unexpected(ok.error());

    work on{talk};
    if (auto ok = end_continue(on, name); !ok)
        return std::unexpected(ok.error());
    json note = json::object();
    json made = json::object();
    made["target"] = target;
    for (const char* key : {"effects", "actions", "when"})
        if (values.contains(key) && !values.at(key).is_null())
            made[key] = values.at(key);
    const auto text = scripted ? std::string() : values.at("text").get<std::string>();
    if (line) {
        if (auto ok = make_list(on, name); !ok)
            return std::unexpected(ok.error());
        json with = json::object();
        if (scripted) {
            with["from"] = values.at("from");
        } else {
            const auto number = on.reply(text);
            if (!number)
                return std::unexpected(number.error());
            with["text"] = *number;
        }
        for (const auto& [key, value] : made.items())
            with[key] = value;
        if (auto ok = on.graph("states/" + name + "/list/-", with); !ok)
            return std::unexpected(ok.error());
    } else {
        const auto node = node_of(on.talk, *state_of(on.talk.graph, name));
        if (const auto shared = states_saying(talk, node); shared.size() > 1)
            return refuse(tr("talk.button_belongs_words_which_share", {joined(shared)}));
        const auto number = on.reply(text);
        if (!number)
            return std::unexpected(number.error());
        // (The choices are by place: the button's comes after those of the node's own places.)
        const json now = *state_of(on.talk.graph, name);
        json choices = side_of(now, "choices");
        std::size_t before = 0;
        std::vector<std::string> ending;
        for (const auto& one : answers_of(on.talk, now)) {
            before += !one.listed;
            if (!one.listed && !one.has_choice && one.choice >= choices.size())
                ending.push_back(one.text);
        }
        tell_ending(note, ending);
        while (choices.size() < before)
            choices.push_back(json{{"target", "$end"}});
        if (choices.size() > before)
            choices.erase(choices.begin() + static_cast<std::ptrdiff_t>(before), choices.end());
        choices.push_back(made);
        const std::string at = "nodes/" + std::to_string(node) + "/right";
        json right = side_of(on.talk.words.at("nodes")[static_cast<std::size_t>(node)], "right");
        right.push_back(text);
        if (auto ok = on.words(at, right); !ok)
            return std::unexpected(ok.error());
        if (auto ok = on.graph("states/" + name + "/choices", choices); !ok)
            return std::unexpected(ok.error());
    }
    return on.done(std::move(note));
}

core::result<edited> remove_answer(const conversation& talk, const std::string& name,
                                   std::size_t answer_at) {
    const auto state = need_state(talk, name);
    if (!state)
        return std::unexpected(state.error());
    const auto answers = answers_of(talk, **state);
    if (answer_at >= answers.size())
        return missing(
            tr("talk.has_answers_numbered_from_0", {name, std::to_string(answers.size())}));
    work on{talk};
    if (auto ok = end_continue(on, name); !ok)
        return std::unexpected(ok.error());
    if (!answers[answer_at].listed && answers[answer_at].line)
        if (auto ok = make_list(on, name); !ok)
            return std::unexpected(ok.error());
    const json now = *state_of(on.talk.graph, name);
    const answer one = answers_of(on.talk, now)[answer_at];
    if (one.listed) {
        if (auto ok = on.graph("states/" + name + "/list/" + std::to_string(one.place), json());
            !ok)
            return std::unexpected(ok.error());
    } else {
        const auto node = node_of(on.talk, now);
        if (const auto shared = states_saying(talk, node); shared.size() > 1)
            return refuse(
                tr("talk.button_belongs_words_which_share_would", {one.text, joined(shared)}));
        if (auto ok = on.words(
                "nodes/" + std::to_string(node) + "/right/" + std::to_string(one.place), json());
            !ok)
            return std::unexpected(ok.error());
        if (one.has_choice)
            if (auto ok =
                    on.graph("states/" + name + "/choices/" + std::to_string(one.choice), json());
                !ok)
                return std::unexpected(ok.error());
    }
    return on.done();
}

core::result<edited> add_state(const conversation& talk, const std::string& name,
                               const std::string& text, const std::string& then) {
    if (!state_name(name))
        return refuse(tr("talk.cannot_states_name_name_has", {name}));
    if (state_of(talk.graph, name))
        return refuse(tr("talk.conversation_already_has_state_named", {name}));
    if (auto ok = showable(text); !ok)
        return std::unexpected(ok.error());
    if (text.find_first_not_of(" \n") == std::string::npos)
        return refuse(tr("talk.new_state_needs_words_says"));
    const std::string next = then.empty() ? "$end" : then;
    if (auto ok = good_target(talk, next, name); !ok)
        return std::unexpected(ok.error());
    work on{talk};
    const auto button = on.reply("Go on");
    if (!button)
        return std::unexpected(button.error());
    const auto node = static_cast<std::int64_t>(on.talk.words.at("nodes").size());
    // (A list line that numbers a node's words numbers it after the replies, so a node added at
    // the end moves none.)
    json made{{"name", name}, {"prose", prose_for(text, {})}, {"right", json::array({"Go on"})}};
    if (auto ok = on.words("nodes/-", made); !ok)
        return std::unexpected(ok.error());
    if (auto ok = on.graph("states/" + name, json{{"node", node}, {"continue", next}}); !ok)
        return std::unexpected(ok.error());
    return on.done(json{{"node", node}});
}

core::result<edited> remove_state(const conversation& talk, const std::string& name) {
    const auto state = need_state(talk, name);
    if (!state)
        return std::unexpected(state.error());
    auto naming = states_naming(talk, name);
    std::erase(naming, name);
    if (!naming.empty())
        return refuse(tr("talk.not_removed_because_lead_lead", {name, joined(naming)}));
    for (const auto& rule : side_of(talk.graph, "start"))
        if (string_of(rule, "state") == name)
            return refuse(tr("talk.not_removed_because_start_rule", {name}));
    work on{talk};
    const auto node = node_of(talk, **state);
    if (auto ok = on.graph("states/" + name, json()); !ok)
        return std::unexpected(ok.error());
    if (on.talk.graph.contains("_studio"))
        if (auto ok = on.graph("_studio/boxes/" + name, json()); !ok)
            return std::unexpected(ok.error());
    // (Its words go with it where no other number would move: the last node, said by no other.)
    if (node >= 0 && node + 1 == static_cast<std::int64_t>(talk.words.at("nodes").size()) &&
        states_saying(talk, node).size() == 1)
        if (auto ok = on.words("nodes/" + std::to_string(node), json()); !ok)
            return std::unexpected(ok.error());
    return on.done();
}

core::result<edited> rename_state(const conversation& talk, const std::string& name,
                                  const std::string& to) {
    const auto state = need_state(talk, name);
    if (!state)
        return std::unexpected(state.error());
    if (!state_name(to))
        return refuse(tr("talk.cannot_states_name_name_has", {to}));
    if (state_of(talk.graph, to))
        return refuse(tr("talk.conversation_already_has_state_named", {to}));
    work on{talk};
    // (The key itself is written anew, in the state's place.)
    const std::string was = json(name).dump() + ":";
    const auto states = on.talk.graph_text.find("\"states\"");
    const auto at = on.talk.graph_text.find(was, states);
    if (states == std::string::npos || at == std::string::npos)
        return refuse(tr("talk.studio_cannot_find_file_rename", {name}));
    on.talk.graph_text.replace(at, was.size(), json(to).dump() + ":");
    if (auto ok = work::read(on.talk.graph_text, on.talk.graph); !ok)
        return std::unexpected(ok.error());
    if (!state_of(on.talk.graph, to) || state_of(on.talk.graph, name))
        return refuse(tr("talk.studio_cannot_rename_file", {name}));
    const json all = on.talk.graph.at("states");
    for (const auto& [id, held] : all.items()) {
        for (const char* list : {"switch", "list", "choices"}) {
            const json entries = side_of(held, list);
            for (std::size_t i = 0; i < entries.size(); ++i)
                if (string_of(entries[i], "target") == name)
                    if (auto ok = on.graph(
                            "states/" + id + "/" + list + "/" + std::to_string(i) + "/target", to);
                        !ok)
                        return std::unexpected(ok.error());
        }
        if (string_of(held, "continue") == name)
            if (auto ok = on.graph("states/" + id + "/continue", to); !ok)
                return std::unexpected(ok.error());
    }
    const json start = side_of(on.talk.graph, "start");
    for (std::size_t i = 0; i < start.size(); ++i)
        if (string_of(start[i], "state") == name)
            if (auto ok = on.graph("start/" + std::to_string(i) + "/state", to); !ok)
                return std::unexpected(ok.error());
    if (on.talk.graph.contains("_studio"))
        if (const auto box = json_at(on.talk.graph_text, "_studio/boxes/" + name)) {
            const json held = *box;
            if (auto ok = on.graph("_studio/boxes/" + name, json()); !ok)
                return std::unexpected(ok.error());
            if (auto ok = on.graph("_studio/boxes/" + to, held); !ok)
                return std::unexpected(ok.error());
        }
    return on.done();
}

core::result<edited> set_state(const conversation& talk, const std::string& name,
                               const json& values) {
    const auto state = need_state(talk, name);
    if (!state)
        return std::unexpected(state.error());
    if (auto ok = known_keys(values,
                             {"remember", "continue", "goes_on", "speaker", "expression",
                              "on_enter", "actions", "end", "node", "switch", "entry"},
                             tr("talk.state"));
        !ok)
        return std::unexpected(ok.error());
    if (values.contains("continue") && values.at("continue").is_string())
        if (auto ok = good_target(talk, values.at("continue").get<std::string>()); !ok)
            return std::unexpected(ok.error());
    work on{talk};
    for (const auto& [key, value] : values.items())
        if (auto ok = on.graph("states/" + name + "/" + key, value); !ok)
            return std::unexpected(ok.error());
    return on.done();
}

core::result<edited> set_start(const conversation& talk, const json& rules) {
    if (!rules.is_array() || rules.empty())
        return refuse(tr("talk.start_rules_list_least_one"));
    work on{talk};
    if (auto ok = on.graph("start", rules); !ok)
        return std::unexpected(ok.error());
    return on.done();
}

core::result<edited> set_names(const conversation& talk, const json& values) {
    if (auto ok = known_keys(values, {"inserts", "speakers"}, tr("talk.names")); !ok)
        return std::unexpected(ok.error());
    work on{talk};
    for (const auto& [key, value] : values.items())
        if (!value.is_null() || on.talk.graph.contains(key))
            if (auto ok = on.graph(key, value); !ok)
                return std::unexpected(ok.error());
    return on.done();
}

core::result<edited> set_boxes(const conversation& talk, const json& boxes) {
    for (const auto& [name, at] : boxes.items())
        if (!state_of(talk.graph, name) || !at.is_array() || at.size() != 2 ||
            !at[0].is_number_integer() || !at[1].is_number_integer())
            return refuse(tr("talk.each_box_state_conversation_place"));
    work on{talk};
    if (!on.talk.graph.contains("_studio")) {
        if (auto ok = on.graph("_studio", json{{"boxes", boxes}}); !ok)
            return std::unexpected(ok.error());
    } else {
        if (!on.talk.graph.at("_studio").contains("boxes"))
            if (auto ok = on.graph("_studio/boxes", json::object()); !ok)
                return std::unexpected(ok.error());
        for (const auto& [name, at] : boxes.items())
            if (auto ok = on.graph("_studio/boxes/" + name, at); !ok)
                return std::unexpected(ok.error());
    }
    return on.done();
}

} // namespace starspeed::studio::talk
