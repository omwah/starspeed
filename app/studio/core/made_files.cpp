#include "studio/core/made_files.h"

#include "studio/core/json_edit.h"

#include <algorithm>

namespace starspeed::studio {

namespace {

using json = nlohmann::ordered_json;

/// Whether `path` is one `pattern` (without its `#key`) names.
bool names(std::string_view pattern, std::string_view path) {
    const auto star = pattern.find('*');
    if (star == std::string_view::npos)
        return pattern == path;
    const auto head = pattern.substr(0, star), tail = pattern.substr(star + 1);
    return path.size() >= head.size() + tail.size() && path.starts_with(head) &&
           path.ends_with(tail) &&
           path.substr(head.size(), path.size() - head.size() - tail.size()).find('/') ==
               std::string_view::npos;
}

std::pair<std::string_view, std::string_view> parts_of(std::string_view one) {
    const auto hash = one.find('#');
    return hash == std::string_view::npos ? std::pair{one, std::string_view()}
                                          : std::pair{one.substr(0, hash), one.substr(hash + 1)};
}

} // namespace

core::result<std::vector<maker>> makers_of(const project& pack) {
    const std::string file(made_files_path);
    const auto text = pack.read(file);
    if (!text)
        return std::unexpected(text.error());
    if (!*text)
        return std::vector<maker>{};
    const auto wrong = [&](const std::string& why) {
        return core::fail(
            core::errc::invalid,
            file + ", the list of the files the pack's tools write, cannot be read: " + why +
                " It is written as {\"tools\": [{\"run\": \"python3 "
                "tools/layouts.py\", \"writes\": [\"layouts/chart.json\"], "
                "\"reads\": []}]}.");
    };
    const auto doc = parse_json(**text);
    if (!doc)
        return wrong("it " + doc.error().message + ".");
    if (!doc->is_object() || doc->size() != 1 || !doc->contains("tools") ||
        !doc->at("tools").is_array())
        return wrong("it must be an object with one key, \"tools\", whose value is a list.");
    std::vector<maker> out;
    for (const auto& one : doc->at("tools")) {
        if (!one.is_object() || !one.contains("run") || !one.at("run").is_string() ||
            !one.contains("writes"))
            return wrong("each tool must have \"run\", a text, and \"writes\", a list of files.");
        maker made{one.at("run").get<std::string>(), {}, {}};
        for (const auto& [key, value] : one.items()) {
            if (key == "run")
                continue;
            if (key != "writes" && key != "reads")
                return wrong("a tool has \"run\", \"writes\" and \"reads\", and not \"" + key +
                             "\".");
            if (!value.is_array() || !std::ranges::all_of(value, [](const json& v) {
                    return v.is_string() && !v.get<std::string>().empty();
                }))
                return wrong("\"" + key + "\" must be a list of files.");
            (key == "writes" ? made.writes : made.reads) = value.get<std::vector<std::string>>();
        }
        out.push_back(std::move(made));
    }
    return out;
}

std::optional<std::string> written_by_a_tool(const std::vector<maker>& makers,
                                             const std::string& path, std::string_view before,
                                             std::string_view after) {
    for (const auto& one : makers)
        for (const auto& write : one.writes) {
            const auto [file, key] = parts_of(write);
            if (!names(file, path))
                continue;
            const std::string tail =
                ", which would write over the change. Change what the tool makes it from, then run "
                "the tool in the pack's folder";
            if (key.empty())
                return "it is written by the tool '" + one.run + "'" + tail;
            const auto was = json_at(before, key), is = json_at(after, key);
            if (was.has_value() != is.has_value() || (was && *was != *is))
                return "what it has under \"" + std::string(key) + "\" is written by the tool '" +
                       one.run + "'" + tail;
        }
    return std::nullopt;
}

std::string tool_that_writes(const std::vector<maker>& makers, std::string_view path,
                             std::string_view key) {
    for (const auto& tool : makers)
        for (const auto& write : tool.writes)
            if (const auto [file, only] = parts_of(write);
                names(file, path) && (only.empty() || only == key))
                return tool.run;
    return {};
}

std::vector<std::string> tools_to_run(const std::vector<maker>& makers, const std::string& path) {
    std::vector<std::string> out;
    for (const auto& one : makers)
        if (std::ranges::any_of(one.reads, [&](const std::string& read) {
                return names(parts_of(read).first, path);
            }))
            out.push_back(one.run);
    return out;
}

} // namespace starspeed::studio
