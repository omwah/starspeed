// The clock the views from outside the ship are drawn by: a steady count of the fight's frames,
// about one behind the newest. A body that moves the same way in every frame is drawn moving
// evenly whatever the frames' lengths (4, 5 and 5 ticks), at any display rate; the clock never goes
// back, never runs past the newest frame, and finds its place again after a pause or a stall.
#include "games/common/screens/render_clock.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <optional>
#include <vector>

using starspeed::games::screens::render_clock;

namespace {

constexpr std::int64_t one = render_clock::one;
/// How far a body goes in a frame (whole units).
constexpr std::int64_t frame_way = 1000;

/// The fights' clock: a frame every 4 ticks, missing one tick in 7 (as `combat_screen::run_clock`).
struct fight_clock {
    int skip = 0, clock = 0;
    std::int64_t frames = 0;
    /// One tick; true when a frame runs in it.
    bool tick() {
        if (++skip >= 7)
            skip = 0;
        else if (++clock >= 4) {
            clock = 0;
            ++frames;
            return true;
        }
        return false;
    }
};

/// Where a body that goes `frame_way` units in every frame is drawn at reading `r` (frame `j`
/// stands at `j * frame_way`).
std::int64_t drawn(const render_clock& c, std::int64_t r) {
    const auto at = c.at(r);
    return at.from * frame_way + at.part * frame_way / one;
}

/// A run of the screen and its pictures: ticks run as the display's pictures come, each tick reads
/// the clock after the fight's frame (if one runs in it), and each picture is drawn the part of the
/// way into its tick that the time it is shown at says.
struct run {
    render_clock clock;
    fight_clock fight;
    std::int64_t tick = 0; ///< the last tick run
    std::vector<std::int64_t> places, readings;
    std::vector<double> times;  ///< in ticks
    std::vector<double> behind; ///< frames from the reading to the newest, at each frame's tick
    /// Ticks still to come in which the fight's clock stands (a warning, a meeting: the screen
    /// runs, the fight's clock does not).
    int standing = 0;
    /// The clock is given the ticks of the fight's clock (as the combat screen gives them), not
    /// every tick.
    bool fight_ticks = false;
    std::int64_t fight_tick = 0; ///< the ticks the fight's clock has run

    void run_tick() {
        ++tick;
        bool frame = false;
        if (standing > 0) {
            --standing;
        } else {
            ++fight_tick;
            frame = fight.tick();
        }
        const std::int64_t counted = fight_ticks ? fight_tick : tick;
        if (frame)
            clock.frame_ran(fight.frames, counted);
        const auto before = clock.ready() ? std::optional(clock.now()) : std::nullopt;
        clock.step(counted);
        if (frame)
            behind.push_back(static_cast<double>(clock.newest() * one - clock.now()) /
                             static_cast<double>(one));
        if (before) {
            EXPECT_GE(clock.now(), *before) << "the clock went back at tick " << tick;
        }
        EXPECT_LE(clock.now(), clock.newest() * one) << "past the newest frame at tick " << tick;
    }
    /// A picture shown at `t` ticks (the ticks up to it run first).
    void picture(double t) {
        while (static_cast<double>(tick + 1) <= t)
            run_tick();
        const auto part = static_cast<std::int32_t>((t - static_cast<double>(tick)) * one);
        const std::int64_t r = clock.between(part);
        if (!readings.empty()) {
            EXPECT_GE(r, readings.back()) << "a picture went back at " << t;
        }
        readings.push_back(r);
        places.push_back(drawn(clock, r));
        times.push_back(t);
    }
};

/// The most and the least way a picture moves on from the one before, from picture `from` on,
/// each divided by the time between them (so that pictures that come unevenly count evenly).
struct spread {
    double least = 1e18, most = 0;
    double ratio() const { return most / least; }
};
spread speeds(const run& r, std::size_t from) {
    spread out;
    for (std::size_t i = std::max<std::size_t>(from, 1); i < r.places.size(); ++i) {
        const double speed = static_cast<double>(r.places[i] - r.places[i - 1]) /
                             (r.times[i] - r.times[i - 1]);
        out.least = std::min(out.least, speed);
        out.most = std::max(out.most, speed);
    }
    return out;
}

} // namespace

TEST(render_clock, the_old_blend_by_ticks_into_the_frame_moves_a_quarter_faster_in_4_tick_frames) {
    // (What the views did before: a body drawn `ticks / span` of the way from the frame before to
    // the frame, a picture a tick, `span` the ticks to the next frame. A 4-tick frame's way is gone
    // in 4 pictures, a 5-tick one's in 5.)
    fight_clock fight;
    std::vector<std::int64_t> frame_ticks;
    for (std::int64_t t = 1; t <= 800; ++t)
        if (fight.tick())
            frame_ticks.push_back(t);
    double least = 1e18, most = 0;
    std::int64_t last = -1;
    std::size_t j = 0;
    for (std::int64_t t = frame_ticks[0]; t < frame_ticks.back(); ++t) {
        while (frame_ticks[j + 1] <= t)
            ++j;
        const std::int64_t span = frame_ticks[j + 1] - frame_ticks[j];
        const std::int64_t place =
            static_cast<std::int64_t>(j) * frame_way + frame_way * (t - frame_ticks[j]) / span;
        if (last >= 0) {
            least = std::min(least, static_cast<double>(place - last));
            most = std::max(most, static_cast<double>(place - last));
        }
        last = place;
    }
    EXPECT_DOUBLE_EQ(most / least, 1.25);
}

TEST(render_clock, a_body_at_a_steady_speed_moves_evenly_in_every_picture_at_any_display_rate) {
    for (const double hz : {70.0, 60.0, 75.0, 144.0, 50.0}) {
        run r;
        for (int m = 0; m < static_cast<int>(hz * 10); ++m)
            r.picture(static_cast<double>(m) * 70.0 / hz);
        // (From the second second: the clock has found its place in the pattern by then.)
        const auto s = speeds(r, static_cast<std::size_t>(hz));
        EXPECT_LE(s.ratio(), 1.05) << hz << " Hz: " << s.least << " to " << s.most;
        // At the frames' own rate: 3 frames in 14 ticks.
        EXPECT_NEAR((s.least + s.most) / 2, 3.0 * frame_way / 14.0, 3.0 * frame_way / 14.0 * 0.03)
            << hz << " Hz";
    }
}

TEST(render_clock, it_is_about_one_frame_behind_the_newest) {
    run r;
    for (int m = 0; m < 600; ++m)
        r.picture(static_cast<double>(m) * 70.0 / 60.0);
    // At the tick each frame runs in, the clock reads a frame behind it, give or take the tick or
    // so by which the frames' own times are uneven (a third of a tick: 0.07 of a frame).
    ASSERT_GT(r.behind.size(), 100u);
    for (std::size_t i = 20; i < r.behind.size(); ++i) {
        EXPECT_GT(r.behind[i], 0.9) << "frame " << i;
        EXPECT_LT(r.behind[i], 1.1) << "frame " << i;
    }
}

TEST(render_clock, frames_that_come_4_5_5_4_and_in_other_orders_still_move_evenly) {
    // The frames are run by a clock of lengths given here: a pattern that is not the fights' own
    // (4, 5, 5, 4, 5, 5, 5, 4, ...: 3 frames in 14 ticks on average, in another order).
    const std::vector<int> lengths{4, 5, 5, 4, 5, 5, 5, 4, 5, 4, 5, 5};
    run r;
    std::size_t at = 0;
    std::int64_t next_frame = lengths[0];
    for (int m = 0; m < 1200; ++m) {
        const double t = static_cast<double>(m) * 70.0 / 60.0;
        while (static_cast<double>(r.tick + 1) <= t) {
            ++r.tick;
            if (r.tick == next_frame) {
                ++r.fight.frames;
                r.clock.frame_ran(r.fight.frames, r.tick);
                at = (at + 1) % lengths.size();
                next_frame += lengths[at];
            }
            const auto before = r.clock.now();
            r.clock.step(r.tick);
            if (r.tick > 1) {
                EXPECT_GE(r.clock.now(), before);
            }
            EXPECT_LE(r.clock.now(), r.clock.newest() * one);
        }
        const auto part = static_cast<std::int32_t>((t - static_cast<double>(r.tick)) * one);
        const auto reading = r.clock.between(part);
        r.readings.push_back(reading);
        r.places.push_back(drawn(r.clock, reading));
        r.times.push_back(t);
    }
    EXPECT_LE(speeds(r, 120).ratio(), 1.05);
}

TEST(render_clock, pictures_that_come_unevenly_still_show_an_even_speed) {
    // A display whose pictures come 60 a second with up to 4 ms of jitter either way.
    run r;
    std::uint32_t seed = 12345;
    for (int m = 0; m < 900; ++m) {
        seed = seed * 1103515245u + 12345u;
        const double jitter = (static_cast<double>(seed >> 16 & 0x7FFF) / 32767.0 - 0.5) * 0.008;
        r.picture((static_cast<double>(m) / 60.0 + 0.005 + jitter) * 70.0);
    }
    EXPECT_LE(speeds(r, 120).ratio(), 1.05);
}

TEST(render_clock, after_a_pause_it_stands_until_the_frames_come_again_and_then_moves_evenly) {
    run r;
    for (int m = 0; m < 300; ++m)
        r.picture(static_cast<double>(m) * 70.0 / 60.0);
    const auto stood = r.clock.now();
    // Five seconds under the pause: the screen runs no tick and no frame.
    r.tick += 350;
    // Back: the first ticks read no further than the newest frame, and never back.
    const double back = static_cast<double>(r.tick) + 1.5;
    const std::size_t frames_before = r.behind.size();
    const std::size_t resumed = r.places.size();
    for (int m = 0; m < 300; ++m)
        r.picture(back + static_cast<double>(m) * 70.0 / 60.0);
    EXPECT_GE(r.readings[resumed], stood);
    // (Within a few frames it is a frame behind again, and moves evenly.)
    EXPECT_LE(speeds(r, resumed + 30).ratio(), 1.05);
    for (std::size_t i = frames_before + 8; i < r.behind.size(); ++i) {
        EXPECT_GT(r.behind[i], 0.9) << "frame " << i;
        EXPECT_LT(r.behind[i], 1.1) << "frame " << i;
    }
}

TEST(render_clock, a_long_stall_shows_the_ticks_that_ran_and_goes_on_evenly) {
    // The game stalls for half a second: the loop runs 8 ticks at once and drops the rest, so the
    // pictures' time (the simulation's) jumps by 8 ticks and goes on.
    run r;
    for (int m = 0; m < 200; ++m)
        r.picture(static_cast<double>(m) * 70.0 / 60.0);
    const double from = r.times.back() + 8.0;
    const std::size_t after = r.places.size();
    for (int m = 0; m < 200; ++m)
        r.picture(from + static_cast<double>(m) * 70.0 / 60.0);
    // The picture after the stall has moved as far as 8 ticks take it (it is still a frame
    // behind: the newest frame is ahead of it).
    const auto jumped = static_cast<double>(r.places[after] - r.places[after - 1]);
    EXPECT_NEAR(jumped, 8.0 * 3.0 * frame_way / 14.0, 0.02 * frame_way);
    EXPECT_LE(speeds(r, after + 1).ratio(), 1.05);
}

TEST(render_clock, a_reading_at_the_newest_frame_is_all_the_way_to_it) {
    render_clock c;
    EXPECT_FALSE(c.ready());
    c.frame_ran(10, 47);
    EXPECT_FALSE(c.ready()) << "no tick read yet";
    c.step(47);
    ASSERT_TRUE(c.ready());
    EXPECT_EQ(c.now(), 9 * one) << "set a frame behind the first frame it is told of";
    EXPECT_EQ(c.before(), c.now());
    const auto newest = c.at(10 * one);
    EXPECT_EQ(newest.from, 9);
    EXPECT_EQ(newest.to, 10);
    EXPECT_EQ(newest.part, one);
    const auto mid = c.at(9 * one + one / 4);
    EXPECT_EQ(mid.from, 9);
    EXPECT_EQ(mid.part, one / 4);
    // (Held to the newest and the two before it.)
    EXPECT_EQ(c.at(20 * one).part, one);
    EXPECT_EQ(c.at(2 * one).from, 8);
    EXPECT_EQ(c.at(2 * one).part, 0);
    c.reset();
    EXPECT_FALSE(c.ready());
}

TEST(render_clock, after_ticks_in_which_the_fights_clock_stands_it_moves_evenly_again_within_two_frames) {
    // Ticks in which the fight's clock does not run (a warning, a meeting, a blow in the drive):
    // the frames after them come that many ticks late. Whether the clock is given every tick (it
    // is then ahead of the frames, and is set back) or only the fight's (it stands with them), it
    // never goes back, and from two frames after the gap it moves evenly and a frame behind again.
    // (Given every tick, a single tick late puts it under a quarter of a frame ahead, which is
    // within what other orders of 4 and 5 ticks move it by, and it is slewed back over some 110
    // ticks; the combat screen gives it the fight's ticks, with which no gap moves it at all.)
    for (const bool fight_ticks : {false, true})
        for (const int k : {1, 3, 10, 30}) {
            if (!fight_ticks && k == 1)
                continue;
            run r;
            r.fight_ticks = fight_ticks;
            for (int m = 0; m < 240; ++m)
                r.picture(static_cast<double>(m) * 70.0 / 60.0);
            r.standing = k;
            const std::int64_t frames_then = r.fight.frames;
            const double from = r.times.back();
            std::size_t settled = 0;
            for (int m = 1; m < 360; ++m) {
                r.picture(from + static_cast<double>(m) * 70.0 / 60.0);
                if (settled == 0 && r.fight.frames >= frames_then + 3)
                    settled = r.places.size(); // (two whole frames after the first late one)
            }
            ASSERT_GT(settled, 0u);
            const auto s = speeds(r, settled);
            EXPECT_LE(s.ratio(), 1.05)
                << k << " ticks standing, " << (fight_ticks ? "fight's" : "every") << " tick: "
                << s.least << " to " << s.most;
            for (std::size_t i = r.behind.size() - 20; i < r.behind.size(); ++i) {
                EXPECT_GT(r.behind[i], 0.9) << k;
                EXPECT_LT(r.behind[i], 1.1) << k;
            }
        }
}
