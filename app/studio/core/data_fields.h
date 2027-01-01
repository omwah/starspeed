#pragma once
// The values of a pack's data files with what each means, what it may be and what it is where the
// file does not give it: from the schemas of docs/modding/schemas, which are built into the studio
// and which tests hold to the game's readers.

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio {

/// One value of a data file, or one that the file may give.
struct data_field {
    std::string at; ///< its place, as json_edit.h names places
    std::string meaning;
    std::string kind; ///< "whole number", "number", "true or false", "text", "list" or "null"
    std::optional<double> least, most;
    std::vector<nlohmann::ordered_json> one_of; ///< the values it may have, where they are few
    nlohmann::ordered_json usual;               ///< what it is where it is left out; null: not told
    nlohmann::ordered_json value;               ///< null where the file does not give it
    bool there = false;
    bool needed = false;  ///< the file must give it
    bool or_null = false; ///< it may be null too, which is a value of its own
    /// What a script calls it and the unit it says it is in, as `unit_of` names units (empty: the
    /// studio's own words by its name).
    std::string title, unit;
};

/// The schema of the data file `path`, or null where there is none.
const nlohmann::ordered_json* data_schema(std::string_view path);

/// The values of the file `path`, whose text is `doc`, that lie at `under` or below it: those it
/// gives and those it may give.
std::vector<data_field> data_fields(std::string_view path, const nlohmann::ordered_json& doc,
                                    std::string_view under = {});

/// The value at `at` of the file, whether the file gives it or not; none where the file can have no
/// single value there.
std::optional<data_field> data_field_at(std::string_view path, const nlohmann::ordered_json& doc,
                                        std::string_view at);

/// The same by the schema `schema` and not by the file's path. Where it is null the values are
/// those that `doc` gives: each has to be there, and to stay of the kind it is.
std::vector<data_field> data_fields(const nlohmann::ordered_json* schema,
                                    const nlohmann::ordered_json& doc, std::string_view under = {});
std::optional<data_field> data_field_at(const nlohmann::ordered_json* schema,
                                        const nlohmann::ordered_json& doc, std::string_view at);

/// A number as JSON writes it: a whole one without a point.
nlohmann::ordered_json whole_or_not(double value);

/// What the value may be, in words: "a whole number from 1 to 100".
std::string range_words(const data_field& field);

/// Whether the field may have `value`.
bool may_be(const data_field& field, const nlohmann::ordered_json& value);

} // namespace starspeed::studio
