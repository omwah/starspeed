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
        int* to = nullptr;
        for (const auto& [name, at] : strengths)
            if (name == key)
                to = at;
        if (!to)
            return bad("The key '" + key +
                       "' is not known here. The file may give 'sun', 'shade', 'lamps', 'shine', "
                       "'particles' and 'shadow_edge', " +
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
