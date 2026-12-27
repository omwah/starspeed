#pragma once
// A star system as its cluster's file gives it, and how far it is from the others.

#include "studio/core/held_game.h"

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace starspeed::studio {

/// One system of `clusters/<n>.json`.
struct system_place {
    std::string file; ///< the cluster's file
    int cluster = 0;
    std::size_t index = 0; ///< its place in the file's list, from 0

    /// Its place in the file, as `systems/3`.
    std::string at() const { return "systems/" + std::to_string(index); }
    const content::star_system& in(const held_game& game) const {
        return game.clusters.at(cluster).systems.at(index);
    }
};

/// Every system of the game, cluster by cluster.
std::vector<system_place> systems_of(const held_game& game);

/// The system called `name` (capital letters do not count); an error that names those there are.
core::result<system_place> system_called(const held_game& game, const std::string& name);

/// The species called `name` in the game's files or its words, or by its number; 0 for "nobody".
core::result<int> people_called(const held_game& game, const nlohmann::ordered_json& name);

/// How far the journey between two systems of a cluster is, in units of the chart.
int journey_length(const content::star_system& a, const content::star_system& b);

/// How many legs that journey has.
int journey_legs_between(const held_game& game, int cluster, const content::star_system& a,
                         const content::star_system& b);

/// What a change does to the journeys, one sentence each: those whose legs are more or fewer, and
/// the longest where it is another.
std::vector<std::string> journeys_changed(const held_game& before, const held_game& after);

} // namespace starspeed::studio
