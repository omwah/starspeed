#include "ext/load_order.h"

#include <algorithm>
#include <map>
#include <set>

namespace starspeed::ext {

using core::errc;
using core::fail;

core::result<std::vector<mod_manifest>> resolve_load_order(std::vector<mod_manifest> mods) {
    std::map<std::string, std::size_t> index; // id -> position in the input
    for (std::size_t i = 0; i < mods.size(); ++i) {
        if (!index.emplace(mods[i].id, i).second) {
            return fail(errc::invalid, "mod '" + mods[i].id + "' is present twice");
        }
    }

    // edges[i] = the mods that must load before mod i.
    std::vector<std::set<std::size_t>> before(mods.size());
    for (std::size_t i = 0; i < mods.size(); ++i) {
        const auto& m = mods[i];
        for (const auto& c : m.conflicts) {
            if (index.contains(c)) {
                return fail(errc::invalid, "mod '" + m.id + "' conflicts with mod '" + c + "'");
            }
        }
        for (const auto& d : m.depends) {
            if (names_builtin(d.id))
                continue;
            auto it = index.find(d.id);
            if (it == index.end()) {
                return fail(errc::not_found, "mod '" + m.id + "' needs mod '" + d.id + "'");
            }
            if (mods[it->second].ver < d.minimum) {
                return fail(errc::invalid, "mod '" + m.id + "' needs '" + d.id +
                                               "' >= " + to_string(d.minimum) + " but " +
                                               to_string(mods[it->second].ver) + " is present");
            }
            before[i].insert(it->second);
        }
        for (const auto& a : m.load_after) {
            if (auto it = index.find(a); it != index.end())
                before[i].insert(it->second);
        }
    }

    // Kahn's algorithm, always taking the earliest-given ready mod.
    std::vector<mod_manifest> ordered;
    std::vector<bool> done(mods.size(), false);
    while (ordered.size() < mods.size()) {
        bool progressed = false;
        for (std::size_t i = 0; i < mods.size(); ++i) {
            if (done[i])
                continue;
            const bool ready =
                std::ranges::all_of(before[i], [&](std::size_t b) { return done[b]; });
            if (!ready)
                continue;
            done[i] = true;
            ordered.push_back(mods[i]);
            progressed = true;
            break;
        }
        if (!progressed) {
            std::string cycle;
            for (std::size_t i = 0; i < mods.size(); ++i) {
                if (!done[i])
                    cycle += (cycle.empty() ? "" : ", ") + mods[i].id;
            }
            return fail(errc::invalid, "mods depend on each other in a cycle: " + cycle);
        }
    }
    return ordered;
}

} // namespace starspeed::ext
