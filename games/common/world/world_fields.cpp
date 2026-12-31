#include "games/common/world/world_fields.h"

#include "games/common/world/embedded_world_fields.h"

#include <nlohmann/json.hpp>

#include <cstdio>
#include <map>

namespace starspeed::games::common {

namespace {

struct layout {
    unsigned first = 2, species_count = 0, rows = 0;
    std::map<unsigned, std::string> fields;
    std::map<unsigned, std::map<unsigned, std::string>> by_species; ///< fields a single species names for itself
    std::map<unsigned, std::string> renamed;                      ///< positions with a name of their own
    std::map<std::string, std::string> renamed_tally;             ///< "species.index" with a name of its own
};

/// Reads the parts of a layout document that name places: the records' own fields, the rows, and
/// what a game gives.
void read_into(layout& out, const nlohmann::json& doc) {
    if (const auto it = doc.find("species"); it != doc.end()) {
        const auto& section = *it;
        out.first = section.value("first", out.first);
        out.species_count = section.value("count", out.species_count);
        for (const auto whole = section.value("fields", nlohmann::json::object());
             const auto& [k, v] : whole.items())
            out.fields[static_cast<unsigned>(std::stoul(k))] = v.get<std::string>();
    }
    for (const auto whole = doc.value("by_species", nlohmann::json::object());
         const auto& [i, fields] : whole.items())
        for (const auto& [k, v] : fields.items())
            out.by_species[static_cast<unsigned>(std::stoul(i))]
                          [static_cast<unsigned>(std::stoul(k))] = v.get<std::string>();
    if (const auto it = doc.find("rows"); it != doc.end())
        out.rows = it->value("count", out.rows);
    for (const auto whole = doc.value("renamed", nlohmann::json::object());
         const auto& [k, v] : whole.items())
        out.renamed[static_cast<unsigned>(std::stoul(k))] = v.get<std::string>();
    for (const auto whole = doc.value("renamed_tally", nlohmann::json::object());
         const auto& [k, v] : whole.items())
        out.renamed_tally[k] = v.get<std::string>();
}

/// The layout in use: the build's own, then whatever a game has registered.
layout& the_layout() {
    static layout l = [] {
        layout out;
        const auto doc = nlohmann::json::parse(embedded_world_fields("layout"), nullptr, false);
        if (!doc.is_discarded())
            read_into(out, doc);
        return out;
    }();
    return l;
}

} // namespace

bool register_world_fields(std::string_view json_text) {
    const auto doc = nlohmann::json::parse(json_text, nullptr, false);
    if (!doc.is_object())
        return false;
    read_into(the_layout(), doc);
    return true;
}

void forget_registered_world_fields() {
    auto& l = the_layout();
    l.by_species.clear();
    l.renamed.clear();
    l.renamed_tally.clear();
}

std::vector<std::pair<unsigned, std::string>> record_field_names() {
    std::vector<std::pair<unsigned, std::string>> out;
    const auto doc = nlohmann::json::parse(embedded_world_fields("layout"), nullptr, false);
    if (!doc.is_object())
        return out;
    layout own;
    read_into(own, doc);
    for (const auto& [offset, name] : own.fields)
        out.emplace_back(offset, name);
    return out;
}

std::string state_field(unsigned position) {
    const auto& l = the_layout();
    if (const auto it = l.renamed.find(position); it != l.renamed.end())
        return it->second;
    if (position < l.species_count * record_size) {
        const unsigned species = l.first + position / record_size, offset = position % record_size;
        std::string field;
        const auto own = l.by_species.find(species);
        if (own != l.by_species.end() && own->second.contains(offset)) {
            field = own->second.at(offset);
        } else if (const auto f = l.fields.find(offset); f != l.fields.end()) {
            field = f->second;
        } else {
            char text[8];
            std::snprintf(text, sizeof text, "f%02x", offset);
            field = text;
        }
        return "species." + std::to_string(species) + "." + field;
    }
    if (position >= rows_start && position < rows_start + l.rows * row_size) {
        const unsigned at = position - rows_start;
        return "row." + std::to_string(at / row_size) + "." + std::to_string(at % row_size);
    }
    return "state." + std::to_string(position);
}

std::string tally_field(int species, unsigned index) {
    const auto& l = the_layout();
    species += static_cast<int>(index / row_size);
    index %= row_size;
    const auto key = std::to_string(species) + "." + std::to_string(index);
    if (const auto it = l.renamed_tally.find(key); it != l.renamed_tally.end())
        return it->second;
    return "tally." + key;
}

} // namespace starspeed::games::common
