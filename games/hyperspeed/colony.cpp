#include "games/hyperspeed/colony.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <vector>

namespace starspeed::games::hyperspeed {
namespace {

using variables = std::map<std::string, std::int64_t>;

constexpr const char* metal = "hs_metal";
constexpr const char* organics = "hs_organics";
constexpr const char* radioactives = "hs_radioactives";
constexpr const char* water = "hs_water";

struct need {
    const char* stock; ///< the variable of what is handed over
    int amount;
    bool part; ///< a spare part rather than a resource
};

// In the order the installation's text lists them.
const std::array<std::vector<need>, 5>& installations() {
    static const std::array<std::vector<need>, 5> all{{
        {{metal, 2, false}, {water, 1, false}, {radioactives, 1, false}, {"hs_spare.4.2", 4, true}},
        {{organics, 7, false}, {water, 6, false}, {metal, 1, false}},
        {{radioactives, 4, false},
         {metal, 3, false},
         {"hs_spare.2.6", 4, true},
         {"hs_spare.3.5", 2, true}},
        {{radioactives, 2, false}, {metal, 1, false}, {"hs_spare.3.7", 1, true}},
        {{radioactives, 2, false}, {organics, 2, false}, {water, 2, false}, {metal, 2, false}},
    }};
    return all;
}

// The variables of the Humans' record that say an installation is finished.
std::array<std::string, 5> finished_names(const common::species_vars& of) {
    return {of("human", "f0d"), of("human", "f0e"), of("human", "f0f"), of("human", "f10"),
            of("human", "task_0")};
}

std::string given_name(int installation, std::size_t slot) {
    return "colony." + std::to_string(installation) + ".given." + std::to_string(slot);
}

std::int64_t read(const variables& v, const std::string& name) {
    const auto at = v.find(name);
    return at == v.end() ? 0 : at->second;
}

void update_finished(variables& v, const common::species_vars& of) {
    const auto finished = finished_names(of);
    for (int p = 0; p < 5; ++p) {
        const auto& needs = installations()[static_cast<std::size_t>(p)];
        bool done = true;
        for (std::size_t k = 0; k < needs.size(); ++k)
            done = done && read(v, given_name(p, k)) == needs[k].amount;
        v[finished[static_cast<std::size_t>(p)]] = done;
    }
}

void give(variables& v, int p, bool parts, const common::species_vars& of) {
    const auto& needs = installations()[static_cast<std::size_t>(p)];
    for (std::size_t k = 0; k < needs.size(); ++k) {
        if (needs[k].part != parts)
            continue;
        const auto given = read(v, given_name(p, k));
        const auto held = read(v, needs[k].stock);
        const auto lacking = needs[k].amount - given;
        if (held == 0 || lacking == 0)
            continue;
        const auto handed = std::min(lacking, held);
        v[needs[k].stock] = held - handed;
        v[given_name(p, k)] = given + handed;
    }
    update_finished(v, of);
}

// A talk begins: the call is counted, and the finished installations do what they do for the ship.
void visit(variables& v, const common::species_vars& of) {
    const auto finished = finished_names(of);
    ++v[of("human", "contacts")];
    bool all = true;
    for (const auto& name : finished)
        all = all && read(v, name) != 0;
    if (!all && read(v, of("human", "task_1")) == 0)
        return; // (the first call: the talk starts the count of finished installations afresh)
    if (read(v, finished[0]) != 0) { // the refuelling dock: a full tank (kept as two bytes)
        v["hs_fuel"] = 500 & 0xff;
        v["hs_fuel_high"] = 500 >> 8;
    }
    if (read(v, finished[2]) != 0) // the defence base
        v["hs_missile_chassis"] = 10;
    if (read(v, finished[4]) !=
        0) { // the automated factory: mining pods, and data casings for the days away
        v["hs_mining_colonies"] = 3;
        const auto away = static_cast<std::int16_t>(read(v, "time.since_home"));
        v["hs_spare.1.9"] += std::min(away / 50, 15);
        v["time.since_home"] = 0;
    }
}

} // namespace

bool colony_action(std::string_view action, std::map<std::string, std::int64_t>& v,
                   const common::species_vars& of) {
    const auto colon = action.find(':');
    const auto name = action.substr(0, colon);
    const auto arg =
        colon == std::string_view::npos ? std::string_view() : action.substr(colon + 1);
    int p = -1;
    std::from_chars(arg.data(), arg.data() + arg.size(), p);
    const bool has_installation = p >= 0 && p < 5;
    if (name == "visit") {
        visit(v, of);
        return true;
    }
    if (name == "check") {
        update_finished(v, of);
        return true;
    }
    if (name == "offer" && has_installation) {
        const auto& needs = installations()[static_cast<std::size_t>(p)];
        bool resources = false, parts = false;
        for (std::size_t k = 0; k < needs.size(); ++k)
            if (read(v, needs[k].stock) != 0 && read(v, given_name(p, k)) != needs[k].amount)
                (needs[k].part ? parts : resources) = true;
        v["colony.give_resources"] = resources;
        v["colony.give_parts"] = parts;
        return true;
    }
    if (name == "figures" && has_installation) {
        const auto& needs = installations()[static_cast<std::size_t>(p)];
        for (std::size_t k = 0; k < 4; ++k)
            v["colony.figure." + std::to_string(k)] =
                k < needs.size() ? needs[k].amount - read(v, given_name(p, k)) : 0;
        return true;
    }
    if ((name == "resources" || name == "parts") && has_installation) {
        give(v, p, name == "parts", of);
        return true;
    }
    if (name == "delivered" || name == "recover") {
        constexpr std::array<const char*, 4> kinds{metal, organics, radioactives, water};
        constexpr std::array<std::string_view, 4> words{"metal", "organics", "radioactives",
                                                        "water"};
        for (std::size_t kind = 0; kind < kinds.size(); ++kind) {
            const bool taken = name == "recover" && arg == words[kind];
            std::int64_t sum = 0;
            for (int i = 0; i < 5; ++i) {
                const auto& needs = installations()[static_cast<std::size_t>(i)];
                for (std::size_t k = 0; k < needs.size(); ++k) {
                    if (std::string_view(needs[k].stock) != kinds[kind])
                        continue;
                    sum += read(v, given_name(i, k));
                    if (taken)
                        v[given_name(i, k)] = 0;
                }
            }
            if (name == "delivered")
                v["colony.figure." + std::to_string(kind)] = sum;
            else if (taken)
                v[kinds[kind]] += sum;
        }
        if (name == "recover")
            update_finished(v, of);
        return true;
    }
    return false;
}

} // namespace starspeed::games::hyperspeed
