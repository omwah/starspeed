// Reads a pack's lighting (see the header).
#include "games/wide/supply/lighting_json.h"

#include "core/json_fault.h"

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
    const std::array<std::pair<std::string_view, int*>, 6> strengths{
        {{"sun", &out.sun},
         {"shade", &out.shade},
         {"lamps", &out.lamps},
         {"shine", &out.shine},
         {"particles", &out.particles},
         {"shadow_edge", &out.shadow_edge}}};
    for (const auto& [key, value] : in.items()) {
        if (key == "own_light") {
            const std::string names = "Give a list of models, each as <set>:<mesh>, for example "
                                      "{\"own_light\": [\"ships:far_world\"]}.";
            if (!value.is_array())
                return bad("'own_light': The value " + value.dump() + " is not accepted. " + names);
            for (const auto& name : value) {
                const auto* const text_of = name.get_ptr<const std::string*>();
                const auto colon = text_of ? text_of->find(':') : std::string::npos;
                if (colon == std::string::npos || colon == 0 || colon + 1 == text_of->size())
                    return bad("'own_light': The model " + name.dump() + " is not accepted. " +
                               names);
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
                return bad("'sun_from': The value " + value.dump() +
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
                       "'particles', 'shadow_edge', 'own_light' and 'sun_from', " +
                       form + ".");
        // (A negative number is not an unsigned one, so it is refused here too.)
        if (!value.is_number_unsigned() || value.get<unsigned long long>() > 200)
            return bad("'" + key + "': The value " + value.dump() +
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
    if (!in.is_object() || in.empty())
        return bad("The file must hold an object with 'lamps', 'parts' or both, " + form +
                   ", or " + shine_form + ".");
    for (const auto& [key, value] : in.items()) {
        if (key != "lamps" && key != "parts")
            return bad("The key '" + key +
                       "' is not known here. The file may give 'lamps' and 'parts', " + form +
                       ", or " + shine_form + ".");
        if (!value.is_object())
            return bad("'" + key + "' must hold an object with a key for each model, " +
                       (key == "lamps" ? form : shine_form) + ".");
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
            if (!look.is_object() || look.size() != 1 || !look.contains("shine"))
                return bad(of + "A part is given an object with one key, 'shine', " + shine_form +
                           ".");
            const auto& shine = look["shine"];
            if (!shine.is_number_unsigned() || shine.get<unsigned long long>() > 100)
                return bad(of + "'shine': The value " + shine.dump() +
                           " is not accepted. Give a whole number from 0 (dull) to 100, for "
                           "example 40.");
            out.parts[model][part].shine = shine.get<int>();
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
                    return bad(of + "'" + key + "': The value " + value.dump() +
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
    return out;
}

} // namespace starspeed::games::supply
