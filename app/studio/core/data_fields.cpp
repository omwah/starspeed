#include "studio/core/data_fields.h"

#include "data_schemas.h"
#include "games/wide/pack/json_kinds.h"
#include "studio/core/data_edit.h"
#include "studio/core/json_edit.h"
#include "studio/core/strings.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

/// Set in a part of a schema by `plain`: the value may be null too.
constexpr const char* null_too = "x-or-null";

/// Whether `value` is of the kind the part of a schema asks for (its outermost kind only).
bool fits(const json& part, const json& value) {
    if (part.contains("const"))
        return part["const"] == value;
    if (part.contains("enum"))
        return std::ranges::find(part["enum"], value) != part["enum"].end();
    if (part.contains("type") && part["type"].is_array())
        return std::ranges::any_of(part["type"], [&](const json& type) {
            json one = part;
            one["type"] = type;
            return fits(one, value);
        });
    const auto type = part.value("type", std::string());
    if (type == "object" && value.is_object() && part.contains("required"))
        return std::ranges::all_of(part["required"], [&](const json& key) {
            return value.contains(key.get<std::string>());
        });
    return type.empty() || (type == "object" && value.is_object()) ||
           (type == "array" && value.is_array()) || (type == "string" && value.is_string()) ||
           (type == "integer" && value.is_number_integer()) ||
           (type == "number" && value.is_number()) || (type == "boolean" && value.is_boolean()) ||
           (type == "null" && value.is_null());
}

/// Of several forms (by place in the list), the one `value` has: the first where it is not there,
/// and where it is null the first that is not null's, as null is told by `null_too`.
std::size_t form_of(const std::vector<json>& forms, const json* value) {
    const auto is_null = [](const json& form) { return form.value("type", json()) == "null"; };
    std::size_t first = 0;
    while (first + 1 < forms.size() && is_null(forms[first]))
        ++first;
    if (value && !value->is_null())
        for (std::size_t i = 0; i < forms.size(); ++i)
            if (fits(forms[i], *value))
                return i;
    return first;
}

/// The part of a schema that says what `value` (null: not there) is: a reference followed, and of
/// several forms or types the one the value has, with the words of what is around it.
json plain(const json& root, const json& part, const json* value) {
    json out = part;
    for (int depth = 0; depth < 8; ++depth) {
        json next;
        bool or_null = out.value(null_too, false);
        if (out.contains("$ref")) {
            const auto name = out["$ref"].get<std::string>();
            const auto slash = name.rfind('/');
            if (!root.contains("$defs") || slash == std::string::npos ||
                !root["$defs"].contains(name.substr(slash + 1)))
                return out;
            next = root["$defs"][name.substr(slash + 1)];
        } else if (((out.contains("oneOf") || out.contains("anyOf")) &&
                    !out.contains("properties")) || // (Beside keys, it says which must be given.)
                   (out.contains("type") && out["type"].is_array())) {
            std::vector<json> forms, seen;
            if (out.contains("type") && out["type"].is_array()) {
                for (const auto& type : out["type"]) {
                    forms.push_back(out);
                    forms.back()["type"] = type;
                }
                seen = forms;
            } else {
                forms =
                    (out.contains("oneOf") ? out["oneOf"] : out["anyOf"]).get<std::vector<json>>();
                for (const auto& form : forms)
                    seen.push_back(plain(root, form, value));
            }
            for (const auto& form : seen)
                or_null = or_null || form.value("type", json()) == "null";
            next = forms[form_of(seen, value)];
        } else {
            return out;
        }
        for (const char* const key : {"description", "default"})
            if (out.contains(key) && (key == std::string_view("default") || !next.contains(key) ||
                                      !out.contains("$ref")))
                next[key] = out[key];
        if (or_null)
            next[null_too] = true;
        out = std::move(next);
    }
    return out;
}

/// The type of a part that `plain` gave. Where it names none, what it says of keys or of entries
/// tells it, as far as `value` (null: not there) is of that type.
std::string type_of(const json& part, const json* value) {
    if (part.contains("type"))
        return part.value("type", std::string());
    if (value ? value->is_object() : part.contains("properties"))
        return "object";
    if (part.contains("items") && (!value || value->is_array()))
        return "array";
    return {};
}

/// The schema of the member `key` of an object, or null where it may have none of that name.
const json* member_of(const json& part, const std::string& key) {
    if (part.contains("properties") && part["properties"].contains(key))
        return &part["properties"][key];
    if (key.starts_with("_"))
        return nullptr; // (a note)
    if (part.contains("additionalProperties") && part["additionalProperties"].is_object())
        return &part["additionalProperties"];
    if (part.contains("patternProperties"))
        for (const auto& [pattern, given] : part["patternProperties"].items())
            if (pattern != "^_" && given.is_object())
                return &given;
    return nullptr;
}

/// Whether a list is one value: a list of numbers, texts and the like.
bool simple_list(const json& root, const json& part, const json* value) {
    if (value)
        return std::ranges::none_of(*value, [](const json& one) { return one.is_structured(); });
    const json items = part.contains("items") && part["items"].is_object()
                           ? plain(root, part["items"], nullptr)
                           : json::object();
    const auto type = items.value("type", std::string());
    return type != "object" && type != "array";
}

/// The kind of a value that no schema gives a type.
const char* kind_given(const json& value) {
    return value.is_number_integer() ? "whole number"
           : value.is_number()       ? "number"
           : value.is_boolean()      ? "true or false"
           : value.is_array()        ? "list"
           : value.is_null()         ? "null"
                                     : "text";
}

data_field described(const json& root, const json& part, const std::string& at, const json* value,
                     const std::string& meaning, bool needed) {
    data_field out;
    out.at = at;
    out.meaning = part.value("description", meaning);
    const auto type = type_of(part, value);
    out.kind = type == "integer"         ? "whole number"
               : type == "number"        ? "number"
               : type == "boolean"       ? "true or false"
               : type == "array"         ? "list"
               : type == "null"          ? "null"
               : type == "object"        ? "object"
               : !type.empty() || !value ? "text"
                                         : kind_given(*value);
    // (Of a list, the bounds are those of what is in it.)
    const json bounded = type == "array" && part.contains("items") && part["items"].is_object()
                             ? plain(root, part["items"], nullptr)
                             : part;
    if (bounded.contains("minimum"))
        out.least = bounded["minimum"].get<double>();
    if (bounded.contains("maximum"))
        out.most = bounded["maximum"].get<double>();
    if (part.contains("enum")) {
        out.one_of = part["enum"].get<std::vector<json>>();
        if (!out.one_of.empty() && out.one_of.front().is_number_integer())
            out.kind = "whole number";
    }
    if (part.contains("const"))
        out.one_of = {part["const"]};
    if (part.contains("default"))
        out.usual = part["default"];
    out.or_null = part.value(null_too, false) && out.kind != "null";
    out.there = value != nullptr;
    if (value)
        out.value = *value;
    out.needed = needed;
    return out;
}

struct walker {
    const json& root;
    std::vector<data_field>& out;

    void walk(const json& given, const std::string& at, const json* value,
              const std::string& meaning, bool needed, int absent) {
        const json part = plain(root, given, value);
        const auto said = part.value("description", meaning);
        const auto type = type_of(part, value);
        if (type == "object") {
            const auto below = [&](const std::string& key, const json& member, const json* held) {
                const bool asked =
                    part.contains("required") &&
                    std::ranges::find(part["required"], json(key)) != part["required"].end();
                walk(member, (at.empty() ? "" : at + "/") + place_part(key), held, said, asked,
                     held ? 0 : absent + 1);
            };
            if (part.contains("properties") && absent < 2)
                for (const auto& [key, member] : part["properties"].items())
                    below(key, member, value && value->contains(key) ? &(*value)[key] : nullptr);
            if (value && value->is_object())
                for (const auto& [key, held] : value->items())
                    if (!part.contains("properties") || !part["properties"].contains(key))
                        if (const auto* const member = member_of(part, key))
                            below(key, *member, &held);
            return;
        }
        // (A file that is not as its schema says may have another thing in the place of a list.)
        if (type == "array" && (!value || value->is_array()) && !simple_list(root, part, value)) {
            if (value && part.contains("items") && part["items"].is_object())
                for (std::size_t i = 0; i < value->size(); ++i)
                    walk(part["items"], (at.empty() ? "" : at + "/") + std::to_string(i),
                         &(*value)[i], said, false, 0);
            return;
        }
        out.push_back(described(root, part, at, value, meaning, needed));
    }
};

/// Whether `value` is one value of a file without a schema: none that holds others, but a list of
/// numbers, texts and the like.
bool single(const json& value) {
    return !value.is_structured() ||
           (value.is_array() &&
            std::ranges::none_of(value, [](const json& one) { return one.is_structured(); }));
}

/// The value `value` at `at` of a file without a schema.
data_field as_given(const std::string& at, const json& value) {
    data_field out;
    out.at = at;
    out.kind = kind_given(value);
    out.value = value;
    out.there = out.needed = true;
    return out;
}

void walk_given(const json& value, const std::string& at, std::vector<data_field>& out) {
    if (!at.empty() && single(value)) {
        out.push_back(as_given(at, value));
        return;
    }
    const std::string head = at.empty() ? "" : at + "/";
    if (value.is_object())
        for (const auto& [key, held] : value.items())
            walk_given(held, head + place_part(key), out);
    else if (value.is_array())
        for (std::size_t i = 0; i < value.size(); ++i)
            walk_given(value[i], head + std::to_string(i), out);
}

} // namespace

const json* data_schema(std::string_view path) {
    static const std::map<std::string, json, std::less<>> all = [] {
        std::map<std::string, json, std::less<>> read;
        for (const auto& one : data_schema_texts)
            read.emplace(one.name, json::parse(one.text, one.text + one.size));
        return read;
    }();
    for (const auto* const kind : games::pack::kinds_of_place(path))
        if (const auto found = all.find(kind->schema); found != all.end())
            return &found->second;
    return nullptr;
}

std::vector<data_field> data_fields(std::string_view path, const json& doc,
                                    std::string_view under) {
    const json* const root = data_schema(path);
    return root ? data_fields(root, doc, under) : std::vector<data_field>();
}

std::vector<data_field> data_fields(const json* root, const json& doc, std::string_view under) {
    std::vector<data_field> out;
    if (root)
        walker{*root, out}.walk(*root, "", &doc, "", false, 0);
    else
        walk_given(doc, "", out);
    if (!under.empty()) {
        const auto parts = place_parts(under);
        const std::string from = place_of_parts(parts, parts.size());
        std::erase_if(out, [&](const data_field& one) {
            return one.at != from && !one.at.starts_with(from + "/");
        });
    }
    return out;
}

std::optional<data_field> data_field_at(std::string_view path, const json& doc,
                                        std::string_view at) {
    const json* const root = data_schema(path);
    return root ? data_field_at(root, doc, at) : std::nullopt;
}

std::optional<data_field> data_field_at(const json* root, const json& doc, std::string_view at) {
    const auto parts = place_parts(at);
    if (parts.empty())
        return std::nullopt;
    if (!root) {
        const json* held = &doc;
        std::string joined;
        for (const auto& name : parts) {
            std::size_t index = 0;
            const auto read = std::from_chars(name.data(), name.data() + name.size(), index);
            if (held->is_object() && held->contains(name))
                held = &(*held)[name];
            else if (held->is_array() && read.ec == std::errc() &&
                     read.ptr == name.data() + name.size() && index < held->size())
                held = &(*held)[index];
            else
                return std::nullopt;
            joined += (joined.empty() ? "" : "/") + place_part(name);
        }
        return single(*held) ? std::optional(as_given(joined, *held)) : std::nullopt;
    }
    const json* value = &doc;
    json part = plain(*root, *root, value);
    std::string meaning = part.value("description", std::string()), joined;
    bool needed = false;
    for (const auto& name : parts) {
        json next;
        const json* held = nullptr;
        const auto type = type_of(part, value);
        if (type == "array") {
            std::size_t index = 0;
            const auto read = std::from_chars(name.data(), name.data() + name.size(), index);
            if (read.ec != std::errc() || read.ptr != name.data() + name.size() || !value ||
                !value->is_array() || index >= value->size() || !part.contains("items"))
                return std::nullopt;
            next = part["items"];
            held = &(*value)[index];
            needed = true; // (one of a list is not taken away by itself)
        } else {
            const json* const member = member_of(part, name);
            if (!member)
                return std::nullopt;
            next = *member;
            if (value && value->is_object() && value->contains(name))
                held = &(*value)[name];
            needed = part.contains("required") &&
                     std::ranges::find(part["required"], json(name)) != part["required"].end();
        }
        joined += (joined.empty() ? "" : "/") + place_part(name);
        meaning = part.value("description", meaning);
        value = held;
        part = plain(*root, next, value);
    }
    const auto type = type_of(part, value);
    if (type == "object" || (type == "array" && !simple_list(*root, part, value)))
        return std::nullopt;
    return described(*root, part, joined, value, meaning, needed);
}

json whole_or_not(double value) {
    if (value == std::floor(value) && std::abs(value) < 1e15)
        return static_cast<long long>(value);
    return value;
}

std::string range_words(const data_field& field) {
    if (!field.one_of.empty()) {
        std::string all;
        for (const auto& one : field.one_of)
            all += (all.empty() ? "" : ", ") +
                   (one.is_string() ? one.get<std::string>() : one_line(one));
        return tr("data_fields.one_these", {all});
    }
    const std::string kind = field.kind == "list" ? tr("data_fields.list") : "a " + field.kind;
    std::string out = field.kind == "true or false" ? "true or false" : kind;
    if (field.kind == "null")
        return "null";
    if (field.least && field.most)
        out += tr("data_fields.to",
                  {(field.kind == "list" ? tr("data_fields.numbers_from") : tr("data_fields.from")),
                   one_line(whole_or_not(*field.least)), one_line(whole_or_not(*field.most))});
    else if (field.least)
        out += tr("data_fields.more", {one_line(whole_or_not(*field.least))});
    else if (field.most)
        out += tr("data_fields.less", {one_line(whole_or_not(*field.most))});
    return out;
}

bool may_be(const data_field& field, const json& value) {
    if (value.is_null())
        return field.or_null || field.kind == "null";
    if (!field.one_of.empty())
        return std::ranges::find(field.one_of, value) != field.one_of.end();
    const auto in_range = [&](const json& one) {
        return !one.is_number() || ((!field.least || one.get<double>() >= *field.least) &&
                                    (!field.most || one.get<double>() <= *field.most));
    };
    if (field.kind == "whole number")
        return value.is_number_integer() && in_range(value);
    if (field.kind == "number")
        return value.is_number() && in_range(value);
    if (field.kind == "true or false")
        return value.is_boolean();
    if (field.kind == "text")
        return value.is_string();
    return value.is_array() && std::ranges::all_of(value, in_range);
}

} // namespace starspeed::studio
