// Reads a pack's textures and what its models wear (see the header).
#include "games/wide/supply/textures_json.h"

#include "content/convert.h"
#include "core/json_fault.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <set>
#include <utility>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;

const std::string list_form = "for example {\"textures\": {\"plate_worn\": {\"kind\": \"detail\", "
                              "\"title\": \"Worn plate\", \"size\": 16}}}";
const std::string part_form = "for example {\"parts\": {\"tug\": {\"tug_tank\": {\"shine\": 40, "
                              "\"texture\": \"plate_worn\"}}}}";
const std::string mark_form =
    "for example {\"marks\": {\"tug\": [{\"texture\": \"number_7\", \"at\": [6, 4, 2], "
    "\"facing\": \"right\", \"size\": [6, 3]}]}}";
const std::string area_form =
    "for example {\"areas\": {\"tug\": [{\"part\": \"tug_paint\", \"min\": [-9, 10, -8], "
    "\"max\": [9, 22, 8], \"texture\": \"plate_worn\"}]}}";

bool number_in(const json& v, double low, double high) {
    return v.is_number() && v.get<double>() >= low && v.get<double>() <= high;
}
template <std::size_t N>
bool numbers_in(const json& v, double low, double high, std::array<float, N>& out) {
    if (!v.is_array() || v.size() != N)
        return false;
    for (std::size_t k = 0; k < N; ++k) {
        if (!number_in(v[k], low, high))
            return false;
        out[k] = v[k].get<float>();
    }
    return true;
}

/// A name a texture may have: it is its file's too.
bool plain_name(const std::string& name) {
    return !name.empty() && name.size() <= 64 && std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}

constexpr double least_length = 0.0001, most_length = 1e6;

std::unexpected<core::error> bad(const std::string& file, const std::string& why) {
    return std::unexpected(core::error{core::errc::invalid, file + ": " + why});
}

/// Whether `key` is one that says how a texture is laid; its value is then read into `out`.
core::result<bool> read_lay(const std::string& key, const json& value, const std::string& file,
                            const std::string& of, texture_look& out) {
    const auto refused = [&](const std::string& accepted) {
        return bad(file, of + "'" + key + "': The value " + value.dump() +
                             " is not accepted. Give " + accepted + ".");
    };
    if (key == "texture") {
        if (value.is_null())
            return true;
        if (!value.is_string() || !plain_name(value.get<std::string>()))
            return refused("the name of a texture in " + std::string(textures_path) +
                           ", for example \"plate_worn\", or null to leave the part bare");
        out.texture = value.get<std::string>();
    } else if (key == "size") {
        if (!number_in(value, least_length, most_length))
            return refused("how much of the model one repeat of the texture covers, in the units "
                           "of the model's file, a number from 0.0001 to 1000000, for example 16");
        out.size = value.get<float>();
    } else if (key == "strength") {
        if (!value.is_number_unsigned() || value.get<unsigned long long>() > most_strength)
            return refused("how far the texture may change the colour, a whole number from 0 (not "
                           "at all) to " +
                           std::to_string(most_strength) + " in per cent, for example 15");
        out.strength = value.get<int>();
    } else if (key == "turn") {
        if (!number_in(value, -360, 360))
            return refused("how far the texture is turned on the face, a number of degrees from "
                           "-360 to 360, for example 90");
        out.turn = value.get<float>();
    } else if (key == "shift") {
        if (!numbers_in(value, -1000, 1000, out.shift))
            return refused("how far the texture is moved along and across the face, two numbers "
                           "of repeats, for example [0.5, 0]");
    } else if (key == "lay") {
        using way = texture_look::way;
        if (value == "faces")
            out.lay = way::faces;
        else if (value == "round")
            out.lay = way::round;
        else if (value == "sun")
            out.lay = way::sun;
        else if (value == "file")
            out.lay = way::file;
        else
            return refused("\"faces\" (on each flat face, the usual way), \"round\" (by the "
                           "direction from the middle, for a world), \"sun\" (the same for a "
                           "body that gives light) or \"file\" (where the model's file says)");
    } else {
        return false;
    }
    return true;
}

} // namespace

std::string texture_picture(const std::string& name) {
    return "textures/" + name + ".png";
}

core::result<content::image> texture_pixels(const content::image& picture) {
    static const content::palette greys = [] {
        content::palette out;
        for (std::size_t i = 0; i < out.colors.size(); ++i) {
            const auto v = static_cast<std::uint8_t>(i);
            out.colors[i] = {v, v, v};
        }
        return out;
    }();
    return content::to_rgba(picture, &greys);
}

core::result<texture_list> read_textures_json(std::string_view text, const std::string& file) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return bad(file, "The file is not JSON" + core::json_fault_note(text));
    if (!in.is_object() || in.size() != 1 || !in.contains("textures") ||
        !in["textures"].is_object())
        return bad(file, "The file must hold an object with one key, 'textures', an object with a "
                         "key for each texture, " +
                             list_form + ".");
    if (in["textures"].size() > most_textures)
        return bad(file, "The file has " + std::to_string(in["textures"].size()) +
                             " textures. A pack may have " + std::to_string(most_textures) +
                             " at most.");
    texture_list out;
    for (const auto& [name, entry] : in["textures"].items()) {
        const auto of = "'" + name + "': ";
        if (!plain_name(name))
            return bad(file, of + "A texture's name is also its file's: 1 to 64 small letters, "
                                  "digits, '_' and '-', for example plate_worn for "
                                  "textures/plate_worn.png.");
        if (!entry.is_object())
            return bad(file, of + "A texture is an object, " + list_form + ".");
        texture_entry made;
        for (const auto& [key, value] : entry.items()) {
            const auto refused = [&](const std::string& accepted) {
                return bad(file, of + "'" + key + "': The value " + value.dump() +
                                     " is not accepted. Give " + accepted + ".");
            };
            if (key == "kind") {
                using kind = render::pattern::kind;
                if (value == "detail")
                    made.kind = kind::detail;
                else if (value == "colour")
                    made.kind = kind::colour;
                else if (value == "mark")
                    made.kind = kind::mark;
                else
                    return refused("\"detail\" (greys that make the model's own colour lighter "
                                   "and darker), \"colour\" (a picture in place of the colour) "
                                   "or \"mark\" (a marking laid once)");
            } else if (key == "title") {
                if (!value.is_string())
                    return refused("the texture's name for people, for example \"Worn plate\"");
                made.title = value.get<std::string>();
            } else if (key == "size") {
                if (!number_in(value, least_length, most_length))
                    return refused("how much of a model one repeat covers, in the units of the "
                                   "model's file, a number from 0.0001 to 1000000, for example "
                                   "16");
                made.size = value.get<float>();
            } else if (key == "tags") {
                if (!value.is_array() ||
                    !std::ranges::all_of(value, [](const json& t) { return t.is_string(); }))
                    return refused("a list of words to find the texture by, for example "
                                   "[\"metal\", \"worn\"]");
                made.tags = value.get<std::vector<std::string>>();
            } else {
                return bad(file, of + "The key '" + key +
                                     "' is not known here. A texture may give 'kind', 'title', "
                                     "'size' and 'tags'.");
            }
        }
        if (!entry.contains("kind"))
            return bad(file, of + "A texture must give 'kind', " + list_form + ".");
        out.emplace(name, std::move(made));
    }
    return out;
}

core::result<void> read_part_look(const json& look, const std::string& part,
                                  const std::string& file, const std::string& of,
                                  part_look& out) {
    if (!look.is_object() ||
        (!look.contains("shine") && !look.contains("texture") && !look.contains("glass")))
        return bad(file, of +
                             "A part is given an object with 'shine', 'texture' or both, or with "
                             "'glass', " +
                             part_form + ".");
    texture_look worn;
    for (const auto& [key, value] : look.items()) {
        if (key == "shine") {
            if (part == all_parts)
                return bad(file, of + "'all' stands for every part and may give a texture alone. "
                                      "Give 'shine' to each part that is to shine.");
            if (!value.is_number_unsigned() || value.get<unsigned long long>() > 100)
                return bad(file, of + "'shine': The value " + value.dump() +
                                     " is not accepted. Give a whole number from 0 (dull) to "
                                     "100, for example 40.");
            out.shine = value.get<int>();
            continue;
        }
        if (key == "glass") {
            if (part == all_parts)
                return bad(file, of + "'all' stands for every part and may give a texture alone. "
                                      "Give 'glass' to each part that is to be glass.");
            if (!value.is_number_unsigned() || value.get<unsigned long long>() < 1 ||
                value.get<unsigned long long>() > most_glass)
                return bad(file, of + "'glass': The value " + value.dump() +
                                     " is not accepted. Give how much of what is behind the glass "
                                     "its colour covers, a whole number from 1 (all but clear) "
                                     "to 90 in per cent, for example 7.");
            if (look.contains("texture") && !look["texture"].is_null())
                return bad(file, of + "'glass': A part of glass is see-through and wears no "
                                      "texture. Leave 'texture' out, or leave 'glass' out.");
            out.glass = value.get<int>();
            continue;
        }
        const auto read = read_lay(key, value, file, of, worn);
        if (!read)
            return std::unexpected(read.error());
        if (!*read)
            return bad(file,
                       of + "The key '" + key +
                           "' is not known here. A part may give 'shine', 'glass', 'texture', and "
                           "with a texture 'size', 'strength', 'turn', 'shift' and 'lay'.");
        if (worn.texture.empty() && key != "texture" &&
            (!look.contains("texture") || look["texture"].is_null()))
            return bad(file, of + "'" + key + "' says how a texture is laid, and the part has "
                                              "none. Give 'texture' too, or leave '" +
                                 key + "' out.");
    }
    if (look.contains("texture"))
        out.texture = std::move(worn);
    return {};
}

core::result<void> read_worn(const json& in, const std::string& file, model_looks& out) {
    const auto list_of = [&](const char* key, std::size_t most, const std::string& form,
                             auto&& each) -> core::result<void> {
        if (!in.contains(key))
            return {};
        for (const auto& [model, list] : in[key].items()) {
            const auto where = std::string(key) + ": '" + model + "': ";
            if (!list.is_array())
                return bad(file, where + "A model is given a list, " + form + ".");
            if (list.size() > most)
                return bad(file, where + "The list has " + std::to_string(list.size()) +
                                     " entries. A model may have " + std::to_string(most) +
                                     " at most.");
            for (std::size_t n = 0; n < list.size(); ++n) {
                const auto of = where + "entry " + std::to_string(n + 1) + ": ";
                if (!list[n].is_object())
                    return bad(file, of + "The entry is not an object, " + form + ".");
                if (auto read = each(model, list[n], of); !read)
                    return read;
            }
        }
        return {};
    };
    const std::string three = " as three numbers (right, ahead, up) in the units of the model's "
                              "file, for example [6, 4, 2]";
    auto done = list_of(
        "marks", most_model_marks, mark_form,
        [&](const std::string& model, const json& entry,
            const std::string& of) -> core::result<void> {
            model_mark made;
            for (const auto& [key, value] : entry.items()) {
                const auto refused = [&](const std::string& accepted) {
                    return bad(file, of + "'" + key + "': The value " + value.dump() +
                                         " is not accepted. Give " + accepted + ".");
                };
                if (key == "texture") {
                    if (!value.is_string() || !plain_name(value.get<std::string>()))
                        return refused("the name of a texture of the kind \"mark\" in " +
                                       std::string(textures_path) + ", for example \"number_7\"");
                    made.texture = value.get<std::string>();
                } else if (key == "at") {
                    if (!numbers_in(value, -most_length, most_length, made.at))
                        return refused("the middle of the marking" + three);
                } else if (key == "facing") {
                    static const std::array<std::pair<const char*, std::array<float, 3>>, 6> ways{
                        {{"right", {1, 0, 0}},
                         {"left", {-1, 0, 0}},
                         {"ahead", {0, 1, 0}},
                         {"astern", {0, -1, 0}},
                         {"up", {0, 0, 1}},
                         {"down", {0, 0, -1}}}};
                    const auto named = std::ranges::find_if(
                        ways, [&value](const auto& way) { return value == way.first; });
                    if (named != ways.end())
                        made.facing = named->second;
                    else if (!numbers_in(value, -most_length, most_length, made.facing) ||
                             made.facing == std::array<float, 3>{})
                        return refused("the way the marking looks: \"left\", \"right\", \"up\", "
                                       "\"down\", \"ahead\" or \"astern\", or three numbers "
                                       "(right, ahead, up), not all zero, for example [1, 0, 0.5]");
                } else if (key == "size") {
                    if (!numbers_in(value, least_length, most_length, made.size))
                        return refused("the marking's width and height in the units of the model's "
                                       "file, two numbers above 0, for example [6, 3]");
                } else if (key == "turn") {
                    if (!number_in(value, -360, 360))
                        return refused("how far the marking is turned clockwise, a number of "
                                       "degrees from -360 to 360, for example 90");
                    made.turn = value.get<float>();
                } else if (key == "parts") {
                    if (!value.is_array() || value.empty() ||
                        !std::ranges::all_of(value, [](const json& p) { return p.is_string(); }))
                        return refused("a list of the parts the marking may fall on, by the names "
                                       "of the model's materials, for example [\"tug_paint\"]");
                    made.parts = value.get<std::vector<std::string>>();
                } else {
                    return bad(file, of + "The key '" + key +
                                         "' is not known here. A marking may give 'texture', "
                                         "'at', 'facing', 'size', 'turn' and 'parts'.");
                }
            }
            for (const char* needed : {"texture", "at", "facing", "size"})
                if (!entry.contains(needed))
                    return bad(file, of + "A marking must give 'texture', 'at', 'facing' and "
                                          "'size', " +
                                         mark_form + ".");
            out.marks[model].push_back(std::move(made));
            return {};
        });
    if (!done)
        return done;
    done = list_of(
        "areas", most_model_areas, area_form,
        [&](const std::string& model, const json& entry,
            const std::string& of) -> core::result<void> {
            model_area made;
            for (const auto& [key, value] : entry.items()) {
                const auto refused = [&](const std::string& accepted) {
                    return bad(file, of + "'" + key + "': The value " + value.dump() +
                                         " is not accepted. Give " + accepted + ".");
                };
                if (key == "part") {
                    if (!value.is_string() || value.get<std::string>().empty())
                        return refused("the part the area is of, by the name of the model's "
                                       "material, for example \"tug_paint\", or \"all\"");
                    made.part = value.get<std::string>();
                } else if (key == "min" || key == "max") {
                    if (!numbers_in(value, -most_length, most_length,
                                    key == "min" ? made.min : made.max))
                        return refused("a corner of the area's box" + three);
                } else if (const auto read = read_lay(key, value, file, of, made.look); !read) {
                    return std::unexpected(read.error());
                } else if (!*read) {
                    return bad(file, of + "The key '" + key +
                                         "' is not known here. An area may give 'part', 'min', "
                                         "'max', 'texture', 'size', 'strength', 'turn', 'shift' "
                                         "and 'lay'.");
                }
            }
            for (const char* needed : {"part", "min", "max", "texture"})
                if (!entry.contains(needed))
                    return bad(file, of + "An area must give 'part', 'min', 'max' and 'texture' "
                                          "(null: bare), " +
                                         area_form + ".");
            for (std::size_t k = 0; k < 3; ++k)
                if (made.min[k] > made.max[k])
                    return bad(file, of + "Each number of 'min' must be no greater than the "
                                          "same number of 'max', " +
                                         area_form + ".");
            out.areas[model].push_back(std::move(made));
            return {};
        });
    if (!done || !in.contains("same_as"))
        return done;
    const auto& same = in["same_as"];
    for (const auto& [model, other] : same.items()) {
        const auto of = "same_as: '" + model + "': ";
        const std::string form = "for example {\"same_as\": {\"tug_beside_ark\": \"tug\"}}";
        if (!other.is_string() || other == model)
            return bad(file, of + "The value " + other.dump() +
                                 " is not accepted. Give the name of the model whose textures and "
                                 "markings this one wears too, " +
                                 form + ".");
        const auto from = other.get<std::string>();
        if (same.contains(from))
            return bad(file, of + "'" + from + "' is itself the same as another model. Name the "
                                               "model that has the textures and markings, " +
                                 form + ".");
        const auto textured = [](const auto& parts) {
            return std::ranges::any_of(
                parts, [](const auto& one) { return one.second.texture.has_value(); });
        };
        const auto parts = out.parts.find(from);
        const bool worn = parts != out.parts.end() && textured(parts->second);
        if (!worn && !out.marks.contains(from) && !out.areas.contains(from))
            return bad(file, of + "'" + from + "' has no textures or markings in this file. Name a "
                                               "model that has, " +
                                 form + ".");
        // (What the model has of its own stays. Each of the three is taken whole or not at all.)
        if (worn && !textured(out.parts[model]))
            for (const auto& [part, look] : out.parts[from])
                if (look.texture)
                    out.parts[model][part].texture = look.texture;
        if (out.parts[model].empty())
            out.parts.erase(model);
        if (out.marks.contains(from))
            out.marks.try_emplace(model, out.marks.at(from));
        if (out.areas.contains(from))
            out.areas.try_emplace(model, out.areas.at(from));
    }
    return {};
}

} // namespace starspeed::games::supply
