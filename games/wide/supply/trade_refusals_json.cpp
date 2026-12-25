#include "games/wide/supply/trade_refusals_json.h"

#include "core/json_fault.h"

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
        return bad("This file cannot be read because it is not valid JSON" +
                   core::json_fault_note(text) +
                   ". A working file looks like this: " + file_example);
    if (!in.is_object() || in.size() != 1 || !in.contains("refusals") ||
        !in.at("refusals").is_array())
        return bad(std::string("The file must hold one object whose only key is \"refusals\", "
                               "and that key must hold a list of rows. For example: ") +
                   file_example);
    const auto& rows = in.at("refusals");
    if (rows.size() > most_trade_refusals)
        return bad("The list \"refusals\" has " + std::to_string(rows.size()) +
                   " rows, and at most " + std::to_string(most_trade_refusals) +
                   " are accepted. Join rows that share a message by listing several items in "
                   "one row.");
    std::vector<trade::refusal_row> out;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        const std::string at = "refusals[" + std::to_string(i) + "] (the first row is refusals[0])";
        const std::string row_words =
            " Each row is an object with the three keys \"offered\", \"refused\" and \"message\", "
            "for example {\"offered\": [\"ore\"], \"refused\": [\"hull\"], \"message\": \"NOT FOR "
            "ORE\"}.";
        if (!row.is_object())
            return bad("The row " + at + " is not an object." + row_words);
        for (const auto& [key, value] : row.items())
            if (key != "offered" && key != "refused" && key != "message")
                return bad("The row " + at + " has the key \"" + key +
                           "\", which is not one a row can have." + row_words);
        trade::refusal_row read;
        for (const bool offered : {true, false}) {
            const std::string key = offered ? "offered" : "refused";
            const std::string place = "\"" + key + "\" in the row " + at;
            const std::string list_words =
                " It must be a list of at least one item id in quotes, for example \"" + key +
                "\": [\"" + (offered ? "ore" : "hull") +
                "\"]. The game's items are: " + ids_of(items) + ".";
            if (!row.contains(key))
                return bad("The row " + at + " has no \"" + key + "\"." + list_words);
            if (!row.at(key).is_array() || row.at(key).empty())
                return bad("The value of " + place + " is not a list with something in it." +
                           list_words);
            auto& list = offered ? read.offered : read.refused;
            for (const auto& value : row.at(key)) {
                if (!value.is_string())
                    return bad("The list " + place + " holds something that is not text." +
                               list_words);
                const auto id = value.get<std::string>();
                const int item = items.find(id);
                if (item < 0)
                    return bad("The list " + place + " names \"" + id +
                               "\", which is not an item of this game. The game's items are: " +
                               ids_of(items) + ".");
                if (offered && items.is_tank(item))
                    return bad("The list " + place + " names \"" + id +
                               "\", which is the fuel in the tank. The player can never offer it, "
                               "so it can only be listed under \"refused\".");
                if (std::find(list.begin(), list.end(), item) != list.end())
                    return bad("The list " + place + " names \"" + id +
                               "\" twice. List each item once.");
                list.push_back(item);
            }
        }
        const std::string message_words =
            " \"message\" is what the player reads when the items are refused: 1 to " +
            std::to_string(longest_refusal_message) +
            " characters of text on one line, for example \"message\": \"NOT FOR ORE\".";
        if (!row.contains("message"))
            return bad("The row " + at + " has no \"message\"." + message_words);
        if (!row.at("message").is_string())
            return bad("The \"message\" of the row " + at + " is not text." + message_words);
        read.message = row.at("message").get<std::string>();
        if (read.message.empty())
            return bad("The \"message\" of the row " + at + " is empty." + message_words);
        if (read.message.size() > longest_refusal_message)
            return bad("The \"message\" of the row " + at + " is " +
                       std::to_string(read.message.size()) + " bytes long, which is too long." +
                       message_words);
        if (std::ranges::any_of(read.message,
                                [](char c) { return static_cast<unsigned char>(c) < 0x20; }))
            return bad("The \"message\" of the row " + at +
                       " has a line break, a tab or another control character in it." +
                       message_words);
        out.push_back(std::move(read));
    }
    return out;
}

} // namespace starspeed::games::supply
