#include "games/common/campaign/built_behaviours_json.h"

#include "core/words.h"
#include "games/common/json_whole.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>

namespace starspeed::games::common {

namespace {

using json = nlohmann::json;

[[noreturn]] void refuse(const std::string& why) {
    throw std::runtime_error(why);
}

/// The names of `all`, with commas between.
template <typename List> std::string names_of(const List& all) {
    std::string out;
    for (const auto& one : all)
        out += (out.empty() ? "" : ", ") + std::string(one.name);
    return out.empty() ? "none" : out;
}

void check_name(const std::string& name, const std::string& what) {
    const auto letter = [](char c) { return c >= 'a' && c <= 'z'; };
    if (name.empty() || name.size() > 32 || !letter(name.front()) ||
        !std::ranges::all_of(
            name, [&](char c) { return letter(c) || (c >= '0' && c <= '9') || c == '_'; }))
        refuse(core::tr("built_behaviours_json.named_name_1_32_characters", {what, name}));
}

/// Refuses what is not an object, and a key of it that is none of `keys`.
void check_keys(const json& entry, const std::string& of,
                std::initializer_list<std::string_view> keys) {
    std::string all;
    for (const auto& key : keys)
        all += (all.empty() ? "" : ", ") + std::string(key);
    if (!entry.is_object())
        refuse(core::tr("built_behaviours_json.must_object", {of, all}));
    for (const auto& [key, value] : entry.items())
        if (std::ranges::find(keys, key) == keys.end())
            refuse(core::tr("built_behaviours_json.field_not_one_has_may", {key, of, all}));
}

std::string text_at(const json& entry, const char* key, const std::string& of, std::size_t most,
                    const char* example) {
    const auto found = entry.find(key);
    if (found == entry.end() || !found->is_string() ||
        found->get_ref<const std::string&>().empty() ||
        found->get_ref<const std::string&>().size() > most)
        refuse(core::tr("built_behaviours_json.must_text_1_letters",
                        {std::string(key), of, std::to_string(most), example}));
    return found->get<std::string>();
}

std::int32_t number_of(const json& value, const std::string& what, int least, int most, int usual) {
    if (!is_whole_in(value, least, most))
        refuse(
            core::tr("built_behaviours_json.must_whole_number_from",
                     {what, std::to_string(least), std::to_string(most), std::to_string(usual)}));
    return value.get<std::int32_t>();
}

combat::phase_setting read_setting(const json& given, const combat::phase_value& value,
                                   const std::string& of) {
    const std::string what = core::tr("built_behaviours_json.value", {std::string(value.name), of});
    if (value.kind == combat::phase_value::type::flag) {
        if (!given.is_boolean())
            refuse(core::tr("built_behaviours_json.must_true_false", {what}));
        return given.get<bool>();
    }
    if (value.kind == combat::phase_value::type::side) {
        if (!given.is_string() ||
            std::ranges::find(combat::phase_sides, given.get<std::string>()) ==
                combat::phase_sides.end())
            refuse(core::tr("built_behaviours_json.must_either_left_right", {what}));
        return given.get<std::string>();
    }
    return number_of(given, what, value.least, value.most, value.usual);
}

/// `phase` is the phase the ends are of (null: they are looked at in every phase).
std::vector<combat::built_end> read_ends(const json& entry, const std::string& of,
                                         const combat::built_phase* phase) {
    if (!entry.is_array() || entry.size() > combat::most_phase_ends)
        refuse(core::tr("built_behaviours_json.must_list_most_ends_when",
                        {of, std::to_string(combat::most_phase_ends)}));
    std::vector<combat::built_end> out;
    for (const auto& one : entry) {
        const std::string own = "end " + std::to_string(out.size() + 1) + " of " + of;
        check_keys(one, own, {"when", "value", "go"});
        combat::built_end end;
        if (one.contains("when") && one.at("when").is_string())
            end.when = one.at("when").get<std::string>();
        const auto* const kind = combat::phase_end_kind_named(end.when);
        if (!kind)
            refuse(core::tr("built_behaviours_json.when_must_one",
                            {own, names_of(combat::phase_end_kinds())}));
        if (end.when == "leader_gone" && (!phase || phase->does != "keep_formation"))
            refuse(core::tr("built_behaviours_json.leader_gone_which_only_phase", {own}));
        if (end.when == "has_fired" && !phase)
            refuse(core::tr("built_behaviours_json.has_fired_which_counts_shots", {own}));
        if (kind->unit.empty()) {
            if (one.contains("value"))
                refuse(core::tr("built_behaviours_json.has_value_takes_none", {own, end.when}));
        } else {
            if (!one.contains("value"))
                refuse(core::tr("built_behaviours_json.needs_value",
                                {own, std::to_string(kind->usual)}));
            end.value = number_of(one.at("value"), "\"value\" of " + own, kind->least, kind->most,
                                  kind->usual);
        }
        if (one.contains("go")) {
            if (!one.at("go").is_string())
                refuse(core::tr("built_behaviours_json.go_must_name_phase_same", {own}));
            end.go = one.at("go").get<std::string>();
        } else if (!phase) {
            refuse(core::tr("built_behaviours_json.needs_go_name_phase_ship", {own}));
        }
        out.push_back(std::move(end));
    }
    return out;
}

combat::built_behaviour read_one(const json& entry, const std::string& of) {
    check_keys(entry, of, {"title", "about", "phases", "always"});
    combat::built_behaviour out;
    out.title =
        text_at(entry, "title", of, 64, core::tr("built_behaviours_json.jab_break_away").c_str());
    if (entry.contains("about"))
        out.about = text_at(entry, "about", of, 400,
                            core::tr("built_behaviours_json.comes_firing_breaks_away").c_str());
    const auto phases = entry.find("phases");
    if (phases == entry.end() || !phases->is_array() || phases->empty() ||
        phases->size() > combat::most_phases)
        refuse(core::tr("built_behaviours_json.phases_must_list_1_phases",
                        {of, std::to_string(combat::most_phases)}));
    for (const auto& one : *phases) {
        const std::string place =
            core::tr("built_behaviours_json.phase", {std::to_string(out.phases.size() + 1), of});
        check_keys(one, place, {"name", "do", "values", "ends"});
        combat::built_phase phase;
        phase.name = text_at(one, "name", place, 32, "close_in");
        check_name(phase.name, place);
        if (std::ranges::find(out.phases, phase.name, &combat::built_phase::name) !=
            out.phases.end())
            refuse(core::tr("built_behaviours_json.two_phases_named_give_each", {of, phase.name}));
        const std::string own = core::tr("built_behaviours_json.phase_2", {phase.name, of});
        if (one.contains("do") && one.at("do").is_string())
            phase.does = one.at("do").get<std::string>();
        const auto* const kind = combat::phase_kind_named(phase.does);
        if (!kind)
            refuse(core::tr("built_behaviours_json.do_must_one",
                            {own, names_of(combat::phase_kinds())}));
        for (const auto& value : kind->values)
            phase.values[std::string(value.name)] = combat::usual_setting(value);
        if (one.contains("values")) {
            const auto& given = one.at("values");
            if (!given.is_object())
                refuse(core::tr("built_behaviours_json.values_must_object_values_name", {own}));
            for (const auto& [name, value] : given.items()) {
                const auto* const known = combat::phase_value_named(*kind, name);
                if (!known)
                    refuse(core::tr("built_behaviours_json.has_no_value_named_values",
                                    {own, name, phase.does, names_of(kind->values)}));
                phase.values[name] = read_setting(value, *known, own);
            }
        }
        if (one.contains("ends"))
            phase.ends = read_ends(one.at("ends"), "\"ends\" of " + own, &phase);
        if (phase.does == "run" && !phase.ends.empty())
            refuse(core::tr("built_behaviours_json.has_ends_ship_runs_leaves", {own}));
        out.phases.push_back(std::move(phase));
    }
    if (entry.contains("always"))
        out.always = read_ends(entry.at("always"), "\"always\" of " + of, nullptr);
    const auto leads_somewhere = [&](const std::vector<combat::built_end>& ends,
                                     const std::string& whose) {
        for (const auto& end : ends)
            if (!end.go.empty() &&
                std::ranges::find(out.phases, end.go, &combat::built_phase::name) ==
                    out.phases.end())
                refuse(core::tr("built_behaviours_json.end_goes_on_there_no",
                                {whose, end.go, names_of(out.phases)}));
    };
    for (const auto& phase : out.phases)
        leads_somewhere(phase.ends, core::tr("built_behaviours_json.phase_2", {phase.name, of}));
    leads_somewhere(out.always, "\"always\" of " + of);
    return out;
}

} // namespace

combat::built_behaviours read_built_behaviours(const json& entry) {
    if (!entry.is_object() || entry.size() > combat::most_built_behaviours)
        refuse(core::tr("built_behaviours_json.behaviours_must_object_most_behaviours",
                        {std::to_string(combat::most_built_behaviours)}));
    combat::built_behaviours out;
    for (const auto& [name, one] : entry.items()) {
        check_name(name, core::tr("built_behaviours_json.behaviour_behaviours"));
        out[name] = read_one(one, core::tr("built_behaviours_json.behaviour", {name}));
    }
    return out;
}

} // namespace starspeed::games::common
