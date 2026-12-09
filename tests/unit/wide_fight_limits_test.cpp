// What the wide world and the fight screen's simulation do with too much: every number of a pack's
// `rules/fight_world.json` at the least and at the most its documentation says, a table full of
// bodies all in one place, bodies at the edge of the world, ten thousand frames of orders from a
// fixed seed flown twice and the same, a copy taken in the middle of such a fight, and boxes and
// masses that are nothing. Each is flown to its end with the checks that none of it leaves the
// world's bounds and that it comes out the same when flown again; run under the address and
// undefined-behaviour sanitizers (see docs/contributing/wide_world.md) these are also the proof
// that nothing is read or computed out of range.
#include "games/common/campaign/game_data_files.h"
#include "games/common/hooks/game_data.h"
#include "games/common/supply/hit_boxes_json.h"
#include "wide_fight_crowd.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace starspeed::games;
using namespace starspeed::games::combat;
namespace toys = starspeed::test::toys;
using nlohmann::json;

constexpr std::int64_t world_edge = std::int64_t{1} << 30;

/// The numbers a file with `text` gives, or nothing (and the reason in `why`) when it is refused.
std::optional<fight_world> read_numbers(const std::string& text, std::string* why = nullptr) {
    hooks::game_data data;
    const auto added = common::add_game_data(data, common::fight_world_file, text);
    if (!added) {
        if (why)
            *why = added.error().message;
        return std::nullopt;
    }
    return data.fight_world;
}

/// The numbers of the schema that documents the file: key, least and most.
struct documented {
    std::string key;
    long long least = 0, most = 0;
};

std::vector<documented> documented_numbers() {
    std::ifstream in(std::string(STARSPEED_SOURCE_DIR) +
                     "/docs/modding/schemas/fight_world.schema.json");
    const auto schema = json::parse(in);
    std::vector<documented> out;
    for (const auto& [key, rule] : schema.at("properties").items())
        if (key != "world")
            out.push_back(
                {key, rule.at("minimum").get<long long>(), rule.at("maximum").get<long long>()});
    return out;
}

/// The numbers a file must give with `key` for the pack to be read (a blast needs its reach, a
/// recoil a mass to take it from).
std::vector<std::pair<std::string, long long>> partners_of(const std::string& key) {
    if (key == "blast_impulse")
        return {{"blast_radius", 1000}};
    if (key == "recoil_fraction")
        return {{"bolt_mass", 1000}};
    if (key == "recall_speed")
        return {{"recall_close_speed", 1}};
    if (key == "recall_close_speed")
        return {{"recall_speed", 255}};
    if (key == "hit_shake" || key == "hit_nudge")
        return {{"hit_effects", 1}};
    return {};
}

/// The text of a file that gives `values` (a key and a number each).
std::string file_of(const std::vector<std::pair<std::string, long long>>& values) {
    json j = {{"world", "wide"}};
    for (const auto& [key, value] : values)
        j[key] = value;
    return j.dump();
}

/// What a fight left: its hash every `every` frames, and what a fight ought not to break.
struct flown {
    std::vector<std::uint64_t> hashes;
    int impacts = 0, most_bodies = 0, count = 0;
    bool over = false;
    std::string broken; ///< the first bound that was broken (empty: none)
};

/// Notes in `out` a bound of the world that the bodies of `w` break.
void check_bounds(const wide::wide_world& w, int frame, flown& out) {
    if (!out.broken.empty())
        return;
    if (w.count < 0 || w.count > w.capacity())
        out.broken = "count out of the table at frame " + std::to_string(frame);
    for (int i = 0; i < w.count && out.broken.empty(); ++i) {
        const auto& b = w.bodies[static_cast<std::size_t>(i)];
        // (A part riding on a ship is where the ship is, moved by its offset: it may stand just
        // past the edge with a ship that is at it.)
        if (b.state() == 0 || b.category == 7)
            continue;
        if (std::abs(static_cast<std::int64_t>(b.at.x)) > world_edge ||
            std::abs(static_cast<std::int64_t>(b.at.y)) > world_edge ||
            std::abs(static_cast<std::int64_t>(b.at.z)) > world_edge)
            out.broken = "body " + std::to_string(i) + " beyond the world's edge at frame " +
                         std::to_string(frame);
    }
}

/// A small generator of the orders, from a seed (the fight's own generator is not touched).
struct orders {
    std::uint64_t state;
    std::uint32_t next() {
        state = state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<std::uint32_t>(state >> 33);
    }
    int upto(int n) { return static_cast<int>(next() % static_cast<std::uint32_t>(n)); }
};

/// One frame of random orders to the fight (any order the screen could give, at any time, with
/// anything the table holds as its subject) and then the frame; how many blows the player took.
int random_frame(wide_fight& sim, const enemy_species* species, orders& g) {
    auto& w = sim.world_ref();
    const auto live = [&] {
        for (int tries = 0; tries < 8; ++tries) {
            const int i = g.upto(std::max(1, w.count));
            if (w.bodies[static_cast<std::size_t>(i)].state() != 0)
                return i;
        }
        return 0;
    };
    for (int k = g.upto(4); k > 0; --k) {
        switch (g.upto(16)) {
        case 0:
            sim.set_speed(0, g.upto(2) ? g.upto(120) : g.upto(30000) - 5000);
            break;
        case 1:
            sim.set_top_speed(0, g.upto(2) ? 40 : g.upto(30000));
            break;
        case 2:
            sim.face(0, static_cast<std::uint16_t>(g.next()), static_cast<std::uint16_t>(g.next()),
                     static_cast<std::uint16_t>(g.next()));
            break;
        case 3:
            sim.fire_cannon(live(), g.upto(4), g.upto(3000), g.upto(2) != 0);
            break;
        case 4:
            sim.fire_blasters(live(), 1 + g.upto(4), g.upto(3000));
            break;
        case 5:
            sim.launch_missile(g.upto(4), live());
            break;
        case 6:
            if (g.upto(4) == 0)
                sim.launch_pod();
            else
                sim.launch_probe();
            break;
        case 7:
            sim.set_speed(live(), g.upto(200));
            break;
        case 8:
            if (g.upto(400) == 0)
                sim.give_up(live());
            break;
        case 9:
            if (g.upto(8) == 0)
                sim.to_origin(live());
            break;
        case 10: {
            flight::turn_rates rates;
            rates.yaw = static_cast<std::uint16_t>(g.next());
            rates.pitch = static_cast<std::uint16_t>(g.next());
            rates.roll = static_cast<std::uint16_t>(g.next());
            sim.steer_flown(rates);
            break;
        }
        case 11:
            sim.fire_main_gun(g.upto(400));
            break;
        case 12:
            (void)sim.weapon_chosen(g.upto(6));
            break;
        case 13:
            sim.set_viewpoint(g.upto(2));
            break;
        case 14:
            sim.clear_lights();
            break;
        default:
            (void)sim.take_back_unguided(nullptr);
            break;
        }
    }
    frame_input in;
    in.power = g.upto(8) != 0;
    in.shield_front = g.upto(2) ? 0 : g.upto(500);
    in.shield_back = g.upto(2) ? 0 : g.upto(500);
    sim.step(in, species);
    sim.clear_events();
    const int blows = static_cast<int>(sim.impacts().size());
    sim.clear_impacts();
    return blows;
}

constexpr int every = 100;

/// The bodies of scenery a pack's number allows, placed in the fight's arena: spheres of a few
/// hundred to several thousand units, the first almost on the player, so that ships and crowds
/// meet them.
void place_scenery(wide_fight& sim, const fight_world& numbers) {
    for (int k = 0; k < numbers.scenery_bodies; ++k) {
        wide::scenery_spec spec;
        spec.at = {(k % 3 - 1) * 900 * 256, (k + 1) * 600 * 256, (k % 2) * 300 * 256};
        spec.radius = 300 + 700 * k;
        spec.model = static_cast<std::uint16_t>(k);
        spec.turn = static_cast<std::uint32_t>(k) << 22;
        (void)sim.world_ref().add_scenery(spec);
    }
    // (And the sky's: worlds and suns as heavy as the sky allows, a few thousand units to a hundred
    // thousand million off, one of them right at the fight's middle.)
    for (int k = 0; k < numbers.sky_bodies; ++k) {
        wide::sky_spec spec;
        const std::int64_t far = k == 0 ? 0 : std::int64_t{3000} * 40 * std::int64_t{1 + k} * (k * k * 9000 + 1);
        spec.at = {(k % 3 - 1) * far, far + 800, (k % 2) * far / 3};
        spec.radius = k == 0 ? 400 : 30000 + std::int64_t{k} * 800000000;
        spec.mass = std::uint64_t{1} << 48;
        spec.mass_shift = 24;
        spec.model = static_cast<std::uint16_t>(k);
        spec.turn = static_cast<std::uint32_t>(k) << 22;
        (void)sim.world_ref().add_sky(spec);
    }
}

/// Flies `frames` frames of random orders in a wide fight of `species` with `numbers`.
flown fly_random(const fight_world& numbers, const enemy_species& species, std::uint64_t seed,
                 int frames, int objects = 64, int away = 0) {
    toys::rig rig(away);
    auto env = rig.env();
    env.shape.objects = objects;
    wide_fight sim(env, numbers);
    sim.begin(toys::practice_setup(), &species);
    place_scenery(sim, numbers);
    orders g{seed};
    flown out;
    for (int f = 0; f < frames; ++f) {
        out.impacts += random_frame(sim, &species, g);
        out.most_bodies = std::max(out.most_bodies, sim.count());
        check_bounds(sim.world_ref(), f, out);
        if ((f + 1) % every == 0)
            out.hashes.push_back(sim.hash());
    }
    out.count = sim.count();
    out.over = sim.status().over;
    return out;
}

/// A fight meant to be the hardest on a pack's numbers: a crowd of ships all around the player,
/// who flies fast and turns about every frame to stay among them, with the throttle swung between
/// the top and nothing and the flight assist switched (a fight with thrust has them at work).
flown fly_hard(const fight_world& numbers, int frames, int player_speed = 12800,
               const toys::crowd& crowd = {24, 3, 100, 30000, 40, 0, 0, 0, 200}) {
    toys::rig rig;
    auto env = rig.env();
    env.shape.objects = 64;
    const toys::wide_crowd species(crowd);
    wide_fight sim(env, numbers);
    sim.begin(toys::practice_setup(), &species);
    place_scenery(sim, numbers);
    sim.set_speed(0, player_speed);
    sim.set_top_speed(0, player_speed);
    flown out;
    frame_input in;
    for (int f = 0; f < frames; ++f) {
        sim.face(0, static_cast<std::uint16_t>((f & 1) * 0x8000), 0, 0);
        // (A fight with thrust: the throttle swings between the top and nothing, and the assist is
        // turned off and on, so that the push, the cap and the reverse all work at the extremes.)
        sim.world_ref().player_throttle = (f / 5) % 2 == 0 ? player_speed : 0;
        sim.world_ref().assist_player = (f / 11) % 2 == 0;
        sim.step(in, &species);
        out.impacts += static_cast<int>(sim.impacts().size());
        out.most_bodies = std::max(out.most_bodies, sim.count());
        sim.clear_events();
        sim.clear_impacts();
        check_bounds(sim.world_ref(), f, out);
        if ((f + 1) % 25 == 0)
            out.hashes.push_back(sim.hash());
    }
    out.count = sim.count();
    out.over = sim.status().over;
    return out;
}

/// Seconds since `start`.
double seconds_since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

} // namespace

TEST(wide_fight_limits, the_schema_the_loader_and_the_struct_agree_on_every_number) {
    const auto numbers = documented_numbers();
    ASSERT_EQ(numbers.size(), 117u) << "(a number was added: add its extremes below)";
    for (const auto& d : numbers) {
        // The shake numbers are held in order: the other one is moved with the one tried.
        const auto with = [&](long long v) {
            std::vector<std::pair<std::string, long long>> values{{d.key, v}};
            for (const auto& p : partners_of(d.key))
                values.push_back(p);
            if (d.key == "shake_least")
                values.push_back({"shake_most", 255});
            if (d.key == "shake_most")
                values.push_back({"shake_least", 0});
            return file_of(values);
        };
        std::string why;
        EXPECT_TRUE(read_numbers(with(d.least), &why)) << d.key << " at its least: " << why;
        EXPECT_TRUE(read_numbers(with(d.most), &why)) << d.key << " at its most: " << why;
        // One past each end is refused, naming the key (a bound the shake pair cannot show).
        why.clear();
        EXPECT_FALSE(read_numbers(with(d.least - 1), &why)) << d.key << " below its least";
        EXPECT_NE(why.find(d.key), std::string::npos) << why;
        why.clear();
        EXPECT_FALSE(read_numbers(with(d.most + 1), &why)) << d.key << " above its most";
        EXPECT_NE(why.find(d.key), std::string::npos) << why;
    }
    // The pair that is kept in order.
    EXPECT_FALSE(read_numbers(R"({"world": "wide", "shake_least": 255})"));
    EXPECT_FALSE(read_numbers(R"({"world": "wide", "shake_most": 0})"));
}

TEST(wide_fight_limits, a_fight_flown_with_each_number_at_its_least_and_at_its_most_comes_through) {
    const auto start = std::chrono::steady_clock::now();
    const auto numbers = documented_numbers();
    // Each number alone at each end, then every number at its least and at its most together.
    std::vector<std::pair<std::string, std::vector<std::pair<std::string, long long>>>> files;
    for (const auto& d : numbers)
        for (const bool most : {false, true}) {
            std::vector<std::pair<std::string, long long>> values{{d.key, most ? d.most : d.least}};
            for (const auto& p : partners_of(d.key))
                values.push_back(p);
            if (d.key == "shake_least")
                values.push_back({"shake_most", 255});
            if (d.key == "shake_most" && !most)
                values.push_back({"shake_least", 0});
            files.push_back({d.key + (most ? " at its most" : " at its least"), values});
        }
    for (const bool most : {false, true}) {
        std::vector<std::pair<std::string, long long>> values;
        for (const auto& d : numbers)
            values.push_back({d.key, most ? d.most : d.least});
        files.push_back({most ? "every number at its most" : "every number at its least", values});
    }
    ASSERT_EQ(files.size(), 236u);
    const toys::wide_species skiffs(toys::kind::skiff, 30000), hammers(toys::kind::hammer, 30000);
    for (const auto& [name, values] : files) {
        const auto given = read_numbers(file_of(values));
        ASSERT_TRUE(given) << name;
        // (A fight of ships that fire, one of ships that ram, one packed crowd with a very fast
        // ship.)
        for (const auto* species : {static_cast<const enemy_species*>(&skiffs),
                                    static_cast<const enemy_species*>(&hammers)}) {
            const auto once = fly_random(*given, *species, 11, 300);
            EXPECT_EQ(once.broken, "") << name;
            EXPECT_EQ(once.hashes, fly_random(*given, *species, 11, 300).hashes) << name;
        }
        const auto hard = fly_hard(*given, 100);
        EXPECT_EQ(hard.broken, "") << name;
        EXPECT_EQ(hard.hashes, fly_hard(*given, 100).hashes) << name;
    }
    // (No hang: 124 files of 5 short fights.)
    EXPECT_LT(seconds_since(start), 600.0);
}

TEST(wide_fight_limits,
     a_table_full_of_bodies_all_in_one_place_is_pushed_apart_and_comes_out_the_same) {
    // 62 ships and the player's two bodies, all of them in the same place at the start.
    const toys::crowd one_place{62, 4, 0, 30000, 40, 30, 60, 2048, 0};
    const auto fly_once = [&] {
        toys::rig rig;
        auto env = rig.env();
        env.shape.objects = 64;
        const toys::wide_crowd species(one_place);
        wide_fight sim(env, fight_world{});
        sim.begin(toys::practice_setup(), &species);
        EXPECT_EQ(sim.count(), 64) << "(the table is full)";
        EXPECT_EQ(sim.world_ref().allocate(), -1);
        flown out;
        frame_input in;
        for (int f = 0; f < 600; ++f) {
            sim.step(in, &species);
            out.impacts += static_cast<int>(sim.impacts().size());
            sim.clear_events();
            sim.clear_impacts();
            check_bounds(sim.world_ref(), f, out);
            if ((f + 1) % 50 == 0)
                out.hashes.push_back(sim.hash());
        }
        out.count = sim.count();
        return out;
    };
    const auto run = fly_once();
    EXPECT_EQ(run.broken, "");
    EXPECT_EQ(run.hashes, fly_once().hashes);
    EXPECT_EQ(run.count, 64) << "(nothing is destroyed by being pushed apart)";
}

TEST(wide_fight_limits, bodies_at_the_edge_of_the_world_hold_it_or_are_gone_and_nothing_overflows) {
    const std::int32_t edge = static_cast<std::int32_t>(world_edge);
    // Each body at a corner of the world's cube or past it, heading out, drifting out, or in.
    const auto fly_once = [&](std::int32_t at, bool outward) {
        toys::rig rig;
        auto env = rig.env();
        env.shape.objects = 64;
        wide_fight sim(env, fight_world{});
        sim.begin(toys::practice_setup(), nullptr);
        auto& w = sim.world_ref();
        for (int corner = 0; corner < 8; ++corner) {
            const int n = w.allocate();
            if (n < 0)
                break;
            auto& b = w.bodies[static_cast<std::size_t>(n)];
            b.set_state(0x205);
            b.model = 0x100;
            const std::int32_t sx = corner & 1 ? 1 : -1, sy = corner & 2 ? 1 : -1,
                               sz = corner & 4 ? 1 : -1;
            b.at = {sx * at, sy * at, sz * at};
            b.previous = b.at;
            b.hull = 100, b.radius = 40, b.speed = outward ? 500 : -500, b.top_speed = 600;
            b.drift = {sx * 4000, sy * 4000, sz * 4000};
            b.set_angles(corner & 1 ? 0x40000000u : 0xC0000000u, 0, 0);
        }
        // The player's ship out at a corner too.
        w.bodies[0].at = {edge, edge, edge};
        w.bodies[0].previous = w.bodies[0].at;
        flown out;
        frame_input in;
        for (int f = 0; f < 200; ++f) {
            sim.set_speed(0, 800);
            sim.step(in, nullptr);
            sim.clear_events();
            sim.clear_impacts();
            check_bounds(w, f, out);
            if ((f + 1) % 20 == 0)
                out.hashes.push_back(sim.hash());
        }
        out.count = sim.count();
        return out;
    };
    for (const std::int32_t at : {edge, edge - 1, edge + 12345, edge + edge / 2, edge / 2}) {
        for (const bool outward : {true, false}) {
            const auto run = fly_once(at, outward);
            EXPECT_EQ(run.broken, "") << at;
            EXPECT_EQ(run.hashes, fly_once(at, outward).hashes) << at;
        }
    }
    // A body at the very end of 32 bits is outside what a pack can write (a script's fine places
    // stop at the edge), but is still not a crash: it is removed as fled.
    for (const std::int32_t at : {std::numeric_limits<std::int32_t>::max(),
                                  std::numeric_limits<std::int32_t>::max() - 1000}) {
        const auto run = fly_once(at, true);
        EXPECT_EQ(run.broken, "") << at;
    }
}

TEST(wide_fight_limits,
     ten_thousand_frames_of_random_orders_from_a_fixed_seed_are_flown_the_same_twice) {
    const toys::wide_species skiffs(toys::kind::skiff, 30000);
    const auto first = fly_random(fight_world{}, skiffs, 0xFEEDBEEF, 10000);
    EXPECT_EQ(first.broken, "");
    ASSERT_EQ(first.hashes.size(), 100u);
    EXPECT_GT(first.most_bodies, 8) << "(a fight where shots are fired)";
    EXPECT_FALSE(first.over) << "(the fight was still on at the end)";
    const auto again = fly_random(fight_world{}, skiffs, 0xFEEDBEEF, 10000);
    EXPECT_EQ(first.hashes, again.hashes);
    EXPECT_EQ(first.count, again.count);
    EXPECT_EQ(first.over, again.over);
    // Another seed is another fight.
    EXPECT_NE(first.hashes, fly_random(fight_world{}, skiffs, 0xFEEDBEE0, 400).hashes);
    // A fight of ships that ram, with debris, the heavy sound and spin on, is as steady.
    fight_world loud;
    loud.debris_most = 64, loud.heavy_impulse = 1, loud.heavy_sound = 3, loud.scrape_sound = 4,
    loud.spin_cap = 0x7FFF, loud.restitution = 1000, loud.spin_scale = 1000;
    const toys::wide_species hammers(toys::kind::hammer, 30000);
    const auto rammed = fly_random(loud, hammers, 77, 10000);
    EXPECT_EQ(rammed.broken, "");
    EXPECT_GT(rammed.impacts, 0) << "(a fight where ships ram)";
    EXPECT_EQ(rammed.hashes, fly_random(loud, hammers, 77, 10000).hashes);
    // The same with rigid bumps (the largest spin cap, no decay to speak of, full restitution):
    // as steady, and not the same fight as the scaled kick.
    auto rigid = loud;
    rigid.rigid_contacts = 1, rigid.spin_decay_frames = 10000, rigid.friction = 1000;
    const auto rigid_rammed = fly_random(rigid, hammers, 77, 10000);
    EXPECT_EQ(rigid_rammed.broken, "");
    EXPECT_GT(rigid_rammed.impacts, 0);
    EXPECT_EQ(rigid_rammed.hashes, fly_random(rigid, hammers, 77, 10000).hashes);
    EXPECT_NE(rigid_rammed.hashes, rammed.hashes);
    // And with the spin about the centre of mass, in each of its two ways: as steady, and the same
    // fight (these toy ships have their centres of mass at their origins, so there is nothing to
    // move; wide_centre_spin_test has the ships whose centres are off).
    for (const int mode : {1, 2}) {
        auto centred = rigid;
        centred.spin_about_centre = mode;
        const auto flown = fly_random(centred, hammers, 77, 10000);
        EXPECT_EQ(flown.broken, "") << mode;
        EXPECT_GT(flown.impacts, 0) << mode;
        EXPECT_EQ(flown.hashes, fly_random(centred, hammers, 77, 10000).hashes) << mode;
        EXPECT_EQ(flown.hashes, rigid_rammed.hashes) << mode;
    }
}

TEST(wide_fight_limits, with_ships_whose_centres_of_mass_are_off_their_origins_the_modes_differ) {
    // The same fight with the ships' boxes 300 units behind their origins (so the centre of mass of
    // each is off it): as steady and as bounded in each way of turning, and not the same fight in
    // the three ways (the comparison above, of ships with their centres at their origins, says
    // nothing of what the switch does).
    const toys::wide_species hammers(toys::kind::hammer, 30000);
    fight_world rigid;
    rigid.world = fight_world::kind::wide;
    rigid.rigid_contacts = 1, rigid.restitution = 1000, rigid.spin_cap = 0x7FFF;
    rigid.spin_decay_frames = 10000, rigid.friction = 1000, rigid.debris_most = 64;
    std::vector<std::vector<std::uint64_t>> by_mode;
    for (const int mode : {0, 1, 2}) {
        auto numbers = rigid;
        numbers.spin_about_centre = mode;
        const auto flown = fly_random(numbers, hammers, 77, 6000, 64, 300);
        EXPECT_EQ(flown.broken, "") << mode;
        EXPECT_GT(flown.impacts, 0) << mode;
        EXPECT_EQ(flown.hashes, fly_random(numbers, hammers, 77, 6000, 64, 300).hashes) << mode;
        by_mode.push_back(flown.hashes);
    }
    EXPECT_NE(by_mode[0], by_mode[1]);
    EXPECT_NE(by_mode[0], by_mode[2]);
    EXPECT_NE(by_mode[1], by_mode[2]);
}

TEST(wide_fight_limits, a_copy_taken_in_the_middle_of_a_random_fight_runs_on_to_the_same_hashes) {
    const toys::wide_species skiffs(toys::kind::skiff, 30000);
    for (const int middle : {1, 300, 2500, 4700}) {
        toys::rig rig;
        auto env = rig.env();
        env.shape.objects = 64;
        wide_fight sim(env, fight_world{});
        sim.begin(toys::practice_setup(), &skiffs);
        orders g{99};
        for (int f = 0; f < middle; ++f)
            random_frame(sim, &skiffs, g);
        // (A copy shares the generator of chance: the run on takes it back as it was.)
        const auto saved_chance = rig.rng;
        const auto saved_orders = g;
        const auto at_middle = sim.hash();
        auto copy = sim.clone();
        ASSERT_NE(copy, nullptr);
        EXPECT_EQ(copy->hash(), at_middle);
        EXPECT_EQ(copy->count(), sim.count());
        EXPECT_EQ(copy->status().over, sim.status().over);
        std::vector<std::uint64_t> original;
        for (int f = 0; f < 500; ++f) {
            random_frame(sim, &skiffs, g);
            original.push_back(sim.hash());
        }
        EXPECT_EQ(copy->hash(), at_middle) << "(the copy did not move with it)";
        // The copy, given the chance and the orders as they were, runs on to the same hashes.
        rig.rng = saved_chance;
        g = saved_orders;
        auto* second = copy->wide();
        ASSERT_NE(second, nullptr);
        std::vector<std::uint64_t> copied;
        for (int f = 0; f < 500; ++f) {
            random_frame(*second, &skiffs, g);
            copied.push_back(second->hash());
        }
        EXPECT_EQ(copied, original) << "from frame " << middle;
    }
}

TEST(wide_fight_limits, boxes_and_masses_that_are_nothing_are_flown_without_dividing_by_them) {
    // Models whose boxes have no size, no boxes at all, or a box of a single point; bodies of
    // no hull, no radius, no mass and the most mass.
    combat::hit_boxes::lists lists;
    const combat::hit_box flat{-50, -50, -50, 100, 100, 0};
    const combat::hit_box point{0, 0, 0, 0, 0, 0};
    const combat::hit_box huge{-32768, -32768, -32768, 32767, 32767, 32767};
    lists.player = {{}, {point}, {flat, point}, {huge}};
    const combat::hit_box solid{-50, -50, -50, 100, 100, 100};
    lists.species = {{}, {}, {{point}, {flat}, {}, {point, flat}, {solid}, {huge}}};
    const combat::hit_boxes boxes(lists);
    struct species_of_nothing final : enemy_species {
        int mode;
        explicit species_of_nothing(int m) : mode(m) {}
        int number() const override { return 2; }
        bool flies_wide() const override { return true; }
        void spawn_encounter(world&, int, int) const override {}
        void think(world&, int, const senses&) const override {}
        void spawn_wide(wide::wide_world& w, int, int) const override {
            for (int k = 0; k < (mode >= 5 ? 6 : 12); ++k) {
                const int n = w.allocate();
                if (n < 0)
                    return;
                auto& b = w.bodies[static_cast<std::size_t>(n)];
                b.set_state(0x205);
                b.model = static_cast<std::uint16_t>(0x100 | (mode >= 5 ? 5 : k % 5));
                b.at = {(k % 3 - 1) * 20 * 256, (200 + k / 3 * 10) * 256, (k % 2) * 10 * 256};
                b.previous = b.at;
                b.hull = mode == 0 ? 0 : 500, b.radius = mode == 1 ? 0 : 30;
                b.mass = mode == 2 ? 0 : (mode % 3 == 0 ? 65535 : 1);
                b.speed = 40, b.top_speed = k % 4 == 0 ? 0 : 80, b.turn_rate = 3000;
            }
        }
        void think_wide(wide::wide_world& w, int index, const senses&) const override {
            auto& b = w.bodies[static_cast<std::size_t>(index)];
            const auto a = w.aim_at(index, 0);
            b.want_yaw = a.yaw_error;
            b.want_pitch = a.pitch_error;
        }
    };
    for (int mode = 0; mode < 6; ++mode) {
        const auto fly_once = [&] {
            toys::rig rig;
            auto env = rig.env();
            env.boxes = &boxes;
            env.shape.objects = 64;
            const species_of_nothing species(mode);
            wide_fight sim(env, fight_world{});
            sim.begin(toys::practice_setup(), &species);
            flown out;
            frame_input in;
            for (int f = 0; f < 60; ++f) {
                sim.set_speed(0, 100);
                if (f % 5 == 0)
                    sim.face(0, static_cast<std::uint16_t>(f * 400), 0, 0);
                sim.step(in, &species);
                sim.clear_events();
                sim.clear_impacts();
                check_bounds(sim.world_ref(), f, out);
                if ((f + 1) % 20 == 0)
                    out.hashes.push_back(sim.hash());
            }
            return out;
        };
        const auto run = fly_once();
        EXPECT_EQ(run.broken, "") << "mode " << mode;
        EXPECT_EQ(run.hashes, fly_once().hashes) << "mode " << mode;
    }
}

TEST(wide_fight_limits, the_loader_of_boxes_refuses_what_cannot_be_a_box_and_keeps_what_is_flat) {
    using supply::read_hit_boxes_json;
    const auto reads = [](const std::string& text) {
        return read_hit_boxes_json(text, "content/hit_boxes.json").has_value();
    };
    // A box with no thickness is a plane and is kept (the simulation treats its thinnest side as
    // 1).
    EXPECT_TRUE(reads(R"({"player": [[{"from": [0, 0, 0], "size": [0, 0, 0]}]]})"));
    EXPECT_TRUE(reads(R"({"player": [[]], "species": [[[]]]})"));
    EXPECT_FALSE(reads(R"({"player": [[{"from": [0, 0, 0], "size": [-1, 1, 1]}]]})"));
    EXPECT_FALSE(reads(R"({"player": [[{"from": [0, 0, 0], "size": [1, 1, 32768]}]]})"));
    EXPECT_FALSE(reads(R"({"player": [[{"from": [-32769, 0, 0], "size": [1, 1, 1]}]]})"));
    EXPECT_FALSE(reads(R"({"player": [[{"from": [0, 0], "size": [1, 1, 1]}]]})"));
    EXPECT_FALSE(reads(R"({"player": [[{"from": [0, 0, 0]}]]})"));
    EXPECT_FALSE(reads(R"({"player": [[{"from": [0, 0, 0], "size": [1.5, 1, 1]}]]})"));
    // A box's mass is optional, 0 to 65535 (0: none given).
    EXPECT_TRUE(reads(R"({"player": [[{"from": [0, 0, 0], "size": [1, 1, 1], "mass": 0}]]})"));
    EXPECT_TRUE(reads(R"({"player": [[{"from": [0, 0, 0], "size": [1, 1, 1], "mass": 65535}]]})"));
    EXPECT_FALSE(reads(R"({"player": [[{"from": [0, 0, 0], "size": [1, 1, 1], "mass": 65536}]]})"));
    EXPECT_FALSE(reads(R"({"player": [[{"from": [0, 0, 0], "size": [1, 1, 1], "mass": -1}]]})"));
    EXPECT_FALSE(reads(R"({"player": [[{"from": [0, 0, 0], "size": [1, 1, 1], "mass": 1.5}]]})"));
    EXPECT_FALSE(reads(R"({"player": [[{"from": [0, 0, 0], "size": [1, 1, 1], "weight": 3}]]})"));
    std::string sixty_five = R"({"player": [[)";
    for (int i = 0; i < 65; ++i)
        sixty_five += std::string(i ? "," : "") + R"({"from": [0, 0, 0], "size": [1, 1, 1]})";
    sixty_five += "]]}";
    EXPECT_FALSE(reads(sixty_five));
}
