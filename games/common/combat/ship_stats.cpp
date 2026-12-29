#include "games/common/combat/ship_stats.h"

#include "core/words.h"
#include "games/common/old_names.h"

#include <algorithm>
#include <charconv>
#include <nlohmann/json.hpp>
#include <optional>

namespace starspeed::games::combat {

namespace {

using json = nlohmann::json;

/// A field's value: a number, or a string of one ("0x..." for hexadecimal).
std::optional<long> number(const json& v) {
    if (v.is_number_integer())
        return v.get<long>();
    if (!v.is_string())
        return std::nullopt;
    std::string_view text = v.get_ref<const std::string&>();
    int base = 10;
    if (text.starts_with("0x") || text.starts_with("0X"))
        text.remove_prefix(2), base = 16;
    long out = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out, base);
    if (error != std::errc{} || end != text.data() + text.size() || text.empty())
        return std::nullopt;
    return out;
}

template <class T> bool put(T& field, const json& v) {
    const auto n = number(v);
    if (!n || *n < std::numeric_limits<T>::min() || *n > std::numeric_limits<T>::max())
        return false;
    field = static_cast<T>(*n);
    return true;
}

bool change(ship_stats& s, const std::string& name, const json& v) {
    if (name == "starts_at_top_speed") {
        if (!v.is_boolean())
            return false;
        s.starts_at_top_speed = v.get<bool>();
        return true;
    }
    if (name == "state")
        return put(s.state, v);
    if (name == "model")
        return put(s.model, v);
    if (name == "hull")
        return put(s.hull, v);
    if (name == "top_speed")
        return put(s.top_speed, v);
    if (name == "turn_rate")
        return put(s.turn_rate, v);
    if (name == "radius")
        return put(s.radius, v);
    if (name == "light")
        return put(s.light, v);
    return false;
}

} // namespace

core::result<stats_book> stats_book::with(std::string_view text) const {
    const auto refuse = [](const std::string& what) {
        return core::fail(core::errc::bad_format, core::tr("ship_stats.ship_stats_json", {what}));
    };
    const auto doc = json::parse(text, nullptr, false);
    if (!doc.is_object())
        return refuse(core::tr("ship_stats.not_json_object"));
    stats_book out = *this;
    for (const auto& [species, roles] : doc.items()) {
        const auto r = out.species_list_.find(species);
        if (r == out.species_list_.end() || !roles.is_object())
            return refuse(
                core::tr("ship_stats.no_species_roles",
                         {species, (old_names::renamed(species) != species
                                        ? core::tr("ship_stats.now", {old_names::renamed(species)})
                                        : std::string())}));
        for (const auto& [role, fields] : roles.items()) {
            const auto s = r->second.find(role);
            if (s == r->second.end() || !fields.is_object())
                return refuse(core::tr("ship_stats.no_role_fields", {role, species}));
            for (const auto& [name, value] : fields.items())
                if (!change(s->second, name, value))
                    return refuse(core::tr("ship_stats.bad_field", {name, species, role}));
        }
    }
    return out;
}

core::result<stats_book> stats_book::from_text(std::string_view text) {
    // The file names every species and role: they are made empty first, then filled as a change is.
    const auto doc = json::parse(text, nullptr, false);
    if (!doc.is_object())
        return core::fail(core::errc::bad_format, core::tr("ship_stats.ship_stats_json_not_json"));
    stats_book empty;
    for (const auto& [species, roles] : doc.items()) {
        if (!roles.is_object())
            return core::fail(core::errc::bad_format,
                              core::tr("ship_stats.ship_stats_json_no_species", {species}));
        for (const auto& [role, fields] : roles.items())
            empty.species_list_[species][role];
    }
    return empty.with(text);
}

bool stats_book::can_serve(std::string_view from, std::string_view to) const {
    const auto have = species_list_.find(from);
    if (have == species_list_.end())
        return false;
    const auto wanted = species_list_.find(to);
    if (wanted == species_list_.end())
        return true; // (nothing is asked of that name)
    return std::all_of(wanted->second.begin(), wanted->second.end(),
                       [&](const auto& role) { return have->second.contains(role.first); });
}

stats_book stats_book::serving(std::string_view from, std::string_view to) const {
    stats_book out = *this;
    if (const auto have = species_list_.find(from); have != species_list_.end())
        out.species_list_.insert_or_assign(std::string(to), have->second);
    return out;
}

const ship_stats& stats_book::at(std::string_view species, std::string_view role) const {
    if (const auto r = species_list_.find(species); r != species_list_.end())
        if (const auto s = r->second.find(role); s != r->second.end())
            return s->second;
    throw std::logic_error("no ship stats for " + std::string(species) + "." + std::string(role));
}

} // namespace starspeed::games::combat
