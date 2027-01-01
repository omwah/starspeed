// The studio's commands for any single value of a pack's data files, all named `data.`: see
// commands.h. They are the way to a value that no other command changes.

#include "studio/core/data_edit.h"
#include "studio/core/data_fields.h"
#include "studio/core/json_edit.h"
#include "studio/core/made_files.h"
#include "studio/core/own_data.h"
#include "studio/core/sounds.h"
#include "studio/core/strings.h"
#include "studio/core/system_journeys.h"

#include <algorithm>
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
        out["least"] = whole_or_not(*field.least);
    if (field.most)
        out["most"] = whole_or_not(*field.most);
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
    std::shared_ptr<const json> own; ///< the pack's own schema of it, if it has one
    const json* schema = nullptr;    ///< what its values are told by (null: by themselves)
};

core::result<read_file> data_file(studio_session& on, const json& args) {
    const auto file = args["file"].get<std::string>();
    if (file == cues_file)
        return refuse(tr("data.says_what_sounds_which_has", {file}));
    const bool owned = is_own_data_file(file);
    if (!owned && (!is_data_file(file) || !data_schema(file)))
        return refuse(tr("data.not_data_file_studio_knows", {file}));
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
        return refuse(tr("data.studio_cannot_read_because", {file, doc.error().message}));
    if (!owned)
        return read_file{file, *text, std::move(*doc), nullptr, data_schema(file)};
    auto schema = own_schema(on.pack, file);
    if (!schema)
        return std::unexpected(schema.error());
    const json* const by = schema->get();
    return read_file{file, *text, std::move(*doc), std::move(*schema), by};
}

result fields(studio_session& on, const std::string&, const json& args) {
    const auto makers = makers_of(on.pack);
    if (!makers)
        return std::unexpected(makers.error());
    if (!args.contains("file")) {
        json files = json::array();
        for (const auto& path : on.pack.files()) {
            if (!is_data_file(path))
                continue;
            const auto own = is_own_data_file(path) ? own_schema(on.pack, path)
                                                    : core::result<std::shared_ptr<const json>>();
            const auto* const schema = own && *own ? own->get() : data_schema(path);
            if (!schema && !is_own_data_file(path))
                continue;
            json one{{"file", path},
                     {"holds", schema ? schema->value("description", std::string())
                                      : tr("data.own_without_schema")}};
            const auto why = only_read(*makers, path);
            one["editable"] = !why && own;
            if (why)
                one["why"] = tr("data.studio_only_reads_because", {*why});
            else if (!own)
                one["why"] = own.error().message;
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
    auto found = data_fields(read->schema, read->doc, under);
    if (found.empty())
        return core::fail(core::errc::not_found,
                          tr("data.has_no_value_leave_out", {read->path, under}));
    json list = json::array();
    for (auto& one : found) {
        if (list.size() == most_listed)
            break;
        narrow(on.pack, read->path, one);
        list.push_back(shown(one));
    }
    json out{{"file", read->path}, {"fields", list}};
    if (const auto why = only_read(*makers, read->path))
        out["why_not_editable"] = tr("data.studio_only_reads_because", {*why});
    if (found.size() > most_listed)
        out["says"] = json::array({tr("data.file_has_values_first_listed",
                                      {std::to_string(found.size()), std::to_string(most_listed),
                                       found.back().at.substr(0, found.back().at.find('/'))})});
    return out;
}

result get(studio_session& on, const std::string&, const json& args) {
    const auto read = data_file(on, args);
    if (!read)
        return std::unexpected(read.error());
    const auto at = args["at"].get<std::string>();
    auto field = data_field_at(read->schema, read->doc, at);
    if (field) {
        narrow(on.pack, read->path, *field);
        json out{{"file", read->path}};
        out.update(shown(*field));
        return out;
    }
    const auto value = json_at(read->text, at);
    if (!value)
        return core::fail(core::errc::not_found,
                          tr("data.has_no_value_command_data", {read->path, at}));
    return json{{"file", read->path}, {"at", at}, {"value", *value}, {"there", true}};
}

result set(studio_session& on, const std::string& command, const json& args) {
    const auto read = data_file(on, args);
    if (!read)
        return std::unexpected(read.error());
    const auto& [file, text, doc, own, schema] = *read;
    const auto at = args["at"].get<std::string>();
    auto field = data_field_at(schema, doc, at);
    if (!field)
        return core::fail(core::errc::not_found,
                          tr("data.has_no_single_value_command", {file, at}));
    narrow(on.pack, file, *field);
    const auto& value = args["value"];
    if (file.starts_with("clusters/") && field->at.ends_with("/name"))
        return refuse(tr("data.systems_name_has_command_own"));
    if (file.starts_with("clusters/") && field->at.ends_with("/retired"))
        return refuse(tr("data.system_taken_out_new_games"));
    if (file.starts_with("clusters/") && field->at.ends_with("/id"))
        return refuse(tr("data.systems_id_what_other_files"));
    // (Null takes a value out of the file, except where the file must have one and it may be null,
    // as in a list.)
    const bool taken_out = value.is_null() && !field->needed;
    if (!taken_out && !may_be(*field, value))
        return refuse(tr(
            "data.value_must",
            {field->at, file, range_words(*field),
             (field->needed
                  ? (field->or_null ? tr("data.null_2") : ".")
                  : tr("data.null_which_takes_out_file",
                       {(field->usual.is_null() ? std::string(".")
                                                : tr("data.then", {one_line(field->usual)}))}))}));
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    data_edit edit(on);
    edit.made_from(file, text);
    const auto ok =
        taken_out ? edit.remove(file, field->at, true) : edit.set(file, field->at, value);
    if (!ok)
        return std::unexpected(ok.error());
    const auto parts = place_parts(field->at);
    const bool moves = file.starts_with("clusters/") && parts.size() > 2 && parts[0] == "systems" &&
                       parts[2] == "position";
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        std::vector<system_place> moved;
        for (const auto& one : systems_of(after))
            if (moves && one.file == file && std::to_string(one.index) == parts[1])
                moved.push_back(one);
        if (moves)
            tell_moves(to, *game, after, moved);
        tell_tank(to, *game, after);
    });
}

} // namespace

void add_data_commands(std::vector<command>& all) {
    static const argument file{"file", type::text, true, tr("data.data_file_path_pack_rules")};
    all.push_back({"data.fields",
                   false,
                   tr("data.data_files_pack_file_values"),
                   {{"file", type::text, false, tr("data.data_file_path_pack")},
                    {"at", type::text, false, tr("data.only_values_place_below")}},
                   fields});
    all.push_back({"data.get",
                   false,
                   tr("data.one_value_data_file_what"),
                   {file, {"at", type::text, true, tr("data.place_data_fields_tells")}},
                   get});
    all.push_back(
        {"data.set", true, tr("data.sets_one_value_data_file"),
         with_data_arguments({file,
                              {"at", type::text, true, tr("data.place_data_fields_tells")},
                              {"value", type::any, true, tr("data.value_json_null_takes_out")}}),
         set});
}

} // namespace starspeed::studio
