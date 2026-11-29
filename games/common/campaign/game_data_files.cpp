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

int whole(const json& value, const std::string& field, int least, int most);
void fields_of(const json& object, const char* what, std::initializer_list<const char*> required,
               std::initializer_list<const char*> optional = {});
int cluster_key(const std::string& key);

/// The names a field may take, each with what it stands for.
template <class T, std::size_t N>
T one_of(const json& value, const std::string& field, const std::pair<const char*, T> (&names)[N]) {
    std::string all;
    for (const auto& [name, meant] : names) {
        if (value.is_string() && value.get<std::string>() == name)
            return meant;
        all += (all.empty() ? "" : ", ") + std::string(name);
    }
    throw std::runtime_error("\"" + field + "\" must be one of " + all);
}

attack_rule read_attack_rule(const json& entry) {
    using kind = attack_rule::kind;
    using compare = attack_rule::compare;
    if (!entry.is_object() || !entry.contains("what"))
        throw std::runtime_error("an attack rule needs \"what\"");
    static constexpr std::pair<const char*, kind> kinds[] = {
        {"always", kind::always}, {"never", kind::never}, {"chance", kind::chance}, {"standing", kind::standing}};
    static constexpr std::pair<const char*, compare> tests[] = {{"at_least", compare::at_least},
                                                               {"above", compare::above},
                                                               {"equals", compare::equals},
                                                               {"not_equals", compare::not_equals}};
    attack_rule rule;
    rule.what = one_of(entry.at("what"), "what", kinds);
    if (rule.what == kind::standing)
        fields_of(entry, "a rule of standing", {"what", "value"}, {"offset", "test", "chance"});
    else if (rule.what == kind::chance)
        fields_of(entry, "a rule of chance", {"what", "chance"});
    else
        fields_of(entry, "a rule that is always or never", {"what"});
    if (entry.contains("offset"))
        rule.offset = static_cast<unsigned>(whole(entry.at("offset"), "offset", 0, static_cast<int>(record_size) - 1));
    if (entry.contains("test"))
        rule.test = one_of(entry.at("test"), "test", tests);
    if (entry.contains("value"))
        rule.value = whole(entry.at("value"), "value", -128, 127);
    if (entry.contains("chance")) {
        const auto& chance = entry.at("chance");
        fields_of(chance, "\"chance\"", {"mask", "accept"});
        rule.chance.mask = whole(chance.at("mask"), "mask", 0, 0x7fff);
        if (!chance.at("accept").is_array())
            throw std::runtime_error("\"accept\" must be a list");
        for (const auto& left : chance.at("accept"))
            rule.chance.accept.push_back(whole(left, "accept", 0, rule.chance.mask));
    }
    return rule;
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
        else if (key == "never_met_on_journeys")
            s.never_met_on_journeys = value.get<bool>();
        else if (key == "attacks") {
            if (!value.is_object())
                throw std::runtime_error("\"attacks\" must be an object");
            for (const auto& [cluster, rule] : value.items())
                s.attacks[cluster_key(cluster)] = read_attack_rule(rule);
        }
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
        else if (key == "unlisted_attacks")
            c.unlisted_attacks = read_attack_rule(value);
        else
            throw std::runtime_error("the field \"" + key + "\" of a cluster is not read");
    }
    if (c.number < 1)
        throw std::runtime_error("a cluster needs a \"number\" from 1");
    return c;
}

int whole(const json& value, const std::string& field, int least, int most) {
    if (!value.is_number_integer() || value.get<std::int64_t>() < least || value.get<std::int64_t>() > most)
        throw std::runtime_error("\"" + field + "\" must be a whole number from " + std::to_string(least) + " to " +
                                 std::to_string(most));
    return value.get<int>();
}

/// The object's fields, each of which must be one of `required` or `optional`, with every `required` one there.
void fields_of(const json& object, const char* what, std::initializer_list<const char*> required,
               std::initializer_list<const char*> optional) {
    if (!object.is_object())
        throw std::runtime_error(std::string(what) + " must be an object");
    for (const char* name : required)
        if (!object.contains(name))
            throw std::runtime_error(std::string(what) + " needs \"" + name + "\"");
    for (const auto& [key, value] : object.items())
        if (std::find(required.begin(), required.end(), key) == required.end() &&
            std::find(optional.begin(), optional.end(), key) == optional.end())
            throw std::runtime_error("the field \"" + key + "\" of " + what + " is not read");
}

/// A cluster's number as a key of an object.
int cluster_key(const std::string& key) {
    if (key.empty() || key.size() > 4 || key.front() == '0' || key.find_first_not_of("0123456789") != std::string::npos)
        throw std::runtime_error("\"" + key + "\" is not a cluster's number");
    return std::stoi(key);
}

encounter_table read_encounters(const json& entry) {
    constexpr int most = 0x7fff; // (the numbers drawn are of 15 bits)
    fields_of(entry, "a cluster's encounters", {"meet_one_in", "pick_modulus", "ranges", "near_from", "near_radius"},
              {"default_species"});
    encounter_table t;
    t.meet_one_in = whole(entry.at("meet_one_in"), "meet_one_in", 1, most);
    t.pick_modulus = whole(entry.at("pick_modulus"), "pick_modulus", 1, most);
    t.near_from = whole(entry.at("near_from"), "near_from", 0, most);
    t.near_radius = whole(entry.at("near_radius"), "near_radius", 0, most);
    if (!entry.at("ranges").is_array())
        throw std::runtime_error("\"ranges\" must be a list");
    for (const auto& r : entry.at("ranges")) {
        fields_of(r, "a range", {"low", "high", "species"});
        t.ranges.push_back({whole(r.at("low"), "low", 0, most), whole(r.at("high"), "high", 1, most),
                            whole(r.at("species"), "species", hooks::player_species + 1, last_record_species)});
    }
    if (entry.contains("default_species")) {
        const auto& d = entry.at("default_species");
        fields_of(d, "\"default_species\"", {"from", "species"});
        t.default_species = {whole(d.at("from"), "from", 0, most),
                             whole(d.at("species"), "species", hooks::player_species + 1, last_record_species)};
    }
    return t;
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
        else if (file == "encounters.json") {
            fields_of(parsed, "the file", {"clusters"});
            if (!parsed.at("clusters").is_object())
                throw std::runtime_error("\"clusters\" must be an object");
            for (const auto& [key, value] : parsed.at("clusters").items())
                changed.encounters[cluster_key(key)] = read_encounters(value);
        } else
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
    for (const std::string_view file : shipped_game_data_files)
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
    for (const auto& [cluster, table] : data.encounters) {
        std::vector<int> met;
        for (const auto& r : table.ranges)
            met.push_back(r.species);
        if (table.default_species)
            met.push_back(table.default_species->species);
        for (const int species : met)
            if (!data.traits(species))
                return core::fail(core::errc::invalid,
                                  "the encounters of cluster " + std::to_string(cluster) + " name species " +
                                      std::to_string(species) + ", which the game does not have");
    }
    return {};
}

} // namespace starspeed::games::common
