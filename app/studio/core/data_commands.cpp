// The studio's commands for any single value of a pack's data files, all named `data.`: see
// commands.h. They are the way to a value that no other command changes.

#include "studio/core/data_edit.h"
#include "studio/core/data_fields.h"
#include "studio/core/json_edit.h"
#include "studio/core/made_files.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

/// The most values one answer lists.
constexpr std::size_t most_listed = 400;

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

json number(double value) {
    if (value == std::floor(value) && std::abs(value) < 1e15)
        return static_cast<long long>(value);
    return value;
}

/// The ranges that another file of the pack gives: a system's fields and what a people begins with.
void narrow(const project& pack, const std::string& file, data_field& field) {
    const bool cluster = file.starts_with("clusters/");
    const std::string_view key = cluster ? "/fields/" : "/starting_record/";
    const auto at = field.at.rfind(key);
    if ((!cluster && file != "species.json") || at == std::string::npos)
        return;
    const auto text = pack.read(cluster ? "rules/systems.json" : "rules/species_fields.json");
    if (!text || !*text)
        return;
    const auto range = json_at(**text, "fields/" + field.at.substr(at + key.size()));
    if (!range || !range->is_object())
        return;
    if (range->contains("min") && (*range)["min"].is_number())
        field.least = (*range)["min"].get<double>();
    if (range->contains("max") && (*range)["max"].is_number())
        field.most = (*range)["max"].get<double>();
}

json shown(const data_field& field) {
    json out{{"at", field.at}, {"value", field.value}, {"there", field.there}};
    if (!field.meaning.empty())
        out["meaning"] = field.meaning;
    out["kind"] = field.kind + (field.or_null ? " or null" : "");
    if (field.least)
        out["least"] = number(*field.least);
    if (field.most)
        out["most"] = number(*field.most);
    if (!field.one_of.empty())
        out["one_of"] = field.one_of;
    if (!field.usual.is_null())
        out["usual"] = field.usual;
    if (field.needed)
        out["needed"] = true;
    return out;
}

/// Why the studio does not change the file, or nothing.
std::optional<std::string> only_read(const std::vector<maker>& makers, const std::string& file) {
    return written_by_a_tool(makers, file, "{}", "{}");
}

/// A data file as a command read it.
struct read_file {
    std::string path, text;
    json doc;
};

core::result<read_file> data_file(studio_session& on, const json& args) {
    const auto file = args["file"].get<std::string>();
    if (!is_data_file(file) || !data_schema(file))
        return refuse(file + " is not a data file the studio knows. The command data.fields "
                             "without arguments lists the data files, for example "
                             "rules/fight.json.");
    const auto text = text_of(on.pack, file);
    if (!text) {
        // (The game may have the values all the same.)
        if (text.error().code == core::errc::not_found)
            if (const auto game = read_held_game(on.pack); game && from_program(*game, file))
                return refuse(copy_it_first(*game, file));
        return std::unexpected(text.error());
    }
    auto doc = parse_json(*text);
    if (!doc)
        return refuse("The studio cannot read " + file + ", because it " + doc.error().message +
                      ".");
    return read_file{file, *text, std::move(*doc)};
}

result fields(studio_session& on, const std::string&, const json& args) {
    const auto makers = makers_of(on.pack);
    if (!makers)
        return std::unexpected(makers.error());
    if (!args.contains("file")) {
        json files = json::array();
        for (const auto& path : on.pack.files()) {
            const auto* const schema = is_data_file(path) ? data_schema(path) : nullptr;
            if (!schema)
                continue;
            json one{{"file", path}, {"holds", schema->value("description", std::string())}};
            const auto why = only_read(*makers, path);
            one["editable"] = !why;
            if (why)
                one["why"] = "The studio only reads it, because " + *why + ".";
            files.push_back(std::move(one));
        }
        json out{{"files", files}};
        if (const auto game = read_game(on.pack)) {
            for (const auto& path : game->data().program_files)
                out["files"].push_back({{"file", path},
                                        {"from_program", true},
                                        {"editable", false},
                                        {"why", copy_it_first(*game, path)}});
        } else {
            out["says"] = json::array({game.error().message});
        }
        return out;
    }
    const auto read = data_file(on, args);
    if (!read)
        return std::unexpected(read.error());
    const auto under = args.value("at", std::string());
    auto found = data_fields(read->path, read->doc, under);
    if (found.empty())
        return core::fail(core::errc::not_found, read->path + " has no value at '" + under +
                                                     "'. Leave out 'at' to list them all.");
    json list = json::array();
    for (auto& one : found) {
        if (list.size() == most_listed)
            break;
        narrow(on.pack, read->path, one);
        list.push_back(shown(one));
    }
    json out{{"file", read->path}, {"fields", list}};
    if (const auto why = only_read(*makers, read->path))
        out["why_not_editable"] = "The studio only reads it, because " + *why + ".";
    if (found.size() > most_listed)
        out["says"] =
            json::array({"The file has " + std::to_string(found.size()) +
                         " values, and the first " + std::to_string(most_listed) +
                         " are listed. Give 'at' to list a part of them, for example at=" +
                         found.back().at.substr(0, found.back().at.find('/')) + "."});
    return out;
}

result get(studio_session& on, const std::string&, const json& args) {
    const auto read = data_file(on, args);
    if (!read)
        return std::unexpected(read.error());
    const auto at = args["at"].get<std::string>();
    auto field = data_field_at(read->path, read->doc, at);
    if (field) {
        narrow(on.pack, read->path, *field);
        json out{{"file", read->path}};
        out.update(shown(*field));
        return out;
    }
    const auto value = json_at(read->text, at);
    if (!value)
        return core::fail(core::errc::not_found, read->path + " has no value at '" + at +
                                                     "'. The command data.fields "
                                                     "file=" +
                                                     read->path + " lists its values.");
    return json{{"file", read->path}, {"at", at}, {"value", *value}, {"there", true}};
}

/// What a value may be, in words.
std::string range_words(const data_field& field) {
    if (!field.one_of.empty()) {
        std::string all;
        for (const auto& one : field.one_of)
            all += (all.empty() ? "" : ", ") +
                   (one.is_string() ? one.get<std::string>() : one_line(one));
        return "one of these: " + all;
    }
    const std::string kind = field.kind == "list" ? "a list" : "a " + field.kind;
    std::string out = field.kind == "true or false" ? "true or false" : kind;
    if (field.kind == "null")
        return "null";
    if (field.least && field.most)
        out += (field.kind == "list" ? " of numbers from " : " from ") +
               one_line(number(*field.least)) + " to " + one_line(number(*field.most));
    else if (field.least)
        out += " of " + one_line(number(*field.least)) + " or more";
    else if (field.most)
        out += " of " + one_line(number(*field.most)) + " or less";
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

result set(studio_session& on, const std::string& command, const json& args) {
    const auto read = data_file(on, args);
    if (!read)
        return std::unexpected(read.error());
    const auto& [file, text, doc] = *read;
    const auto at = args["at"].get<std::string>();
    auto field = data_field_at(file, doc, at);
    if (!field)
        return core::fail(core::errc::not_found, file + " has no single value at '" + at +
                                                     "'. The command data.fields "
                                                     "file=" +
                                                     file + " lists its values.");
    narrow(on.pack, file, *field);
    const auto& value = args["value"];
    if (file.starts_with("clusters/") && field->at.ends_with("/name"))
        return refuse("A system's name has a command of its own, for example system.rename "
                      "system=Harbour name=\"Far Reach\". Nothing was written.");
    if (file.starts_with("clusters/") && field->at.ends_with("/retired"))
        return refuse("A system is taken out of new games with system.remove and brought back with "
                      "system.restore, for example system.remove system=Harbour. Nothing was "
                      "written.");
    if (file.starts_with("clusters/") && field->at.ends_with("/id"))
        return refuse("A system's id is what other files find it by, so the studio does not change "
                      "it. The name that is shown is changed with system.rename. Nothing was "
                      "written.");
    // (Null takes a value out of the file, except where the file must have one and it may be null,
    // as in a list.)
    const bool taken_out = value.is_null() && !field->needed;
    if (!taken_out && !may_be(*field, value))
        return refuse(
            "The value at " + field->at + " of " + file + " must be " + range_words(*field) +
            (field->needed
                 ? (field->or_null ? ", or null." : ".")
                 : ", or null, which takes it out of the file" +
                       (field->usual.is_null() ? std::string(".")
                                               : " (it is then " + one_line(field->usual) + ").")));
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    data_edit edit(on);
    edit.made_from(file, text);
    const auto ok =
        taken_out ? edit.remove(file, field->at, true) : edit.set(file, field->at, value);
    if (!ok)
        return std::unexpected(ok.error());
    return edit.finish(command, args, *game);
}

} // namespace

void add_data_commands(std::vector<command>& all) {
    static const argument file{"file", type::text, true,
                               "the data file, as a path in the pack, as rules/fight.json"};
    all.push_back({"data.fields",
                   false,
                   "the data files of the pack; or, with file, its values, each with what it "
                   "means, what it may be and what it is where it is left out",
                   {{"file", type::text, false, "the data file, as a path in the pack"},
                    {"at", type::text, false, "only the values at this place or below it"}},
                   fields});
    all.push_back({"data.get",
                   false,
                   "one value of a data file, with what it means and what it may be",
                   {file, {"at", type::text, true, "its place, as data.fields tells it"}},
                   get});
    all.push_back(
        {"data.set", true,
         "sets one value of a data file. The rest of the file stays as it is. Use the "
         "system., price., people. and journey. commands where they have the value",
         with_data_arguments(
             {file,
              {"at", type::text, true, "its place, as data.fields tells it"},
              {"value", type::any, true, "the value, as JSON; null takes it out of the file"}}),
         set});
}

} // namespace starspeed::studio
