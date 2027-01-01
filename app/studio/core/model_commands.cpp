// The studio's commands for what a pack's models do in flight (`moves` of a mesh of a list of
// models): `model.set_move` and `model.remove_move`. `resource.show` tells them. What they write is
// said in docs/modding/experimental/ship-content.md.

#include "games/wide/pack/pack_manifest.h"
#include "games/wide/supply/flight_moves_json.h"
#include "studio/core/command_table.h"
#include "studio/core/json_edit.h"
#include "studio/core/looks.h"
#include "studio/core/made_files.h"
#include "studio/core/resources.h"
#include "studio/core/strings.h"

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

struct about {
    std::string id, name, mesh, file, text;
    std::string at;             ///< the place of its `moves` in `text`
    json moves = json::array(); ///< as the file has them
    bool has = false;           ///< the mesh has the key
};

core::result<about> read_about(studio_session& on, const json& args) {
    const auto one = resource_called(resources_of(on), args["name"].get<std::string>());
    if (!one)
        return std::unexpected(one.error());
    const auto colon = one->name.find(':');
    if (one->kind != "model" || colon == std::string::npos)
        return refuse(tr("model.only_a_model_moves", {one->id()}));
    about out;
    out.id = one->id(), out.name = one->name, out.mesh = one->name.substr(colon + 1);
    out.file = "models/" + one->name.substr(0, colon) + ".json";
    const auto text = text_of(on.pack, out.file);
    if (!text)
        return std::unexpected(text.error());
    out.text = *text;
    const auto mesh = "meshes/" + place_part(out.mesh);
    if (const auto there = json_at(out.text, mesh); !there)
        return refuse(tr("model.not_in_a_list", {out.id, out.file}));
    out.at = mesh + "/moves";
    if (auto had = json_at(out.text, out.at); had) {
        out.has = true;
        if (!had->is_array())
            return refuse(tr("model.moves_no_list", {out.file, out.mesh}));
        out.moves = std::move(*had);
    }
    return out;
}

/// The number the arguments give, of a movement the model has.
core::result<std::size_t> which(const about& of, const json& args) {
    const auto& index = args["index"];
    if (of.moves.empty())
        return refuse(tr("model.has_no_moves", {of.id}));
    if (!index.is_number_integer() || index.get<std::int64_t>() < 0 ||
        index.get<std::uint64_t>() >= of.moves.size())
        return refuse(
            tr("model.no_such_index", {of.id, index.dump(), std::to_string(of.moves.size() - 1)}));
    return index.get<std::size_t>();
}

result told(studio_session& on, const std::string& command, const about& of,
            core::result<std::string> after, json moves) {
    if (!after)
        return std::unexpected(after.error());
    // (A tool of the pack's that writes the list would write over the change.)
    const auto makers = makers_of(on.pack);
    if (!makers)
        return std::unexpected(makers.error());
    if (const auto why = written_by_a_tool(*makers, of.file, of.text, *after))
        return refuse(*why);
    auto out = hold(on, command, {{of.file, std::move(*after)}}, {{of.file, of.text}});
    if (!out)
        return out;
    (*out)["model"] = of.id;
    (*out)["moves"] = std::move(moves);
    return out;
}

result set_move(studio_session& on, const std::string& command, const json& args) {
    const auto of = read_about(on, args);
    if (!of)
        return std::unexpected(of.error());
    std::size_t index = of->moves.size();
    if (args.contains("index")) {
        const auto given = which(*of, args);
        if (!given)
            return std::unexpected(given.error());
        index = *given;
    }
    if (format_of(on.pack) < games::pack::animation_format)
        return refuse(
            tr("model.moves_need_format", {std::to_string(games::pack::animation_format)}));
    json moves = of->moves;
    if (index == moves.size())
        moves.push_back(args["move"]);
    else
        moves[index] = args["move"];
    // (Judged as the game does, and then by what the model has.)
    std::vector<games::supply::flight_move> read;
    if (auto ok = games::supply::read_flight_moves(nlohmann::json(moves), read,
                                                   of->file + ": '" + of->mesh + "'");
        !ok)
        return std::unexpected(ok.error());
    auto has = moves_of_model(on.pack, of->name);
    if (!has)
        return std::unexpected(has.error());
    const auto& one = read[index];
    if (!one.clip.empty() ? !has->clip_of(one.clip) : !has->has_part(one.part)) {
        auto why = games::supply::not_of_model(*has, of->id, one.clip.empty() ? one.part : one.clip,
                                               one.clip.empty() ? games::supply::moved_kind::part
                                                                : games::supply::moved_kind::clip);
        if (!why.ends_with('.'))
            why += '.';
        return refuse(std::move(why));
    }
    return told(on, command, *of,
                !of->has ? json_set(of->text, of->at, moves)
                         : json_set(of->text,
                                    of->at + "/" +
                                        (index == of->moves.size() ? "-" : std::to_string(index)),
                                    args["move"]),
                moves);
}

result remove_move(studio_session& on, const std::string& command, const json& args) {
    const auto of = read_about(on, args);
    if (!of)
        return std::unexpected(of.error());
    const auto index = which(*of, args);
    if (!index)
        return std::unexpected(index.error());
    json moves = of->moves;
    moves.erase(moves.begin() + static_cast<std::ptrdiff_t>(*index));
    return told(
        on, command, *of,
        json_remove(of->text, moves.empty() ? of->at : of->at + "/" + std::to_string(*index)),
        moves);
}

} // namespace

void add_model_commands(std::vector<command>& all) {
    const argument name{"name", type::text, true, tr("model.which_model")};
    all.push_back({"model.set_move",
                   true,
                   tr("model.sets_a_move"),
                   {name,
                    {"move", type::object, true, tr("model.the_move")},
                    {"index", type::whole, false, tr("model.which_to_change")}},
                   set_move});
    all.push_back({"model.remove_move",
                   true,
                   tr("model.removes_a_move"),
                   {name, {"index", type::whole, true, tr("model.which_to_remove")}},
                   remove_move});
}

} // namespace starspeed::studio
