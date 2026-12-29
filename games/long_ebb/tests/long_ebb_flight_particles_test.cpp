// The particles of The Long Ebb's flights: ships leave a trail as they burn, leak as their hulls
// get worse and let off sparks and pieces as they are struck and destroyed, where the player has
// them on; and none of it changes anything of the fight.
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/combat/wide_fight.h"
#include "games/wide/screens/view_lights.h"
#include "games/wide/screens/wide_combat_screen.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
namespace screens = starspeed::games::screens;
namespace wide = starspeed::games::combat::wide;
using choice = settings::lights_choice;

/// The frames after which all that was given off before is gone, and in ticks.
constexpr int long_enough = 60 * 5;

/// A fight in the first system with the lights at `level`: one ship of the fleet 1500 units ahead
/// of the tug, its engines still, and the rest far off.
struct flight {
    flight(const char* saves, choice level) : run(fresh_dir(saves)), level_(level) {}

    ::testing::AssertionResult open() {
        if (auto ok = run.start(); !ok)
            return ok;
        run.preferences->change([this](settings::settings& s) { s.video.lights = level_; });
        walk = std::make_unique<games::headless_run>(*run.session);
        static_cast<void>(run.game->start_new_game(1));
        run.host->requests()->drop_openings();
        entt::entity here = entt::null;
        for (const auto e : run.game->world().view<games::player_tag, games::location>())
            here = run.game->world().get<games::location>(e).system;
        auto made = run.game->make_combat(2, 1, false, here);
        cockpit = dynamic_cast<screens::wide_combat_screen*>(made.get());
        if (!cockpit)
            return ::testing::AssertionFailure() << "no fight";
        auto& stack = run.session->screens();
        while (!stack.empty())
            stack.pop();
        stack.push(std::move(made));
        walk->run_ticks(4);
        auto& w = world();
        for (int i = 2; i < w.count && enemy < 0; ++i)
            if (w.bodies[static_cast<std::size_t>(i)].category == 5)
                enemy = i;
        if (enemy < 0)
            return ::testing::AssertionFailure() << "no ship of the fleet";
        stand_still();
        return ::testing::AssertionSuccess();
    }

    wide::wide_world& world() { return wide_world_of(*cockpit); }
    wide::body& foe() { return world().bodies[static_cast<std::size_t>(enemy)]; }

    /// Puts the ship and its enemy where they began, the enemy's engines still.
    void stand_still() {
        auto& w = world();
        int apart = 0;
        for (int i = 2; i < w.count; ++i)
            if (i != enemy && w.bodies[static_cast<std::size_t>(i)].category == 5)
                put_body(w, i, 900000 + 3000 * apart++, 900000, 0);
        put_body(w, enemy, 0, 1500, 0);
        put_body(w, 0, 0, 0, 0);
        turn_body(w, 0, 0, 0, 0);
        w.player_throttle = 0;
        foe().speed = foe().want_speed = foe().accel = 0;
        foe().thrust_flight = 0;
    }
    /// `ticks` of the fight with both kept there.
    void stay(int ticks) {
        for (int n = 0; n < ticks; n += 4) {
            stand_still();
            walk->run_ticks(4);
        }
        run.session->draw();
    }
    /// The particles near the body `i` in the picture seen from the tug (or from its free eye).
    std::ptrdiff_t about(int i, double near = 2500) {
        const auto eye = world().view_eye_at(0);
        const auto& at = world().bodies[static_cast<std::size_t>(i)].at;
        // (A particle is told of from the eye: to the right, up and back.)
        return std::ranges::count_if(cockpit->particles_seen(0), [&](const auto& p) {
            return std::hypot(p.at[0] - static_cast<double>(at.x - eye.x) / 256.0,
                              -p.at[2] - static_cast<double>(at.y - eye.y) / 256.0,
                              p.at[1] - static_cast<double>(at.z - eye.z) / 256.0) < near;
        });
    }
    std::ptrdiff_t about_the_enemy(double near = 2500) { return about(enemy, near); }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    screens::wide_combat_screen* cockpit = nullptr;
    int enemy = -1;

private:
    choice level_;
};

} // namespace

TEST(long_ebb_flight_particles, a_hull_leaks_more_the_worse_it_is) {
    SKIP_WITHOUT_LARGE_FILES();
    flight f("starspeed_flight_particles_leaks", choice::medium);
    ASSERT_TRUE(f.open());
    f.stay(long_enough);
    EXPECT_EQ(f.about_the_enemy(), 0) << "whole, and its engines still";
    const int whole = f.foe().hull * f.world().env().numbers.damage_per_hull;
    f.foe().damage_taken = whole * 45 / 100;
    f.stay(long_enough);
    const auto harmed = f.about_the_enemy();
    EXPECT_GT(harmed, 0);
    f.foe().damage_taken = whole * 95 / 100;
    f.stay(long_enough);
    EXPECT_GT(f.about_the_enemy(), harmed * 3 / 2);
}

TEST(long_ebb_flight_particles, a_ship_under_way_leaves_a_trail_seen_from_outside_too) {
    SKIP_WITHOUT_LARGE_FILES();
    flight f("starspeed_flight_particles_trails", choice::medium);
    ASSERT_TRUE(f.open());
    f.foe().hull = 30000; // (it lives)
    ASSERT_TRUE(f.world().clamped_to());
    f.world().player_throttle = 100;
    EXPECT_EQ(screens::drive_level(f.world(), 0), 0) << "held at the dock it burns nothing";
    f.world().player_throttle = 0;
    ASSERT_TRUE(f.world().release_clamp());
    for (int n = 0; n < 6; ++n)
        press(*f.walk, "key:=");
    f.walk->run_ticks(120);
    f.run.session->draw();
    ASSERT_GT(screens::drive_level(f.world(), 0), 0);
    const auto& tug = f.world().bodies[0].at;
    EXPECT_EQ(f.about(0, 3000), 0) << "nothing of her own from inside";
    f.world().camera =
        wide::wide_world::aimed_eye(0, {tug.x, tug.y - 3000 * 256, tug.z + 500 * 256}, tug, {});
    EXPECT_GT(f.about(0, 3000), 5) << "and her trail from outside";
}

TEST(long_ebb_flight_particles, a_blow_and_a_blast_let_off_bursts_that_end) {
    SKIP_WITHOUT_LARGE_FILES();
    flight f("starspeed_flight_particles_bursts", choice::medium);
    ASSERT_TRUE(f.open());
    f.stay(long_enough);
    ASSERT_EQ(f.about_the_enemy(), 0);
    f.stand_still();
    f.world().strikes.push_back(
        {.victim = f.enemy, .damage = 1, .box = 0, .offset = {0, -51200, 0}});
    f.walk->run_ticks(8);
    f.run.session->draw();
    EXPECT_GT(f.about_the_enemy(), 5) << "sparks of the blow";
    f.stay(long_enough);
    EXPECT_EQ(f.about_the_enemy(), 0) << "and they are gone";
    f.foe().set_state(0x8000);
    f.foe().timer = 8;
    f.foe().radius = 800;
    f.walk->run_ticks(16);
    f.run.session->draw();
    EXPECT_GT(f.about_the_enemy(6000), 20) << "the blast's";
}

TEST(long_ebb_flight_particles, a_hull_hides_the_wreck_behind_it_unless_the_lights_are_off) {
    SKIP_WITHOUT_LARGE_FILES();
    // The middle of the picture, looking at the ship she was docked at, with another destroyed far
    // behind that and with none.
    const auto middle = [](choice level, bool wreck) {
        std::vector<std::vector<std::uint8_t>> out;
        flight f("starspeed_flight_particles_hidden", level);
        if (!f.open())
            return out;
        const auto port = f.world().clamped_to();
        if (!port || !f.world().release_clamp())
            return out;
        int other = -1;
        for (int i = 2; i < f.world().count && other < 0; ++i)
            if (i != f.enemy && f.world().bodies[static_cast<std::size_t>(i)].category == 5)
                other = i;
        if (other < 0)
            return out;
        for (int n = 0; n < 4; ++n) {
            f.stand_still();
            put_body(f.world(), f.enemy, -900000, 900000, 0);
            const auto eye = f.world().view_eye_at(0);
            const auto hull = f.world().bodies[static_cast<std::size_t>(port->body)].at;
            f.world().bodies[0].set_facing(wide::wide_world::aimed_eye(0, eye, hull).facing);
            if (wreck) {
                const auto behind = [](std::int32_t from, std::int32_t to) {
                    return static_cast<int>((std::int64_t{to} * 4 - std::int64_t{from} * 3) / 256);
                };
                put_body(f.world(), other, behind(eye.x, hull.x), behind(eye.y, hull.y),
                         behind(eye.z, hull.z));
                auto& b = f.world().bodies[static_cast<std::size_t>(other)];
                b.speed = b.want_speed = 0;
                b.radius = 800;
                if (n == 0) {
                    b.set_state(0x8000);
                    b.timer = f.world().env().numbers.explosion_life;
                }
            }
            f.walk->run_ticks(4);
            f.run.session->draw();
            const auto& picture = f.walk->picture();
            auto& kept = out.emplace_back();
            const int cx = picture.width / 2, cy = picture.height / 3;
            for (int y = cy - 12; y < cy + 12; ++y)
                for (int x = cx - 12; x < cx + 12; ++x)
                    for (int c = 0; c < 3; ++c)
                        kept.push_back(
                            picture.pixels[static_cast<std::size_t>(y * picture.width + x) * 4 +
                                           static_cast<std::size_t>(c)]);
        }
        return out;
    };
    const auto lit = middle(choice::medium, false);
    ASSERT_EQ(lit.size(), 4u);
    EXPECT_EQ(middle(choice::medium, true), lit);
    EXPECT_NE(middle(choice::off, true), middle(choice::off, false));
}

TEST(long_ebb_flight_particles, photo_mode_flies_them_on_and_gives_them_back) {
    SKIP_WITHOUT_LARGE_FILES();
    flight f("starspeed_flight_particles_photo", choice::medium);
    ASSERT_TRUE(f.open());
    f.foe().damage_taken = f.foe().hull * f.world().env().numbers.damage_per_hull * 95 / 100;
    f.stay(long_enough);
    const auto places = [&] {
        f.run.session->draw();
        std::vector<std::array<double, 3>> out;
        for (const auto& p : f.cockpit->particles_seen(0))
            out.push_back(p.at);
        return out;
    };
    press(*f.walk, "key:escape");
    for (int n = 0; n < 3; ++n)
        press(*f.walk, "key:down");
    press(*f.walk, "key:return");
    f.walk->run_ticks(2);
    ASSERT_TRUE(f.cockpit->photo_mode());
    const auto paused = places();
    ASSERT_FALSE(paused.empty());
    f.walk->run_ticks(20);
    EXPECT_EQ(places(), paused) << "the moment stands";
    press(*f.walk, "key:.");
    press(*f.walk, "key:.");
    EXPECT_NE(places(), paused) << "a step moves them on";
    const auto held = f.world().bodies[0].at;
    press(*f.walk, "key:escape");
    ASSERT_FALSE(f.cockpit->photo_mode());
    EXPECT_EQ(f.world().bodies[0].at.y, held.y);
}

TEST(long_ebb_flight_particles, the_fight_is_the_same_at_every_choice_and_off_has_none) {
    SKIP_WITHOUT_LARGE_FILES();
    std::vector<std::vector<std::uint64_t>> states;
    std::vector<std::size_t> most;
    for (const auto level : {choice::off, choice::medium, choice::high}) {
        flight f("starspeed_flight_particles_states", level);
        ASSERT_TRUE(f.open());
        auto& told = states.emplace_back();
        auto& drawn = most.emplace_back();
        f.foe().damage_taken = f.foe().hull * f.world().env().numbers.damage_per_hull / 2;
        for (int n = 0; n < 60; ++n) {
            f.walk->feed(key("key:return", n % 2 == 0));
            f.walk->run_ticks(7);
            f.run.session->draw();
            drawn = std::max(drawn, f.cockpit->particles_seen(0).size());
            told.push_back(
                games::check_hash(*f.run.session, [&f] { return f.run.game->state_hash(); }));
            for (int i = 0; i < f.world().count; ++i) {
                const auto& b = f.world().bodies[static_cast<std::size_t>(i)];
                for (const auto value : {b.at.x, b.at.y, b.at.z, b.hull, b.timer, b.damage_taken})
                    told.push_back(static_cast<std::uint64_t>(value));
            }
        }
    }
    EXPECT_EQ(states[1], states[0]);
    EXPECT_EQ(states[2], states[0]);
    EXPECT_EQ(most[0], 0u);
    EXPECT_GT(most[1], 0u);
    EXPECT_GT(most[2], most[1]);
    EXPECT_LE(most[2], 2u * static_cast<std::size_t>(screens::most_particles(choice::high)));
}
