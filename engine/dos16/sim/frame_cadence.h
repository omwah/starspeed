#pragma once
// Each frame of the original games' cockpit held for the same number of refreshes.
//
// The original games' fight world moves 15 times a second: a frame every 4 ticks of the game's
// clock, which skips one simulation tick in 7, so frames come 4, 5 and 5 ticks apart (57, 71 and
// 71 ms). Shown as they come on a 60 Hz display, a frame stays for 3, 4 or 5 refreshes, or 4, 4,
// 4, by the phase of the refreshes against the ticks alone (which drifts on a display a little off
// 60 Hz). Here, on a display at 60 Hz with vsync, each frame is held for 4 refreshes: the loop
// presents a picture at every refresh, and one in which a new frame has come before its refresh
// is presented as the last picture again (`draws_new` false) until that refresh. A frame that
// comes after its refresh is shown at once (and then held 4 from there), and one that would wait
// 2 refreshes or more (a display slower than 60 Hz falls behind the frames by a refresh every
// minute or so) is shown a refresh sooner, so the cadence keeps up with the frames, a frame never
// waits more than a refresh and a little, and nothing is dropped. The frames, the ticks and what
// is drawn of each frame are not changed: only the refresh each frame's picture is first shown at.
//
// At other rates, without vsync, or before the refreshes are known (`refresh_grid`), frames are
// shown as they come.

#include <cstdint>

namespace starspeed::sim {

/// How many refreshes each frame is held for on a display that refreshes every `period` ns: 4 at
/// 60 Hz (59.5 to 60.5), else 0 (frames are shown as they come).
int held_refreshes(std::uint64_t period);

class frame_cadence {
public:
    explicit frame_cadence(int refreshes = 4) : per_(refreshes) {}

    /// For a pass that presents a picture expected at refresh number `refresh`
    /// (`refresh_grid::refresh_number`; a number not after the last pass's is taken as the next)
    /// while screen `screen` (`ui::screen::screen_serial`) has made `frames` frames: true where a
    /// new picture is drawn and presented, false where the last one is presented again (a new
    /// frame waits for its refresh). Another screen, or one that counts from fewer frames, starts
    /// the cadence again.
    bool draws_new(std::int64_t refresh, std::uint64_t frames, std::uint64_t screen = 0);
    /// Forgets the frames shown (the screen or the display changed).
    void reset();

    /// The most refreshes a frame waits before one is taken off its hold.
    static constexpr int most_wait = 2;

private:
    int per_;
    bool started_ = false;
    bool waiting_ = false;      ///< a new frame waits for its refresh
    std::int64_t last_ = 0;     ///< the last pass's refresh
    std::int64_t released_ = 0; ///< the refresh the frame shown now was first shown at
    std::int64_t due_ = 0;      ///< the refresh the waiting frame is shown at
    std::uint64_t shown_ = 0;   ///< the frames made when the picture shown now was drawn
    std::uint64_t screen_ = 0;  ///< the screen that made them
};

} // namespace starspeed::sim
