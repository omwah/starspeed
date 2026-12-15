// The mouse steering a fight of The Long Ebb under the quick controls, through the whole game: the
// tug turns in every frame of a slow drag (the movement is counted finely, a pixel never lost), the
// same pointer at the same ticks flies the fight to the same world, and a frame turns by what the
// pointer moved in its ticks however the movement was split among them.
#include "games/common/screens/screens.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// A new game's fight under the quick controls, with the fleet taken far off and held still and the
/// tug standing at the middle.
struct mouse_fight {
    explicit mouse_fight(const char* saves) : run(fresh_dir(saves)) {}

    ::testing::AssertionResult open() {
        if (auto ok = run.start(); !ok)
            return ok;
        run.preferences->change([](settings::settings& s) {
            s.controls.flight = "quick";
            s.controls.mouse_speed = 1.25;
        });
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !press(*walk, "key:return") ||
            walk->screen_name() != "talk" || !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "the game does not begin";
        auto screen = run.game->make_combat(2, 1, false);
        cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!cockpit)
            return ::testing::AssertionFailure() << "no fight";
        run.session->screens().push(std::move(screen));
        walk->run_ticks(4);
        auto& w = wide_world_of(*cockpit);
        int apart = 0;
        for (int i = 2; i < w.count; ++i)
            if (w.bodies[static_cast<std::size_t>(i)].category == 5) {
                put_body(w, i, 900000 + 1000 * apart++, 900000, 0);
                auto& b = w.bodies[static_cast<std::size_t>(i)];
                b.speed = b.top_speed = b.want_speed = b.accel = b.turn_rate = 0;
            }
        put_body(w, 0, 0, 0, 0);
        turn_body(w, 0, 0, 0, 0);
        w.bodies[0].speed = w.bodies[0].want_speed = 0;
        point(x);
        walk->run_ticks(1);
        return ::testing::AssertionSuccess();
    }
    void point(int at) { walk->feed({input::input_event::kind::pointer, {}, false, at, 300}); }
    /// One tick, the pointer seen at `places` first; whether a frame of the fight ran in it.
    bool tick(const std::vector<int>& places = {}) {
        for (const int at : places)
            point(at);
        const int before = cockpit->frames();
        walk->run_ticks(1);
        return cockpit->frames() != before;
    }
    std::uint16_t heading() const {
        return static_cast<std::uint16_t>(cockpit->sim().at(0).heading);
    }
    std::uint64_t hash() const { return wide_world_of(*cockpit).hash(); }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    games::screens::combat_screen* cockpit = nullptr;
    int x = 400;
};

/// The pointer's place at the `t`th tick of a drag: right at about 4.3 pixels a tick, with some
/// shake of the hand.
int dragged(int t) {
    return 400 + t * 43 / 10 + (t * 31 % 5) - 2;
}

} // namespace

TEST(long_ebb_mouse, a_slow_drag_turns_the_tug_in_every_frame) {
    SKIP_WITHOUT_LARGE_FILES();
    mouse_fight fight("starspeed_long_ebb_mouse_slow");
    ASSERT_TRUE(fight.open());
    // A pixel every second tick (35 pixels a second): in whole units of steering, a frame of four
    // or five ticks would not have one, and the tug would turn a frame and stand for the next ones.
    int frames = 0, turned = 0;
    std::uint16_t before = fight.heading();
    for (int t = 1; t <= 280; ++t) {
        if (!fight.tick(t % 2 == 0 ? std::vector<int>{fight.x += 1} : std::vector<int>{}))
            continue;
        ++frames;
        // (The frame turns by what the pointer moved in the frame before it.)
        if (frames > 2) {
            EXPECT_NE(fight.heading(), before) << "frame " << frames;
            turned += fight.heading() != before;
        }
        before = fight.heading();
    }
    EXPECT_GT(frames, 50);
    EXPECT_EQ(turned, frames - 2);
}

TEST(long_ebb_mouse, the_same_pointer_at_the_same_ticks_flies_the_same_fight) {
    SKIP_WITHOUT_LARGE_FILES();
    // Each tick the pointer at its place; the same again; and each frame's places all seen by the
    // first tick of the frame (a 60 Hz loop gives a pass's movement to the first tick it runs).
    const auto fly = [](const char* saves, bool grouped, std::vector<int>* frame_ends,
                        std::vector<std::uint64_t>* hashes) {
        mouse_fight fight(saves);
        if (!fight.open())
            return false;
        std::vector<int> ends;
        if (grouped)
            ends = *frame_ends;
        std::size_t next_end = 0;
        int from = 1;
        for (int t = 1; t <= 400; ++t) {
            std::vector<int> places;
            if (!grouped)
                places = {dragged(t)};
            else if (t == from && next_end < ends.size())
                for (int k = from; k <= ends[next_end]; ++k)
                    places.push_back(dragged(k));
            const bool frame = fight.tick(places);
            if (!grouped && frame && frame_ends)
                frame_ends->push_back(t);
            if (grouped && next_end < ends.size() && t == ends[next_end]) {
                ++next_end;
                from = t + 1;
            }
            if (frame)
                hashes->push_back(fight.hash());
        }
        return true;
    };
    std::vector<int> ends;
    std::vector<std::uint64_t> first, again, grouped;
    ASSERT_TRUE(fly("starspeed_long_ebb_mouse_first", false, &ends, &first));
    ASSERT_TRUE(fly("starspeed_long_ebb_mouse_again", false, nullptr, &again));
    ASSERT_GT(ends.size(), 50u);
    EXPECT_EQ(first, again);
    // (Grouped: the places of the ticks of a frame that ended at `ends[i]` are seen by the tick
    // after the frame before it ended.)
    ASSERT_TRUE(fly("starspeed_long_ebb_mouse_grouped", true, &ends, &grouped));
    EXPECT_EQ(grouped, first);
}
