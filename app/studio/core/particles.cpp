#include "studio/core/particles.h"

#include "games/wide/room/room_set.h"
#include "games/wide/supply/lighting_json.h"
#include "studio/core/looks.h"
#include "studio/core/resources.h"

#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace starspeed::studio {

namespace {

void once(std::vector<std::string>& in, const std::string& name) {
    if (std::ranges::find(in, name) == in.end())
        in.push_back(name);
}

} // namespace

core::result<games::supply::particle_effects> particles_of(const project& pack) {
    if (const auto ok = pack.spelled_so(particles_file); !ok)
        return std::unexpected(ok.error());
    const auto text = pack.read(particles_file);
    if (!text)
        return std::unexpected(text.error());
    if (!*text)
        return games::supply::particle_effects{};
    return games::supply::read_particles_json(**text, particles_file);
}

core::result<std::map<std::string, particle_users>> users_of_particles(const project& pack) {
    std::map<std::string, particle_users> out;
    const auto looks = looks_of(pack);
    if (!looks)
        return std::unexpected(looks.error());
    for (const auto& [model, emitters] : looks->emitters)
        for (const auto& one : emitters)
            once(out[one.effect].models, model);
    // (What the blows and blasts of a fight let off. A file of a wrong form is told of where the
    // pack is read.)
    if (const auto text = pack.read(fight_effects_file); text && *text) {
        const auto names = [&](const nlohmann::json& look) {
            if (look.is_object() && look.contains("particles") && look["particles"].is_array())
                for (const auto& name : look["particles"])
                    if (name.is_string())
                        once(out[name.get<std::string>()].scripts, fight_effects_file);
        };
        // (Where the game reads them, and no deeper: a file may be nested as deep as it likes.)
        const auto effects = nlohmann::json::parse(**text, nullptr, false);
        for (const char* side : {"dealt", "taken"})
            if (effects.is_object() && effects.contains(side) && effects[side].is_object())
                for (const auto& by_result : effects[side])
                    if (by_result.is_object())
                        for (const auto& look : by_result)
                            names(look);
        if (effects.is_object() && effects.contains("destroyed") && effects["destroyed"].is_array())
            for (const auto& look : effects["destroyed"])
                names(look);
    }
    constexpr std::string_view folder = "rooms/", ending = ".json";
    for (const auto& path : pack.files()) {
        const bool room = path.starts_with(folder) && path.ends_with(ending);
        if (!room && !path.ends_with(".lua"))
            continue;
        const auto text = pack.read(path);
        if (!text || !*text)
            continue;
        if (!room) {
            for (const auto& name : bursts_in(**text))
                once(out[name].scripts, path);
        } else if (const auto set = games::room::read_set(**text, path)) {
            for (const auto& one : set->emitters)
                once(out[one.effect].rooms,
                     path.substr(folder.size(), path.size() - folder.size() - ending.size()));
        }
    }
    return out;
}

std::string first_steady(const games::supply::particle_effects& kinds, bool in_air) {
    std::string any;
    for (const auto& [name, kind] : kinds) {
        if (kind.rate <= 0)
            continue;
        if (kind.in_air() == in_air)
            return name;
        if (any.empty())
            any = name;
    }
    return any;
}

double most_rate(float life) {
    constexpr auto most = games::supply::most_of_an_emitter;
    const double end = std::min(200.0, most / static_cast<double>(life));
    // (In whole steps to the unit, so that 66.6 is written as 66.6.)
    const double a_unit = end >= 100 ? 1 : 10;
    double steps = std::floor(end * a_unit);
    // (The game multiplies them as it holds them, which may come to a little more.)
    while (static_cast<float>(steps / a_unit) * life > static_cast<float>(most))
        --steps;
    return steps / a_unit;
}

std::string plain_particles(const std::string& name) {
    std::string out;
    for (const char c : name) {
        const char small = c >= 'A' && c <= 'Z'   ? static_cast<char>(c - 'A' + 'a')
                           : c == ' ' || c == '-' ? '_'
                                                  : c;
        const bool letter = small >= 'a' && small <= 'z';
        if (letter || (!out.empty() && ((small >= '0' && small <= '9') || small == '_')))
            out += small;
    }
    return out.empty() ? "particles" : out.substr(0, 24);
}

std::string why_not_steady(const games::supply::particle_effects& kinds, const std::string& name) {
    const auto found = kinds.find(name);
    if (found != kinds.end() && found->second.rate > 0)
        return {};
    std::string steady;
    for (const auto& [other, kind] : kinds)
        if (kind.rate > 0)
            steady += (steady.empty() ? "" : ", ") + other;
    const std::string why =
        found == kinds.end()
            ? "The pack has no kind of particles named '" + name + "'."
            : "The particles '" + name +
                  "' leave in a burst only, and an emitter gives them off steadily. Give them a "
                  "rate with particle.set, for example values={\"rate\": 16}.";
    return why + (steady.empty()
                      ? " It has none that an emitter can give off. The command particle.set makes "
                        "one, for example particle.set name=steam values={}."
                      : " An emitter can give off these: " + steady + ".");
}

} // namespace starspeed::studio
