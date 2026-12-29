#include "games/common/world/system_layout.h"

#include "core/words.h"
#include "games/common/json_whole.h"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace starspeed::games {

namespace {

using json = nlohmann::json;

/// Whether `name` is a name of small letters, digits and underscores that starts with a letter (and
/// with dots too when `dotted`, for an item's id), of at most 48 characters.
bool is_name(const std::string& name, bool dotted) {
    return !name.empty() && name.size() <= 48 && name.front() >= 'a' && name.front() <= 'z' &&
           std::ranges::all_of(name, [&](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' ||
                      (dotted && c == '.');
           });
}

/// The whole number in a field of an object, within a range.
int whole(const json& value, const std::string& place, int least, int most) {
    if (!common::is_whole_in(value, least, most))
        throw std::runtime_error(core::tr("system_layout.must_whole_number_from",
                                          {place, std::to_string(least), std::to_string(most)}));
    return value.get<int>();
}

/// Refuses an object with a key that is not one of those allowed or without one required.
void keys_of(const json& object, const std::string& what,
             std::initializer_list<const char*> required,
             std::initializer_list<const char*> optional = {}) {
    if (!object.is_object())
        throw std::runtime_error(core::tr("system_layout.must_object", {what}));
    for (const char* key : required)
        if (!object.contains(key))
            throw std::runtime_error(core::tr("system_layout.needs", {what, key}));
    for (const auto& [key, value] : object.items()) {
        const auto is = [&](const char* k) { return key == k; };
        if (std::none_of(required.begin(), required.end(), is) &&
            std::none_of(optional.begin(), optional.end(), is))
            throw std::runtime_error(core::tr("system_layout.field_not_read", {key, what}));
    }
}

} // namespace

const system_layout& system_layout::original() {
    static const system_layout made = [] {
        system_layout out;
        for (int i = 0; i < 5; ++i)
            out.kinds.push_back(
                {"kind_" + std::to_string(i), i < 4 ? "resource_" + std::to_string(i) : ""});
        return out;
    }();
    return made;
}

bool read_system_layout(std::string_view text, system_layout& out, std::string& why) {
    try {
        if (text.size() > 65536)
            throw std::runtime_error(core::tr("system_layout.file_too_long_describe_systems"));
        const json doc = json::parse(text);
        keys_of(doc, core::tr("system_layout.file"), {"places", "kinds"}, {"fields"});
        system_layout made;
        made.declared = true;
        made.places = static_cast<std::size_t>(
            whole(doc.at("places"), "places", 0, static_cast<int>(system_layout::most_places)));
        const auto& kinds = doc.at("kinds");
        if (!kinds.is_array() || kinds.empty() || kinds.size() > system_layout::most_kinds)
            throw std::runtime_error(core::tr("system_layout.kinds_must_list_1_kinds",
                                              {std::to_string(system_layout::most_kinds)}));
        for (const auto& k : kinds) {
            keys_of(k, core::tr("system_layout.kind_deposit"), {"name"}, {"yields"});
            deposit_kind kind;
            if (!k.at("name").is_string() || !is_name(k.at("name").get<std::string>(), false))
                throw std::runtime_error(core::tr("system_layout.kinds_name_must_name_small"));
            kind.name = k.at("name").get<std::string>();
            if (k.contains("yields")) {
                if (!k.at("yields").is_string() ||
                    !is_name(k.at("yields").get<std::string>(), true))
                    throw std::runtime_error(
                        core::tr("system_layout.yields_kind_must_items_id", {kind.name}));
                kind.yields = k.at("yields").get<std::string>();
            }
            if (made.kind_named(kind.name) >= 0)
                throw std::runtime_error(core::tr("system_layout.two_kinds_called", {kind.name}));
            made.kinds.push_back(std::move(kind));
        }
        if (doc.contains("fields")) {
            const auto& fields = doc.at("fields");
            if (!fields.is_object() || fields.size() > system_layout::most_fields)
                throw std::runtime_error(core::tr("system_layout.fields_must_object_most_fields",
                                                  {std::to_string(system_layout::most_fields)}));
            for (const auto& [name, range] : fields.items()) {
                if (!is_name(name, false))
                    throw std::runtime_error(
                        core::tr("system_layout.fields_names_which_not_name", {name}));
                keys_of(range, core::tr("system_layout.field", {name}), {"min", "max"});
                system_field f{name, whole(range.at("min"), name + ".min", -32768, 32767),
                               whole(range.at("max"), name + ".max", -32768, 32767)};
                if (f.least > f.most)
                    throw std::runtime_error(
                        core::tr("system_layout.field_has_min_above_max", {name}));
                made.fields.push_back(std::move(f));
            }
        }
        out = std::move(made);
        return true;
    } catch (const std::exception& e) {
        why = e.what();
        return false;
    }
}

} // namespace starspeed::games
