#include "studio/core/made_files.h"

#include "studio/core/hold_slots.h"
#include "studio/core/json_edit.h"
#include "studio/core/trade_page.h"
#include "studio/core/word_links.h"

#include <algorithm>

namespace starspeed::studio {

namespace {

using json = nlohmann::ordered_json;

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
    const auto [file, at] = parts_of_place(words);
    trade_page_sources out{std::string(file), std::string(at),
                           value["pictures"].get<std::string>()};
    if (!in(out.words_file, "words/") || place_parts(at).empty() ||
        !in(out.pictures_file, "tools/") || out.pictures_file == made_files_path)
        return std::nullopt;
    return out;
}

/// `value` as pairs of places, each a file of the pack with `#place` after it or alone; none where
/// it is not written so.
std::optional<std::vector<std::pair<std::string, std::string>>> pairs_of_places(const json& value) {
    if (!value.is_array())
        return std::nullopt;
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& one : value) {
        if (!one.is_array() || one.size() != 2 || !one[0].is_string() || !one[1].is_string())
            return std::nullopt;
        const auto from = one[0].get<std::string>(), to = one[1].get<std::string>();
        for (const auto& place : {from, to}) {
            const auto [file, at] = parts_of_place(place);
            if (file.empty() || file.find("..") != std::string_view::npos ||
                (at.empty() && place.find('#') != std::string::npos) ||
                (file.ends_with(".json") ? false : !file.ends_with(".lua") || !at.empty()))
                return std::nullopt;
        }
        if (!from.contains(".json#"))
            return std::nullopt;
        out.emplace_back(from, to);
    }
    return out;
}

/// What the pack's list says.
struct list {
    std::vector<maker> tools;
    std::vector<std::pair<std::string, std::string>> same_words;
    std::vector<word_room> rooms;
};

/// `value` as the rooms words have; none where it is not written so.
std::optional<std::vector<word_room>> rooms_of(const json& value) {
    if (!value.is_array())
        return std::nullopt;
    const auto whole = [](const json& one, const char* key, int least, int usual) {
        const auto held = one.find(key);
        if (held == one.end())
            return usual;
        const bool good = held->is_number_integer() && *held >= least && *held <= 100000;
        return good ? held->get<int>() : -1;
    };
    std::vector<word_room> out;
    for (const auto& one : value) {
        if (!one.is_object())
            return std::nullopt;
        for (const auto& [key, held] : one.items())
            if (key != "words" && key != "font" && key != "size" && key != "width" &&
                key != "lines")
                return std::nullopt;
        for (const char* const key : {"words", "font"})
            if (!one.contains(key) || !one[key].is_string())
                return std::nullopt;
        word_room made{one["words"].get<std::string>(), one["font"].get<std::string>(),
                       whole(one, "size", 0, 0), whole(one, "width", 1, -1),
                       whole(one, "lines", 1, 1)};
        if (parts_of_place(made.words).second.empty() || made.size < 0 || made.width < 0 ||
            made.lines < 0)
            return std::nullopt;
        out.push_back(std::move(made));
    }
    return out;
}

std::unexpected<core::error> wrong(const std::string& why) {
    return core::fail(core::errc::invalid,
                      std::string(made_files_path) +
                          ", the list of the files the pack's tools write, cannot be read: " + why +
                          " It is written as {\"tools\": [{\"run\": \"python3 "
                          "tools/layouts.py\", \"writes\": [\"layouts/chart.json\"], "
                          "\"reads\": []}]}.");
}

core::result<list> list_of(const project& pack) {
    const std::string file(made_files_path);
    const auto text = pack.read(file);
    if (!text)
        return std::unexpected(text.error());
    if (!*text)
        return list{};
    const auto doc = parse_json(**text);
    if (!doc)
        return wrong("it " + doc.error().message + ".");
    if (!doc->is_object() || !doc->contains("tools") || !doc->at("tools").is_array() ||
        doc->size() != 1u + (doc->contains("item_list") ? 1u : 0u) +
                           (doc->contains("same_words") ? 1u : 0u) +
                           (doc->contains("word_rooms") ? 1u : 0u))
        return wrong("it must be an object with the key \"tools\", whose value is a list, and it "
                     "may have the keys \"item_list\", \"same_words\" and \"word_rooms\".");
    if (doc->contains("item_list")) {
        const auto& list = doc->at("item_list");
        if (!list.is_string() || !list.get<std::string>().ends_with(".lua"))
            return wrong(
                "\"item_list\" must name the script that lists the items' ids, for example "
                "\"items.lua\".");
    }
    list out;
    if (doc->contains("same_words")) {
        auto pairs = pairs_of_places(doc->at("same_words"));
        if (!pairs || std::ranges::any_of(*pairs, [](const auto& pair) {
                return parts_of_place(pair.second).second.empty();
            }))
            return wrong("\"same_words\" must be a list of pairs of places that hold the same "
                         "words, as [[\"words/screens.json#systems\", "
                         "\"content/screen_words.json#system_page/descriptions\"]].");
        out.same_words = std::move(*pairs);
    }
    if (doc->contains("word_rooms")) {
        auto rooms = rooms_of(doc->at("word_rooms"));
        if (!rooms)
            return wrong("\"word_rooms\" must be a list of the room that words have on their page, "
                         "as [{\"words\": \"words/screens.json#log\", \"font\": \"body\", "
                         "\"size\": 0, \"width\": 560, \"lines\": 1}].");
        out.rooms = std::move(*rooms);
    }
    for (const auto& one : doc->at("tools")) {
        if (!one.is_object() || !one.contains("run") || !one.at("run").is_string() ||
            !one.contains("writes"))
            return wrong("each tool must have \"run\", a text, and \"writes\", a list of files.");
        maker made{one.at("run").get<std::string>(), {}, {}, {}, {}, false, false};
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
            if (key == "words") {
                auto pairs = pairs_of_places(value);
                if (!pairs)
                    return wrong("\"words\" must be a list of pairs: where the tool reads words, "
                                 "and where it "
                                 "writes them as they are, as [[\"words/screens.json#log\", "
                                 "\"log_words.lua\"]].");
                made.words = std::move(*pairs);
                continue;
            }
            if (key == "hold_slots" || key == "part_columns") {
                if (!value.is_boolean())
                    return wrong("\"" + key + "\" must be true or false.");
                (key == "hold_slots" ? made.hold_slots : made.part_columns) = value.get<bool>();
                continue;
            }
            if (key == "socket_words") {
                if (!value.is_boolean())
                    return wrong("\"socket_words\" must be true or false.");
                made.socket_words = value.get<bool>();
                continue;
            }
            if (key != "writes" && key != "reads")
                return wrong(
                    "a tool has \"run\", \"writes\", \"reads\", \"trade_page\", "
                    "\"words\", \"hold_slots\", \"part_columns\" and \"socket_words\", and "
                    "not \"" +
                    key + "\".");
            if (!value.is_array() || !std::ranges::all_of(value, [](const json& v) {
                    return v.is_string() && !v.get<std::string>().empty();
                }))
                return wrong("\"" + key + "\" must be a list of files.");
            (key == "writes" ? made.writes : made.reads) = value.get<std::vector<std::string>>();
        }
        out.tools.push_back(std::move(made));
    }
    return out;
}

} // namespace

std::pair<std::string_view, std::string_view> parts_of_place(std::string_view one) {
    const auto hash = one.find('#');
    return hash == std::string_view::npos ? std::pair{one, std::string_view()}
                                          : std::pair{one.substr(0, hash), one.substr(hash + 1)};
}

bool names_path(std::string_view pattern, std::string_view path) {
    while (true) {
        const auto part = pattern.substr(0, pattern.find('/')),
                   name = path.substr(0, path.find('/'));
        if (const auto star = part.find('*'); star == std::string_view::npos) {
            if (part != name)
                return false;
        } else if (name.size() + 1 < part.size() || !name.starts_with(part.substr(0, star)) ||
                   !name.ends_with(part.substr(star + 1))) {
            return false;
        }
        if (part.size() == pattern.size() || name.size() == path.size())
            return part.size() == pattern.size() && name.size() == path.size();
        pattern.remove_prefix(part.size() + 1);
        path.remove_prefix(name.size() + 1);
    }
}

core::result<std::vector<maker>> makers_of(const project& pack) {
    auto held = list_of(pack);
    if (!held)
        return std::unexpected(held.error());
    return std::move(held->tools);
}

core::result<std::vector<std::pair<std::string, std::string>>> same_words_of(const project& pack) {
    auto held = list_of(pack);
    if (!held)
        return std::unexpected(held.error());
    return std::move(held->same_words);
}

core::result<std::vector<word_room>> word_rooms_of(const project& pack) {
    auto held = list_of(pack);
    if (!held)
        return std::unexpected(held.error());
    return std::move(held->rooms);
}

std::optional<std::string> written_by_a_tool(const std::vector<maker>& makers,
                                             const std::string& path, std::string_view before,
                                             std::string_view after) {
    for (const auto& one : makers)
        for (const auto& write : one.writes) {
            const auto [file, key] = parts_of_place(write);
            if (!names_path(file, path))
                continue;
            if (one.trade_page && path == trade_page_file && only_items_differ(before, after))
                continue;
            if (only_copied_words_differ(one, path, before, after))
                continue;
            if (path == engine_room_file &&
                only_room_items_differ(before, after, one.hold_slots, one.part_columns,
                                       one.socket_words))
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
            if (const auto [file, only] = parts_of_place(write);
                names_path(file, path) && (only.empty() || only == key))
                return tool.run;
    return {};
}

} // namespace starspeed::studio
