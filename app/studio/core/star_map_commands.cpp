// The studio's commands for how the star map in three dimensions looks, all named `starmap.`: see
// commands.h. What they change is `content/star_map.json`.

#include "games/builtin_modules.h"
#include "games/common/screens/chart_layout.h"
#include "games/common/screens/star_map_dots.h"
#include "games/common/trade/trade.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/pack_manifest.h"
#include "games/wide/supply/star_map_json.h"
#include "studio/core/data_edit.h"
#include "studio/core/data_fields.h"
#include "studio/core/held_game.h"
#include "studio/core/json_edit.h"
#include "studio/core/pack_lists.h"
#include "studio/core/star_map.h"
#include "studio/core/strings.h"
#include "studio/core/system_file.h"

#include <algorithm>
#include <array>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

namespace map = games::screens::star_map;
using look_of = games::supply::star_map_look;

const std::string file(star_map_file);

/// What `starmap.set_system` takes.
constexpr std::array<const char*, 6> system_values{"colour",  "size",  "shape",
                                                   "picture", "frame", "frame_colour"};

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

json colour_json(const content::rgb& c) {
    return json::array({c.r, c.g, c.b});
}

const char* shape_word(look_of::shape shape) {
    switch (shape) {
    case look_of::shape::dot:
        return "dot";
    case look_of::shape::ring:
        return "ring";
    case look_of::shape::square:
        return "square";
    case look_of::shape::star:
        return "star";
    case look_of::shape::picture:
        return "picture";
    default:
        return "ball";
    }
}

std::string key_of(const content::star_system& system) {
    return games::trade::system_key(system.key());
}

/// The palette that the entries of the map's colours are of: its picture's.
content::palette colours_of(const held_game& game) {
    const auto& look = game.content->chart_layout().map;
    const auto picture = look ? game.content->picture(look->picture) : nullptr;
    return picture && picture->pal ? *picture->pal : content::palette{};
}

map::automatic_colour automatic_of(const held_game& game, const content::star_system& system,
                                   bool holder_first, const content::palette& colours) {
    return map::automatic_colour_of(key_of(system), system.species, holder_first,
                                    map::sun_colours_of(game.content->cockpit()),
                                    game.content->names().symbols, colours);
}

/// The game as it is, with its map's file made ready for a change: made where the pack has none.
core::result<held_game> ready(studio_session& on, data_edit& edit) {
    auto game = read_game(on.pack);
    if (!game)
        return game;
    if (auto ok = on.pack.spelled_so(file); !ok)
        return std::unexpected(ok.error());
    const auto there = on.pack.read(file);
    if (!there)
        return std::unexpected(there.error());
    if (*there) {
        if (!game->texts->contains(file))
            return refuse(tr("star_map.studio_did_not_change_because", {file}));
        edit.made_from(file, **there);
    } else {
        std::vector<std::string_view> modules;
        for (const auto& module : games::builtin_modules())
            modules.emplace_back(module.id);
        const auto manifest = games::pack::read_manifest(*game->files, modules);
        if (!manifest)
            return std::unexpected(manifest.error());
        if (manifest->format < games::pack::star_map_format) {
            const auto needed = std::to_string(games::pack::star_map_format);
            return refuse(tr("star_map.pack_has_no_studio_did", {file, needed}));
        }
        edit.make(file, "{}\n");
        edit.say(tr("star_map.studio_makes_new_file", {file}));
    }
    if (const auto why = no_star_map(*game))
        edit.say(tr("star_map.change_shows_once_has_one", {*why}));
    return game;
}

/// Where the file has what it says of the system `key`, as `systems/harbour`: the name as the file
/// spells it already, else in small letters.
std::string place_of_system(const data_edit& edit, const std::string& key) {
    const json systems = edit.value(file, "systems");
    if (systems.is_object())
        for (const auto& [name, value] : systems.items())
            if (games::trade::system_key(name) == key)
                return "systems/" + place_part(name);
    return "systems/" + place_part(key);
}

result show(studio_session& on, const std::string&, const json&) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    return star_map_shown(*game);
}

result set(studio_session& on, const std::string& command, const json& args) {
    static constexpr std::array<const char*, 7> groups{"dots", "lines", "course", "grid",
                                                       "dust", "names", "turn"};
    const std::string example = tr("star_map.starmap_set_values_dots_shape");
    const auto& values = args["values"];
    if (values.empty())
        return refuse(tr("star_map.give_least_one_value", {example}));
    data_edit edit(on);
    const auto game = ready(on, edit);
    if (!game)
        return std::unexpected(game.error());
    for (const auto& [group, given] : values.items()) {
        if (group == "systems")
            return refuse(tr("star_map.what_one_system_looks_like"));
        if (std::ranges::find(groups, group) == groups.end())
            return refuse(tr("star_map.star_map_has_no_values", {group, example}));
        core::result<void> ok;
        if (given.is_null()) {
            ok = edit.remove(file, group);
        } else if (!given.is_object()) {
            return refuse(tr("star_map.values_must_object_null_place", {group, example}));
        } else {
            if (group == "lines" && given.contains("list"))
                return refuse(tr("star_map.lines_list_have_commands_their"));
            // (A group that is there with nothing in it says something too: a grid is shown.)
            if (given.empty() && edit.value(file, group).is_null())
                ok = edit.set(file, group, json::object());
            for (const auto& [name, value] : given.items()) {
                if (!ok)
                    break;
                const auto at = group + "/" + place_part(name);
                // (One that is not in the file is taken away without a word: is it one at all?)
                if (value.is_null() && !data_field_at(file, edit.value(file, ""), at)) {
                    std::vector<std::string> names;
                    for (const auto& one : data_fields(file, edit.value(file, ""), group))
                        if (const auto parts = place_parts(one.at);
                            parts.size() > 1 && parts[0] == group &&
                            std::ranges::find(names, parts[1]) == names.end())
                            names.push_back(parts[1]);
                    return refuse(tr("star_map.star_map_has_no_value",
                                     {name, group, listed(names), example}));
                }
                ok = value.is_null() ? edit.remove(file, at) : edit.set(file, at, value);
            }
        }
        if (!ok)
            return std::unexpected(ok.error());
    }
    return edit.finish(command, args, *game);
}

result set_system(studio_session& on, const std::string& command, const json& args) {
    const std::string known = tr("star_map.colour_size_shape_picture_frame");
    const std::string example = tr("star_map.values_colour_255_214_150");
    const auto& values = args["values"];
    if (values.empty())
        return refuse(tr("star_map.give_least_one_value_values", {example, known}));
    data_edit edit(on);
    const auto game = ready(on, edit);
    if (!game)
        return std::unexpected(game.error());
    const auto place = system_asked(*game, args);
    if (!place)
        return std::unexpected(place.error());
    const auto& system = place->in(*game);
    const auto at = place_of_system(edit, key_of(system));
    for (const auto& [name, value] : values.items()) {
        if (std::ranges::find(system_values, name) == system_values.end())
            return refuse(tr("star_map.system_has_no_value_named", {name, known, example}));
        const auto ok = value.is_null() ? edit.remove(file, at + "/" + name, true)
                                        : edit.set(file, at + "/" + name, value);
        if (!ok)
            return std::unexpected(ok.error());
    }
    // (With its picture taken away, what goes with a picture goes too.)
    const auto common = game->content->star_map();
    if (values.contains("picture") && values["picture"].is_null() &&
        (!common || common->dots.picture.empty()))
        for (const char* const name : {"shape", "frame", "frame_colour"}) {
            const auto now = edit.value(file, at + "/" + name);
            if (now.is_null() || values.contains(name) ||
                (std::string_view(name) == "shape" && now != "picture"))
                continue;
            if (const auto ok = edit.remove(file, at + "/" + name, true); !ok)
                return std::unexpected(ok.error());
            edit.say(tr("star_map.value_went_picture", {std::string(name), system.name}));
        }
    if (const auto others = clusters_with_another(*game, *place); !others.empty())
        edit.say(tr("star_map.another_cluster_has_system_files", {key_of(system)}));
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        const auto look = after.content->star_map();
        const auto* const own = look ? look->of(key_of(system)) : nullptr;
        if (own && own->colour && look->shape_of(own) == look_of::shape::picture)
            to.say(tr("star_map.drawn_picture_colour_does_not", {system.name}));
        for (const auto& asked : {values.value("picture", json())})
            if (asked.is_string() && !after.content->picture(asked.get<std::string>()))
                to.say(tr("star_map.pack_has_no_picture_pictures",
                          {asked.get<std::string>(), system.name}));
    });
}

/// The two systems a command's `from` and `to` name.
core::result<std::array<system_place, 2>> ends_asked(const held_game& game, const json& args) {
    std::array<system_place, 2> out;
    for (std::size_t k = 0; k < 2; ++k) {
        json one{{"system", args[k == 0 ? "from" : "to"]}};
        if (args.contains("cluster"))
            one["cluster"] = args["cluster"];
        const auto place = system_asked(game, one);
        if (!place)
            return std::unexpected(place.error());
        out[k] = *place;
    }
    if (key_of(out[0].in(game)) == key_of(out[1].in(game)))
        return refuse(tr("star_map.line_would_begin_end_give", {out[0].in(game).name}));
    if (out[0].cluster != out[1].cluster)
        return refuse(tr("star_map.two_clusters_star_map_shows",
                         {out[0].in(game).name, out[1].in(game).name}));
    return out;
}

/// The number in the list of the line between the two, whichever way it goes; -1: there is none.
int line_between(const data_edit& edit, const std::string& a, const std::string& b) {
    const json list = edit.value(file, "lines/list");
    if (list.is_array())
        for (std::size_t i = 0; i < list.size(); ++i) {
            if (!list[i].is_object())
                continue;
            const auto end = [&](const char* key) {
                return list[i].contains(key) && list[i][key].is_string()
                           ? games::trade::system_key(list[i][key].get<std::string>())
                           : std::string();
            };
            const auto from = end("from"), to = end("to");
            if ((from == a && to == b) || (from == b && to == a))
                return static_cast<int>(i);
        }
    return -1;
}

result set_line(studio_session& on, const std::string& command, const json& args) {
    const std::string example = tr("star_map.starmap_set_line_from_harbour");
    const json values = args.value("values", json::object());
    for (const auto& [name, value] : values.items())
        if (name != "colour" && name != "width" && name != "dashed")
            return refuse(tr("star_map.line_has_no_value_named", {name, example}));
    data_edit edit(on);
    const auto game = ready(on, edit);
    if (!game)
        return std::unexpected(game.error());
    const auto ends = ends_asked(*game, args);
    if (!ends)
        return std::unexpected(ends.error());
    const auto a = key_of((*ends)[0].in(*game)), b = key_of((*ends)[1].in(*game));
    core::result<void> ok;
    if (const int at = line_between(edit, a, b); at >= 0) {
        for (const auto& [name, value] : values.items()) {
            const auto place = "lines/list/" + std::to_string(at) + "/" + name;
            ok = value.is_null() ? edit.remove(file, place) : edit.set(file, place, value);
            if (!ok)
                return std::unexpected(ok.error());
        }
    } else {
        json line{{"from", a}, {"to", b}};
        for (const auto& [name, value] : values.items())
            if (!value.is_null())
                line[name] = value;
        ok = edit.value(file, "lines/list").is_array()
                 ? edit.append(file, "lines/list", line)
                 : edit.set(file, "lines/list", json::array({line}));
        if (!ok)
            return std::unexpected(ok.error());
    }
    return edit.finish(command, args, *game, [&](data_edit& to, const held_game& after) {
        if (const auto look = after.content->star_map();
            look && look->lines.which == look_of::which_lines::none)
            to.say(tr("star_map.map_shows_no_lines_now"));
    });
}

result remove_line(studio_session& on, const std::string& command, const json& args) {
    data_edit edit(on);
    const auto game = ready(on, edit);
    if (!game)
        return std::unexpected(game.error());
    const auto ends = ends_asked(*game, args);
    if (!ends)
        return std::unexpected(ends.error());
    const auto &a = (*ends)[0].in(*game), &b = (*ends)[1].in(*game);
    const auto look = game->content->star_map();
    const bool near = look && look->lines.which == look_of::which_lines::near;
    const int at = line_between(edit, key_of(a), key_of(b));
    if (at < 0) {
        std::vector<std::string> known;
        if (look)
            for (const auto& line : look->lines.list)
                known.push_back(tr("star_map.to", {line.from, line.to}));
        return core::fail(
            core::errc::not_found,
            tr("star_map.star_maps_list_has_no",
               {a.name, b.name,
                (known.empty() ? tr("star_map.list_empty") : tr("star_map.lines", {listed(known)})),
                (near ? tr("star_map.map_also_draws_line_between") : "")}));
    }
    if (const auto ok = edit.remove(file, "lines/list/" + std::to_string(at)); !ok)
        return std::unexpected(ok.error());
    if (near)
        edit.say(tr("star_map.map_draws_line_between_every"));
    return edit.finish(command, args, *game);
}

result keep_colours(studio_session& on, const std::string& command, const json& args) {
    const auto by = args["by"].get<std::string>();
    if (by != "sun" && by != "holder")
        return refuse(tr("star_map.must_sun_holder_whether_systems"));
    data_edit edit(on);
    const auto game = ready(on, edit);
    if (!game)
        return std::unexpected(game.error());
    const auto look = game->content->star_map();
    const auto colours = colours_of(*game);
    std::vector<std::string> done, by_hand, pictured, otherwise;
    for (const auto& place : systems_of(*game)) {
        const auto& system = place.in(*game);
        const auto key = key_of(system);
        const auto* const own = look ? look->of(key) : nullptr;
        if (system.retired || std::ranges::find(done, key) != done.end())
            continue;
        if (own && own->colour) {
            by_hand.push_back(system.name);
            continue;
        }
        if (look && look->shape_of(own) == look_of::shape::picture) {
            pictured.push_back(system.name);
            continue;
        }
        const auto automatic = automatic_of(*game, system, by == "holder", colours);
        using source = map::automatic_colour::source;
        if (automatic.from != (by == "holder" ? source::holder : source::sun))
            otherwise.push_back(system.name);
        if (const auto ok = edit.set(file, place_of_system(edit, key) + "/colour",
                                     colour_json(automatic.colour));
            !ok)
            return std::unexpected(ok.error());
        done.push_back(key);
    }
    if (!by_hand.empty())
        edit.say(tr("star_map.these_had_colour_set_hand", {listed(by_hand)}));
    if (!pictured.empty())
        edit.say(tr("star_map.these_drawn_picture_they_were", {listed(pictured)}));
    if (!otherwise.empty())
        edit.say(tr("star_map.they_have_colour_map_gave",
                    {(by == "sun" ? tr("star_map.sun_these_has_no_colour")
                                  : tr("star_map.nobody_holds_these")),
                     listed(otherwise)}));
    if (!done.empty())
        edit.say(tr("star_map.colours_no_longer_change_themselves"));
    return edit.finish(command, args, *game);
}

result make_picture(studio_session& on, const std::string& command, const json& args) {
    data_edit edit(on);
    const auto game = ready(on, edit);
    if (!game)
        return std::unexpected(game.error());
    const auto place = system_asked(*game, args);
    if (!place)
        return std::unexpected(place.error());
    const auto& system = place->in(*game);
    const auto key = key_of(system);
    const auto& models = game->content->cockpit().scenery.models;
    const auto held = models.places.find(key);
    if (held == models.places.end() || held->second.sun.empty()) {
        std::vector<std::string> have;
        for (const auto& [name, one] : models.places)
            if (!one.sun.empty())
                have.push_back(name);
        return refuse(tr("star_map.has_no_model_sun_there",
                         {system.name, key,
                          (have.empty() ? tr("star_map.no_system_pack_has_one")
                                        : tr("star_map.these_systems_have_one", {listed(have)})),
                          sun_picture_name(key)}));
    }
    const auto name = sun_picture_name(key);
    const std::string picture = "pictures/suns/" + name + ".png";
    if (auto ok = on.pack.spelled_so(picture); !ok)
        return std::unexpected(ok.error());
    const auto was = on.pack.read(picture);
    if (!was)
        return std::unexpected(was.error());
    if (*was && !args.value("replace", false))
        return refuse(tr("star_map.pack_has_picture_already_studio", {picture, system.name, name}));
    if (!on.draw_sun)
        return core::fail(core::errc::unsupported, tr("star_map.copy_studio_built_without_window"));
    const auto drawn = on.draw_sun(on.pack, models.set + ":" + held->second.sun);
    if (!drawn)
        return std::unexpected(drawn.error());
    if (*was)
        edit.made_from(picture, **was);
    if (!*was || **was != *drawn)
        edit.put(picture, *drawn, "", *was ? json(tr("star_map.picture_before")) : json(nullptr),
                 tr("star_map.picture_model", {held->second.sun}));
    const auto at = place_of_system(edit, key);
    auto ok = edit.set(file, at + "/picture", "suns/" + name);
    if (ok)
        ok = edit.set(file, at + "/frame", "round");
    if (const auto shape = edit.value(file, at + "/shape");
        ok && !shape.is_null() && shape != "picture")
        ok = edit.set(file, at + "/shape", "picture");
    if (!ok)
        return std::unexpected(ok.error());
    if (!*was)
        for (const auto& ledger : on.pack.files())
            if (is_ledger(ledger))
                edit.say(tr("star_map.lists_packs_files_has_no", {ledger, picture}));
    return edit.finish(command, args, *game);
}

result picture(studio_session& on, const std::string&, const json& args) {
    const auto text = args["out"].get<std::string>();
    const std::filesystem::path out(std::u8string(text.begin(), text.end()));
    if (auto ok = may_draw(on.pack, out); !ok)
        return std::unexpected(ok.error());
    star_map_shot shot;
    const auto degrees = [&](const char* key, std::optional<double>& into, int least,
                             int most) -> core::result<void> {
        if (!args.contains(key))
            return {};
        if (!args[key].is_number() || args[key].get<double>() < least ||
            args[key].get<double>() > most)
            return refuse(tr("star_map.must_number_degrees_from_30",
                             {std::string(key), std::to_string(least), std::to_string(most), key}));
        into = args[key].get<double>();
        return {};
    };
    if (auto ok = degrees("yaw", shot.yaw, -360, 360); !ok)
        return std::unexpected(ok.error());
    if (auto ok = degrees("tilt", shot.tilt, 4, 90); !ok)
        return std::unexpected(ok.error());
    if (args.contains("size")) {
        if (!whole_from(args["size"], 16, 2048))
            return refuse(tr("star_map.size_must_whole_number_from"));
        shot.size = args["size"].get<int>();
    }
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    if (const auto why = no_star_map(*game))
        return refuse(*why);
    if (!on.draw_star_map)
        return core::fail(core::errc::unsupported, tr("star_map.copy_studio_built_without_window"));
    if (auto ok = on.draw_star_map(on.pack, shot, out); !ok)
        return std::unexpected(ok.error());
    return json{{"picture", text}};
}

} // namespace

std::string sun_picture_name(std::string key) {
    for (auto& c : key)
        if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '-')
            c = '_';
    return key;
}

bool is_sun_picture(std::string_view path) {
    constexpr std::string_view folder = "pictures/suns/", ending = ".png";
    return path.starts_with(folder) && path.ends_with(ending) &&
           path.size() > folder.size() + ending.size() &&
           path.find('/', folder.size()) == std::string_view::npos;
}

bool is_png(std::string_view bytes) {
    return bytes.starts_with("\x89PNG\r\n\x1a\n");
}

std::optional<std::string> no_star_map(const held_game& game) {
    const auto& layout = game.content->chart_layout();
    if (layout.map && layout.mode == games::screens::chart_layout::mode_kind::space)
        return std::nullopt;
    return tr("star_map.packs_chart_not_star_map");
}

json star_map_shown(const held_game& game) {
    json out{{"file", file}};
    const auto look = game.content->star_map();
    const auto text = game.texts->find(file);
    out["there"] = look != nullptr;
    out["look"] = look && text != game.texts->end() ? json::parse(text->second, nullptr, false)
                                                    : json::object();
    static const look_of usual_look;
    const look_of& is = look ? *look : usual_look;
    const auto colours = colours_of(game);
    const auto& layout = game.content->chart_layout();
    const double usual_size = layout.map && layout.map->dots ? layout.map->dots->radius * 2.0
                                                             : 8 * layout.view.width / 640.0;
    const auto told = [](json value, const char* set_by) {
        return json{{"value", std::move(value)}, {"set_by", set_by}};
    };
    constexpr const char *hand = "hand", *dots = "all dots", *usual = "usual";
    out["systems"] = json::array();
    for (const auto& place : systems_of(game)) {
        const auto& system = place.in(game);
        if (system.retired)
            continue;
        const auto* const own = is.of(key_of(system));
        json one{{"system", system.name}, {"cluster", place.cluster}, {"key", key_of(system)}};
        const auto automatic = automatic_of(game, system, is.dots.holder_first, colours);
        using source = map::automatic_colour::source;
        one["colour"] = own && own->colour ? told(colour_json(*own->colour), hand)
                                           : told(colour_json(automatic.colour),
                                                  automatic.from == source::sun      ? "sun"
                                                  : automatic.from == source::holder ? "holder"
                                                                                     : "name");
        one["automatic_colour"] = colour_json(automatic.colour);
        const double size = own && own->size ? *own->size : is.dots.size.value_or(usual_size);
        one["size"] = told(whole_or_not(size), own && own->size ? hand
                                               : is.dots.size   ? dots
                                                                : usual);
        one["shape"] =
            told(shape_word(is.shape_of(own)), own && (own->form || !own->picture.empty()) ? hand
                                               : is.dots.form || !is.dots.picture.empty()  ? dots
                                                                                           : usual);
        const bool own_picture = own && !own->picture.empty();
        const auto& picture = own_picture ? own->picture : is.dots.picture;
        one["picture"] =
            told(picture.empty() ? json(nullptr) : json(picture), own_picture        ? hand
                                                                  : !picture.empty() ? dots
                                                                                     : usual);
        const auto framed = own && own->framed ? own->framed : is.dots.framed;
        one["frame"] =
            told(framed == look_of::frame::round ? "round" : "square", own && own->framed ? hand
                                                                       : is.dots.framed   ? dots
                                                                                          : usual);
        const auto edge = own && own->frame_colour ? own->frame_colour : is.dots.frame_colour;
        one["frame_colour"] =
            told(edge ? colour_json(*edge) : json(nullptr), own && own->frame_colour ? hand
                                                            : edge                   ? dots
                                                                                     : usual);
        out["systems"].push_back(std::move(one));
    }
    out["which_lines"] = is.lines.which == look_of::which_lines::none     ? "none"
                         : is.lines.which == look_of::which_lines::listed ? "listed"
                                                                          : "near";
    out["lines"] = json::array();
    for (const auto& line : is.lines.list)
        out["lines"].push_back({{"from", line.from},
                                {"to", line.to},
                                {"colour", colour_json(line.colour.value_or(is.lines.colour))},
                                {"width", whole_or_not(line.width.value_or(
                                              is.lines.width.value_or(layout.view.width / 640.0)))},
                                {"dashed", line.dashed.value_or(is.lines.dashed)}});
    json says = json::array();
    if (!look)
        says.push_back(tr("star_map.pack_has_no_map_has", {file}));
    if (const auto why = no_star_map(game))
        says.push_back(*why);
    if (!says.empty())
        out["says"] = std::move(says);
    return out;
}

void add_star_map_commands(std::vector<command>& all) {
    static const argument cluster{"cluster", type::whole, false,
                                  tr("star_map.cluster_system_needed_only_where")};
    static const argument system{"system", type::text, true, tr("star_map.systems_name")};
    static const argument from{"from", type::text, true, tr("star_map.system_one_end_line")},
        to{"to", type::text, true, tr("star_map.system_other_end")};
    all.push_back({"starmap.show", false, tr("star_map.how_star_map_three_dimensions"), {}, show});
    all.push_back({"starmap.set", true, tr("star_map.changes_how_whole_star_map"),
                   with_data_arguments({{"values", type::object, true,
                                         tr("star_map.values_change_dots_shape_size")}}),
                   set});
    all.push_back({"starmap.set_system", true, tr("star_map.changes_how_one_star_system"),
                   with_data_arguments({system,
                                        cluster,
                                        {"values", type::object, true,
                                         tr("star_map.values_change_colour_red_green")}}),
                   set_system});
    all.push_back({"starmap.set_line", true, tr("star_map.draws_line_between_two_star"),
                   with_data_arguments({from,
                                        to,
                                        cluster,
                                        {"values", type::object, false,
                                         tr("star_map.how_looks_colour_red_green")}}),
                   set_line});
    all.push_back({"starmap.remove_line", true, tr("star_map.takes_line_between_two_star"),
                   with_data_arguments({from, to, cluster}), remove_line});
    all.push_back({"starmap.keep_colours", true,
                   tr("star_map.writes_automatic_colours_star_systems"),
                   with_data_arguments(
                       {{"by", type::text, true, tr("star_map.sun_colour_sun_holder_whoever")}}),
                   keep_colours});
    all.push_back({"starmap.make_picture", true, tr("star_map.makes_small_picture_star_system"),
                   with_data_arguments({system,
                                        cluster,
                                        {"replace", type::flag, false,
                                         tr("star_map.true_write_over_picture_name")}}),
                   make_picture});
    all.push_back({"starmap.picture",
                   false,
                   tr("star_map.picture_star_map_game_draws"),
                   {{"out", type::text, true, tr("star_map.png_file")},
                    {"yaw", type::any, false, tr("star_map.degrees_map_turned_opens")},
                    {"tilt", type::any, false, tr("star_map.degrees_looked_down_on_4")},
                    {"size", type::whole, false, tr("star_map.pictures_longer_side_most_16")}},
                   picture});
}

} // namespace starspeed::studio
