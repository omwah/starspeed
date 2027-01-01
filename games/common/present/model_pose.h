#pragma once
/// How a mesh model stands for one picture: a moment of one of its clips (or of several, as it goes
/// from one to the next), and turns and moves of
/// its named parts over that. It is for looks alone: no rule of a game reads it.

#include <array>
#include <string>
#include <vector>

namespace starspeed::games::present {

/// A pose of a mesh model, by the names its file has.
struct model_pose {
    /// A turn and a move laid over one part, about the part's own origin, in the model's axes
    /// (right, ahead and up) as it stands at rest, and carried by the parts it hangs on.
    struct part_pose {
        std::string part;
        /// Where a step right, ahead and up goes: `turn[c][r]` is part c of where axis r goes.
        std::array<std::array<double, 3>, 3> turn{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
        std::array<double, 3> slide{0, 0, 0}; ///< in the model's units
        friend bool operator==(const part_pose&, const part_pose&) = default;
    };
    /// A moment of a clip that is being gone away from, or that is laid under the last.
    struct fading_clip {
        std::string clip;   ///< (as `clip` below)
        double seconds = 0; ///< from the clip's start
        double share = 1;   ///< how much of it is laid over the ones before it, 0 to 1
        /// It is laid over the parts it moves alone, and is not gone away from: a movement of some
        /// of the model's parts beside others.
        bool over = false;
        friend bool operator==(const fading_clip&, const fading_clip&) = default;
    };
    std::string clip;   ///< (empty: none, each part as the file leaves it)
    double seconds = 0; ///< from the clip's start
    /// What the clip is being come to from, the oldest first (none: it is there alone), and how
    /// much of it is laid over them, 0 to 1.
    std::vector<fading_clip> from;
    double share = 1;
    std::vector<part_pose> parts;
    /// Whether it has the model stand in no other way than its file does.
    bool still() const { return clip.empty() && from.empty() && parts.empty(); }
    friend bool operator==(const model_pose&, const model_pose&) = default;
};

} // namespace starspeed::games::present
