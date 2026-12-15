// The main loop's pacing: which passes draw, and how long the loop waits after each, with vsync
// and without; and the time the simulation says is left before its next tick. And the swapchain's
// present mode for vsync and low latency, with the fallbacks where the window has not the mode.
#include "platform/present_mode.h"
#include "sim/frame_pacing.h"
#include "sim/schedule.h"
#include "sim/simulation.h"
#include "sim/world.h"

#include <chrono>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

using namespace starspeed::sim;
using namespace std::chrono_literals;

namespace {
constexpr std::uint64_t ms = 1'000'000;
constexpr std::uint64_t sixtieth = 1'000'000'000 / 60;
} // namespace

TEST(frame_pacing, a_pass_draws_only_when_something_may_have_changed) {
    EXPECT_FALSE(pass_draws({}));
    EXPECT_TRUE(pass_draws({.ticks_run = 1}));
    EXPECT_TRUE(pass_draws({.ticks_run = 3}));
    EXPECT_TRUE(pass_draws({.input = true}));
    EXPECT_TRUE(pass_draws({.window_changed = true}));
    EXPECT_TRUE(pass_draws({.moves_between_ticks = true}));
    EXPECT_TRUE(pass_draws({.first = true}));
}

TEST(frame_pacing, nothing_is_drawn_while_the_window_cannot_be_seen) {
    // (A present to a minimised, hidden or covered window may not return: the loop goes on by the
    // ticks, whatever else changed.)
    for (const loop_pass pass :
         {loop_pass{.ticks_run = 2, .visible = false}, loop_pass{.input = true, .visible = false},
          loop_pass{.window_changed = true, .visible = false},
          loop_pass{.moves_between_ticks = true, .visible = false},
          loop_pass{.first = true, .visible = false}})
        EXPECT_FALSE(pass_draws(pass));
    // A pass that does not draw waits for the next tick, with vsync or without.
    for (const bool vsync : {true, false})
        EXPECT_EQ(wait_until({vsync, sixtieth}, false, true, 100 * ms, 107 * ms, 90 * ms), 107 * ms);
    EXPECT_TRUE(pass_draws({.ticks_run = 1, .visible = true}));
}

TEST(frame_pacing, with_vsync_a_pass_that_drew_goes_on_at_once) {
    const display_pacing vsync{true, sixtieth};
    // (The present waited for the refresh: drawing and present took a whole refresh.)
    EXPECT_EQ(wait_until(vsync, true, false, 1000 * ms, 1014 * ms, 1000 * ms - sixtieth), 1000 * ms);
    EXPECT_EQ(wait_until(vsync, true, true, 1000 * ms, 1014 * ms, 1000 * ms - 10 * ms), 1000 * ms);
    // The first picture too.
    EXPECT_EQ(wait_until(vsync, true, true, 5 * ms, 19 * ms, 0), 5 * ms);
}

TEST(frame_pacing, with_vsync_a_present_that_did_not_wait_is_held_to_four_a_refresh) {
    const display_pacing vsync{true, sixtieth};
    // Drawing began 1 ms ago and the present came back at once (a hidden window).
    EXPECT_EQ(wait_until(vsync, true, true, 101 * ms, 114 * ms, 100 * ms), 100 * ms + sixtieth / 4);
}

TEST(frame_pacing, a_pass_that_did_not_draw_waits_for_the_next_tick) {
    for (const bool vsync : {true, false}) {
        const display_pacing pacing{vsync, sixtieth};
        EXPECT_EQ(wait_until(pacing, false, false, 100 * ms, 109 * ms, 95 * ms), 109 * ms);
        // (Never longer than the most a pass waits, so that the window's events are seen.)
        EXPECT_EQ(wait_until(pacing, false, false, 100 * ms, 1000 * ms, 95 * ms),
                  100 * ms + longest_wait_ns);
    }
}

TEST(frame_pacing, without_vsync_a_still_picture_waits_for_the_next_tick) {
    const display_pacing low_latency{false, sixtieth};
    EXPECT_EQ(wait_until(low_latency, true, false, 100 * ms, 112 * ms, 99 * ms), 112 * ms);
    // (A tick that is due already: no wait.)
    EXPECT_EQ(wait_until(low_latency, true, false, 100 * ms, 98 * ms, 99 * ms), 100 * ms);
}

TEST(frame_pacing, without_vsync_a_moving_picture_waits_for_the_refresh_or_the_tick) {
    const display_pacing at_144{false, 1'000'000'000 / 144};
    // The refresh comes first: the next picture is due 1/144 s after this one began.
    EXPECT_EQ(wait_until(at_144, true, true, 103 * ms, 115 * ms, 100 * ms),
              100 * ms + 1'000'000'000 / 144);
    // The tick comes first.
    EXPECT_EQ(wait_until(at_144, true, true, 103 * ms, 105 * ms, 100 * ms), 105 * ms);
    // A picture that took longer than a refresh: on at once.
    EXPECT_EQ(wait_until(at_144, true, true, 110 * ms, 122 * ms, 100 * ms), 110 * ms);
    // An unknown refresh is a sixtieth of a second.
    const display_pacing unknown{false, 0};
    EXPECT_EQ(refresh_or_usual(unknown), sixtieth);
    EXPECT_EQ(wait_until(unknown, true, true, 100 * ms, 130 * ms, 100 * ms), 100 * ms + sixtieth);
}

TEST(frame_pacing, a_loop_paced_without_vsync_draws_each_tick_once_at_seventy_a_second) {
    // A loop run on a clock of its own, as the main loop is, with no vsync and pictures that take
    // 3 ms: one second of it draws 70 pictures, each with one tick, and never one with none.
    world w;
    schedule s;
    starspeed::ext::event_bus bus;
    simulation sim(w, s, bus);
    const display_pacing low_latency{false, sixtieth};
    std::uint64_t now = 0, last = 0, drawn_at = 0, advanced_to = 0;
    int pictures = 0, ticks = 0, passes = 0;
    std::vector<int> per_picture;
    while (now < 1005 * ms) { // (the seventieth tick is due at 1000 ms)
        ++passes;
        const int ran = sim.advance(std::chrono::nanoseconds(now - last));
        last = advanced_to = now;
        ticks += ran;
        const bool draws = pass_draws({.ticks_run = ran, .first = passes == 1});
        if (draws) {
            drawn_at = now;
            now += 3 * ms;
            ++pictures;
            per_picture.push_back(ran);
        }
        const auto next_tick_at =
            advanced_to + static_cast<std::uint64_t>(sim.until_next_tick().count());
        now = std::max(now, wait_until(low_latency, draws, false, now, next_tick_at, drawn_at));
    }
    EXPECT_EQ(ticks, 70);
    EXPECT_EQ(pictures, 71); // (the first pass, before any tick, and one for each tick)
    for (std::size_t i = 1; i < per_picture.size(); ++i)
        EXPECT_EQ(per_picture[i], 1) << "picture " << i;
    EXPECT_LT(passes, 2 * pictures); // (no pass spins without drawing)
}

TEST(simulation_clock, says_how_long_until_the_next_tick) {
    world w;
    schedule s;
    starspeed::ext::event_bus bus;
    simulation sim(w, s, bus);
    // A tick of 70 a second is 14 285 714.28... ns: a whole one is left before the first.
    EXPECT_EQ(sim.until_next_tick(), 14'285'715ns);
    sim.advance(10ms);
    EXPECT_EQ(sim.until_next_tick(), 4'285'715ns);
    // Just past the tick: a whole tick again (at least 1 ns, never 0).
    EXPECT_EQ(sim.advance(4'285'715ns), 1);
    EXPECT_GE(sim.until_next_tick(), 14'285'714ns);
    EXPECT_LE(sim.until_next_tick(), 14'285'715ns);
    world slow{starspeed::core::sim_clock{35}};
    simulation slow_sim(slow, s, bus);
    EXPECT_EQ(slow_sim.until_next_tick(), 28'571'429ns);
}

TEST(present_mode, vsync_is_fifo_and_low_latency_immediate_else_mailbox_else_fifo) {
    using starspeed::platform::choose_present_mode;
    using starspeed::platform::present_choice;
    using starspeed::platform::present_mode;
    const starspeed::platform::present_modes all{true, true, true};
    EXPECT_EQ(choose_present_mode(true, all), (present_choice{present_mode::vsync, true}));
    EXPECT_EQ(choose_present_mode(false, all), (present_choice{present_mode::immediate, false}));
    // Low latency where the window has no immediate mode: mailbox; with neither, FIFO, which
    // waits for the refresh (the readout says low latency was not possible).
    EXPECT_EQ(choose_present_mode(false, {true, true, false}),
              (present_choice{present_mode::mailbox, false}));
    EXPECT_EQ(choose_present_mode(false, {true, false, false}),
              (present_choice{present_mode::vsync, true}));
    // Vsync where FIFO cannot be had: mailbox, which never tears but does not wait (the loop
    // paces by its clock), else immediate; with none at all, FIFO is asked for anyway.
    EXPECT_EQ(choose_present_mode(true, {false, true, true}),
              (present_choice{present_mode::mailbox, false}));
    EXPECT_EQ(choose_present_mode(true, {false, false, true}),
              (present_choice{present_mode::immediate, false}));
    EXPECT_EQ(choose_present_mode(true, {false, false, false}),
              (present_choice{present_mode::vsync, true}));
    EXPECT_STREQ(starspeed::platform::present_mode_name(present_mode::vsync), "vsync");
    EXPECT_STREQ(starspeed::platform::present_mode_name(present_mode::mailbox), "mailbox");
    EXPECT_STREQ(starspeed::platform::present_mode_name(present_mode::immediate), "immediate");
}
