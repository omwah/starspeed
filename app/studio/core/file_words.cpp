#include "studio/core/file_words.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>

namespace starspeed::studio {

namespace {

using json = nlohmann::ordered_json;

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

bool letter(char c) {
    // (A letter of another alphabet is one too.)
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' ||
           static_cast<unsigned char>(c) >= 0x80;
}

} // namespace

/// The most lists and objects one in another that a file is read with, as json_edit.h has it.
constexpr std::size_t deepest_level = 256;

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
            // (Nobody writes a file so, and the place of each value in it would fill the memory.)
            if (levels.size() >= deepest_level)
                return out;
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

bool has_word(std::string_view text, std::string_view word) {
    if (word.empty())
        return false;
    for (auto at = text.find(word); at != std::string_view::npos; at = text.find(word, at + 1))
        if ((at == 0 || !letter(text[at - 1])) &&
            (at + word.size() == text.size() || !letter(text[at + word.size()])))
            return true;
    return false;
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

std::string bare_line(const std::vector<std::string>& lines, int number) {
    const auto at = static_cast<std::size_t>(number - 1);
    if (at >= lines.size())
        return {};
    const auto from = lines[at].find_first_not_of(" \t"), to = lines[at].find_last_not_of(" \t");
    return from == std::string::npos ? std::string() : lines[at].substr(from, to + 1 - from);
}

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

} // namespace starspeed::studio
