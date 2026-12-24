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
    if (in.is_discarded())
        return bad("is not JSON" + core::json_fault_note(text));
    if (!in.is_object())
        return bad("must be an object");
    stand_ins out;
    for (const auto& [family, names] : in.items()) {
        auto* const to = family == "pictures"   ? &out.pictures
                         : family == "terrains" ? &out.terrains
                         : family == "models"   ? &out.models
                                                : nullptr;
        if (!to)
            return bad("'" + family + "' is not one of 'pictures', 'terrains' and 'models'");
        if (!names.is_object())
            return bad("'" + family + "' must be an object of names");
        for (const auto& [name, one] : names.items()) {
            const std::string place = "'" + family + "' '" + name + "' ";
            if (name.empty() || !one.is_object() || one.size() != 2 || !one.contains("var") ||
                !one.contains("of"))
                return bad(place + "must be an object of 'var' and 'of'");
            const auto& of = one.at("of");
            if (!is_name(one.at("var")))
                return bad(place + "'var' must be the name of a variable");
            if (!of.is_array() || of.empty() || of.size() > most)
                return bad(place + "'of' must be a list of 1 to " + std::to_string(most) +
                           " names");
            stand_in_list list;
            list.var = one.at("var").get<std::string>();
            for (const auto& shown : of) {
                if (!is_name(shown))
                    return bad(place + "'of' must be a list of names");
                list.of.push_back(shown.get<std::string>());
            }
            to->emplace(name, std::move(list));
        }
    }
    return out;
}

} // namespace starspeed::games::supply
