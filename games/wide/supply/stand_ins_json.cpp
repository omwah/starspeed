#include "games/wide/supply/stand_ins_json.h"

#include "core/json_fault.h"

#include <cstddef>
#include <nlohmann/json.hpp>
#include <utility>

namespace starspeed::games::supply {

namespace {

/// The most stand-ins of one name: a reader's bound.
constexpr std::size_t most = 256;

/// Whether `value` is a name: a text that is not empty.
bool is_name(const nlohmann::json& value) {
    return value.is_string() && !value.get<std::string>().empty();
}

} // namespace

core::result<stand_ins> read_stand_ins_json(std::string_view text, const std::string& where) {
    const auto bad = [&](const std::string& why) {
        return std::unexpected(core::error{core::errc::invalid, where + ": " + why});
    };
    const auto in = nlohmann::json::parse(text, nullptr, false);
    const std::string example =
        " For example {\"pictures\": {\"systems/harbour\": {\"var\": \"mod.my-game.look\", \"of\": "
        "[\"systems/harbour\", \"systems/harbour_mended\"]}}}.";
    if (in.is_discarded())
        return bad("This file is not JSON" + core::json_fault_note(text) + "." + example);
    if (!in.is_object())
        return bad("The file must be an object, written { ... }." + example);
    stand_ins out;
    for (const auto& [family, names] : in.items()) {
        auto* const to = family == "pictures"   ? &out.pictures
                         : family == "terrains" ? &out.terrains
                         : family == "models"   ? &out.models
                                                : nullptr;
        if (!to)
            return bad("'" + family +
                       "' is not one of 'pictures', 'terrains' and 'models', which are the keys "
                       "the file takes." +
                       example);
        if (!names.is_object())
            return bad("'" + family +
                       "' must be an object of names, each with its 'var' and 'of'." + example);
        for (const auto& [name, one] : names.items()) {
            const std::string place = "'" + family + "' '" + name + "' ";
            if (name.empty() || !one.is_object() || one.size() != 2 || !one.contains("var") ||
                !one.contains("of"))
                return bad(place + "must be an object of 'var' and 'of' and nothing else." +
                           example);
            const auto& of = one.at("of");
            if (!is_name(one.at("var")))
                return bad(place +
                           "'var' must be the name of a variable, a text that is not empty, for "
                           "example \"mod.my-game.look\".");
            if (!of.is_array() || of.empty() || of.size() > most)
                return bad(place + "'of' must be a list of 1 to " + std::to_string(most) +
                           " names, the one shown for each value of the variable from 0, for "
                           "example [\"ark\", \"ark_mended\"].");
            stand_in_list list;
            list.var = one.at("var").get<std::string>();
            for (const auto& shown : of) {
                if (!is_name(shown))
                    return bad(place +
                               "'of' must be a list of names, each a text that is not empty, for "
                               "example [\"ark\", \"ark_mended\"].");
                list.of.push_back(shown.get<std::string>());
            }
            to->emplace(name, std::move(list));
        }
    }
    return out;
}

} // namespace starspeed::games::supply
