#pragma once
// The clock the views from outside the ship are drawn by: a steady count of the fight's frames,
// about one frame behind the newest, so that a body that moves the same way in every frame is
// drawn moving at the same speed in every picture.
//
// The fight's world moves once a frame, and a frame lasts 4 or 5 of the game's ticks (its clock
// runs a frame every 4 ticks and misses one tick in 7: 3 frames in 14 ticks, in the pattern 4, 5,
// 5). Drawing a body between its last two frames by the ticks gone into the frame would move it a
// frame's way in 4 ticks, then in 5: a quarter faster in one frame than in the next. This clock
// instead counts frames at their average rate (3 in 14 ticks), so that the part of the way between
// two frames grows evenly with time, whatever their lengths.
//
// It is read once a tick (`step`), as each tick of the screen runs; a picture drawn part of the way
// into the next tick is drawn at that part of the way between the last two readings (`between`),
// so that the pictures between the ticks go on as evenly. It is kept about one frame behind the
// newest frame (`delay`), which is the latest it can be and never run past the newest when the
// frames come 4, 5 and 5 ticks apart: it is led by the times the frames run at (the mean of the
// last cycle of them, so that the pattern itself does not move it) and moves towards where they
// say it should be by at most a 512th of a frame a tick (under 1% of its speed). Where it is ahead
// of where they say by more than a quarter of a frame (frames that came late, or ticks counted that
// ran none) or behind by more than a frame (the first frame, a long gap), it is set there at once,
// to the mean of the last cycle of frames moved with this one where a cycle is known; it never goes
// back (it stands until the time catches up), never past the newest frame (it then stands until
// the frames catch up) nor more than two frames behind it. Its ticks are best those of the fight's
// clock, which stands when the fight does.
//
// Whole numbers only: a reading is in 65536ths of a frame, so that the pictures of a replay come
// out the same on every compiler and machine. It is for drawing only and changes nothing of the
// fight.

#include <array>
#include <cstdint>

namespace starspeed::games::screens {

class render_clock {
public:
    /// One frame in 65536ths.
    static constexpr std::int64_t one = 65536;
    /// How far the clock is behind the newest frame: one frame.
    static constexpr std::int64_t delay = one;
    /// The most the clock is moved towards where the frames say it should be, a tick: a 512th of a
    /// frame.
    static constexpr std::int64_t slew = one / 512;
    /// Ahead of where the frames put it by more than this (a quarter of a frame: the fights' own
    /// pattern moves it by under a fourteenth, and others with 4 and 5 ticks in other orders by
    /// under a fifth), the clock is set back at once.
    static constexpr std::int64_t snap_ahead = one / 4;

    /// The fights' clock: a frame every 4 ticks, missing one tick in 7, is 3 frames in 14 ticks
    /// (the combat screen checks it against its own numbers).
    static constexpr int fight_frames = 3, fight_ticks = 14;

    /// A clock of `frames` frames in `ticks` ticks on average (the fights' clock by default).
    explicit render_clock(int frames = fight_frames, int ticks = fight_ticks);

    /// Forgets every frame (a new fight): the clock reads nothing until the next one.
    void reset();

    /// The fight's frame number `index` (one more than the last, as a rule) has run in the tick
    /// `tick`.
    void frame_ran(std::int64_t index, std::int64_t tick);

    /// Reads the clock for the tick `tick` (once each tick, in order) and returns the reading.
    std::int64_t step(std::int64_t tick);

    /// Whether there is a reading: a frame has run since the start or the last `reset`, and a tick
    /// has been read since.
    bool ready() const { return read_; }
    /// The newest frame's number.
    std::int64_t newest() const { return newest_; }
    /// The reading at the last `step` and at the one before it (the same, after the first).
    std::int64_t now() const { return now_; }
    std::int64_t before() const { return before_; }
    /// The reading `part` 65536ths of a tick on from the one before the last `step` towards the
    /// last (a picture drawn that far into the tick after it, one tick late).
    std::int64_t between(std::int32_t part) const;

    /// Two frames and how far from the first to the second a reading is: `from` is the earlier
    /// frame's number and `to` the later's (`from + 1`), `part` 0 to 65535 (65536ths of the way).
    struct place {
        std::int64_t from = 0, to = 0;
        std::int32_t part = 0;
    };
    /// Where reading `r` lies, held to the newest frame and the two before it: at the newest it is
    /// the way from the one before it, all of it (`part` 65536 there).
    place at(std::int64_t r) const;

private:
    std::int64_t frames_, ticks_;
    std::int64_t period_; ///< frames in a cycle of the pattern (the most kept, 16)
    /// Where the clock reads at tick `tick` before its offset: the frames at the average rate.
    std::int64_t steady(std::int64_t tick) const;

    bool have_frame_ = false, read_ = false;
    std::int64_t newest_ = 0;
    std::int64_t offset_ = 0, target_ = 0;
    std::array<std::int64_t, 16> wanted_{}; ///< where the last frames say the offset should be
    std::int64_t wanted_count_ = 0, wanted_next_ = 0;
    std::int64_t now_ = 0, before_ = 0;
};

} // namespace starspeed::games::screens
