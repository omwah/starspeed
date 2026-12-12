#pragma once
// The places of a wide fight's bodies as the views from outside the ship draw them: between two
// frames of the fight, a body is shown that much of the way from where it stood at the frame
// before to where it stands now, so that what such a view shows moves at every tick of the game's
// clock and not only at the frames (the cockpit's own view is the pace of the original, a frame
// every four and a half ticks or so, and is not touched). The picture is one frame late for it
// (about 77 milliseconds): at the end of the frame's ticks the bodies are where the fight has them
// at that frame, and the next frame begins from there.
//
// This is for drawing only. The fight is never changed by it: `scope` puts the blended places into
// the world's bodies for as long as it lives and puts every one back as it was, and nothing is run
// of the fight while it does. Whole numbers only (the wide world's own maths), so that the pictures
// of a replay come out the same on every compiler and machine.

#include "games/common/combat/wide/wide_world.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace starspeed::games::screens {

/// How far through the ticks of a frame the picture is: `ticks` of `span` (0 at the tick the frame
/// runs in; it is shown at its whole `span` ticks later, where the next frame runs).
struct frame_fraction {
    int ticks = 0, span = 1;
};

/// Where each body stood when the last frame of the fight began, and what draws it between frames
/// from there to where it stands now.
class smoothed_places {
public:
    /// Notes where every body stands now. Called as a frame of the fight is about to run.
    void keep(const combat::wide::wide_world& world);
    /// Forgets them (a body is then shown where it stands).
    void clear() { kept_.clear(); }
    bool empty() const { return kept_.empty(); }

    /// What is drawn of a body: its place, the place it had at the start of its frame (kept as far
    /// from `at` as the body's own move, so that what the drawing reads of its velocity is what it
    /// is) and its attitude.
    struct shown {
        combat::wide::vec at, previous;
        combat::wide::mat facing;
    };
    /// Where body `index`, which is as `now` says, is drawn at `how_far` of the way from where it
    /// stood at the start of the last frame. None where it is drawn as it is: a body that was not
    /// there (or was another) at the start of the frame, that was put somewhere else since (its
    /// `previous` is not where it stood: it has been set down, not moved), that has not moved or
    /// turned, or that turned more than a third of a turn in the frame.
    std::optional<shown> blend(std::size_t index, const combat::wide::body& now,
                               frame_fraction how_far) const;

    /// The blended places in the bodies of a world, for as long as it lives. Nothing of the fight
    /// may be run while it does.
    class scope {
    public:
        scope(combat::wide::wide_world& world, const smoothed_places& places,
              frame_fraction how_far);
        ~scope();
        scope(const scope&) = delete;
        scope& operator=(const scope&) = delete;
        /// How many bodies are drawn at a blended place.
        std::size_t blended() const { return changed_.size(); }

    private:
        struct kept_body {
            std::size_t index;
            combat::wide::vec at, previous;
            combat::wide::mat facing;
        };
        combat::wide::wide_world& world_;
        std::vector<kept_body> changed_;
    };

private:
    /// A body as it stood: enough to tell it from another, and where it was.
    struct stood {
        std::uint16_t state = 0, model = 0;
        std::uint8_t kind = 0;
        combat::wide::vec at;
        combat::wide::mat facing = combat::wide::identity();
    };
    std::vector<stood> kept_;
};

} // namespace starspeed::games::screens
