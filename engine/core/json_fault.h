#pragma once
// Where a text that is not JSON goes wrong, told so that a person can find the place: the line,
// the column and the words around it; and a value that is refused, told in a few words. Shared by
// the readers of a game's and a pack's files.

#include "core/words.h"

#include <algorithm>
#include <cstddef>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace starspeed::core {

/// The part of a line of `text` near the byte `at` (counted from 0), cut to a short run: some
/// words before it and a few after, on one line, with the ends marked by "..." where it is cut.
inline std::string json_excerpt(std::string_view text, std::size_t at) {
    constexpr std::size_t before = 24, after = 10;
    at = std::min(at, text.empty() ? std::size_t{0} : text.size() - 1);
    std::size_t from = at, to = at;
    while (from > 0 && at - from < before && text[from - 1] != '\n')
        --from;
    while (to < text.size() && to - at < after && text[to] != '\n')
        ++to;
    std::string out(text.substr(from, to - from));
    while (!out.empty() && (out.back() == '\r'))
        out.pop_back();
    const bool cut_front = from > 0 && text[from - 1] != '\n';
    const bool cut_back = to < text.size() && text[to] != '\n';
    return (cut_front ? "..." : "") + out + (cut_back ? "..." : "");
}

/// A value of a file as a message tells it: short, however long or deep the value is. A text is
/// cut after 40 bytes, a list of at most four plain values is told whole, and any other list or
/// object by its size.
template <typename Json> std::string json_told(const Json& value) {
    const auto plain = [](const Json& one) {
        const auto* text = one.template get_ptr<const std::string*>();
        if (!text || text->size() <= 40)
            return one.dump(-1, ' ', false, Json::error_handler_t::replace);
        std::size_t end = 40;
        while (end > 0 && (static_cast<unsigned char>((*text)[end]) & 0xC0) == 0x80)
            --end; // (not within a character)
        const auto cut =
            Json(text->substr(0, end)).dump(-1, ' ', false, Json::error_handler_t::replace);
        return cut.substr(0, cut.size() - 1) + "...\"";
    };
    if (!value.is_structured())
        return plain(value);
    if (value.empty())
        return value.is_array() ? "[]" : "{}";
    if (value.is_object())
        return core::tr("json_fault.object", {std::to_string(value.size()),
                                              (value.size() == 1 ? core::tr("json_fault.key")
                                                                 : core::tr("json_fault.keys"))});
    if (value.size() > 4 || std::any_of(value.begin(), value.end(),
                                        [](const Json& one) { return one.is_structured(); }))
        return core::tr("json_fault.list", {std::to_string(value.size()),
                                            (value.size() == 1 ? core::tr("json_fault.value")
                                                               : core::tr("json_fault.values"))});
    std::string out;
    for (const auto& one : value)
        out += (out.empty() ? "[" : ",") + plain(one);
    return out + "]";
}

/// What to add after "is not JSON" for `text`, which a JSON parser refused: " (line 3, column 7,
/// <what the parser says>, near `<the words there>`)". Empty when `text` is JSON after all.
inline std::string json_fault_note(std::string_view text) {
    try {
        [[maybe_unused]] const auto parsed = nlohmann::json::parse(text.begin(), text.end());
        return {};
    } catch (const nlohmann::json::parse_error& bad) {
        // (`byte` counts the characters the parser had read when it stopped, from 1.)
        const std::size_t read = std::min<std::size_t>(bad.byte, text.size());
        std::size_t line = 1, column = 0;
        for (std::size_t i = 0; i < read; ++i) {
            if (text[i] == '\n') {
                ++line;
                column = 0;
            } else {
                ++column;
            }
        }
        // The parser's own words, after its "parse error at line L, column C: ".
        std::string what = bad.what();
        if (const auto at = what.find("parse error"); at != std::string::npos)
            if (const auto colon = what.find(": ", at); colon != std::string::npos)
                what = what.substr(colon + 2);
        std::string out = core::tr(
            "json_fault.line_column",
            {std::to_string(line), std::to_string(std::max<std::size_t>(column, 1)), what});
        if (!text.empty())
            out += ", near `" + json_excerpt(text, read == 0 ? 0 : read - 1) + "`";
        return out + ")";
    } catch (const nlohmann::json::exception& bad) {
        // (A number past any a double holds, 1e999, is refused as out of range, not as a parse
        // error: told in the parser's words, without its number of the exception.)
        std::string what = bad.what();
        if (const auto at = what.find("] "); at != std::string::npos)
            what = what.substr(at + 2);
        // (The parser echoes the number whole, which may be thousands of digits: it is cut to a
        // short run, as the words near a parse error are.)
        if (const auto quote = what.find('\''); quote != std::string::npos) {
            const auto close = what.rfind('\'');
            const auto token = what.substr(quote + 1, close > quote ? close - quote - 1 : 0);
            if (token.size() > 24)
                what = what.substr(0, quote + 1) + token.substr(0, 24) + "...'";
        }
        if (what.size() > 120)
            what = what.substr(0, 117) + "...";
        return " (" + what + ")";
    }
}

} // namespace starspeed::core
