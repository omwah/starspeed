#include "games/common/supply/dialogue_json.h"

#include "core/json_fault.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;

core::error bad(const std::string& where, const std::string& why) {
    return core::error{core::errc::invalid, where + ": " + why};
}

/// Whether every character of `s` is printable ASCII, or a carriage return when `lines` is set.
bool printable(const std::string& s, bool lines) {
    return std::ranges::all_of(
        s, [lines](char c) { return (c >= 32 && c <= 126) || (lines && c == '\r'); });
}

/// Appends `s` to the pool as one NUL-terminated text and gives where it begins; none if the
/// pool would pass what a 16-bit offset can name.
std::optional<std::uint16_t> add_text(core::byte_vector& pool, const std::string& s) {
    if (pool.size() + s.size() + 1 >= formats::no_text)
        return std::nullopt;
    const auto at = static_cast<std::uint16_t>(pool.size());
    pool.insert(pool.end(), s.begin(), s.end());
    pool.push_back(0);
    return at;
}

/// The label a choice names: a number of the list, or the text of a label in it.
std::optional<std::size_t> label_of(const json& choice, const std::vector<std::string>& labels) {
    if (choice.is_number_integer()) {
        const auto k = choice.get<long long>();
        if (k < 0 || static_cast<unsigned long long>(k) >= labels.size())
            return std::nullopt;
        return static_cast<std::size_t>(k);
    }
    if (choice.is_string()) {
        const auto at = std::ranges::find(labels, choice.get<std::string>());
        if (at != labels.end())
            return static_cast<std::size_t>(at - labels.begin());
    }
    return std::nullopt;
}

/// The prose of a node: a text, or a list of lines joined by carriage returns. The error names
/// what is wrong.
core::result<std::string> prose_of(const json& node, const std::string& where,
                                   const std::string& here) {
    if (!node.contains("prose"))
        return std::unexpected(bad(where, here + ": 'prose' is needed"));
    const auto& said = node.at("prose");
    std::string prose;
    if (said.is_string()) {
        prose = said.get<std::string>();
    } else if (said.is_array()) {
        for (std::size_t i = 0; i < said.size(); ++i) {
            if (!said[i].is_string())
                return std::unexpected(bad(where, here + ": each line of 'prose' must be a text"));
            prose += (i ? "\r" : "") + said[i].get<std::string>();
        }
    } else {
        return std::unexpected(bad(where, here + ": 'prose' must be a text or a list of lines"));
    }
    if (!printable(prose, true))
        return std::unexpected(bad(where, here + ": 'prose' must be printable ASCII"));
    return prose;
}

} // namespace

core::result<formats::dialog_bin>
read_dialogue_json(std::string_view text, const std::string& where, formats::dialog_limits limits) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return std::unexpected(bad(where, "is not JSON" + core::json_fault_note(text)));
    if (!in.is_object())
        return std::unexpected(bad(where, "must be an object"));
    for (const auto& [key, value] : in.items()) {
        if (key == "speaker") {
            if (!value.is_string())
                return std::unexpected(bad(where, "'speaker' must be a string"));
        } else if (key == "species" || key == "face") {
            if (!value.is_number_integer() || value.get<long long>() < 0 ||
                value.get<long long>() > 1000)
                return std::unexpected(
                    bad(where, "'" + key + "' must be a whole number from 0 to 1000"));
        } else if (key != "labels" && key != "nodes") {
            return std::unexpected(bad(where, "'" + key + "' is not a key of a conversation"));
        }
    }
    if (!in.contains("labels") || !in.at("labels").is_array())
        return std::unexpected(bad(where, "'labels' must be a list of texts"));
    if (!in.contains("nodes") || !in.at("nodes").is_array() || in.at("nodes").empty())
        return std::unexpected(bad(where, "'nodes' must be a list of at least one node"));
    if (in.at("labels").size() > dialogue_most_labels)
        return std::unexpected(bad(where, "'labels' has more than 1024 texts"));
    if (in.at("nodes").size() > dialogue_most_nodes)
        return std::unexpected(bad(where, "'nodes' has more than 1024 nodes"));

    formats::dialog_bin out;
    std::vector<std::string> labels;
    std::vector<std::uint16_t> label_at;
    for (std::size_t i = 0; i < in.at("labels").size(); ++i) {
        const auto& label = in.at("labels")[i];
        if (!label.is_string() || !printable(label.get<std::string>(), false))
            return std::unexpected(
                bad(where, "label " + std::to_string(i) + " must be a text of printable ASCII"));
        const auto at = add_text(out.pool, label.get<std::string>());
        if (!at)
            return std::unexpected(bad(where, "has more text than a conversation can hold"));
        labels.push_back(label.get<std::string>());
        label_at.push_back(*at);
    }

    for (std::size_t n = 0; n < in.at("nodes").size(); ++n) {
        const auto& node = in.at("nodes")[n];
        const std::string here = "node " + std::to_string(n);
        if (!node.is_object())
            return std::unexpected(bad(where, here + " must be an object"));
        for (const auto& [key, value] : node.items()) {
            if (key == "name") {
                if (!value.is_string())
                    return std::unexpected(bad(where, here + ": 'name' must be a string"));
            } else if (key != "prose" && key != "left" && key != "right") {
                return std::unexpected(bad(where, here + ": '" + key + "' is not a key of a node"));
            }
        }
        formats::dialog_node made;
        made.left.fill(formats::no_text);
        made.right.fill(formats::no_text);
        const auto prose = prose_of(node, where, here);
        if (!prose)
            return std::unexpected(prose.error());
        const auto at = add_text(out.pool, *prose);
        if (!at)
            return std::unexpected(bad(where, "has more text than a conversation can hold"));
        made.prose = *at;
        // The choices, left then right.
        for (const bool is_left : {true, false}) {
            const std::string side = is_left ? "left" : "right";
            if (!node.contains(side))
                continue;
            const auto& list = node.at(side);
            const std::size_t room =
                std::min(is_left ? limits.left : limits.right, is_left ? made.left.size() : 2);
            if (!list.is_array())
                return std::unexpected(bad(where, here + ": '" + side + "' must be a list"));
            if (list.size() > room)
                return std::unexpected(bad(where, here + ": '" + side + "' has more than " +
                                                      std::to_string(room) + " choices"));
            for (std::size_t i = 0; i < list.size(); ++i) {
                const auto label = label_of(list[i], labels);
                if (!label)
                    return std::unexpected(bad(where, here + ": '" + side + "' choice " +
                                                          std::to_string(i) +
                                                          " is not a number or text of 'labels'"));
                if (is_left)
                    made.left[i] = label_at[*label];
                else
                    made.right[i] = label_at[*label];
            }
            (is_left ? made.left_count : made.right_count) =
                static_cast<std::uint16_t>(list.size());
        }
        out.nodes.push_back(made);
    }
    return out;
}

} // namespace starspeed::games::supply
