// Reads a pack's lighting (see the header).
#include "games/wide/supply/lighting_json.h"

#include "core/json_fault.h"

#include <array>
#include <nlohmann/json.hpp>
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

} // namespace starspeed::games::supply
