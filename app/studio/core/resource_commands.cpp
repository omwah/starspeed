// The commands that look at everything a pack has, all named `resource.`: see resources.h.

#include "studio/core/command_table.h"
#include "studio/core/looks.h"
#include "studio/core/resources.h"
#include "studio/core/strings.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <system_error>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

std::string text_arg(const json& args, const char* key) {
    return args.contains(key) ? args[key].get<std::string>() : std::string();
}

bool found_in(const std::string& text, const std::string& find) {
    return std::search(text.begin(), text.end(), find.begin(), find.end(), [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) ==
                      std::tolower(static_cast<unsigned char>(b));
           }) != text.end();
}

json told(const resource& one, const resource_marks& marks) {
    json out{{"name", one.id()}, {"kind", one.kind}, {"title", one.title}};
    if (!one.files.empty())
        out["file"] = one.files.front();
    if (!one.moves.empty())
        out["moves"] = one.moves;
    if (one.radius > 0)
        out["radius"] = one.radius;
    out["starred"] = std::ranges::find(marks.starred, one.id()) != marks.starred.end();
    return out;
}

result list_them(studio_session& on, const std::string&, const json& args) {
    const auto kind = text_arg(args, "kind"), find = text_arg(args, "find");
    if (!kind.empty() && std::ranges::find(resource_kinds, kind) == std::end(resource_kinds)) {
        std::string kinds;
        for (const auto one : resource_kinds)
            kinds += (kinds.empty() ? "" : ", ") + std::string(one);
        return refuse(tr("resource.there_no_kind_resource_named", {kind, kinds}));
    }
    const auto marks = read_marks(on.pack);
    if (!marks)
        return std::unexpected(marks.error());
    const auto list = resources_of(on);
    std::map<std::string, std::vector<std::string>> uses;
    std::string user;
    if (args.contains("used_by")) {
        const auto by = resource_called(list, text_arg(args, "used_by"));
        if (!by)
            return std::unexpected(by.error());
        user = by->id();
        uses = uses_of(on.pack, list);
    }
    json out{{"resources", json::array()}};
    for (const auto& one : list.all) {
        json entry = told(one, *marks);
        if ((!kind.empty() && one.kind != kind) ||
            (!find.empty() && !found_in(one.id(), find) && !found_in(one.title, find)) ||
            (args.contains("starred") && args["starred"] != entry["starred"]))
            continue;
        if (!user.empty()) {
            const auto users = uses.find(one.id());
            if (users == uses.end() ||
                std::ranges::find(users->second, user) == users->second.end())
                continue;
        }
        out["resources"].push_back(std::move(entry));
    }
    if (!list.troubles.empty())
        out["says"] = list.troubles;
    return out;
}

result show(studio_session& on, const std::string&, const json& args) {
    const auto list = resources_of(on);
    const auto one = resource_called(list, text_arg(args, "name"));
    if (!one)
        return std::unexpected(one.error());
    const auto marks = read_marks(on.pack);
    if (!marks)
        return std::unexpected(marks.error());
    json out = told(*one, *marks);
    out["files"] = json::array();
    for (const auto& file : one->files) {
        json entry{{"file", file}};
        std::error_code error;
        const auto bytes = std::filesystem::file_size(
            on.pack.dir() / std::filesystem::path(std::u8string(file.begin(), file.end())), error);
        if (!error)
            entry["bytes"] = bytes;
        out["files"].push_back(std::move(entry));
    }
    if (one->kind == "model") {
        out["clips"] = out["parts"] = json::array();
        if (const auto moves = moves_of_model(on.pack, one->name); !moves) {
            out["says"] = json::array({moves.error().message});
        } else {
            for (const auto& clip : moves->clips) {
                json entry{
                    {"clip", clip.name},
                    {"seconds", std::round(static_cast<double>(clip.microseconds) / 1e4) / 100}};
                // (One it shares with other models, by the file it is in, and its named moments.)
                if (!clip.file.empty())
                    entry["from"] = "models/" + clip.file;
                for (const auto& mark : clip.marks) {
                    json one{{"at", static_cast<double>(mark.at) / 1e6}, {"name", mark.name}};
                    if (!mark.sound.empty())
                        one["sound"] = mark.sound;
                    entry["marks"].push_back(std::move(one));
                }
                out["clips"].push_back(std::move(entry));
            }
            out["parts"] = moves->parts;
            out["moves"] = flight_of_model(on.pack, one->name);
            if (!moves->fault.empty())
                out["says"] = json::array({moves->fault});
            for (const auto& why : moves->left_out)
                out["says"].push_back(why);
        }
    }
    const auto uses = uses_of(on.pack, list);
    const auto users = uses.find(one->id());
    out["used_by"] = users == uses.end() ? json::array() : json(users->second);
    json used = json::array();
    for (const auto& [id, by] : uses)
        if (std::ranges::find(by, one->id()) != by.end())
            used.push_back(id);
    out["uses"] = std::move(used);
    return out;
}

result preview(studio_session& on, const std::string&, const json& args) {
    const auto one = resource_called(resources_of(on), text_arg(args, "name"));
    if (!one)
        return std::unexpected(one.error());
    if (one->kind == "script")
        return refuse(tr("resource.there_no_picture_script_read", {one->name}));
    const auto text = text_arg(args, "out");
    const std::filesystem::path out(std::u8string(text.begin(), text.end()));
    if (auto ok = may_draw(on.pack, out); !ok)
        return std::unexpected(ok.error());
    resource_look look;
    if (args.contains("size")) {
        const auto size = args["size"].get<std::int64_t>();
        if (size < 16 || size > 2048)
            return refuse(tr("resource.size_must_whole_number_from"));
        look.size = static_cast<int>(size);
    }
    const auto turned = [&](const char* key, double& into, double least,
                            double most) -> core::result<void> {
        if (!args.contains(key))
            return {};
        if (one->kind != "model" && one->kind != "system")
            return refuse(tr("resource.only_model_star_system_can", {std::string(key), one->id()}));
        if (!args[key].is_number() || args[key].get<double>() < least ||
            args[key].get<double>() > most)
            return refuse(tr("resource.must_number_degrees_from_30",
                             {std::string(key), std::to_string(static_cast<int>(least)),
                              std::to_string(static_cast<int>(most)), key}));
        into = args[key].get<double>();
        return {};
    };
    if (auto ok = turned("yaw", look.yaw, -360, 360); !ok)
        return std::unexpected(ok.error());
    if (auto ok = turned("down", look.down, -89, 89); !ok)
        return std::unexpected(ok.error());
    if (args.contains("clip")) {
        look.clip = text_arg(args, "clip");
        if (one->kind != "model")
            return refuse(tr("resource.only_model_has_clips", {one->id()}));
        const auto moves = moves_of_model(on.pack, one->name);
        if (!moves)
            return std::unexpected(moves.error());
        if (!moves->clip_of(look.clip)) {
            std::string have;
            for (const auto& clip : moves->clips)
                have += (have.empty() ? "" : ", ") + clip.name;
            return refuse(have.empty()
                              ? tr("resource.model_has_no_clips", {one->id()})
                              : tr("resource.model_has_no_clip", {one->id(), look.clip, have}));
        }
    }
    if (args.contains("move")) {
        if (one->kind != "model" || args.contains("clip"))
            return refuse(tr("resource.move_of_a_model", {one->id()}));
        const auto count = flight_of_model(on.pack, one->name).size();
        const auto index = args["move"].get<std::int64_t>();
        if (index < 0 || static_cast<std::uint64_t>(index) >= count)
            return refuse(tr("resource.no_such_move",
                             {one->id(), std::to_string(index), std::to_string(count)}));
        look.move = static_cast<int>(index);
    }
    if (args.contains("tick")) {
        look.tick = args["tick"].get<std::int64_t>();
        if (one->kind != "scene" && one->kind != "movement" && one->kind != "particle" &&
            look.clip.empty() && look.move < 0)
            return refuse(tr("resource.only_scene_movement_particles_have", {one->id()}));
        if (look.tick < 0 || look.tick > 360000)
            return refuse(tr("resource.tick_must_whole_number_from"));
    }
    if (!on.draw_resource)
        return core::fail(core::errc::unsupported, tr("resource.copy_studio_built_without_window"));
    if (auto ok = on.draw_resource(on.pack, *one, look, out); !ok)
        return std::unexpected(ok.error());
    return json{{"name", one->id()}, {"picture", text}};
}

result star(studio_session& on, const std::string&, const json& args) {
    const auto one = resource_called(resources_of(on), text_arg(args, "name"));
    if (!one)
        return std::unexpected(one.error());
    if (!can_be_marked(one->id()))
        return refuse(tr("resource.studio_cannot_star_because_name", {one->id()}));
    auto marks = read_marks(on.pack);
    if (!marks)
        return std::unexpected(marks.error());
    const bool wanted = args.value("on", true);
    std::erase(marks->starred, one->id());
    if (wanted)
        marks->starred.push_back(one->id());
    if (auto ok = write_starred(on.pack, marks->starred); !ok)
        return std::unexpected(ok.error());
    return json{{"name", one->id()}, {"starred", wanted}};
}

} // namespace

void add_resource_commands(std::vector<command>& all) {
    const argument name{"name", type::text, true, tr("resource.resource_model_ships_tug_name")};
    all.push_back({"resource.list",
                   false,
                   tr("resource.everything_pack_has_scenes_models"),
                   {{"kind", type::text, false, tr("resource.one_kind_only_model_sound")},
                    {"find", type::text, false, tr("resource.only_those_their_name")},
                    {"used_by", type::text, false, tr("resource.only_what_one_names_scene")},
                    {"starred", type::flag, false, tr("resource.only_those_starred_not")}},
                   list_them});
    all.push_back(
        {"resource.show", false, tr("resource.one_resource_files_what_names"), {name}, show});
    all.push_back({"resource.preview",
                   false,
                   tr("resource.picture_resource_picture_sprite_model"),
                   {name,
                    {"out", type::text, true, tr("resource.png_file")},
                    {"size", type::whole, false, tr("resource.pictures_longer_side_most_16")},
                    {"yaw", type::any, false, tr("resource.model_star_system_degrees_round")},
                    {"down", type::any, false, tr("resource.model_star_system_degrees_above")},
                    {"clip", type::text, false, tr("resource.model_clip_plays")},
                    {"move", type::whole, false, tr("resource.model_move_makes")},
                    {"tick", type::whole, false, tr("resource.scene_movement_particles_tick_70")}},
                   preview});
    all.push_back({"resource.star",
                   false,
                   tr("resource.stars_resource_takes_star_away"),
                   {name, {"on", type::flag, false, tr("resource.false_takes_star_away")}},
                   star});
}

} // namespace starspeed::studio
