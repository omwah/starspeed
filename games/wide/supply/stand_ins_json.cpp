#include "games/wide/supply/stand_ins_json.h"

#include "core/json_fault.h"
#include "core/words.h"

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
    const std::string example = core::tr("stand_ins_json.pictures_systems_harbour_var_mod");
    if (in.is_discarded())
        return bad(
            core::tr("stand_ins_json.file_not_json", {core::json_fault_note(text), example}));
    if (!in.is_object())
        return bad(core::tr("stand_ins_json.file_must_object_written", {example}));
    stand_ins out;
    for (const auto& [family, names] : in.items()) {
        auto* const to = family == "pictures"   ? &out.pictures
                         : family == "terrains" ? &out.terrains
                         : family == "models"   ? &out.models
                                                : nullptr;
        if (!to)
            return bad(
                core::tr("stand_ins_json.not_one_pictures_terrains_models", {family, example}));
        if (!names.is_object())
            return bad(core::tr("stand_ins_json.must_object_names_each_var", {family, example}));
        for (const auto& [name, one] : names.items()) {
            const std::string place = "'" + family + "' '" + name + "' ";
            if (name.empty() || !one.is_object() || one.size() != 2 || !one.contains("var") ||
                !one.contains("of"))
                return bad(
                    core::tr("stand_ins_json.must_object_var_nothing_else", {place, example}));
            const auto& of = one.at("of");
            if (!is_name(one.at("var")))
                return bad(core::tr("stand_ins_json.var_must_name_variable_text", {place}));
            if (!of.is_array() || of.empty() || of.size() > most)
                return bad(core::tr("stand_ins_json.must_list_1_names_one",
                                    {place, std::to_string(most)}));
            stand_in_list list;
            list.var = one.at("var").get<std::string>();
            for (const auto& shown : of) {
                if (!is_name(shown))
                    return bad(core::tr("stand_ins_json.must_list_names_each_text", {place}));
                list.of.push_back(shown.get<std::string>());
            }
            to->emplace(name, std::move(list));
        }
    }
    return out;
}

} // namespace starspeed::games::supply
