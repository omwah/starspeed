// Reads a pack's lighting (see the header).
#include "games/wide/supply/lighting_json.h"

#include "core/json_fault.h"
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
    const std::string form = "for example {\"sun\": 100, \"shade\": 80}";
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return bad("The file is not JSON" + core::json_fault_note(text));
    if (!in.is_object())
        return bad("The file must hold an object, " + form + ", or {} for the usual look.");
    pack_lighting out;
    const std::array<std::pair<std::string_view, int*>, 7> strengths{
        {{"sun", &out.sun},
         {"shade", &out.shade},
         {"lamps", &out.lamps},
         {"shine", &out.shine},
         {"particles", &out.particles},
         {"shadow_edge", &out.shadow_edge},
         {"flight_shade", &out.flight_shade}}};
    for (const auto& [key, value] : in.items()) {
        if (key == "own_light") {
            const std::string names = "Give a list of models, each as <set>:<mesh>, for example "
                                      "{\"own_light\": [\"ships:far_world\"]}.";
            if (!value.is_array())
                return bad("'own_light': The value " + core::json_told(value) +
                           " is not accepted. " + names);
            for (const auto& name : value) {
                const auto* const text_of = name.get_ptr<const std::string*>();
                const auto colon = text_of ? text_of->find(':') : std::string::npos;
                if (colon == std::string::npos || colon == 0 || colon + 1 == text_of->size())
                    return bad("'own_light': The model " + core::json_told(name) +
                               " is not accepted. " + names);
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
                return bad("'sun_from': The value " + core::json_told(value) +
                           " is not accepted. Give the way to the sun as three whole numbers, not "
                           "all zero, for example {\"sun_from\": [-600, -500, 600]}.");
            continue;
        }
        int* to = nullptr;
        for (const auto& [name, at] : strengths)
            if (name == key)
                to = at;
        if (!to)
            return bad("The key '" + key +
                       "' is not known here. The file may give 'sun', 'shade', 'lamps', 'shine', "
                       "'particles', 'shadow_edge', 'flight_shade', 'own_light' and 'sun_from', " +
                       form + ".");
        // (A negative number is not an unsigned one, so it is refused here too.)
        if (!value.is_number_unsigned() || value.get<unsigned long long>() > 200)
            return bad("'" + key + "': The value " + core::json_told(value) +
                       " is not accepted. Give a whole number from 0 to 200, in per cent of the "
                       "usual strength, " +
                       form + ".");
        *to = value.get<int>();
    }
    return out;
}

core::result<model_looks> read_model_looks_json(std::string_view text, const std::string& file) {
    using nlohmann::json;
    const auto bad = [&](const std::string& why) {
        return std::unexpected(core::error{core::errc::invalid, file + ": " + why});
    };
    const std::string form = "for example {\"lamps\": {\"tug\": {\"lights\": [{\"id\": \"stern\", "
                             "\"at\": [0, -520, 100], \"colour\": [255, 255, 255], \"reach\": 400}]}}}";
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return bad("The file is not JSON" + core::json_fault_note(text));
    const std::string shine_form =
        "for example {\"parts\": {\"tug\": {\"tug_tank\": {\"shine\": 40}}}}";
    const std::string emitter_form =
        "for example {\"emitters\": {\"tug\": [{\"id\": \"valve\", \"effect\": \"vapour\", "
        "\"at\": [-90, -200, 80], \"facing\": [-1, 0, 0]}]}}";
    if (!in.is_object() || in.empty())
        return bad("The file must hold an object with 'lamps', 'parts', 'emitters', 'marks' or "
                   "'areas', or several of them, " +
                   form + ", or " + shine_form + ".");
    for (const auto& [key, value] : in.items()) {
        if (key != "lamps" && key != "parts" && key != "emitters" && key != "marks" &&
            key != "areas" && key != "same_as")
            return bad("The key '" + key +
                       "' is not known here. The file may give 'lamps', 'parts', 'emitters', "
                       "'marks', 'areas' and 'same_as', " +
                       form + ", or " + shine_form + ".");
        if (!value.is_object())
            return bad("'" + key + "' must hold an object with a key for each model, " +
                       (key == "lamps"      ? form
                        : key == "emitters" ? emitter_form
                                            : shine_form) +
                       ".");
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
            return bad(where + "A model is given an object with a key for each part, the name of "
                               "a material of the model, " +
                       shine_form + ".");
        for (const auto& [part, look] : parts.items()) {
            const auto of = where + "the part '" + part + "': ";
            if (auto read = read_part_look(look, part, file, of, out.parts[model][part]); !read)
                return std::unexpected(read.error());
        }
    }
    for (const auto& [model, look] : lamps_in.items()) {
        const auto where = "lamps: '" + model + "': ";
        if (!look.is_object() || look.size() != 1 || !look.contains("lights") ||
            !look["lights"].is_array())
            return bad(where + "A model is given an object with one key, 'lights', a list, " + form +
                       ".");
        if (look["lights"].size() > most_model_lights)
            return bad(where + "The model has " + std::to_string(look["lights"].size()) +
                       " lights. A model may have " + std::to_string(most_model_lights) +
                       " at most.");
        std::set<std::string> ids;
        auto& lights = out.lamps[model];
        for (const auto& entry : look["lights"]) {
            if (!entry.is_object() || !entry.contains("id") || !entry["id"].is_string() ||
                entry["id"].get<std::string>().empty())
                return bad(where + "Every light is an object with a name of its own as 'id', " +
                           form + ".");
            model_light light;
            light.id = entry["id"].get<std::string>();
            const auto of = where + "the light '" + light.id + "': ";
            if (!ids.insert(light.id).second)
                return bad(of + "Two lights of the model have this 'id'. Give each its own.");
            for (const auto& [key, value] : entry.items()) {
                const auto refused = [&](const std::string& accepted) {
                    return bad(of + "'" + key + "': The value " + core::json_told(value) +
                               " is not accepted. Give " + accepted + ".");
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
                        return refused("the light's place on the model as three numbers (right, "
                                       "ahead, up), for example [0, 530, 100]");
                } else if (key == "colour") {
                    if (!three(value, 0, 255, read))
                        return refused("red, green and blue from 0 to 255, for example "
                                       "[255, 236, 200]");
                    for (std::size_t k = 0; k < 3; ++k)
                        light.colour[k] = static_cast<std::uint8_t>(std::lround(read[k]));
                } else if (key == "reach") {
                    if (!number(1, 1e6, light.reach))
                        return refused("how far the light reaches, a number from 1 to 1000000, "
                                       "for example 400");
                } else if (key == "strength") {
                    float strength = 0;
                    if (!number(0, 200, strength))
                        return refused("a number from 0 to 200, in per cent of the usual "
                                       "strength, for example 100");
                    light.strength = static_cast<int>(std::lround(strength));
                } else if (key == "cone") {
                    if (!number(1, 90, light.cone))
                        return refused("the degrees to each side of 'facing' that the light "
                                       "shines, a number from 1 to 90, for example 40");
                } else if (key == "facing") {
                    if (!three(value, -1e6, 1e6, light.facing) ||
                        light.facing == std::array<float, 3>{})
                        return refused("the way the cone points as three numbers (right, ahead, "
                                       "up), not all zero, for example [0, 1, -0.2]");
                } else if (key == "halo") {
                    if (!number(0, 1000, light.halo))
                        return refused("the radius of the glowing bead at the light, a number "
                                       "from 0 to 1000 (0: none), for example 8");
                } else {
                    return bad(of + "The key '" + key +
                               "' is not known here. A light may give 'id', 'at', 'colour', "
                               "'reach', 'strength', 'cone', 'facing' and 'halo'.");
                }
            }
            if (!entry.contains("at") || !entry.contains("colour") || !entry.contains("reach"))
                return bad(of + "A light must give 'at', 'colour' and 'reach', " + form + ".");
            if (entry.contains("cone") != entry.contains("facing"))
                return bad(of + "'cone' and 'facing' go together: give both for a light that "
                                "shines one way, or neither for one that shines all round.");
            lights.push_back(std::move(light));
        }
    }
    const auto emitters_in = models_in("emitters");
    for (const auto& [model, list] : emitters_in.items()) {
        const auto where = "emitters: '" + model + "': ";
        if (!list.is_array())
            return bad(where + "A model is given a list of emitters, " + emitter_form + ".");
        if (list.size() > most_model_emitters)
            return bad(where + "The model has " + std::to_string(list.size()) +
                       " emitters. A model may have " + std::to_string(most_model_emitters) +
                       " at most.");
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
                return bad(where + "Every emitter is an object with a name of its own as 'id', " +
                           emitter_form + ".");
            const auto of = where + "the emitter '" + made.id + "': ";
            if (!ids.insert(made.id).second)
                return bad(of + "Two emitters of the model have this 'id'. Give each its own.");
            for (const auto& [key, value] : entry.items()) {
                const auto refused = [&](const std::string& accepted) {
                    return bad(of + "'" + key + "': The value " + core::json_told(value) +
                               " is not accepted. Give " + accepted + ".");
                };
                if (key == "id") {
                    continue;
                } else if (key == "effect") {
                    made.effect = name_of("effect");
                    if (made.effect.empty())
                        return refused("the name of a kind of particles in " +
                                       std::string(particles_path) + ", for example \"vapour\"");
                } else if (key == "at") {
                    if (!three(value, -1e6, 1e6, made.at))
                        return refused("the emitter's place on the model as three numbers (right, "
                                       "ahead, up), for example [-90, -200, 80]");
                } else if (key == "facing") {
                    if (!three(value, -1e6, 1e6, made.facing) ||
                        made.facing == std::array<float, 3>{})
                        return refused("the way the particles leave as three numbers (right, "
                                       "ahead, up), not all zero, for example [-1, 0, 0]");
                    // (Kept one long, however short or long it was given.)
                    const double length =
                        std::hypot(static_cast<double>(made.facing[0]), made.facing[1],
                                   made.facing[2]);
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
                        return refused("the size of the nozzle the particles leave from, in the "
                                       "model's units from 0.1 to 10000: the radius of a round "
                                       "one, for example 30, or for one with corners how far it "
                                       "reaches from its middle to each side and up and down, for "
                                       "example [7, 20]");
                    made.nozzle = {reach[0], two ? reach[1] : reach[0]};
                    made.square_nozzle = two;
                } else if (key == "drive") {
                    if (!value.is_boolean())
                        return refused("true for an emitter as strong as the ship's drive burns, "
                                       "or false");
                    made.drive = value.get<bool>();
                } else if (key == "from_damage") {
                    if (!value.is_number_unsigned() || value.get<unsigned long long>() > 100)
                        return refused("the hull's damage the emitter begins at, a whole number "
                                       "from 0 to 100 in per cent, for example 40");
                    made.from_damage = value.get<int>();
                } else {
                    return bad(of + "The key '" + key +
                               "' is not known here. An emitter may give 'id', 'effect', 'at', "
                               "'facing', 'nozzle', 'drive' and 'from_damage'.");
                }
            }
            if (made.effect.empty() || !entry.contains("at") || !entry.contains("facing"))
                return bad(of + "An emitter must give 'effect', 'at' and 'facing', " +
                           emitter_form + ".");
            if (made.drive && made.from_damage)
                return bad(of + "'drive' and 'from_damage' cannot both be given: an emitter "
                                "follows the drive or the hull's damage. Leave one of them out.");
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
    const std::string form =
        "for example {\"vapour\": {\"shape\": \"puff\", \"colours\": [[200, 210, 220]], "
        "\"size\": [4, 20], \"life\": 1.5, \"speed\": [200, 300], \"spread\": 12, "
        "\"rate\": 16}}";
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return bad("The file is not JSON" + core::json_fault_note(text));
    if (!in.is_object())
        return bad("The file must hold an object with a key for each kind of particles, " + form +
                   ".");
    particle_effects out;
    for (const auto& [name, entry] : in.items()) {
        const auto of = "'" + name + "': ";
        if (!entry.is_object())
            return bad(of + "A kind of particles is an object, " + form + ".");
        particle_effect made;
        for (const auto& [key, value] : entry.items()) {
            const auto refused = [&](const std::string& accepted) {
                return bad(of + "'" + key + "': The value " + core::json_told(value) +
                           " is not accepted. Give " + accepted + ".");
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
                    return refused("\"dot\" (a hard speck), \"streak\" (a line along its flight) "
                                   "or \"puff\" (a round cloud in three steps)");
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
                    return refused("a list of 1 to 6 colours, the first as the particle leaves and "
                                   "the last as it ends, each as red, green and blue from 0 to "
                                   "255, for example [[255, 220, 150], [255, 120, 50]]");
            } else if (key == "size") {
                if (!two(0.1, 1000, made.size))
                    return refused("two numbers from 0.1 to 1000, the particle's radius as it "
                                   "leaves and as it ends, for example [4, 20]");
            } else if (key == "length") {
                if (!within(value, 0, 10000, made.length))
                    return refused("how long a streak is, a number from 0 to 10000, for example "
                                   "40");
            } else if (key == "life") {
                if (!within(value, 0.05, 8, made.life))
                    return refused("the seconds a particle lasts, a number from 0.05 to 8, for "
                                   "example 1.5");
            } else if (key == "speed") {
                if (!two(0, 100000, made.speed) || made.speed[0] > made.speed[1])
                    return refused("two numbers from 0 to 100000, the least and the most units a "
                                   "second a particle leaves with, for example [200, 300]");
            } else if (key == "spread") {
                if (!within(value, 0, 180, made.spread))
                    return refused("the degrees to each side of the emitter's way that particles "
                                   "leave, a number from 0 to 180, for example 12");
            } else if (key == "rate") {
                if (!within(value, 0.1, 200, made.rate))
                    return refused("how many particles leave in a second, a number from 0.1 to "
                                   "200, for example 16");
            } else if (key == "gusts") {
                if (!within(value, 0.1, 20, made.gusts))
                    return refused("how many times a second the particles may start or stop, a "
                                   "number from 0.1 to 20, for example 4");
            } else if (key == "burst") {
                if (!value.is_number_unsigned() || value.get<unsigned long long>() < 1 ||
                    value.get<unsigned long long>() > most_of_an_emitter)
                    return refused("how many particles leave at once in a burst, a whole number "
                                   "from 1 to " +
                                   std::to_string(most_of_an_emitter) + ", for example 24");
                made.burst = value.get<int>();
            } else if (key == "strength") {
                if (!value.is_number_unsigned() || value.get<unsigned long long>() < 1 ||
                    value.get<unsigned long long>() > 100)
                    return refused("how much a particle covers what is behind it, a whole number "
                                   "from 1 to 100 in per cent, for example 60");
                made.strength = value.get<int>();
            } else if (key == "fade") {
                const auto part = [](const json& v) {
                    return v.is_number_unsigned() && v.get<unsigned long long>() <= 100;
                };
                if (!value.is_array() || value.size() != 2 || !part(value[0]) || !part(value[1]) ||
                    value[0].get<int>() + value[1].get<int>() > 100)
                    return refused("two whole numbers of per cent that come to 100 at most, the "
                                   "first part of a particle's life, over which it comes up, and "
                                   "the last, over which it thins out, for example [20, 50]");
                made.fade = {value[0].get<int>(), value[1].get<int>()};
            } else if (key == "fall") {
                if (!within(value, -10000, 10000, made.fall))
                    return refused("how much faster a particle falls each second in a room, in "
                                   "units a second, a number from -10000 to 10000 (below 0 it "
                                   "rises), for example 900 for a drip or -40 for steam");
            } else if (key == "drag") {
                if (!within(value, 0, 20, made.drag))
                    return refused("how quickly the air of a room slows a particle, a number from "
                                   "0 (not at all) to 20 (at once), for example 1.5");
            } else if (key == "sway") {
                if (!within(value, 0, 1000, made.sway))
                    return refused("how many units a particle wanders to each side in the air of "
                                   "a room, a number from 0 to 1000, for example 12");
            } else {
                return bad(of + "The key '" + key +
                           "' is not known here. A kind of particles may give 'shape', 'colours', "
                           "'size', 'length', 'life', 'speed', 'spread', 'rate', 'gusts', 'burst', "
                           "'strength' and 'fade', and for rooms 'fall', 'drag' and 'sway'.");
            }
        }
        for (const char* needed : {"shape", "colours", "size", "life"})
            if (!entry.contains(needed))
                return bad(of +
                           "A kind of particles must give 'shape', 'colours', 'size' and "
                           "'life', " +
                           form + ".");
        if (made.rate <= 0 && made.burst == 0)
            return bad(of + "A kind of particles must say how many there are: give 'rate' for an "
                            "emitter that runs steadily, for example 16, 'burst' for a burst, for "
                            "example 24, or both.");
        if (entry.contains("length") && made.form != particle_effect::shape::streak)
            return bad(of + "'length' is for a \"streak\" alone. Leave it out, or give \"shape\": "
                            "\"streak\".");
        if (made.rate * made.life > static_cast<float>(most_of_an_emitter))
            return bad(of + "The 'rate' times the 'life' comes to " +
                       std::to_string(std::lround(made.rate * made.life)) +
                       " particles at once. An emitter may have " +
                       std::to_string(most_of_an_emitter) +
                       " at most. Give a smaller 'rate' or a shorter 'life'.");
        out.emplace(name, std::move(made));
    }
    return out;
}

} // namespace starspeed::games::supply
