// Reads a pack's textures and what its models wear (see the header).
#include "games/wide/supply/textures_json.h"

#include "content/convert.h"
#include "core/json_fault.h"
#include "core/words.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <set>
#include <utility>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;

constexpr const char* list_form = "textures_json.list_form";
constexpr const char* part_form = "textures_json.part_form";
constexpr const char* mark_form = "textures_json.mark_form";
constexpr const char* area_form = "textures_json.area_form";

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
        return bad(file, core::tr("textures_json.value_not_accepted_give",
                                  {of, key, value.dump(), accepted}));
    };
    if (key == "texture") {
        if (value.is_null())
            return true;
        if (!value.is_string() || !plain_name(value.get<std::string>()))
            return refused(core::tr("textures_json.name_texture_plate_worn_null",
                                    {std::string(textures_path)}));
        out.texture = value.get<std::string>();
    } else if (key == "size") {
        if (!number_in(value, least_length, most_length))
            return refused(core::tr("textures_json.how_much_model_one_repeat"));
        out.size = value.get<float>();
    } else if (key == "strength") {
        if (!value.is_number_unsigned() || value.get<unsigned long long>() > most_strength)
            return refused(core::tr("textures_json.how_far_texture_may_change",
                                    {std::to_string(most_strength)}));
        out.strength = value.get<int>();
    } else if (key == "turn") {
        if (!number_in(value, -360, 360))
            return refused(core::tr("textures_json.how_far_texture_turned_on"));
        out.turn = value.get<float>();
    } else if (key == "shift") {
        if (!numbers_in(value, -1000, 1000, out.shift))
            return refused(core::tr("textures_json.how_far_texture_moved_along"));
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
            return refused(core::tr("textures_json.faces_on_each_flat_face"));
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
        return bad(file, core::tr("textures_json.file_not_json", {core::json_fault_note(text)}));
    if (!in.is_object() || in.size() != 1 || !in.contains("textures") ||
        !in["textures"].is_object())
        return bad(file,
                   core::tr("textures_json.file_must_hold_object_one", {core::tr(list_form)}));
    if (in["textures"].size() > most_textures)
        return bad(
            file, core::tr("textures_json.file_has_textures_pack_may",
                           {std::to_string(in["textures"].size()), std::to_string(most_textures)}));
    texture_list out;
    for (const auto& [name, entry] : in["textures"].items()) {
        const auto of = "'" + name + "': ";
        if (!plain_name(name))
            return bad(file, core::tr("textures_json.textures_name_also_files_1", {of}));
        if (!entry.is_object())
            return bad(file, core::tr("textures_json.texture_object", {of, core::tr(list_form)}));
        texture_entry made;
        for (const auto& [key, value] : entry.items()) {
            const auto refused = [&](const std::string& accepted) {
                return bad(file, core::tr("textures_json.value_not_accepted_give",
                                          {of, key, value.dump(), accepted}));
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
                    return refused(core::tr("textures_json.detail_greys_make_models_own"));
            } else if (key == "title") {
                if (!value.is_string())
                    return refused(core::tr("textures_json.textures_name_people_worn_plate"));
                made.title = value.get<std::string>();
            } else if (key == "size") {
                if (!number_in(value, least_length, most_length))
                    return refused(core::tr("textures_json.how_much_model_one_repeat_covers"));
                made.size = value.get<float>();
            } else if (key == "tags") {
                if (!value.is_array() ||
                    !std::ranges::all_of(value, [](const json& t) { return t.is_string(); }))
                    return refused(core::tr("textures_json.list_words_find_texture_metal"));
                made.tags = value.get<std::vector<std::string>>();
            } else {
                return bad(file, core::tr("textures_json.key_not_known_here_texture", {of, key}));
            }
        }
        if (!entry.contains("kind"))
            return bad(file,
                       core::tr("textures_json.texture_must_give_kind", {of, core::tr(list_form)}));
        out.emplace(name, std::move(made));
    }
    return out;
}

core::result<void> read_part_look(const json& look, const std::string& part,
                                  const std::string& file, const std::string& of, part_look& out) {
    if (!look.is_object() ||
        (!look.contains("shine") && !look.contains("texture") && !look.contains("glass")))
        return bad(file, core::tr("textures_json.part_given_object_shine_texture",
                                  {of, core::tr(part_form)}));
    texture_look worn;
    for (const auto& [key, value] : look.items()) {
        if (key == "shine") {
            if (part == all_parts)
                return bad(file, core::tr("textures_json.all_stands_every_part_may", {of}));
            if (!value.is_number_unsigned() || value.get<unsigned long long>() > 100)
                return bad(file, core::tr("textures_json.shine_value_not_accepted_give",
                                          {of, value.dump()}));
            out.shine = value.get<int>();
            continue;
        }
        if (key == "glass") {
            if (part == all_parts)
                return bad(file, core::tr("textures_json.all_stands_every_part_may_give", {of}));
            if (!value.is_number_unsigned() || value.get<unsigned long long>() < 1 ||
                value.get<unsigned long long>() > most_glass)
                return bad(file, core::tr("textures_json.glass_value_not_accepted_give",
                                          {of, value.dump()}));
            if (look.contains("texture") && !look["texture"].is_null())
                return bad(file, core::tr("textures_json.glass_part_glass_see_through", {of}));
            out.glass = value.get<int>();
            continue;
        }
        const auto read = read_lay(key, value, file, of, worn);
        if (!read)
            return std::unexpected(read.error());
        if (!*read)
            return bad(file, core::tr("textures_json.key_not_known_here_part", {of, key}));
        if (worn.texture.empty() && key != "texture" &&
            (!look.contains("texture") || look["texture"].is_null()))
            return bad(file, core::tr("textures_json.says_how_texture_laid_part", {of, key}));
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
                return bad(file, core::tr("textures_json.model_given_list", {where, form}));
            if (list.size() > most)
                return bad(file,
                           core::tr("textures_json.list_has_entries_model_may",
                                    {where, std::to_string(list.size()), std::to_string(most)}));
            for (std::size_t n = 0; n < list.size(); ++n) {
                const auto of = where + "entry " + std::to_string(n + 1) + ": ";
                if (!list[n].is_object())
                    return bad(file, core::tr("textures_json.entry_not_object", {of, form}));
                if (auto read = each(model, list[n], of); !read)
                    return read;
            }
        }
        return {};
    };
    const std::string three = core::tr("textures_json.three_numbers_right_ahead_up");
    auto done = list_of(
        "marks", most_model_marks, core::tr(mark_form),
        [&](const std::string& model, const json& entry,
            const std::string& of) -> core::result<void> {
            model_mark made;
            for (const auto& [key, value] : entry.items()) {
                const auto refused = [&](const std::string& accepted) {
                    return bad(file, core::tr("textures_json.value_not_accepted_give",
                                              {of, key, value.dump(), accepted}));
                };
                if (key == "texture") {
                    if (!value.is_string() || !plain_name(value.get<std::string>()))
                        return refused(core::tr("textures_json.name_texture_kind_mark_number",
                                                {std::string(textures_path)}));
                    made.texture = value.get<std::string>();
                } else if (key == "at") {
                    if (!numbers_in(value, -most_length, most_length, made.at))
                        return refused(core::tr("textures_json.middle_marking", {three}));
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
                        return refused(core::tr("textures_json.way_marking_looks_left_right"));
                } else if (key == "size") {
                    if (!numbers_in(value, least_length, most_length, made.size))
                        return refused(
                            core::tr("textures_json.markings_width_height_units_models"));
                } else if (key == "turn") {
                    if (!number_in(value, -360, 360))
                        return refused(core::tr("textures_json.how_far_marking_turned_clockwise"));
                    made.turn = value.get<float>();
                } else if (key == "parts") {
                    if (!value.is_array() || value.empty() ||
                        !std::ranges::all_of(value, [](const json& p) { return p.is_string(); }))
                        return refused(core::tr("textures_json.list_parts_marking_may_fall"));
                    made.parts = value.get<std::vector<std::string>>();
                } else {
                    return bad(file,
                               core::tr("textures_json.key_not_known_here_marking", {of, key}));
                }
            }
            for (const char* needed : {"texture", "at", "facing", "size"})
                if (!entry.contains(needed))
                    return bad(file, core::tr("textures_json.marking_must_give_texture_facing",
                                              {of, core::tr(mark_form)}));
            out.marks[model].push_back(std::move(made));
            return {};
        });
    if (!done)
        return done;
    done = list_of(
        "areas", most_model_areas, core::tr(area_form),
        [&](const std::string& model, const json& entry,
            const std::string& of) -> core::result<void> {
            model_area made;
            for (const auto& [key, value] : entry.items()) {
                const auto refused = [&](const std::string& accepted) {
                    return bad(file, core::tr("textures_json.value_not_accepted_give",
                                              {of, key, value.dump(), accepted}));
                };
                if (key == "part") {
                    if (!value.is_string() || value.get<std::string>().empty())
                        return refused(core::tr("textures_json.part_area_name_models_material"));
                    made.part = value.get<std::string>();
                } else if (key == "min" || key == "max") {
                    if (!numbers_in(value, -most_length, most_length,
                                    key == "min" ? made.min : made.max))
                        return refused(core::tr("textures_json.corner_areas_box", {three}));
                } else if (const auto read = read_lay(key, value, file, of, made.look); !read) {
                    return std::unexpected(read.error());
                } else if (!*read) {
                    return bad(file, core::tr("textures_json.key_not_known_here_area", {of, key}));
                }
            }
            for (const char* needed : {"part", "min", "max", "texture"})
                if (!entry.contains(needed))
                    return bad(file, core::tr("textures_json.area_must_give_part_min",
                                              {of, core::tr(area_form)}));
            for (std::size_t k = 0; k < 3; ++k)
                if (made.min[k] > made.max[k])
                    return bad(file, core::tr("textures_json.each_number_min_must_no",
                                              {of, core::tr(area_form)}));
            out.areas[model].push_back(std::move(made));
            return {};
        });
    if (!done || !in.contains("same_as"))
        return done;
    const auto& same = in["same_as"];
    for (const auto& [model, other] : same.items()) {
        const auto of = core::tr("textures_json.same", {model});
        const std::string form = core::tr("textures_json.same_tug_beside_ark_tug");
        if (!other.is_string() || other == model)
            return bad(file, core::tr("textures_json.value_not_accepted_give_name",
                                      {of, other.dump(), form}));
        const auto from = other.get<std::string>();
        if (same.contains(from))
            return bad(file,
                       core::tr("textures_json.itself_same_another_model_name", {of, from, form}));
        const auto textured = [](const auto& parts) {
            return std::ranges::any_of(
                parts, [](const auto& one) { return one.second.texture.has_value(); });
        };
        const auto parts = out.parts.find(from);
        const bool worn = parts != out.parts.end() && textured(parts->second);
        if (!worn && !out.marks.contains(from) && !out.areas.contains(from))
            return bad(file,
                       core::tr("textures_json.has_no_textures_markings_file", {of, from, form}));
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
