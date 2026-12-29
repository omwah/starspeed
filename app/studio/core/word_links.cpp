#include "studio/core/word_links.h"

#include "core/utf8.h"
#include "studio/core/hold_slots.h"
#include "studio/core/json_edit.h"
#include "studio/core/strings.h"

#include <algorithm>
#include <map>
#include <optional>
#include <utility>

namespace starspeed::studio {

namespace {

using json = nlohmann::ordered_json;

/// A text between quotes in a script.
struct quoted {
    std::size_t at = 0, size = 0; ///< with its quotes
    std::string words;
};

/// What a script means by `written`, the inside of a text in quotes: `\\` with a letter, a sign,
/// the number of a byte or a line's end after it stands for something else. Any other is left as it
/// is.
std::string without_escapes(std::string_view written) {
    constexpr std::string_view letters = "abfnrtv\\\"'\n", meant = "\a\b\f\n\r\t\v\\\"'\n";
    const auto digit = [&](std::size_t at) {
        return at < written.size() && written[at] >= '0' && written[at] <= '9';
    };
    std::string out;
    for (std::size_t i = 0; i < written.size(); ++i) {
        if (written[i] != '\\' || i + 1 >= written.size()) {
            out += written[i];
            continue;
        }
        if (const auto found = letters.find(written[i + 1]); found != std::string_view::npos) {
            out += meant[found];
            ++i;
            continue;
        }
        int value = 0;
        std::size_t end = i + 1;
        while (end < i + 4 && digit(end))
            value = value * 10 + (written[end++] - '0');
        if (end == i + 1 || value > 255) {
            out += written[i];
            continue;
        }
        out += static_cast<char>(value);
        i = end - 1;
    }
    // (Bytes that are no text are left as the script writes them.)
    return core::utf8_text(out) ? out : std::string(written);
}

/// `words` in quotes as a script has them. (Letters of other alphabets stay as they are: a script
/// knows no `\u00e9`.)
std::string in_quotes(const std::string& words) {
    std::string out = "\"";
    for (const char c : words) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\')
            out += {'\\', c};
        else if (c == '\n')
            out += "\\n";
        else if (byte < 0x20 || byte == 0x7f) // (always three digits: another may follow)
            out += {'\\', static_cast<char>('0' + byte / 100),
                    static_cast<char>('0' + byte / 10 % 10), static_cast<char>('0' + byte % 10)};
        else
            out += c;
    }
    return out + '"';
}

std::vector<quoted> quoted_in(std::string_view text) {
    std::vector<quoted> out;
    // (Where the long text or comment that begins with `[[` or `[=[` at `at` ends; `at`: none.)
    const auto long_end = [&](std::size_t at) {
        if (at >= text.size() || text[at] != '[')
            return at;
        const auto second = text.find_first_not_of('=', at + 1);
        if (second == std::string_view::npos || text[second] != '[')
            return at;
        const auto close = "]" + std::string(second - at - 1, '=') + "]";
        const auto end = text.find(close, second + 1);
        return end == std::string_view::npos ? text.size() : end + close.size();
    };
    for (std::size_t i = 0; i < text.size();) {
        if (text.substr(i, 2) == "--") {
            const auto end = long_end(i + 2);
            i = end > i + 2 ? end : std::min(text.find('\n', i), text.size());
        } else if (const auto end = long_end(i); end > i) {
            i = end;
        } else if (text[i] == '"' || text[i] == '\'') {
            auto close = i + 1;
            while (close < text.size() && text[close] != text[i])
                close += text[close] == '\\' ? 2 : 1;
            if (close >= text.size())
                break;
            const auto whole = text.substr(i, close + 1 - i);
            out.push_back({i, whole.size(), without_escapes(whole.substr(1, whole.size() - 2))});
            i = close + 1;
        } else {
            ++i;
        }
    }
    return out;
}

bool is_script(std::string_view file) {
    return file.ends_with(".lua");
}

constexpr std::string_view script_place = "text ";

std::string joined(const std::string& at, std::string_view part) {
    return at.empty() ? std::string(part) : at + "/" + std::string(part);
}

/// A text found, with what the `*` of its pattern stand for (each in the words it may be called
/// by) and the rest of its place after the pattern.
struct found_text {
    std::string at, words;
    std::vector<std::vector<std::string>> stars;
    std::vector<std::string> rest;
};

/// Calls `take(name, held, names)` with each thing in `doc`: its key or number, and what else a
/// place may call it.
template <class Take> void each_in(const json& doc, const Take& take) {
    if (doc.is_object())
        for (const auto& [key, held] : doc.items())
            take(place_part(key), held, std::vector<std::string>{key});
    if (doc.is_array())
        for (std::size_t i = 0; i < doc.size(); ++i) {
            std::vector<std::string> names;
            if (doc[i].is_object())
                if (const auto id = doc[i].find("id"); id != doc[i].end() && id->is_string())
                    names.push_back(id->get<std::string>());
            names.push_back(std::to_string(i));
            take(std::to_string(i), doc[i], names);
        }
}

/// The part of `doc` that a place calls `name`: the thing and its key or number.
std::optional<std::pair<std::string, const json*>> part_named(const json& doc,
                                                              const std::string& name) {
    if (doc.is_object()) {
        const auto found = doc.find(name);
        return found == doc.end() ? std::nullopt
                                  : std::optional(std::pair{place_part(name), &*found});
    }
    std::optional<std::pair<std::string, const json*>> out;
    if (doc.is_array())
        for (std::size_t i = 0; i < doc.size() && !out; ++i)
            if (std::to_string(i) == name)
                out = std::pair{name, &doc[i]};
    if (doc.is_array() && !out)
        for (const char* const key : {"id", "name"})
            for (std::size_t i = 0; i < doc.size() && !out; ++i)
                if (doc[i].is_object() && doc[i].contains(key) && doc[i][key] == name)
                    out = std::pair{std::to_string(i), &doc[i]};
    return out;
}

void collect(const json& doc, const std::vector<std::string>& parts, std::size_t next,
             found_text& so_far, std::vector<found_text>& out) {
    if (next >= parts.size() && doc.is_string()) {
        out.push_back(so_far);
        out.back().words = doc.get<std::string>();
        return;
    }
    const auto go = [&](const std::string& name, const json& held, auto&& before, auto&& after) {
        const auto was = so_far.at;
        so_far.at = joined(was, name);
        before();
        collect(held, parts, next + 1, so_far, out);
        after();
        so_far.at = was;
    };
    if (next < parts.size() && parts[next] != "*") {
        if (const auto held = part_named(doc, parts[next]))
            go(held->first, *held->second, [] {}, [] {});
        return;
    }
    each_in(doc,
            [&](const std::string& name, const json& held, const std::vector<std::string>& names) {
                if (next < parts.size())
                    go(
                        name, held, [&] { so_far.stars.push_back(names); },
                        [&] { so_far.stars.pop_back(); });
                else
                    go(
                        name, held, [&] { so_far.rest.push_back(names.back()); },
                        [&] { so_far.rest.pop_back(); });
            });
}

std::vector<found_text> find_texts(const json& doc, std::string_view pattern) {
    std::vector<found_text> out;
    found_text start;
    collect(doc, place_parts(pattern), 0, start, out);
    return out;
}

/// The text of `doc` at the place of `pattern` that `one`, found by the pattern's pair, stands for.
std::optional<std::string> other_place(const json& doc, std::string_view pattern,
                                       const found_text& one) {
    auto parts = place_parts(pattern);
    parts.insert(parts.end(), one.rest.begin(), one.rest.end());
    std::vector<std::pair<std::string, const json*>> at{{std::string(), &doc}};
    std::size_t star = 0;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        std::vector<std::string> names{parts[i]};
        if (parts[i] == "*" && i + one.rest.size() < parts.size() && star < one.stars.size())
            names = one.stars[star++];
        std::optional<std::pair<std::string, const json*>> next;
        for (const auto& name : names)
            if (!next)
                next = part_named(*at.back().second, name);
        if (!next)
            return std::nullopt;
        at.emplace_back(joined(at.back().first, next->first), next->second);
    }
    return at.back().second->is_string() ? std::optional(at.back().first) : std::nullopt;
}

void differ(const json& was, const json& now, const std::string& at, std::vector<difference>& out) {
    if (was == now)
        return;
    if (was.is_string() && now.is_string()) {
        out.push_back({at, true, was.get<std::string>(), now.get<std::string>()});
    } else if (was.is_object() && now.is_object()) {
        for (const auto& [key, held] : was.items())
            if (now.contains(key))
                differ(held, now[key], joined(at, place_part(key)), out);
            else
                out.push_back({joined(at, place_part(key)), false, {}, {}});
        for (const auto& [key, held] : now.items())
            if (!was.contains(key))
                out.push_back({joined(at, place_part(key)), false, {}, {}});
    } else if (was.is_array() && now.is_array() && was.size() == now.size()) {
        for (std::size_t i = 0; i < was.size(); ++i)
            differ(was[i], now[i], joined(at, std::to_string(i)), out);
    } else {
        // (What is in a longer or shorter list is not known to be in its place.)
        out.push_back({at, false, {}, {}});
    }
}

} // namespace

std::vector<word_link> links_of(const std::vector<maker>& makers,
                                const std::vector<std::pair<std::string, std::string>>& same_words,
                                const file_text& read) {
    std::map<std::string, json, std::less<>> docs;
    const auto doc_of = [&](std::string_view file) -> const json& {
        const auto found = docs.find(file);
        if (found != docs.end())
            return found->second;
        const auto* const text = read(std::string(file));
        auto parsed = text ? parse_json(*text) : core::result<json>(json());
        return docs.emplace(std::string(file), parsed ? std::move(*parsed) : json()).first->second;
    };
    std::vector<word_link> out;
    for (const auto& [one, other] : same_words) {
        const auto [file, at] = parts_of_place(one);
        const auto [to_file, to_at] = parts_of_place(other);
        const auto &doc = doc_of(file), &to_doc = doc_of(to_file);
        for (const auto& held : find_texts(doc, at))
            if (const auto there = other_place(to_doc, to_at, held))
                out.push_back({{std::string(file), held.at}, {std::string(to_file), *there}, {}});
    }
    for (const auto& tool : makers) {
        std::vector<std::string> targets;
        for (const auto& [from, to] : tool.words)
            if (std::ranges::find(targets, to) == targets.end())
                targets.push_back(to);
        for (const auto& target : targets) {
            std::map<std::string, std::vector<word_at>> sources;
            for (const auto& [from, to] : tool.words) {
                if (to != target)
                    continue;
                const auto [file, at] = parts_of_place(from);
                for (auto& held : find_texts(doc_of(file), at)) {
                    auto& same = sources[held.words];
                    if (word_at place{std::string(file), held.at};
                        std::ranges::find(same, place) == same.end())
                        same.push_back(std::move(place));
                }
            }
            const auto [file, at] = parts_of_place(target);
            const auto* const text = read(std::string(file));
            if (!text)
                continue;
            std::map<std::string, std::vector<word_at>> there;
            for (auto& [place, words] : texts_at(file, *text, at))
                there[words].push_back({std::string(file), place});
            for (const auto& [words, places] : sources) {
                const auto found = there.find(words);
                if (words.empty() || found == there.end() || found->second.size() != places.size())
                    continue;
                for (std::size_t i = 0; i < places.size(); ++i)
                    out.push_back({places[i], found->second[i], tool.run});
            }
        }
    }
    return out;
}

std::vector<std::pair<std::string, std::string>>
texts_at(std::string_view file, std::string_view text, std::string_view pattern) {
    std::vector<std::pair<std::string, std::string>> out;
    if (is_script(file)) {
        for (auto& one : quoted_in(text))
            out.emplace_back(std::string(script_place) + std::to_string(out.size() + 1),
                             std::move(one.words));
        return out;
    }
    const auto doc = parse_json(text);
    if (!doc)
        return out;
    for (auto& one : find_texts(*doc, pattern))
        out.emplace_back(std::move(one.at), std::move(one.words));
    return out;
}

std::optional<std::string> text_at(std::string_view file, std::string_view text,
                                   std::string_view at) {
    if (is_script(file)) {
        for (auto& [place, words] : texts_at(file, text))
            if (place == at)
                return std::move(words);
        return std::nullopt;
    }
    const auto held = json_at(text, at);
    return held && held->is_string() ? std::optional(held->get<std::string>()) : std::nullopt;
}

core::result<std::string> with_text_at(std::string_view file, std::string_view text,
                                       std::string_view at, const std::string& words) {
    if (!is_script(file))
        return json_set(text, at, words);
    std::size_t number = 0;
    for (const auto& one : quoted_in(text))
        if (std::string(script_place) + std::to_string(++number) == at)
            return std::string(text.substr(0, one.at)) + in_quotes(words) +
                   std::string(text.substr(one.at + one.size));
    return core::fail(core::errc::not_found, tr("word_links.there_no", {std::string(at)}));
}

std::vector<difference> differences(std::string_view before, std::string_view after) {
    const auto was = parse_json(before), now = parse_json(after);
    std::vector<difference> out;
    if (was && now)
        differ(*was, *now, {}, out);
    else if (before != after)
        out.push_back({});
    return out;
}

bool only_copied_words_differ(const maker& tool, std::string_view path, std::string_view before,
                              std::string_view after) {
    bool copies = false;
    std::vector<difference> left;
    for (const auto& [from, to] : tool.words) {
        const auto [file, at] = parts_of_place(to);
        if (file != path)
            continue;
        if (is_script(path)) {
            const auto bare = [](std::string_view text) {
                std::string out;
                std::size_t next = 0;
                for (const auto& one : quoted_in(text)) {
                    out += std::string(text.substr(next, one.at - next)) + "\"\"";
                    next = one.at + one.size;
                }
                return out + std::string(text.substr(next));
            };
            return bare(before) == bare(after);
        }
        if (!std::exchange(copies, true))
            left = differences(before, after);
        std::erase_if(left, [&](const difference& one) {
            return one.words && touches(at, "", one.at) &&
                   place_parts(one.at).size() >= place_parts(at).size();
        });
    }
    // (What the engine room says of its empty sockets has a part's name in it.)
    if (tool.socket_words && path == engine_room_file) {
        if (!std::exchange(copies, true))
            left = differences(before, after);
        std::erase_if(left, [](const difference& one) {
            return one.words && touches("board/*/empty_about", "", one.at);
        });
    }
    return copies && left.empty();
}

bool touches(std::string_view pattern, std::string_view path, std::string_view at) {
    const auto [file, place] = parts_of_place(pattern);
    // (A pattern that is a place alone is of any file.)
    const bool alone = path.empty();
    if (!alone && !names_path(file, path))
        return false;
    const auto wanted = place_parts(alone ? pattern : place), is = place_parts(at);
    for (std::size_t i = 0; i < std::min(wanted.size(), is.size()); ++i)
        if (wanted[i] != "*" && wanted[i] != is[i])
            return false;
    return true;
}

} // namespace starspeed::studio
