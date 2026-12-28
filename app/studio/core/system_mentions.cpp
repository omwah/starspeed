#include "studio/core/system_mentions.h"

#include "studio/core/data_edit.h"
#include "studio/core/json_edit.h"
#include "studio/core/made_files.h"
#include "studio/core/resources.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <string_view>

namespace starspeed::studio {

namespace {

using json = nlohmann::ordered_json;

constexpr std::string_view star_map_file = "content/star_map.json";

/// A text or a number of a file.
struct value_in {
    int line = 0;
    std::string text;
    std::vector<std::string> path; ///< the keys and places it is under (a script's has none)
    bool key = false;              ///< the name of a member
    bool number = false;
};

/// The end of the text that begins with the quote at `at` (the place of the closing quote).
std::size_t end_of_text(std::string_view text, std::size_t at) {
    for (std::size_t i = at + 1; i < text.size(); ++i) {
        if (text[i] == '\\')
            ++i;
        else if (text[i] == text[at])
            return i;
    }
    return text.size();
}

/// The values of a JSON file that can be read, in order, each with its line.
std::vector<value_in> values_of(std::string_view text) {
    std::vector<value_in> out;
    struct level {
        bool list = false;
        std::size_t next = 0;
        std::string key;
    };
    std::vector<level> levels;
    int line = 1;
    const auto path = [&] {
        std::vector<std::string> at;
        for (const auto& one : levels)
            at.push_back(one.list ? std::to_string(one.next) : one.key);
        return at;
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\n') {
            ++line;
        } else if (c == '{' || c == '[') {
            levels.push_back({c == '[', 0, {}});
        } else if (c == '}' || c == ']') {
            if (!levels.empty())
                levels.pop_back();
        } else if (c == ',') {
            if (!levels.empty())
                ++levels.back().next;
        } else if (c == '"') {
            const auto end = end_of_text(text, i);
            const auto read = json::parse(text.substr(i, end + 1 - i), nullptr, false);
            value_in one{line, read.is_string() ? read.get<std::string>() : std::string(), {}};
            const auto after = text.find_first_not_of(" \t\r\n", end + 1);
            one.key = !levels.empty() && !levels.back().list && after != std::string_view::npos &&
                      text[after] == ':';
            if (one.key)
                levels.back().key = one.text;
            one.path = path();
            out.push_back(std::move(one));
            i = end;
        } else if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            const auto end = std::min(text.find_first_not_of("-+.eE0123456789", i), text.size());
            out.push_back({line, std::string(text.substr(i, end - i)), path(), false, true});
            i = end - 1;
        }
    }
    return out;
}

/// A script without its comments (its lines stay where they are), and the texts between quotes.
std::string without_comments(std::string_view text, std::vector<value_in>& texts) {
    std::string out;
    int line = 1;
    const auto keep = [&](std::size_t from, std::size_t to, bool shown) {
        for (std::size_t i = from; i < std::min(to, text.size()); ++i) {
            line += text[i] == '\n' ? 1 : 0;
            if (shown || text[i] == '\n')
                out += text[i];
        }
    };
    // (`[[` or `[==[` at `at`: where the text in it begins and ends, and where it is closed.)
    struct brackets {
        std::size_t from, to, end;
    };
    const auto long_text = [&](std::size_t at) -> std::optional<brackets> {
        if (at >= text.size() || text[at] != '[')
            return std::nullopt;
        const auto second = text.find_first_not_of('=', at + 1);
        if (second == std::string_view::npos || text[second] != '[')
            return std::nullopt;
        const auto close = "]" + std::string(second - at - 1, '=') + "]";
        const auto to = std::min(text.find(close, second + 1), text.size());
        return brackets{second + 1, to, std::min(to + close.size(), text.size())};
    };
    for (std::size_t i = 0; i < text.size();) {
        std::size_t end = i + 1;
        bool shown = true;
        if (text.substr(i, 2) == "--") {
            const auto block = long_text(i + 2);
            end = block ? block->end : std::min(text.find('\n', i), text.size());
            shown = false;
        } else if (const auto held = long_text(i)) {
            texts.push_back(
                {line, std::string(text.substr(held->from, held->to - held->from)), {}});
            end = held->end;
        } else if (text[i] == '"' || text[i] == '\'') {
            end = std::min(end_of_text(text, i) + 1, text.size());
            texts.push_back({line, std::string(text.substr(i + 1, end - i - 2)), {}});
        }
        keep(i, end, shown);
        i = end;
    }
    return out;
}

bool letter(char c) {
    // (A letter of another alphabet is one too.)
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' ||
           static_cast<unsigned char>(c) >= 0x80;
}

/// Whether `text` has `word` as a word of its own.
bool has_word(std::string_view text, std::string_view word) {
    if (word.empty())
        return false;
    for (auto at = text.find(word); at != std::string_view::npos; at = text.find(word, at + 1))
        if ((at == 0 || !letter(text[at - 1])) &&
            (at + word.size() == text.size() || !letter(text[at + word.size()])))
            return true;
    return false;
}

/// Whether the whole of `text` is a way the game finds the system `key` (in small letters) by: its
/// name, a file of its own (`systems/slag`), one of its docking places (`slag.dock`), or a
/// conversation's question whether it is the one talked at (`system.is_named:SLAG`).
bool finds(const std::string& text, const std::string& key) {
    if (text.size() < key.size() || text.find('\n') != std::string::npos)
        return false;
    const auto low = in_small_letters(text);
    if (low == key)
        return true;
    // (What a conversation asks: whether the system talked at is the one named.)
    if (constexpr std::string_view asks = "system.is_named:"; low.starts_with(asks))
        return low.substr(asks.size()) == key;
    if (low.starts_with(key + ".") && low.find(' ', key.size()) == std::string::npos)
        return true;
    const auto slash = low.rfind('/');
    return slash != std::string::npos && low.starts_with("systems/") &&
           (low.substr(slash + 1) == key || low.substr(slash + 1).starts_with(key + "."));
}

/// Whether what `one` is under gives something else's name or kind, which may be spelled as a
/// system is and is not one.
bool of_something_else(const value_in& one, bool capital) {
    static const std::set<std::string_view> others{
        "item",   "items", "kind",  "type",     "model", "mesh",   "sprite", "state",
        "target", "sound", "cue",   "colour",   "color", "effect", "id",     "graph",
        "label",  "file",  "sheet", "backdrop", "set",   "clip",   "motion"};
    if (one.key)
        return !capital; // (`"margin": 4` is a member of its own)
    for (auto at = one.path.rbegin(); at != one.path.rend(); ++at)
        if (!std::ranges::all_of(*at, [](char c) { return c >= '0' && c <= '9'; }))
            return others.contains(*at);
    return false;
}

/// Whether the value is under the keys given, one after another, from the top.
bool under(const value_in& one, std::initializer_list<std::string_view> keys) {
    return one.path.size() >= keys.size() && std::equal(keys.begin(), keys.end(), one.path.begin());
}

/// Whether what a file has there belongs to the system and stays in the pack with it.
bool is_own(const std::string& file, const value_in& one, const std::string& key,
            const system_place& place, bool own_layout) {
    const auto its = [&](std::size_t depth) {
        if (one.path.size() <= depth)
            return false;
        const auto low = in_small_letters(one.path[depth]);
        return low == key || low.starts_with(key + ".");
    };
    const auto number = std::to_string(place.index);
    if (file == place.file)
        return under(one, {"systems", number});
    if (file == "prices.json")
        return under(one, {"systems"}) && its(1);
    if (file == "rules/ports.json")
        return under(one, {"ports"}) && its(1);
    if (file == "content/cockpit.json") {
        if (!under(one, {"scenery"}) && !under(one, {"lights"}))
            return false;
        for (std::size_t at = 1; at < one.path.size(); ++at)
            if (its(at))
                return true;
        return false;
    }
    // (Its look on the star map, and the lines to it: an old game that has the system draws them,
    // and a new one that has not leaves them out.)
    if (file == star_map_file)
        return (one.key && under(one, {"systems"}) && one.path.size() == 2 && its(1)) ||
               (!one.key && under(one, {"lines", "list"}) &&
                (one.path.back() == "from" || one.path.back() == "to"));
    if (file == "content/screen_words.json")
        return under(one, {"system_page", "descriptions", number});
    if (file == "words/screens.json")
        return under(one, {"systems", number}) || under(one, {"names", "systems", number});
    return own_layout;
}

/// Whether a value of a JSON file says a system by its number.
bool says_a_number(const value_in& one) {
    if (one.path.empty())
        return false;
    const auto& name = one.path.back();
    if (one.number)
        return name == "system" && one.text.find('.') == std::string::npos;
    if (one.key)
        return false;
    // (What a conversation asks of: `ebb.place` is the system talked at.)
    static const std::regex counted(R"((^|\.)system\.[0-9]+(\.|$))");
    if (name == "var" && (one.text.ends_with(".place") || one.text.ends_with(".system") ||
                          one.text == "place" || one.text == "system"))
        return true;
    return std::regex_search(one.text, counted);
}

std::vector<std::string> lines_of(std::string_view text) {
    std::vector<std::string> out(1);
    for (const char c : text)
        if (c == '\n')
            out.emplace_back();
        else if (c != '\r')
            out.back() += c;
    return out;
}

/// The line `number` (from 1) without the blanks about it.
std::string bare_line(const std::vector<std::string>& lines, int number) {
    const auto at = static_cast<std::size_t>(number - 1);
    if (at >= lines.size())
        return {};
    const auto from = lines[at].find_first_not_of(" \t"), to = lines[at].find_last_not_of(" \t");
    return from == std::string::npos ? std::string() : lines[at].substr(from, to + 1 - from);
}

/// The number, from 0, of the system that a text of the game's own says: a conversation's action
/// `rename_system:4:rescued` or a variable `system.4.kind`.
std::optional<std::size_t> number_said(const std::string& text) {
    static const std::regex form(
        R"(^(?:rename_system:([0-9]{1,6}):|(?:hs_)?system\.([0-9]{1,6})\.))");
    std::smatch found;
    if (!std::regex_search(text, found, form))
        return std::nullopt;
    return std::stoul(found[1].matched ? found[1].str() : found[2].str());
}

/// Whether a script puts such a text together with a number it has elsewhere: `"system." .. n`,
/// `("system.%d.kind"):format(n)`.
bool lacks_its_number(const std::string& text) {
    static const std::regex form(R"((^|[^A-Za-z_])(rename_system:|(hs_)?system\.)(%|$))");
    return std::regex_search(text, form);
}

/// The lines of a script (without its comments) that hold a system against a bare number or give
/// one: `e.system == 4`, `system = 4`, `system_visited(4)`; the same with a name that the script
/// gives a bare number (`local HAVEN = 0`, `places = { haven = 0 }`) or the system
/// (`local here = e.system`); and those that look something up by a system's number
/// (`tolls[e.system]`). `e.system < 0` asks whether there is a system at all.
void number_lines(const std::string& file, const std::string& script,
                  std::vector<system_mention>& out) {
    constexpr std::size_t longest = 2000; // (a longer line is a program's, and long to search)
    const auto lines = lines_of(script);
    const auto each = [](const std::string& line, const std::regex& form, const auto& take) {
        for (auto at = std::sregex_iterator(line.begin(), line.end(), form);
             at != std::sregex_iterator(); ++at)
            take(*at);
    };
    const auto last_part = [](const std::string& name) {
        const auto dot = name.find_last_of(".:");
        return dot == std::string::npos ? name : name.substr(dot + 1);
    };
    std::set<std::string> numbers, systems{"place"};
    const auto is_system = [&](const std::string& name) {
        const auto last = last_part(name);
        return last.find("system") != std::string::npos || systems.contains(last);
    };
    const auto is_number = [&](const std::string& value) {
        return std::ranges::all_of(value, [](char c) { return c >= '0' && c <= '9'; }) ||
               numbers.contains(last_part(value));
    };
    static const std::regex given(R"(([A-Za-z_]\w*)\s*=\s*[0-9]+(?=\s|[;,}]|$))");
    static const std::regex several(R"(\blocal\s+(\w+(?:\s*,\s*\w+)+)\s*=\s*[0-9]+\s*,)");
    static const std::regex name(R"(\w+)");
    static const std::regex kept(
        R"(([A-Za-z_]\w*)\s*=\s*([\w.:]+)\s*(?:\(\s*\))?\s*(?=;|,|$|\bend\b))");
    for (const auto& line : lines) {
        if (line.size() > longest || line.find('=') == std::string::npos)
            continue;
        each(line, given, [&](const std::smatch& one) { numbers.insert(one[1]); });
        each(line, several, [&](const std::smatch& one) {
            each(one[1], name, [&](const std::smatch& word) { numbers.insert(word[0]); });
        });
        each(line, kept, [&](const std::smatch& one) {
            if (is_system(one[2]))
                systems.insert(one[1]);
        });
    }
    // (`system`, `e.system`, `ship_system()`, `v["story.place"]`, then what it is held against.)
    static const std::regex held(
        R"(([\w.:]+)(?:\s*\([^()]*\))?["'\]]*\s*(?:==|~=|<=|>=|<|>|=)\s*([\w.:]+)(?![\w.:]))");
    static const std::regex asked(R"(\bsystem_\w+\s*\(\s*([\w.]+)\s*[,)])");
    static const std::regex looked_up(R"(\[\s*([\w.:]+)\s*(?:\(\s*\))?\s*\])");
    static const std::regex whether_any(R"((<|>=)\s*0(?![\w.]))");
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].size() > longest)
            continue;
        const auto line = std::regex_replace(lines[i], whether_any, "$1 none");
        bool any = false;
        each(line, held, [&](const std::smatch& one) {
            any = any || (is_system(one[1]) && is_number(one[2])) ||
                  (is_number(one[1]) && is_system(one[2]));
        });
        each(line, asked, [&](const std::smatch& one) { any = any || is_number(one[1]); });
        each(line, looked_up, [&](const std::smatch& one) { any = any || is_system(one[1]); });
        const int number = static_cast<int>(i) + 1;
        if (any)
            out.push_back({file, number, bare_line(lines, number), false, false, {}});
    }
}

/// The places of a file that say a system by its cluster and its number there, as a scene does
/// (`"at": {"cluster": 1, "index": 3}`): the lines of those that are `place`.
std::vector<int> lines_that_place(const std::vector<value_in>& values, const system_place& place) {
    std::map<std::vector<std::string>, std::pair<bool, int>> held; // (its cluster, its line)
    const auto inside = [](const value_in& one) {
        return std::vector<std::string>(one.path.begin(), one.path.end() - 1);
    };
    for (const auto& one : values)
        if (one.number && one.path.size() > 1 && one.path[one.path.size() - 2] == "at") {
            if (one.path.back() == "cluster" && one.text == std::to_string(place.cluster))
                held[inside(one)].first = true;
            if (one.path.back() == "index" && one.text == std::to_string(place.index))
                held[inside(one)].second = one.line;
        }
    std::vector<int> out;
    for (const auto& [at, said] : held)
        if (said.first && said.second > 0)
            out.push_back(said.second);
    std::ranges::sort(out);
    return out;
}

/// Whether `one` is what a cluster's file calls one of its systems. (That of another system does
/// not mention this one, though it may be spelled alike.)
bool names_a_system(const std::string& file, const value_in& one) {
    return file.starts_with("clusters/") && one.path.size() > 2 && one.path[0] == "systems" &&
           (one.path[2] == "name" || one.path[2] == "id" || one.path[2] == "formerly");
}

/// The start of a long text, on one line.
std::string shortened(std::string text) {
    for (auto& c : text)
        if (c == '\n' || c == '\r')
            c = ' ';
    constexpr std::size_t most = 160;
    if (text.size() > most) {
        auto at = most;
        while (at > 0 && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80)
            --at;
        text = text.substr(0, at) + "...";
    }
    return text;
}

} // namespace

core::result<system_mentions> mentions_of(const project& pack, const held_game& game,
                                          const system_place& place) {
    const auto& system = place.in(game);
    const auto key = in_small_letters(system.key()), called = in_small_letters(system.name);
    const auto makers = makers_of(pack);
    if (!makers)
        return std::unexpected(makers.error());
    system_mentions out;
    for (const auto& file : pack.files()) {
        if (!is_read(file))
            continue;
        const auto text = pack.read(file);
        if (!text)
            return std::unexpected(text.error());
        if (!*text)
            continue;
        std::vector<value_in> values;
        bool own_layout = false;
        const bool script = file.ends_with(".lua");
        if (script) {
            const auto bare = without_comments(**text, values);
            number_lines(file, bare, out.numbers);
            for (auto& one : out.numbers)
                if (one.file == file)
                    one.made_by = tool_that_writes(*makers, file, {});
        } else {
            const auto doc = parse_json(**text);
            if (!doc)
                return core::fail(core::errc::invalid, "The studio cannot look for the system in " +
                                                           file +
                                                           ", because the file cannot be read (" +
                                                           doc.error().message + ").");
            values = values_of(**text);
            own_layout = file.starts_with("bodies/") && doc->is_object() &&
                         doc->contains("system") && doc->at("system").is_string() &&
                         in_small_letters(doc->at("system").get<std::string>()) == key;
        }
        const auto lines = lines_of(**text);
        const bool shown = file.starts_with("words/") || file.starts_with("dialog/");
        if (!script)
            for (const int line : lines_that_place(values, place))
                out.named.push_back({file, line, shortened(bare_line(lines, line)), false, false,
                                     tool_that_writes(*makers, file, {})});
        for (const auto& one : values) {
            const bool own = !script && is_own(file, one, key, place, own_layout);
            // (The rest of the star map's look, as the shape "star" or the picture "suns/slag",
            // names no system.)
            if (!own && (names_a_system(file, one) || file == star_map_file))
                continue;
            const auto made_by = tool_that_writes(
                *makers, file, one.path.empty() ? std::string_view() : one.path.front());
            const system_mention by_number{file,  one.line, shortened(bare_line(lines, one.line)),
                                           false, false,    made_by};
            if (const auto number = one.number ? std::nullopt : number_said(one.text)) {
                // (Which cluster's it is, is known only where there is one.)
                if (*number == place.index)
                    (game.clusters.size() == 1 ? out.named : out.numbers).push_back(by_number);
            } else if (script ? lacks_its_number(one.text)
                              : !own && says_a_number(one) && !file.starts_with("clusters/")) {
                if (std::ranges::none_of(out.numbers, [&](const system_mention& told) {
                        return told.file == file && told.line == one.line;
                    }))
                    out.numbers.push_back(by_number);
            }
            if (one.number)
                continue;
            // (By the name shown nothing finds it once it has an id, unless the two are alike.
            // Words may say either: the id is most often the name it had.)
            const bool capital = one.text.starts_with(system.key()) || one.text == system.name;
            const bool found =
                finds(one.text, key) &&
                (script || own || one.text.size() > key.size() || !of_something_else(one, capital));
            const bool said =
                !one.key && (has_word(one.text, system.name) || has_word(one.text, system.key()) ||
                             (one.text.size() == called.size() && called != key &&
                              in_small_letters(one.text) == called));
            if (!found && !said)
                continue;
            out.named.push_back({file, one.line, shortened(one.text),
                                 !found || (shown && one.text == system.name), own, made_by});
        }
    }
    return out;
}

std::string not_looked_for() {
    return "The studio cannot find every mention. It does not find a number that a script gets "
           "from "
           "a list, a function, another script or a calculation, a number that the pack's own data "
           "holds under a key other than system, or a name that a script puts together as it runs. "
           "Comments are not looked at.";
}

} // namespace starspeed::studio
