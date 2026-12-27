#include "studio/core/particles.h"

#include "games/wide/room/room_set.h"
#include "games/wide/supply/lighting_json.h"
#include "studio/core/looks.h"
#include "studio/core/resources.h"

#include <algorithm>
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
    constexpr std::string_view folder = "rooms/", ending = ".json";
    for (const auto& path : pack.files()) {
        const bool room = path.starts_with(folder) && path.ends_with(ending);
        if (!room && !path.ends_with(".lua"))
            continue;
        const auto text = pack.read(path);
        if (!text || !*text)
            continue;
        if (!room) {
            for (const auto& name : lua_values(**text, "effect"))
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
