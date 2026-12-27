// The commands that look at everything a pack has, all named `resource.`: see resources.h.

#include "studio/core/command_table.h"
#include "studio/core/resources.h"

#include <algorithm>
#include <cctype>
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
        return refuse("There is no kind of resource named '" + kind + "'. The kinds are " + kinds +
                      ", for example kind=model.");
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
        return refuse("There is no picture of a script. Read " + one->name + " itself.");
    const auto text = text_arg(args, "out");
    const std::filesystem::path out(std::u8string(text.begin(), text.end()));
    if (auto ok = may_draw(on.pack, out); !ok)
        return std::unexpected(ok.error());
    resource_look look;
    if (args.contains("size")) {
        const auto size = args["size"].get<std::int64_t>();
        if (size < 16 || size > 2048)
            return refuse("A size must be a whole number from 16 to 2048: the pixels of the "
                          "picture's longer side, for example size=256.");
        look.size = static_cast<int>(size);
    }
    const auto turned = [&](const char* key, double& into, double least,
                            double most) -> core::result<void> {
        if (!args.contains(key))
            return {};
        if (one->kind != "model" && one->kind != "system")
            return refuse("Only a model and a star system can be turned: leave " +
                          std::string(key) + " out for " + one->id() + ".");
        if (!args[key].is_number() || args[key].get<double>() < least ||
            args[key].get<double>() > most)
            return refuse("'" + std::string(key) + "' must be a number of degrees from " +
                          std::to_string(static_cast<int>(least)) + " to " +
                          std::to_string(static_cast<int>(most)) + ", for example " + key + "=30.");
        into = args[key].get<double>();
        return {};
    };
    if (auto ok = turned("yaw", look.yaw, -360, 360); !ok)
        return std::unexpected(ok.error());
    if (auto ok = turned("down", look.down, -89, 89); !ok)
        return std::unexpected(ok.error());
    if (args.contains("tick")) {
        look.tick = args["tick"].get<std::int64_t>();
        if (one->kind != "scene" && one->kind != "movement" && one->kind != "particle")
            return refuse(
                "Only a scene, a movement and particles have a tick: leave tick out for " +
                one->id() + ".");
        if (look.tick < 0 || look.tick > 360000)
            return refuse("A tick must be a whole number from 0 to 360000, for example 70 for one "
                          "second.");
    }
    if (!on.draw_resource)
        return core::fail(core::errc::unsupported,
                          "This copy of the studio was built without its window, so it cannot draw "
                          "pictures of resources. Use a copy that has the window.");
    if (auto ok = on.draw_resource(on.pack, *one, look, out); !ok)
        return std::unexpected(ok.error());
    return json{{"name", one->id()}, {"picture", text}};
}

result star(studio_session& on, const std::string&, const json& args) {
    const auto one = resource_called(resources_of(on), text_arg(args, "name"));
    if (!one)
        return std::unexpected(one.error());
    if (!can_be_marked(one->id()))
        return refuse("The studio cannot star " + one->id() +
                      ", because its name is not UTF-8 text. Give the file another name, for "
                      "example door.wav.");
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
    const argument name{"name", type::text, true,
                        "the resource, as model:ships:tug, or its name alone where only one has "
                        "it"};
    all.push_back(
        {"resource.list",
         false,
         "everything the pack has: scenes, models, kinds of particles, pictures, sprites, sounds, "
         "music, movements, rooms, conversations, encounters, star systems and scripts",
         {{"kind", type::text, false, "one kind only, as model or sound"},
          {"find", type::text, false, "only those with this in their name"},
          {"used_by", type::text, false, "only what this one names, as scene:fly_by"},
          {"starred", type::flag, false, "only those that are starred, or that are not"}},
         list_them});
    all.push_back({"resource.show",
                   false,
                   "one resource: its files, what names it (used_by) and what it names (uses)",
                   {name},
                   show});
    all.push_back(
        {"resource.preview",
         false,
         "a picture of a resource: a picture or a sprite, a model, a star system, a moment of a "
         "scene or a movement, particles as they fly, a room, a conversation or an encounter as "
         "the game draws it, or "
         "the shape of a sound",
         {name,
          {"out", type::text, true, "the .png file"},
          {"size", type::whole, false, "the picture's longer side at most, 16 to 2048 (256)"},
          {"yaw", type::any, false, "a model or a star system: degrees round it (215)"},
          {"down", type::any, false, "a model or a star system: degrees above it (22)"},
          {"tick", type::whole, false, "a scene, a movement or particles: the tick (70 a second)"}},
         preview});
    all.push_back({"resource.star",
                   false,
                   "stars a resource, or takes its star away; stars are yours and are kept outside "
                   "the pack",
                   {name, {"on", type::flag, false, "false takes the star away"}},
                   star});
}

} // namespace starspeed::studio
