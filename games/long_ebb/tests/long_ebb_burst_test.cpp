// How a destroyed ship is shown in The Long Ebb's fights: the burst the pack's
// rules/fight_effects.json gives for a body of its size plays where the ship was (small flashes on
// a large hull, the flash, the shell of gas, the pieces and the sparks), goes on with the ship's
// velocity, and ends. That a burst is only drawn (the fight's objects and its random numbers are
// the same with and without one) is in tests/unit/hit_effects_test.cpp, and the pins of the
// game's fights hold it for the game.
#include "content/content.h"
#include "formats/modern/png.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The view's window in the cockpit's picture (1920 x 1080): what is compared and counted.
constexpr int view_left = 160, view_top = 40, view_right = 1760, view_bottom = 640;

/// What of the view is lit: how many pixels, and the middle of them across and down.
struct lit_pixels {
    int count = 0;
    int mean_x = 0;
    int mean_y = 0;
};

/// A new game with a fight open in which one ship of the fleet stands ahead of the tug.
struct staged_fight {
    explicit staged_fight(const std::string& saves) : run(fresh_dir(saves.c_str())) {}

    /// Opens the fight against `species` and stands its first ship `away` units ahead of the tug
    /// and `up` units above its line of sight; the fleet's other ships are put far behind.
    /// @return what went wrong, or success.
    ::testing::AssertionResult begin(int species, int level, int away, int up = 0) {
        // (What is counted is the burst: the mark moves to the next ship as one is destroyed.)
        without_target_mark(run);
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !press(*walk, "key:return") ||
            walk->screen_name() != "talk" || !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "a new game does not open the chart";
        auto made = run.game->make_combat(species, level, false);
        screen = dynamic_cast<games::screens::combat_screen*>(made.get());
        if (!screen)
            return ::testing::AssertionFailure() << "the fight is not a cockpit";
        run.session->screens().push(std::move(made));
        walk->run_ticks(8);
        auto& world = wide_world_of(*screen);
        auto& tug = world.bodies[0];
        tug.speed = tug.want_speed = 0;
        tug.drift = {};
        tug.spin = {};
        int behind = 0;
        for (int i = 2; i < world.count; ++i) {
            auto& o = world.bodies[static_cast<std::size_t>(i)];
            if (o.category != 5 || o.owner != species || o.state() == 0)
                continue;
            // (The nose is the second column of the attitude, Q30.)
            const auto along = [&](std::size_t row, std::int64_t far) {
                return static_cast<std::int32_t>((far * fine_units * tug.facing[row]) >> 30);
            };
            if (victim < 0) {
                victim = i;
                // (The tug's up is the third column.)
                o.at = {tug.at.x + along(1, away) + along(2, up),
                        tug.at.y + along(4, away) + along(5, up),
                        tug.at.z + along(7, away) + along(8, up)};
                o.speed = o.want_speed = 0;
                o.drift = {};
            } else {
                ++behind;
                o.at = {tug.at.x - along(1, 400000 + 50000 * behind),
                        tug.at.y - along(4, 400000 + 50000 * behind),
                        tug.at.z - along(7, 400000 + 50000 * behind)};
            }
            o.previous = o.at;
        }
        if (victim < 0)
            return ::testing::AssertionFailure() << "the fleet has no ship";
        return ::testing::AssertionSuccess();
    }

    /// Destroys the ship ahead, as a blow that took the last of its hull does, while it moves to
    /// the tug's right at `drift` units a frame.
    void destroy(int drift = 0) {
        auto& world = wide_world_of(*screen);
        const auto& tug = world.bodies[0];
        auto& o = world.bodies[static_cast<std::size_t>(victim)];
        // (The tug's right is the first column of its attitude, Q30.)
        const auto across = [&](std::size_t row) {
            return static_cast<std::int32_t>((std::int64_t{drift} * fine_units * tug.facing[row]) >>
                                             30);
        };
        o.speed = 0;
        o.drift = {across(0), across(3), across(6)};
        world.explode(victim);
        world.remove(victim);
    }

    /// One frame of the fight: the game's clock ticked until the fight has moved on (a frame is
    /// four ticks, and the clock misses one tick in seven).
    void frame() {
        const auto before = screen->sim().hash();
        for (int tick = 0; tick < 8 && screen->sim().hash() == before; ++tick)
            walk->run_ticks(1);
    }

    /// The view now: one byte to a pixel, whether it is brighter than a dim star.
    std::vector<std::uint8_t> view() {
        const auto& picture = walk->picture();
        std::vector<std::uint8_t> out;
        if (picture.format != content::pixel_format::rgba8 || picture.width < view_right ||
            picture.height < view_bottom)
            return out;
        out.reserve(static_cast<std::size_t>((view_right - view_left) * (view_bottom - view_top)));
        for (int y = view_top; y < view_bottom; ++y)
            for (int x = view_left; x < view_right; ++x) {
                const auto* const at =
                    &picture.pixels[(static_cast<std::size_t>(y) *
                                         static_cast<std::size_t>(picture.width) +
                                     static_cast<std::size_t>(x)) *
                                    4];
                out.push_back(at[0] > 40 || at[1] > 40 || at[2] > 40);
            }
        return out;
    }

    /// Writes the picture now into the directory a person names by EBB_BURST_FRAMES, as
    /// `<name>_<frame>.png` (nothing when it is not set).
    void keep(const char* name, int frame) {
        const char* const dir = std::getenv("EBB_BURST_FRAMES");
        if (!dir)
            return;
        char file[64];
        std::snprintf(file, sizeof file, "/%s_%03d.png", name, frame);
        if (const auto png = formats::encode_png(walk->picture()))
            std::ofstream(std::string(dir) + file, std::ios::binary)
                .write(reinterpret_cast<const char*>(png->data()),
                       static_cast<std::streamsize>(png->size()));
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    games::screens::combat_screen* screen = nullptr;
    int victim = -1;
};

/// What of `view` is lit that is not lit in `rest` (the same view with nothing in it but stars).
lit_pixels over(const std::vector<std::uint8_t>& view, const std::vector<std::uint8_t>& rest) {
    lit_pixels out;
    std::int64_t sum = 0, down = 0;
    const int wide = view_right - view_left;
    for (std::size_t k = 0; k < view.size() && k < rest.size(); ++k)
        if (view[k] && !rest[k]) {
            ++out.count;
            sum += static_cast<int>(k % static_cast<std::size_t>(wide));
            down += static_cast<int>(k / static_cast<std::size_t>(wide));
        }
    if (out.count > 0) {
        out.mean_x = static_cast<int>(sum / out.count);
        out.mean_y = static_cast<int>(down / out.count);
    }
    return out;
}

/// A ship of `species` destroyed `away` units ahead while it moves at `drift`: the view of each
/// of `frames` frames after, and of the empty sky when all is over.
struct ended {
    std::vector<std::vector<std::uint8_t>> views;
    std::vector<std::uint8_t> ship, rest;
};
::testing::AssertionResult end_of(const std::string& name, int species, int away, int drift,
                                  int frames, ended& out) {
    staged_fight fight("starspeed_long_ebb_burst_" + name);
    if (auto ok = fight.begin(species, 1, away); !ok)
        return ok;
    fight.frame();
    out.ship = fight.view();
    fight.destroy(drift);
    for (int f = 0; f < frames; ++f) {
        fight.frame();
        out.views.push_back(fight.view());
    }
    for (int f = 0; f < 30; ++f)
        fight.frame();
    out.rest = fight.view();
    if (out.rest.empty())
        return ::testing::AssertionFailure() << "the cockpit's picture is not as the test takes it";
    return ::testing::AssertionSuccess();
}

/// The frames of a ship's end, kept as pictures for a person to look at (EBB_BURST_FRAMES). With
/// a `radius` the ship ends as a body of that size does (a missile's is 25).
void film(const char* name, int species, int away, int drift, int frames, int radius = 0) {
    staged_fight fight(std::string("starspeed_long_ebb_burst_film_") + name);
    ASSERT_TRUE(fight.begin(species, 1, away));
    fight.frame();
    fight.keep(name, 0);
    if (radius > 0)
        wide_world_of(*fight.screen).bodies[static_cast<std::size_t>(fight.victim)].radius = radius;
    fight.destroy(drift);
    for (int f = 1; f <= frames; ++f) {
        fight.frame();
        fight.keep(name, f);
    }
}

} // namespace

TEST(long_ebb_burst,
     a_ships_flash_and_burst_are_where_the_ship_is_drawn_above_and_below_the_sight) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const int up : {1300, -1300}) {
        SCOPED_TRACE(up);
        const std::string name = up > 0 ? "place_above" : "place_below";
        staged_fight fight("starspeed_long_ebb_burst_" + name);
        ASSERT_TRUE(fight.begin(4, 1, 6000, up));
        // (The victim is held where it was stood: its fleet would fly it off before its burst,
        // which is looked for where the ship was first drawn.)
        auto& held = wide_world_of(*fight.screen).bodies[static_cast<std::size_t>(fight.victim)];
        held.speed = held.want_speed = held.top_speed = held.accel = 0;
        fight.frame();
        const auto ship_view = fight.view();
        fight.keep((name + "_ship").c_str(), 0);
        // A blow the world tells of, on the ship's middle.
        games::combat::strike blow;
        blow.victim = fight.victim;
        blow.damage = 40;
        wide_world_of(*fight.screen).strikes.push_back(blow);
        fight.frame();
        const auto struck_view = fight.view();
        fight.keep((name + "_hit").c_str(), 0);
        for (int f = 0; f < 30; ++f)
            fight.frame();
        fight.destroy();
        fight.frame();
        const auto burst_view = fight.view();
        fight.keep((name + "_burst").c_str(), 0);
        for (int f = 0; f < 40; ++f)
            fight.frame();
        const auto rest = fight.view();
        const auto ship = over(ship_view, rest);
        const auto flash = over(struck_view, ship_view);
        const auto burst = over(burst_view, rest);
        ASSERT_GT(ship.count, 40);
        ASSERT_GT(flash.count, 20);
        ASSERT_GT(burst.count, 400);
        // (The ship is well off the middle row, so a place squashed toward it would be far off.)
        ASSERT_GT(std::abs(ship.mean_y - (view_bottom - view_top) / 2), 120);
        EXPECT_NEAR(flash.mean_x, ship.mean_x, 16);
        EXPECT_NEAR(flash.mean_y, ship.mean_y, 16);
        EXPECT_NEAR(burst.mean_x, ship.mean_x, 16);
        EXPECT_NEAR(burst.mean_y, ship.mean_y, 16);
    }
}

TEST(long_ebb_burst, a_hammer_breaks_up_with_small_flashes_a_flash_a_shell_and_pieces_and_is_gone) {
    SKIP_WITHOUT_LARGE_FILES();
    ended hammer;
    ASSERT_TRUE(end_of("hammer", 3, 9000, 0, 44, hammer));
    const auto lit = [&](int frame) {
        return over(hammer.views[static_cast<std::size_t>(frame)], hammer.rest).count;
    };
    const int ship = over(hammer.ship, hammer.rest).count;
    ASSERT_GT(ship, 500) << "the hammer is in view before its end";
    // Three frames of small flashes where the hull was, then the flash, far larger than the hull.
    for (int f = 0; f < 3; ++f) {
        EXPECT_GT(lit(f), 50) << f;
        EXPECT_LT(lit(f), 20 * ship) << f;
    }
    EXPECT_GT(lit(3), 30 * ship) << "the flash";
    // It is gone within three frames: what is left is thin (a shell, sparks and pieces).
    EXPECT_LT(lit(6), lit(3) / 8);
    EXPECT_GT(lit(6), 300);
    // The pieces fly on for two seconds and more, and then nothing is left of it.
    EXPECT_GT(lit(30), 100);
    EXPECT_EQ(lit(43), 0) << "the burst lasts 42 frames";
}

TEST(long_ebb_burst, a_skiff_has_a_smaller_and_shorter_burst_and_no_small_flashes) {
    SKIP_WITHOUT_LARGE_FILES();
    ended skiff;
    ASSERT_TRUE(end_of("skiff", 4, 3000, 0, 28, skiff));
    const auto lit = [&](int frame) {
        return over(skiff.views[static_cast<std::size_t>(frame)], skiff.rest).count;
    };
    const int ship = over(skiff.ship, skiff.rest).count;
    ASSERT_GT(ship, 200);
    EXPECT_GT(lit(0), 10 * ship) << "the flash comes at once";
    EXPECT_LT(lit(3), lit(0) / 8);
    EXPECT_GT(lit(12), 30);
    EXPECT_EQ(lit(27), 0) << "the burst lasts 26 frames";
}

TEST(long_ebb_burst, a_kites_burst_goes_on_with_the_velocity_the_kite_had) {
    SKIP_WITHOUT_LARGE_FILES();
    ended still, moving;
    ASSERT_TRUE(end_of("kite_still", 2, 5000, 0, 34, still));
    ASSERT_TRUE(end_of("kite_moving", 2, 5000, 40, 34, moving));
    const auto at_rest = over(still.views[14], still.rest);
    const auto carried = over(moving.views[14], moving.rest);
    ASSERT_GT(at_rest.count, 60);
    ASSERT_GT(carried.count, 60);
    // (Forty units a frame for fourteen frames, 5000 units off, in a view some 1600 pixels wide
    // at ninety degrees: about ninety pixels to the right.)
    EXPECT_GT(carried.mean_x - at_rest.mean_x, 60);
    EXPECT_LT(carried.mean_x - at_rest.mean_x, 130);
    EXPECT_EQ(over(still.views[33], still.rest).count, 0) << "the burst lasts 32 frames";
}

TEST(long_ebb_burst, the_frames_of_a_ships_end_are_kept_for_a_person) {
    SKIP_WITHOUT_LARGE_FILES();
    if (!std::getenv("EBB_BURST_FRAMES"))
        GTEST_SKIP() << "EBB_BURST_FRAMES names no directory";
    film("hammer_near", 3, 9000, 0, 46);
    film("hammer_far", 3, 60000, 0, 46);
    film("skiff_near", 4, 3000, 0, 30);
    film("skiff_far", 4, 24000, 0, 30);
    film("kite_near", 2, 5000, 0, 36);
    film("kite_moving", 2, 5000, 150, 36);
    film("missile", 4, 1500, 0, 14, 25);
}
