// The display's refreshes as the main loop finds them from the presents that waited for one, on a
// clock the test moves by hand (no sleeps): when it locks and when it does not, the refresh a
// picture is expected at, a display a little off its stated rate, and the time the simulation is
// run to in a pass. The loop as the launcher runs it with vsync is modelled (passes woken some
// time after each refresh, by a scheduler that varies, the present waiting for the next): the
// time each picture shows goes on by the time between two refreshes when it is taken from the
// refresh the picture is expected at, where taken from the time the pass woke it varies with the
// wake.
#include "sim/display_clock.h"
#include "sim/refresh_grid.h"
#include "sim/schedule.h"
#include "sim/simulation.h"
#include "sim/world.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <gtest/gtest.h>
#include <vector>

using namespace starspeed;
using namespace starspeed::sim;

namespace {

constexpr std::uint64_t second = 1'000'000'000;
constexpr std::uint64_t sixtieth = second / 60;

/// A lateness of 0 to `most` ns that varies from call to call, the same in every run (a linear
/// congruential sequence; the sum of two draws, so most are near the middle).
struct lateness {
    std::uint64_t state = 12345;
    std::uint64_t most;
    explicit lateness(std::uint64_t m) : most(m) {}
    std::uint64_t draw() {
        const auto one = [this] {
            state = state * 6364136223846793005ull + 1442695040888963407ull;
            return (state >> 33) % (most / 2 + 1);
        };
        return one() + one();
    }
};

/// A simulation of 70 ticks a second.
struct ticking {
    world w{core::sim_clock{70}};
    schedule s;
    ext::event_bus events;
    simulation sim{w, s, events};
};

struct spread_of {
    double mean = 0, sd = 0, cv = 0;
};

spread_of spread(const std::vector<double>& v) {
    spread_of out;
    if (v.empty())
        return out;
    for (const double x : v)
        out.mean += x;
    out.mean /= static_cast<double>(v.size());
    for (const double x : v)
        out.sd += (x - out.mean) * (x - out.mean);
    out.sd = std::sqrt(out.sd / static_cast<double>(v.size()));
    out.cv = out.mean != 0 ? out.sd / out.mean : 0;
    return out;
}

/// The launcher's loop with vsync on a display that refreshes every `real` ns (stated `stated`):
/// a pass wakes `late` after a refresh, runs the ticks to the time it takes (from the display or
/// its wake), draws, and presents; the present waits for the next refresh and comes back late as
/// well, which tells the grid. Each picture's shown time (65536ths of a tick) and the refresh it
/// was shown at are returned, after the first `settle` pictures.
struct loop_run {
    std::vector<double> steps;        ///< shown time from one picture to the next, in ticks
    std::vector<double> behind_shown; ///< refresh it was shown at minus the time it shows (ms)
    bool locked = false;
};

loop_run run_loop(bool from_display, std::uint64_t real, std::uint64_t stated,
                  std::uint64_t most_late, int pictures, int settle) {
    ticking t;
    display_clock clock(t.sim);
    refresh_grid grid;
    grid.set_period(stated);
    lateness late(most_late);
    const std::uint64_t start = 1'000 * second;
    clock.start(start);
    loop_run out;
    std::int64_t last_shown = 0;
    std::uint64_t vblank = start;
    for (int i = 0; i < pictures + settle; ++i) {
        const std::uint64_t woke = vblank + late.draw();
        clock.pass(drawn_time(grid, from_display, woke));
        const std::int64_t shown = clock.shown();
        // (Drawing takes half a millisecond; the present waits for the next refresh, at which the
        // picture is shown, and comes back late.)
        const std::uint64_t began = woke + 500'000;
        vblank += real;
        const std::uint64_t back = vblank + late.draw();
        if (present_waited(began, back, grid.period()))
            grid.presented(back);
        if (i > settle) {
            out.steps.push_back(static_cast<double>(shown - last_shown) / 65536.0);
            const double shown_ms = static_cast<double>(shown) / 65536.0 * 1000.0 / 70.0;
            out.behind_shown.push_back(static_cast<double>(vblank - start) / 1e6 - shown_ms);
        }
        last_shown = shown;
    }
    out.locked = grid.locked();
    return out;
}

} // namespace

TEST(refresh_grid,
     presents_that_wait_for_the_refreshes_lock_it_and_tell_the_refresh_a_picture_is_shown_at) {
    refresh_grid grid;
    grid.set_period(sixtieth);
    EXPECT_FALSE(grid.locked());
    lateness late(3'000'000);
    const std::uint64_t first = 50 * second;
    for (int i = 0; i < refresh_grid::presents_to_lock - 1; ++i)
        grid.presented(first + sixtieth * static_cast<std::uint64_t>(i) + late.draw());
    EXPECT_FALSE(grid.locked()) << "not before enough presents";
    for (int i = refresh_grid::presents_to_lock - 1; i < 120; ++i)
        grid.presented(first + sixtieth * static_cast<std::uint64_t>(i) + late.draw());
    ASSERT_TRUE(grid.locked());
    // A pass woken a little after refresh 120 expects its picture at refresh 121; so does one
    // woken nearly half a refresh after it (the rule's edge is half a refresh from the wake).
    const std::uint64_t r120 = first + 120 * sixtieth;
    for (const std::uint64_t after : {0ull, 1'000'000ull, 4'000'000ull, 6'000'000ull}) {
        const auto at = grid.expected_display(r120 + after);
        EXPECT_NEAR(static_cast<double>(at), static_cast<double>(r120 + sixtieth), 2'000'000.0)
            << after;
        EXPECT_EQ(grid.refresh_number(r120 + after), 121);
    }
    // Refreshes in a row have numbers in a row.
    for (std::int64_t k = 121; k < 140; ++k)
        EXPECT_EQ(grid.refresh_number(first + static_cast<std::uint64_t>(k) * sixtieth + 1'500'000),
                  k + 1);
    // Forgotten, and started again by a new interval.
    grid.reset();
    EXPECT_FALSE(grid.locked());
    for (int i = 0; i < 40; ++i)
        grid.presented(first + sixtieth * static_cast<std::uint64_t>(i));
    EXPECT_TRUE(grid.locked());
    grid.set_period(second / 144);
    EXPECT_FALSE(grid.locked()) << "another display";
    grid.set_period(second / 144);
    EXPECT_EQ(grid.period(), second / 144);
    grid.set_period(0);
    EXPECT_EQ(grid.period(), sixtieth) << "an unknown interval is taken as 1/60 s";
}

TEST(refresh_grid, presents_that_come_back_at_no_refresh_do_not_lock_it) {
    // (Presents that did not wait: they come back whenever the drawing ends.)
    refresh_grid grid;
    grid.set_period(sixtieth);
    lateness anywhere(2 * sixtieth);
    std::uint64_t at = 10 * second;
    for (int i = 0; i < 600; ++i) {
        at += anywhere.draw() + 1'000'000;
        grid.presented(at);
        ASSERT_FALSE(grid.locked()) << i;
    }
    // A present that came back at once did not wait; one that took a sixteenth of a refresh did.
    EXPECT_FALSE(present_waited(1'000, 1'000 + sixtieth / 32, sixtieth));
    EXPECT_TRUE(present_waited(1'000, 1'000 + sixtieth / 16, sixtieth));
    EXPECT_FALSE(present_waited(2'000, 1'000, sixtieth));
}

TEST(refresh_grid, a_display_a_little_off_its_stated_rate_is_followed) {
    // The owner's display says 59.951 Hz and refreshes at 59.9961; another says 60 and refreshes at
    // 59.94. The grid stays locked and the refresh it expects stays within a millisecond and a
    // half of the true one (the presents come back up to 3 ms late, 1.5 on average) over ten
    // minutes.
    struct rates {
        double stated, real;
    };
    for (const auto [stated_hz, real_hz] : {rates{59.951, 59.9961}, rates{60.0, 59.94}}) {
        const auto stated = static_cast<std::uint64_t>(1e9 / stated_hz);
        const double real = 1e9 / real_hz;
        refresh_grid grid;
        grid.set_period(stated);
        lateness late(3'000'000);
        const double first = 100.0 * 1e9;
        double worst = 0;
        for (int i = 0; i < 36'000; ++i) {
            const double vblank = first + real * i;
            if (i > 200 && grid.locked()) {
                const auto woke = static_cast<std::uint64_t>(vblank) + late.draw();
                const double off =
                    static_cast<double>(grid.expected_display(woke)) - (vblank + real);
                worst = std::max(worst, std::abs(off - 1.5e6));
            }
            grid.presented(static_cast<std::uint64_t>(vblank) + late.draw());
            if (i > 200) {
                ASSERT_TRUE(grid.locked()) << stated_hz << " " << i;
            }
        }
        EXPECT_LT(worst, 1.5e6) << stated_hz << " stated, " << real_hz << " real";
    }
}

TEST(refresh_grid, a_pass_runs_the_simulation_to_the_refresh_where_it_is_known_and_asked_for) {
    refresh_grid grid;
    grid.set_period(sixtieth);
    const std::uint64_t woke = 20 * second + 1'234'567;
    EXPECT_EQ(drawn_time(grid, true, woke), woke) << "no grid yet: the wake";
    for (int i = 0; i < 60; ++i)
        grid.presented(20 * second - 60 * sixtieth + sixtieth * static_cast<std::uint64_t>(i));
    ASSERT_TRUE(grid.locked());
    EXPECT_EQ(drawn_time(grid, false, woke), woke) << "smooth motion off: the wake";
    EXPECT_EQ(drawn_time(grid, true, woke), grid.expected_display(woke));
    EXPECT_GT(drawn_time(grid, true, woke), woke) << "the refresh after the nearest is ahead";
}

TEST(refresh_grid,
     pictures_drawn_for_the_refresh_they_are_shown_at_move_evenly_however_late_the_pass_woke) {
    // The measurement for this change, on a modelled 60 Hz display with vsync, passes and
    // presents coming back 0 to 4 ms after a refresh (2 on average, sd about 1.1, as a busy
    // desktop's scheduler gives): what each picture shows goes on by 70/60 of a tick each time,
    // and is the same time behind the refresh it is shown at, taken from the display; taken from
    // the wake, both vary with it.
    const int pictures = 3'000;
    const auto woke = run_loop(false, sixtieth, sixtieth, 4'000'000, pictures, 60);
    const auto shown = run_loop(true, sixtieth, sixtieth, 4'000'000, pictures, 60);
    ASSERT_TRUE(shown.locked);
    const auto w = spread(woke.steps), s = spread(shown.steps);
    const auto wb = spread(woke.behind_shown), sb = spread(shown.behind_shown);
    std::printf("[ measure  ] from the wake:    step %.4f ticks, sd %.4f (cv %.4f); behind the "
                "refresh shown %.2f ms, sd %.3f\n",
                w.mean, w.sd, w.cv, wb.mean, wb.sd);
    std::printf("[ measure  ] from the display: step %.4f ticks, sd %.4f (cv %.4f); behind the "
                "refresh shown %.2f ms, sd %.3f\n",
                s.mean, s.sd, s.cv, sb.mean, sb.sd);
    EXPECT_NEAR(w.mean, 70.0 / 60.0, 0.001);
    EXPECT_NEAR(s.mean, 70.0 / 60.0, 0.001);
    EXPECT_GT(w.cv, 0.05) << "the wake's lateness is in the steps";
    EXPECT_LT(s.cv, 0.01) << "the steps are even";
    EXPECT_GT(wb.sd, 0.8);
    EXPECT_LT(sb.sd, 0.3) << "a steady time behind the refresh it is shown at";
    for (const double step : shown.steps)
        ASSERT_NEAR(step, 70.0 / 60.0, 0.05);
}

TEST(refresh_grid, a_missed_refresh_shows_its_step_and_the_pictures_go_on_evenly) {
    // A present that comes back two refreshes on (a missed refresh) is still on the grid: the
    // next picture is expected a refresh later, shows twice the step, and the ones after go on as
    // before.
    ticking t;
    display_clock clock(t.sim);
    refresh_grid grid;
    grid.set_period(sixtieth);
    lateness late(3'000'000);
    const std::uint64_t start = 500 * second;
    clock.start(start);
    std::uint64_t vblank = start;
    std::vector<double> steps;
    std::vector<int> refreshes;
    std::int64_t last = 0;
    for (int i = 0; i < 400; ++i) {
        const std::uint64_t woke = vblank + late.draw();
        clock.pass(drawn_time(grid, true, woke));
        const int gone = i % 50 == 49 ? 2 : 1;
        if (i > 100) {
            steps.push_back(static_cast<double>(clock.shown() - last) / 65536.0);
            refreshes.push_back(gone); // (the refreshes until the next picture)
        }
        last = clock.shown();
        vblank += sixtieth * static_cast<std::uint64_t>(gone);
        grid.presented(vblank + late.draw());
    }
    ASSERT_TRUE(grid.locked());
    // (A picture after a miss shows the two refreshes it covered.)
    for (std::size_t i = 1; i < steps.size(); ++i)
        ASSERT_NEAR(steps[i], 70.0 / 60.0 * refreshes[i - 1], 0.05) << i;
}
