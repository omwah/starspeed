#include "games/common/supply/pack_data.h"

#include "core/json_fault.h"
#include "core/words.h"

#include <algorithm>
#include <nlohmann/json.hpp>

namespace starspeed::games::supply {

namespace {

constexpr std::string_view folder = "data/", ending = ".json", schema_ending = ".schema.json";

/// Whether `name` is plain parts with `/` between: letters of ASCII, digits, `.`, `-` and `_`, no
/// part empty or begun with a `.`.
bool plain(std::string_view name) {
    char before = '/';
    for (const char c : name) {
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                            (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!letter && ((c != '.' && c != '/') || before == '/'))
            return false;
        before = c;
    }
    return before != '/';
}

/// Whether the lists and objects of `text` lie deeper in one another than a data file's may: told
/// before it is read, as what goes through a value goes down a call for each level.
bool too_deep(std::string_view text) {
    int depth = 0;
    bool quoted = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quoted) {
            if (c == '\\')
                ++i;
            else if (c == '"')
                quoted = false;
        } else if (c == '"') {
            quoted = true;
        } else if (c == '[' || c == '{') {
            if (++depth > deepest_data)
                return true;
        } else if (c == ']' || c == '}') {
            --depth;
        }
    }
    return false;
}

} // namespace

core::result<std::string> data_path(std::string_view name) {
    std::string path(folder);
    path += name;
    path += ending;
    if (!plain(name) || is_data_schema(path))
        return core::fail(core::errc::invalid, core::tr("pack_data.name", {std::string(name)}));
    return path;
}

std::optional<std::string> data_name(std::string_view path) {
    if (!path.starts_with(folder) || !path.ends_with(ending) || is_data_schema(path) ||
        path.size() <= folder.size() + ending.size())
        return std::nullopt;
    const auto name = path.substr(folder.size(), path.size() - folder.size() - ending.size());
    return plain(name) ? std::optional(std::string(name)) : std::nullopt;
}

bool is_data_schema(std::string_view path) {
    return path.starts_with(folder) && path.ends_with(schema_ending);
}

std::string data_schema_path(std::string_view path) {
    path.remove_suffix(path.ends_with(ending) ? ending.size() : 0);
    return std::string(path) + std::string(schema_ending);
}

std::optional<std::string> data_text_fault(std::string_view path, std::string_view text) {
    const std::string file(path);
    if (too_deep(text))
        return core::tr("pack_data.too_deep", {file, std::to_string(deepest_data)});
    const auto read = nlohmann::json::parse(text, nullptr, false);
    if (read.is_discarded())
        return core::tr("pack_data.not_json", {file, core::json_fault_note(text)});
    if (!read.is_structured())
        return core::tr("pack_data.single_value", {file, core::json_told(read)});
    return std::nullopt;
}

} // namespace starspeed::games::supply
