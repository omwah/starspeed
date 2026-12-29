// How fast the tug of The Long Ebb flies, and how long it takes to reach and to stop at the bases:
// the tug of the shipped game's own fight is flown straight in the wide world from rest at its full
// throttle (it never brakes), and again until it comes to rest at a base (it accelerates, then
// brakes as late as it can), with the pack's numbers as they are (the game ships with
// `ship_speed_percent` at 100) and with `ship_speed_percent` at the fast setting that brings the
// farthest base in under 30 seconds (1150, which these tests put on themselves). The
// times are counted in frames (15 a second: the 70 Hz clock, one tick in seven missed, four ticks
// to a frame), so that they are exact; EBB_SPEED_REPORT=1 prints them as the tables of
// `tools/speed_report.md`.
#include "games/common/combat/fight_numbers.h"
#include "games/common/combat/fight_pace.h"
#include "games/common/combat/fight_shape.h"
#include "games/common/combat/fight_sim.h"
#include "games/common/combat/fight_world.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/wide/combat/wide_math.h"
#include "games/wide/combat/wide_world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <entt/entt.hpp>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
namespace wide = games::combat::wide;
using fight_world = games::combat::fight_world;

constexpr int frames_a_second = 15;
constexpr double units_a_metre = 24.0;
constexpr std::int64_t fine = 256;

/// The setting of `ship_speed_percent` that brings the farthest base in under 30 seconds (the fast
/// setting, which the game does not ship with).
constexpr int fast = fast_ship_speed;

/// A base the tug can fly to: how far its middle and its docking mark are from where the tug
/// arrives (whole units).
struct base {
    std::string name;
    double middle = 0, mark = 0;
};

const char* const systems[] = {"harbour", "lectern", "anvil", "shepherd"};
const char* const base_names[] = {"Ark", "Lectern", "Anvil", "Shepherd"};

/// The game started to a new game, with `change` made to the fight's numbers as the pack gave them.
struct tug_game {
    tug_game(const char* saves, const std::function<void(fight_world&)>& change) : game(saves) {
        game.run.change_fight_world = change;
    }

    /// The cockpit of the system `name` just come out of the drive, on the screens' stack.
    games::screens::combat_screen* open(const std::string& name) {
        entt::entity system = entt::null;
        for (const auto entity : game.run.game->world().view<games::star_system_info>()) {
            std::string lower = game.run.game->world().get<games::star_system_info>(entity).name;
            std::ranges::transform(lower, lower.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            if (lower == name)
                system = entity;
        }
        if (system == entt::null)
            return nullptr;
        auto screen = game.run.game->make_cockpit(system);
        auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!cockpit)
            return nullptr;
        cockpit->come_out_of_drive();
        game.run.session->screens().push(std::move(screen));
        return cockpit;
    }

    /// Where the base of the cockpit `name` is, from where the tug is.
    base base_of(games::screens::combat_screen& cockpit, const std::string& label,
                 const std::string& name) {
        const auto& w = wide_world_of(cockpit);
        base out;
        out.name = label;
        for (int i = 1; i < w.count; ++i) {
            const auto& b = w.bodies[static_cast<std::size_t>(i)];
            if (b.category != 8)
                continue;
            const wide::vec64 from{b.at.x - w.bodies[0].at.x, b.at.y - w.bodies[0].at.y,
                                   b.at.z - w.bodies[0].at.z};
            out.middle = static_cast<double>(wide::length(from)) / fine;
            const auto record = json_of("content/cockpit.json");
            const auto& dock =
                record.at("scenery").at("second").at("places").at(name).at("dock").at("at");
            const auto off = wide::rotate(b.facing, {dock[0].get<std::int64_t>() * fine,
                                                     dock[1].get<std::int64_t>() * fine,
                                                     dock[2].get<std::int64_t>() * fine});
            out.mark = static_cast<double>(
                           wide::length({from.x + off.x, from.y + off.y, from.z + off.z})) /
                       fine;
        }
        return out;
    }

    play game;
};

/// What the tug does, flown in the world of a cockpit with its bodies and sky taken away, along
/// its own nose, from rest.
struct flight {
    explicit flight(wide::wide_world& world) : w(world) {
        w.clear_scenery();
        w.clear_sky();
        top = w.bodies[0].top_speed;
    }

    /// The tug at rest at the place it arrives at (the nose along +y), the engines idle.
    void rest() {
        put_body(w, 0, 0, 0, 0);
        turn_body(w, 0, 0, 0, 0);
        auto& b = w.bodies[0];
        b.speed = 0, b.drift = {}, b.drift_frac = {}, b.fall = {};
        w.assist_player = true;
        w.player_thrusters = {};
        for (int f = 0; f < 3; ++f)
            frame(0);
    }

    /// One frame with the throttle at `throttle` and the nose turned by `pitch`.
    void frame(int throttle, int pitch = 0) {
        w.player_throttle = throttle;
        w.set_turning(0, {0, pitch, 0});
        games::combat::frame_input in;
        w.step(in, nullptr);
    }

    /// How far the tug has gone along +y, in fine units, and how fast it goes (the speed along
    /// the nose and the drift together, fine units a frame).
    std::int64_t gone() const { return w.bodies[0].at.y; }
    std::int64_t velocity() const {
        const auto& b = w.bodies[0];
        const std::int64_t along = std::int64_t{b.speed} * 32;
        return wide::length({wide::mul30(along, b.facing[1]) + b.drift.x,
                             wide::mul30(along, b.facing[4]) + b.drift.y,
                             wide::mul30(along, b.facing[7]) + b.drift.z});
    }
    /// How it comes to rest: the throttle cut; the throttle cut and the tug turned about; the
    /// flight assist off and the retro thrusters on (a pack that gives `reverse_fraction`).
    enum class brake { cut, flip, retro };

    /// The tug brought to rest from where it is, by `how`; the frames it takes.
    int brake_to_rest(brake how) {
        int frames = 0;
        std::int64_t turned = 0;
        // (A turn is asked at the rate the cockpit's own steering limits it to: a second's worth
        // of `player_turn_rate` shared over the frames of a second.)
        const int rate = w.env().numbers.player_turn_rate / frames_a_second;
        if (how == brake::retro)
            w.assist_player = false;
        while (velocity() > 0 && frames < 100000) {
            int pitch = 0;
            if (how == brake::flip && turned < 0x8000) {
                pitch = static_cast<int>(std::min<std::int64_t>(rate, 0x8000 - turned));
                turned += pitch;
            }
            frame(0, pitch);
            ++frames;
        }
        w.assist_player = true;
        return frames;
    }

    wide::wide_world& w;
    int top = 0;
};

/// What an arrival at a distance gives: the frames in all, and how far it falls short.
struct arrival {
    int frames = 0, switch_at = 0, peak = 0;
    double short_by = 0; // units
    bool operator==(const arrival&) const = default;
};

/// The tug from rest to a stop as near the distance `fine_units` as it can come without passing
/// it: full throttle for the frames that put it nearest, and then the brake.
arrival arrive(flight& f, std::int64_t fine_units, flight::brake how, int most_frames) {
    const auto rest_after = [&](int accelerating, int* all = nullptr, int* peak = nullptr) {
        f.rest();
        int fastest = 0;
        for (int k = 0; k < accelerating; ++k) {
            f.frame(f.top);
            fastest = std::max(fastest, f.w.bodies[0].speed);
        }
        const int braking = f.brake_to_rest(how);
        if (all)
            *all = accelerating + braking;
        if (peak)
            *peak = fastest;
        return f.gone();
    };
    // (Where it comes to rest only grows with the frames it accelerates for.)
    int low = 0, high = most_frames;
    while (low < high) {
        const int middle = (low + high + 1) / 2;
        if (rest_after(middle) <= fine_units)
            low = middle;
        else
            high = middle - 1;
    }
    arrival out;
    const auto at = rest_after(low, &out.frames, &out.peak);
    out.switch_at = low;
    out.short_by = static_cast<double>(fine_units - at) / fine;
    return out;
}

/// The first frame at which the tug, at full throttle from rest, has gone `fine_units`.
int pass(flight& f, std::int64_t fine_units) {
    f.rest();
    for (int frames = 1; frames < 200000; ++frames) {
        f.frame(f.top);
        if (f.gone() >= fine_units)
            return frames;
    }
    return -1;
}

/// Everything measured of a tug at one setting.
struct measured {
    std::string label;
    int top = 0, thrust = 0, catch_up = 0, reverse = 0;
    int frames_to_top = 0;
    double units_to_top = 0;
    std::vector<base> bases;
    std::vector<int> pass_middle, pass_mark;
    std::vector<arrival> arrive_cut, arrive_flip, arrive_retro;
    int stop_cut = 0, stop_flip = 0, stop_retro = 0;
    double stop_cut_units = 0, stop_flip_units = 0, stop_retro_units = 0;
};

/// The tug of a game with `change` made to its fight's numbers, measured.
measured measure(const std::string& label, const char* saves,
                 const std::function<void(fight_world&)>& change, bool retro = false) {
    measured m;
    m.label = label;
    tug_game g(saves, change);
    EXPECT_TRUE(g.game.begin());
    auto* const harbour = g.open("harbour");
    EXPECT_NE(harbour, nullptr);
    if (!harbour)
        return m;
    m.bases.push_back(g.base_of(*harbour, base_names[0], "harbour"));
    for (int i = 1; i < 4; ++i) {
        auto* const other = g.open(systems[i]);
        EXPECT_NE(other, nullptr);
        if (!other)
            return m;
        m.bases.push_back(g.base_of(*other, base_names[i], systems[i]));
        g.game.run.session->screens().pop();
    }
    auto& world = wide_world_of(*harbour);
    const auto& numbers = world.numbers();
    m.thrust = world.thrust_of_player();
    m.catch_up = numbers.throttle_catch_up;
    m.reverse = numbers.reverse_fraction;
    flight f(world);
    m.top = f.top;
    // To the top speed, flying out at full throttle.
    f.rest();
    int frames = 0;
    while (f.w.bodies[0].speed < f.top && frames < 100000) {
        f.frame(f.top);
        ++frames;
    }
    m.frames_to_top = frames;
    m.units_to_top = static_cast<double>(f.gone()) / fine;
    // Stopping from the top: the throttle cut, the tug turned about, the retro thrusters.
    for (const auto how : {flight::brake::cut, flight::brake::flip, flight::brake::retro}) {
        if (how == flight::brake::retro && !retro)
            continue;
        f.rest();
        for (int k = 0; k < frames; ++k)
            f.frame(f.top);
        const auto from = f.gone();
        const int braking = f.brake_to_rest(how);
        const double units = static_cast<double>(f.gone() - from) / fine;
        (how == flight::brake::cut    ? m.stop_cut
         : how == flight::brake::flip ? m.stop_flip
                                      : m.stop_retro) = braking;
        (how == flight::brake::cut    ? m.stop_cut_units
         : how == flight::brake::flip ? m.stop_flip_units
                                      : m.stop_retro_units) = units;
    }
    for (const auto& b : m.bases) {
        m.pass_middle.push_back(pass(f, static_cast<std::int64_t>(std::llround(b.middle * fine))));
        const auto mark = static_cast<std::int64_t>(std::llround(b.mark * fine));
        m.pass_mark.push_back(pass(f, mark));
        const int most = m.pass_mark.back() + 2;
        m.arrive_cut.push_back(arrive(f, mark, flight::brake::cut, most));
        m.arrive_flip.push_back(arrive(f, mark, flight::brake::flip, most));
        if (retro)
            m.arrive_retro.push_back(arrive(f, mark, flight::brake::retro, most));
    }
    return m;
}

double seconds(int frames) {
    return static_cast<double>(frames) / frames_a_second;
}

/// The whole of what was measured as whole numbers, to be compared with what the test says:
/// the top speed, thrust and catch-up; the frames and units to the top speed; the frames and units
/// to stop from it with the throttle cut and with the tug turned about (and with the retro
/// thrusters); then, for each base, its middle's and its mark's distance, the frames to pass each
/// at full throttle, and the frames to arrive at its mark at rest with the throttle cut and with
/// the tug turned about (and with the retro thrusters).
std::vector<long> figures_of(const measured& m) {
    std::vector<long> out{m.top,
                          m.thrust,
                          m.catch_up,
                          m.frames_to_top,
                          std::lround(m.units_to_top),
                          m.stop_cut,
                          std::lround(m.stop_cut_units),
                          m.stop_flip,
                          std::lround(m.stop_flip_units)};
    if (!m.arrive_retro.empty())
        out.insert(out.end(), {m.stop_retro, std::lround(m.stop_retro_units)});
    for (std::size_t i = 0; i < m.bases.size(); ++i) {
        out.insert(out.end(),
                   {std::lround(m.bases[i].middle), std::lround(m.bases[i].mark), m.pass_middle[i],
                    m.pass_mark[i], m.arrive_cut[i].frames, m.arrive_flip[i].frames});
        if (!m.arrive_retro.empty())
            out.push_back(m.arrive_retro[i].frames);
    }
    return out;
}

/// What was measured is what the test says, number for number.
void expect_figures(const measured& m, const std::vector<long>& expected) {
    const auto got = figures_of(m);
    std::string all;
    for (const auto n : got)
        all += std::to_string(n) + ", ";
    EXPECT_EQ(got, expected) << m.label << ": " << all;
}

/// How far short of its mark, at the most, the tug stops in the arrivals with the throttle cut
/// (whole frames of full throttle), in whole units.
long most_short_by(const measured& m) {
    double most = 0;
    for (const auto& a : m.arrive_cut)
        most = std::max(most, a.short_by);
    return std::lround(most);
}

/// The tables of `tools/speed_report.md` for what was measured.
void print(const measured& m) {
    std::printf("\n### %s\n\n", m.label.c_str());
    std::printf("Top speed %d speed units = %.1f units/s = %.1f m/s; thrust %d and catch-up %d "
                "fine units a frame a frame (retro %d per mille).\n",
                m.top, m.top * 1.875, m.top * 1.875 / units_a_metre, m.thrust, m.catch_up,
                m.reverse);
    std::printf("To the top speed: %d frames (%.1f s), %.0f units.\n", m.frames_to_top,
                seconds(m.frames_to_top), m.units_to_top);
    std::printf("Stop from the top: throttle cut %d frames (%.1f s) %.0f units; flipped %d frames "
                "(%.1f s) %.0f units",
                m.stop_cut, seconds(m.stop_cut), m.stop_cut_units, m.stop_flip,
                seconds(m.stop_flip), m.stop_flip_units);
    if (m.stop_retro > 0)
        std::printf("; retro %d frames (%.1f s) %.0f units", m.stop_retro, seconds(m.stop_retro),
                    m.stop_retro_units);
    std::printf(". Arrivals stop short of the mark by at most %ld units (whole frames of full "
                "throttle).",
                most_short_by(m));
    std::printf("\n\n| Base | Middle (units) | Dock mark (units) | Pass the middle | Pass the mark "
                "| Arrive at rest, throttle cut | flipped%s |\n|---|---|---|---|---|---|---|%s\n",
                m.arrive_retro.empty() ? "" : " | retro", m.arrive_retro.empty() ? "" : "---|");
    for (std::size_t i = 0; i < m.bases.size(); ++i) {
        std::printf("| %s | %.0f | %.0f | %.1f s | %.1f s | %.1f s | %.1f s",
                    m.bases[i].name.c_str(), m.bases[i].middle, m.bases[i].mark,
                    seconds(m.pass_middle[i]), seconds(m.pass_mark[i]),
                    seconds(m.arrive_cut[i].frames), seconds(m.arrive_flip[i].frames));
        if (!m.arrive_retro.empty())
            std::printf(" | %.1f s", seconds(m.arrive_retro[i].frames));
        std::printf(" |\n");
    }
}

/// What the tests below measured, number for number: a row for the top speed, thrust and
/// catch-up, the frames and units to the top speed, and the frames and units to stop from it
/// (with the throttle cut, turned about, and with the retro thrusters where the pack has
/// them); then a row for each base (`figures_of` says which).
// clang-format off
const std::vector<long> as_shipped{
    180, 128, 64, 48, 507, 90, 1024, 64, 758,
    38021, 36812, 1716, 1662, 1706, 1691,
    92000, 68620, 4115, 3076, 3119, 3105,
    82337, 67999, 3685, 3048, 3092, 3077,
    84000, 65466, 3759, 2936, 2979, 2965,
};
const std::vector<long> switch_on{
    2069, 1472, 736, 48, 5829, 90, 11762, 64, 8674,
    38021, 36812, 173, 168, 212, 198,
    92000, 68620, 382, 291, 335, 321,
    82337, 67999, 344, 289, 332, 318,
    84000, 65466, 351, 279, 323, 309,
};
const std::vector<long> top_alone{
    2069, 128, 64, 520, 66819, 1035, 133903, 535, 70826,
    38021, 36812, 393, 387, 667, 547,
    92000, 68620, 618, 527, 907, 746,
    82337, 67999, 581, 525, 904, 742,
    84000, 65466, 587, 515, 886, 728,
};
const std::vector<long> thrust_x2{
    2069, 256, 256, 262, 33540, 259, 33573, 273, 36889,
    38021, 36812, 280, 275, 386, 388,
    92000, 68620, 489, 398, 526, 528,
    82337, 67999, 451, 396, 524, 524,
    84000, 65466, 458, 386, 514, 516,
};
const std::vector<long> thrust_x4{
    2069, 512, 512, 132, 16643, 130, 16851, 144, 20061,
    38021, 36812, 215, 210, 274, 276,
    92000, 68620, 424, 333, 397, 399,
    82337, 67999, 387, 331, 395, 397,
    84000, 65466, 393, 321, 385, 387,
};
const std::vector<long> thrust_x8{
    2069, 1024, 1024, 68, 8455, 65, 8491, 81, 11399,
    38021, 36812, 183, 178, 209, 214,
    92000, 68620, 392, 301, 332, 337,
    82337, 67999, 354, 299, 330, 335,
    84000, 65466, 361, 289, 320, 325,
};
const std::vector<long> thrust_x16{
    2069, 2048, 2048, 35, 4106, 33, 4311, 57, 5614,
    38021, 36812, 167, 162, 177, 196,
    92000, 68620, 375, 285, 300, 319,
    82337, 67999, 338, 283, 298, 317,
    84000, 65466, 344, 273, 288, 307,
};
const std::vector<long> retro_thrusters{
    2069, 128, 64, 520, 66819, 1035, 133903, 535, 70826, 518, 67016,
    38021, 36812, 393, 387, 667, 547, 544,
    92000, 68620, 618, 527, 907, 746, 742,
    82337, 67999, 581, 525, 904, 742, 740,
    84000, 65466, 587, 515, 886, 728, 726,
};
const std::vector<long> brake_as_thrust{
    2069, 1472, 1472, 48, 5829, 45, 5946, 63, 8380,
    38021, 36812, 173, 168, 189, 198,
    92000, 68620, 382, 291, 312, 321,
    82337, 67999, 344, 289, 310, 318,
    84000, 65466, 351, 279, 300, 309,
};
const std::vector<long> thrust_x2_on{
    2069, 2944, 2944, 25, 2798, 23, 3039, 34, 3905,
    38021, 36812, 162, 157, 167, 175,
    92000, 68620, 370, 280, 290, 298,
    82337, 67999, 333, 278, 288, 296,
    84000, 65466, 339, 268, 278, 286,
};
// clang-format on

const bool report = std::getenv("EBB_SPEED_REPORT") != nullptr;

void with_ship_speed(fight_world& w, int percent) {
    w.ship_speed_percent = percent;
}

/// The number the speed report gives after `marker`, so that the report and the rules cannot say
/// two things.
std::string the_reports_number(const std::string& marker) {
    const auto text = text_of("tools/speed_report.md");
    const auto at = text.find(marker);
    if (at == std::string::npos)
        return {};
    const auto end = text.find_first_not_of("0123456789", at + marker.size());
    return text.substr(at + marker.size(), end - at - marker.size());
}

} // namespace

TEST(long_ebb_speed, the_game_ships_at_100_and_100_changes_nothing) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto rules = json_of("rules/fight_world.json");
    ASSERT_TRUE(rules.contains("ship_speed_percent"));
    EXPECT_EQ(rules.at("ship_speed_percent"), 100) << "the fast setting is not what ships";
    EXPECT_FALSE(rules.contains("tug_speed_percent")) << "the tug's own switch is gone";
    EXPECT_EQ(fight_world{}.ship_speed_percent, 100) << "an engine default changes nothing";
    // At 100 (with a pace of 100) nothing is changed: the numbers, the world's and the craft's are
    // byte for byte as the pack gave them.
    static_assert(std::is_trivially_copyable_v<fight_world>);
    play game("starspeed_long_ebb_speed_numbers");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    ASSERT_FALSE(data.fight_shape.launch_types.empty());
    EXPECT_EQ(data.fight_world.ship_speed_percent, 100);
    auto numbers = data.fight_numbers;
    auto world = data.fight_world;
    auto shape = data.fight_shape;
    world.pace_percent = 100;
    const auto given = world;
    games::combat::apply_pace(numbers, world, shape);
    EXPECT_EQ(numbers, data.fight_numbers);
    EXPECT_EQ(std::memcmp(&world, &given, sizeof(fight_world)), 0);
    for (std::size_t k = 0; k < shape.launch_types.size(); ++k) {
        const auto& at = shape.launch_types[k];
        const auto& was = data.fight_shape.launch_types[k];
        EXPECT_EQ(at.speed, was.speed);
        EXPECT_EQ(at.top_speed, was.top_speed);
        EXPECT_EQ(at.accel, was.accel);
    }
    // At the pack's pace and 100 the craft are at the pace alone.
    world = data.fight_world;
    shape = data.fight_shape;
    games::combat::apply_pace(numbers, world, shape);
    const int pace = data.fight_world.pace_percent;
    for (std::size_t k = 0; k < shape.launch_types.size(); ++k) {
        const auto& was = data.fight_shape.launch_types[k];
        EXPECT_EQ(shape.launch_types[k].speed, was.speed * pace / 100);
        EXPECT_EQ(shape.launch_types[k].top_speed, was.top_speed * pace / 100);
        EXPECT_EQ(shape.launch_types[k].accel, was.accel * pace / 100);
    }
}

TEST(long_ebb_speed, the_percent_takes_the_ships_speeds_and_thrust_and_no_shot_and_no_turn) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_speed_apply");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    for (const int pace : {100, 200}) {
        games::combat::fight_numbers numbers = data.fight_numbers;
        auto shape = data.fight_shape;
        auto world = data.fight_world;
        world.pace_percent = pace;
        // (What the pace alone makes of them.)
        auto paced_numbers = numbers;
        auto paced_shape = data.fight_shape;
        auto paced = world;
        paced.ship_speed_percent = 100;
        games::combat::apply_pace(paced_numbers, paced, paced_shape);
        auto fast_numbers = numbers;
        auto fast = world;
        fast.ship_speed_percent = 400;
        games::combat::apply_pace(fast_numbers, fast, shape);
        // Every speed of a ship, and what takes it there and back, by the percent...
        EXPECT_EQ(fast.player_speed_percent, 4 * paced.player_speed_percent);
        EXPECT_EQ(fast.thrust_accel, 4 * paced.thrust_accel);
        EXPECT_EQ(fast.throttle_catch_up, 4 * paced.throttle_catch_up);
        EXPECT_EQ(fast.recall_speed, 4 * paced.recall_speed);
        EXPECT_EQ(fast.wingman_speed, 4 * paced.wingman_speed);
        EXPECT_EQ(fast.wingman_tug_speed, 4 * paced.wingman_tug_speed);
        EXPECT_GT(paced.wingman_speed, 0);
        EXPECT_GT(paced.wingman_tug_speed, 0);
        for (std::size_t k = 0; k < shape.launch_types.size(); ++k) {
            const auto& at = shape.launch_types[k];
            const auto& was = paced_shape.launch_types[k];
            EXPECT_EQ(at.speed, 4 * was.speed) << k;
            EXPECT_EQ(at.top_speed, 4 * was.top_speed) << k;
            EXPECT_EQ(at.accel, 4 * was.accel) << k;
            // ...and not a craft's turn, its mass or what it does.
            EXPECT_EQ(at.turn_rate, was.turn_rate) << k;
            EXPECT_EQ(at.turn_gain, was.turn_gain) << k;
            EXPECT_EQ(at.steer_after, was.steer_after) << k;
            EXPECT_EQ(at.eject_speed, was.eject_speed) << k;
            EXPECT_EQ(at.missile_mass, was.missile_mass) << k;
            EXPECT_EQ(at.damage, was.damage) << k;
        }
        EXPECT_EQ(fast.ship_speed_percent, 400) << "the number itself is left as it is";
        // None of the shots, the probe, the sights, the leash or the turns.
        EXPECT_EQ(fast_numbers, paced_numbers) << "at a pace of " << pace;
        // Nothing else of the world's: with the six numbers put back, the world is the paced one.
        fast.ship_speed_percent = paced.ship_speed_percent;
        for (const auto member : {&fight_world::player_speed_percent, &fight_world::thrust_accel,
                                  &fight_world::throttle_catch_up, &fight_world::recall_speed,
                                  &fight_world::wingman_speed, &fight_world::wingman_tug_speed})
            fast.*member = paced.*member;
        EXPECT_EQ(std::memcmp(&fast, &paced, sizeof(fight_world)), 0)
            << "nothing else is scaled, at a pace of " << pace;
    }
}

TEST(long_ebb_speed, a_craft_cut_at_the_fastest_speed_takes_its_acceleration_down_with_it) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_speed_cut");
    ASSERT_TRUE(game.begin());
    const auto& data = game.run.host->data();
    auto numbers = data.fight_numbers;
    auto shape = data.fight_shape;
    auto world = data.fight_world;
    world.pace_percent = 200;
    world.ship_speed_percent = 5000;
    games::combat::apply_pace(numbers, world, shape);
    const auto& was = data.fight_shape.launch_types;
    for (std::size_t k = 0; k < shape.launch_types.size(); ++k) {
        const long long top = was[k].top_speed * 50LL * 2;
        const long long accel = was[k].accel * 50LL * 2;
        const auto& at = shape.launch_types[k];
        EXPECT_LE(at.speed, 32767) << k;
        EXPECT_EQ(at.top_speed, std::min<long long>(top, 32767)) << k;
        EXPECT_EQ(at.accel, top > 32767 ? accel * 32767 / top : accel) << k;
    }
    // The gnat (the second) is the one that is cut: 900 at 50 times and a pace of 200.
    ASSERT_GT(was[1].top_speed * 100, 32767);
    EXPECT_EQ(shape.launch_types[1].top_speed, 32767);
    EXPECT_EQ(shape.launch_types[1].accel, 40 * 100 * 32767 / (900 * 100));
}

TEST(long_ebb_speed,
     as_shipped_the_tug_takes_minutes_to_a_station_and_at_most_twice_as_long_as_to_the_ark) {
    SKIP_WITHOUT_LARGE_FILES();
    // The game's own rules, with nothing changed: this is the tug a player flies.
    const auto m = measure("As shipped (ship_speed_percent 100)", "starspeed_long_ebb_speed_off",
                           [](fight_world& w) { EXPECT_EQ(w.ship_speed_percent, 100); });
    if (report)
        print(m);
    expect_figures(m, as_shipped);
    // (The report says an arrival stops short of its mark by at most 17 units as shipped.)
    EXPECT_EQ(most_short_by(m), 17);
    // The stations' docks are farther than the ark's and at most twice as far, and the tug takes at
    // most twice as long to come to rest at them.
    ASSERT_EQ(m.bases.size(), 4u);
    for (const std::size_t i : {1u, 2u, 3u}) {
        EXPECT_GT(m.bases[i].mark, m.bases[0].mark) << m.bases[i].name;
        EXPECT_LE(m.bases[i].mark, 2 * m.bases[0].mark) << m.bases[i].name;
        EXPECT_LE(m.arrive_cut[i].frames, 2 * m.arrive_cut[0].frames) << m.bases[i].name;
    }
}

TEST(long_ebb_speed, with_the_fast_setting_the_farthest_base_is_reached_in_under_30_seconds) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto m = measure("Fast setting (ship_speed_percent 1150)", "starspeed_long_ebb_speed_on",
                           [](fight_world& w) { with_ship_speed(w, fast); });
    if (report)
        print(m);
    expect_figures(m, switch_on);
    // (And by at most 234 units at 1150.)
    EXPECT_EQ(most_short_by(m), 234);
    // The farthest base's middle is passed at full throttle from rest in under 30 seconds, as was
    // asked of the setting (Lectern's, 92,000 units off, in about 25), and no docking mark takes
    // longer than that middle.
    const auto farthest_middle = *std::ranges::max_element(m.pass_middle);
    const auto farthest_mark = *std::ranges::max_element(m.pass_mark);
    EXPECT_LT(seconds(farthest_middle), 30.0);
    EXPECT_GT(seconds(farthest_middle), 20.0);
    EXPECT_LE(farthest_mark, farthest_middle);
    // Coming to rest there costs a few seconds more, not minutes: the thrust and the catch-up are
    // as much more as the speed is.
    for (std::size_t i = 0; i < m.bases.size(); ++i)
        EXPECT_LT(m.arrive_cut[i].frames, m.pass_mark[i] + 4 * frames_a_second) << m.bases[i].name;
}

TEST(long_ebb_speed,
     a_fast_tug_with_todays_thrust_cannot_come_near_30_seconds_and_what_more_thrust_gives) {
    SKIP_WITHOUT_LARGE_FILES();
    // The top speed alone (`player_speed_percent` raised to the same top, the thrust and the
    // catch-up as they are), then with more thrust and the catch-up as strong as the thrust, then
    // with the retro thrusters that burn off the speed along the nose with the assist off.
    const int top_only = 125 * fast / 100;
    const auto only = [&](fight_world& w) { w.player_speed_percent = top_only; };
    const auto m1 = measure("Top speed alone (player_speed_percent 1437)",
                            "starspeed_long_ebb_speed_top", only);
    std::vector<measured> more;
    for (const int k : {2, 4, 8, 16})
        more.push_back(measure("Top speed alone and thrust x" + std::to_string(k) +
                                   ", catch-up as strong as the thrust",
                               "starspeed_long_ebb_speed_more", [&](fight_world& w) {
                                   only(w);
                                   w.thrust_accel *= k;
                                   w.throttle_catch_up = w.thrust_accel;
                               }));
    const auto retro = measure(
        "Top speed alone and retro thrusters (reverse_fraction 1000)",
        "starspeed_long_ebb_speed_retro",
        [&](fight_world& w) {
            only(w);
            w.reverse_fraction = 1000;
        },
        true);
    if (report) {
        print(m1);
        for (const auto& m : more)
            print(m);
        print(retro);
    }
    expect_figures(m1, top_alone);
    expect_figures(more[0], thrust_x2);
    expect_figures(more[1], thrust_x4);
    expect_figures(more[2], thrust_x8);
    expect_figures(more[3], thrust_x16);
    expect_figures(retro, retro_thrusters);
    // With today's thrust no top speed brings the farthest base in 30 seconds from rest: its middle
    // takes more than 40 even at this top speed, and the tug stops in more than a minute.
    EXPECT_GT(seconds(*std::ranges::max_element(m1.pass_middle)), 40.0);
}

TEST(long_ebb_speed, with_the_fast_setting_a_stronger_brake_or_more_thrust_comes_to_rest_sooner) {
    SKIP_WITHOUT_LARGE_FILES();
    // The fast setting of the ships' percent, with the catch-up as strong as the thrust (it is half
    // of it), and with twice the thrust as well.
    const auto strong = measure("Fast setting and catch-up as strong as the thrust",
                                "starspeed_long_ebb_speed_brake", [](fight_world& w) {
                                    with_ship_speed(w, fast);
                                    w.throttle_catch_up = w.thrust_accel;
                                });
    const auto twice = measure("Fast setting, thrust x2 and catch-up as strong as the thrust",
                               "starspeed_long_ebb_speed_twice", [](fight_world& w) {
                                   with_ship_speed(w, fast);
                                   w.thrust_accel *= 2;
                                   w.throttle_catch_up = w.thrust_accel;
                               });
    if (report) {
        print(strong);
        print(twice);
    }
    expect_figures(strong, brake_as_thrust);
    expect_figures(twice, thrust_x2_on);
}

namespace {

/// What a fight of the shipped game holds at a ships' percent: the tug's top speed and thrust, each
/// ship of the fleet's top speed and acceleration, the launched craft's numbers as the fight has
/// them, and the speed of the bolts the fleet fires.
struct fleet_reading {
    int tug_top = 0, tug_thrust = 0, catch_up = 0, gun_speed = 0, bolt_speed = 0;
    std::vector<std::array<int, 3>> ships; ///< top speed, acceleration, turn rate
    std::vector<std::array<int, 4>> craft; ///< speed, top speed, acceleration, turn rate
    std::vector<int> bolts;                ///< the speeds of the fleet's bolts
};

/// A fight of the species at `level`, flown with the ships' percent at `percent`, for as long as
/// it takes the fleet to fire `bolts_wanted` bolts.
fleet_reading read_fleet(const char* saves, int percent, int species, int level, int bolts_wanted) {
    fleet_reading out;
    play game(saves);
    game.run.change_fight_world = [percent](fight_world& w) { w.ship_speed_percent = percent; };
    EXPECT_TRUE(game.begin());
    auto screen = game.run.game->make_combat(species, level, false);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    EXPECT_NE(cockpit, nullptr);
    if (!cockpit)
        return out;
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(8);
    auto& w = wide_world_of(*cockpit);
    out.tug_top = w.bodies[0].top_speed;
    out.tug_thrust = w.thrust_of_player();
    out.catch_up = w.numbers().throttle_catch_up;
    out.gun_speed = w.env().numbers.gun_speed;
    out.bolt_speed = w.env().numbers.bolt_speed;
    for (int i = 2; i < w.count; ++i) {
        const auto& b = w.bodies[static_cast<std::size_t>(i)];
        if (b.category == 5 && b.owner >= 2)
            out.ships.push_back({b.top_speed, b.accel, b.turn_rate});
    }
    const auto& weapons = *w.env().weapons;
    for (std::size_t k = 0; k < 3; ++k)
        out.craft.push_back(
            {weapons.speed[k], weapons.top_speed[k], weapons.accel[k], weapons.turn_rate[k]});
    // The fleet's bolts are the bodies of category 1 that belong to a species and were not there
    // a tick before.
    std::vector<bool> known(static_cast<std::size_t>(w.count), true);
    for (int tick = 0; tick < 4000 && static_cast<int>(out.bolts.size()) < bolts_wanted; ++tick) {
        game.walk->run_ticks(1);
        known.resize(static_cast<std::size_t>(w.count), false);
        for (int i = 2; i < w.count; ++i) {
            const auto& b = w.bodies[static_cast<std::size_t>(i)];
            const bool bolt = b.category == 1 && b.owner >= 2 && b.owner < 0x80;
            if (bolt && !known[static_cast<std::size_t>(i)])
                out.bolts.push_back(b.speed);
            known[static_cast<std::size_t>(i)] = bolt;
        }
    }
    game.run.session->screens().pop();
    return out;
}

} // namespace

TEST(long_ebb_speed, every_class_of_ship_flies_at_the_percent_and_no_shot_or_turn_does) {
    SKIP_WITHOUT_LARGE_FILES();
    const int pace = json_of("rules/fight_world.json").at("pace_percent");
    const int times = 4;
    // The kites, the hammer with its sparks, and the skiffs (the kites fire nothing).
    for (const auto& [species, level, bolts] :
         {std::tuple{2, 0, 0}, std::tuple{3, 1, 1}, std::tuple{4, 1, 1}}) {
        SCOPED_TRACE("species " + std::to_string(species));
        const auto base =
            read_fleet("starspeed_long_ebb_speed_fleet_base", 100, species, level, bolts);
        const auto fast =
            read_fleet("starspeed_long_ebb_speed_fleet_fast", 100 * times, species, level, bolts);
        // The tug's top speed, thrust and retro catch-up...
        EXPECT_GT(base.tug_top, 0);
        EXPECT_EQ(fast.tug_top, times * base.tug_top);
        EXPECT_EQ(fast.tug_thrust, times * base.tug_thrust);
        EXPECT_EQ(fast.catch_up, times * base.catch_up);
        // ...each ship of the fleet's top speed and acceleration, not its turn...
        ASSERT_FALSE(base.ships.empty());
        ASSERT_EQ(fast.ships.size(), base.ships.size());
        for (std::size_t k = 0; k < base.ships.size(); ++k) {
            EXPECT_EQ(fast.ships[k][0], times * base.ships[k][0]) << "ship " << k;
            EXPECT_EQ(fast.ships[k][1], times * base.ships[k][1]) << "ship " << k;
            EXPECT_EQ(fast.ships[k][2], base.ships[k][2]) << "ship " << k;
        }
        // ...and each craft's speed, top speed and acceleration, not its turn.
        ASSERT_EQ(base.craft.size(), 3u);
        ASSERT_EQ(fast.craft.size(), 3u);
        for (std::size_t k = 0; k < 3; ++k) {
            for (std::size_t n = 0; n < 3; ++n)
                EXPECT_EQ(fast.craft[k][n], times * base.craft[k][n]) << "craft " << k << "/" << n;
            EXPECT_EQ(fast.craft[k][3], base.craft[k][3]) << "craft " << k;
        }
        // The guns' and the fleet's bolts fly as fast as they did.
        EXPECT_EQ(fast.gun_speed, base.gun_speed);
        EXPECT_EQ(fast.bolt_speed, base.bolt_speed);
        if (bolts > 0) {
            ASSERT_FALSE(base.bolts.empty()) << "the fleet fired no bolt";
            ASSERT_FALSE(fast.bolts.empty()) << "the fleet fired no bolt at the percent";
            EXPECT_EQ(fast.bolts.front(), base.bolts.front());
            EXPECT_EQ(base.bolts.front(), 1000 * pace / 100);
        }
    }
}

TEST(long_ebb_speed, a_fleet_ship_cut_at_the_fastest_speed_takes_its_acceleration_down_with_it) {
    SKIP_WITHOUT_LARGE_FILES();
    // 5000 percent: a skiff's 575 is 57,500 at a pace of 200, past what a ship's top speed may be.
    const int pace = json_of("rules/fight_world.json").at("pace_percent");
    const auto fast = read_fleet("starspeed_long_ebb_speed_fleet_cut", 5000, 4, 1, 0);
    ASSERT_FALSE(fast.ships.empty());
    const long long top = 575LL * 50 * pace / 100;
    const long long accel = 14LL * 50 * pace / 100;
    ASSERT_GT(top, 32767);
    for (const auto& ship : fast.ships) {
        EXPECT_EQ(ship[0], 32767);
        EXPECT_EQ(ship[1], accel * 32767 / top);
    }
}

TEST(long_ebb_speed, the_shipped_setting_is_100_and_the_speed_reports_fast_setting_is_1150) {
    SKIP_WITHOUT_LARGE_FILES();
    // The rules file says 100, as the report does ("`ship_speed_percent` of `rules/
    // fight_world.json` (100 as shipped: off)"); the report's fast setting is the 1150 the tests of
    // the fast regime put on (`fast_ship_speed`).
    EXPECT_EQ(json_of("rules/fight_world.json").at("ship_speed_percent"), 100);
    EXPECT_EQ(the_reports_number("`ship_speed_percent` of `rules/fight_world.json` ("), "100");
    EXPECT_EQ(the_reports_number("The fast setting is `ship_speed_percent` "),
              std::to_string(fast_ship_speed));
    EXPECT_EQ(fast_ship_speed, 1150);
    // And the report's headline numbers for the fast setting are the ones it measures: the tug's
    // top speed of 2,069 speed units, 161.6 m/s, and the farthest dock in 19.4 seconds
    // (Lectern's mark).
    const auto text = text_of("tools/speed_report.md");
    EXPECT_NE(text.find("2,069"), std::string::npos);
    EXPECT_NE(text.find("161.6"), std::string::npos);
    EXPECT_EQ(switch_on[0], 2069);
    EXPECT_EQ(switch_on[1], 1472) << "the thrust at the pace of 200";
    EXPECT_NEAR(switch_on[0] * 1.875 / units_a_metre, 161.6, 0.05);
    EXPECT_NEAR(seconds(static_cast<int>(switch_on[18])), 19.4,
                0.05); // (Lectern's mark: 291 frames)
}

namespace {

/// How many ships of `species` the fight's table holds.
int ships_in_the_table(const games::screens::combat_screen& cockpit, int species) {
    int found = 0;
    for (int i = 2; i < cockpit.sim().count(); ++i)
        found += cockpit.sim().at(i).category == 5 && cockpit.sim().at(i).owner == species;
    return found;
}

/// A new game's fight against `species` at `level` at the fast setting of the ships' speed, on top
/// of the session and a second old.
struct fast_fight {
    explicit fast_fight(const char* saves) : game(saves) { at_the_fast_ship_speed(game.run); }

    ::testing::AssertionResult open(int species, int level) {
        if (auto ok = game.begin(); !ok)
            return ok;
        if (game.run.host->data().fight_world.ship_speed_percent != fast_ship_speed)
            return ::testing::AssertionFailure() << "the game is not at the fast speed";
        auto screen = game.run.game->make_combat(species, level, false);
        cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!cockpit)
            return ::testing::AssertionFailure() << "the fight is not a cockpit";
        watching = cockpit->watch();
        game.run.session->screens().push(std::move(screen));
        game.walk->run_ticks(70);
        return ::testing::AssertionSuccess();
    }

    play game;
    games::screens::combat_screen* cockpit = nullptr;
    std::weak_ptr<games::screens::combat_screen* const> watching;
};

/// A fleet's fight at the fast speed is started, with its ships in the table, won (the fleet is
/// taken out of the fight and the fight ends as won), and lost (the tug's hull is gone and she
/// breaks up).
void smoke(const char* saves, int species, int level, int ships) {
    {
        fast_fight fight((std::string(saves) + "_won").c_str());
        ASSERT_TRUE(fight.open(species, level));
        ASSERT_EQ(ships_in_the_table(*fight.cockpit, species), ships)
            << "the fleet is in the fight";
        EXPECT_EQ(fight.cockpit->sim().status().phase, 2) << "and the fight is on";
        auto& world = wide_world_of(*fight.cockpit);
        for (int i = world.count - 1; i >= 2; --i)
            if (world.bodies[static_cast<std::size_t>(i)].category == 5 &&
                world.bodies[static_cast<std::size_t>(i)].owner == species)
                world.remove(i);
        bool won = false;
        for (int t = 0; t < 600 && !won && !fight.watching.expired(); ++t) {
            fight.game.walk->run_ticks(1);
            won = !fight.watching.expired() && fight.cockpit->won();
        }
        EXPECT_TRUE(won || fight.watching.expired()) << "the fight is won";
    }
    {
        fast_fight fight((std::string(saves) + "_lost").c_str());
        ASSERT_TRUE(fight.open(species, level));
        const_cast<games::combat::declared_ship&>(*fight.cockpit->ship_model().declared()).hull = 0;
        fight.game.walk->run_ticks(8);
        EXPECT_TRUE(fight.cockpit->exploding()) << "the tug breaks up";
        // (She is taken off before she ends the game.)
        fight.game.run.session->screens().pop();
    }
}

} // namespace

// Smoke tests of the fights at the fast setting: each fleet is in its fight, which can be won and
// lost. How long they take and what they cost is not asked here: the fights are not rebalanced
// for the fast setting (which is why the game ships at 100), and the pilot of the pacing tests
// does not bring the hammers' or the skiffs' fight to an end in three minutes at it (the kites'
// it does: see the test after).
TEST(long_ebb_speed, the_kites_fight_is_started_won_and_lost_at_the_fast_speed) {
    SKIP_WITHOUT_LARGE_FILES();
    smoke("starspeed_long_ebb_speed_fight_kites", 2, 1, 2);
}

TEST(long_ebb_speed, the_hammers_fight_is_started_won_and_lost_at_the_fast_speed) {
    SKIP_WITHOUT_LARGE_FILES();
    smoke("starspeed_long_ebb_speed_fight_hammers", 3, 1, 3);
}

TEST(long_ebb_speed, the_skiffs_fight_is_started_won_and_lost_at_the_fast_speed) {
    SKIP_WITHOUT_LARGE_FILES();
    smoke("starspeed_long_ebb_speed_fight_skiffs", 4, 1, 3);
}

TEST(long_ebb_speed, the_pilot_wins_the_kites_fight_at_the_fast_speed_by_shooting) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_speed_pilot_kites");
    at_the_fast_ship_speed(game.run);
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(game.run.host->data().fight_world.ship_speed_percent, fast_ship_speed);
    game.run.host->random().seed(1);
    auto screen = game.run.game->make_combat(2, 1, false);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    ASSERT_NE(cockpit, nullptr);
    game.run.session->screens().push(std::move(screen));
    const auto r = fly_cockpit(*game.walk, cockpit, 2, 1, 1);
    EXPECT_GT(r.ships, 0) << "the fleet is in the fight";
    EXPECT_GT(r.shots, 0) << "the pilot shoots";
    EXPECT_TRUE(r.won) << "ended in " << r.seconds() << " s, timed out: " << r.timed_out;
}
