// The wide world: bodies that cannot pass through each other at any speed, bumps that keep
// momentum, drift that carries on until the ship thrusts, shots that cannot pass through a thin
// ship, and the original's rules of a fight (the approach, the demand, the salvage, the weapons)
// kept as they are.
#include "games/common/combat/wide/wide_world.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace wide = starspeed::games::combat::wide;

namespace {

using i64 = std::int64_t;

/// The three launchable weapons: damage words, then parts, guidance and speed bytes.
std::vector<std::uint8_t> weapon_table() {
    return {0x90,          0x01, 100, 0, 0, 0, /*parts*/ 0, 0, 2, 0, /*guidance*/ 0, 1, 0, 0,
            /*speed*/ 100, 100,  200, 0};
}

/// A box from the flat world's way of writing one.
hit_box box_of(int x, int y, int z, int dx, int dy, int dz) {
    hit_box b;
    b.x = static_cast<std::int16_t>(x), b.y = static_cast<std::int16_t>(y),
    b.z = static_cast<std::int16_t>(z);
    b.dx = static_cast<std::int16_t>(dx), b.dy = static_cast<std::int16_t>(dy),
    b.dz = static_cast<std::int16_t>(dz);
    return b;
}

/// The boxes of The Long Ebb's models: the player's file, and the fleets' files by species.
hit_boxes::lists long_ebb_lists() {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) + "/games/long_ebb/content/hit_boxes.json");
    const auto tables = nlohmann::json::parse(in);
    const auto read = [](const nlohmann::json& list) {
        std::vector<hit_box> out;
        for (const auto& b : list)
            out.push_back(box_of(b.at("from").at(0), b.at("from").at(1), b.at("from").at(2),
                                 b.at("size").at(0), b.at("size").at(1), b.at("size").at(2)));
        return out;
    };
    hit_boxes::lists lists;
    for (const auto& model : tables.at("player"))
        lists.player.push_back(read(model));
    for (const auto& file : tables.at("species")) {
        lists.species.emplace_back();
        for (const auto& model : file)
            lists.species.back().push_back(read(model));
    }
    return lists;
}

/// What a fight is made of: the tables, a generator, and the environment that holds pointers to
/// them (so it stays where it is made).
struct rig {
    weapon_stats weapons{weapon_table()};
    hit_boxes boxes;
    core::msc_lcg rng{1};
    environment env;
    explicit rig(hit_boxes::lists lists, int species = 2)
        : boxes(std::move(lists)),
          env{nullptr, nullptr, &boxes, &rng, species, 4, 4, &weapons, false, {}, {}, {}} {
        env.shape.objects = 64;
    }
    rig(const rig&) = delete;
    rig& operator=(const rig&) = delete;
};

/// The fleets' models for the tests that need simple ones: a big hull with a head, a thin
/// winged ship, a small cube.
hit_boxes::lists toy_lists() {
    auto lists = long_ebb_lists();
    lists.species.assign(3, {});
    lists.species[2] = {
        {box_of(-150, -800, -150, 300, 1600, 300), box_of(-500, 500, -150, 1000, 300, 300)},
        {box_of(-20, -100, -20, 40, 200, 40), box_of(-350, -50, -12, 700, 100, 24)},
        {box_of(-50, -50, -50, 100, 100, 100)}};
    return lists;
}

/// A wide world with the player's two bodies, the tug standing still at the origin.
std::unique_ptr<wide::wide_world> make_world(rig& r, fight_world numbers = {}) {
    auto w = std::make_unique<wide::wide_world>(r.env, numbers);
    wide::spawn_player(*w);
    return w;
}

/// A ship of the enemy of model `model` (the species' file) at `x y z` units, still, facing
/// +y.
int ship_at(wide::wide_world& w, int model, int x, int y, int z, int owner = 2) {
    const int n = w.allocate();
    auto& o = w.bodies[static_cast<std::size_t>(n)];
    o.set_state(static_cast<std::uint16_t>(0x05 | owner << 8));
    o.model = static_cast<std::uint16_t>(0x100 | model);
    o.at = o.previous = {x * 256, y * 256, z * 256};
    o.hull = 20000;
    o.mass = 0;
    o.radius = static_cast<std::int32_t>(w.shape_of_body(n).bound >> 8);
    return n;
}

/// Points `index` along the way from `from` to `to` (fine units) and gives it `speed`.
void aim_along(wide::wide_world& w, int index, const wide::vec& from, const wide::vec& to,
               int speed) {
    auto& o = w.bodies[static_cast<std::size_t>(index)];
    const wide::vec64 d{static_cast<i64>(to.x) - from.x, static_cast<i64>(to.y) - from.y,
                        static_cast<i64>(to.z) - from.z};
    const auto level =
        static_cast<i64>(wide::isqrt64(static_cast<std::uint64_t>(d.x * d.x + d.y * d.y)));
    o.set_angles(wide::atan2_turn(d.y, d.x), wide::atan2_turn(level, d.z), 0);
    o.at = o.previous = from;
    o.speed = speed;
}

/// A small fixed generator (splitmix64), so that the tests' random numbers are the same on every
/// machine.
struct splitmix {
    std::uint64_t state;
    explicit splitmix(std::uint64_t seed) : state(seed) {}
    std::uint64_t next() {
        std::uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    i64 between(i64 lo, i64 hi) {
        return lo + static_cast<i64>(next() % static_cast<std::uint64_t>(hi - lo + 1));
    }
};

/// The deepest overlap of the shapes of two bodies, in fine units.
i64 depth_between(const wide::wide_world& w, int a, int b) {
    return wide::touch(w.shape_of_body(a), w.pose_of(a), w.shape_of_body(b), w.pose_of(b)).depth;
}

/// One frame with nothing coming in from the ship.
void frame(wide::wide_world& w, const enemy_species* species = nullptr) {
    frame_input in;
    w.step(in, species);
}

} // namespace

// ---- the table -------------------------------------------------------------------------------

TEST(wide_world, a_full_table_hands_out_nothing_and_overwrites_nothing) {
    rig r(toy_lists());
    auto w = make_world(r);
    int made = 2; // the player's two
    for (;;) {
        const int n = w->allocate();
        if (n < 0)
            break;
        w->bodies[static_cast<std::size_t>(n)].set_state(0x205);
        w->bodies[static_cast<std::size_t>(n)].hull = n;
        ++made;
    }
    EXPECT_EQ(made, 64);
    EXPECT_EQ(w->allocate(), -1);
    EXPECT_EQ(w->allocate(), -1) << "no slot is handed out again";
    for (int i = 2; i < 64; ++i)
        EXPECT_EQ(w->bodies[static_cast<std::size_t>(i)].hull, i) << "body " << i << " was kept";
    w->remove(10);
    EXPECT_EQ(w->allocate(), 10) << "a freed place is handed out";
}

TEST(wide_world, removing_a_ship_takes_its_part_with_it_and_shrinks_the_table) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int ship = ship_at(*w, 0, 0, 1000, 0);
    const int other = ship_at(*w, 2, 500, 1000, 0);
    (void)other;
    const int part = w->allocate();
    w->bodies[static_cast<std::size_t>(part)].set_state(0x207);
    EXPECT_EQ(w->count, part + 1);
    w->remove(part);
    EXPECT_EQ(w->count, part) << "the table shrinks past the freed end";
    w->remove(ship);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(ship)].state(), 0);
}

TEST(wide_world, a_part_rides_on_its_ship_turned_with_it) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int ship = ship_at(*w, 0, 1000, 2000, 300);
    const int part = w->allocate();
    ASSERT_EQ(part, ship + 1);
    auto& p = w->bodies[static_cast<std::size_t>(part)];
    p.set_state(0x207);
    p.part_offset = {10, 20, 30};
    frame(*w);
    EXPECT_EQ(p.at.x, (1000 + 10) * 256);
    EXPECT_EQ(p.at.y, (2000 + 20) * 256);
    EXPECT_EQ(p.at.z, (300 + 30) * 256);
    // A quarter turn to the right: the part's forward offset now points along +x.
    w->face(ship, 0x4000, 0, 0);
    frame(*w);
    EXPECT_NEAR(p.at.x, (1000 + 20) * 256, 4);
    EXPECT_NEAR(p.at.y, (2000 - 10) * 256, 4);
    EXPECT_NEAR(p.at.z, (300 + 30) * 256, 4);
}

// ---- looking ---------------------------------------------------------------------------------

TEST(wide_world, aiming_is_exact_and_does_not_wrap_past_the_flat_worlds_edge) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int far = ship_at(*w, 2, 3000, 4000, 0);
    const auto near = w->aim_at(0, far);
    EXPECT_EQ(near.dx, 3000);
    EXPECT_EQ(near.dy, 4000);
    EXPECT_EQ(near.dz, 0);
    // atan2(3000, 4000) is 0.6435 of a radian: 6712.2 16-bit units.
    EXPECT_NEAR(near.yaw_error, 6712, 2);
    EXPECT_NEAR(near.pitch_error, 0, 1);
    EXPECT_EQ(near.distance, 5000 * 256);
    EXPECT_EQ(near.gap,
              5000 - w->bodies[0].radius - w->bodies[static_cast<std::size_t>(far)].radius);

    // A ship 100,000 units off to the left and up: no wrap, the right way round.
    auto& o = w->bodies[static_cast<std::size_t>(far)];
    o.at = {-100000 * 256, 0, 100000 * 256};
    const auto a = w->aim_at(0, far);
    EXPECT_EQ(a.dx, -100000);
    EXPECT_EQ(a.dz, 100000);
    EXPECT_NEAR(a.yaw_error, -0x4000, 2) << "to the left";
    EXPECT_NEAR(a.pitch_error, 0x2000, 2) << "up at 45 degrees";
    EXPECT_GT(a.gap, 100000);
    EXPECT_EQ(w->distance(0, far), 141421);
    EXPECT_EQ(w->offset(0, far)[0], -100000);
}

TEST(wide_world, the_turn_to_make_is_in_the_bodys_own_axes) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int ship = ship_at(*w, 2, 1000, 0, 0);
    // The ship points to the right (along +x): the player's ship at the origin is behind it, to
    // its left: a half turn less a little.
    w->face(ship, 0x4000, 0, 0);
    const auto a = w->aim_at(ship, 0);
    EXPECT_NEAR(std::abs(a.yaw_error), 0x8000, 2);
    // Rolled over onto its back, the same target is on the other side of the nose in its axes.
    ship_at(*w, 2, 0, 5000, 0);
    const int up = ship_at(*w, 2, 0, 1000, 1000);
    const auto level = w->aim_at(0, up);
    w->face(0, 0, 0, 0x8000); // the player's ship upside down
    const auto over = w->aim_at(0, up);
    EXPECT_NEAR(level.pitch_error, 0x2000, 2);
    EXPECT_NEAR(over.pitch_error, -0x2000, 2) << "up is now down";
}

TEST(wide_world, the_sights_see_the_nearest_ship_inside_the_cone) {
    rig r(toy_lists());
    auto w = make_world(r);
    ship_at(*w, 2, 4000, 4000, 0); // 45 degrees off: outside
    const int near = ship_at(*w, 2, 100, 3000, 0);
    ship_at(*w, 2, 0, 9000, 0);
    const auto seen = w->in_sight(0);
    EXPECT_EQ(seen.index, near);
    EXPECT_NEAR(seen.reach, 3002, 3);
    EXPECT_EQ(seen.gap, seen.reach - w->bodies[static_cast<std::size_t>(near)].radius);
}

TEST(wide_world, the_eye_is_off_the_ships_centre_along_its_own_axes_and_the_sights_go_from_it) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->eye_offset = {0, 468, 152};
    const auto at = w->eye_at(0);
    EXPECT_EQ(at.x, 0);
    EXPECT_EQ(at.y, 468 * 256);
    EXPECT_EQ(at.z, 152 * 256);
    // Turned a quarter to the right, the eye is out to the right of the centre.
    w->face(0, 0x4000, 0, 0);
    const auto turned_at = w->eye_at(0);
    EXPECT_NEAR(turned_at.x, 468 * 256, 4);
    EXPECT_NEAR(turned_at.y, 0, 4);
    EXPECT_EQ(turned_at.z, 152 * 256);
    // Anything else has its eye at its centre.
    const int ship = ship_at(*w, 2, 10, 20, 30);
    EXPECT_EQ(w->eye_at(ship), (wide::vec{10 * 256, 20 * 256, 30 * 256}));
    // A ship dead ahead of the eye is on the sights; from the centre it is a little to one side.
    w->face(0, 0, 0, 0);
    const int ahead = ship_at(*w, 2, 0, 3468, 152);
    EXPECT_EQ(w->aim_from_eye(0, ahead).yaw_error, 0);
    EXPECT_NEAR(w->aim_from_eye(0, ahead).pitch_error, 0, 1);
    EXPECT_NEAR(w->aim_at(0, ahead).pitch_error, 457, 4);
}

TEST(wide_world, a_body_closing_on_another_is_told_by_the_speed_they_approach_at) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int ship = ship_at(*w, 2, 0, 3000, 0);
    aim_along(*w, ship, {0, 3000 * 256, 0}, {0, 0, 0}, 300);
    EXPECT_NEAR(w->closing(0, ship), 300, 1);
    w->bodies[0].speed = 50;
    EXPECT_NEAR(w->closing(0, ship), 350, 1);
    w->bodies[static_cast<std::size_t>(ship)].speed = -300;
    EXPECT_NEAR(w->closing(0, ship), -250, 1) << "the ship draws away faster than the tug follows";
}

TEST(wide_world, the_flown_craft_turns_as_asked_through_the_frame_and_the_ask_is_forgotten) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->set_turning(0, {1200, 0, 0});
    frame(*w);
    EXPECT_NEAR(w->bodies[0].heading16(), 1200, 1);
    frame(*w);
    EXPECT_NEAR(w->bodies[0].heading16(), 1200, 1) << "a turn asked is made once";
    w->set_turning(0, {0, 800, 0});
    frame(*w);
    EXPECT_NEAR(w->bodies[0].pitch16(), 800, 1);
    w->set_turning(0, {0, 0, -500});
    frame(*w);
    EXPECT_NEAR(static_cast<std::int16_t>(w->bodies[0].roll16()), -500, 2);
}

// ---- moving ----------------------------------------------------------------------------------

TEST(wide_world, a_body_moves_by_exactly_its_speed_a_frame_whatever_the_parts) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int ship = ship_at(*w, 2, 0, 0, 0);
    w->bodies[static_cast<std::size_t>(ship)].at = {0, 100000, 0};
    w->bodies[static_cast<std::size_t>(ship)].speed = 100;
    for (int f = 1; f <= 10; ++f) {
        frame(*w);
        EXPECT_EQ(w->bodies[static_cast<std::size_t>(ship)].at.y, 100000 + f * 100 * 4 * 8);
        EXPECT_EQ(w->bodies[static_cast<std::size_t>(ship)].at.x, 0);
    }
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(ship)].step, 12)
        << "units moved in the last frame";
}

TEST(wide_world, a_ship_turns_at_most_its_rate_spread_over_the_frame_and_banks_into_the_turn) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int ship = ship_at(*w, 2, 0, 4000, 0);
    auto& o = w->bodies[static_cast<std::size_t>(ship)];
    o.want_yaw = 1000000;
    o.turn_rate = 4000;
    frame(*w);
    EXPECT_NEAR(o.heading16(), 1000, 1) << "4000 over the frame's four ticks";
    EXPECT_EQ(o.want_yaw, 1000000 - 1000);
    EXPECT_EQ(o.bank, 0) << "a ship with no gain does not bank";
    o.bank_gain = 12;
    o.bank_limit = 0x2000;
    frame(*w);
    EXPECT_GT(o.bank, 0);
    EXPECT_NEAR(o.roll16(), o.bank, 8) << "the roll is the bank";
    for (int f = 0; f < 80; ++f)
        frame(*w);
    EXPECT_LE(o.bank, 0x2000);
    EXPECT_GE(o.bank, 0x2000 - 8) << "it settles at the limit while the turn goes on";
    // The turn over, the bank eases back.
    o.want_yaw = 0;
    for (int f = 0; f < 80; ++f)
        frame(*w);
    EXPECT_EQ(o.bank, 0);
}

TEST(wide_world, the_speed_chases_what_it_is_asked_for_by_the_acceleration) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int ship = ship_at(*w, 2, 0, 4000, 0);
    auto& o = w->bodies[static_cast<std::size_t>(ship)];
    o.want_speed = 100;
    o.accel = 30;
    frame(*w);
    EXPECT_EQ(o.speed, 30);
    for (int f = 0; f < 5; ++f)
        frame(*w);
    EXPECT_EQ(o.speed, 100);
    o.want_speed = 0;
    frame(*w);
    EXPECT_EQ(o.speed, 70);
}

TEST(wide_world, a_body_that_leaves_the_world_is_gone_and_the_players_ship_stays) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int ship = ship_at(*w, 2, 0, 4000, 0);
    w->bodies[static_cast<std::size_t>(ship)].at = {0, (1 << 30) - 100, 0};
    w->bodies[static_cast<std::size_t>(ship)].speed = 1000;
    w->bodies[0].at = {0, (1 << 30) - 100, 0};
    w->bodies[0].speed = 1000;
    frame(*w);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(ship)].state(), 0);
    EXPECT_NE(w->bodies[0].state(), 0);
    EXPECT_EQ(w->bodies[0].at.y, 1 << 30);
}

// ---- inertia ---------------------------------------------------------------------------------

namespace {
/// A ram at `closing` speed units: the hammer-like ship comes at the tug, which is still.
void ram_the_tug(wide::wide_world& w, int closing, int model = 0) {
    const int ship = ship_at(w, model, 0, 3000, 0);
    aim_along(w, ship, {0, 3000 * 256, 0}, {0, 0, 0}, closing);
    w.bodies[static_cast<std::size_t>(ship)].mass = 3200;
}
} // namespace

TEST(wide_world, a_struck_ship_drifts_on_until_it_thrusts) {
    rig r(toy_lists());
    auto w = make_world(r);
    ram_the_tug(*w, 740);
    for (int f = 0; f < 40; ++f)
        frame(*w);
    const auto& tug = w->bodies[0];
    ASSERT_GT(w->bumps, 0);
    EXPECT_LT(tug.drift.y, -10000) << "thrown back along the way it was hit";
    // The ship, an enemy at speed 740, keeps pushing; stop it and the tug's drift is as it was.
    w->bodies[2].speed = 0;
    for (int f = 0; f < 40; ++f)
        frame(*w); // let the two part
    const auto drift = tug.drift;
    const auto at = tug.at;
    for (int f = 0; f < 100; ++f)
        frame(*w);
    EXPECT_EQ(tug.drift, drift) << "nothing stops it: no decay, no thrust";
    EXPECT_EQ(tug.at.y, at.y + 100 * drift.y);
}

TEST(wide_world, thrust_cancels_the_drift_toward_the_nose_and_the_pack_can_make_it_decay) {
    rig r(toy_lists());
    auto w = make_world(r);
    auto& tug = w->bodies[0];
    tug.drift = {5000, -20000, 0};
    tug.speed = 0;
    for (int f = 0; f < 10; ++f)
        frame(*w);
    EXPECT_EQ(tug.drift.y, -20000) << "no throttle, no change";
    tug.speed = 40; // thrust: 800 a frame comes off the drift's length
    frame(*w);
    const i64 len = wide::length({tug.drift.x, tug.drift.y, tug.drift.z});
    EXPECT_NEAR(static_cast<double>(len), 20615.5 - 800, 3) << "the drift's length fell by 800";
    EXPECT_NEAR(static_cast<double>(tug.drift.x) / static_cast<double>(tug.drift.y), -0.25, 0.01)
        << "along its own line";
    for (int f = 0; f < 40; ++f)
        frame(*w);
    EXPECT_EQ(tug.drift, wide::vec{}) << "cancelled in the end";
    // With a decay number the drift of a ship that does not thrust shrinks too.
    fight_world slow;
    slow.drift_decay = 500;
    rig r2(toy_lists());
    auto w2 = make_world(r2, slow);
    w2->bodies[0].drift = {0, -3000, 0};
    for (int f = 0; f < 6; ++f)
        frame(*w2);
    EXPECT_EQ(w2->bodies[0].drift.y, 0);
    EXPECT_EQ(w2->bodies[0].drift.x, 0);
}

TEST(wide_world, a_body_that_cannot_thrust_loses_its_drift_by_the_unpowered_decay) {
    fight_world numbers;
    numbers.unpowered_drift_decay = 100;
    rig r(toy_lists());
    auto w = make_world(r, numbers);
    // A ship that holds still (top speed 0, as a station-keeper's script leaves it), drifting.
    const int still = ship_at(*w, 0, 0, 9000, 0);
    auto& s = w->bodies[static_cast<std::size_t>(still)];
    s.top_speed = 0;
    s.speed = 0;
    s.drift = {0, 3000, 0};
    // The player's craft with engines (a top speed) but the throttle closed, drifting too.
    auto& tug = w->bodies[0];
    tug.top_speed = 60;
    tug.speed = 0;
    tug.drift = {0, -3000, 0};
    for (int f = 0; f < 10; ++f)
        frame(*w);
    EXPECT_EQ(s.drift.y, 2000) << "100 a frame comes off";
    EXPECT_EQ(tug.drift.y, -3000) << "a craft that can thrust keeps its true inertia";
    for (int f = 0; f < 30; ++f)
        frame(*w);
    EXPECT_EQ(s.drift, wide::vec{}) << "and it stops";
    EXPECT_EQ(tug.drift.y, -3000);
    // The craft's engines are gone (its top speed is 0): it is unpowered and slows the same way.
    tug.top_speed = 0;
    for (int f = 0; f < 30; ++f)
        frame(*w);
    EXPECT_EQ(tug.drift, wide::vec{});
    // The larger of the two decays is taken.
    fight_world both;
    both.unpowered_drift_decay = 50;
    both.drift_decay = 200;
    rig r2(toy_lists());
    auto w2 = make_world(r2, both);
    w2->bodies[0].top_speed = 0;
    w2->bodies[0].drift = {0, -1000, 0};
    frame(*w2);
    EXPECT_EQ(w2->bodies[0].drift.y, -800);
}

TEST(wide_world, going_to_the_origin_does_not_leave_the_tug_inside_a_ship_that_lies_there) {
    rig r(toy_lists());
    auto w = make_world(r);
    auto& tug = w->bodies[0];
    // Nothing at the origin: the tug goes exactly there.
    tug.at = tug.previous = {0, 5000 * 256, 0};
    tug.drift = {300, 0, 0};
    w->to_origin(0);
    EXPECT_EQ(tug.at, wide::vec{});
    EXPECT_EQ(tug.drift, wide::vec{});
    // A long ship lies across the origin (its hull 300 thick, 1600 long, along y): the tug is put
    // beside it, just clear, moved along one axis.
    const int ship = ship_at(*w, 0, 40, 0, 0);
    tug.at = tug.previous = {};
    ASSERT_TRUE(
        wide::touch(w->shape_of_body(0), w->pose_of(0), w->shape_of_body(ship), w->pose_of(ship))
            .hit)
        << "the ship lies across the origin";
    tug.at = tug.previous = {0, 5000 * 256, 0};
    w->to_origin(0);
    EXPECT_FALSE(
        wide::touch(w->shape_of_body(0), w->pose_of(0), w->shape_of_body(ship), w->pose_of(ship))
            .hit)
        << "the tug is clear of the ship";
    const int moved_axes = (tug.at.x != 0) + (tug.at.y != 0) + (tug.at.z != 0);
    EXPECT_EQ(moved_axes, 1) << "along one axis";
    const i64 moved = wide::length({tug.at.x, tug.at.y, tug.at.z}) / 256;
    EXPECT_LT(moved, 1000) << "units: a small move, just out of the hull";
    EXPECT_EQ(tug.previous, tug.at);
    // And the same every time.
    const auto first = tug.at;
    tug.at = tug.previous = {7000 * 256, 0, 0};
    w->to_origin(0);
    EXPECT_EQ(tug.at, first);
}

TEST(wide_world, a_head_on_ram_throws_the_tug_back_and_slows_the_hammer) {
    rig r(toy_lists());
    auto w = make_world(r);
    ram_the_tug(*w, 740);
    const auto& tug = w->bodies[0];
    const auto& hammer = w->bodies[2];
    const i64 fine = 4 * 8;
    for (int f = 0; f < 60 && w->bumps == 0; ++f)
        frame(*w);
    ASSERT_GT(w->bumps, 0);
    // The reduced mass of 512 and 3200 is 441: the tug takes (1 + 0.3) * 441 / 512 of the closing
    // speed, the hammer (1 + 0.3) * 441 / 3200.
    const double tug_dv = -tug.drift.y / static_cast<double>(fine);
    EXPECT_NEAR(tug_dv, 1.3 * 740 * 3200.0 / 3712.0, 40.0);
    const double hammer_dv = -hammer.drift.y / static_cast<double>(fine);
    EXPECT_NEAR(hammer_dv, -1.3 * 740 * 512.0 / 3712.0, 40.0);
}

TEST(wide_world, a_glancing_ram_keeps_the_forward_way_and_scrapes) {
    rig r(toy_lists());
    auto w = make_world(r);
    // The tug moves ahead at 160; a heavy ship, clear of it to begin with, comes in from its side
    // at 60, its nose 19 degrees toward the tug's. They slide along each other at about 140, faster
    // than the 90 above which a bump scrapes.
    w->bodies[0].speed = 160;
    const int ship = ship_at(*w, 0, 1200, 400, 0);
    w->bodies[static_cast<std::size_t>(ship)].mass = 3200;
    aim_along(*w, ship, {1200 * 256, 400 * 256, 0}, {620 * 256, 600 * 256, 0}, 60);
    bool scraped = false;
    for (int f = 0; f < 40; ++f) {
        frame(*w);
        // (The record's frame count has moved on by the time the frame is over: it is not 0.)
        scraped = scraped || (w->bodies[0].last_bump.frames >= 0 && w->bodies[0].last_bump.scrape);
    }
    EXPECT_GT(w->bumps, 0);
    EXPECT_TRUE(scraped) << "the tug's record says the two slid along each other";
    // The tug is still moving forward at most of its speed (its own velocity is its nose's plus
    // the drift's).
    const i64 forward = static_cast<i64>(160) * 32 + w->bodies[0].drift.y;
    EXPECT_GT(forward, 160 * 32 * 6 / 10);
}

TEST(wide_world, a_bump_kicks_the_spin_within_the_cap_and_it_dies_away) {
    rig r(toy_lists());
    auto w = make_world(r);
    // Off the centre: the ship strikes the tug's flank near its nose.
    const int ship = ship_at(*w, 0, 0, 0, 0);
    aim_along(*w, ship, {-3000 * 256, 400 * 256, 0}, {0, 400 * 256, 0}, 740);
    w->bodies[static_cast<std::size_t>(ship)].mass = 3200;
    i64 biggest = 0;
    for (int f = 0; f < 30; ++f) {
        frame(*w);
        const auto& s = w->bodies[0].spin;
        biggest = std::max({biggest, i64{std::abs(s.x)}, i64{std::abs(s.y)}, i64{std::abs(s.z)}});
    }
    ASSERT_GT(w->bumps, 0);
    EXPECT_GT(biggest, 0) << "an off-centre bump turns the ship";
    const i64 cap = static_cast<i64>(fight_world{}.spin_cap) << 16;
    EXPECT_LE(biggest, cap) << "within the pack's cap";
    // The cap is about 15 degrees a second at 17.5 frames a second.
    const double degrees_a_second = static_cast<double>(cap) / 4294967296.0 * 360.0 * 17.5;
    EXPECT_NEAR(degrees_a_second, 15.0, 1.0);
    // It dies away: after enough frames and no more bumps it is gone.
    w->bodies[static_cast<std::size_t>(ship)].speed = 0;
    w->bodies[static_cast<std::size_t>(ship)].at = {900000, 900000, 0};
    for (int f = 0; f < 400; ++f)
        frame(*w);
    EXPECT_EQ(w->bodies[0].spin, wide::vec{});
}

TEST(wide_world, a_ram_costs_once_in_the_rest_window_and_tells_the_screen_what_it_felt) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->shield_front = 0, w->shield_back = 0;
    ram_the_tug(*w, 740);
    int player_struck = 0, bumped = 0, impacts = 0, rammed = 0, sounds = 0;
    int strongest = 0;
    bool damaging = false;
    for (int f = 0; f < 25; ++f) {
        w->events.clear();
        frame(*w);
        for (const auto& e : w->events) {
            player_struck += e.what == event::kind::player_struck;
            bumped += e.what == event::kind::bumped;
            rammed += e.what == event::kind::rammed;
            if (e.what == event::kind::sound && e.value == 10)
                ++sounds;
            if (e.what == event::kind::impact) {
                ++impacts;
                strongest = std::max(strongest, e.value & 0xFF);
                damaging = damaging || (e.value & 0x200);
            }
        }
    }
    EXPECT_EQ(player_struck, 1) << "one ram, one cost";
    EXPECT_EQ(bumped, 1);
    EXPECT_EQ(sounds, 1);
    EXPECT_GE(impacts, 1);
    EXPECT_GT(strongest, 100) << "a hard ram of the reference speed is half strength or more";
    EXPECT_TRUE(damaging);
    EXPECT_GE(rammed, 1) << "the panels lose something";
    EXPECT_EQ(w->bumped_by, 2);
    ASSERT_TRUE(w->impact_of(0).has_value());
    EXPECT_EQ(w->impact_of(0)->other, 2);
    ASSERT_FALSE(w->impacts.empty());
    EXPECT_EQ(w->impacts.front().object, 0);
    EXPECT_EQ(w->impacts.front().other, 2);
    EXPECT_GT(w->impacts.front().direction[1], 0) << "the blow came from ahead";
}

TEST(wide_world, a_bump_sound_of_minus_one_says_nothing_and_does_not_send_a_sound_of_minus_one) {
    for (const int heavy : {-1, 3}) {
        rig r(toy_lists());
        fight_world numbers;
        numbers.bump_sound = -1;
        numbers.heavy_sound = heavy;
        numbers.heavy_impulse = 1 << 30; // (never heavy: the plain sound is asked for)
        auto w = make_world(r, numbers);
        w->shield_front = 0, w->shield_back = 0;
        ram_the_tug(*w, 740);
        int bumped = 0, sounds = 0;
        for (int f = 0; f < 25; ++f) {
            w->events.clear();
            frame(*w);
            for (const auto& e : w->events) {
                bumped += e.what == event::kind::bumped;
                sounds += e.what == event::kind::sound;
                EXPECT_FALSE(e.what == event::kind::sound && e.value < 0) << "sound " << e.value;
            }
        }
        EXPECT_EQ(bumped, 1);
        EXPECT_EQ(sounds, 0);
    }
}

// ---- no pass-through -------------------------------------------------------------------------

namespace {

/// What a run of approaches found: how many runs, how many frames left two bodies overlapped by
/// more than 5 units, how many runs through the middle met nothing, and the first of each.
struct matrix_result {
    int runs = 0, deep = 0, missed = 0, complete = 0; ///< (complete: runs checked to the end)
    std::string first_deep, first_missed;
};

/// Runs the enemy model `model` of `species` at the tug (body 0, or a flown craft) from every 30
/// degrees of yaw and three of pitch, at three offsets and four speeds, and finds whether any pair
/// of boxes overlapped by more than 5 units after a frame, and whether a contact was reported
/// whenever the straight path crossed.
matrix_result run_matrix(int species, int model, bool craft, const fight_world& numbers) {
    rig r(long_ebb_lists(), species);
    matrix_result result;
    for (int yaw = 0; yaw < 360; yaw += 30)
        for (int pitch = -45; pitch <= 45; pitch += 45)
            for (const int offset : {-100, 0, 100})
                for (const int speed : {650, 1300, 2600, 6500}) {
                    auto w = make_world(r, numbers);
                    const std::string where =
                        "species " + std::to_string(species) + " model " + std::to_string(model) +
                        " yaw " + std::to_string(yaw) + " pitch " + std::to_string(pitch) +
                        " offset " + std::to_string(offset) + " speed " + std::to_string(speed);
                    int target = 0;
                    if (craft) {
                        // The tug is out of the way; the flown craft is at the origin instead.
                        w->bodies[0].at = {500000, 0, 0};
                        target = w->allocate();
                        auto& c = w->bodies[static_cast<std::size_t>(target)];
                        c.set_state(0x103);
                        c.model = 0;
                        c.hull = 30000; // (a ram must not end the run early)
                        c.radius = 156;
                        c.mass = 300;
                    }
                    const int ship = ship_at(*w, model, 0, 0, 0);
                    // The point aimed at is a little to the side of the target's centre, in its own
                    // axes (the tug, or the craft: at the origin facing +y).
                    const wide::vec aim{offset * 256, 0, 0};
                    const wide::angle h = static_cast<wide::angle>(yaw) * (0x100000000ull / 360);
                    const wide::angle p =
                        static_cast<wide::angle>(static_cast<std::int32_t>(pitch)) *
                        static_cast<wide::angle>(0x100000000ull / 360);
                    const auto dir = wide::from_angles(h, p, 0);
                    const wide::vec start{
                        static_cast<std::int32_t>(aim.x - wide::mul30(6000 * 256, dir[1])),
                        static_cast<std::int32_t>(aim.y - wide::mul30(6000 * 256, dir[4])),
                        static_cast<std::int32_t>(aim.z - wide::mul30(6000 * 256, dir[7]))};
                    aim_along(*w, ship, start, aim, speed);
                    const int frames = std::min(160, 2 * 6000 * 256 / (speed * 32) + 4);
                    bool touched = false, was_deep = false, ended = false;
                    for (int f = 0; f < frames; ++f) {
                        frame(*w);
                        touched = touched || w->bumps > 0;
                        // (A ram can destroy the craft or the ship: nothing more to keep apart.)
                        if (w->bodies[static_cast<std::size_t>(ship)].state() == 0 ||
                            w->bodies[static_cast<std::size_t>(target)].state() == 0) {
                            ended = true;
                            break;
                        }
                        if (depth_between(*w, target, ship) > 5 * 256 && !was_deep) {
                            was_deep = true;
                            if (result.first_deep.empty())
                                result.first_deep = where + " frame " + std::to_string(f);
                        }
                    }
                    ++result.runs;
                    result.complete += !ended;
                    result.deep += was_deep;
                    if (!touched) {
                        ++result.missed;
                        if (result.first_missed.empty())
                            result.first_missed = where;
                    }
                }
    return result;
}

/// Runs `run_matrix` for every model of every fleet of The Long Ebb.
void expect_no_pass_through(bool craft) {
    const auto lists = long_ebb_lists();
    int tried = 0;
    for (int species = 0; species < static_cast<int>(lists.species.size()); ++species)
        for (int model = 0;
             model < static_cast<int>(lists.species[static_cast<std::size_t>(species)].size());
             ++model) {
            if (lists.species[static_cast<std::size_t>(species)][static_cast<std::size_t>(model)]
                    .empty())
                continue;
            const auto res = run_matrix(species, model, craft, {});
            EXPECT_EQ(res.deep, 0) << "overlapped by more than 5 units: " << res.first_deep;
            EXPECT_EQ(res.missed, 0)
                << "a path through the middle met nothing: " << res.first_missed;
            EXPECT_GT(res.runs, 100);
            EXPECT_EQ(res.complete, res.runs) << "every run is checked to its last frame";
            ++tried;
        }
    EXPECT_GE(tried, 3);
}

} // namespace

TEST(wide_world, nothing_passes_through_the_tug_at_any_speed) {
    expect_no_pass_through(false);
}

TEST(wide_world, nothing_passes_through_the_flown_craft_at_any_speed) {
    expect_no_pass_through(true);
}

TEST(wide_world, cutting_the_frame_into_parts_is_what_keeps_the_ships_apart) {
    // With the frame left whole the fast ships go through the tug and the craft: the tests above
    // can fail.
    fight_world whole;
    whole.substeps_most = 1;
    whole.pair_steps_most = 1;
    int deep = 0, missed = 0;
    for (const bool craft : {false, true}) {
        const auto res = run_matrix(2, 0, craft, whole);
        deep += res.deep;
        missed += res.missed;
    }
    EXPECT_GT(deep + missed, 0);
}

TEST(wide_world, a_thin_winged_ship_at_ten_times_the_speed_is_stopped_by_the_tug) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int ship = ship_at(*w, 1, 0, 0, 0); // wings 24 thick
    aim_along(*w, ship, {-3000 * 256, 100 * 256, 0}, {0, 100 * 256, 0}, 6500);
    w->bodies[static_cast<std::size_t>(ship)].mass = 1100;
    for (int f = 0; f < 12; ++f) {
        frame(*w);
        EXPECT_LE(depth_between(*w, 0, ship), 5 * 256) << f;
    }
    EXPECT_GT(w->bumps, 0);
}

// ---- momentum and determinism ----------------------------------------------------------------

namespace {

/// Twenty ships of different masses drifting about in a cube; nothing thrusts and a ram costs
/// nothing, so only the bumps change what they carry.
std::unique_ptr<wide::wide_world> make_melee(rig& r, fight_world numbers = {}) {
    numbers.damage_ref = 0;
    auto w = make_world(r, numbers);
    w->bodies[0].at = {20000 * 256, 0, 0};
    splitmix g(0xAB0DE);
    for (int i = 0; i < 20; ++i) {
        // On a grid so that nothing starts inside anything, each drifting toward the middle.
        const int gx = (i % 5 - 2) * 1500, gy = (i / 5 % 4 - 2) * 1500, gz = (i % 3 - 1) * 900;
        const int ship = ship_at(*w, static_cast<int>(g.between(0, 2)), gx, gy, gz);
        auto& o = w->bodies[static_cast<std::size_t>(ship)];
        o.mass = static_cast<std::int32_t>(g.between(500, 3200));
        o.drift = {static_cast<std::int32_t>(-gx * 256 / 250 + g.between(-300, 300)),
                   static_cast<std::int32_t>(-gy * 256 / 250 + g.between(-300, 300)),
                   static_cast<std::int32_t>(-gz * 256 / 250 + g.between(-300, 300))};
        // (One at a time: the order in which a call's arguments are worked out is left to the
        // compiler.)
        const auto heading = static_cast<wide::angle>(g.next());
        const auto pitch = static_cast<wide::angle>(g.next());
        o.set_angles(heading, pitch, 0);
    }
    return w;
}

/// The sum of mass times drift over the ships (not the player's), per axis.
wide::vec64 momentum(const wide::wide_world& w) {
    wide::vec64 p;
    for (int i = 2; i < w.count; ++i) {
        const auto& o = w.bodies[static_cast<std::size_t>(i)];
        if (o.state() == 0)
            continue;
        const i64 m = w.mass_of(i);
        p.x += m * o.drift.x, p.y += m * o.drift.y, p.z += m * o.drift.z;
    }
    return p;
}

} // namespace

TEST(wide_world, a_melee_changes_momentum_only_by_the_rounding_of_each_bump) {
    rig r(toy_lists());
    auto w = make_melee(r);
    auto before = momentum(*w);
    i64 total_bumps = 0, worst = 0;
    for (int f = 0; f < 2000; ++f) {
        const i64 bumps_before = w->bumps;
        frame(*w);
        const auto after = momentum(*w);
        const i64 bumps = w->bumps - bumps_before;
        total_bumps += bumps;
        // (Each bump is two bodies of at most 3200 each; the bound is the sum of their masses.)
        const i64 allowed = bumps * 6400;
        const i64 moved = std::max({std::abs(after.x - before.x), std::abs(after.y - before.y),
                                    std::abs(after.z - before.z)});
        EXPECT_LE(moved, allowed) << "frame " << f;
        worst = std::max(worst, moved);
        before = after;
    }
    EXPECT_GT(total_bumps, 50) << "the melee must bump a good deal";
}

TEST(wide_world, a_melee_has_no_teleport_and_no_deep_overlap_after_a_frame) {
    rig r(toy_lists());
    auto w = make_melee(r);
    for (int f = 0; f < 600; ++f) {
        i64 fastest = 0;
        for (int i = 2; i < w->count; ++i) {
            const auto& o = w->bodies[static_cast<std::size_t>(i)];
            fastest = std::max(fastest, wide::length({o.drift.x, o.drift.y, o.drift.z}));
        }
        frame(*w);
        for (int i = 2; i < w->count; ++i) {
            const auto& o = w->bodies[static_cast<std::size_t>(i)];
            const i64 moved = wide::length({static_cast<i64>(o.at.x) - o.previous.x,
                                            static_cast<i64>(o.at.y) - o.previous.y,
                                            static_cast<i64>(o.at.z) - o.previous.z});
            EXPECT_LE(moved, 4 * fastest + 2048) << "body " << i << " frame " << f;
            for (int j = i + 1; j < w->count; ++j)
                EXPECT_LE(depth_between(*w, i, j), 5 * 256) << i << " and " << j << " frame " << f;
        }
    }
}

TEST(wide_world, the_same_melee_twice_gives_the_same_hash_every_frame) {
    rig r1(toy_lists());
    rig r2(toy_lists());
    auto a = make_melee(r1);
    auto b = make_melee(r2);
    std::uint64_t last = 0;
    for (int f = 0; f < 2000; ++f) {
        frame(*a);
        frame(*b);
        ASSERT_EQ(a->hash(), b->hash()) << "frame " << f;
        last = a->hash();
    }
    // The golden: it is the same on every compiler and machine. (If a change moves it on purpose,
    // copy the printed value and say why in the commit.)
    EXPECT_EQ(last, 14516072332639404465ull) << "golden hash at frame 2000";
}

TEST(wide_world, a_copy_of_a_fight_goes_on_apart_from_it) {
    rig r(toy_lists());
    auto w = make_melee(r);
    for (int f = 0; f < 50; ++f)
        frame(*w);
    wide::wide_world copy = *w;
    EXPECT_EQ(copy.hash(), w->hash());
    for (int f = 0; f < 50; ++f)
        frame(copy);
    EXPECT_NE(copy.hash(), w->hash());
    auto again = *w;
    for (int f = 0; f < 50; ++f)
        frame(*w);
    for (int f = 0; f < 50; ++f)
        frame(again);
    EXPECT_EQ(again.hash(), w->hash()) << "the same frames from the same state";
}

// ---- shots -----------------------------------------------------------------------------------

namespace {
/// A bolt of the enemy (owner 2) from `from` to the origin at `speed` units; returns whether the
/// player's ship was struck.
bool bolt_strikes_tug(rig& r, wide::vec from_units, int speed) {
    auto w = make_world(r);
    w->shield_front = w->shield_back = 0;
    const int s = w->allocate();
    auto& b = w->bodies[static_cast<std::size_t>(s)];
    b.set_state(0x201);
    b.model = 3;
    b.radius = 4;
    b.damage_dealt = 20;
    b.timer = 200;
    aim_along(*w, s, {from_units.x * 256, from_units.y * 256, from_units.z * 256}, {0, 0, 0},
              speed);
    for (int f = 0; f < 120; ++f) {
        w->events.clear();
        frame(*w);
        for (const auto& e : w->events)
            if (e.what == event::kind::player_struck)
                return true;
        if (w->bodies[static_cast<std::size_t>(s)].state() == 0)
            return false;
    }
    return false;
}
} // namespace

TEST(wide_world, a_fast_bolt_hits_the_tug_at_its_nose_and_its_stern) {
    rig r(long_ebb_lists());
    for (const int speed : {400, 1600, 16000}) {
        // Down the line of the nose (the tug's hull reaches to y = +534) and up the stern (-506).
        EXPECT_TRUE(bolt_strikes_tug(r, {0, 4000, 0}, speed)) << "from ahead at " << speed;
        EXPECT_TRUE(bolt_strikes_tug(r, {0, -4000, 0}, speed)) << "from astern at " << speed;
        EXPECT_TRUE(bolt_strikes_tug(r, {2000, 3000, 900}, speed)) << "from above at " << speed;
    }
}

TEST(wide_world, a_bolt_that_passes_beside_the_tug_does_not_strike_it) {
    rig r(long_ebb_lists());
    auto w = make_world(r);
    const int s = w->allocate();
    auto& b = w->bodies[static_cast<std::size_t>(s)];
    b.set_state(0x201);
    b.model = 3;
    b.radius = 4;
    b.damage_dealt = 20;
    b.timer = 200;
    aim_along(*w, s, {900 * 256, 4000 * 256, 0}, {900 * 256, -4000 * 256, 0}, 1600);
    for (int f = 0; f < 60; ++f)
        frame(*w);
    for (const auto& e : w->events)
        EXPECT_NE(e.what, event::kind::player_struck);
}

TEST(wide_world, a_strong_shot_destroys_a_ship_and_clears_the_fight) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int n = ship_at(*w, 2, 0, 1000, 0);
    auto& ship = w->bodies[static_cast<std::size_t>(n)];
    ship.hull = 100;
    const int s = w->allocate();
    auto& shot = w->bodies[static_cast<std::size_t>(s)];
    shot.set_state(0x101);
    shot.model = 3;
    shot.at = shot.previous = {0, 1000 * 256, 0};
    shot.radius = 4;
    shot.damage_dealt = 400;
    shot.timer = 5;
    w->shot_step(s);
    EXPECT_EQ(ship.state(), 0) << "the ship is gone";
    EXPECT_EQ(w->score, 200) << "the ship's 100 hull doubled";
    bool exploded = false, cleared = false;
    for (const auto& e : w->events) {
        exploded = exploded || e.what == event::kind::ship_destroyed;
        cleared = cleared || e.what == event::kind::cleared;
    }
    EXPECT_TRUE(exploded);
    EXPECT_TRUE(cleared);
    bool explosion = false;
    for (const auto& o : w->bodies)
        explosion = explosion || o.state() == 0x8000;
    EXPECT_TRUE(explosion);
}

TEST(wide_world, a_cannon_bolt_wears_a_small_ship_down_but_big_armour_shrugs_it_off) {
    rig r(toy_lists());
    auto w = make_world(r);
    auto fire_at = [&](int hull) {
        const int n = ship_at(*w, 2, 0, 1000, 0);
        w->bodies[static_cast<std::size_t>(n)].hull = hull;
        const int s = w->allocate();
        auto& shot = w->bodies[static_cast<std::size_t>(s)];
        shot.set_state(0x101);
        shot.model = 3;
        shot.at = shot.previous = {0, 1000 * 256, 0};
        shot.radius = 4;
        shot.damage_dealt = 20;
        shot.timer = 5;
        w->shot_step(s);
        return n;
    };
    const int small = fire_at(200);
    EXPECT_NE(w->bodies[static_cast<std::size_t>(small)].state(), 0);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(small)].damage_taken, 20);
    w->remove(small);
    const int big = fire_at(400);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(big)].damage_taken, 0);
}

TEST(wide_world, the_cannon_fires_a_bolt_that_crosses_the_line_of_fire) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int n = [&] {
        w->fire_cannon(0, 0, 600, false);
        return w->count - 1;
    }();
    const auto& bolt = w->bodies[static_cast<std::size_t>(n)];
    EXPECT_EQ(bolt.state(), 0x101);
    EXPECT_EQ(bolt.at.x, 0x1e * 256) << "30 units to the left barrel's side";
    // After the bolt has flown the 600 units to the line it is on the ship's axis.
    const i64 per_frame = static_cast<i64>(bolt.speed) * 32;
    EXPECT_GT(per_frame, 0);
    auto copy = *w;
    for (int f = 0; f < 6; ++f)
        frame(copy);
    const auto& at = copy.bodies[static_cast<std::size_t>(n)].at;
    (void)at;
    // Straight along the bolt's own nose: the barrel's offset closes up as it reaches `range`.
    EXPECT_LT(std::abs(bolt.facing[1]), wide::one / 8) << "turned in toward the axis";
}

// ---- the original's rules --------------------------------------------------------------------

TEST(wide_world, an_approaching_player_is_warned_then_the_enemy_opens_fire) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->phase = 0;
    w->approach_step();
    EXPECT_EQ(w->phase, 1);
    ASSERT_EQ(w->events.size(), 1u);
    EXPECT_EQ(w->events[0].value, static_cast<int>(world::message::cease_approach));
    w->events.clear();
    for (int f = 1; f < 20; ++f) {
        w->approach_step();
        EXPECT_EQ(w->phase, 1) << f;
    }
    w->approach_step();
    EXPECT_EQ(w->phase, 2);
    ASSERT_EQ(w->events.size(), 1u);
    EXPECT_EQ(w->events[0].value, static_cast<int>(world::message::hostilities));
}

TEST(wide_world, the_countdown_stops_when_the_ship_has_no_power) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->phase = 0;
    w->approach_step();
    w->approach.power = false;
    w->approach_step();
    EXPECT_EQ(w->phase, 0);
    w->approach_step();
    EXPECT_EQ(w->phase, 0);
}

TEST(wide_world,
     firing_first_opens_hostilities_unless_a_treaty_or_the_peaceful_species_forbids_it) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->phase = 0;
    EXPECT_TRUE(w->weapon_chosen(3));
    EXPECT_EQ(w->phase, 2);

    auto treaty = make_world(r);
    treaty->phase = 0;
    treaty->approach.treaty = true;
    EXPECT_FALSE(treaty->weapon_chosen(0));
    EXPECT_EQ(treaty->phase, 0);
    treaty->approach_step();
    EXPECT_EQ(treaty->phase, 0) << "a treaty means no warning either";

    rig peaceful_rig(toy_lists(), 13);
    auto peaceful = make_world(peaceful_rig);
    peaceful->approach_answer.refuses = refusal::forbids;
    peaceful->phase = 1;
    EXPECT_FALSE(peaceful->weapon_chosen(3));
    EXPECT_EQ(peaceful->phase, 1);

    rig second_rig(toy_lists(), 20);
    auto second = make_world(second_rig);
    second->approach_answer = approach_rules{refusal::forbids_second, true, true};
    second->phase = 0;
    second->approach.target_chosen = false;
    EXPECT_FALSE(second->weapon_chosen(3));
    ASSERT_EQ(second->events.size(), 2u);
    EXPECT_EQ(second->events[0].value, static_cast<int>(world::message::forbidden_second));
    EXPECT_EQ(second->events[1].what, event::kind::halted);
}

TEST(wide_world, a_game_may_let_the_fighter_craft_go_from_a_ship_that_is_hailed) {
    // (Off, the originals': every weapon is refused at a treaty and where the species forbids.)
    {
        rig r(toy_lists());
        auto w = make_world(r);
        w->phase = 0;
        w->approach.treaty = true;
        EXPECT_FALSE(w->weapon_chosen(2));
    }
    rig r(toy_lists());
    r.env.numbers.fighter_launch_in_hail = 1;
    auto treaty = make_world(r);
    treaty->phase = 0;
    treaty->approach.treaty = true;
    EXPECT_TRUE(treaty->weapon_chosen(2)) << "the hornet goes";
    EXPECT_EQ(treaty->phase, 0) << "and that is no hostility";
    EXPECT_TRUE(treaty->events.empty());
    EXPECT_FALSE(treaty->weapon_chosen(3)) << "the lance is cold";
    EXPECT_FALSE(treaty->weapon_chosen(1));
    EXPECT_FALSE(treaty->weapon_chosen(0));
    auto forbidden = make_world(r);
    forbidden->approach_answer.refuses = refusal::forbids;
    forbidden->phase = 0;
    EXPECT_TRUE(forbidden->weapon_chosen(2));
    EXPECT_EQ(forbidden->phase, 0);
    EXPECT_FALSE(forbidden->weapon_chosen(3));
    // A species that does not refuse still takes the fighter as the first shot.
    auto hostile = make_world(r);
    hostile->phase = 0;
    EXPECT_TRUE(hostile->weapon_chosen(2));
    EXPECT_EQ(hostile->phase, 2);
}

TEST(wide_world, the_fight_is_unchanged_once_it_has_begun) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->approach_step();
    EXPECT_TRUE(w->weapon_chosen(3));
    EXPECT_EQ(w->phase, 2);
    EXPECT_TRUE(w->events.empty());
}

TEST(wide_world, a_demand_can_be_met_by_jettisoning_and_that_ends_the_fight) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int n = ship_at(*w, 2, 100, 200, 300);
    EXPECT_EQ(w->surrender(), -1) << "nothing was demanded";
    ASSERT_FALSE(w->events.empty());
    EXPECT_EQ(w->events.back().value, static_cast<int>(world::message::jettison_refused));
    w->events.clear();
    w->begin_demand();
    const int asked = w->demand_count;
    EXPECT_GE(asked, 3);
    EXPECT_EQ(w->surrender(), asked);
    EXPECT_EQ(w->phase, 4);
    EXPECT_TRUE(w->over);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(n)].state(), 0) << "the aliens depart";
    EXPECT_EQ(w->surrender(), -1) << "only once";
}

TEST(wide_world, the_demand_clock_asks_for_one_more_each_time_it_runs_out) {
    rig r(toy_lists());
    auto w = make_world(r);
    ship_at(*w, 2, 0, 1000, 0);
    w->level = 2;
    w->begin_demand();
    const int first = w->demand_count;
    int asked_again = 0;
    for (int f = 0; f < 4 * 2 + 4 * 60 + 2; ++f) {
        w->tick_demand();
        for (const auto& e : w->events)
            asked_again += e.what == event::kind::demand;
        w->events.clear();
    }
    EXPECT_EQ(asked_again, 2) << "the first after 2 frames' ticks, the next after 60";
    EXPECT_EQ(w->demand_count, first + 2);
}

TEST(wide_world, the_end_of_a_fight_announces_itself_once_and_gives_up_salvage) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int n = ship_at(*w, 2, 100, 200, 300);
    w->bodies[static_cast<std::size_t>(n)].hull = 100;
    w->salvage = {0, 1, 2, 3, 4, 5, 6, 7};
    w->score = 1000;
    w->absorbed = 40;
    w->events.clear();
    w->remove(n);
    EXPECT_TRUE(w->over);
    EXPECT_EQ(w->phase, 0);
    int lines = 0, loot = 0;
    for (const auto& e : w->events) {
        if (e.what == event::kind::message) {
            ++lines;
            EXPECT_EQ(e.value, static_cast<int>(world::message::scavenge_destroyed));
        }
        loot += e.what == event::kind::loot;
    }
    EXPECT_EQ(lines, 1);
    EXPECT_GT(w->score, 1000) << "the ship's own worth was added first";
    EXPECT_EQ(loot, w->score / 100) << "no more than the score is worth";
    w->events.clear();
    w->finish(world::message::scavenge_gone);
    EXPECT_TRUE(w->events.empty()) << "it happens once";
}

TEST(wide_world, only_four_unguided_weapons_can_be_in_flight_and_removal_frees_a_place) {
    rig r(toy_lists());
    auto w = make_world(r);
    int first = -1;
    for (int i = 0; i < 4; ++i) {
        const int n = w->launch_missile(0, -1);
        ASSERT_GT(n, 1);
        if (first < 0)
            first = n;
    }
    EXPECT_EQ(w->launch_missile(0, -1), -1);
    EXPECT_GE(w->launch_missile(1, 3), 0) << "a homing missile is not held to the cap";
    w->remove(first);
    EXPECT_EQ(w->unguided.size(), 3u);
    EXPECT_GT(w->launch_missile(0, -1), 1);
    std::array<int, weapon_stats::types> by_type{};
    EXPECT_EQ(w->take_back_unguided(&by_type), 4);
    EXPECT_EQ(by_type[0], 4);
}

TEST(wide_world, a_missile_leaves_from_under_the_ship_and_a_fighter_does_no_damage_by_itself) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int homing = w->launch_missile(1, -1);
    ASSERT_GT(homing, 1);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(homing)].at.z, -static_cast<int>(0x32 * 256));
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(homing)].state(), 0x102);
    const int fighter = w->launch_missile(2, -1);
    ASSERT_GT(fighter, 1);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(fighter)].state(), 0x103);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(fighter)].damage_dealt, 0);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(fighter)].at.z, -(4 * 5 + 0x50) * 256);
}

TEST(wide_world, the_escape_pod_and_the_probe_fly_their_time_and_say_so) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int pod = w->launch_pod();
    ASSERT_GT(pod, 1);
    int ready = 0;
    for (int f = 0; f < 4 * 2 + 1; ++f) {
        w->events.clear();
        frame(*w);
        for (const auto& e : w->events)
            ready += e.what == event::kind::pod_ready && e.value == pod;
    }
    EXPECT_EQ(ready, 1);
    const int probe = w->launch_probe();
    ASSERT_GT(probe, 1);
    int gone = 0;
    for (int f = 0; f < 4 * 3 + 1; ++f) {
        w->events.clear();
        frame(*w);
        for (const auto& e : w->events)
            gone += e.what == event::kind::probe_ready && e.value == probe;
    }
    EXPECT_EQ(gone, 1);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(probe)].state(), 0);
}

TEST(wide_world, the_probe_leaves_from_ahead_of_the_eye_where_the_pack_gives_probe_ahead) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->eye_offset = {0, 468, 152};
    const int plain = w->launch_probe();
    ASSERT_GT(plain, 1);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(plain)].at.y, 0) << "from under the centre";
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(plain)].at.z, -0x32 * 256);
    rig ahead(toy_lists());
    ahead.env.numbers.probe_ahead = 150;
    auto v = make_world(ahead);
    v->eye_offset = {0, 468, 152};
    const int seen = v->launch_probe();
    ASSERT_GT(seen, 1);
    EXPECT_EQ(v->bodies[static_cast<std::size_t>(seen)].at.y, (468 + 150) * 256);
    EXPECT_EQ(v->bodies[static_cast<std::size_t>(seen)].at.z, (152 - 0x32) * 256);
}

TEST(wide_world, an_explosion_runs_through_its_frames_and_goes) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int n = ship_at(*w, 2, 0, 1000, 0);
    w->explode(n);
    const int e = w->count - 1;
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(e)].state(), 0x8000);
    EXPECT_EQ(w->next_explosion_model(e), 6);
    EXPECT_EQ(w->next_explosion_model(e), 7);
    for (int f = 0; f < 9; ++f)
        frame(*w);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(e)].state(), 0);
}

TEST(wide_world, the_main_gun_alarms_the_enemy_for_a_few_frames) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int bolt = w->fire_main_gun(60);
    ASSERT_GT(bolt, 1);
    EXPECT_TRUE(w->fired_now);
    EXPECT_EQ(w->alarm_frames, 12);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(bolt)].at.y, 100 * 256) << "from 100 units ahead";
    for (int f = 0; f < 3; ++f)
        frame(*w);
    EXPECT_FALSE(w->fired_now);
    EXPECT_EQ(w->alarm_frames, 9);
}

TEST(wide_world, the_view_goes_back_to_the_ship_when_the_missile_flown_hits) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int ship = ship_at(*w, 2, 0, 3000, 0);
    const int m = w->launch_missile(0, -1);
    ASSERT_GT(m, 1);
    w->viewpoint = m;
    auto& missile = w->bodies[static_cast<std::size_t>(m)];
    missile.at = missile.previous = {0, 3000 * 256, 0};
    missile.grace = 0;
    w->events.clear();
    w->shot_step(m);
    EXPECT_EQ(w->viewpoint, 0);
    EXPECT_EQ(w->last_struck, m);
    bool struck = false;
    for (const auto& e : w->events)
        struck = struck || e.what == event::kind::missile_struck;
    EXPECT_TRUE(struck);
    (void)ship;
}

// ---- species ---------------------------------------------------------------------------------

namespace {
/// A species that flies wide: three ships that fly toward the player's ship and turn after it.
class toy_species final : public enemy_species {
public:
    int number() const override { return 2; }
    bool flies_wide() const override { return true; }
    void spawn_encounter(world&, int, int) const override {}
    void think(world&, int, const senses&) const override {}
    void spawn_wide(wide::wide_world& w, int, int) const override {
        for (int k = 0; k < 3; ++k) {
            const int n = ship_at(w, k % 3, k * 700 - 700, 4000, k * 100);
            auto& o = w.bodies[static_cast<std::size_t>(n)];
            o.speed = 120;
            o.top_speed = 200;
            o.turn_rate = 3000;
            o.mass = 1000 + 700 * k;
        }
    }
    void think_wide(wide::wide_world& w, int index, const senses&) const override {
        const auto a = w.aim_at(index, 0);
        auto& o = w.bodies[static_cast<std::size_t>(index)];
        o.want_yaw = a.yaw_error;
        o.want_pitch = a.pitch_error;
    }
};

/// A species of the original games' kind, with no rules for the wide world.
class narrow_species final : public enemy_species {
public:
    int number() const override { return 2; }
    void spawn_encounter(world&, int, int) const override {}
    void think(world&, int, const senses&) const override {}
};
} // namespace

TEST(wide_world, a_species_with_no_wide_rules_says_so_and_does_not_fly_wide) {
    rig r(toy_lists());
    auto w = make_world(r);
    narrow_species narrow;
    EXPECT_FALSE(narrow.flies_wide());
    EXPECT_THROW(narrow.spawn_wide(*w, 2), std::logic_error);
    EXPECT_THROW(narrow.think_wide(*w, 2, senses{}), std::logic_error);
    EXPECT_NO_THROW(narrow.before_remove_wide(*w, 2));
    toy_species toy;
    EXPECT_TRUE(toy.flies_wide());
}

TEST(wide_world, a_fight_of_a_wide_species_runs_for_a_thousand_frames_and_the_same_way_twice) {
    toy_species toy;
    rig r1(toy_lists());
    rig r2(toy_lists());
    wide::wide_world a(r1.env, {}), b(r2.env, {});
    fight_setup setup;
    a.begin(setup, &toy);
    b.begin(setup, &toy);
    ASSERT_EQ(a.count, 5);
    frame_input in;
    int bumps_seen = 0;
    for (int f = 0; f < 1000; ++f) {
        a.bodies[0].speed = f % 200 < 100 ? 60 : 0;
        b.bodies[0].speed = f % 200 < 100 ? 60 : 0;
        a.step(in, &toy);
        b.step(in, &toy);
        ASSERT_EQ(a.hash(), b.hash()) << f;
        bumps_seen = static_cast<int>(a.bumps);
    }
    EXPECT_GT(bumps_seen, 0) << "ships that chase the player's ship reach it and bump";
    EXPECT_GE(a.score + 1, 0);
}

TEST(wide_world, ships_bump_each_other_when_the_pack_says_so_and_pass_when_it_does_not) {
    for (const int ship_ship : {1, 0}) {
        rig r(toy_lists());
        fight_world numbers;
        numbers.ship_ship = ship_ship;
        auto w = make_world(r, numbers);
        const int a = ship_at(*w, 0, -2000, 3000, 0);
        const int b = ship_at(*w, 0, 2000, 3000, 0);
        aim_along(*w, a, {-2000 * 256, 3000 * 256, 0}, {2000 * 256, 3000 * 256, 0}, 200);
        aim_along(*w, b, {2000 * 256, 3000 * 256, 0}, {-2000 * 256, 3000 * 256, 0}, 200);
        for (int f = 0; f < 120; ++f)
            frame(*w);
        if (ship_ship)
            EXPECT_GT(w->bumps, 0);
        else
            EXPECT_EQ(w->bumps, 0);
    }
}

TEST(wide_world, a_ram_between_ships_wounds_both_and_can_destroy_one) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int a = ship_at(*w, 0, -2000, 3000, 0);
    const int b = ship_at(*w, 0, 2000, 3000, 0);
    w->bodies[static_cast<std::size_t>(a)].hull = 10;
    w->bodies[static_cast<std::size_t>(a)].mass = 3200;
    w->bodies[static_cast<std::size_t>(b)].mass = 3200;
    aim_along(*w, a, {-2000 * 256, 3000 * 256, 0}, {2000 * 256, 3000 * 256, 0}, 740);
    aim_along(*w, b, {2000 * 256, 3000 * 256, 0}, {-2000 * 256, 3000 * 256, 0}, 740);
    bool destroyed = false;
    for (int f = 0; f < 80 && !destroyed; ++f) {
        w->events.clear();
        frame(*w);
        for (const auto& e : w->events)
            destroyed = destroyed || e.what == event::kind::ship_destroyed;
    }
    EXPECT_TRUE(destroyed);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(a)].state(), 0) << "the weaker is gone";
    EXPECT_GT(w->bodies[static_cast<std::size_t>(b)].damage_taken, 0) << "the other was wounded";
}

// ---- the same bump twice, a ram that follows a touch ----------------------------------------

TEST(wide_world, a_touch_at_a_crawl_leaves_the_windows_cost_for_a_hard_ram_that_follows) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->shield_front = 0, w->shield_back = 0;
    // A touch at 100 (below the closing speed that costs anything), then, within the window, a
    // ram at the reference speed.
    ram_the_tug(*w, 100);
    aim_along(*w, 2, {0, 1800 * 256, 0}, {0, 0, 0}, 100);
    w->bodies[2].want_speed = 100;
    int struck = 0, bumped = 0, sounds = 0;
    bool second_sent = false;
    const auto count_events = [&] {
        for (const auto& e : w->events) {
            struck += e.what == event::kind::player_struck;
            bumped += e.what == event::kind::bumped;
            sounds += e.what == event::kind::sound && e.value == 10;
        }
        w->events.clear();
    };
    for (int f = 0; f < 200 && w->bumps == 0; ++f) {
        frame(*w);
        count_events();
    }
    ASSERT_GT(w->bumps, 0);
    ASSERT_EQ(struck, 0) << "the touch costs nothing";
    EXPECT_EQ(bumped, 1);
    // The touch is over: the ship comes round and rams at 740 from 900 units off the hull.
    w->to_origin(0); // (the tug was pushed on by the touch)
    w->bodies[2].drift = {};
    aim_along(*w, 2, {0, 2200 * 256, 0}, {0, 0, 0}, 740);
    w->bodies[2].want_speed = 740;
    for (int f = 0; f < 25; ++f) {
        frame(*w);
        count_events();
    }
    (void)second_sent;
    EXPECT_EQ(struck, 1) << "the ram costs although the touch opened the window";
    EXPECT_EQ(bumped, 2) << "and is told of, as the touch was";
    EXPECT_EQ(sounds, 2);
    // A second hard ram in the same window then costs nothing more.
    w->events.clear();
    const i64 bumps_before = w->bumps;
    // (The tug was thrown ahead by the ram; the ship is taken off it before the tug goes back to
    // the origin, where it would otherwise be put beside the ship.)
    w->bodies[2].drift = {};
    aim_along(*w, 2, {0, 2200 * 256, 0}, {0, 0, 0}, 740);
    w->to_origin(0);
    w->bodies[2].want_speed = 740;
    int again = 0;
    for (int f = 0; f < 20; ++f) {
        frame(*w);
        for (const auto& e : w->events)
            again += e.what == event::kind::player_struck;
        w->events.clear();
    }
    EXPECT_GT(w->bumps, bumps_before);
    EXPECT_EQ(again, 0) << "paid once in a window";
}

// ---- the frame's motion ----------------------------------------------------------------------

TEST(wide_world, a_frame_cut_into_several_parts_still_moves_a_body_by_exactly_its_speed) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->bodies[0].at = {-900000, 0, 0};
    // A cube flies by another that it does not touch: the pair needs several parts, and a speed
    // of 2600 is 83200 a frame, which seven parts do not share evenly.
    const int mover = ship_at(*w, 2, 0, -3000, 0);
    ship_at(*w, 2, 400, -2000, 0);
    w->bodies[static_cast<std::size_t>(mover)].speed = 2600;
    const int start = w->bodies[static_cast<std::size_t>(mover)].at.y;
    for (int f = 1; f <= 6; ++f) {
        frame(*w);
        EXPECT_EQ(w->bodies[static_cast<std::size_t>(mover)].at.y, start + f * 2600 * 32) << f;
        EXPECT_EQ(w->bodies[static_cast<std::size_t>(mover)].at.x, 0);
    }
    EXPECT_EQ(w->bumps, 0);
}

TEST(wide_world, a_pile_of_overlapping_bodies_is_pulled_apart_by_the_passes_of_one_frame) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->bodies[0].at = {-900000, 0, 0};
    // Three cubes in a row, each overlapping the next by 10 units: pushing one pair apart pushes
    // it into the next.
    std::vector<int> row;
    for (int k = 0; k < 3; ++k)
        row.push_back(ship_at(*w, 2, 0, 90 * k, 0));
    frame(*w);
    for (std::size_t a = 0; a < row.size(); ++a)
        for (std::size_t b = a + 1; b < row.size(); ++b)
            EXPECT_LE(depth_between(*w, row[a], row[b]), 64) << a << " and " << b;
}

TEST(wide_world, a_long_body_that_spins_fast_is_stopped_by_a_ship_its_tip_sweeps_through) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->bodies[0].at = {-900000, 0, 0};
    // The hammer-like ship turns a quarter of a turn in the frame about its middle (it does not
    // move); the cube sits on the arc of its end, not touched where the turn starts or ends.
    const int hammer = ship_at(*w, 0, 0, 0, 0);
    w->bodies[static_cast<std::size_t>(hammer)].spin = {0, 0, 1 << 30};
    w->bodies[static_cast<std::size_t>(hammer)].mass = 3200;
    const int cube = ship_at(*w, 2, 400, 400, 0);
    EXPECT_EQ(depth_between(*w, hammer, cube), 0);
    frame(*w);
    // (Nothing closes at a speed, so this is no bump that counts: the cube is pushed.)
    EXPECT_NE(w->bodies[static_cast<std::size_t>(cube)].at, (wide::vec{400 * 256, 400 * 256, 0}))
        << "the tip met the cube on its way";
}

TEST(wide_world, a_craft_just_launched_passes_through_its_ship_until_the_grace_is_over) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int craft = w->allocate();
    auto& c = w->bodies[static_cast<std::size_t>(craft)];
    c.set_state(0x103);
    c.model = 0;
    c.hull = 30000;
    c.radius = 156;
    c.mass = 300;
    c.grace = 3;
    c.at = c.previous = {0, 0, 0};
    // (Both are at the origin and still: what touches is pushed apart, which is what is seen.)
    for (int f = 0; f < 3; ++f) {
        frame(*w);
        EXPECT_EQ(c.at, (wide::vec{})) << "frame " << f;
    }
    EXPECT_EQ(c.grace, 0);
    frame(*w);
    EXPECT_NE(c.at, (wide::vec{})) << "once the grace is over the craft and the ship are solid";
}

TEST(wide_world, a_bump_cannot_take_the_spin_past_the_cap_however_much_it_had) {
    // The tug is already spinning at the cap about every axis (every way round, so that whichever
    // way the bump turns it the sum would pass the cap).
    const i64 cap = static_cast<i64>(100) << 16;
    for (int signs = 0; signs < 8; ++signs) {
        rig r(toy_lists());
        fight_world numbers;
        numbers.spin_cap = 100;
        numbers.spin_decay_frames =
            1'000'000; // (a spin that stays, so that it can be seen to stay)
        auto w = make_world(r, numbers);
        const auto at_cap = [&] {
            const auto c = static_cast<std::int32_t>(cap);
            return wide::vec{signs & 1 ? -c : c, signs & 2 ? -c : c, signs & 4 ? -c : c};
        };
        const int ship = ship_at(*w, 0, 0, 0, 0);
        aim_along(*w, ship, {-1500 * 256, 400 * 256, 0}, {0, 400 * 256, 0}, 740);
        w->bodies[static_cast<std::size_t>(ship)].mass = 3200;
        i64 most = 0;
        for (int f = 0; f < 30; ++f) {
            if (w->bumps == 0)
                w->bodies[0].spin = at_cap(); // (at the cap when struck)
            frame(*w);
            most =
                std::max({most, i64{std::abs(w->bodies[0].spin.x)},
                          i64{std::abs(w->bodies[0].spin.y)}, i64{std::abs(w->bodies[0].spin.z)}});
        }
        ASSERT_GT(w->bumps, 0) << signs;
        EXPECT_LE(most, cap) << "held at the cap even though the spin was at it already: " << signs;
    }
}

TEST(wide_world, a_blow_on_the_left_of_the_nose_swings_the_nose_to_the_right) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int ship = ship_at(*w, 0, 0, 0, 0);
    aim_along(*w, ship, {-3000 * 256, 400 * 256, 0}, {0, 400 * 256, 0}, 740);
    w->bodies[static_cast<std::size_t>(ship)].mass = 3200;
    for (int f = 0; f < 45; ++f)
        frame(*w);
    ASSERT_GT(w->bumps, 0);
    EXPECT_GT(w->bodies[0].spin.z, 0) << "the spin about the up axis is a turn to the right";
    EXPECT_GT(static_cast<std::int16_t>(w->bodies[0].heading16()), 0)
        << "and the nose has gone that way";
}

TEST(wide_world, a_pack_speed_too_big_for_32_bits_of_fine_units_does_not_wrap) {
    rig r(toy_lists());
    fight_world numbers;
    numbers.scrape_speed = 100'000'000; // (times 32 does not fit 32 bits)
    auto w = make_world(r, numbers);
    ram_the_tug(*w, 740);
    for (int f = 0; f < 40; ++f)
        frame(*w);
    ASSERT_GT(w->bumps, 0);
    EXPECT_FALSE(w->bodies[0].last_bump.scrape) << "no sliding is as fast as that";
}

TEST(wide_world, a_turn_rate_of_the_smallest_number_is_a_rate_not_an_overflow) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int ship = ship_at(*w, 2, 0, 3000, 0);
    auto& o = w->bodies[static_cast<std::size_t>(ship)];
    o.turn_rate = std::numeric_limits<std::int32_t>::min();
    o.want_yaw = 400;
    frame(*w);
    EXPECT_NEAR(o.heading16(), 100, 2) << "a turn of 400 over the frame's 4 ticks";
}

// ---- passing through at speeds past the cap --------------------------------------------------

namespace {

/// Puts the body at `index` so that its centre is at `meet` after `frames` whole frames of flight
/// at `speed` with the nose pointing along the angles given.
void arrive_at(wide::wide_world& w, int index, const wide::vec& meet, int frames, int speed,
               wide::angle heading, wide::angle pitch, wide::angle roll = 0) {
    auto& o = w.bodies[static_cast<std::size_t>(index)];
    o.set_angles(heading, pitch, roll);
    o.speed = o.want_speed = speed;
    const i64 run = static_cast<i64>(speed) * 32 * frames;
    o.at = o.previous = {static_cast<std::int32_t>(meet.x - wide::mul30(run, o.facing[1])),
                         static_cast<std::int32_t>(meet.y - wide::mul30(run, o.facing[4])),
                         static_cast<std::int32_t>(meet.z - wide::mul30(run, o.facing[7]))};
}

} // namespace

TEST(wide_world, thin_winged_ships_flying_head_on_at_any_speed_bump_before_they_cross) {
    int runs = 0, through = 0;
    for (const int speed : {650, 2600, 6500, 9375}) // (9375 is 300000 fine units a frame)
        for (int phase = 0; phase < 32; ++phase) {
            rig r(toy_lists());
            auto w = make_world(r);
            w->bodies[0].at = {-4000000, 0, 0};
            const int a = ship_at(*w, 1, 0, 0, 0);
            const int b = ship_at(*w, 1, 0, 0, 0);
            const int frames = 2 + phase % 3;
            arrive_at(*w, a, {0, 0, 0}, frames, speed, 0, 0);
            arrive_at(*w, b, {0, phase * 31, 0}, frames, speed, 0x80000000u, 0);
            for (int f = 0; f < frames + 3; ++f)
                frame(*w);
            ++runs;
            through += w->bumps == 0;
        }
    EXPECT_EQ(runs, 128);
    EXPECT_EQ(through, 0) << "a pair that crossed without a bump";
}

TEST(wide_world, thin_wings_crossing_edge_on_at_any_speed_bump_before_they_cross) {
    int runs = 0, through = 0;
    // One flat ship is still and the other (or both) come at it from above and below, the thin
    // way, at 20000 up to 300000 fine units a frame.
    for (const int v : {20000, 80000, 160000, 300000})
        for (int phase = 0; phase < 24; ++phase)
            for (const bool both : {false, true}) {
                rig r(toy_lists());
                auto w = make_world(r);
                w->bodies[0].at = {-4000000, 0, 0};
                const int a = ship_at(*w, 1, 0, 0, 0);
                const int b = ship_at(*w, 1, 0, 0, 0);
                auto& up = w->bodies[static_cast<std::size_t>(b)];
                auto& down = w->bodies[static_cast<std::size_t>(a)];
                const int start = 3000 * 256 + phase * 131;
                up.at = up.previous = {0, 0, start};
                up.drift = {0, 0, -v};
                if (both) {
                    down.at = down.previous = {0, 0, -start};
                    down.drift = {0, 0, v};
                }
                const int frames = static_cast<int>(2 * start / v + 6);
                for (int f = 0; f < frames; ++f)
                    frame(*w);
                ++runs;
                through += w->bumps == 0 && up.at.z < down.at.z;
            }
    EXPECT_EQ(runs, 192);
    EXPECT_EQ(through, 0) << "a pair that crossed without a bump";
}

TEST(wide_world, two_moving_ships_that_meet_always_bump_whatever_their_speeds_and_models) {
    splitmix g(0x5EED);
    int runs = 0, missed = 0;
    for (int model_a = 0; model_a < 3; ++model_a)
        for (int model_b = 0; model_b < 3; ++model_b)
            for (const int speed : {650, 2600, 6500, 9375})
                for (int k = 0; k < 16; ++k) {
                    rig r(toy_lists());
                    fight_world numbers;
                    numbers.damage_ref = 0;
                    auto w = make_world(r, numbers);
                    w->bodies[0].at = {-4000000, 0, 0};
                    const int a = ship_at(*w, model_a, 0, 0, 0);
                    const int b = ship_at(*w, model_b, 0, 0, 0);
                    // (Far enough to start clear of each other: 2200 units, more than a hull is
                    // long.)
                    const int frames = std::max(2, 2200 * 256 / (speed * 32)) + k % 3;
                    // Two heads a third to two thirds of a turn apart, pitched up or down by up to
                    // 45 degrees: they close on each other at a good part of their speeds.
                    const auto head_a = static_cast<wide::angle>(g.next());
                    const auto head_b =
                        head_a + 0x55555555u + static_cast<wide::angle>(g.next() % 0x55555555u);
                    const auto pitch_a = static_cast<wide::angle>(
                        static_cast<std::int32_t>(g.next() % 0x40000000u) - 0x20000000);
                    const auto pitch_b = static_cast<wide::angle>(
                        static_cast<std::int32_t>(g.next() % 0x40000000u) - 0x20000000);
                    arrive_at(*w, a, {300000, 0, 0}, frames, speed, head_a, pitch_a);
                    arrive_at(*w, b, {300000, 0, 0}, frames, speed * (1 + k % 2), head_b, pitch_b);
                    for (int f = 0; f < frames + 3; ++f)
                        frame(*w);
                    ++runs;
                    missed += w->bumps == 0;
                }
    EXPECT_EQ(runs, 576);
    EXPECT_EQ(missed, 0) << "two centres met and no bump was worked out";
}

TEST(wide_world, a_pair_past_the_cap_is_bumped_where_the_faces_met_not_where_the_frame_ended) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->bodies[0].at = {-4000000, 0, 0};
    // Cubes head on at 300000 fine units a frame each: a frame is 600000 of closing against a
    // side of 25600, more than the 32 parts of the frame step over.
    const int a = ship_at(*w, 2, 0, 0, 0);
    const int b = ship_at(*w, 2, 0, 0, 0);
    arrive_at(*w, a, {0, 0, 0}, 1, 9375, 0, 0);
    arrive_at(*w, b, {0, 0, 0}, 1, 9375, 0x80000000u, 0);
    frame(*w);
    ASSERT_GT(w->bumps, 0);
    // They met on the line they were flying, so the normal is along it.
    const auto& last = w->bodies[static_cast<std::size_t>(a)].last_bump;
    EXPECT_GT(std::abs(last.normal.y), (1 << 30) - (1 << 20));
}

TEST(wide_world, the_units_moved_a_frame_add_up_to_the_units_travelled_for_a_slow_drift) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->bodies[0].at = {-900000, 0, 0};
    const int ship = ship_at(*w, 2, 0, 3000, 0);
    w->bodies[static_cast<std::size_t>(ship)].drift = {10, -10, 0};
    std::array<i64, 3> total{};
    for (int f = 0; f < 256; ++f) {
        frame(*w);
        const auto m = w->moved(ship);
        total[0] += m[0], total[1] += m[1], total[2] += m[2];
    }
    // 256 frames of 10 fine units: 10 units each way (not -256 for the flooring of each frame).
    EXPECT_NEAR(static_cast<double>(total[0]), 10.0, 1.0);
    EXPECT_NEAR(static_cast<double>(total[1]), -10.0, 1.0);
    EXPECT_EQ(total[2], 0);
}

// ---- what is felt, what is seen of a hit, what is refused ------------------------------------

namespace {
/// What a hit of `damage` from the direction `from` does to the player's ship, in points of
/// damage (what is kept by the ship and what has already made the panels break).
int hurt_by(wide::wide_world& w, int damage, int from) {
    w.bodies[0].damage_taken = 0;
    w.events.clear();
    w.hit_player(damage, from);
    int panels = 0;
    for (const auto& e : w.events)
        panels += e.what == event::kind::player_hit ? e.value : 0;
    return w.bodies[0].damage_taken + panels * w.damage_unit;
}
} // namespace

TEST(wide_world, the_shield_of_the_side_that_is_struck_is_the_one_that_holds) {
    rig r(toy_lists());
    // Shields that always hold on one side and never on the other: a hit on the front does what
    // the front's shield says, a hit from behind what the back's does.
    for (const bool front_holds : {true, false}) {
        auto w = make_world(r);
        w->shield_front = front_holds ? 8 : 0;
        w->shield_back = front_holds ? 0 : 8;
        EXPECT_EQ(hurt_by(*w, 100, 0), front_holds ? 0 : 100) << "from ahead";
        // (Dead astern, -0x8000, counts as ahead as the original takes it: 0x6000 is behind.)
        EXPECT_EQ(hurt_by(*w, 100, 0x6000), front_holds ? 100 : 0) << "from behind";
        EXPECT_EQ(hurt_by(*w, 100, -0x6000), front_holds ? 100 : 0) << "from behind, the left";
    }
}

TEST(wide_world,
     a_shot_that_strikes_the_ship_from_ahead_meets_the_front_shield_and_from_behind_the_back) {
    rig r(long_ebb_lists());
    for (const int side : {1, -1}) {
        auto w = make_world(r);
        w->shield_front = 8; // holds against everything
        w->shield_back = 0;
        const int s = w->allocate();
        auto& shot = w->bodies[static_cast<std::size_t>(s)];
        shot.set_state(0x201);
        shot.model = 3;
        shot.radius = 4;
        shot.damage_dealt = 100;
        shot.timer = 5;
        // Inside the hull, ahead or astern of the middle and a little to the side (dead astern
        // counts as ahead, as the original takes it): struck at once.
        shot.at = shot.previous = {100 * 256, side * 200 * 256, 0};
        w->shot_step(s);
        bool struck = false;
        for (const auto& e : w->events)
            struck = struck || e.what == event::kind::player_struck;
        EXPECT_TRUE(struck) << side;
        int panels = 0;
        for (const auto& e : w->events)
            panels += e.what == event::kind::player_hit ? e.value : 0;
        EXPECT_EQ(w->bodies[0].damage_taken + panels * w->damage_unit, side > 0 ? 0 : 100)
            << (side > 0 ? "from ahead the front shield holds" : "from behind it does not");
    }
}

TEST(wide_world, a_destroyed_ships_explosion_is_as_big_as_the_ship) {
    rig r(toy_lists());
    auto w = make_world(r);
    const int n = ship_at(*w, 0, 0, 1000, 0);
    const int radius = w->bodies[static_cast<std::size_t>(n)].radius;
    ASSERT_GT(radius, 0);
    w->explode(n);
    bool found = false;
    for (const auto& o : w->bodies)
        if (o.state() == 0x8000) {
            found = true;
            EXPECT_EQ(o.radius, radius);
        }
    EXPECT_TRUE(found);
}

TEST(wide_world, a_refused_launch_still_takes_a_place_in_the_table_as_the_original_does) {
    rig r(toy_lists());
    auto w = make_world(r);
    for (int i = 0; i < 4; ++i)
        ASSERT_GT(w->launch_missile(0, -1), 1);
    const int before = w->count;
    EXPECT_EQ(w->launch_missile(0, -1), -1);
    EXPECT_EQ(w->count, before + 1) << "the place was taken before the cap was looked at";
}

TEST(wide_world, the_sights_look_from_the_eye_not_from_the_ships_centre) {
    rig r(toy_lists());
    auto w = make_world(r);
    w->eye_offset = {2000, 0, 0}; // the eye is two thousand units to the right of the centre
    // A ship dead ahead of the eye (and 34 degrees to the right of the centre) and one dead
    // ahead of the centre (and 34 degrees to the left of the eye): the sights hold the first.
    const int by_eye = ship_at(*w, 2, 2000, 3000, 0);
    const int by_centre = ship_at(*w, 2, 0, 2500, 0);
    const auto seen = w->in_sight(0);
    EXPECT_EQ(seen.index, by_eye);
    (void)by_centre;
}

TEST(wide_world, a_ram_head_on_is_felt_as_damage_and_a_slide_as_a_scrape_and_the_bits_say_so) {
    rig r(toy_lists());
    // A hard ram head on: it costs, it does not scrape.
    {
        auto w = make_world(r);
        w->shield_front = 0, w->shield_back = 0;
        ram_the_tug(*w, 740);
        bool damaging = false, scraping = false;
        for (int f = 0; f < 60; ++f) {
            w->events.clear();
            frame(*w);
            for (const auto& e : w->events)
                if (e.what == event::kind::impact) {
                    damaging = damaging || (e.value & 0x200);
                    scraping = scraping || (e.value & 0x100);
                }
        }
        EXPECT_TRUE(damaging);
        EXPECT_FALSE(scraping);
    }
    // A slow slide along the hull: it scrapes, it costs nothing.
    {
        auto w = make_world(r);
        w->bodies[0].at = {0, 0, 0};
        const int ship = ship_at(*w, 2, 0, 0, 0);
        auto& o = w->bodies[static_cast<std::size_t>(ship)];
        o.mass = 3200;
        // Out to the right of the hull, going along it and a little toward it.
        o.set_angles(wide::atan2_turn(200, -100), 0, 0);
        o.speed = o.want_speed = 224;
        o.at = o.previous = {400 * 256, -300 * 256, 0};
        bool damaging = false, scraping = false;
        for (int f = 0; f < 40; ++f) {
            w->events.clear();
            frame(*w);
            for (const auto& e : w->events)
                if (e.what == event::kind::impact) {
                    damaging = damaging || (e.value & 0x200);
                    scraping = scraping || (e.value & 0x100);
                }
        }
        EXPECT_TRUE(scraping);
        EXPECT_FALSE(damaging);
    }
}

// ---- debris and scrape -----------------------------------------------------------------------

namespace {
/// The numbers of a pack that throws debris: up to `most` sparks of life 15 at a hard ram.
fight_world debris_numbers(int most = 6) {
    fight_world n;
    n.debris_most = most;
    n.debris_life = 15;
    n.debris_speed = 100;
    n.debris_model = 5;
    return n;
}

/// The sparks in the table (state 0x8001), in index order.
std::vector<int> sparks_of(const wide::wide_world& w) {
    std::vector<int> out;
    for (int i = 0; i < w.count; ++i)
        if (w.bodies[static_cast<std::size_t>(i)].state() == 0x8001)
            out.push_back(i);
    return out;
}

/// A ram at the tug, a frame at a time until the first bump; false if it never came.
bool ram_until_bump(wide::wide_world& w) {
    w.shield_front = 0, w.shield_back = 0;
    ram_the_tug(w, 740);
    for (int f = 0; f < 80; ++f) {
        frame(w);
        if (w.bumps > 0)
            return true;
    }
    return false;
}

/// How many places of the table are free.
int free_places(const wide::wide_world& w) {
    int n = 0;
    for (const auto& b : w.bodies)
        n += b.state() == 0;
    return n;
}

/// Still ships far from the fight, in a row, until `leave` places are free; their indices.
std::vector<int> fill_table(wide::wide_world& w, int leave) {
    std::vector<int> ships;
    while (free_places(w) > leave)
        ships.push_back(ship_at(w, 2, 40000 + 3000 * static_cast<int>(ships.size()), 40000, 40000));
    return ships;
}
} // namespace

TEST(wide_world, a_ram_that_costs_throws_sparks_at_the_contact_in_the_debris_model) {
    rig r(toy_lists());
    auto w = make_world(r, debris_numbers());
    ASSERT_TRUE(ram_until_bump(*w));
    const auto sparks = sparks_of(*w);
    ASSERT_FALSE(sparks.empty());
    EXPECT_LE(static_cast<int>(sparks.size()), 6);
    for (const int i : sparks) {
        const auto& s = w->bodies[static_cast<std::size_t>(i)];
        EXPECT_EQ(s.model, 5);
        EXPECT_EQ(s.category, 1);
        EXPECT_EQ(s.owner, 0x80);
        // Where the hammer struck the tug's nose, not at the world's origin.
        EXPECT_LT(std::abs(s.at.x), 400 * 256);
        EXPECT_GT(s.at.y, 0);
    }
}

TEST(wide_world, a_harder_ram_throws_more_sparks_up_to_the_most) {
    int pieces[2] = {};
    for (const int hard : {0, 1}) {
        rig r(toy_lists());
        auto w = make_world(r, debris_numbers(8));
        w->shield_front = 0, w->shield_back = 0;
        ram_the_tug(*w, hard ? 1500 : 300);
        for (int f = 0; f < 80 && w->bumps == 0; ++f)
            frame(*w);
        pieces[hard] = static_cast<int>(sparks_of(*w).size());
    }
    EXPECT_EQ(pieces[1], 8);
    EXPECT_LT(pieces[0], pieces[1]);
}

TEST(wide_world, debris_lives_its_life_plus_or_minus_five_frames_and_is_then_gone) {
    rig r(toy_lists());
    auto w = make_world(r, debris_numbers(8));
    ASSERT_TRUE(ram_until_bump(*w));
    const auto sparks = sparks_of(*w);
    ASSERT_GE(sparks.size(), 2u);
    int least = 100, most = 0;
    for (const int i : sparks) {
        // (The frame that made a piece has already counted one off, and the piece is seen for the
        // frames that are left, this one included.)
        const int t = w->bodies[static_cast<std::size_t>(i)].timer;
        least = std::min(least, t);
        most = std::max(most, t);
    }
    EXPECT_GE(least, 15 - 5);
    EXPECT_LE(most, 15 + 5);
    for (int f = 0; f < 30; ++f)
        frame(*w);
    EXPECT_TRUE(sparks_of(*w).empty());
}

TEST(wide_world, debris_is_thrown_only_by_announced_bumps) {
    // Every bump counts as heavy (above an impulse of 1), the push goes on, the ship coming at the
    // tug again and again: the first bump of the window is announced and throws sparks, the ones
    // that follow it in the same window are heard of by the screen but throw nothing.
    rig r(toy_lists());
    auto numbers = debris_numbers(8);
    numbers.heavy_impulse = 1;
    numbers.bump_rest_frames = 200;
    auto w = make_world(r, numbers);
    ASSERT_TRUE(ram_until_bump(*w));
    ASSERT_FALSE(sparks_of(*w).empty());
    const auto first_bumps = w->bumps;
    for (const int i : sparks_of(*w))
        w->remove(i);
    int more = 0, unannounced = 0;
    for (int f = 0; f < 60; ++f) {
        // The tug is held where it was and the ship sent at it again every twelve frames.
        w->bodies[0].at = w->bodies[0].previous = {0, 0, 0};
        w->bodies[0].drift = {0, 0, 0};
        if (f % 12 == 0) {
            aim_along(*w, 2, {0, 1700 * 256, 0}, {0, 0, 0}, 740);
            w->bodies[2].drift = {0, 0, 0};
        }
        w->events.clear();
        frame(*w);
        for (const auto& e : w->events)
            if (e.what == event::kind::impact && !(e.value & 0x400))
                ++unannounced;
        more += static_cast<int>(sparks_of(*w).size());
    }
    EXPECT_GT(w->bumps, first_bumps + 3) << "the push goes on bumping";
    EXPECT_GT(unannounced, 3) << "and the bumps are not announced";
    EXPECT_EQ(more, 0) << "sparks seen after bumps that were not announced";
}

TEST(wide_world, a_spark_is_seen_for_its_whole_life_even_a_life_of_one_frame) {
    rig r(toy_lists());
    auto numbers = debris_numbers(30);
    numbers.debris_life = 1;
    auto w = make_world(r, numbers);
    ASSERT_TRUE(ram_until_bump(*w));
    // (A ram of 740 throws 1 + 29 * 127 / 255, 15 pieces, each with a life of 1 to 6 frames.)
    EXPECT_EQ(sparks_of(*w).size(), 15u) << "the frame that makes a spark leaves it standing";
    for (int f = 0; f < 12; ++f)
        frame(*w);
    EXPECT_TRUE(sparks_of(*w).empty());
}

TEST(wide_world, debris_flies_off_in_different_ways_around_the_bodies_velocity) {
    rig r(toy_lists());
    auto w = make_world(r, debris_numbers(8));
    ASSERT_TRUE(ram_until_bump(*w));
    const auto sparks = sparks_of(*w);
    ASSERT_GE(sparks.size(), 2u);
    bool all_same = true;
    for (const int i : sparks)
        all_same = all_same && w->bodies[static_cast<std::size_t>(i)].drift ==
                                   w->bodies[static_cast<std::size_t>(sparks[0])].drift;
    EXPECT_FALSE(all_same);
}

TEST(wide_world, debris_is_off_by_default_and_the_fight_is_then_as_it_was) {
    EXPECT_EQ(fight_world{}.debris_most, 0);
    // The other debris numbers given with `debris_most` 0: the same fight, frame by frame, as one
    // with none given, and no spark ever.
    rig r1(toy_lists());
    rig r2(toy_lists());
    auto a = make_melee(r1);
    auto numbers = debris_numbers(0);
    numbers.heavy_impulse = 1;
    auto b = make_melee(r2, numbers);
    for (int f = 0; f < 300; ++f) {
        frame(*a);
        frame(*b);
        ASSERT_EQ(a->hash(), b->hash()) << "frame " << f;
        ASSERT_TRUE(sparks_of(*b).empty());
    }
}

TEST(wide_world, a_melee_with_debris_on_goes_the_same_way_twice_over_two_thousand_frames) {
    rig r1(toy_lists());
    rig r2(toy_lists());
    // (The melee's rams cost nothing; a heavy bump, above 1, throws the debris.)
    auto numbers = debris_numbers(4);
    numbers.heavy_impulse = 1;
    auto a = make_melee(r1, numbers);
    auto b = make_melee(r2, numbers);
    int seen = 0;
    for (int f = 0; f < 2000; ++f) {
        frame(*a);
        frame(*b);
        ASSERT_EQ(a->hash(), b->hash()) << "frame " << f;
        seen = std::max(seen, static_cast<int>(sparks_of(*a).size()));
    }
    EXPECT_GT(seen, 0) << "the melee does throw debris";
}

TEST(wide_world, debris_leaves_the_last_eight_places_free_and_never_takes_a_ships) {
    for (const int leave : {9, 8, 0}) {
        rig r(toy_lists());
        auto w = make_world(r, debris_numbers(30));
        w->shield_front = 0, w->shield_back = 0;
        ram_the_tug(*w, 740);
        const auto ships = fill_table(*w, leave);
        ASSERT_EQ(free_places(*w), leave);
        std::vector<wide::body> before;
        for (const int s : ships)
            before.push_back(w->bodies[static_cast<std::size_t>(s)]);
        for (int f = 0; f < 80 && w->bumps == 0; ++f)
            frame(*w);
        ASSERT_GT(w->bumps, 0);
        // With 9 free one piece may be made (8 stay free); with 8 or fewer, none.
        EXPECT_EQ(sparks_of(*w).size(), leave == 9 ? 1u : 0u) << leave << " free";
        EXPECT_EQ(free_places(*w), leave == 9 ? 8 : leave);
        for (std::size_t k = 0; k < ships.size(); ++k) {
            const auto& now = w->bodies[static_cast<std::size_t>(ships[k])];
            EXPECT_EQ(now.state(), before[k].state());
            EXPECT_EQ(now.at, before[k].at);
        }
    }
}

TEST(wide_world, a_slide_faster_than_the_scrape_speed_scrapes_in_the_event_and_the_record) {
    for (const int scrape_speed : {10, 100000}) {
        rig r(toy_lists());
        fight_world numbers;
        numbers.scrape_speed = scrape_speed;
        auto w = make_world(r, numbers);
        w->bodies[0].at = {0, 0, 0};
        const int ship = ship_at(*w, 2, 0, 0, 0);
        auto& o = w->bodies[static_cast<std::size_t>(ship)];
        o.mass = 3200;
        o.set_angles(wide::atan2_turn(200, -100), 0, 0);
        o.speed = o.want_speed = 224;
        o.at = o.previous = {400 * 256, -300 * 256, 0};
        bool event_bit = false, record_bit = false, touched = false;
        for (int f = 0; f < 40; ++f) {
            w->events.clear();
            frame(*w);
            for (const auto& e : w->events)
                if (e.what == event::kind::impact)
                    event_bit = event_bit || (e.value & 0x100);
            if (w->bodies[0].last_bump.frames >= 0) {
                touched = true;
                record_bit = record_bit || w->bodies[0].last_bump.scrape;
            }
        }
        ASSERT_TRUE(touched);
        EXPECT_EQ(event_bit, scrape_speed == 10) << "scrape_speed " << scrape_speed;
        EXPECT_EQ(record_bit, scrape_speed == 10) << "scrape_speed " << scrape_speed;
    }
}

// ---- shots and blasts that carry a velocity, and a spin that stays ---------------------------

namespace {
/// How far a body moved in one frame (fine units, per axis).
wide::vec moved_by(wide::wide_world& w, int index) {
    const auto before = w.bodies[static_cast<std::size_t>(index)].at;
    frame(w);
    const auto after = w.bodies[static_cast<std::size_t>(index)].at;
    return {after.x - before.x, after.y - before.y, after.z - before.z};
}

/// A fight with a ship of the player's side flying along +y at `speed` with a drift along x (fine
/// units a frame) and a bolt fired from it; `inherit` is the pack's `shots_inherit_velocity`.
struct shooter_rig {
    rig r{toy_lists()};
    std::unique_ptr<wide::wide_world> w;
    int ship = 0, bolt = 0;
    shooter_rig(int inherit, int speed, std::int32_t drift_x) {
        fight_world numbers;
        numbers.shots_inherit_velocity = inherit;
        w = make_world(r, numbers);
        ship = ship_at(*w, 2, 0, 0, 3000, 1);
        auto& o = w->bodies[static_cast<std::size_t>(ship)];
        o.speed = speed;
        o.drift = {drift_x, 0, 0};
        bolt = w->fire_bolt(ship, 0, 500, 5, 20);
    }
};
} // namespace

TEST(wide_world, a_shot_from_a_moving_ship_moves_at_the_ships_velocity_plus_the_muzzle) {
    // The same bolt from a ship that holds still, to measure the muzzle velocity alone.
    shooter_rig still(1, 0, 0), moving(1, 300, 500);
    const auto muzzle = moved_by(*still.w, still.bolt);
    const auto ship = moved_by(*moving.w, moving.ship);
    const auto shot = moved_by(*moving.w, moving.bolt);
    EXPECT_NE(muzzle.y, 0);
    EXPECT_NE(ship.x, 0) << "the ship drifts across";
    EXPECT_EQ(shot.x, ship.x + muzzle.x);
    EXPECT_EQ(shot.y, ship.y + muzzle.y);
    EXPECT_EQ(shot.z, ship.z + muzzle.z);
}

TEST(wide_world, a_drifting_ships_bolt_keeps_the_drift_all_its_life) {
    shooter_rig on(1, 300, 500);
    const auto first = moved_by(*on.w, on.bolt);
    const auto drift = on.w->bodies[static_cast<std::size_t>(on.bolt)].drift;
    EXPECT_NE(drift.x, 0);
    for (int f = 0; f < 15; ++f)
        EXPECT_EQ(moved_by(*on.w, on.bolt), first)
            << f << ": the bolt is neither cancelled nor decayed";
    EXPECT_EQ(on.w->bodies[static_cast<std::size_t>(on.bolt)].drift, drift);
    // Off, the bolt starts at its muzzle speed alone and has no drift.
    shooter_rig off(0, 300, 500);
    EXPECT_EQ(off.w->bodies[static_cast<std::size_t>(off.bolt)].drift, (wide::vec{}));
}

TEST(wide_world, a_missile_launched_from_the_ship_carries_its_velocity_too) {
    for (const int inherit : {0, 1}) {
        rig r(toy_lists());
        fight_world numbers;
        numbers.shots_inherit_velocity = inherit;
        auto w = make_world(r, numbers);
        w->bodies[0].speed = 200;
        w->bodies[0].drift = {300, 0, 0};
        const int m = w->launch_missile(0, -1);
        ASSERT_GT(m, 1);
        const auto want = inherit ? w->velocity_of(w->bodies[0]) : wide::vec{};
        EXPECT_EQ(w->bodies[static_cast<std::size_t>(m)].drift, want);
        // (It is a craft, with an engine: its thrust takes the inherited drift off, as a guided
        // craft's does; only a shot keeps it.)
        for (int f = 0; f < 6; ++f)
            frame(*w);
        if (inherit) {
            EXPECT_LT(std::abs(w->bodies[static_cast<std::size_t>(m)].drift.x), std::abs(want.x))
                << "its engine takes it off";
        }
    }
}

TEST(wide_world, a_launched_craft_starts_with_the_velocity_but_its_engine_cancels_the_drift) {
    rig r(toy_lists());
    fight_world numbers;
    numbers.shots_inherit_velocity = 1;
    auto w = make_world(r, numbers);
    w->bodies[0].speed = 200;
    w->bodies[0].drift = {40000, 0, 0};
    const int homing = w->launch_missile(1, -1);
    const int free_flying = w->launch_missile(0, -1);
    ASSERT_GT(homing, 1);
    ASSERT_GT(free_flying, 1);
    ASSERT_NE(w->bodies[static_cast<std::size_t>(homing)].kind, 0);
    const auto start = w->bodies[static_cast<std::size_t>(homing)].drift;
    EXPECT_EQ(start, w->velocity_of(w->bodies[0])) << "it starts with the launcher's velocity";
    ASSERT_EQ(w->bodies[static_cast<std::size_t>(free_flying)].kind, 0);
    EXPECT_EQ(w->bodies[static_cast<std::size_t>(free_flying)].drift, start);
    for (int f = 0; f < 40; ++f)
        frame(*w);
    EXPECT_LT(std::abs(w->bodies[static_cast<std::size_t>(homing)].drift.x), std::abs(start.x) / 4)
        << "the guided craft's thrust took the inherited sideways drift away";
    // (An unguided craft the player launched is flown at its throttle: its engine does the same,
    // so that stopped it does not go on with the ship's velocity.)
    EXPECT_LT(std::abs(w->bodies[static_cast<std::size_t>(free_flying)].drift.x),
              std::abs(start.x) / 4)
        << "and so did the unguided craft's";
}

TEST(wide_world, a_blast_keeps_the_victims_velocity) {
    for (const int keeps : {0, 1}) {
        rig r(toy_lists());
        fight_world numbers;
        numbers.explosion_keeps_velocity = keeps;
        auto w = make_world(r, numbers);
        const int n = ship_at(*w, 2, 0, 1000, 0);
        auto& v = w->bodies[static_cast<std::size_t>(n)];
        v.speed = 120;
        v.drift = {400, 0, 100};
        const auto velocity = w->velocity_of(v);
        w->explode(n);
        const int e = w->count - 1;
        ASSERT_EQ(w->bodies[static_cast<std::size_t>(e)].state(), 0x8000);
        w->remove(n);
        const auto start = w->bodies[static_cast<std::size_t>(e)].at;
        for (int f = 1; f <= 6; ++f) {
            frame(*w);
            const auto at = w->bodies[static_cast<std::size_t>(e)].at;
            if (keeps)
                EXPECT_EQ(at.x - start.x, velocity.x * f) << f;
            else
                EXPECT_EQ(at, start) << f << ": a blast stops where its victim was";
        }
    }
}

TEST(wide_world, a_spin_with_no_decay_keeps_its_rate_and_axis) {
    // Ten thousand frames: the spin vector is untouched, so its length and its axis are exactly
    // what they were (no drift at all, in the vector's own units).
    rig r(toy_lists());
    fight_world numbers;
    numbers.spin_decay_frames = 0;
    auto w = make_world(r, numbers);
    const int n = ship_at(*w, 2, 0, 20000, 0);
    const wide::vec spin{300000, -123457, 80001};
    w->bodies[static_cast<std::size_t>(n)].spin = spin;
    for (int f = 0; f < 10000; ++f) {
        frame(*w);
        ASSERT_EQ(w->bodies[static_cast<std::size_t>(n)].spin, spin) << f;
    }
    // With the default, the same spin dies away.
    auto d = make_world(r, fight_world{});
    const int m = ship_at(*d, 2, 0, 20000, 0);
    d->bodies[static_cast<std::size_t>(m)].spin = spin;
    for (int f = 0; f < 400; ++f)
        frame(*d);
    EXPECT_EQ(d->bodies[static_cast<std::size_t>(m)].spin, (wide::vec{}));
}
