// The command that draws a sprite from a 3D model's clips: see sprite_make.h.

#include "games/wide/supply/mesh_content.h"
#include "studio/core/command_table.h"
#include "studio/core/looks.h"
#include "studio/core/made_files.h"
#include "studio/core/pack_lists.h"
#include "studio/core/resources.h"
#include "studio/core/sprite_make.h"
#include "studio/core/strings.h"
#include "tools/pack/sprite_render.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;
namespace present = games::present;
namespace packs = tools::pack;

namespace {

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

std::string text_arg(const json& args, const char* key) {
    return args.contains(key) ? args[key].get<std::string>() : std::string();
}

/// The glTF file of the model `model` (`<set>:<mesh>`), as a path in the pack.
core::result<std::string> file_of_model(const project& pack, const std::string& model) {
    const auto colon = model.find(':');
    const auto path = "models/" + model.substr(0, colon) + ".json";
    const auto text = text_of(pack, path);
    if (!text)
        return std::unexpected(text.error());
    const auto list = games::supply::read_mesh_list_json(*text, path);
    if (!list)
        return std::unexpected(list.error());
    const auto* const mesh = colon == std::string::npos
                                 ? nullptr
                                 : games::supply::mesh_called(*list, model.substr(colon + 1));
    if (!mesh)
        return core::fail(core::errc::not_found, tr("sprite.no_model_file", {model}));
    return "models/" + mesh->file;
}

/// The model `model` (`<set>:<mesh>`) as a sprite is drawn from it, with the changes held.
core::result<packs::sprite_model> sprite_model_of(const project& pack, const std::string& model) {
    const auto file = file_of_model(pack, model);
    if (!file)
        return std::unexpected(file.error());
    return packs::model_for_sprite(
        {[&pack](const std::string& path) -> core::result<core::byte_vector> {
             const auto held = pack.read(path);
             if (!held)
                 return std::unexpected(held.error());
             if (!*held)
                 return core::fail(core::errc::not_found, tr("sprite.no_model_file", {path}));
             return core::byte_vector((*held)->begin(), (*held)->end());
         },
         pack.files()},
        *file, model);
}

result make(studio_session& on, const std::string& command, const json& args) {
    const auto one = resource_called(resources_of(on), text_arg(args, "name"));
    if (!one)
        return std::unexpected(one.error());
    if (one->kind != "model")
        return refuse(tr("sprite.only_model", {one->id()}));
    auto order = sprite_order_of(args);
    if (!order)
        return std::unexpected(order.error());
    const auto model = sprite_model_of(on.pack, one->name);
    if (!model)
        return std::unexpected(model.error());
    const std::string& file = model->file;
    const bool marks = args.value("marks", true);
    if (marks)
        packs::add_marked_moments(*order, *model);

    auto name = text_arg(args, "sprite");
    if (name.empty())
        name = std::filesystem::path(file).stem().string();
    if (!packs::is_sprite_name(name))
        return refuse(tr("sprite.name_not_plain", {name}));
    const std::string path = "sprites/" + name + ".json", sheet = "sprites/" + name + ".png";
    std::vector<packs::ledger_text> ledgers;
    for (const auto& ledger : on.pack.files()) {
        if (!is_ledger(ledger))
            continue;
        const auto text = on.pack.read(ledger);
        if (!text)
            return std::unexpected(text.error());
        if (*text)
            ledgers.emplace_back(ledger, **text);
    }
    if (const auto ase = on.pack.read("sprites/" + name + ".ase"); !ase || *ase)
        return refuse(tr("sprite.drawn_in_aseprite", {name}));
    project::texts_before made_from;
    for (const auto& each : {path, sheet}) {
        if (auto ok = on.pack.spelled_so(each); !ok)
            return std::unexpected(ok.error());
        const auto was = on.pack.read(each);
        if (!was)
            return std::unexpected(was.error());
        if (*was && !args.value("replace", false) && !packs::made_by_render(ledgers, each))
            return refuse(tr("sprite.there_already", {each, name}));
        made_from[each] = *was;
    }

    const auto folder = on.pack.dir() / "sprites";
    auto drawn = packs::render_sprite(
        *model, *order, {name, folder, folder, path, std::nullopt, true, true, made_from[path]});
    if (!drawn)
        return std::unexpected(drawn.error());
    std::vector<std::pair<std::string, std::string>> after{
        {path, drawn->files.json},
        {sheet, std::string(drawn->files.png.begin(), drawn->files.png.end())}};
    auto says = std::move(drawn->says);

    packs::sprite_origin origin;
    origin.name = name;
    origin.model = file;
    for (const auto& path : packs::inputs_of(*order, *model))
        if (path != file)
            origin.beside.push_back(path);
    origin.command = packs::render_command(file, name, *order,
                                           model->usual ? std::string() : model->mesh, marks);
    origin.licence = text_arg(args, "licence");
    origin.source = text_arg(args, "source");
    const auto ledger = packs::ledger_with_sprite(ledgers, origin, drawn->files);
    if (!ledger)
        return std::unexpected(ledger.error());
    if (!*ledger) {
        says.push_back(tr("sprite.no_ledger"));
    } else {
        const auto& [at, text] = **ledger;
        const auto before = std::ranges::find(ledgers, at, &packs::ledger_text::first)->second;
        const auto makers = makers_of(on.pack);
        if (!makers)
            return std::unexpected(makers.error());
        if (written_by_a_tool(*makers, at, before, text)) {
            says.push_back(
                tr("pack_lists.ledger_written_by_tool", {at, tool_that_writes(*makers, at, "")}));
        } else if (text != before) {
            after.emplace_back(at, text);
            made_from[at] = before;
            says.push_back(tr("sprite.listed", {path, sheet, at}));
        }
    }
    // (The first format with sprites in full colour.)
    if (const int format = format_of(on.pack); format < 11)
        says.push_back(tr("sprite.needs_format", {std::to_string(format)}));

    auto out = hold(on, command, std::move(after), made_from);
    if (!out)
        return out;
    (*out)["sprite"] = name;
    (*out)["frames"] = drawn->frames;
    (*out)["size"] = {drawn->width, drawn->height};
    for (const auto& line : says)
        (*out)["says"].push_back(line);
    return out;
}

} // namespace

bool is_sprite_file(std::string_view path) {
    constexpr std::string_view folder = "sprites/";
    if (!path.starts_with(folder))
        return false;
    const auto name = path.substr(folder.size());
    const auto dot = name.rfind('.');
    return dot != std::string_view::npos &&
           (name.substr(dot) == ".json" || name.substr(dot) == ".png") &&
           packs::is_sprite_name(name.substr(0, dot));
}

core::result<present::model_sprite_order> sprite_order_of(const json& args) {
    present::model_sprite_order order;
    for (const auto& one : args.value("clips", json::array())) {
        present::sprite_clip clip;
        if (one.is_string()) {
            clip.clip = one.get<std::string>();
        } else if (one.is_object()) {
            for (const auto& [key, value] : one.items()) {
                if (key == "clip" && value.is_string())
                    clip.clip = value.get<std::string>();
                else if (key == "tag" && value.is_string())
                    clip.tag = value.get<std::string>();
                else if (key == "once" && value.is_boolean())
                    clip.once = value.get<bool>();
                else
                    return refuse(tr("sprite.clip_not_understood", {one.dump()}));
            }
        }
        if (clip.clip.empty() && clip.tag.empty())
            return refuse(tr("sprite.clip_not_understood", {one.dump()}));
        order.clips.push_back(std::move(clip));
    }
    const auto number = [&](const char* key, double& into) -> core::result<void> {
        if (!args.contains(key))
            return {};
        if (!args[key].is_number())
            return refuse(tr("sprite.not_a_number", {key, args[key].dump()}));
        into = args[key].get<double>();
        return {};
    };
    double scale = 0;
    for (const auto& ok :
         {number("turn", order.ways.front().turn), number("down", order.down),
          number("height", order.height), number("scale", scale),
          number("fps", order.frames_a_second), number("light_round", order.light.round),
          number("light_up", order.light.up), number("light_strength", order.light.strength),
          number("ambient", order.light.everywhere)})
        if (!ok)
            return std::unexpected(ok.error());
    for (const auto& [one, other] : {std::pair{"ways", "turn"}, std::pair{"height", "scale"}})
        if (args.contains(one) && args.contains(other))
            return refuse(tr("sprite.one_of_two", {one, other}));
    if (args.contains("scale"))
        order.scale = scale;
    if (args.contains("ways")) {
        order.ways.clear();
        for (const auto& way : args["ways"]) {
            const auto name = way.is_string() ? way.get<std::string>() : way.dump();
            const auto turn = present::turn_of_way(name);
            if (!turn)
                return refuse(tr("sprite.no_such_way", {name}));
            order.ways.push_back({name, *turn});
        }
    }
    order.origin_at_feet = args.value("feet", false);
    return order;
}

core::result<present::model_sprite> sprite_drawn(const project& pack, const std::string& model,
                                                 const json& args) {
    auto order = sprite_order_of(args);
    if (!order)
        return std::unexpected(order.error());
    const auto read = sprite_model_of(pack, model);
    if (!read)
        return std::unexpected(read.error());
    if (args.value("marks", true))
        packs::add_marked_moments(*order, *read);
    return packs::drawn_sprite(*read, *order);
}

bool only_sprites_listed(std::string_view before, std::string_view after) {
    auto files = packs::rendered_in(before);
    files.merge(packs::rendered_in(after));
    return only_entries_added(packs::without_files(before, files),
                              packs::without_files(after, files));
}

void add_sprite_commands(std::vector<command>& all) {
    all.push_back({"sprite.make",
                   true,
                   tr("sprite.make_draws_sprite_from_model"),
                   {{"name", type::text, true, tr("sprite.arg_name")},
                    {"clips", type::list, true, tr("sprite.arg_clips")},
                    {"sprite", type::text, false, tr("sprite.arg_sprite")},
                    {"ways", type::list, false, tr("sprite.arg_ways")},
                    {"turn", type::any, false, tr("sprite.arg_turn")},
                    {"down", type::any, false, tr("sprite.arg_down")},
                    {"height", type::any, false, tr("sprite.arg_height")},
                    {"scale", type::any, false, tr("sprite.arg_scale")},
                    {"fps", type::any, false, tr("sprite.arg_fps")},
                    {"feet", type::flag, false, tr("sprite.arg_feet")},
                    {"marks", type::flag, false, tr("sprite.arg_marks")},
                    {"light_round", type::any, false, tr("sprite.arg_light_round")},
                    {"light_up", type::any, false, tr("sprite.arg_light_up")},
                    {"light_strength", type::any, false, tr("sprite.arg_light_strength")},
                    {"ambient", type::any, false, tr("sprite.arg_ambient")},
                    {"licence", type::text, false, tr("sprite.arg_licence")},
                    {"source", type::text, false, tr("sprite.arg_source")},
                    {"replace", type::flag, false, tr("sprite.arg_replace")}},
                   make});
}

} // namespace starspeed::studio
