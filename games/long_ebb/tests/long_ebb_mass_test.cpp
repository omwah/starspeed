// The Long Ebb's masses, read as tonnes: what the fleets' ships and the drones weigh, and that
// bumps between the very light and the very heavy stay bumps: nothing is flung faster than it came,
// passes through, or goes on rattling against what it struck.
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/combat/wide_math.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
namespace wide = starspeed::games::combat::wide;

/// Fine units a frame in a speed unit, and fine units in a unit.
constexpr int per_speed = 32, fine = 256;

/// A fight whose world is stepped alone: no ship thinks, and the tug's engines take nothing off.
struct quiet_fight {
    explicit quiet_fight(const std::string& saves) : run(fresh_dir(saves.c_str())) {}

    ::testing::AssertionResult begin(int species) {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk) || !new_game(*walk) || walk->screen_name() != "room.bridge" ||
            !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "a new game does not open the chart";
        auto& numbers = run.host->data_to_set().fight_world;
        numbers.thrust_cancel = 0;
        numbers.thrust_accel = 0;
        auto made = run.game->make_combat(species, 2, false);
        screen = dynamic_cast<games::screens::combat_screen*>(made.get());
        if (!screen)
            return ::testing::AssertionFailure() << "the fight is not a cockpit";
        run.session->screens().push(std::move(made));
        walk->run_ticks(8);
        for (int i = 2; i < world().count; ++i)
            if (body(i).category == 5 && body(i).state() != 0)
                ships.push_back(i);
        return ::testing::AssertionSuccess();
    }

    wide::wide_world& world() { return wide_world_of(*screen); }
    wide::body& body(int i) { return world().bodies[static_cast<std::size_t>(i)]; }

    /// The first ship of the fleet of this size (-1: none).
    int ship_of(int radius) {
        for (const int i : ships)
            if (body(i).radius == radius)
                return i;
        return -1;
    }

    void still(int i, int x, int y, int z) {
        put_body(world(), i, x, y, z);
        turn_body(world(), i, 0, 0, 0);
        auto& b = body(i);
        b.drift = {};
        b.spin = {};
        b.speed = b.want_speed = b.top_speed = b.accel = b.turn_rate = 0;
        b.hull = 1000000;
        b.damage_taken = 0;
        b.last_bump = {};
    }

    /// Everything far from everything, at rest.
    void apart() {
        int n = 0;
        for (const int i : ships)
            still(i, -200000 - 20000 * n++, -200000, 0);
        still(0, 200000, 200000, 0);
        for (int f = 0; f < 40; ++f)
            frame(); // (a pair's window runs out)
    }

    void frame() {
        games::combat::frame_input in;
        world().step(in, nullptr);
        world().events.clear();
    }

    double speed(int i) {
        const auto v = world().velocity_of(body(i));
        return std::sqrt(double(v.x) * v.x + double(v.y) * v.y + double(v.z) * v.z) / per_speed;
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
    games::screens::combat_screen* screen = nullptr;
    std::vector<int> ships;
};

/// A number of a kind of ship, as `rules/fleet_ships.json` gives it (0 where it is left out).
int number_of(const char* people, const char* kind, const char* name) {
    static const auto file = [] {
        std::ifstream in(std::filesystem::path(STARSPEED_SOURCE_DIR) /
                         "games/long_ebb/rules/fleet_ships.json");
        return nlohmann::json::parse(in);
    }();
    return file.at("peoples").at(people).at("ships").at(kind).value(name, 0);
}
const int hammer_size = number_of("orrow", "hammer", "radius"),
          spark_size = number_of("orrow", "spark", "radius"),
          skiff_size = number_of("sesh", "skiff", "radius"),
          kite_size = number_of("vellid", "kite", "radius");

/// The body at `light` flies at the one at `heavy`, `aside` units off its middle, at `closing`
/// speed units; the two are watched until well after they have met.
void meet(quiet_fight& fight, int light, int heavy, int closing, int aside) {
    auto& w = fight.world();
    const auto middle = [&](int i) {
        const auto c = w.shape_of_body(i).centre_of_mass;
        const auto& b = fight.body(i);
        return wide::vec{b.at.x + c.x, b.at.y + c.y, b.at.z + c.z};
    };
    const int gap = fight.body(light).radius + fight.body(heavy).radius + 100;
    const auto target = middle(heavy);
    const auto own = w.shape_of_body(light).centre_of_mass;
    auto& l = fight.body(light);
    l.at = l.previous = {target.x - own.x + aside * fine, target.y - own.y - gap * fine,
                         target.z - own.z};
    l.drift = {0, closing * per_speed, 0};
    const auto before = w.bumps;
    const int frames = 3 * gap * fine / (closing * per_speed) + 60;
    double fastest_light = 0, fastest_heavy = 0;
    long long late = 0;
    bool through = false;
    for (int f = 0; f < frames; ++f) {
        const auto seen = w.bumps;
        fight.frame();
        fastest_light = std::max(fastest_light, fight.speed(light));
        fastest_heavy = std::max(fastest_heavy, fight.speed(heavy));
        if (f >= frames - 30)
            late += w.bumps - seen;
        // (Through: past the other's middle while all but on its line.)
        const auto a = middle(light), b = middle(heavy);
        if (a.y > b.y && std::abs(a.x - b.x) < 50 * fine && std::abs(a.z - b.z) < 50 * fine)
            through = true;
    }
    EXPECT_GT(w.bumps, before) << "they never met";
    EXPECT_LE(w.bumps - before, 8) << "it rattles against what it struck";
    EXPECT_EQ(late, 0) << "still bumping long after";
    EXPECT_FALSE(through);
    // A rebound off something far heavier is at most 1.3 times as fast as the blow; a spin the
    // blow gives swings the points that touch, so a little more is allowed.
    EXPECT_LE(fastest_light, 1.8 * closing + 20);
    EXPECT_LE(fastest_heavy, closing + 20);
}

} // namespace

TEST(long_ebb_mass, the_fleets_ships_and_the_drones_weigh_what_the_pack_says) {
    SKIP_WITHOUT_LARGE_FILES();
    struct ship {
        int species;
        const char *people, *kind;
    };
    for (const auto& e : {ship{2, "vellid", "kite"}, ship{3, "orrow", "hammer"},
                          ship{3, "orrow", "spark"}, ship{4, "sesh", "skiff"}}) {
        const int radius = number_of(e.people, e.kind, "radius");
        quiet_fight fight("starspeed_long_ebb_mass_ships" + std::to_string(radius));
        ASSERT_TRUE(fight.begin(e.species));
        const int i = fight.ship_of(radius);
        ASSERT_GE(i, 0);
        EXPECT_EQ(fight.world().mass_of(i), number_of(e.people, e.kind, "mass"));
        EXPECT_EQ(fight.body(i).hold_mass, number_of(e.people, e.kind, "hold_mass"));
        EXPECT_EQ(fight.world().mass_of(0), 512);
        // The maul, the gnat and the hornet.
        const int weighs[3] = {12, 1, 4};
        for (const int type : {0, 1, 2}) {
            const int craft = fight.world().launch_missile(type, -1);
            ASSERT_GE(craft, 2);
            EXPECT_EQ(fight.world().mass_of(craft), weighs[type]) << type;
        }
    }
}

TEST(long_ebb_mass, the_very_light_and_the_very_heavy_bump_without_flinging_or_passing_through) {
    SKIP_WITHOUT_LARGE_FILES();
    // The hammer's fleet (with its sparks) and the skiffs'.
    for (const int species : {3, 4}) {
        quiet_fight fight("starspeed_long_ebb_mass_bumps" + std::to_string(species));
        ASSERT_TRUE(fight.begin(species));
        const int light_ship = fight.ship_of(species == 3 ? spark_size : skiff_size);
        ASSERT_GE(light_ship, 0);
        std::vector<int> heavy{0};
        if (species == 3)
            heavy.push_back(fight.ship_of(hammer_size));
        // One hornet, let go once and used again.
        const int hornet = fight.world().launch_missile(2, -1);
        ASSERT_GE(hornet, 2);
        for (const int big : heavy)
            for (const int what : {0, 1, 2})
                for (const int closing : {60, 330, 700, 1500})
                    for (const int aside : {0, 150}) {
                        SCOPED_TRACE(::testing::Message()
                                     << "species " << species << " heavy " << big << " light "
                                     << what << " closing " << closing << " aside " << aside);
                        fight.still(hornet, 200000, 150000, 0);
                        fight.apart();
                        // 0: the fleet's small ship; 1: a hornet; 2: a craft of the least mass.
                        const int light = what == 0 ? light_ship : hornet;
                        fight.still(big, 0, 0, 0);
                        fight.still(light, 0, -40000, 0);
                        fight.body(hornet).grace = 0;
                        fight.body(hornet).mass = what == 2 ? 1 : 4;
                        ASSERT_NE(fight.body(hornet).state(), 0);
                        meet(fight, light, big, closing, aside);
                    }
    }
}

namespace {

/// The speed units a blast of a body of the hammer's mass gives the body at `target`, `away` units
/// from the middle of one of its boxes (the blast on the side of its tail). The fleet's ship at
/// `victim` stands for the dying hammer.
double blast_on(quiet_fight& fight, int victim, int target, int away) {
    auto& w = fight.world();
    auto& t = fight.body(target);
    wide::vec nearest{};
    bool found = false;
    for (const auto& box : w.shape_of_body(target).boxes) {
        const auto r = wide::rotate(t.facing, {box.centre.x, box.centre.y, box.centre.z});
        if (!found || r.y < nearest.y) {
            nearest = {static_cast<std::int32_t>(r.x), static_cast<std::int32_t>(r.y),
                       static_cast<std::int32_t>(r.z)};
            found = true;
        }
    }
    auto& v = fight.body(victim);
    v.mass = 3200;
    v.at = v.previous = {t.at.x + nearest.x, t.at.y + nearest.y - away * fine, t.at.z + nearest.z};
    const auto before = w.velocity_of(t);
    w.explode(victim);
    w.events.clear();
    const auto after = w.velocity_of(t);
    const double x = after.x - before.x, y = after.y - before.y, z = after.z - before.z;
    return std::sqrt(x * x + y * y + z * z) / per_speed;
}

} // namespace

TEST(long_ebb_mass, a_hammers_blast_pushes_the_small_less_and_nothing_it_throws_passes_through) {
    SKIP_WITHOUT_LARGE_FILES();
    // A blast gives each body the share its size takes (`blast_by_size`): the tug's as ever (9600
    // of mass times speed at the middle, for its 512), the others by the square of their radius
    // against the tug's 512, and never more than the whole. A maul and a gnat are shots to the
    // fight, which no blast pushes.
    struct thrown {
        const char* name;
        int species, radius, craft; ///< the ship's size, or the kind of craft (-1: a ship)
        double middle, thousand;    ///< speed units: at the middle, and 1000 units off
    };
    const thrown all[] = {{"tug", 3, 512, -1, 18.8, 12.5},
                          {"hammer", 3, hammer_size, -1, 3.0, 2.0},
                          {"spark", 3, spark_size, -1, 167.4, 111.6},
                          {"skiff", 4, skiff_size, -1, 153.9, 102.6},
                          {"kite", 2, kite_size, -1, 24.0, 16.0},
                          {"maul", 3, 25, 0, 0.0, 0.0},
                          {"gnat", 3, 25, 1, 0.0, 0.0},
                          {"hornet", 3, 25, 2, 5.7, 3.8}};
    int n = 0;
    for (const auto& k : all) {
        SCOPED_TRACE(k.name);
        quiet_fight fight("starspeed_long_ebb_mass_blast" + std::to_string(n++));
        ASSERT_TRUE(fight.begin(k.species));
        auto& w = fight.world();
        const int target = k.craft >= 0      ? w.launch_missile(k.craft, -1)
                           : k.radius == 512 ? 0
                                             : fight.ship_of(k.radius);
        ASSERT_GE(target, 0);
        EXPECT_EQ(fight.body(target).radius, k.radius);
        int victim = -1;
        for (const int i : fight.ships)
            if (i != target)
                victim = i;
        ASSERT_GE(victim, 2);
        double speed[2] = {};
        for (const int far : {0, 1}) {
            fight.apart();
            fight.still(target, 0, 0, 0);
            speed[far] = blast_on(fight, victim, target, far * 1000);
        }
        if (std::getenv("EBB_BLAST_REPORT"))
            std::fprintf(stderr, "BLAST %s radius %d mass %d: %.1f at the middle, %.1f at 1000\n",
                         k.name, fight.body(target).radius, w.mass_of(target), speed[0], speed[1]);
        EXPECT_NEAR(speed[0], k.middle, 0.2);
        EXPECT_NEAR(speed[1], k.thousand, 0.2);
        // Thrown at what the middle of the blast gives it, into the tug (the tug into the hammer):
        // it meets it and does not pass through. (A maul and a gnat are not thrown.)
        if (k.craft == 0 || k.craft == 1)
            continue;
        const int into = target == 0 ? fight.ship_of(hammer_size) : 0;
        ASSERT_GE(into, 0);
        fight.apart();
        fight.still(into, 0, 0, 0);
        fight.still(target, 0, -40000, 0);
        if (k.craft >= 0)
            fight.body(target).grace = 0;
        meet(fight, target, into, static_cast<int>(std::ceil(speed[0])), 0);
    }
}
