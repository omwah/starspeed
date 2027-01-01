// Reads a pack's lighting (see the header).
#include "games/wide/supply/lighting_json.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/wide/supply/textures_json.h"

#include <array>
#include <cmath>
#include <nlohmann/json.hpp>
#include <set>
#include <utility>

namespace starspeed::games::supply {

core::result<pack_lighting> read_lighting_json(std::string_view text, const std::string& file) {
    using nlohmann::json;
    const auto bad = [&](const std::string& why) {
        return std::unexpected(core::error{core::errc::invalid, file + ": " + why});
    };
    const std::string form = core::tr("lighting_json.sun_100_shade_80");
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return bad(core::tr("lighting_json.file_not_json", {core::json_fault_note(text)}));
    if (!in.is_object())
        return bad(core::tr("lighting_json.file_must_hold_object_usual", {form}));
    pack_lighting out;
    const std::array<std::pair<std::string_view, int*>, 9> strengths{
        {{"sun", &out.sun},
         {"shade", &out.shade},
         {"lamps", &out.lamps},
         {"shine", &out.shine},
         {"particles", &out.particles},
         {"shadow_edge", &out.shadow_edge},
         {"flight_shade", &out.flight_shade},
         {"people_shadow", &out.people_shadow},
         {"people_light", &out.people_light}}};
    for (const auto& [key, value] : in.items()) {
        if (key == "own_light") {
            const std::string names = core::tr("lighting_json.give_list_models_each_set");
            if (!value.is_array())
                return bad(core::tr("lighting_json.own_light_value_not_accepted",
                                    {core::json_told(value), names}));
            for (const auto& name : value) {
                const auto* const text_of = name.get_ptr<const std::string*>();
                const auto colon = text_of ? text_of->find(':') : std::string::npos;
                if (colon == std::string::npos || colon == 0 || colon + 1 == text_of->size())
                    return bad(core::tr("lighting_json.own_light_model_not_accepted",
                                        {core::json_told(name), names}));
                out.own_light.push_back(*text_of);
            }
            continue;
        }
        if (key == "sun_from") {
            const bool three = value.is_array() && value.size() == 3;
            bool whole = three;
            for (std::size_t k = 0; whole && k < 3; ++k)
                whole = value[k].is_number_integer() && value[k].get<long long>() >= -1000000 &&
                        value[k].get<long long>() <= 1000000;
            if (whole)
                for (std::size_t k = 0; k < 3; ++k)
                    out.sun_from[k] = value[k].get<int>();
            if (!whole || out.sun_from == std::array<int, 3>{})
                return bad(core::tr("lighting_json.sun_from_value_not_accepted",
                                    {core::json_told(value)}));
            continue;
        }
        int* to = nullptr;
        for (const auto& [name, at] : strengths)
            if (name == key)
                to = at;
        if (!to)
            return bad(core::tr("lighting_json.key_not_known_here_file", {key, form}));
        // (A negative number is not an unsigned one, so it is refused here too.)
        if (!value.is_number_unsigned() || value.get<unsigned long long>() > 200)
            return bad(core::tr("lighting_json.value_not_accepted_give_whole",
                                {key, core::json_told(value), form}));
        *to = value.get<int>();
    }
    return out;
}

core::result<model_looks> read_model_looks_json(std::string_view text, const std::string& file) {
    using nlohmann::json;
    const auto bad = [&](const std::string& why) {
        return std::unexpected(core::error{core::errc::invalid, file + ": " + why});
    };
    const std::string form = core::tr("lighting_json.lamps_tug_lights_id_stern");
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return bad(core::tr("lighting_json.file_not_json", {core::json_fault_note(text)}));
    const std::string shine_form = core::tr("lighting_json.parts_tug_tug_tank_shine");
    const std::string emitter_form = core::tr("lighting_json.emitters_tug_id_valve_effect");
    if (!in.is_object() || in.empty())
        return bad(core::tr("lighting_json.file_must_hold_object_lamps", {form, shine_form}));
    for (const auto& [key, value] : in.items()) {
        if (key != "lamps" && key != "parts" && key != "emitters" && key != "marks" &&
            key != "areas" && key != "same_as")
            return bad(
                core::tr("lighting_json.key_not_known_here_file_may", {key, form, shine_form}));
        if (!value.is_object())
            return bad(core::tr("lighting_json.must_hold_object_key_each",
                                {key, (key == "lamps"      ? form
                                       : key == "emitters" ? emitter_form
                                                           : shine_form)}));
    }
    // Three numbers, each from `low` to `high`.
    const auto three = [](const json& v, double low, double high, std::array<float, 3>& out) {
        if (!v.is_array() || v.size() != 3)
            return false;
        for (std::size_t k = 0; k < 3; ++k) {
            if (!v[k].is_number() || v[k].get<double>() < low || v[k].get<double>() > high)
                return false;
            out[k] = v[k].get<float>();
        }
        return true;
    };
    model_looks out;
    // (Of a key that is not there: nothing.)
    const auto models_in = [&in](const char* key) {
        return in.contains(key) ? in[key] : json::object();
    };
    const auto parts_in = models_in("parts"), lamps_in = models_in("lamps");
    for (const auto& [model, parts] : parts_in.items()) {
        const auto where = "parts: '" + model + "': ";
        if (!parts.is_object() || parts.empty())
            return bad(core::tr("lighting_json.model_given_object_key_each", {where, shine_form}));
        for (const auto& [part, look] : parts.items()) {
            const auto of = core::tr("lighting_json.part", {where, part});
            if (auto read = read_part_look(look, part, file, of, out.parts[model][part]); !read)
                return std::unexpected(read.error());
        }
    }
    for (const auto& [model, look] : lamps_in.items()) {
        const auto where = "lamps: '" + model + "': ";
        if (!look.is_object() || look.size() != 1 || !look.contains("lights") ||
            !look["lights"].is_array())
            return bad(core::tr("lighting_json.model_given_object_one_key", {where, form}));
        if (look["lights"].size() > most_model_lights)
            return bad(core::tr(
                "lighting_json.model_has_lights_model_may",
                {where, std::to_string(look["lights"].size()), std::to_string(most_model_lights)}));
        std::set<std::string> ids;
        auto& lights = out.lamps[model];
        for (const auto& entry : look["lights"]) {
            if (!entry.is_object() || !entry.contains("id") || !entry["id"].is_string() ||
                entry["id"].get<std::string>().empty())
                return bad(core::tr("lighting_json.every_light_object_name_own", {where, form}));
            model_light light;
            light.id = entry["id"].get<std::string>();
            const auto of = core::tr("lighting_json.light", {where, light.id});
            if (!ids.insert(light.id).second)
                return bad(core::tr("lighting_json.two_lights_model_have_id", {of}));
            for (const auto& [key, value] : entry.items()) {
                const auto refused = [&](const std::string& accepted) {
                    return bad(core::tr("lighting_json.value_not_accepted_give",
                                        {of, key, core::json_told(value), accepted}));
                };
                const auto number = [&](double low, double high, float& to) {
                    if (!value.is_number() || value.get<double>() < low ||
                        value.get<double>() > high)
                        return false;
                    to = value.get<float>();
                    return true;
                };
                std::array<float, 3> read{};
                if (key == "id") {
                    continue;
                } else if (key == "at") {
                    if (!three(value, -1e6, 1e6, light.at))
                        return refused(core::tr("lighting_json.lights_place_on_model_three"));
                } else if (key == "colour") {
                    if (!three(value, 0, 255, read))
                        return refused(core::tr("lighting_json.red_green_blue_from_0"));
                    for (std::size_t k = 0; k < 3; ++k)
                        light.colour[k] = static_cast<std::uint8_t>(std::lround(read[k]));
                } else if (key == "reach") {
                    if (!number(1, 1e6, light.reach))
                        return refused(core::tr("lighting_json.how_far_light_reaches_number"));
                } else if (key == "strength") {
                    float strength = 0;
                    if (!number(0, 200, strength))
                        return refused(core::tr("lighting_json.number_from_0_200_per"));
                    light.strength = static_cast<int>(std::lround(strength));
                } else if (key == "cone") {
                    if (!number(1, 90, light.cone))
                        return refused(core::tr("lighting_json.degrees_each_side_facing_light"));
                } else if (key == "facing") {
                    if (!three(value, -1e6, 1e6, light.facing) ||
                        light.facing == std::array<float, 3>{})
                        return refused(core::tr("lighting_json.way_cone_points_three_numbers"));
                } else if (key == "halo") {
                    if (!number(0, 1000, light.halo))
                        return refused(core::tr("lighting_json.radius_glowing_bead_light_number"));
                } else if (key == "node") {
                    if (!value.is_string() || value.get<std::string>().empty())
                        return refused(core::tr("lighting_json.name_part_of_model"));
                    light.node = value.get<std::string>();
                } else {
                    return bad(core::tr("lighting_json.key_not_known_here_light", {of, key}));
                }
            }
            if (!entry.contains("at") || !entry.contains("colour") || !entry.contains("reach"))
                return bad(core::tr("lighting_json.light_must_give_colour_reach", {of, form}));
            if (entry.contains("cone") != entry.contains("facing"))
                return bad(core::tr("lighting_json.cone_facing_go_together_give", {of}));
            lights.push_back(std::move(light));
        }
    }
    const auto emitters_in = models_in("emitters");
    for (const auto& [model, list] : emitters_in.items()) {
        const auto where = "emitters: '" + model + "': ";
        if (!list.is_array())
            return bad(core::tr("lighting_json.model_given_list_emitters", {where, emitter_form}));
        if (list.size() > most_model_emitters)
            return bad(core::tr(
                "lighting_json.model_has_emitters_model_may",
                {where, std::to_string(list.size()), std::to_string(most_model_emitters)}));
        std::set<std::string> ids;
        for (const auto& entry : list) {
            const auto name_of = [&entry](const char* key) {
                return entry.is_object() && entry.contains(key) && entry[key].is_string()
                           ? entry[key].get<std::string>()
                           : std::string();
            };
            model_emitter made;
            made.id = name_of("id");
            if (made.id.empty())
                return bad(
                    core::tr("lighting_json.every_emitter_object_name_own", {where, emitter_form}));
            const auto of = core::tr("lighting_json.emitter", {where, made.id});
            if (!ids.insert(made.id).second)
                return bad(core::tr("lighting_json.two_emitters_model_have_id", {of}));
            for (const auto& [key, value] : entry.items()) {
                const auto refused = [&](const std::string& accepted) {
                    return bad(core::tr("lighting_json.value_not_accepted_give",
                                        {of, key, core::json_told(value), accepted}));
                };
                if (key == "id") {
                    continue;
                } else if (key == "effect") {
                    made.effect = name_of("effect");
                    if (made.effect.empty())
                        return refused(core::tr("lighting_json.name_kind_particles_vapour",
                                                {std::string(particles_path)}));
                } else if (key == "at") {
                    if (!three(value, -1e6, 1e6, made.at))
                        return refused(core::tr("lighting_json.emitters_place_on_model_three"));
                } else if (key == "facing") {
                    if (!three(value, -1e6, 1e6, made.facing) ||
                        made.facing == std::array<float, 3>{})
                        return refused(core::tr("lighting_json.way_particles_leave_three_numbers"));
                    // (Kept one long, however short or long it was given.)
                    const double length = std::hypot(static_cast<double>(made.facing[0]),
                                                     made.facing[1], made.facing[2]);
                    for (auto& part : made.facing)
                        part = static_cast<float>(part / length);
                } else if (key == "nozzle") {
                    std::array<float, 2> reach{};
                    const bool two = value.is_array() && value.size() == 2;
                    const auto fits = [](const json& one, float& into) {
                        if (!one.is_number() || !(one.get<double>() >= 0.1) ||
                            !(one.get<double>() <= 10000))
                            return false;
                        into = one.get<float>();
                        return true;
                    };
                    if (two ? !fits(value[0], reach[0]) || !fits(value[1], reach[1])
                            : !fits(value, reach[0]))
                        return refused(core::tr("lighting_json.size_nozzle_particles_leave_from"));
                    made.nozzle = {reach[0], two ? reach[1] : reach[0]};
                    made.square_nozzle = two;
                } else if (key == "drive") {
                    if (!value.is_boolean())
                        return refused(core::tr("lighting_json.true_emitter_strong_ships_drive"));
                    made.drive = value.get<bool>();
                } else if (key == "from_damage") {
                    if (!value.is_number_unsigned() || value.get<unsigned long long>() > 100)
                        return refused(core::tr("lighting_json.hulls_damage_emitter_begins_whole"));
                    made.from_damage = value.get<int>();
                } else if (key == "node") {
                    made.node = name_of("node");
                    if (made.node.empty())
                        return refused(core::tr("lighting_json.name_part_of_model"));
                } else {
                    return bad(core::tr("lighting_json.key_not_known_here_emitter", {of, key}));
                }
            }
            if (made.effect.empty() || !entry.contains("at") || !entry.contains("facing"))
                return bad(
                    core::tr("lighting_json.emitter_must_give_effect_facing", {of, emitter_form}));
            if (made.drive && made.from_damage)
                return bad(core::tr("lighting_json.drive_from_damage_cannot_both", {of}));
            out.emitters[model].push_back(std::move(made));
        }
    }
    if (auto read = read_worn(in, file, out); !read)
        return std::unexpected(read.error());
    return out;
}

core::result<particle_effects> read_particles_json(std::string_view text, const std::string& file) {
    using nlohmann::json;
    const auto bad = [&](const std::string& why) {
        return std::unexpected(core::error{core::errc::invalid, file + ": " + why});
    };
    const std::string form = core::tr("lighting_json.vapour_shape_puff_colours_200");
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return bad(core::tr("lighting_json.file_not_json", {core::json_fault_note(text)}));
    if (!in.is_object())
        return bad(core::tr("lighting_json.file_must_hold_object_key", {form}));
    particle_effects out;
    for (const auto& [name, entry] : in.items()) {
        const auto of = "'" + name + "': ";
        if (!entry.is_object())
            return bad(core::tr("lighting_json.kind_particles_object", {of, form}));
        particle_effect made;
        for (const auto& [key, value] : entry.items()) {
            const auto refused = [&](const std::string& accepted) {
                return bad(core::tr("lighting_json.value_not_accepted_give",
                                    {of, key, core::json_told(value), accepted}));
            };
            const auto within = [](const json& v, double low, double high, float& to) {
                if (!v.is_number() || v.get<double>() < low || v.get<double>() > high)
                    return false;
                to = v.get<float>();
                return true;
            };
            const auto two = [&](double low, double high, std::array<float, 2>& to) {
                return value.is_array() && value.size() == 2 &&
                       within(value[0], low, high, to[0]) && within(value[1], low, high, to[1]);
            };
            if (key == "shape") {
                using shape = particle_effect::shape;
                if (value == "dot")
                    made.form = shape::dot;
                else if (value == "streak")
                    made.form = shape::streak;
                else if (value == "puff")
                    made.form = shape::puff;
                else
                    return refused(core::tr("lighting_json.dot_hard_speck_streak_line"));
            } else if (key == "colours") {
                bool good = value.is_array() && !value.empty() && value.size() <= 6;
                for (std::size_t i = 0; good && i < value.size(); ++i) {
                    std::array<std::uint8_t, 3> colour{};
                    good = value[i].is_array() && value[i].size() == 3;
                    for (std::size_t k = 0; good && k < 3; ++k) {
                        float part = 0;
                        good = within(value[i][k], 0, 255, part);
                        colour[k] = static_cast<std::uint8_t>(std::lround(part));
                    }
                    made.colours.push_back(colour);
                }
                if (!good)
                    return refused(core::tr("lighting_json.list_1_6_colours_first"));
            } else if (key == "size") {
                if (!two(0.1, 1000, made.size))
                    return refused(core::tr("lighting_json.two_numbers_from_0_1"));
            } else if (key == "length") {
                if (!within(value, 0, 10000, made.length))
                    return refused(core::tr("lighting_json.how_long_streak_number_from"));
            } else if (key == "life") {
                if (!within(value, 0.05, 8, made.life))
                    return refused(core::tr("lighting_json.seconds_particle_lasts_number_from"));
            } else if (key == "speed") {
                if (!two(0, 100000, made.speed) || made.speed[0] > made.speed[1])
                    return refused(core::tr("lighting_json.two_numbers_from_0_100000"));
            } else if (key == "spread") {
                if (!within(value, 0, 180, made.spread))
                    return refused(core::tr("lighting_json.degrees_each_side_emitters_way"));
            } else if (key == "rate") {
                if (!within(value, 0.1, 200, made.rate))
                    return refused(core::tr("lighting_json.how_many_particles_leave_second"));
            } else if (key == "gusts") {
                if (!within(value, 0.1, 20, made.gusts))
                    return refused(core::tr("lighting_json.how_many_times_second_particles"));
            } else if (key == "burst") {
                if (!value.is_number_unsigned() || value.get<unsigned long long>() < 1 ||
                    value.get<unsigned long long>() > most_of_an_emitter)
                    return refused(core::tr("lighting_json.how_many_particles_leave_once",
                                            {std::to_string(most_of_an_emitter)}));
                made.burst = value.get<int>();
            } else if (key == "strength") {
                if (!value.is_number_unsigned() || value.get<unsigned long long>() < 1 ||
                    value.get<unsigned long long>() > 100)
                    return refused(core::tr("lighting_json.how_much_particle_covers_what"));
                made.strength = value.get<int>();
            } else if (key == "fade") {
                const auto part = [](const json& v) {
                    return v.is_number_unsigned() && v.get<unsigned long long>() <= 100;
                };
                if (!value.is_array() || value.size() != 2 || !part(value[0]) || !part(value[1]) ||
                    value[0].get<int>() + value[1].get<int>() > 100)
                    return refused(core::tr("lighting_json.two_whole_numbers_per_cent"));
                made.fade = {value[0].get<int>(), value[1].get<int>()};
            } else if (key == "fall") {
                if (!within(value, -10000, 10000, made.fall))
                    return refused(core::tr("lighting_json.how_much_faster_particle_falls"));
            } else if (key == "drag") {
                if (!within(value, 0, 20, made.drag))
                    return refused(core::tr("lighting_json.how_quickly_air_room_slows"));
            } else if (key == "sway") {
                if (!within(value, 0, 1000, made.sway))
                    return refused(core::tr("lighting_json.how_many_units_particle_wanders"));
            } else {
                return bad(core::tr("lighting_json.key_not_known_here_kind", {of, key}));
            }
        }
        for (const char* needed : {"shape", "colours", "size", "life"})
            if (!entry.contains(needed))
                return bad(core::tr("lighting_json.kind_particles_must_give_shape", {of, form}));
        if (made.rate <= 0 && made.burst == 0)
            return bad(core::tr("lighting_json.kind_particles_must_say_how", {of}));
        if (entry.contains("length") && made.form != particle_effect::shape::streak)
            return bad(core::tr("lighting_json.length_streak_alone_leave_out", {of}));
        if (made.rate * made.life > static_cast<float>(most_of_an_emitter))
            return bad(core::tr("lighting_json.rate_times_life_comes_particles",
                                {of, std::to_string(std::lround(made.rate * made.life)),
                                 std::to_string(most_of_an_emitter)}));
        out.emplace(name, std::move(made));
    }
    return out;
}

} // namespace starspeed::games::supply
