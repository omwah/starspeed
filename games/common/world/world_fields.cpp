#include "games/common/world/world_fields.h"

#include "games/common/world/embedded_world_fields.h"

#include <nlohmann/json.hpp>

#include <cctype>
#include <cstdio>
#include <map>
#include <vector>

namespace starspeed::games::common {

namespace {

struct region {
    std::string prefix;
    unsigned base = 0, stride = 1, first = 0, count = 0;
    std::map<unsigned, std::string> fields;
    std::map<unsigned, std::map<unsigned, std::string>> by_index; ///< fields a single index (a race) names for itself
    bool array = false; ///< one byte (or word) per index: the name is `prefix.index`
};

struct layout {
    std::vector<region> regions;
    std::map<std::string, unsigned> names;
    std::map<unsigned, std::string> by_address;
};

const layout& the_layout() {
    static const layout l = [] {
        layout out;
        const auto doc = nlohmann::json::parse(embedded_world_fields("layout"), nullptr, false);
        if (doc.is_discarded())
            return out;
        for (const auto& r : doc.value("regions", nlohmann::json::array())) {
            region g;
            g.prefix = r.value("prefix", "");
            g.base = r.value("base", 0u);
            g.stride = r.value("stride", 1u);
            g.first = r.value("first", 0u);
            g.count = r.value("count", 0u);
            g.array = r.value("array", false);
            for (const auto& [k, v] : r.value("fields", nlohmann::json::object()).items())
                g.fields[static_cast<unsigned>(std::stoul(k))] = v.get<std::string>();
            for (const auto& [i, fields] : r.value("by_index", nlohmann::json::object()).items())
                for (const auto& [k, v] : fields.items())
                    g.by_index[static_cast<unsigned>(std::stoul(i))][static_cast<unsigned>(std::stoul(k))] = v.get<std::string>();
            out.regions.push_back(std::move(g));
        }
        for (const auto& [k, v] : doc.value("names", nlohmann::json::object()).items()) {
            out.names[k] = v.get<unsigned>();
            out.by_address[v.get<unsigned>()] = k;
        }
        return out;
    }();
    return l;
}

std::string hex(unsigned v) {
    char text[16];
    std::snprintf(text, sizeof text, "%x", v);
    return text;
}

} // namespace

std::string variable_name(unsigned address) {
    const auto& l = the_layout();
    if (const auto it = l.by_address.find(address); it != l.by_address.end())
        return it->second;
    for (const auto& r : l.regions) {
        if (address < r.base || address >= r.base + r.stride * r.count)
            continue;
        const unsigned index = (address - r.base) / r.stride, offset = (address - r.base) % r.stride;
        if (r.array)
            return r.prefix + "." + std::to_string(r.first + index);
        std::string field;
        const auto own = r.by_index.find(r.first + index);
        if (own != r.by_index.end() && own->second.contains(offset)) {
            field = own->second.at(offset);
        } else if (const auto f = r.fields.find(offset); f != r.fields.end()) {
            field = f->second;
        } else if (r.fields.empty()) {
            field = std::to_string(offset);
        } else {
            char text[8];
            std::snprintf(text, sizeof text, "f%02x", offset);
            field = text;
        }
        return r.prefix + "." + std::to_string(r.first + index) + "." + field;
    }
    return "mem." + hex(address);
}

std::optional<unsigned> variable_address(std::string_view name) {
    const auto& l = the_layout();
    if (const auto it = l.names.find(std::string(name)); it != l.names.end())
        return it->second;
    const auto parse_hex = [](std::string_view s) -> std::optional<unsigned> {
        if (s.empty() || s.size() > 8)
            return std::nullopt;
        unsigned v = 0;
        for (const char c : s) {
            if (!std::isxdigit(static_cast<unsigned char>(c)))
                return std::nullopt;
            v = v * 16 + static_cast<unsigned>(std::isdigit(static_cast<unsigned char>(c)) ? c - '0' : (std::tolower(c) - 'a' + 10));
        }
        return v;
    };
    for (const std::string_view legacy : {"raw.", "mem."})
        if (name.starts_with(legacy))
            return parse_hex(name.substr(legacy.size()));
    for (const auto& r : l.regions) {
        if (!name.starts_with(r.prefix + "."))
            continue;
        const auto rest = name.substr(r.prefix.size() + 1);
        if (r.array) {
            try {
                const unsigned index = static_cast<unsigned>(std::stoul(std::string(rest)));
                if (index >= r.first && index < r.first + r.count)
                    return r.base + (index - r.first);
            } catch (...) {}
            continue;
        }
        const auto dot = rest.find('.');
        if (dot == std::string_view::npos)
            continue;
        unsigned index = 0;
        try {
            index = static_cast<unsigned>(std::stoul(std::string(rest.substr(0, dot))));
        } catch (...) {
            continue;
        }
        if (index < r.first || index >= r.first + r.count)
            continue;
        const auto field = std::string(rest.substr(dot + 1));
        unsigned offset = 0;
        bool found = false;
        if (const auto own = r.by_index.find(index); own != r.by_index.end())
            for (const auto& [o, f] : own->second)
                if (f == field)
                    offset = o, found = true;
        for (const auto& [o, f] : r.fields)
            if (!found && f == field)
                offset = o, found = true;
        if (!found) {
            if (r.fields.empty()) {
                try { offset = static_cast<unsigned>(std::stoul(field)); found = true; } catch (...) {}
            } else if (field.size() == 3 && field[0] == 'f') {
                if (const auto o = parse_hex(field.substr(1)))
                    offset = *o, found = true;
            }
        }
        if (found && offset < r.stride)
            return r.base + (index - r.first) * r.stride + offset;
    }
    return std::nullopt;
}

namespace {
unsigned region_address(const std::string& prefix, int index, unsigned offset) {
    for (const auto& r : the_layout().regions)
        if (r.prefix == prefix)
            return r.base + static_cast<unsigned>(index - static_cast<int>(r.first)) * r.stride + offset;
    return 0;
}
} // namespace

unsigned record_address(int race, unsigned offset) { return region_address("race", race, offset); }
unsigned tally_address(int race, unsigned index) { return region_address("tally", race, index); }

std::string race_field(int race, unsigned offset) {
    const auto& l = the_layout();
    for (const auto& r : l.regions)
        if (r.prefix == "race")
            return variable_name(r.base + static_cast<unsigned>(race - static_cast<int>(r.first)) * r.stride + offset);
    return "var.1";
}

} // namespace starspeed::games::common
