#pragma once
// A star system as its cluster's file gives it, and how far it is from the others.

#include "studio/core/data_edit.h"
#include "studio/core/held_game.h"

#include <nlohmann/json.hpp>
#include <optional>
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

/// The system called `name`, by what files call it or else by the name shown (capital letters do
/// not count), in the cluster `cluster` where one is given; an error that names those there are,
/// or the clusters where more than one has such a system.
core::result<system_place> system_called(const held_game& game, const std::string& name,
                                         std::optional<long long> cluster = std::nullopt);

/// The system that a command's `system` and `cluster` name.
core::result<system_place> system_asked(const held_game& game, const nlohmann::ordered_json& args);

/// The other clusters that have a system which files call as they call `place`.
std::vector<int> clusters_with_another(const held_game& game, const system_place& place);

/// The line on the page of the systems with the number `index` (empty: none).
std::string page_line(const held_game& game, std::size_t index);

/// The picture on a system's page.
struct page_picture {
    std::string path;    ///< the one the pack has, else what it would be saved as
    bool there = false;  ///< whether the pack has it
    bool needed = false; ///< whether the pack's own page has a place for one
};
/// The picture of the system that files call `key`, in the folder the page's layout names.
page_picture page_picture_of(const project& pack, const held_game& game, const std::string& key);

/// Writes that line, in the second list of them too where the pack has one.
core::result<void> write_page_line(studio_session& on, data_edit& edit, std::size_t index,
                                   const std::string& line);

/// Whether the pack's file `path` (in `bodies/`) says where the bodies of the system stand that
/// files call `key` (in small letters).
bool has_layout_of(const project& pack, const std::string& path, const std::string& key);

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
