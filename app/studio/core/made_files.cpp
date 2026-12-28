#include "studio/core/made_files.h"

#include "studio/core/json_edit.h"
#include "studio/core/trade_page.h"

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

/// What `value`, a tool's "trade_page", says; none where it is not written as it must be.
std::optional<trade_page_sources> trade_sources(const json& value) {
    if (!value.is_object() || value.size() != 2 || !value.contains("words") ||
        !value.contains("pictures") || !value["words"].is_string() ||
        !value["pictures"].is_string())
        return std::nullopt;
    const auto in = [](std::string_view file, std::string_view folder) {
        return file.starts_with(folder) && file.ends_with(".json") &&
               file.size() > folder.size() + 5 && file.find("..") == std::string_view::npos;
    };
    const auto words = value["words"].get<std::string>();
    const auto [file, at] = parts_of(words);
    trade_page_sources out{std::string(file), std::string(at),
                           value["pictures"].get<std::string>()};
    if (!in(out.words_file, "words/") || place_parts(at).empty() ||
        !in(out.pictures_file, "tools/") || out.pictures_file == made_files_path)
        return std::nullopt;
    return out;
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
    if (!doc->is_object() || !doc->contains("tools") || !doc->at("tools").is_array() ||
        doc->size() != (doc->contains("item_list") ? 2u : 1u))
        return wrong("it must be an object with the key \"tools\", whose value is a list, and it "
                     "may have the key \"item_list\".");
    if (doc->contains("item_list")) {
        const auto& list = doc->at("item_list");
        if (!list.is_string() || !list.get<std::string>().ends_with(".lua"))
            return wrong(
                "\"item_list\" must name the script that lists the items' ids, for example "
                "\"items.lua\".");
    }
    std::vector<maker> out;
    for (const auto& one : doc->at("tools")) {
        if (!one.is_object() || !one.contains("run") || !one.at("run").is_string() ||
            !one.contains("writes"))
            return wrong("each tool must have \"run\", a text, and \"writes\", a list of files.");
        maker made{one.at("run").get<std::string>(), {}, {}, {}};
        for (const auto& [key, value] : one.items()) {
            if (key == "run")
                continue;
            if (key == "trade_page") {
                made.trade_page = trade_sources(value);
                if (!made.trade_page)
                    return wrong("\"trade_page\" must say where the tool reads each item's words "
                                 "and picture, as {\"words\": \"words/screens.json#trade/about\", "
                                 "\"pictures\": \"tools/trade_pictures.json\"}.");
                continue;
            }
            if (key != "writes" && key != "reads")
                return wrong("a tool has \"run\", \"writes\", \"reads\" and \"trade_page\", and "
                             "not \"" +
                             key + "\".");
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
            if (one.trade_page && path == trade_page_file && only_items_differ(before, after))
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
