// What a screen or a pilot reads of a fight through the interface: where things are and how they
// move, how the eye of the ship sees a target, and that a frame works out what the enemy notices
// by itself.
#include "cockpit_test_assets.h"
#include "core/rng.h"
#include "games/builtin_modules.h"
#include "games/common/combat/dos_fight.h"
#include "games/common/combat/fight_hash.h"
#include "games/common/combat/fight_sim.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/ui.h"
#include "render/indexed_renderer.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <numbers>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;

namespace {
std::vector<std::uint8_t> sine_table() {
    std::vector<std::uint8_t> bytes;
    for (std::size_t i = 0; i < flight::flight_math::table_entries; ++i) {
        const auto v = static_cast<std::int16_t>(std::lround(
            32767.0 * std::sin(2.0 * std::numbers::pi * static_cast<double>(i) / 256.0)));
        bytes.push_back(static_cast<std::uint8_t>(v & 0xFF));
        bytes.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    }
    return bytes;
}

std::vector<std::uint8_t> trig_tables() {
    std::vector<std::uint8_t> t(0x3C00, 0);
    for (int i = 0; i < 2048; ++i) {
        const int v = static_cast<int>(
            std::lround(32767 * std::sin((i + 0.5) / 2048 * std::numbers::pi / 2)));
        t[static_cast<std::size_t>(i) * 2] = static_cast<std::uint8_t>(v);
        t[static_cast<std::size_t>(i) * 2 + 1] = static_cast<std::uint8_t>(v >> 8);
    }
    return t;
}

/// One ship, off to the side and ahead, that stands still.
class lone_ship final : public dos_enemy_species {
public:
    int number() const override { return 2; }
    void spawn_encounter(world& w, int, int) const override {
        auto& o = w.objects[static_cast<std::size_t>(w.allocate())];
        o.set_state(0x205);
        o.model = 0x100;
        o.x = 300, o.y = 900, o.z = 40;
        o.previous_x = 290, o.previous_y = 880, o.previous_z = 40;
        o.step = 22;
        o.hull = 100, o.radius = 40;
    }
    void think(world&, int, const senses&) const override {}
};

struct rig {
    weapon_stats weapons{std::vector<std::uint8_t>{0x90, 0x01, 100, 0, 0, 0, 0, 0, 2, 0, 0, 1, 0, 0,
                                                   100, 100, 200, 0}};
    flight::flight_math math{sine_table()};
    space3d::trig trig{trig_tables(), std::array<std::uint16_t, 16>{}};
    hit_boxes boxes{hit_boxes::lists{}};
    core::msc_lcg rng{7};
    environment env() { return {&math, &trig, &boxes, &rng, 2, 4, 4, &weapons, false, {}, {}, {}}; }
};
} // namespace

TEST(fight_sim_reads, an_object_is_read_with_its_place_and_its_motion) {
    rig r;
    const lone_ship species;
    dos_fight sim(r.env());
    sim.begin({}, &species);
    const auto o = sim.at(2);
    EXPECT_EQ(o.x, 300);
    EXPECT_EQ(o.y, 900);
    EXPECT_EQ(o.z, 40);
    EXPECT_EQ(o.previous_x, 290);
    EXPECT_EQ(o.previous_y, 880);
    EXPECT_EQ(o.step, 22);
}

TEST(fight_sim_reads, aiming_from_the_eye_is_aiming_from_where_the_eye_is) {
    rig r;
    const lone_ship species;
    dos_fight sim(r.env());
    fight_setup setup;
    setup.eye = {0, 200, 30};
    sim.begin(setup, &species);
    const auto from_eye = sim.aim_from_eye(0, 2);
    const auto expected = aim_at(sim.world_ref().eye_of(0), sim.world_ref().objects[2]);
    EXPECT_EQ(from_eye.dy, expected.dy);
    EXPECT_EQ(from_eye.dz, expected.dz);
    EXPECT_EQ(from_eye.gap, expected.gap);
    // (The eye is 200 ahead of the centre, so the target is that much nearer.)
    EXPECT_EQ(sim.aim(0, 2).dy - from_eye.dy, 200);
    EXPECT_EQ(sim.aim(0, 2).dz - from_eye.dz, 30);
}

TEST(fight_sim_reads, without_an_eye_the_two_aims_are_the_same) {
    rig r;
    const lone_ship species;
    dos_fight sim(r.env());
    sim.begin({}, &species);
    EXPECT_EQ(sim.aim_from_eye(0, 2).dx, sim.aim(0, 2).dx);
    EXPECT_EQ(sim.aim_from_eye(0, 2).yaw_error, sim.aim(0, 2).yaw_error);
}

TEST(fight_sim_reads, a_cockpit_holds_one_fight_that_sim_and_world_both_show) {
    auto a = test::cockpit_assets(games::screens::original_cockpit_layout());
    auto screen_made = games::make_cockpit_maker()->make(std::move(a), core::shared_rng(5));
    auto& screen = *screen_made;
    const auto font = test::block_font();
    ui::theme theme;
    input::bindings bindings = ui::default_bindings();
    input::input_state input{bindings};
    render::indexed_renderer r(games::screens::original_cockpit_layout().space);
    ui::screen_context ctx{r, input, font, theme};
    for (int i = 0; i < 30; ++i) {
        (void)screen.update(ctx);
        screen.draw(ctx);
        const auto& world = screen.sim().dos()->world_ref();
        const auto& sim = screen.sim();
        ASSERT_EQ(sim.count(), world.count);
        EXPECT_EQ(sim.viewpoint(), world.viewpoint);
        EXPECT_EQ(sim.status().phase, world.phase);
        for (int k = 0; k < world.count; ++k) {
            const auto& o = world.objects[static_cast<std::size_t>(k)];
            const auto s = sim.at(k);
            EXPECT_EQ(s.x, o.x);
            EXPECT_EQ(s.speed, o.speed);
            EXPECT_EQ(s.state(), o.state());
        }
        EXPECT_EQ(sim.hash(), combat::hash_of(world));
    }
}

TEST(fight_sim_reads, a_flown_craft_keeps_the_speed_it_has_in_the_original_world_whatever_it_is) {
    // The throttle a craft starts at when it is flown is its own speed: a craft that has been
    // slowed to nothing and is flown again (the views come round to it) stays at nothing. Only a
    // craft being pushed out of its bay, which has no speed yet, starts at the speed it will have.
    rig r;
    const lone_ship species;
    dos_fight sim(r.env());
    sim.begin({}, &species);
    const int made = sim.launch_missile(0, -1);
    ASSERT_GE(made, 2);
    EXPECT_GT(sim.at(made).top_speed, 0);
    EXPECT_FALSE(sim.at(made).ejecting);
    EXPECT_EQ(flown_craft_throttle(sim.at(made)), sim.at(made).speed);
    sim.set_speed(made, 0);
    EXPECT_EQ(sim.at(made).speed, 0);
    EXPECT_EQ(flown_craft_throttle(sim.at(made)), 0);
    sim_object pushed;
    pushed.speed = 0, pushed.top_speed = 250, pushed.ejecting = true;
    EXPECT_EQ(flown_craft_throttle(pushed), 250);
    pushed.ejecting = false;
    EXPECT_EQ(flown_craft_throttle(pushed), 0);
}
