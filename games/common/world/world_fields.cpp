#include "games/common/world/world_fields.h"

#include "games/common/world/embedded_world_fields.h"

#include <nlohmann/json.hpp>

#include <cstdio>
#include <map>

namespace starspeed::games::common {

namespace {

struct layout {
    unsigned first = 2, races = 0, rows = 0;
    std::map<unsigned, std::string> fields;
    std::map<unsigned, std::map<unsigned, std::string>> by_race; ///< fields a single race names for itself
    std::map<unsigned, std::string> renamed;                      ///< positions with a name of their own
    std::map<std::string, std::string> renamed_tally;             ///< "race.index" with a name of its own
};

const layout& the_layout() {
    static const layout l = [] {
        layout out;
        const auto doc = nlohmann::json::parse(embedded_world_fields("layout"), nullptr, false);
        if (doc.is_discarded())
            return out;
        const auto races = doc.value("races", nlohmann::json::object());
        out.first = races.value("first", 2u);
        out.races = races.value("count", 0u);
        for (const auto& [k, v] : races.value("fields", nlohmann::json::object()).items())
            out.fields[static_cast<unsigned>(std::stoul(k))] = v.get<std::string>();
        for (const auto& [i, fields] : races.value("by_race", nlohmann::json::object()).items())
            for (const auto& [k, v] : fields.items())
                out.by_race[static_cast<unsigned>(std::stoul(i))][static_cast<unsigned>(std::stoul(k))] = v.get<std::string>();
        out.rows = doc.value("rows", nlohmann::json::object()).value("count", 0u);
        for (const auto& [k, v] : doc.value("renamed", nlohmann::json::object()).items())
            out.renamed[static_cast<unsigned>(std::stoul(k))] = v.get<std::string>();
        for (const auto& [k, v] : doc.value("renamed_tally", nlohmann::json::object()).items())
            out.renamed_tally[k] = v.get<std::string>();
        return out;
    }();
    return l;
}

} // namespace

std::string state_field(unsigned position) {
    const auto& l = the_layout();
    if (const auto it = l.renamed.find(position); it != l.renamed.end())
        return it->second;
    if (position < l.races * record_size) {
        const unsigned race = l.first + position / record_size, offset = position % record_size;
        std::string field;
        const auto own = l.by_race.find(race);
        if (own != l.by_race.end() && own->second.contains(offset)) {
            field = own->second.at(offset);
        } else if (const auto f = l.fields.find(offset); f != l.fields.end()) {
            field = f->second;
        } else {
            char text[8];
            std::snprintf(text, sizeof text, "f%02x", offset);
            field = text;
        }
        return "race." + std::to_string(race) + "." + field;
    }
    if (position >= rows_start && position < rows_start + l.rows * row_size) {
        const unsigned at = position - rows_start;
        return "row." + std::to_string(at / row_size) + "." + std::to_string(at % row_size);
    }
    return "state." + std::to_string(position);
}

std::string tally_field(int race, unsigned index) {
    const auto& l = the_layout();
    race += static_cast<int>(index / row_size);
    index %= row_size;
    const auto key = std::to_string(race) + "." + std::to_string(index);
    if (const auto it = l.renamed_tally.find(key); it != l.renamed_tally.end())
        return it->second;
    return "tally." + key;
}

} // namespace starspeed::games::common
