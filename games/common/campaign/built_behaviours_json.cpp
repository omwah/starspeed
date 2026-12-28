#include "games/common/campaign/built_behaviours_json.h"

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
        refuse(what + " is named '" + name +
               "', and a name is 1 to 32 characters of a to z, 0 to 9 and _, the first of them a "
               "letter, for example \"close_in\"");
}

/// Refuses what is not an object, and a key of it that is none of `keys`.
void check_keys(const json& entry, const std::string& of,
                std::initializer_list<std::string_view> keys) {
    std::string all;
    for (const auto& key : keys)
        all += (all.empty() ? "" : ", ") + std::string(key);
    if (!entry.is_object())
        refuse(of + " must be an object with: " + all);
    for (const auto& [key, value] : entry.items())
        if (std::ranges::find(keys, key) == keys.end())
            refuse("the field \"" + key + "\" of " + of +
                   " is not one it has. It may have: " + all);
}

std::string text_at(const json& entry, const char* key, const std::string& of, std::size_t most,
                    const char* example) {
    const auto found = entry.find(key);
    if (found == entry.end() || !found->is_string() ||
        found->get_ref<const std::string&>().empty() ||
        found->get_ref<const std::string&>().size() > most)
        refuse("\"" + std::string(key) + "\" of " + of + " must be a text of 1 to " +
               std::to_string(most) + " letters, for example \"" + example + "\"");
    return found->get<std::string>();
}

std::int32_t number_of(const json& value, const std::string& what, int least, int most, int usual) {
    if (!is_whole_in(value, least, most))
        refuse(what + " must be a whole number from " + std::to_string(least) + " to " +
               std::to_string(most) + ", for example " + std::to_string(usual));
    return value.get<std::int32_t>();
}

combat::phase_setting read_setting(const json& given, const combat::phase_value& value,
                                   const std::string& of) {
    const std::string what = "the value \"" + std::string(value.name) + "\" of " + of;
    if (value.kind == combat::phase_value::type::flag) {
        if (!given.is_boolean())
            refuse(what + " must be true or false");
        return given.get<bool>();
    }
    if (value.kind == combat::phase_value::type::side) {
        if (!given.is_string() ||
            std::ranges::find(combat::phase_sides, given.get<std::string>()) ==
                combat::phase_sides.end())
            refuse(what + " must be \"either\", \"left\" or \"right\"");
        return given.get<std::string>();
    }
    return number_of(given, what, value.least, value.most, value.usual);
}

/// `phase` is the phase the ends are of (null: they are looked at in every phase).
std::vector<combat::built_end> read_ends(const json& entry, const std::string& of,
                                         const combat::built_phase* phase) {
    if (!entry.is_array() || entry.size() > combat::most_phase_ends)
        refuse(of + " must be a list of at most " + std::to_string(combat::most_phase_ends) +
               " ends, for example [{\"when\": \"nearer_than\", \"value\": 1400}]");
    std::vector<combat::built_end> out;
    for (const auto& one : entry) {
        const std::string own = "end " + std::to_string(out.size() + 1) + " of " + of;
        check_keys(one, own, {"when", "value", "go"});
        combat::built_end end;
        if (one.contains("when") && one.at("when").is_string())
            end.when = one.at("when").get<std::string>();
        const auto* const kind = combat::phase_end_kind_named(end.when);
        if (!kind)
            refuse("\"when\" of " + own +
                   " must be one of: " + names_of(combat::phase_end_kinds()));
        if (end.when == "leader_gone" && (!phase || phase->does != "keep_formation"))
            refuse(own + " is \"leader_gone\", which only a phase of the kind keep_formation has");
        if (end.when == "has_fired" && !phase)
            refuse(own + " is \"has_fired\", which counts the shots of one phase. Give it to the "
                         "phase that fires");
        if (kind->unit.empty()) {
            if (one.contains("value"))
                refuse(own + " has a \"value\", and \"" + end.when + "\" takes none");
        } else {
            if (!one.contains("value"))
                refuse(own + " needs a \"value\", for example " + std::to_string(kind->usual));
            end.value = number_of(one.at("value"), "\"value\" of " + own, kind->least, kind->most,
                                  kind->usual);
        }
        if (one.contains("go")) {
            if (!one.at("go").is_string())
                refuse("\"go\" of " + own + " must be the name of a phase of the same behaviour");
            end.go = one.at("go").get<std::string>();
        } else if (!phase) {
            refuse(own + " needs \"go\", the name of the phase the ship goes on to");
        }
        out.push_back(std::move(end));
    }
    return out;
}

combat::built_behaviour read_one(const json& entry, const std::string& of) {
    check_keys(entry, of, {"title", "about", "phases", "always"});
    combat::built_behaviour out;
    out.title = text_at(entry, "title", of, 64, "Jab and break away");
    if (entry.contains("about"))
        out.about = text_at(entry, "about", of, 400, "Comes in firing and breaks away.");
    const auto phases = entry.find("phases");
    if (phases == entry.end() || !phases->is_array() || phases->empty() ||
        phases->size() > combat::most_phases)
        refuse("\"phases\" of " + of + " must be a list of 1 to " +
               std::to_string(combat::most_phases) +
               " phases, for example [{\"name\": \"close_in\", \"do\": \"approach\"}]");
    for (const auto& one : *phases) {
        const std::string place = "phase " + std::to_string(out.phases.size() + 1) + " of " + of;
        check_keys(one, place, {"name", "do", "values", "ends"});
        combat::built_phase phase;
        phase.name = text_at(one, "name", place, 32, "close_in");
        check_name(phase.name, place);
        if (std::ranges::find(out.phases, phase.name, &combat::built_phase::name) !=
            out.phases.end())
            refuse("two phases of " + of + " are named \"" + phase.name +
                   "\". Give each a name of its own");
        const std::string own = "the phase \"" + phase.name + "\" of " + of;
        if (one.contains("do") && one.at("do").is_string())
            phase.does = one.at("do").get<std::string>();
        const auto* const kind = combat::phase_kind_named(phase.does);
        if (!kind)
            refuse("\"do\" of " + own + " must be one of: " + names_of(combat::phase_kinds()));
        for (const auto& value : kind->values)
            phase.values[std::string(value.name)] = combat::usual_setting(value);
        if (one.contains("values")) {
            const auto& given = one.at("values");
            if (!given.is_object())
                refuse("\"values\" of " + own + " must be an object with values by name");
            for (const auto& [name, value] : given.items()) {
                const auto* const known = combat::phase_value_named(*kind, name);
                if (!known)
                    refuse(own + " has no value named \"" + name + "\". The values of " +
                           phase.does + " are: " + names_of(kind->values));
                phase.values[name] = read_setting(value, *known, own);
            }
        }
        if (one.contains("ends"))
            phase.ends = read_ends(one.at("ends"), "\"ends\" of " + own, &phase);
        if (phase.does == "run" && !phase.ends.empty())
            refuse(own + " has \"ends\", and a ship that runs leaves the fight, so nothing comes "
                         "after it");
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
                refuse("an end of " + whose + " goes on to \"" + end.go +
                       "\", and there is no phase of that name. The phases are: " +
                       names_of(out.phases));
    };
    for (const auto& phase : out.phases)
        leads_somewhere(phase.ends, "the phase \"" + phase.name + "\" of " + of);
    leads_somewhere(out.always, "\"always\" of " + of);
    return out;
}

} // namespace

combat::built_behaviours read_built_behaviours(const json& entry) {
    if (!entry.is_object() || entry.size() > combat::most_built_behaviours)
        refuse("\"behaviours\" must be an object of at most " +
               std::to_string(combat::most_built_behaviours) + " behaviours by name");
    combat::built_behaviours out;
    for (const auto& [name, one] : entry.items()) {
        check_name(name, "a behaviour of \"behaviours\"");
        out[name] = read_one(one, "the behaviour \"" + name + "\"");
    }
    return out;
}

} // namespace starspeed::games::common
