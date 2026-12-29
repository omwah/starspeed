#include "games/wide/supply/trade_refusals_json.h"

#include "core/json_fault.h"
#include "core/words.h"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <utility>

namespace starspeed::games::supply {

namespace {

/// What a whole file and one of its rows look like, for the errors to show.
constexpr const char* file_example =
    R"({"refusals": [{"offered": ["ore"], "refused": ["hull"], "message": "NOT FOR ORE"}]})";

/// The ids of the game's items, for an error that names one it has not.
std::string ids_of(const trade::item_table& items) {
    std::string out;
    for (std::size_t i = 0; i < items.size(); ++i)
        out += (i == 0 ? "" : ", ") + items.at(static_cast<int>(i)).id;
    return out;
}

} // namespace

core::result<std::vector<trade::refusal_row>>
read_trade_refusals_json(std::string_view text, const std::string& where,
                         const trade::item_table& items) {
    // (The file's name and a colon come first: the pack check files the error under it.)
    const auto bad = [&](const std::string& why) {
        return std::unexpected(core::error{core::errc::invalid, where + ": " + why});
    };
    const auto in = nlohmann::json::parse(text, nullptr, false);
    if (in.is_discarded())
        return bad(core::tr("trade_refusals_json.file_cannot_read_because_not",
                            {core::json_fault_note(text), file_example}));
    if (!in.is_object() || in.size() != 1 || !in.contains("refusals") ||
        !in.at("refusals").is_array())
        return bad(core::tr("trade_refusals_json.file_must_hold_one_object", {file_example}));
    const auto& rows = in.at("refusals");
    if (rows.size() > most_trade_refusals)
        return bad(core::tr("trade_refusals_json.list_refusals_has_rows_most",
                            {std::to_string(rows.size()), std::to_string(most_trade_refusals)}));
    std::vector<trade::refusal_row> out;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        const std::string at =
            core::tr("trade_refusals_json.refusals_first_row_refusals_0", {std::to_string(i)});
        const std::string row_words = core::tr("trade_refusals_json.each_row_object_three_keys");
        if (!row.is_object())
            return bad(core::tr("trade_refusals_json.row_not_object", {at, row_words}));
        for (const auto& [key, value] : row.items())
            if (key != "offered" && key != "refused" && key != "message")
                return bad(
                    core::tr("trade_refusals_json.row_has_key_which_not", {at, key, row_words}));
        trade::refusal_row read;
        for (const bool offered : {true, false}) {
            const std::string key = offered ? "offered" : "refused";
            const std::string place = core::tr("trade_refusals_json.row", {key, at});
            const std::string list_words =
                core::tr("trade_refusals_json.must_list_least_one_item",
                         {key,
                          (offered ? core::tr("trade_refusals_json.ore")
                                   : core::tr("trade_refusals_json.hull")),
                          ids_of(items)});
            if (!row.contains(key))
                return bad(core::tr("trade_refusals_json.row_has_no", {at, key, list_words}));
            if (!row.at(key).is_array() || row.at(key).empty())
                return bad(
                    core::tr("trade_refusals_json.value_not_list_something", {place, list_words}));
            auto& list = offered ? read.offered : read.refused;
            for (const auto& value : row.at(key)) {
                if (!value.is_string())
                    return bad(core::tr("trade_refusals_json.list_holds_something_not_text",
                                        {place, list_words}));
                const auto id = value.get<std::string>();
                const int item = items.find(id);
                if (item < 0)
                    return bad(core::tr("trade_refusals_json.list_names_which_not_item",
                                        {place, id, ids_of(items)}));
                if (offered && items.is_tank(item))
                    return bad(
                        core::tr("trade_refusals_json.list_names_which_fuel_tank", {place, id}));
                if (std::find(list.begin(), list.end(), item) != list.end())
                    return bad(
                        core::tr("trade_refusals_json.list_names_twice_list_each", {place, id}));
                list.push_back(item);
            }
        }
        const std::string message_words =
            core::tr("trade_refusals_json.message_what_player_reads_when",
                     {std::to_string(longest_refusal_message)});
        if (!row.contains("message"))
            return bad(core::tr("trade_refusals_json.row_has_no_message", {at, message_words}));
        if (!row.at("message").is_string())
            return bad(core::tr("trade_refusals_json.message_row_not_text", {at, message_words}));
        read.message = row.at("message").get<std::string>();
        if (read.message.empty())
            return bad(core::tr("trade_refusals_json.message_row_empty", {at, message_words}));
        if (read.message.size() > longest_refusal_message)
            return bad(core::tr("trade_refusals_json.message_row_bytes_long_which",
                                {at, std::to_string(read.message.size()), message_words}));
        if (std::ranges::any_of(read.message,
                                [](char c) { return static_cast<unsigned char>(c) < 0x20; }))
            return bad(
                core::tr("trade_refusals_json.message_row_has_line_break", {at, message_words}));
        out.push_back(std::move(read));
    }
    return out;
}

} // namespace starspeed::games::supply
