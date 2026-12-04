// A fight flown through the combat screen in each world: the wide one when the game's file says
// so (headless, twice, with the same result), the original's without it, and the controls of the
// turret and the ship in both.
#include "cockpit_test_assets.h"
#include "core/rng.h"
#include "games/common/combat/fight_world.h"
#include "games/common/combat/wide/wide_fight.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"

#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using combat::fight_world;

/// A species that flies the wide world: three ships coming at the player's, turning after it.
class wide_toy final : public combat::enemy_species {
public:
    int number() const override { return 2; }
    bool flies_wide() const override { return true; }
    void spawn_encounter(combat::world&, int, int) const override {}
    void think(combat::world&, int, const combat::senses&) const override {}
    void spawn_wide(combat::wide::wide_world& w, int, int) const override {
        for (int k = 0; k < 3; ++k) {
            const int n = w.allocate();
            if (n < 0)
                return;
            auto& b = w.bodies[static_cast<std::size_t>(n)];
            b.set_state(0x205);
            b.model = 0x100;
            b.at = {(k * 300 - 300) * 256, 900 * 256, k * 40 * 256};
            b.previous = b.at;
            b.hull = 100, b.radius = 40, b.speed = 20, b.top_speed = 40, b.turn_rate = 2048;
            b.set_angles(0x80000000u, 0, 0);
        }
    }
    void think_wide(combat::wide::wide_world& w, int index, const combat::senses&) const override {
        auto& b = w.bodies[static_cast<std::size_t>(index)];
        const auto a = w.aim_at(index, 0);
        b.want_yaw = a.yaw_error;
        b.want_pitch = a.pitch_error;
    }
};

/// Runs a practice fight of `frames` frames in the world `numbers` names, with the species, drawing
/// every tenth frame; gives the screen's fight at the end.
struct flown_fight {
    std::unique_ptr<screens::combat_screen> screen;
    std::uint64_t hash = 0;
    bool wide = false;
    int count = 0;
};

flown_fight fly(const fight_world& numbers, std::shared_ptr<const combat::enemy_species> species,
                int frames) {
    auto a = test::cockpit_assets(screens::original_cockpit_layout());
    a.species = std::move(species);
    a.approach = false;
    a.world_numbers = numbers;
    a.weapons = std::make_shared<combat::weapon_stats>(std::vector<std::uint8_t>{
        0x90, 0x01, 100, 0, 0, 0, 0, 0, 2, 0, 0, 1, 0, 0, 100, 100, 200, 0});
    flown_fight out;
    out.screen = std::make_unique<screens::combat_screen>(std::move(a), core::shared_rng(5));
    const auto font = test::block_font();
    ui::theme theme;
    input::bindings bindings = ui::default_bindings();
    input::input_state input{bindings};
    render::indexed_renderer r(screens::original_cockpit_layout().space);
    ui::screen_context ctx{r, input, font, theme};
    for (int i = 0; i < frames; ++i) {
        (void)out.screen->update(ctx);
        if (i % 10 == 0)
            out.screen->draw(ctx);
    }
    out.hash = out.screen->sim().hash();
    out.wide = out.screen->sim().wide() != nullptr;
    out.count = out.screen->sim().count();
    return out;
}
} // namespace

TEST(fight_world_screen, a_practice_fight_in_the_wide_world_runs_headless_and_comes_out_the_same) {
    fight_world numbers;
    numbers.world = fight_world::kind::wide;
    const auto species = std::make_shared<wide_toy>();
    const auto first = fly(numbers, species, 400);
    const auto second = fly(numbers, species, 400);
    EXPECT_TRUE(first.wide);
    EXPECT_GE(first.count, 5); // (the player's two bodies and the three ships, with what they fire)
    EXPECT_EQ(first.hash, second.hash);
    // The fight went on: a hundred frames in is not where four hundred are.
    EXPECT_NE(fly(numbers, species, 100).hash, first.hash);
}

TEST(fight_world_screen, a_game_without_the_flag_flies_the_original_world) {
    const auto narrow = fly({}, std::make_shared<test::still_species>(), 60);
    EXPECT_FALSE(narrow.wide);
    EXPECT_GE(narrow.count, 3);
    const auto again = fly({}, std::make_shared<test::still_species>(), 60);
    EXPECT_EQ(narrow.hash, again.hash);
}

namespace {
/// What flying the screen for a while shows: the turret turned and the ship turned.
struct flown_controls {
    int viewpoint_in_turret = -1;
    int turret_heading = 0, turret_pitch = 0, ship_heading = 0;
};

/// Looks from the turret and turns it, goes back to the ship and turns that,
/// in the world `numbers` names.
flown_controls fly_controls(const fight_world& numbers) {
    auto a = test::cockpit_assets(screens::original_cockpit_layout());
    a.species = std::make_shared<wide_toy>();
    a.approach = true; // (nobody shoots: the ship is only flown)
    a.world_numbers = numbers;
    screens::combat_screen screen(std::move(a), core::shared_rng(5));
    const auto font = test::block_font();
    ui::theme theme;
    input::bindings bindings = ui::default_bindings();
    input::input_state input{bindings};
    render::indexed_renderer r(screens::original_cockpit_layout().space);
    ui::screen_context ctx{r, input, font, theme};
    const auto button = [&](const char* code, bool down) {
        input::input_event e;
        e.code = code;
        e.pressed = down;
        input.handle(e);
    };
    const auto frames = [&](int n) {
        for (int i = 0; i < n; ++i) {
            (void)screen.update(ctx);
            screen.draw(ctx);
            input.end_tick();
        }
    };
    flown_controls out;
    frames(3);
    button("key:space", true);
    frames(1);
    button("key:space", false);
    out.viewpoint_in_turret = screen.sim().viewpoint();
    button("key:left", true);
    frames(20);
    button("key:left", false);
    button("key:up", true);
    frames(20);
    button("key:up", false);
    out.turret_heading = screen.sim().at(1).heading;
    out.turret_pitch = screen.sim().at(1).pitch;
    button("key:space", true);
    frames(1);
    button("key:space", false);
    button("key:right", true);
    frames(20);
    button("key:right", false);
    out.ship_heading = screen.sim().at(0).heading;
    return out;
}
} // namespace

TEST(fight_world_screen, the_turret_and_the_ship_answer_the_controls_in_both_worlds) {
    fight_world wide;
    wide.world = fight_world::kind::wide;
    for (const auto& numbers : {fight_world{}, wide}) {
        const auto seen = fly_controls(numbers);
        const bool is_wide = numbers.world == fight_world::kind::wide;
        EXPECT_EQ(seen.viewpoint_in_turret, 1) << is_wide;
        EXPECT_NE(seen.turret_heading, 0) << is_wide;
        EXPECT_NE(seen.turret_pitch, 0) << is_wide;
        EXPECT_NE(seen.ship_heading, 0) << is_wide;
    }
}

TEST(fight_world_screen, a_ship_given_a_speed_moves_in_both_worlds) {
    // The spindrive's rush gives the ship a speed (the test's ship has no engines to open a
    // throttle on): the world moves it along its nose.
    fight_world wide;
    wide.world = fight_world::kind::wide;
    for (const auto& numbers : {fight_world{}, wide}) {
        auto a = test::cockpit_assets(screens::original_cockpit_layout());
        a.species = std::make_shared<wide_toy>();
        a.approach = true;
        a.world_numbers = numbers;
        a.drive_frames = 200;
        screens::combat_screen screen(std::move(a), core::shared_rng(5));
        const auto font = test::block_font();
        ui::theme theme;
        input::bindings bindings = ui::default_bindings();
        input::input_state input{bindings};
        render::indexed_renderer r(screens::original_cockpit_layout().space);
        ui::screen_context ctx{r, input, font, theme};
        const auto before = screen.sim().at(0);
        for (int i = 0; i < 60; ++i) {
            (void)screen.update(ctx);
            screen.draw(ctx);
            input.end_tick();
        }
        const auto after = screen.sim().at(0);
        const bool is_wide = numbers.world == fight_world::kind::wide;
        EXPECT_GT(after.speed, 0) << is_wide;
        EXPECT_NE(after.y, before.y) << is_wide;
    }
}
