// The main loop's display clock, on a clock the test moves by hand: the ticks it runs, the part of
// the next tick a picture is drawn at, at the display rates players have (60, 144 and 30 pictures
// a second for 70 ticks), with presents that miss a refresh, after a stall, and with the drawing
// between the ticks off; the ticks the simulation runs are the same whatever the pictures do.
#include "sim/display_clock.h"
#include "sim/schedule.h"
#include "sim/simulation.h"
#include "sim/world.h"

#include <algorithm>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

using namespace starspeed;
using namespace starspeed::sim;

namespace {

constexpr std::uint64_t second = 1'000'000'000;

/// A simulation of 70 ticks a second whose ticks are counted, with its own clock.
struct ticking {
    world w{core::sim_clock{70}};
    schedule s;
    ext::event_bus events;
    simulation sim{w, s, events};
    std::vector<std::uint64_t> ran; ///< the tick numbers run, in order
    ticking() {
        s.add("count", [this](world& at) { ran.push_back(at.tick()); });
    }
};

/// The time each picture shows (`display_clock::shown`) at presents `period` ns apart, `count` of
/// them, the first at `start`.
std::vector<std::int64_t> shown_at(display_clock& clock, std::uint64_t start, std::uint64_t period,
                                   int count) {
    std::vector<std::int64_t> out;
    for (int i = 0; i < count; ++i) {
        clock.pass(start + period * static_cast<std::uint64_t>(i));
        out.push_back(clock.shown());
    }
    return out;
}

/// How far apart each picture is from the last, in 65536ths of a tick.
std::vector<std::int64_t> steps_of(const std::vector<std::int64_t>& shown) {
    std::vector<std::int64_t> out;
    for (std::size_t i = 1; i < shown.size(); ++i)
        out.push_back(shown[i] - shown[i - 1]);
    return out;
}

} // namespace

TEST(display_clock, a_picture_is_drawn_the_part_of_the_next_tick_gone_by_when_the_clock_was_read) {
    ticking t;
    display_clock clock(t.sim);
    clock.start(5 * second);
    // A tick is 1/70 s: a pass 2.5 ticks on runs two and is drawn half way into the third.
    const std::uint64_t tick = second / 70;
    EXPECT_EQ(clock.pass(5 * second + tick * 5 / 2), 2);
    EXPECT_NEAR(clock.sub_tick(), 32768, 2);
    EXPECT_EQ(clock.sub_tick(), t.sim.part_of_tick());
    EXPECT_EQ(clock.ticks(), 2);
    // (A time before the last pass's is no time: nothing runs, and the part stands.)
    const auto part = clock.sub_tick();
    EXPECT_EQ(clock.pass(5 * second), 0);
    EXPECT_EQ(clock.sub_tick(), part);
    // Off, every picture is at its last tick.
    clock.set_between_ticks(false);
    EXPECT_EQ(clock.sub_tick(), at_tick);
    EXPECT_FALSE(clock.between_ticks());
}

TEST(display_clock, a_first_pass_without_a_start_only_sets_the_clock_going) {
    ticking t;
    display_clock clock(t.sim);
    EXPECT_EQ(clock.pass(1'000 * second), 0) << "no time before the first reading";
    EXPECT_EQ(clock.pass(1'000 * second + second / 14 + 1'000), 5);
}

TEST(display_clock, the_part_is_exact_and_always_under_a_whole_tick) {
    ticking t;
    display_clock clock(t.sim);
    clock.start(0);
    // (Every nanosecond count over two ticks: the part never reaches 65536 and never goes back
    // within a tick.)
    std::int32_t last = -1;
    std::uint64_t ticks = 0;
    for (std::uint64_t at = 1; at < 2 * second / 70; at += 997) {
        ticks += static_cast<std::uint64_t>(clock.pass(at));
        const auto part = clock.sub_tick();
        ASSERT_GE(part, 0);
        ASSERT_LT(part, at_tick);
        if (ticks == 0) {
            ASSERT_GE(part, last) << at;
        }
        last = part;
        // (The part is what is carried, in 65536ths, rounded down: at * 70 * 65536 / 1e9.)
        const auto carried = (at * 70) % second;
        ASSERT_EQ(part, static_cast<std::int32_t>(carried * 65536 / second)) << at;
    }
}

TEST(display_clock, pictures_at_sixty_a_second_move_seven_sixths_of_a_tick_each_without_the_beat) {
    // 70 ticks, 60 pictures: drawn at whole ticks the pictures go on by one tick five times and by
    // two the sixth (a beat ten times a second); drawn at the part of the tick gone by, each goes
    // on by 7/6 of a tick.
    ticking t;
    display_clock clock(t.sim);
    clock.start(0);
    const auto steps = steps_of(shown_at(clock, 0, second / 60, 600));
    const std::int64_t even = 65536 * 7 / 6;
    for (std::size_t i = 0; i < steps.size(); ++i)
        ASSERT_NEAR(steps[i], even, 2) << "picture " << i;
    // At whole ticks (the drawing between them off), the beat.
    ticking u;
    display_clock whole(u.sim, false);
    whole.start(0);
    std::vector<int> ran;
    for (int i = 1; i <= 600; ++i)
        ran.push_back(whole.pass(second / 60 * static_cast<std::uint64_t>(i)));
    EXPECT_EQ(*std::min_element(ran.begin(), ran.end()), 1);
    EXPECT_EQ(*std::max_element(ran.begin(), ran.end()), 2);
    // (A tick in seven comes two at once: 100 in ten seconds, 99 where the sixtieths are cut.)
    EXPECT_NEAR(static_cast<double>(std::count(ran.begin(), ran.end(), 2)), 100, 1);
    EXPECT_EQ(whole.sub_tick(), at_tick);
}

TEST(display_clock, pictures_at_one_hundred_and_forty_four_and_thirty_a_second_move_evenly) {
    for (const std::uint64_t rate : {144u, 30u, 75u, 50u}) {
        ticking t;
        display_clock clock(t.sim);
        clock.start(0);
        const auto steps = steps_of(shown_at(clock, 0, second / rate, static_cast<int>(rate) * 5));
        const double even = 65536.0 * 70 / static_cast<double>(rate);
        for (std::size_t i = 0; i < steps.size(); ++i)
            ASSERT_NEAR(static_cast<double>(steps[i]), even, 2)
                << rate << " a second, picture " << i;
        // (At 144 a second about half the passes run no tick at all: their pictures move on all
        // the same, by the part of the tick.)
        if (rate == 144) {
            EXPECT_LT(t.ran.size(), static_cast<std::size_t>(rate) * 5 * 6 / 10);
        }
    }
}

TEST(display_clock, a_present_that_misses_a_refresh_is_caught_up_by_the_time_it_shows) {
    // Every tenth present comes a refresh late (a missed vblank): that picture shows twice the
    // step, and the next ones go on evenly from the time, not from a count of pictures.
    ticking t;
    display_clock clock(t.sim);
    clock.start(0);
    std::uint64_t at = 0;
    std::vector<std::int64_t> shown;
    std::vector<bool> late;
    for (int i = 0; i < 300; ++i) {
        const bool missed = i % 10 == 9;
        at += second / 60 * (missed ? 2 : 1);
        clock.pass(at);
        shown.push_back(clock.shown());
        late.push_back(missed);
        ASSERT_LT(clock.sub_tick(), at_tick);
    }
    const std::int64_t even = 65536 * 7 / 6;
    for (std::size_t i = 1; i < shown.size(); ++i)
        ASSERT_NEAR(shown[i] - shown[i - 1], late[i] ? 2 * even : even, 3) << "picture " << i;
    // (The time shown is the time gone by: nothing was dropped, nothing is ahead.)
    EXPECT_NEAR(static_cast<double>(shown.back()), static_cast<double>(at) * 70 * 65536 / second,
                2);
}

TEST(display_clock, a_long_stall_runs_at_most_eight_ticks_and_the_rest_is_dropped_not_carried) {
    // A pass a whole second late (a window dragged, a hidden window's present that blocked): eight
    // ticks run, the rest of the time is dropped, and the passes after it run as many as ever:
    // nothing runs away trying to catch up.
    ticking t;
    display_clock clock(t.sim);
    clock.start(0);
    std::uint64_t at = 0;
    for (int i = 0; i < 60; ++i)
        clock.pass(at += second / 60);
    const auto before = clock.ticks();
    EXPECT_EQ(clock.pass(at += second), 8);
    EXPECT_EQ(clock.ticks(), before + 8);
    EXPECT_LT(clock.sub_tick(), at_tick);
    int most = 0, total = 0;
    std::vector<std::int64_t> shown;
    for (int i = 0; i < 120; ++i) {
        const int ran = clock.pass(at += second / 60);
        most = std::max(most, ran);
        total += ran;
        shown.push_back(clock.shown());
    }
    EXPECT_LE(most, 2) << "no backlog";
    EXPECT_EQ(total, 140);
    for (const auto step : steps_of(shown))
        ASSERT_NEAR(step, 65536 * 7 / 6, 2);
}

TEST(display_clock, the_ticks_run_are_the_same_with_the_drawing_between_the_ticks_and_without) {
    // The part is never fed back: the ticks run, and when, are the clock's alone.
    const auto run = [](bool between) {
        ticking t;
        display_clock clock(t.sim, between);
        clock.start(0);
        std::uint64_t at = 0;
        std::vector<int> per_pass;
        for (int i = 0; i < 1000; ++i) {
            at += second / 60 + static_cast<std::uint64_t>((i * 7919) % 3'000'000); // (jitter)
            per_pass.push_back(clock.pass(at));
        }
        return std::pair{t.ran, per_pass};
    };
    EXPECT_EQ(run(true), run(false));
}
