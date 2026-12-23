#pragma once

#include "games/common/campaign/rating_weights.h"
#include "games/common/hooks/traits.h"

#include <array>
#include <cstddef>
#include <vector>

namespace starspeed::games::common {

/// The species' weights in a cluster, in the order of their numbers from 2 (zero for a species
/// without any).
template <std::size_t N>
std::array<rating_weights, N> rating_weights_of(const std::vector<hooks::species_traits>& species,
                                                int cluster) {
    std::array<rating_weights, N> all{};
    for (const auto& s : species)
        if (const auto at = s.rating.find(cluster);
            at != s.rating.end() && s.number >= 2 && static_cast<std::size_t>(s.number - 2) < N)
            all[static_cast<std::size_t>(s.number - 2)] = at->second;
    return all;
}

/// The same for the `count` species numbered from 2.
inline std::vector<rating_weights>
rating_weights_of(const std::vector<hooks::species_traits>& species, int cluster,
                  std::size_t count) {
    std::vector<rating_weights> all(count);
    for (const auto& s : species)
        if (const auto at = s.rating.find(cluster);
            at != s.rating.end() && s.number >= 2 && static_cast<std::size_t>(s.number - 2) < count)
            all[static_cast<std::size_t>(s.number - 2)] = at->second;
    return all;
}

} // namespace starspeed::games::common
