// A body that spins in the wide world turns about its centre of mass (with the pack's
// `spin_about_centre`): the centre of mass keeps its straight line, the attitude is the one the
// origin's pivot gives, a turn that is asked for pivots about the origin unless the pack says
// otherwise, and a body whose centre of mass is its origin is not moved at all.
#include "games/common/combat/wide/wide_world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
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

/// The numbers of a fight in which nothing but the spin acts: no drift decay, no spin decay.
fight_world free_numbers(int spin_about_centre) {
    fight_world n;
    n.drift_decay = 0, n.unpowered_drift_decay = 0, n.spin_decay_frames = 0;
    n.rigid_contacts = 1;
    n.spin_about_centre = spin_about_centre;
    return n;
}

/// A ship of the test's model `model`, still, at the origin.
int ship_at(wide::wide_world& w, int model) {
    const int n = w.allocate();
    auto& o = w.bodies[static_cast<std::size_t>(n)];
    o.set_state(0x205);
    o.model = static_cast<std::uint16_t>(0x100 | model);
    o.hull = 20000;
    o.mass = 3200;
    o.radius = static_cast<std::int32_t>(w.shape_of_body(n).bound >> 8);
    return n;
}

/// One frame with nothing asked of the ship from outside.
void frame(wide::wide_world& w) {
    frame_input in;
    w.step(in, nullptr);
}

/// Where the centre of mass of body `index` is (fine units).
std::array<double, 3> centre_of(const wide::wide_world& w, int index) {
    const auto& o = w.bodies[static_cast<std::size_t>(index)];
    const auto c = w.shape_of_body(index).centre_of_mass;
    const auto off = wide::rotate(o.facing, wide::vec64{c.x, c.y, c.z});
    return {double(o.at.x) + double(off.x), double(o.at.y) + double(off.y),
            double(o.at.z) + double(off.z)};
}

/// What a free spinning body did: how far its centre of mass strayed from the straight line of its
/// drift, and what it passed through.
struct line_run {
    double most = 0;                  ///< the largest distance from the line (fine units)
    std::vector<wide::mat> attitudes; ///< the attitude after each frame
    std::vector<wide::vec> origins;   ///< the origin after each frame
    wide::vec spin_after;             ///< the spin at the end
    wide::vec drift_after;            ///< the drift at the end
    double radius = 0;                ///< the distance of the centre of mass from the origin
};

/// A long ship with its centre of mass off its origin, spinning about all three axes with a drift,
/// for `frames` frames, in the given mode of the pack's `spin_about_centre`.
line_run fly_free(int mode, int frames) {
    rig r;
    wide::wide_world w(r.env, free_numbers(mode));
    wide::spawn_player(w);
    w.bodies[0].at = {-100000000, 0, 0};
    const int s = ship_at(w, 0);
    auto& o = w.bodies[static_cast<std::size_t>(s)];
    o.spin = {1 << 20, 1 << 19, 3 << 19};
    o.drift = {40, -25, 15};
    const auto start = centre_of(w, s);
    const wide::vec drift = o.drift;
    line_run out;
    const auto c = w.shape_of_body(s).centre_of_mass;
    out.radius = std::sqrt(double(c.x) * c.x + double(c.y) * c.y + double(c.z) * c.z);
    for (int f = 1; f <= frames; ++f) {
        frame(w);
        const auto here = centre_of(w, s);
        const double dx = here[0] - (start[0] + double(drift.x) * f),
                     dy = here[1] - (start[1] + double(drift.y) * f),
                     dz = here[2] - (start[2] + double(drift.z) * f);
        out.most = std::max(out.most, std::sqrt(dx * dx + dy * dy + dz * dz));
        out.attitudes.push_back(o.facing);
        out.origins.push_back(o.at);
    }
    out.spin_after = o.spin;
    out.drift_after = o.drift;
    return out;
}

} // namespace

TEST(wide_centre_spin, a_free_body_s_centre_of_mass_keeps_a_straight_line_over_2000_frames) {
    const auto about_origin = fly_free(0, 2000);
    const auto about_centre = fly_free(1, 2000);
    // The shape's centre of mass is off its origin by some units, so the old pivot sends it round
    // a circle of that radius; the new one keeps it to the rounding of one rotation (a few fine
    // units, 1/256 of a unit each) however long the spin goes on.
    std::printf("centre of mass off its origin by %.1f units; strays %.2f units (origin pivot), "
                "%.4f units (centre pivot)\n",
                about_centre.radius / 256.0, about_origin.most / 256.0, about_centre.most / 256.0);
    EXPECT_GT(about_centre.radius, 100.0 * 256.0);
    EXPECT_GT(about_origin.most, 0.5 * about_centre.radius) << "the origin's pivot swings it";
    EXPECT_LE(about_centre.most, 4.0) << "within four fine units of the line, at every frame";
}

TEST(wide_centre_spin, the_attitude_and_the_momenta_are_what_they_were) {
    const auto about_origin = fly_free(0, 600);
    const auto about_centre = fly_free(1, 600);
    // The spin is the same and unchanged (nothing acts on it), and so is the drift: the angular
    // momentum about the centre of mass (the inertia times the spin) and the linear momentum are
    // kept. The body turns through the same attitudes whichever point it pivots about.
    EXPECT_EQ(about_centre.spin_after, (wide::vec{1 << 20, 1 << 19, 3 << 19}));
    EXPECT_EQ(about_centre.drift_after, (wide::vec{40, -25, 15}));
    ASSERT_EQ(about_centre.attitudes.size(), about_origin.attitudes.size());
    for (std::size_t i = 0; i < about_centre.attitudes.size(); ++i)
        ASSERT_EQ(about_centre.attitudes[i], about_origin.attitudes[i]) << "frame " << i;
    EXPECT_NE(about_centre.origins.back(), about_origin.origins.back());
}

TEST(wide_centre_spin, a_body_whose_centre_of_mass_is_its_origin_is_not_moved_by_the_switch) {
    for (const int mode : {1, 2}) {
        std::array<std::vector<wide::vec>, 2> places;
        for (const int which : {0, 1}) {
            rig r;
            wide::wide_world w(r.env, free_numbers(which == 0 ? 0 : mode));
            wide::spawn_player(w);
            w.bodies[0].at = {-100000000, 0, 0};
            const int s = ship_at(w, 1);
            ASSERT_EQ(w.shape_of_body(s).centre_of_mass, (wide::vec{}))
                << "a cube about its origin";
            auto& o = w.bodies[static_cast<std::size_t>(s)];
            o.spin = {1 << 20, 1 << 19, 3 << 19};
            o.drift = {40, -25, 15};
            o.turn_rate = 400;
            for (int f = 0; f < 300; ++f) {
                o.want_yaw = 300;
                frame(w);
                places[static_cast<std::size_t>(which)].push_back(o.at);
            }
        }
        EXPECT_EQ(places[0], places[1]) << "mode " << mode;
    }
}

TEST(wide_centre_spin, a_turn_that_is_asked_for_pivots_about_the_origin_in_mode_one_only) {
    const auto flown = [](int mode) {
        rig r;
        wide::wide_world w(r.env, free_numbers(mode));
        wide::spawn_player(w);
        w.bodies[0].at = {-100000000, 0, 0};
        const int s = ship_at(w, 0);
        auto& o = w.bodies[static_cast<std::size_t>(s)];
        o.turn_rate = 400;
        std::vector<wide::vec> origins;
        double most = 0;
        const auto start = centre_of(w, s);
        for (int f = 0; f < 60; ++f) {
            o.want_yaw = 300; // a steady turn, asked for every frame
            frame(w);
            origins.push_back(o.at);
            const auto here = centre_of(w, s);
            most = std::max(most, std::hypot(here[0] - start[0], here[1] - start[1]));
        }
        return std::make_pair(origins, most);
    };
    const auto off = flown(0), one = flown(1), two = flown(2);
    EXPECT_EQ(one.first, off.first) << "mode 1 leaves a turn that is asked for as it was";
    EXPECT_GT(off.second, 50.0 * 256.0) << "about the origin the centre of mass swings";
    EXPECT_LE(two.second, 4.0) << "mode 2 keeps the centre of mass still";
}

TEST(wide_centre_spin, the_eye_of_the_flown_tug_moves_little_more_than_it_does_about_the_origin) {
    // The tug's eye sits 468 units ahead of its origin and 152 above it (the pack's cockpit
    // numbers). The attitude is the same in every mode, so the picture turns as it did; what
    // moves is where the eye is, by the shift of the origin. Measure it for the largest spin the
    // pack allows and for a steady turn asked for.
    const auto eye_run = [](int mode, bool spin) {
        rig r;
        wide::wide_world w(r.env, free_numbers(mode));
        wide::spawn_player(w);
        w.eye_offset = {0, 468, 152};
        auto& tug = w.bodies[0];
        tug.turn_rate = 300;
        if (spin)
            tug.spin = {160 << 16, 160 << 16, 160 << 16};
        double most = 0;
        auto last = w.eye_at(0);
        for (int f = 0; f < 200; ++f) {
            if (!spin)
                tug.want_yaw = 300;
            frame(w);
            const auto now = w.eye_at(0);
            most = std::max(most, std::sqrt(std::pow(double(now.x) - last.x, 2) +
                                            std::pow(double(now.y) - last.y, 2) +
                                            std::pow(double(now.z) - last.z, 2)));
            last = now;
        }
        return most / 256.0; // units a frame
    };
    for (const bool spin : {true, false}) {
        const double about_origin = eye_run(0, spin);
        const double about_centre = eye_run(spin ? 1 : 2, spin);
        std::printf("eye %s: %.3f units a frame about the origin, %.3f about the centre\n",
                    spin ? "spin" : "turn", about_origin, about_centre);
        EXPECT_LE(std::abs(about_centre - about_origin), 1.0)
            << (spin ? "a spin" : "a turn asked for") << ": " << about_origin << " against "
            << about_centre << " units a frame";
    }
}

namespace {

/// The largest spin (about one axis, 16-bit angle units) either of two long ships has in the six
/// frames after the second, flying at the first hard (2500 speed units) off its centre, has met it,
/// with the pack's `spin_cap` at 160 and its `rigid_spin_cap` as given.
int spin_after_a_ram(int rigid_contacts, int rigid_spin_cap) {
    rig r;
    auto numbers = free_numbers(1);
    numbers.rigid_contacts = rigid_contacts;
    numbers.spin_cap = 160;
    numbers.rigid_spin_cap = rigid_spin_cap;
    wide::wide_world w(r.env, numbers);
    wide::spawn_player(w);
    w.bodies[0].at = {-100000000, 0, 0};
    const int first = ship_at(w, 0), second = ship_at(w, 0);
    for (const int i : {first, second}) {
        w.bodies[static_cast<std::size_t>(i)].category = 5;
        w.bodies[static_cast<std::size_t>(i)].owner = 2;
    }
    w.bodies[static_cast<std::size_t>(second)].at = {300 * 256, 1700 * 256, 0};
    w.bodies[static_cast<std::size_t>(second)].drift = {0, -80000, 0};
    std::int64_t most = 0;
    for (int f = 0; f < 6; ++f) {
        frame(w);
        for (const int i : {first, second})
            for (const auto s : {w.bodies[static_cast<std::size_t>(i)].spin.x,
                                 w.bodies[static_cast<std::size_t>(i)].spin.y,
                                 w.bodies[static_cast<std::size_t>(i)].spin.z})
                most = std::max<std::int64_t>(most, std::abs(static_cast<std::int64_t>(s)));
    }
    return static_cast<int>(most >> 16);
}

} // namespace

TEST(wide_centre_spin, a_rigid_spin_cap_replaces_the_spin_cap_of_a_rigid_bump_and_of_no_other) {
    // A ram off the centre turns the ships by more than 160 (the pack's spin cap) if it may.
    const int capped = spin_after_a_ram(1, 0);
    EXPECT_LE(capped, 160) << "(held to the spin cap)";
    EXPECT_GE(capped, 150) << "(and turned up to it)";
    // With a rigid cap of 640 the same ram turns a ship by more, up to 640.
    const int more = spin_after_a_ram(1, 640);
    EXPECT_GT(more, 160);
    EXPECT_LE(more, 640);
    // The key means nothing to a bump that is not rigid.
    EXPECT_EQ(spin_after_a_ram(0, 640), spin_after_a_ram(0, 0));
    EXPECT_LE(spin_after_a_ram(0, 640), 160);
}

namespace {

/// The drift (fine units a frame, length) the still first ship has after one frame in which the
/// second, its head a little inside the first's flank, is asked to turn by `yaw` (16-bit angle
/// units), with the pack's contacts rigid or not and `spin_about_centre` as `mode`.
struct swing_result {
    double drift = 0;
};

swing_result swing_into_ship(int yaw, int rigid, int mode) {
    rig r;
    auto numbers = free_numbers(mode);
    numbers.rigid_contacts = rigid;
    numbers.spin_cap = 160;
    numbers.ship_ship = 1;
    wide::wide_world w(r.env, numbers);
    wide::spawn_player(w);
    w.bodies[0].at = {-100000000, 0, 0};
    const int first = ship_at(w, 0), second = ship_at(w, 0);
    for (const int i : {first, second}) {
        w.bodies[static_cast<std::size_t>(i)].category = 5;
        w.bodies[static_cast<std::size_t>(i)].owner = 2;
    }
    auto& turner = w.bodies[static_cast<std::size_t>(second)];
    turner.at = {620 * 256, -700 * 256, 0};
    turner.turn_rate = 30000;
    turner.want_yaw = yaw;
    frame(w);
    swing_result out;
    const auto& d = w.bodies[static_cast<std::size_t>(first)].drift;
    out.drift = std::sqrt(double(d.x) * d.x + double(d.y) * d.y + double(d.z) * d.z);
    return out;
}

} // namespace

TEST(wide_centre_spin, a_ship_swung_into_a_still_one_hits_it_with_the_speed_of_its_tail) {
    // The turn that is asked of the second ship carries its head toward the first (-2000) or away
    // from it (2000); nothing asked is no blow, and a bump that is not rigid never reads it.
    const double swung = swing_into_ship(-2000, 1, 1).drift;
    EXPECT_GT(swung, 1000) << "(the head's speed, thrown at the still ship)";
    EXPECT_EQ(swing_into_ship(0, 1, 1).drift, 0);
    EXPECT_EQ(swing_into_ship(2000, 1, 1).drift, 0);
    EXPECT_EQ(swing_into_ship(-2000, 0, 1).drift, 0);
    // The same again is the same; a harder swing is a harder blow; the turn at its largest does
    // not overflow.
    EXPECT_EQ(swing_into_ship(-2000, 1, 1).drift, swung);
    EXPECT_GT(swing_into_ship(-4000, 1, 1).drift, swung);
    EXPECT_GT(swing_into_ship(-30000, 1, 1).drift, swung);
    // About the centre of mass (mode 2) the head swings with its own arm from it.
    const double centred = swing_into_ship(-2000, 1, 2).drift;
    EXPECT_GT(centred, 0);
}

namespace {

/// How many parts the frame is cut into when a ship whose centre of mass is off its origin spins
/// by `spin` (angle units a frame, about the yaw axis) beside a still one just within the margin,
/// with `spin_about_centre` as `mode`; and what the cut ought to be by the farthest point's travel.
struct cut_result {
    int parts = 0;
    int expected = 0;
};

cut_result cut_of_a_spinning_ship(int mode, int spin) {
    rig r;
    auto numbers = free_numbers(mode);
    numbers.ship_ship = 1;
    wide::wide_world w(r.env, numbers);
    wide::spawn_player(w);
    w.bodies[0].at = {-100000000, 0, 0};
    const int first = ship_at(w, 0), second = ship_at(w, 0);
    for (const int i : {first, second}) {
        w.bodies[static_cast<std::size_t>(i)].category = 5;
        w.bodies[static_cast<std::size_t>(i)].owner = 2;
    }
    const auto& shape = w.shape_of_body(first);
    w.bodies[static_cast<std::size_t>(first)].spin = {0, 0, spin};
    w.bodies[static_cast<std::size_t>(second)].at = {
        static_cast<std::int32_t>(2 * shape.bound + 4096), 0, 0};
    frame(w);
    cut_result out;
    out.parts = w.parts_last;
    // The farthest point of the spinning ship travels by the turn of its distance from the centre
    // of mass, and its origin by the turn of the centre's distance from it (about the centre of
    // mass: both of them), the other ship does not move.
    std::int64_t reach = shape.bound, linear = 0;
    const auto c = shape.centre_of_mass;
    const auto arm = wide::length(wide::vec64{c.x, c.y, c.z});
    if (mode != 0) {
        reach += arm;
        linear += wide::tip_travel(static_cast<wide::angle>(spin), arm);
    }
    const auto travel = linear + wide::tip_travel(static_cast<wide::angle>(spin), reach);
    out.expected = wide::substeps(travel, std::min(shape.thin, shape.thin), 32);
    return out;
}

} // namespace

TEST(wide_centre_spin,
     the_parts_of_a_frame_count_the_travel_of_a_body_that_turns_about_its_centre) {
    int more = 0;
    for (const int turn : {1500, 3000, 6000, 12000, 24000}) {
        const int spin = turn << 16;
        const auto about_origin = cut_of_a_spinning_ship(0, spin);
        const auto about_centre = cut_of_a_spinning_ship(1, spin);
        // The original way is as it was: the far point's arc about the origin.
        EXPECT_EQ(about_origin.parts, about_origin.expected) << turn;
        // Turning about the centre of mass the far point is farther from the pivot and the
        // origin moves: as many parts as that travel needs, and never fewer than the other way.
        EXPECT_EQ(about_centre.parts, about_centre.expected) << turn;
        EXPECT_GE(about_centre.parts, about_origin.parts) << turn;
        more += about_centre.parts > about_origin.parts;
    }
    EXPECT_GT(more, 0);
}
