#include "games/wide/pack/data_schema.h"

#include "core/json_fault.h"
#include "core/words.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <utility>

namespace starspeed::games::pack {

namespace {

using json = nlohmann::ordered_json;
using core::tr;

constexpr std::string_view defs_head = "#/$defs/";

/// The features the studio reads (app/studio/core/data_fields.cpp), and the notes beside them.
constexpr std::array known{"$schema",
                           "title",
                           "description",
                           "default",
                           "type",
                           "enum",
                           "const",
                           "minimum",
                           "maximum",
                           "properties",
                           "required",
                           "additionalProperties",
                           "patternProperties",
                           "items",
                           "oneOf",
                           "anyOf",
                           "$ref",
                           "$defs"};
constexpr std::array kinds{"object", "array", "string", "integer", "number", "boolean", "null"};

template <class List> bool in(const List& list, std::string_view word) {
    return std::ranges::find(list, word) != list.end();
}

template <class List> std::string listed(const List& list) {
    std::string out;
    for (const std::string_view one : list)
        out += (out.empty() ? "" : ", ") + std::string(one);
    return out;
}

/// `key` added to the place `at`, with a `/` in it written `~1`.
std::string below(const std::string& at, const std::string& key) {
    std::string out = at.empty() ? "" : at + "/";
    for (std::size_t i = 0; i < key.size(); ++i)
        if (key[i] == '/')
            out += "~1";
        else if (key[i] == '~' && i + 1 < key.size() && (key[i + 1] == '0' || key[i + 1] == '1'))
            out += "~0";
        else
            out += key[i];
    return out;
}

// ---- the schema --------------------------------------------------------------------------------

struct schema_reader {
    const json& root;
    std::vector<data_fault>& out;

    void fault(const std::string& at, std::string what) { out.push_back({at, std::move(what)}); }

    /// Whether the value of `key` is of a kind; if not, that is told with an example.
    bool is(bool fine, const std::string& at, const char* key, const char* wanted,
            const char* example) {
        if (!fine)
            fault(below(at, key), tr("data_schema.value_of_feature", {key, tr(wanted), example}));
        return fine;
    }

    void parts(const json& of, const std::string& at) {
        for (const auto& [name, part] : of.items())
            read(part, below(at, name));
    }

    void read(const json& part, const std::string& at) {
        if (!part.is_object())
            return fault(at, tr("data_schema.not_object", {core::json_told(part)}));
        const auto has = [&](const char* key) { return part.contains(key); };
        for (const auto& [key, value] : part.items())
            if (!in(known, key))
                fault(below(at, key), tr("data_schema.unknown_feature", {key, listed(known)}));
        for (const char* const key : {"title", "description", "$schema"})
            if (has(key))
                is(part[key].is_string(), at, key, "data_schema.a_text",
                   "\"The price of a pull.\"");
        for (const char* const key : {"minimum", "maximum"})
            if (has(key))
                is(part[key].is_number(), at, key, "data_schema.a_number", "10");
        if (has("type")) {
            const auto kind = [](const json& one) {
                return one.is_string() && in(kinds, one.get_ref<const std::string&>());
            };
            const auto& type = part["type"];
            if (!kind(type) &&
                !(type.is_array() && !type.empty() && std::ranges::all_of(type, kind)))
                fault(below(at, "type"), tr("data_schema.type", {listed(kinds)}));
        }
        if (has("enum"))
            is(part["enum"].is_array() && !part["enum"].empty(), at, "enum",
               "data_schema.values_list", R"(["low", "high"])");
        if (has("required"))
            read_required(part, at);
        for (const char* const key : {"properties", "$defs"})
            if (has(key) && is(part[key].is_object(), at, key, "data_schema.parts_object",
                               R"({"price": {"type": "integer"}})"))
                parts(part[key], below(at, key));
        if (has("$defs") && &part != &root)
            fault(below(at, "$defs"), tr("data_schema.defs_at_top"));
        if (has("additionalProperties") && !part["additionalProperties"].is_boolean())
            read(part["additionalProperties"], below(at, "additionalProperties"));
        if (has("patternProperties") &&
            (!part["patternProperties"].is_object() || part["patternProperties"].size() != 1 ||
             !part["patternProperties"].contains("^_")))
            fault(below(at, "patternProperties"), tr("data_schema.pattern"));
        if (has("items"))
            read(part["items"], below(at, "items"));
        read_forms(part, at);
        if (has("$ref"))
            read_reference(part, at);
    }

    void read_required(const json& part, const std::string& at) {
        const auto& keys = part["required"];
        is(keys.is_array() &&
               std::ranges::all_of(keys, [](const json& one) { return one.is_string(); }),
           at, "required", "data_schema.keys_list", R"(["price", "name"])");
    }

    /// The features beside `beside` that the studio passes over there.
    void nothing_beside(const json& part, const std::string& at, const char* beside) {
        for (const auto& [key, value] : part.items())
            if (key != beside && in(known, key) &&
                !in(std::array{"$schema", "title", "description", "default", "$defs"}, key))
                fault(below(at, key), tr("data_schema.beside", {key, beside}));
    }

    void read_forms(const json& part, const std::string& at) {
        for (const char* const key : {"oneOf", "anyOf"}) {
            if (!part.contains(key) ||
                !is(part[key].is_array() && !part[key].empty(), at, key, "data_schema.forms_list",
                    R"([{"type": "integer"}, {"type": "string"}])"))
                continue;
            const auto place = below(at, key);
            std::size_t number = 0;
            for (const auto& form : part[key]) {
                const auto where = below(place, std::to_string(number++));
                read(form, where);
                // (Beside keys a form says which of them must be given.)
                if (part.contains("properties") && form.is_object())
                    for (const auto& [name, value] : form.items())
                        if (name != "required" && name != "description" && in(known, name))
                            fault(below(where, name), tr("data_schema.form_beside_keys", {name}));
            }
            if (!part.contains("properties"))
                nothing_beside(part, at, key);
            else if (part.contains(key == std::string_view("oneOf") ? "anyOf" : "$ref"))
                fault(place, tr("data_schema.beside",
                                {key, key == std::string_view("oneOf") ? "anyOf" : "$ref"}));
        }
    }

    void read_reference(const json& part, const std::string& at) {
        const auto& ref = part["$ref"];
        const auto* const name = ref.get_ptr<const std::string*>();
        if (!name || !name->starts_with(defs_head) || !root.contains("$defs") ||
            !root["$defs"].is_object() || name->find('/', defs_head.size()) != std::string::npos ||
            !root["$defs"].contains(name->substr(defs_head.size())))
            return fault(below(at, "$ref"), tr("data_schema.reference", {core::json_told(ref)}));
        nothing_beside(part, at, "$ref");
    }

    /// The parts of `$defs` that `part` leads to with the same value, by a reference or a form.
    static void leads_to(const json& part, std::set<std::string>& names) {
        if (!part.is_object())
            return;
        if (part.contains("$ref") && part["$ref"].is_string())
            if (const auto& ref = part["$ref"].get_ref<const std::string&>();
                ref.starts_with(defs_head))
                names.insert(ref.substr(defs_head.size()));
        for (const char* const key : {"oneOf", "anyOf"})
            if (part.contains(key) && part[key].is_array())
                for (const auto& form : part[key])
                    leads_to(form, names);
    }

    /// A part that is defined as itself says nothing of a value, and would be followed for ever:
    /// the parts that lead to no other are taken away until none is left, or only such.
    void read_circles() {
        if (!root.is_object() || !root.contains("$defs") || !root["$defs"].is_object())
            return;
        std::map<std::string, std::set<std::string>> waits, wanted_by;
        std::vector<std::string> done;
        for (const auto& [name, part] : root["$defs"].items()) {
            auto& names = waits[name];
            leads_to(part, names);
            std::erase_if(names, [&](const auto& one) { return !root["$defs"].contains(one); });
            for (const auto& other : names)
                wanted_by[other].insert(name);
        }
        for (const auto& [name, names] : waits)
            if (names.empty())
                done.push_back(name);
        while (!done.empty()) {
            const auto name = done.back();
            done.pop_back();
            waits.erase(name);
            for (const auto& other : wanted_by[name])
                if (const auto at = waits.find(other);
                    at != waits.end() && at->second.erase(name) > 0 && at->second.empty())
                    done.push_back(other);
        }
        for (const auto& [name, names] : waits)
            fault(below("$defs", name), tr("data_schema.circle", {name}));
    }
};

// ---- the file ----------------------------------------------------------------------------------

/// `part` with its reference followed.
const json& followed(const json& root, const json& part) {
    const json* at = &part;
    while (at->contains("$ref"))
        at = &root["$defs"][(*at)["$ref"].get_ref<const std::string&>().substr(defs_head.size())];
    return *at;
}

bool of_kind(std::string_view kind, const json& value) {
    return (kind == "object" && value.is_object()) || (kind == "array" && value.is_array()) ||
           (kind == "string" && value.is_string()) ||
           (kind == "integer" && value.is_number_integer()) ||
           (kind == "number" && value.is_number()) || (kind == "boolean" && value.is_boolean()) ||
           (kind == "null" && value.is_null());
}

std::vector<std::string> kinds_of(const json& part) {
    if (!part.contains("type"))
        return {};
    return part["type"].is_array() ? part["type"].get<std::vector<std::string>>()
                                   : std::vector{part["type"].get<std::string>()};
}

/// A kind of value in words: "a whole number".
std::string kind_words(const std::string& kind) {
    static constexpr std::array words{"data_schema.an_object", "data_schema.a_list",
                                      "data_schema.a_text",    "data_schema.a_whole_number",
                                      "data_schema.a_number",  "data_schema.true_or_false",
                                      "data_schema.null"};
    const auto at = std::ranges::find(kinds, std::string_view(kind)) - kinds.begin();
    return tr(words[static_cast<std::size_t>(at)]);
}

/// A number as it is written: a whole one without a point.
std::string number_words(const json& number) {
    const double value = number.get<double>();
    return number.is_number_float() && value == std::floor(value) && std::abs(value) < 1e15
               ? std::to_string(static_cast<long long>(value))
               : number.dump();
}

/// A value that is as the part says, as JSON, for an example.
std::string example_of(const json& root, const json& given) {
    const json& part = followed(root, given);
    for (const json* const one : {&given, &part}) {
        if (one->contains("default") && !(*one)["default"].is_null())
            return (*one)["default"].dump();
        if (one->contains("const"))
            return (*one)["const"].dump();
        if (one->contains("enum"))
            return (*one)["enum"].front().dump();
    }
    for (const char* const key : {"oneOf", "anyOf"})
        if (part.contains(key) && !part.contains("properties"))
            return example_of(root, part[key].front());
    const auto all = kinds_of(part);
    const std::string kind =
        all.empty() ? part.contains("properties") ? "object" : "string" : all.front();
    if (kind == "integer" || kind == "number")
        return part.contains("minimum")   ? number_words(part["minimum"])
               : part.contains("maximum") ? number_words(part["maximum"])
                                          : "1";
    return kind == "object"    ? "{}"
           : kind == "array"   ? "[]"
           : kind == "boolean" ? "true"
           : kind == "null"    ? "null"
                               : "\"Good morning\"";
}

struct file_reader {
    const json& root;
    /// What is wrong with a value by a list of forms, once it was read: the forms of a value often
    /// lead to the same part for what lies in it, and each level of a file would else be read as
    /// many times more as there are forms.
    mutable std::map<std::pair<const json*, const json*>, std::vector<data_fault>> told;

    void read(const json& given, const std::string& at, const json& value,
              std::vector<data_fault>& out) const {
        const json& part = followed(root, given);
        const auto must = [&](const std::string& wanted) {
            out.push_back({at, tr("data_schema.value_must",
                                  {wanted, core::json_told(value), example_of(root, given)})});
        };
        if (part.contains("const") && part["const"] != value)
            return must(part["const"].dump());
        if (part.contains("enum") && std::ranges::find(part["enum"], value) == part["enum"].end()) {
            std::string all;
            for (const auto& one : part["enum"])
                all += (all.empty() ? "" : ", ") + one.dump();
            return must(tr("data_schema.one_of", {all}));
        }
        const auto wanted = kinds_of(part);
        if (!wanted.empty() && std::ranges::none_of(wanted, [&](const std::string& kind) {
                return of_kind(kind, value);
            })) {
            std::string all;
            for (const auto& kind : wanted)
                all += (all.empty() ? "" : tr("data_schema.or")) + kind_words(kind);
            return must(all);
        }
        if (value.is_number()) {
            if (part.contains("minimum") && value < part["minimum"])
                return must(tr("data_schema.or_more", {number_words(part["minimum"])}));
            if (part.contains("maximum") && value > part["maximum"])
                return must(tr("data_schema.or_less", {number_words(part["maximum"])}));
        }
        if (value.is_object())
            read_keys(part, at, value, out);
        if (value.is_array() && part.contains("items"))
            for (std::size_t i = 0; i < value.size(); ++i)
                read(part["items"], below(at, std::to_string(i)), value[i], out);
        for (const char* const key : {"oneOf", "anyOf"})
            if (part.contains(key))
                add_forms(part[key], at, value, key == std::string_view("oneOf"), out);
    }

    void read_keys(const json& part, const std::string& at, const json& value,
                   std::vector<data_fault>& out) const {
        const json none = json::object();
        const json& keys = part.contains("properties") ? part["properties"] : none;
        if (part.contains("required"))
            for (const auto& key : part["required"])
                if (const auto& name = key.get_ref<const std::string&>(); !value.contains(name))
                    out.push_back(
                        {at, tr("data_schema.key_missing",
                                {name, json(name).dump() + ": " +
                                           (keys.contains(name) ? example_of(root, keys[name])
                                                                : std::string("1"))})});
        for (const auto& [name, held] : value.items()) {
            if (keys.contains(name)) {
                read(keys[name], below(at, name), held, out);
                continue;
            }
            // (A key that begins with `_` is a note.)
            if (name.starts_with("_") || !part.contains("additionalProperties"))
                continue;
            const auto& others = part["additionalProperties"];
            if (others.is_object()) {
                read(others, below(at, name), held, out);
            } else if (!others.get<bool>()) {
                std::vector<std::string> names;
                for (const auto& [one, its] : keys.items())
                    names.push_back(one);
                out.push_back({below(at, name),
                               names.empty() ? tr("data_schema.no_keys")
                                             : tr("data_schema.unknown_key",
                                                  {name, listed(names),
                                                   json(names.front()).dump() + ": " +
                                                       example_of(root, keys[names.front()])})});
            }
        }
    }

    void add_forms(const json& forms, const std::string& at, const json& value, bool one_only,
                   std::vector<data_fault>& out) const {
        auto known_by = told.find({&forms, &value});
        if (known_by == told.end()) {
            std::vector<data_fault> wrong;
            read_forms(forms, at, value, one_only, wrong);
            known_by = told.emplace(std::pair{&forms, &value}, std::move(wrong)).first;
        }
        out.insert(out.end(), known_by->second.begin(), known_by->second.end());
    }

    /// Of several forms the value must have one, or, `one_only`, no more than one.
    void read_forms(const json& forms, const std::string& at, const json& value, bool one_only,
                    std::vector<data_fault>& out) const {
        std::size_t fit = 0;
        // (Where it has none, what is wrong is told by the form that it comes furthest in: one
        // that is wrong at the value itself is of another kind.)
        std::optional<std::vector<data_fault>> nearest;
        std::string all;
        for (const auto& form : forms) {
            std::vector<data_fault> wrong;
            read(form, at, value, wrong);
            if (wrong.empty())
                ++fit;
            else if (all.find(wrong.front().what) == std::string::npos)
                all += " " + wrong.front().what;
            if (!wrong.empty() && !nearest &&
                std::ranges::none_of(wrong, [&](const data_fault& one) { return one.at == at; }))
                nearest = std::move(wrong);
        }
        if (fit == 0 && nearest)
            out.insert(out.end(), nearest->begin(), nearest->end());
        else if (fit == 0)
            out.push_back({at, tr("data_schema.no_form", {all})});
        else if (fit > 1 && one_only)
            out.push_back({at, tr("data_schema.more_forms", {std::to_string(fit)})});
    }
};

} // namespace

std::vector<data_fault> schema_faults(const json& schema) {
    std::vector<data_fault> out;
    schema_reader reader{schema, out};
    reader.read(schema, "");
    reader.read_circles();
    return out;
}

std::vector<data_fault> data_faults(const json& schema, const json& doc) {
    std::vector<data_fault> out;
    file_reader{schema, {}}.read(schema, "", doc, out);
    return out;
}

} // namespace starspeed::games::pack
