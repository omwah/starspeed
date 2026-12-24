#pragma once
// A benchmark sequence: one file of a game's `benchmarks/`, which says what to play and how many
// of its frames to measure.

#include "core/error.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::benchmark {

enum class sequence_kind { scene3d, room, replay };

/// What a sequence's picture or state is to be at a tick (the hash in sixteen hex digits).
struct expectation {
    std::uint64_t tick = 0;
    std::string picture; ///< of the software picture without anti-aliasing (empty: none)
    std::string state;   ///< of the game's state (empty: none)
    /// What the picture at the tick is given to draw, on every path: the bodies with a mesh, their
    /// parts and their triangles (none: not compared).
    std::optional<std::uint64_t> bodies{}, draws{}, triangles{};
};

struct practice_fight {
    int species = 0, level = 2;
};

struct sequence {
    std::string name; ///< the file's name without `.json`
    std::string title;
    sequence_kind kind = sequence_kind::scene3d;
    std::string scene;     ///< the 3D scene's name, or the room's
    std::string entry;     ///< the room's entry (empty: its own)
    std::string arguments; ///< the script's arguments, as JSON (empty: none)
    std::optional<std::vector<int>> answers;
    std::string recording; ///< a replay's file in `recordings/`
    std::optional<practice_fight> fight;
    std::optional<std::uint32_t> seed; ///< none: the recording's, else 1
    std::uint64_t skip_ticks = 0;
    int frames = 0;
    bool draw = true;
    bool scored = true;
    int order = 0;
    std::string group; ///< sequences of one group count as one scene in the score
    std::vector<expectation> expect;
    /// Measured once more with smooth motion off, to tell what it costs (not scored).
    bool cost_of_interpolation = false;
    /// False: drawn without anti-aliasing whatever the profile asks (`--antialias` overrides it).
    bool antialias = true;
};

/// The frames a sequence may measure, and the fewest of one that counts toward a score.
inline constexpr int fewest_frames = 60, most_frames = 36000, fewest_scored_frames = 600;

/// Whether `s` counts toward its set's score.
inline bool counts(const sequence& s) {
    return s.scored && s.draw && s.frames >= fewest_scored_frames;
}

/// Reads the text of a sequence's file; `name` is the file's name without `.json`. A key that is
/// not known, or that belongs to another kind, a key missing and a value out of range are
/// refused, named.
core::result<sequence> parse_sequence(std::string_view text, const std::string& name);

/// The `.json` files of `folder` (none where there is no such folder), by name.
std::vector<std::filesystem::path> sequence_files(const std::filesystem::path& folder);

/// Reads the file `path`.
core::result<sequence> read_sequence(const std::filesystem::path& path);

} // namespace starspeed::games::benchmark
