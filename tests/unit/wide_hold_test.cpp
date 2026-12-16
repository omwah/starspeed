// The attitude hold of the wide world: a ship's steering brings its spin toward its aim by at most
// its torque and stops there. A free ship stops in the frames the torque predicts and stays
// stopped, a spin aim is reached and held, a torque of 0 leaves everything as it was, the torque
// goes with the ship's mass and the player's power and switch, only ships are held, a ram's tumble
// ends, and neither the order of the bodies nor a second run changes what is worked out.
#include "games/common/combat/wide/wide_world.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace wide = starspeed::games::combat::wide;

namespace {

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

/// The boxes of The Long Ebb's player (the tug), with this test's own models as the species': a
/// long ship with a head to one side of its middle (its centre of mass is well off its origin) and
/// a cube about its origin.
hit_boxes::lists lists_for_the_test() {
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
    lists.species.assign(3, {});
    lists.species[2] = {
        {box_of(-150, -800, -150, 300, 1600, 300), box_of(-500, 500, -150, 1000, 300, 300)},
        {box_of(-50, -50, -50, 100, 100, 100)}};
    return lists;
}

/// What a fight is made of: the tables, a generator and the environment that points at them.
struct rig {
    weapon_stats weapons{weapon_table()};
    hit_boxes boxes;
    core::msc_lcg rng{1};
    environment env;
    rig()
        : boxes(lists_for_the_test()),
          env{nullptr, nullptr, &boxes, &rng, 2, 4, 4, &weapons, false, {}, {}, {}} {
        env.shape.objects = 64;
    }
    rig(const rig&) = delete;
    rig& operator=(const rig&) = delete;
};

/// The numbers of a fight in which nothing but the hold acts: no decay, no drift decay, rigid
/// bumps.
fight_world hold_numbers(int torque) {
    fight_world n;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0;
    n.rigid_contacts = 1;
    n.spin_cap = n.rigid_spin_cap = 400;
    n.hold_torque = torque;
    return n;
}

/// A body of the test's model `model`, still, of category `category` (5: a ship) and owner 2.
int ship_at(wide::wide_world& w, int model, int category = 5, int mass = 3200) {
    const int n = w.allocate();
    auto& o = w.bodies[static_cast<std::size_t>(n)];
    o.set_state(static_cast<std::uint16_t>(0x200 | category));
    o.model = static_cast<std::uint16_t>(0x100 | model);
    o.hull = 20000;
    o.mass = mass;
    o.radius = static_cast<std::int32_t>(w.shape_of_body(n).bound >> 8);
    return n;
}

/// One frame with nothing asked of the ships from outside.
void frame(wide::wide_world& w) {
    frame_input in;
    w.step(in, nullptr);
}

/// The size of a number, whole.
std::int64_t mag(std::int64_t v) {
    return v < 0 ? -v : v;
}

/// The frames a spin of `spin` about an axis takes to stop when a frame changes it by at most
/// `torque`.
int frames_to_stop(std::int64_t spin, std::int64_t torque) {
    return static_cast<int>((std::abs(spin) + torque - 1) / torque);
}

/// A world with the player far off and nothing else.
struct hold_world {
    rig r;
    wide::wide_world w;
    explicit hold_world(const fight_world& n) : w(r.env, n) {
        wide::spawn_player(w);
        w.bodies[0].at = {-100000000, 0, 0};
    }
    wide::body& at(int i) { return w.bodies[static_cast<std::size_t>(i)]; }
};

} // namespace

TEST(wide_hold,
     a_free_ship_given_a_spin_stops_it_in_the_frames_the_torque_gives_and_stays_stopped) {
    // A torque of 80 sixteenths is five angle units a frame about each axis.
    hold_world h(hold_numbers(80));
    const int n = ship_at(h.w, 0);
    const wide::vec spin{(40 << 16) + 12345, -(23 << 16) - 7, 5 << 16};
    h.at(n).spin = spin;
    const std::int64_t torque = std::int64_t{80} << 12;
    const int frames = frames_to_stop(spin.x, torque);
    for (int f = 1; f <= frames + 20; ++f) {
        frame(h.w);
        const auto& now = h.at(n).spin;
        // Each axis has moved toward nothing by the torque, or arrived (and never crossed it).
        const auto expect = [&](std::int32_t from) {
            const std::int64_t left = std::max<std::int64_t>(0, mag(from) - torque * f);
            return static_cast<std::int32_t>(from < 0 ? -left : left);
        };
        ASSERT_EQ(now, (wide::vec{expect(spin.x), expect(spin.y), expect(spin.z)})) << f;
        if (f >= frames) {
            ASSERT_EQ(now, (wide::vec{})) << "stopped and stays so, frame " << f;
        }
    }
}

TEST(wide_hold, a_ship_with_a_spin_aim_reaches_it_and_holds_it_from_either_side) {
    hold_world h(hold_numbers(16));
    const int n = ship_at(h.w, 0);
    h.at(n).spin_aim = {50 << 16, -(30 << 16), 0};
    h.at(n).spin = {-(10 << 16), 10 << 16, 7 << 16};
    for (int f = 0; f < 200; ++f)
        frame(h.w);
    EXPECT_EQ(h.at(n).spin, h.at(n).spin_aim);
    for (int f = 0; f < 50; ++f)
        frame(h.w);
    EXPECT_EQ(h.at(n).spin, h.at(n).spin_aim) << "held";
    // An aim past the spin cap is held to the cap.
    h.at(n).spin_aim = {1 << 30, 0, 0};
    for (int f = 0; f < 400; ++f)
        frame(h.w);
    EXPECT_EQ(h.at(n).spin.x, 400 << 16);
}

TEST(wide_hold, a_torque_of_nothing_changes_nothing) {
    // With no torque the spin is exactly what it was, even with an aim, and the two worlds hash
    // alike.
    hold_world with(hold_numbers(0)), without(hold_numbers(0));
    const int a = ship_at(with.w, 0), b = ship_at(without.w, 0);
    with.at(a).spin = without.at(b).spin = {300000, -123457, 80001};
    with.at(a).spin_aim = without.at(b).spin_aim = {50 << 16, -(30 << 16), 0};
    for (int f = 0; f < 2000; ++f) {
        frame(with.w);
        frame(without.w);
    }
    EXPECT_EQ(with.at(a).spin, (wide::vec{300000, -123457, 80001}));
    EXPECT_EQ(with.w.hash(), without.w.hash());
    // The fight's own defaults give no hold either.
    const fight_world d;
    EXPECT_EQ(d.hold_torque, 0);
    EXPECT_EQ(d.hold_mass_ref, 0);
    EXPECT_EQ(d.hold_power_ref, 0);
}

TEST(wide_hold, a_speed_percent_does_not_give_the_players_hold_more_torque) {
    auto n = hold_numbers(160);
    n.hold_mass_ref = 512, n.hold_power_ref = 80, n.player_speed_percent = 125;
    hold_world h(n);
    h.at(0).top_speed = 100; // (a power of 80 at 125 percent)
    const int full = h.w.hold_torque_of(0);
    EXPECT_EQ(full, (160 << 12) * 512 / h.w.mass_of(0));
    h.at(0).top_speed = 50;
    EXPECT_EQ(h.w.hold_torque_of(0), full / 2);
}

TEST(wide_hold, a_speed_percent_that_cuts_the_top_speed_short_keeps_the_whole_torque_at_the_cut) {
    // A top speed is cut at 32767; the reference power (80) at 50000 percent would make 40000.
    auto n = hold_numbers(160);
    n.hold_mass_ref = 512, n.hold_power_ref = 80, n.player_speed_percent = 50000;
    hold_world h(n);
    h.at(0).top_speed = 32767;
    const int full = h.w.hold_torque_of(0);
    EXPECT_EQ(full, (160 << 12) * 512 / h.w.mass_of(0));
    h.at(0).top_speed = 16383;
    EXPECT_EQ(h.w.hold_torque_of(0), static_cast<std::int64_t>(full) * 16383 / 32767);
}

TEST(wide_hold, the_torque_goes_with_the_ships_mass_and_the_players_power_and_switch) {
    auto n = hold_numbers(160);
    n.hold_mass_ref = 512, n.hold_power_ref = 80;
    hold_world h(n);
    const int light = ship_at(h.w, 0, 5, 512), heavy = ship_at(h.w, 0, 5, 2048);
    EXPECT_EQ(h.w.hold_torque_of(light), 160 << 12);
    EXPECT_EQ(h.w.hold_torque_of(heavy), 40 << 12) << "a ship four times as heavy has a quarter";
    // The player's ship: its mass is the pack's, and its power (its top speed) gives the torque.
    h.at(0).top_speed = 80;
    const int full = h.w.hold_torque_of(0);
    EXPECT_EQ(full, (160 << 12) * 512 / h.w.mass_of(0));
    h.at(0).top_speed = 40;
    EXPECT_EQ(h.w.hold_torque_of(0), full / 2);
    h.at(0).top_speed = 200;
    EXPECT_EQ(h.w.hold_torque_of(0), full) << "more than the reference gives no more";
    h.at(0).top_speed = 0;
    EXPECT_EQ(h.w.hold_torque_of(0), 0) << "no power, no torque";
    h.at(0).top_speed = 80;
    h.w.hold_player = false;
    EXPECT_EQ(h.w.hold_torque_of(0), 0) << "the player has switched it off";
    EXPECT_EQ(h.w.hold_torque_of(light), 160 << 12) << "the others do not have a switch";
    // Without the references the torque is the pack's for every ship.
    hold_world plain(hold_numbers(160));
    const int s = ship_at(plain.w, 0, 5, 9999);
    EXPECT_EQ(plain.w.hold_torque_of(s), 160 << 12);
    EXPECT_EQ(plain.w.hold_torque_of(0), 160 << 12);
}

TEST(wide_hold, only_ships_are_held_and_a_player_with_the_hold_off_keeps_the_spin) {
    hold_world h(hold_numbers(160));
    const wide::vec spin{1 << 20, 1 << 19, -(1 << 20)};
    const int ship = ship_at(h.w, 0), craft = ship_at(h.w, 0, 3), shot = ship_at(h.w, 0, 1);
    int apart = 0;
    for (const int i : {ship, craft, shot}) {
        h.at(i).spin = spin;
        h.at(i).at = h.at(i).previous = {(++apart) * 100000000, 0, 0}; // (far from each other)
    }
    h.at(0).spin = spin;
    h.w.hold_player = false;
    for (int f = 0; f < 100; ++f)
        frame(h.w);
    EXPECT_EQ(h.at(ship).spin, (wide::vec{})) << "a ship is held";
    EXPECT_EQ(h.at(craft).spin, spin) << "a craft is not";
    EXPECT_EQ(h.at(shot).spin, spin) << "a shot is not";
    EXPECT_EQ(h.at(0).spin, spin) << "the player's ship, with its hold off, is not";
    h.w.hold_player = true;
    for (int f = 0; f < 100; ++f)
        frame(h.w);
    EXPECT_EQ(h.at(0).spin, (wide::vec{}));
    // The switch is part of the fight's hash.
    hold_world other(hold_numbers(160)), on(hold_numbers(160));
    other.w.hold_player = false;
    EXPECT_NE(other.w.hash(), on.w.hash());
}

TEST(wide_hold, it_works_with_the_decay_and_never_adds_spin) {
    // With a decay too, the hold only ever takes spin away: no axis rises.
    auto n = hold_numbers(24);
    n.spin_decay_frames = 40;
    hold_world h(n);
    const int a = ship_at(h.w, 0);
    h.at(a).spin = {-(300 << 16), 200 << 16, 100 << 16};
    std::array<std::int64_t, 3> last{300 << 16, 200 << 16, 100 << 16};
    for (int f = 0; f < 300; ++f) {
        frame(h.w);
        const auto& s = h.at(a).spin;
        const std::array<std::int64_t, 3> now{mag(s.x), mag(s.y), mag(s.z)};
        for (std::size_t k = 0; k < 3; ++k) {
            ASSERT_LE(now[k], last[k]) << f;
            last[k] = now[k];
        }
    }
    EXPECT_EQ(h.at(a).spin, (wide::vec{}));
}

namespace {

/// What two ships and a ram left: the spin of each, the frame both spins were gone, and the first's
/// peak.
struct ram_run {
    wide::vec first, second;
    int stopped = -1;      ///< the frame both spins were nothing after the ram (-1: never)
    std::int64_t peak = 0; ///< the largest axis of the first's spin
};

/// Two long ships, the second flying hard at the first off its centre; run for `frames`. `swap`
/// makes the bodies in the other order.
ram_run ram_with(int torque, bool swap, int frames) {
    hold_world h(hold_numbers(torque));
    int first = -1, second = -1;
    if (swap) {
        second = ship_at(h.w, 0);
        first = ship_at(h.w, 0);
    } else {
        first = ship_at(h.w, 0);
        second = ship_at(h.w, 0);
    }
    h.at(second).at = {300 * 256, 1700 * 256, 0};
    h.at(second).drift = {0, -80000, 0};
    ram_run out;
    for (int f = 0; f < frames; ++f) {
        frame(h.w);
        out.peak = std::max(
            {out.peak, mag(h.at(first).spin.x), mag(h.at(first).spin.y), mag(h.at(first).spin.z)});
        if (out.stopped < 0 && h.w.bumps > 0 && h.at(first).spin == wide::vec{} &&
            h.at(second).spin == wide::vec{})
            out.stopped = f;
    }
    out.first = h.at(first).spin, out.second = h.at(second).spin;
    return out;
}

} // namespace

TEST(wide_hold, a_ram_leaves_a_tumble_the_hold_ends_and_the_order_of_bodies_does_not_matter) {
    const auto none = ram_with(0, false, 400);
    EXPECT_NE(none.first, (wide::vec{})) << "without the hold the ram leaves a spin that stays";
    const auto held = ram_with(40, false, 400);
    ASSERT_GE(held.stopped, 0) << "with it the tumble ends";
    EXPECT_EQ(held.first, (wide::vec{}));
    EXPECT_EQ(held.second, (wide::vec{}));
    EXPECT_LE(held.peak, none.peak) << "the hold adds no spin to the bump's";
    // A weaker hold takes longer.
    const auto weak = ram_with(10, false, 1200);
    ASSERT_GE(weak.stopped, 0);
    EXPECT_GT(weak.stopped, held.stopped);
    // The same run again and with the bodies the other way round: the same stop and peak.
    EXPECT_EQ(ram_with(40, false, 400).stopped, held.stopped);
    const auto swapped = ram_with(40, true, 400);
    EXPECT_EQ(swapped.stopped, held.stopped);
    EXPECT_EQ(swapped.peak, held.peak);
}
