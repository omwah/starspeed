// A long seeded random walk through The Long Ebb's menus, chart, talks and trades: keys are pressed
// at random, talks are opened and answered at random, and cockpits that open are left. Nothing may
// crash, no Lua error may switch the game's script off, and the walk must not stay on one screen.
#include "games/common/campaign/campaign.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <chrono>
#include <cstddef>
#include <gtest/gtest.h>
#include <random>
#include <set>
#include <string>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The keys a player presses on these screens.
constexpr const char* walk_keys[] = {"key:up",    "key:down",   "key:left",
                                     "key:right", "key:return", "key:escape",
                                     "key:space", "key:e",      "key:tab"};

} // namespace

TEST(long_ebb_smoke, a_random_walk_of_keys_and_talks_neither_crashes_nor_sticks) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto started = std::chrono::steady_clock::now();
    play game("starspeed_long_ebb_smoke");
    ASSERT_TRUE(game.begin());
    std::mt19937 dice(20260101);
    const auto roll = [&](std::size_t n) { return static_cast<std::size_t>(dice() % n); };
    std::set<std::string> seen;
    std::size_t deepest = 0;
    testing::internal::CaptureStderr();
    int steps = 0;
    for (; steps < 1200; ++steps) {
        auto& screens = game.run.session->screens();
        if (screens.top() == nullptr)
            break;
        seen.insert(game.walk->screen_name());
        if (auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screens.top())) {
            // (A fleet met on a journey: a fight is left, as the ship is let go.)
            (void)cockpit;
            screens.pop();
            game.walk->run_ticks(2);
            continue;
        }
        if (game.walk->screen_name() == "ending")
            break;
        const auto action = screens.size() >= 4 ? 2 : roll(12);
        switch (action) {
        case 0: // a talk with a people, answered at random
            if (game.talk_with(static_cast<int>(2 + roll(4)))) {
                for (int line = 0; line < 8 && game.talk(); ++line) {
                    const auto* const state = game.talk()->runner().current();
                    if (!state)
                        break;
                    const std::size_t count =
                        state->continue_to.empty()
                            ? game.talk()->runner().lines().size() + state->choices.size()
                            : 1;
                    if (count == 0)
                        break;
                    game.talk()->pick(roll(count));
                    game.walk->run_ticks(6);
                }
            }
            break;
        case 1: // the chart, and a system picked on it
            if (game.walk->screen_name() != "chart")
                if (auto chart = game.run.game->make_named("chart", {}))
                    screens.push(std::move(chart));
            break;
        default:
            press(*game.walk, walk_keys[roll(sizeof(walk_keys) / sizeof(walk_keys[0]))]);
            break;
        }
        game.walk->run_ticks(1 + roll(4));
        deepest = std::max(deepest, screens.size());
    }
    const auto errors = testing::internal::GetCapturedStderr();
    EXPECT_EQ(errors.find("switched off"), std::string::npos) << errors;
    EXPECT_GE(seen.size(), 3u) << "the walk stayed on too few screens";
    EXPECT_LE(deepest, 8u) << "screens pile up";
    EXPECT_GT(steps, 200) << "the walk ended early";
    const auto seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started);
    EXPECT_LT(seconds.count(), 20.0);
}
