#include "games/common/campaign/game_data_files.h"

#include "games/common/world/world_fields.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

namespace starspeed::games::common {

namespace {

using json = nlohmann::json;

std::string name_of(const json& value, const std::string& field) {
    const auto name = value.get<std::string>();
    if (name.empty() || name.front() < 'a' || name.front() > 'z' ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos)
        throw std::runtime_error("\"" + field + "\" must be a name of small letters, digits and underscores");
    return name;
}

hooks::species_traits read_species(const json& entry) {
    hooks::species_traits s;
    for (const auto& [key, value] : entry.items()) {
        if (key == "number")
            s.number = value.get<int>();
        else if (key == "name")
            s.name = name_of(value, key);
        else if (key == "clusters")
            s.clusters = value.get<std::vector<int>>();
        else if (key == "fight")
            s.fight = name_of(value, key);
        else if (key == "stats")
            s.stats = name_of(value, key);
        else if (key == "spared_base")
            s.spared_base = name_of(value, key);
        else if (key == "aftermath")
            s.aftermath = name_of(value, key);
        else if (key == "talk_insert")
            s.talk_insert = name_of(value, key);
        else if (key == "contact_count")
            s.contact_count = name_of(value, key);
        else if (key == "stock")
            s.stock = name_of(value, key);
        else
            throw std::runtime_error("the field \"" + key + "\" of a species is not read");
    }
    if (!hooks::is_alien(s.number) || s.name.empty())
        throw std::runtime_error("a species needs a \"number\" from 2 and a \"name\"");
    if (s.number > last_record_species) // (the world's variables hold no record for it)
        throw std::runtime_error("no species can have a number past " + std::to_string(last_record_species));
    return s;
}

hooks::cluster_data read_cluster(const json& entry) {
    hooks::cluster_data c;
    c.number = 0;
    for (const auto& [key, value] : entry.items()) {
        if (key == "number")
            c.number = value.get<int>();
        else
            throw std::runtime_error("the field \"" + key + "\" of a cluster is not read");
    }
    if (c.number < 1)
        throw std::runtime_error("a cluster needs a \"number\" from 1");
    return c;
}

/// Puts each entry of the file's list into `into`, in place of one with its number, and keeps them in order.
template <class T, class Read>
void merge(std::vector<T>& into, const json& file, const char* list, Read read) {
    if (!file.is_object() || file.size() != 1 || !file.contains(list) || !file.at(list).is_array())
        throw std::runtime_error(std::string("the file must hold one list, \"") + list + "\"");
    for (const auto& entry : file.at(list)) {
        T item = read(entry);
        const auto at = std::lower_bound(into.begin(), into.end(), item.number,
                                         [](const T& t, int number) { return t.number < number; });
        if (at != into.end() && at->number == item.number)
            *at = std::move(item);
        else
            into.insert(at, std::move(item));
    }
}

} // namespace

core::result<void> add_game_data(hooks::game_data& data, std::string_view file, std::string_view json_text) {
    try {
        hooks::game_data changed = data;
        const json parsed = json::parse(json_text);
        if (file == "species.json")
            merge(changed.species_list, parsed, "species", read_species);
        else if (file == "clusters.json")
            merge(changed.clusters, parsed, "clusters", read_cluster);
        else
            return core::fail(core::errc::invalid, std::string(file) + " is not a data file");
        data = std::move(changed);
    } catch (const std::exception& e) {
        return core::fail(core::errc::invalid, std::string(file) + ": " + e.what());
    }
    return {};
}

std::string_view shipped_game_data_file(std::string_view module_id, std::string_view file) {
    return embedded_game_data(std::string(module_id) + "/" + std::string(file));
}

core::result<hooks::game_data> shipped_game_data(std::string_view module_id) {
    hooks::game_data data;
    for (const std::string_view file : {"species.json", "clusters.json"})
        if (auto added = add_game_data(data, file, shipped_game_data_file(module_id, file)); !added)
            return std::unexpected(added.error());
    return data;
}

core::result<void> check_game_data(const hooks::game_data& data, const combat::species_makers& makers,
                                   const combat::stats_book& stats) {
    for (const auto& s : data.species_list) {
        const auto unknown = [&](const char* what, const std::string& name) {
            return core::fail(core::errc::invalid,
                              "species '" + s.name + "': there is no " + what + " '" + name + "'");
        };
        if (!s.fight.empty() && !makers.has(s.fight) && !combat::species_makers::is_built_from_files(s.fight))
            return unknown("species maker", s.fight);
        if (!s.stats.empty() && !stats.has(s.stats))
            return unknown("entry in the ships' stats", s.stats);
        for (const auto* handler : {&s.spared_base, &s.aftermath, &s.talk_insert, &s.contact_count, &s.stock})
            if (!handler->empty())
                return unknown("handler", *handler);
    }
    return {};
}

} // namespace starspeed::games::common
