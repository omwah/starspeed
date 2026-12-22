// Each frame of the original games' cockpit held for 4 refreshes at 60 Hz, on a clock the test
// moves by hand (no sleeps). The launcher's loop with vsync is modelled: a pass at every refresh,
// woken some time after it, runs the ticks (the original's frames come every 4 counted ticks of a
// clock that skips one tick in 7, as combat_screen::run_clock counts them), draws a new picture or
// presents the last one again as the cadence says, and the present is shown at the next refresh.
// The refreshes each frame stays on the display are measured with the cadence and without it (as
// the loop presented before), at every phase of the ticks against the refreshes, at 60 Hz and at
// rates a little off it; at other rates nothing is held.
#include "dos16/sim/frame_cadence.h"
#include "sim/display_clock.h"
#include "sim/refresh_grid.h"
#include "sim/schedule.h"
#include "sim/simulation.h"
#include "sim/world.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <gtest/gtest.h>
#include <map>
#include <string>
#include <vector>

using namespace starspeed;
using namespace starspeed::sim;

namespace {

constexpr std::uint64_t second = 1'000'000'000;

/// A lateness of 0 to `most` ns that varies from call to call, the same in every run.
struct lateness {
    std::uint64_t state = 987654321;
    std::uint64_t most;
    explicit lateness(std::uint64_t m) : most(m) {}
    std::uint64_t draw() {
        if (most == 0)
            return 0;
        const auto one = [this] {
            state = state * 6364136223846793005ull + 1442695040888963407ull;
            return (state >> 33) % (most / 2 + 1);
        };
        return one() + one();
    }
};

/// A simulation of 70 ticks a second whose ticks make the original's frames: one tick in 7 is
/// skipped by the game's clock, and a frame comes every 4 of the others (combat_screen's
/// `ticks_per_skip` and `ticks_per_frame`).
struct fight_ticks {
    world w{core::sim_clock{70}};
    schedule s;
    ext::event_bus events;
    simulation sim{w, s, events};
    int skip = 0, clock = 0;
    std::uint64_t frames = 0;
    fight_ticks() {
        s.add("fight", [this](world&) {
            if (++skip >= 7)
                skip = 0;
            else if (++clock >= 4) {
                clock = 0;
                ++frames;
            }
        });
    }
};

struct cadence_run {
    std::map<int, int> holds; ///< refreshes a frame stayed: how many frames did
    int dropped = 0;          ///< frames never shown
    int most_late = 0;        ///< the most refreshes a frame was shown after the first it could be
    bool held = false;        ///< the cadence was kept
    double cv = 0;            ///< of the holds
    std::string pattern;      ///< the first holds, as digits
};

/// The loop at `real_hz` (stated `stated_hz`) for `seconds`, the ticks set going `phase` ns after a
/// refresh; with `cadence_on` as the launcher has it now, without as it presented before; with
/// `from_display` (smooth motion on) the ticks run to the expected refresh, else to the wake.
cadence_run run(double real_hz, double stated_hz, std::uint64_t phase, bool cadence_on,
                bool from_display, int seconds = 60, std::uint64_t most_late = 3'000'000) {
    fight_ticks f;
    display_clock clock(f.sim);
    refresh_grid grid;
    pass_clock run_to;
    grid.set_period(static_cast<std::uint64_t>(1e9 / stated_hz));
    frame_cadence cadence;
    lateness late(most_late);
    const double real = 1e9 / real_hz;
    const double first = 1'000.0 * 1e9;
    clock.start(static_cast<std::uint64_t>(first) + phase);
    std::uint64_t held = 0;
    bool kept = false;
    std::vector<std::uint64_t> shown;     // the frame on the display at each refresh
    std::vector<std::int64_t> could_show; // the first refresh each frame could have been shown at
    cadence_run out;
    const int refreshes = static_cast<int>(real_hz * seconds);
    for (int k = 0; k < refreshes; ++k) {
        const auto vblank = static_cast<std::uint64_t>(first + real * k);
        const std::uint64_t woke = vblank + late.draw();
        clock.pass(run_to.next(woke, drawn_time(grid, from_display, woke), grid.period()));
        const std::uint64_t made = f.frames;
        while (could_show.size() < made + 1)
            could_show.push_back(k + 1);
        const bool cadenced = cadence_on && grid.locked(woke) && held_refreshes(grid.period()) > 0;
        if (!cadenced) {
            cadence.reset();
            kept = false;
        } else {
            out.held = true;
        }
        const bool fresh = !cadenced || cadence.draws_new(grid.refresh_number(woke), made) || !kept;
        if (fresh) {
            held = made;
            kept = cadenced;
        }
        // (Shown at the next refresh; only once the grid is locked, for both runs alike.)
        if (k > 120)
            shown.push_back(held);
        const auto back = static_cast<std::uint64_t>(first + real * (k + 1)) + late.draw();
        if (present_waited(woke + 400'000, back, grid.period()))
            grid.presented(back);
    }
    // The runs of each frame on the display (the first and the last cut short, left out).
    std::vector<int> holds;
    std::size_t at = 0;
    while (at < shown.size() && shown[at] == shown[0])
        ++at;
    for (std::size_t i = at; i < shown.size();) {
        std::size_t j = i;
        while (j < shown.size() && shown[j] == shown[i])
            ++j;
        if (j == shown.size())
            break;
        holds.push_back(static_cast<int>(j - i));
        if (shown[j] != shown[i] + 1)
            out.dropped += static_cast<int>(shown[j] - shown[i] - 1);
        // (Shown at refresh 121 + j; it could have been at could_show.)
        const std::int64_t at_refresh = 121 + static_cast<std::int64_t>(j) + 1;
        out.most_late =
            std::max(out.most_late, static_cast<int>(at_refresh - could_show[shown[j]]));
        i = j;
    }
    double mean = 0, sd = 0;
    for (const int h : holds) {
        ++out.holds[h];
        mean += h;
    }
    mean /= static_cast<double>(holds.size());
    for (const int h : holds)
        sd += (h - mean) * (h - mean);
    out.cv = std::sqrt(sd / static_cast<double>(holds.size())) / mean;
    for (std::size_t i = 0; i < holds.size() && i < 24; ++i)
        out.pattern += std::to_string(holds[i]);
    return out;
}

std::string told(const cadence_run& r) {
    std::string s;
    for (const auto& [h, n] : r.holds)
        s += std::to_string(h) + ":" + std::to_string(n) + " ";
    char tail[160];
    std::snprintf(tail, sizeof tail, "cv %.3f, dropped %d, at most %d late, %s...", r.cv, r.dropped,
                  r.most_late, r.pattern.c_str());
    return s + tail;
}

} // namespace

TEST(frame_cadence, four_refreshes_a_frame_only_at_sixty_hertz) {
    EXPECT_EQ(held_refreshes(second / 60), 4);
    EXPECT_EQ(held_refreshes(0), 0) << "a rate not known is not taken as 60 Hz here";
    EXPECT_EQ(held_refreshes(static_cast<std::uint64_t>(1e9 / 59.951)), 4);
    EXPECT_EQ(held_refreshes(static_cast<std::uint64_t>(1e9 / 60.4)), 4);
    EXPECT_EQ(held_refreshes(static_cast<std::uint64_t>(1e9 / 59.6)), 4);
    for (const double hz : {144.0, 120.0, 75.0, 70.0, 59.0, 61.0, 50.0, 30.0})
        EXPECT_EQ(held_refreshes(static_cast<std::uint64_t>(1e9 / hz)), 0) << hz;
}

TEST(frame_cadence, a_new_frame_waits_for_its_refresh_and_one_that_comes_late_is_shown_at_once) {
    frame_cadence c;
    EXPECT_TRUE(c.draws_new(100, 0)) << "the first picture";
    EXPECT_TRUE(c.draws_new(101, 0)) << "the same frame: drawn again (what else changed shows)";
    // Frame 1 comes at 103, a refresh before its own (4 after frame 0's 100): it waits for 104.
    EXPECT_FALSE(c.draws_new(103, 1));
    EXPECT_TRUE(c.draws_new(104, 1));
    // Frame 2 comes at 109 (5 after 104): shown at once.
    EXPECT_TRUE(c.draws_new(105, 1));
    EXPECT_TRUE(c.draws_new(108, 1));
    EXPECT_TRUE(c.draws_new(109, 2));
    // Frame 3 comes at 111, 2 refreshes before its own: a refresh sooner, at 112 (a hold of 3).
    EXPECT_FALSE(c.draws_new(111, 3));
    EXPECT_TRUE(c.draws_new(112, 3));
    // Two frames come while waiting: the newer is shown at the refresh due.
    EXPECT_FALSE(c.draws_new(115, 4));
    EXPECT_TRUE(c.draws_new(116, 5));
    // A number not after the last is taken as the next refresh: frame 6, at 117, 3 before its
    // own, is shown at 119.
    EXPECT_FALSE(c.draws_new(116, 6));
    EXPECT_FALSE(c.draws_new(116, 6));
    EXPECT_TRUE(c.draws_new(116, 6)) << "the third pass after 116";
    // A screen that counts again from fewer frames is shown at once; so after a reset.
    EXPECT_TRUE(c.draws_new(130, 2));
    EXPECT_FALSE(c.draws_new(131, 3));
    c.reset();
    EXPECT_TRUE(c.draws_new(132, 3));
}

TEST(frame_cadence, at_sixty_hertz_every_frame_is_held_four_refreshes_at_every_phase) {
    // The measurement for this change: at 60.000 Hz, for each phase of the ticks against the
    // refreshes (0 to 16 ms by 1) and smooth motion on and off, a minute of frames. Before, the
    // frames stayed 3, 4 or 5 refreshes by the phase; with the cadence each stays 4, none is
    // dropped and none is shown more than 2 refreshes after it could have been.
    std::map<int, int> before_all, after_all;
    double worst_before = 0;
    for (const bool smooth : {true, false})
        for (std::uint64_t phase = 0; phase < 17'000'000; phase += 1'000'000) {
            const auto before = run(60.0, 60.0, phase, false, smooth);
            const auto after = run(60.0, 60.0, phase, true, smooth);
            for (const auto& [h, n] : before.holds)
                before_all[h] += n;
            for (const auto& [h, n] : after.holds)
                after_all[h] += n;
            worst_before = std::max(worst_before, before.cv);
            if (phase % 4'000'000 == 0)
                std::printf("[ measure  ] 60 Hz, smooth %s, phase %2d ms: before %s\n"
                            "[ measure  ]                             after  %s\n",
                            smooth ? "on " : "off", static_cast<int>(phase / 1'000'000),
                            told(before).c_str(), told(after).c_str());
            ASSERT_TRUE(after.held);
            // (With smooth motion off a pass's lateness may put a frame's tick a refresh on, once
            // in a long while: that frame is shown at once and the one before is held 5, and the
            // cadence goes on from there.)
            int others = 0;
            for (const auto& [h, n] : after.holds)
                if (h != 4)
                    others += n;
            ASSERT_LE(others, smooth ? 0 : 2) << told(after);
            ASSERT_EQ(after.dropped, 0);
            ASSERT_LE(after.most_late, 1 + frame_cadence::most_wait) << told(after);
            ASSERT_EQ(before.dropped, 0);
        }
    std::string b, a;
    for (const auto& [h, n] : before_all)
        b += std::to_string(h) + ":" + std::to_string(n) + " ";
    for (const auto& [h, n] : after_all)
        a += std::to_string(h) + ":" + std::to_string(n) + " ";
    std::printf("[ measure  ] all phases, before: %s(worst cv %.3f); after: %s\n", b.c_str(),
                worst_before, a.c_str());
    EXPECT_GT(before_all[3] + before_all[5], 0) << "the uneven holds this takes off";
}

TEST(frame_cadence, a_display_a_little_off_sixty_hertz_keeps_four_with_a_rare_three_or_five) {
    // The owner's display (59.951 stated, 59.9961 real), one at 59.951 and one at 60.05: five
    // minutes each. Frames come 15 a second, refreshes a little slower or faster than 60: a hold
    // of 3 (slower) or 5 (faster) now and then keeps the cadence with the frames.
    struct rates {
        double real, stated;
    };
    for (const auto [real, stated] :
         {rates{59.9961, 59.951}, rates{59.951, 59.951}, rates{60.05, 60.05}}) {
        const auto before = run(real, stated, 7'000'000, false, true, 300);
        const auto after = run(real, stated, 7'000'000, true, true, 300);
        std::printf("[ measure  ] %.4f Hz (stated %.3f), 5 min: before %s\n"
                    "[ measure  ]                               after  %s\n",
                    real, stated, told(before).c_str(), told(after).c_str());
        ASSERT_TRUE(after.held);
        EXPECT_EQ(after.dropped, 0);
        const int frames = after.holds.count(4) ? after.holds.at(4) : 0;
        int others = 0;
        for (const auto& [h, n] : after.holds)
            if (h != 4)
                others += n;
        // (A refresh's drift each way is about (60 - real) * 300 s refreshes: some 15 at 59.951.)
        const double drift = std::abs(60.0 - real) * 300.0;
        EXPECT_LE(others, static_cast<int>(drift) + 2) << told(after);
        EXPECT_GT(frames, 4'000);
        EXPECT_LE(after.most_late, 1 + frame_cadence::most_wait) << told(after);
        EXPECT_LT(after.cv, before.cv + 1e-9);
    }
}

TEST(frame_cadence,
     at_other_rates_and_before_the_refreshes_are_known_frames_are_shown_as_they_come) {
    for (const double hz : {144.0, 120.0, 75.0, 50.0}) {
        const auto before = run(hz, hz, 3'000'000, false, true, 20);
        const auto after = run(hz, hz, 3'000'000, true, true, 20);
        EXPECT_FALSE(after.held) << hz;
        EXPECT_EQ(told(before), told(after)) << hz;
    }
    // Presents that come back anywhere (no vsync to speak of): the grid never locks.
    const auto loose = run(60.0, 60.0, 3'000'000, true, true, 20, 40'000'000);
    EXPECT_FALSE(loose.held);
}

TEST(frame_cadence, another_screen_starts_the_cadence_again_whatever_its_count) {
    frame_cadence c;
    EXPECT_TRUE(c.draws_new(10, 5, 1));
    EXPECT_FALSE(c.draws_new(11, 6, 1)) << "frame 6 of screen 1 waits for 14";
    // The cockpit replaced by another screen whose count is above the last shown: drawn at once,
    // and its frames held from there.
    EXPECT_TRUE(c.draws_new(12, 40, 2));
    EXPECT_FALSE(c.draws_new(15, 41, 2));
    EXPECT_TRUE(c.draws_new(16, 41, 2));
}
