// The studio's commands for particles: the kinds a pack has (`particle.`) and the emitters on its
// models and in its rooms that give them off (`emitter.`): see commands.h. What they write is said
// in docs/modding/experimental/lighting.md and rooms.md.

#include "games/wide/room/room_base.h"
#include "games/wide/room/room_set.h"
#include "studio/core/json_edit.h"
#include "studio/core/looks_edit.h"
#include "studio/core/particles.h"
#include "studio/core/room_model.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>

namespace starspeed::studio {

using json = nlohmann::ordered_json;
using result = core::result<json>;

namespace {

namespace rooms = games::room;
namespace supply = games::supply;

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

std::string text_arg(const json& args, const char* key) {
    return args.contains(key) ? args[key].get<std::string>() : std::string();
}

/// Whether `name` can be the name of a kind of particles or an emitter the studio makes.
bool plain_name(const json& name) {
    return name.is_string() && rooms::room_name(name.get<std::string>());
}

constexpr const char* plain_words =
    "1 to 24 lower case letters, digits and '_', starting with a letter";

// ---- the kinds of particles ----------------------------------------------------------------

constexpr const char* kind_keys[] = {"shape", "colours", "size", "length", "life",
                                     "speed", "spread",  "rate", "gusts",  "burst",
                                     "fade",  "fall",    "drag", "sway",   "strength"};

/// What a new kind is where the command does not say: a little pale steam, given off steadily.
json new_kind() {
    return {{"shape", "puff"},   {"colours", {{205, 214, 224}, {150, 160, 172}}},
            {"size", {2, 14}},   {"life", 1.2},
            {"speed", {60, 90}}, {"spread", 10},
            {"rate", 16},        {"strength", 40}};
}

json told_users(const particle_users& users) {
    return {{"models", users.models}, {"rooms", users.rooms}, {"scripts", users.scripts}};
}

/// Those users in a sentence, as "the model courier, the room berth and scripts/a.lua".
std::string users_words(const particle_users& users) {
    std::vector<std::string> all;
    for (const auto& one : users.models)
        all.push_back("the model " + one);
    for (const auto& one : users.rooms)
        all.push_back("the room " + one);
    for (const auto& one : users.scripts)
        all.push_back(one);
    if (all.size() < 2)
        return listed(all);
    const auto last = all.back();
    all.pop_back();
    return listed(all) + " and " + last;
}

result list_kinds(studio_session& on, const std::string&, const json&) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto kinds = particles_of(on.pack);
    if (!kinds)
        return std::unexpected(kinds.error());
    const auto users = users_of_particles(on.pack);
    if (!users)
        return std::unexpected(users.error());
    json out{{"file", particles_file}, {"particles", json::array()}, {"says", json::array()}};
    for (const auto& [name, kind] : *kinds) {
        const auto found = users->find(name);
        out["particles"].push_back(
            {{"name", name},
             {"steady", kind.rate > 0},
             {"burst", kind.burst > 0},
             {"for_rooms", kind.in_air()},
             {"used_by", told_users(found == users->end() ? particle_users{} : found->second)}});
    }
    if (!game->content->lighting())
        out["says"].push_back(not_asked);
    return out;
}

std::string no_such_kind(const supply::particle_effects& kinds, const std::string& name) {
    std::vector<std::string> have;
    for (const auto& [other, kind] : kinds)
        have.push_back(other);
    return "The pack has no kind of particles named '" + name + "'. " +
           (have.empty() ? "It has none. The command particle.set makes one."
                         : "It has these: " + listed(have) + ".");
}

result show_kind(studio_session& on, const std::string&, const json& args) {
    const auto kinds = particles_of(on.pack);
    if (!kinds)
        return std::unexpected(kinds.error());
    const std::string name = text_arg(args, "name");
    const auto found = kinds->find(name);
    if (found == kinds->end())
        return core::fail(core::errc::not_found, no_such_kind(*kinds, name));
    const auto text = text_of(on.pack, particles_file);
    if (!text)
        return std::unexpected(text.error());
    const auto written = json_at(*text, place_part(name));
    if (!written)
        return std::unexpected(written.error());
    const auto users = users_of_particles(on.pack);
    if (!users)
        return std::unexpected(users.error());
    const auto by = users->find(name);
    return json{{"file", particles_file},
                {"name", name},
                {"values", *written},
                {"used_by", told_users(by == users->end() ? particle_users{} : by->second)}};
}

result change_kind(studio_session& on, const std::string& command, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto kinds = particles_of(on.pack);
    if (!kinds)
        return std::unexpected(kinds.error());
    const auto users = users_of_particles(on.pack);
    if (!users)
        return std::unexpected(users.error());
    const std::string name = text_arg(args, "name"), like = text_arg(args, "like");
    const std::string at = place_part(name);
    const bool there = kinds->contains(name);
    const auto by = users->find(name);
    const particle_users used = by == users->end() ? particle_users{} : by->second;
    data_edit edit(on);
    core::result<void> done{};
    if (command == "particle.remove") {
        if (!there)
            return core::fail(core::errc::not_found, no_such_kind(*kinds, name));
        if (!used.none())
            return refuse("The particles '" + name + "' were not removed, because " +
                          users_words(used) +
                          " give them off. Remove those emitters or bursts first, or give them "
                          "another kind.");
        if (const auto ok = made_ready(on, *game, edit, particles_file, "{}\n"); !ok)
            return std::unexpected(ok.error());
        done = edit.remove(particles_file, at);
    } else {
        const json& values = args["values"];
        for (const auto& [key, value] : values.items())
            if (std::ranges::find(kind_keys, key) == std::end(kind_keys))
                return refuse(
                    "Particles have nothing named '" + key +
                    "'. They take shape, colours, size, length, life, speed, spread, rate, gusts, "
                    "burst, strength, fade, fall, drag and sway, for example values={\"rate\": 20, "
                    "\"life\": 1.5}. Null takes a value away.");
        if (!there && !plain_name(args["name"]))
            return refuse("'" + name + "' cannot be the name of new particles. A name has " +
                          plain_words + ", for example steam.");
        if (!like.empty() && there)
            return refuse("The pack has particles named '" + name +
                          "' already. 'like' is for new ones: give another name, or leave 'like' "
                          "out to change these.");
        if (!like.empty() && !kinds->contains(like))
            return core::fail(core::errc::not_found, no_such_kind(*kinds, like));
        if (const auto ok = made_ready(on, *game, edit, particles_file, "{}\n"); !ok)
            return std::unexpected(ok.error());
        // (Only a streak has a length: another shape goes without it.)
        const auto fitted = [](json kind, bool length_given) {
            if (kind.value("shape", json()) != "streak" && !length_given)
                kind.erase("length");
            return kind;
        };
        const bool length_given = values.contains("length") && !values["length"].is_null();
        if (there) {
            for (const auto& [key, value] : values.items())
                if (done)
                    done = value.is_null() ? edit.remove(particles_file, at + "/" + key)
                                           : edit.set(particles_file, at + "/" + key, value);
            const json now = edit.value(particles_file, at);
            if (done && now.is_object() && now.contains("length") &&
                !fitted(now, length_given).contains("length"))
                done = edit.remove(particles_file, at + "/length");
        } else {
            json kind = like.empty() ? new_kind() : edit.value(particles_file, place_part(like));
            // (One said to leave in a burst is no steady one, unless it is said to be both.)
            if (like.empty() && values.contains("burst") && !values.contains("rate"))
                kind.erase("rate");
            for (const auto& [key, value] : values.items())
                if (value.is_null())
                    kind.erase(key);
                else
                    kind[key] = value;
            done = edit.set(particles_file, at, fitted(std::move(kind), length_given));
        }
        const json now = edit.value(particles_file, at);
        if (done && there && used.emitted() && now.is_object() && !now.contains("rate"))
            return refuse("The particles '" + name + "' must keep a 'rate', because " +
                          users_words({used.models, used.rooms, {}}) +
                          " give them off steadily. Remove those emitters first, or give them "
                          "another kind.");
        if (done && now.is_object() && !now.contains("burst"))
            for (const auto& script : used.scripts)
                edit.say(script + " lets off a burst of the particles '" + name +
                         (script == fight_effects_file
                              ? "', and shows nothing of it unless they have a 'burst'."
                              : "', which stops the scene unless they have a 'burst'."));
        const bool air = now.is_object() &&
                         (now.contains("fall") || now.contains("drag") || now.contains("sway"));
        if (air && !used.models.empty())
            edit.say("'fall', 'drag' and 'sway' are for the air of a room. Space has no air, so "
                     "they do nothing where a model gives the particles off.");
    }
    if (!done)
        return std::unexpected(done.error());
    if (used.emitted())
        edit.say("The change shows wherever the particles are given off: " + users_words(used) +
                 ".");
    if (!game->content->lighting())
        edit.say(not_asked);
    auto out = edit.finish(command, args, *game);
    if (out)
        (*out)["name"] = name;
    return out;
}

// ---- the emitters --------------------------------------------------------------------------

/// A room's set file as the commands of emitters look at it.
struct chosen_room {
    std::string path, text;
    rooms::room_set set;
    std::optional<std::string> made_by;
};

core::result<chosen_room> room_named(const project& pack, const std::string& name) {
    chosen_room out;
    out.path = rooms::set_path(name);
    const auto text =
        rooms::room_name(name) ? pack.read(out.path) : core::result<std::optional<std::string>>{};
    if (!text)
        return std::unexpected(text.error());
    if (!*text)
        return core::fail(core::errc::not_found,
                          "The pack has no room named '" + name +
                              "'. The command pack.list kind=rooms shows the rooms it has.");
    out.text = **text;
    auto set = rooms::read_set(out.text, out.path);
    if (!set)
        return std::unexpected(set.error());
    out.set = std::move(*set);
    out.made_by = room_made_by(pack, out.path, out.text);
    return out;
}

/// Whether the command is for a room; refused where it says neither whose emitters or both.
core::result<bool> for_room(const json& args) {
    const bool room = !text_arg(args, "room").empty(), model = !text_arg(args, "model").empty();
    if (room == model)
        return refuse("Say whose emitters are meant, a model's or a room's: give 'model', for "
                      "example model=ships:tug, or 'room', for example room=bridge" +
                      std::string(room ? ", but not both." : "."));
    return room;
}

result list_emitters(studio_session& on, const std::string&, const json& args) {
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto looks = looks_of(on.pack);
    if (!looks)
        return std::unexpected(looks.error());
    json out{{"says", json::array()}};
    if (!game->content->lighting())
        out["says"].push_back(not_asked);
    if (args.contains("model") || args.contains("room")) {
        const auto room = for_room(args);
        if (!room)
            return std::unexpected(room.error());
        if (*room) {
            const auto in = room_named(on.pack, text_arg(args, "room"));
            if (!in)
                return std::unexpected(in.error());
            const auto written = json_at(in->text, "emitters");
            out["file"] = in->path;
            out["room"] = text_arg(args, "room");
            out["emitters"] = written ? *written : json::array();
            if (in->made_by)
                out["why_not"] = why_not_the_studios(in->path, *in->made_by);
            return out;
        }
        const auto model = model_named(on.pack, *game, looks->emitters, text_arg(args, "model"));
        if (!model)
            return std::unexpected(model.error());
        out["file"] = looks_file;
        out["model"] = model->entry;
        out["stands_for"] = model->models;
        // (As the file has them.)
        out["emitters"] = json::array();
        if (looks->emitters.contains(model->entry))
            if (const auto text = text_of(on.pack, looks_file))
                if (auto written = json_at(*text, "emitters/" + place_part(model->entry)))
                    out["emitters"] = std::move(*written);
        out["scenes"] = scenes_with(on.pack, model->models);
        return out;
    }
    out["models"] = json::array();
    for (const auto& [entry, emitters] : looks->emitters) {
        json one{{"model", entry}, {"emitters", json::array()}};
        for (const auto& emitter : emitters)
            one["emitters"].push_back(emitter.id);
        out["models"].push_back(std::move(one));
    }
    out["rooms"] = json::array();
    constexpr std::string_view folder = "rooms/", ending = ".json";
    for (const auto& path : on.pack.files()) {
        if (!path.starts_with(folder) || !path.ends_with(ending))
            continue;
        const auto name = path.substr(folder.size(), path.size() - folder.size() - ending.size());
        const auto in = room_named(on.pack, name);
        if (!in) {
            out["says"].push_back(in.error().message);
            continue;
        }
        json one{{"room", name}, {"emitters", json::array()}};
        for (const auto& emitter : in->set.emitters)
            one["emitters"].push_back(emitter.id);
        if (!one["emitters"].empty())
            out["rooms"].push_back(std::move(one));
    }
    return out;
}

/// The keys an emitter may have, on a model or in a room.
core::result<void> known_keys(const json& of, bool room) {
    const std::vector<std::string_view> known =
        room ? std::vector<std::string_view>{"id", "effect", "at", "facing", "area", "baseline"}
             : std::vector<std::string_view>{"id",     "effect", "at",         "facing",
                                             "nozzle", "drive",  "from_damage"};
    for (const auto& [key, value] : of.items())
        if (std::ranges::find(known, key) == known.end())
            return refuse(
                "An emitter " + std::string(room ? "of a room" : "of a model") +
                " has nothing named '" + key + "'. It takes " +
                (room ? "id, effect, at, facing, area and baseline, for example "
                        "{\"effect\": \"steam\", \"at\": [440, 270]}."
                      : "id, effect, at, facing, nozzle, drive and from_damage, for example "
                        "{\"effect\": \"wake\", \"at\": [0, -150, 0], \"facing\": [0, "
                        "-1, 0]}."));
    return {};
}

/// The way out of a model from a place on it, as the direction from its middle.
json way_out(const json& at) {
    double all = 0;
    if (at.is_array() && at.size() == 3 &&
        std::ranges::all_of(at, [](const json& one) { return one.is_number(); }))
        all = std::hypot(at[0].get<double>(), at[1].get<double>(), at[2].get<double>());
    if (all < 1e-3)
        return {0, 0, 1};
    json out = json::array();
    for (const auto& one : at) {
        const double part = std::round(one.get<double>() / all * 100) / 100;
        if (part == std::round(part))
            out.push_back(static_cast<int>(part));
        else
            out.push_back(part);
    }
    return out;
}

/// Refused where the emitter would give off a kind it cannot; else what is to be said of it.
core::result<void> judge_effect(data_edit& edit, const supply::particle_effects& kinds,
                                const json& effect, bool room) {
    if (!effect.is_string())
        return refuse("An emitter's 'effect' is the name of a kind of particles of the pack, as "
                      "text, for example \"steam\". The command particle.list lists them.");
    const auto name = effect.get<std::string>();
    if (const auto why = why_not_steady(kinds, name); !why.empty())
        return refuse(why);
    if (!room && kinds.at(name).in_air())
        edit.say("The particles '" + name +
                 "' have 'fall', 'drag' or 'sway', which are for the air of a room. Space has no "
                 "air, so those do nothing on a model.");
    return {};
}

result change_emitter(studio_session& on, const std::string& command, const json& args) {
    const auto room = for_room(args);
    if (!room)
        return std::unexpected(room.error());
    const auto game = read_game(on.pack);
    if (!game)
        return std::unexpected(game.error());
    const auto kinds = particles_of(on.pack);
    if (!kinds)
        return std::unexpected(kinds.error());
    const auto looks = looks_of(on.pack);
    if (!looks)
        return std::unexpected(looks.error());

    // Whose they are, the file and the list they are in, and the names they have.
    chosen_model model;
    std::string file = looks_file, list, whose;
    std::vector<std::string> have;
    data_edit edit(on);
    if (*room) {
        const auto in = room_named(on.pack, text_arg(args, "room"));
        if (!in)
            return std::unexpected(in.error());
        if (in->made_by)
            return refuse(why_not_the_studios(in->path, *in->made_by));
        file = in->path;
        list = "emitters";
        whose = "The room " + text_arg(args, "room");
        for (const auto& one : in->set.emitters)
            have.push_back(one.id);
        edit.made_from(file, in->text);
        if (const auto ok = has_lighting_format(*game, "The studio did not change " + file); !ok)
            return std::unexpected(ok.error());
    } else {
        auto named = model_named(on.pack, *game, looks->emitters, text_arg(args, "model"));
        if (!named)
            return std::unexpected(named.error());
        model = std::move(*named);
        list = "emitters/" + place_part(model.entry);
        whose = "The model " + model.entry;
        if (const auto found = looks->emitters.find(model.entry); found != looks->emitters.end())
            for (const auto& one : found->second)
                have.push_back(one.id);
        if (const auto ok = made_ready(on, *game, edit, file, "{\"emitters\": {}}\n"); !ok)
            return std::unexpected(ok.error());
    }

    std::string id = text_arg(args, "id");
    const auto place = std::ranges::find(have, id);
    core::result<void> done{};
    if (command == "emitter.add") {
        const json& given = args["emitter"];
        if (const auto ok = known_keys(given, *room); !ok)
            return std::unexpected(ok.error());
        if (given.contains("id") && !plain_name(given["id"]))
            return refuse("An emitter's 'id' is its name, " + std::string(plain_words) +
                          ", for example \"valve\".");
        id = given.value("id", std::string());
        for (std::size_t n = have.size() + 1; id.empty(); ++n)
            if (const auto name = "emitter" + std::to_string(n);
                std::ranges::find(have, name) == have.end())
                id = name;
        if (std::ranges::find(have, id) != have.end())
            return refuse(whose + " already has an emitter named '" + id +
                          "'. Give the new one another 'id', or change that one with "
                          "emitter.set.");
        if (!given.contains("at") || given["at"].is_null())
            return refuse(*room ? "An emitter needs 'at', its place in the room's units (across, "
                                  "down), for example emitter={\"at\": [440, 270]}."
                                : "An emitter needs 'at', its place on the model as three numbers "
                                  "(right, ahead, up), for example emitter={\"at\": [0, -150, "
                                  "0]}.");
        json made{{"id", id}, {"effect", first_steady(*kinds, *room)}, {"at", given["at"]}};
        if (!*room)
            made["facing"] = way_out(given["at"]);
        for (const auto& [key, value] : given.items())
            if (!value.is_null())
                made[key] = value;
        if (made["effect"] == "")
            return refuse("The pack has no particles that an emitter can give off. Make some "
                          "first: the command particle.set name=steam values={} makes a little "
                          "pale steam.");
        if (const auto ok = judge_effect(edit, *kinds, made["effect"], *room); !ok)
            return std::unexpected(ok.error());
        done = have.empty() ? edit.set(file, list, json::array({made}))
                            : edit.set(file, list + "/-", made);
        if (*room && done) {
            const json format = edit.value(file, "format");
            if (!format.is_number_integer() || format.get<int>() < 5)
                done = edit.set(file, "format", 5);
        } else if (done && have.empty()) {
            say_first(edit, on.pack, model, id, emitter_words);
        }
    } else if (place == have.end()) {
        return core::fail(core::errc::not_found,
                          whose + " has no emitter named '" + id + "'. " +
                              (have.empty() ? "It has none. The command emitter.add adds one."
                                            : "Its emitters are " + listed(have) + "."));
    } else {
        // (By its number in the list: an id may be a number too, and would be taken for one.)
        const std::string at = list + "/" + std::to_string(place - have.begin());
        if (command == "emitter.set") {
            const json& values = args["values"];
            if (const auto ok = known_keys(values, *room); !ok)
                return std::unexpected(ok.error());
            if (values.contains("id") && values["id"] != id)
                return refuse("An emitter's id cannot be changed, because scripts name it by "
                              "that. Remove the emitter and add it again under the other name.");
            for (const auto& [key, value] : values.items()) {
                if (value.is_null() &&
                    (key == "at" || key == "effect" || (key == "facing" && !*room)))
                    return refuse("An emitter must have '" + key +
                                  "', so it cannot be taken away.");
                if (key == "effect")
                    if (const auto ok = judge_effect(edit, *kinds, value, *room); !ok)
                        return std::unexpected(ok.error());
                if (done)
                    done = value.is_null() ? edit.remove(file, at + "/" + key)
                                           : edit.set(file, at + "/" + key, value);
            }
        } else {
            if (!*room) {
                const bool elsewhere = std::ranges::any_of(looks->emitters, [&](const auto& other) {
                    return other.first != model.entry &&
                           std::ranges::any_of(other.second,
                                               [&](const auto& one) { return one.id == id; });
                });
                if (const auto ok =
                        not_named_by_scripts(edit, on.pack, model, id, elsewhere, emitter_words);
                    !ok)
                    return std::unexpected(ok.error());
            }
            // (With its last emitter the list goes too.)
            done = edit.remove(file, have.size() == 1 ? list : at);
        }
    }
    if (!done)
        return std::unexpected(done.error());
    if (*room) {
        // (Judged here, because the game reads a room only as it is entered.)
        const auto now = edit.text(file);
        if (!now)
            return std::unexpected(now.error());
        if (const auto read = rooms::read_set(*now, file); !read)
            return refuse("The studio did not make the change, because the game would not read "
                          "the room. " +
                          read.error().message + ". Nothing was written.");
    } else {
        say_who_has_it(edit, on.pack, model, "An emitter");
    }
    if (!game->content->lighting())
        edit.say(not_asked);
    auto out = edit.finish(command, args, *game);
    if (out) {
        (*out)[*room ? "room" : "model"] = *room ? text_arg(args, "room") : model.entry;
        (*out)["id"] = id;
    }
    return out;
}

} // namespace

void add_particle_commands(std::vector<command>& all) {
    const argument kind{"name", type::text, true, "the particles' name, as steam"};
    const argument model{"model", type::text, false,
                         "the model they are on: a mesh's name, as tug, or <set>:<mesh>, as "
                         "ships:tug"};
    const argument room{"room", type::text, false, "or the room they are in, as bridge"};
    const argument id{"id", type::text, true, "the emitter's name"};
    all.push_back({"particle.list",
                   false,
                   "the kinds of particles the pack has, and which models, rooms and scripts give "
                   "each off",
                   {},
                   list_kinds});
    all.push_back({"particle.show",
                   false,
                   "one kind of particles: its values as the pack has them, and what uses it",
                   {kind},
                   show_kind});
    all.push_back(
        {"particle.set", true,
         "changes a kind of particles, or makes a new one: a little pale steam, or a copy of the "
         "one 'like' names, with the values given",
         with_preview({kind,
                       {"values", type::object, true,
                        "any of shape (dot, streak or puff), colours, size, length, life, speed, "
                        "spread, rate, gusts, burst, strength, fade, and for rooms fall, drag and "
                        "sway, as {\"rate\": 20, \"life\": 1.5}; null takes one away"},
                       {"like", type::text, false, "the kind a new one is a copy of"}}),
         change_kind});
    all.push_back({"particle.remove", true,
                   "takes a kind of particles away; refused while a model, a room or a script "
                   "gives it off",
                   with_preview({kind}), change_kind});
    all.push_back({"emitter.list",
                   false,
                   "what gives particles off on a model (and the scenes that have it) or in a "
                   "room; or, with neither, every model and room with emitters",
                   {model, room},
                   list_emitters});
    all.push_back(
        {"emitter.add", true,
         "has a model, in every scene that has it, or a room give particles off somewhere",
         with_preview(
             {model,
              room,
              {"emitter", type::object, true,
               "on a model as {\"at\": [right, ahead, up], \"effect\": \"wake\", "
               "\"facing\": [0, -1, 0], \"drive\": true, \"id\": \"wake\"}, with "
               "\"from_damage\": 40 in place of drive for one that starts when the hull is "
               "damaged, and \"nozzle\": 30 (a radius) or [7, 20] (to each side, up and down) "
               "where they leave from a whole nozzle; in a room as {\"at\": [440, 270], "
               "\"effect\": \"steam\", "
               "\"facing\": [0, -1], \"area\": {\"box\": [0, 0, 60, 8]}, \"baseline\": "
               "300}; only at is needed"}}),
         change_emitter});
    all.push_back({"emitter.set", true, "changes an emitter of a model or a room",
                   with_preview({id,
                                 {"values", type::object, true,
                                  "the keys to set, as emitter.add has them; null takes one away"},
                                 model,
                                 room}),
                   change_emitter});
    all.push_back({"emitter.remove", true, "takes an emitter off a model or out of a room",
                   with_preview({id, model, room}), change_emitter});
}

} // namespace starspeed::studio
