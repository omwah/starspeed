#include "pack/lua_tokens.h"

#include <algorithm>
#include <optional>

namespace starspeed::tools::pack {

namespace {

bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

bool is_name_letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || is_digit(c);
}

/// A part of the script: [from, to).
struct span {
    std::size_t from, to;
};

/// What is in the long bracket that opens at `at` (`[[`, `[=[`), and where the script goes on after
/// it (`next`); nothing where none opens there.
std::optional<span> long_bracket(std::string_view script, std::size_t at, std::size_t& next) {
    if (at >= script.size() || script[at] != '[')
        return std::nullopt;
    const auto second = script.find_first_not_of('=', at + 1);
    if (second == std::string_view::npos || script[second] != '[')
        return std::nullopt;
    const std::size_t level = second - at - 1;
    // (Its end is a `]`, as many `=`, and a `]`.)
    for (auto close = script.find(']', second + 1); close != std::string_view::npos;) {
        const auto after = std::min(script.find_first_not_of('=', close + 1), script.size());
        if (after < script.size() && script[after] == ']' && after - close - 1 == level) {
            next = after + 1;
            return span{second + 1, close};
        }
        close = script.find(']', after);
    }
    next = script.size();
    return span{second + 1, script.size()};
}

} // namespace

std::vector<lua_token> lua_tokens(std::string_view script) {
    std::vector<lua_token> out;
    int line = 1;
    std::size_t at = 0;
    const auto go_to = [&](std::size_t next) {
        next = std::min(next, script.size());
        line += static_cast<int>(std::ranges::count(script.substr(at, next - at), '\n'));
        at = next;
    };
    const auto take = [&](lua_token::kind is, span what, std::size_t next) {
        out.push_back({is, script.substr(what.from, what.to - what.from), line});
        go_to(next);
    };
    while (at < script.size()) {
        const char c = script[at];
        std::size_t next = at + 1;
        if (script.substr(at, 2) == "--") {
            if (!long_bracket(script, at + 2, next))
                next = script.find('\n', at);
            go_to(next);
        } else if (const auto inside = long_bracket(script, at, next)) {
            take(lua_token::kind::text, *inside, next);
        } else if (c == '"' || c == '\'') {
            while (next < script.size() && script[next] != c && script[next] != '\n')
                next += script[next] == '\\' ? 2 : 1;
            next = std::min(next, script.size());
            take(lua_token::kind::text, {at + 1, next}, next + 1);
        } else if (is_name_letter(c)) {
            while (next < script.size() && is_name_letter(script[next]))
                ++next;
            take(is_digit(c) ? lua_token::kind::number : lua_token::kind::name, {at, next}, next);
        } else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            go_to(next);
        } else {
            take(lua_token::kind::sign, {at, next}, next);
        }
    }
    return out;
}

} // namespace starspeed::tools::pack
