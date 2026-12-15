#pragma once
// The places of a wide fight's bodies as the views from outside the ship draw them: on a steady
// clock about a frame behind the newest frame (`render_clock`), a body is shown that much of the way
// from where it stood at one frame to where it stood at the next, so that what such a view shows
// moves evenly at every tick of the game's clock, and between the ticks, and not only at the frames
// (the cockpit's own view is the pace of the original, a frame every four and a half ticks or so,
// and is not touched). The places of the last two frames before the newest are kept; the newest is
// the world as it stands.
//
// A body is not blended across a frame in which it was set down (put somewhere, not moved there):
// its count of set-downs (`body::set_downs`, which the world raises at each, as a slot is taken for
// a new body too) differs, or it stands at the end of the frame where it did not move from. It is
// then drawn where the later frame has it. A body that was not there (or was another) at the earlier
// frame is drawn where the later one has it, and one that is not there now is not drawn at all.
//
// This is for drawing only. The fight is never changed by it: `scope` puts the blended places into
// the world's bodies for as long as it lives and puts every one back as it was, and nothing is run
// of the fight while it does. Whole numbers only (the wide world's own maths), so that the pictures
// of a replay come out the same on every compiler and machine.

#include "games/common/combat/wide/wide_world.h"
#include "games/common/screens/render_clock.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace starspeed::games::screens {

/// Where each body stood at the last frames of the fight, and what draws it between them.
class smoothed_places {
public:
    /// Notes where every body stands now. Called as a frame of the fight is about to run: the world
    /// will then stand at the frame numbered `frames()` (one more than before).
    void keep(const combat::wide::wide_world& world);
    /// Forgets them (a body is then shown where it stands).
    void clear() { held_ = 0; }
    bool empty() const { return held_ == 0; }
    /// The number of the newest frame (the one the world stands at once the frame noted by the
    /// last `keep` has run): one for each `keep`.
    std::int64_t frames() const { return frames_; }

    /// What is drawn of a body: its place, the place it had at the start of its frame (kept as far
    /// from `at` as the body's own move in that frame, so that what the drawing reads of its
    /// velocity is what it is) and its attitude.
    struct shown {
        combat::wide::vec at, previous;
        combat::wide::mat facing;
    };
    /// Where body `index`, which is as `now` says (at the newest frame), is drawn at `when` (two
    /// frames and the part of the way between them, as `render_clock::at` gives it). None where it
    /// is drawn as it is: a body that is not there now, one at the newest frame, one whose frames
    /// are not kept, or one that is drawn where it stands because the frames after `when` did not
    /// move it.
    std::optional<shown> blend(std::size_t index, const combat::wide::body& now,
                               render_clock::place when) const;

    /// The blended places in the bodies of a world, for as long as it lives. Nothing of the fight
    /// may be run while it does. With `angles` a blended body's three angles are made from its
    /// blended attitude too (the view flown from reads its own body's angles); otherwise they are
    /// left as they stand.
    class scope {
    public:
        scope(combat::wide::wide_world& world, const smoothed_places& places,
              render_clock::place when, bool angles = false);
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
            combat::wide::angle heading, pitch, roll;
        };
        combat::wide::wide_world& world_;
        std::vector<kept_body> changed_;
    };

private:
    /// A body as it stood: enough to tell it from another, where it was, and where it began the
    /// frame from.
    struct stood {
        std::uint16_t state = 0, model = 0;
        std::uint8_t kind = 0;
        std::uint32_t set_downs = 0;
        combat::wide::vec at, previous;
        combat::wide::mat facing = combat::wide::identity();
    };
    /// The body `index` at frame `frame`, if that frame is kept (the newest is `now`).
    std::optional<stood> at_frame(std::size_t index, const combat::wide::body& now,
                                  std::int64_t frame) const;
    /// The frames before the newest: [0] the one just before it, [1] the one before that.
    std::array<std::vector<stood>, 2> kept_;
    int held_ = 0; ///< how many of them are kept
    std::int64_t frames_ = 0;
};

} // namespace starspeed::games::screens
