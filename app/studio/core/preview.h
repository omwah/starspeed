#pragma once
// Pictures and timelines of a scene or a room, made by the game itself: `starspeed` is run with
// no window on the pack as it is, or on a copy of it with the changes held.

#include "studio/core/project.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::studio {

/// What to play.
struct preview_of {
    bool room = false;
    std::string name;
    std::string args;          ///< what the script is given, as JSON (empty: nothing)
    std::vector<int> answers;  ///< the answers taken at its choices
};

/// Writes the pictures of `what` after each of `ticks` to the files of `ticks`. `changes` are
/// held in a copy of the pack that the game is run on (none: the pack itself).
core::result<void> render(const project& pack, const std::filesystem::path& game,
                          const preview_of& what,
                          const std::vector<std::pair<std::int64_t, std::filesystem::path>>& ticks,
                          const std::vector<file_change>& changes);

/// The calls a 3D scene makes, each with its tick, as the game prints them (`--log`).
core::result<std::vector<std::string>> timeline(const project& pack,
                                                const std::filesystem::path& game,
                                                const preview_of& what, std::int64_t most_ticks,
                                                const std::vector<file_change>& changes);

} // namespace starspeed::studio
