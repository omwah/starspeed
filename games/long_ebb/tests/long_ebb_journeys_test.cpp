// The Long Ebb played through by its journeys: each ending reached by the shortest honest route the
// game's own rules allow (the days and the fuel the legs cost are read from the game as it flies
// them), and Harbour arrived at on the days of the run. Every step goes through the chart, the
// drive, the talks and the trade page as a player does; what a test puts in place by hand is said
// where it is done.
//
// Set EBB_JOURNEY_REPORT to have each route written to stderr as a table, and LONG_EBB_SHOTS to a
// folder to have the arrivals at Harbour kept as pictures.
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/travel.h"
#include "games/common/combat/ship_model.h"
#include "games/common/hooks/ending_rules.h"
#include "games/common/hooks/world_events.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_story.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iostream>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
namespace story = games::long_ebb::story;

/// The systems of the cluster, by their place in its file.
enum system_number { harbour, margin, lectern, anvil, slag, shepherd, lowwater };

const char* const system_names[] = {"Harbour", "Margin",   "Lectern", "Anvil",
                                    "Slag",    "Shepherd", "Lowwater"};

constexpr int tank = 360, burn_a_leg = 40, days_a_leg = 2, last_day = 40;

/// The legs a journey between two systems takes: one for each started sixty units, and one at
/// least (the game's own rule, `travel.legs` of its script).
int legs_between(play& game, int a, int b) {
    if (a < 0 || b < 0)
        return 0;
    const auto& p = game.info(a);
    const auto& q = game.info(b);
    const int distance = games::common::system_distance(p.x - q.x, p.y - q.y, p.z - q.z);
    return std::max(1, (distance + 59) / 60);
}

/// Where the tug is, as the system's place in the cluster's file (-1: between systems).
int tug_at(play& game) {
    const auto system = game.run.game->world().get<games::location>(game.player()).system;
    if (system == entt::null || !game.run.game->world().valid(system))
        return -1;
    return game.run.game->world().get<games::star_system_info>(system).index;
}

/// A system's name (the place a journey that a fight cut was at is "in flight").
const char* name_of(int system) {
    return system < 0 ? "(in flight)" : system_names[system];
}

/// The legs flown one after another, with what each cost.
struct tour {
    struct row {
        int from, to, legs, days, fuel;
    };
    explicit tour(play& g) : game(g) {}

    /// Flies to the system through the chart, and notes the days and the fuel the journey took.
    ::testing::AssertionResult go(int to) {
        const int from = tug_at(game);
        const auto day = game.var("mod.long-ebb.day");
        const int fuel = game.fuel();
        if (auto flown = game.fly_to(to); !flown)
            return flown;
        notes.push_back({from, to, legs_between(game, from, to),
                         static_cast<int>(game.var("mod.long-ebb.day") - day), fuel - game.fuel()});
        return ::testing::AssertionSuccess();
    }
    /// Notes a journey flown some other way (the one a fight cut).
    void note(int from, int to, std::int64_t day, int fuel) {
        notes.push_back({from, to, legs_between(game, from, to),
                         static_cast<int>(game.var("mod.long-ebb.day") - day), fuel - game.fuel()});
    }

    int days() const {
        int sum = 0;
        for (const auto& n : notes)
            sum += n.days;
        return sum;
    }
    int fuel_used() const {
        int sum = 0;
        for (const auto& n : notes)
            sum += n.fuel;
        return sum;
    }
    /// Writes the route as a table where the environment asks for it.
    void report(const char* title) const {
        if (!std::getenv("EBB_JOURNEY_REPORT"))
            return;
        std::cerr << "== " << title << "\n";
        for (const auto& n : notes)
            std::cerr << "  " << name_of(n.from) << " -> " << name_of(n.to) << ": " << n.legs
                      << " legs (by distance), " << n.days << " days, fuel " << n.fuel << "\n";
        std::cerr << "  total " << days() << " days, fuel " << fuel_used() << ", day "
                  << game.var("mod.long-ebb.day") << ", tank " << game.fuel() << "\n";
    }

    play& game;
    std::vector<row> notes;
};

/// The game's cockpit that is on top of the screens, if there is one.
games::screens::combat_screen* cockpit_of(play& game) {
    return dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
}

/// A talk with the Warden at Harbour that fills the tank, then leaves.
::testing::AssertionResult refuel(play& game) {
    if (!game.talk_with(5))
        return ::testing::AssertionFailure() << "the Warden's talk does not open";
    // (A loan brought home is remarked on first, where its call was not taken.)
    if (game.state() == "hail_first" || game.state() == "hail_second")
        if (!game.say("Go on"))
            return ::testing::AssertionFailure() << "the Warden's news is not left";
    if (auto said = game.say_all({"Fuel", "Go on", "Leave"}); !said)
        return said;
    return game.fuel() == tank ? ::testing::AssertionSuccess()
                               : ::testing::AssertionFailure() << "the tank holds " << game.fuel();
}

/// What the Vellid say at Lectern as a first talk: the tide chart for their archive carried and a
/// seed case, and their treaty with it.
::testing::AssertionResult take_the_chart_for_the_archive(play& game) {
    if (!game.talk_with(2))
        return ::testing::AssertionFailure() << "the Vellid's talk does not open";
    return game.say_all({"Go on", "We need a tide chart.", "Carry your archive out.", "Go on"});
}

/// What the Orrow say at Anvil as a first talk: a keel weld for the oath.
::testing::AssertionResult take_the_weld_for_the_oath(play& game) {
    if (!game.talk_with(3))
        return ::testing::AssertionFailure() << "the Orrow's talk does not open";
    return game.say_all(
        {"My ark is dying.", "We need a keel weld.", "I will swear.", "I swear.", "Go on"});
}

/// The Sesh at Shepherd asked for the wake line: they set the gauntlet.
::testing::AssertionResult ask_for_the_gauntlet(play& game) {
    if (!game.talk_with(4))
        return ::testing::AssertionFailure() << "the Sesh's talk does not open";
    return game.say_all({"We need a wake line.", "I will run your gauntlet.", "Go on", "Leave"});
}

/// What the gauntlet's fight cost the tug.
struct skiffs {
    bool won = false;
    int parts_lost = 0;
    double seconds = 0;
};

/// Leaves for `to` with the gauntlet waiting: the skiffs meet the tug at the end of the first leg
/// and attack, the pilot flies the fight (the same pilot the pacing tests use), and the drive is
/// started again for `to` as a player does after a fight. The tug is not mended after it.
::testing::AssertionResult run_the_gauntlet(play& game, tour& log, int to, skiffs& out) {
    const int from = tug_at(game);
    const auto day = game.var("mod.long-ebb.day");
    const int fuel = game.fuel();
    auto chart = game.run.game->make_named("chart", {});
    auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
    if (!map)
        return ::testing::AssertionFailure() << "there is no chart";
    game.run.session->screens().push(std::move(chart));
    game.walk->run_ticks(2);
    if (!map->select(game.system(to)))
        return ::testing::AssertionFailure() << "the chart does not have system " << to;
    if (!press(*game.walk, "key:return"))
        return ::testing::AssertionFailure() << "the drive does not start";
    bool fighting = false;
    for (int tick = 0; tick < 12000 && !fighting; tick += 5) {
        game.walk->run_ticks(5);
        const auto* const c = cockpit_of(game);
        fighting = c && !c->passing() && c->sim().status().phase == 2;
    }
    if (!fighting)
        return ::testing::AssertionFailure() << "the skiffs do not attack";
    auto* const fight = cockpit_of(game);
    // (A fight that costs a coil or a bell leaves two pairs that burn 55 a leg and 40 in the
    // tank on the shortest route: the chart then refuses the rest of the way with its fuel line,
    // and the journey does not go on.)
    const auto record = fly_cockpit(*game.walk, fight, 4, 0, 2);
    out.won = record.won, out.parts_lost = record.parts_lost, out.seconds = record.seconds();
    game.walk->run_ticks(240);
    press(*game.walk, "key:return");
    game.walk->run_ticks(60);
    if (!record.won)
        return ::testing::AssertionFailure() << "the fight is not won";
    // (The first leg of the journey was flown before the fight: it is one row, and the rest of the
    // way, from where the fight left the tug, is the next.)
    log.note(from, -1, day, fuel);
    const int mid_from = tug_at(game);
    const auto day_after = game.var("mod.long-ebb.day");
    const int fuel_after = game.fuel();
    auto rest = game.fly_to(to);
    if (rest)
        log.note(mid_from, to, day_after, fuel_after);
    (void)from;
    return rest;
}

/// The loans handed to the Warden: the talk at Harbour that ends the run.
::testing::AssertionResult hand_over(play& game) {
    if (!game.talk_with(5))
        return ::testing::AssertionFailure() << "the Warden's talk does not open";
    if (game.state() != "hand_over" && game.state() != "hail_aboard")
        return ::testing::AssertionFailure() << "the Warden's talk is at " << game.state();
    return game.say("Cast off.") ? ::testing::AssertionSuccess()
                                 : ::testing::AssertionFailure() << "no line to cast off";
}

} // namespace

namespace {

/// The picture of the cockpit's window is not one colour: something is drawn in it.
int colours_in_window(play& game) {
    const auto frame = json_of("layouts/cockpit.json").at("window");
    const int left = frame.at("x"), top = frame.at("y");
    const int right = left + frame.at("w").get<int>(), bottom = top + frame.at("h").get<int>();
    const auto& image = game.walk->picture();
    std::set<std::uint32_t> colours;
    for (int y = top; y < bottom && y < image.height; ++y)
        for (int x = left; x < right && x < image.width; ++x) {
            const auto at = static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                            static_cast<std::size_t>(x);
            if (image.format == content::pixel_format::rgba8) {
                const auto* p = &image.pixels[at * 4];
                colours.insert((std::uint32_t(p[0]) << 16) | (std::uint32_t(p[1]) << 8) | p[2]);
            } else {
                colours.insert(image.pixels[at]);
            }
        }
    return static_cast<int>(colours.size());
}

/// How many colours the whole picture shows.
int colours_in_picture(play& game) {
    const auto& image = game.walk->picture();
    std::set<std::uint32_t> colours;
    for (int y = 0; y < image.height; ++y)
        for (int x = 0; x < image.width; ++x) {
            const auto at = static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
                            static_cast<std::size_t>(x);
            if (image.format == content::pixel_format::rgba8) {
                const auto* p = &image.pixels[at * 4];
                colours.insert((std::uint32_t(p[0]) << 16) | (std::uint32_t(p[1]) << 8) | p[2]);
            } else {
                colours.insert(image.pixels[at]);
            }
        }
    return static_cast<int>(colours.size());
}

/// Writes the picture on top as `name`.png into the folder LONG_EBB_SHOTS names, if it names one.
void keep(play& game, const std::string& name) {
    const char* const folder = std::getenv("LONG_EBB_SHOTS");
    if (!folder)
        return;
    if (const auto png = formats::encode_png(game.walk->picture()))
        std::ofstream(std::filesystem::path(folder) / (name + ".png"), std::ios::binary)
            .write(reinterpret_cast<const char*>(png->data()),
                   static_cast<std::streamsize>(png->size()));
}

/// Whether the cockpit at Harbour that is on top shows what Harbour has: its world and sun in the
/// sky and the ark, the one solid body of the fight's space, with the window painted.
::testing::AssertionResult harbour_is_there(play& game, const std::string& when) {
    auto* const cockpit = cockpit_of(game);
    if (!cockpit)
        return ::testing::AssertionFailure()
               << when << ": no cockpit on top, but " << game.walk->screen_name();
    const auto& world = wide_world_of(*cockpit);
    if (world.sky_count() != 2)
        return ::testing::AssertionFailure() << when << ": the sky holds " << world.sky_count()
                                             << " bodies, not the world and sun";
    int solid = 0;
    for (int i = 0; i < world.count; ++i)
        solid += world.bodies[static_cast<std::size_t>(i)].category == 8;
    if (solid != 1)
        return ::testing::AssertionFailure()
               << when << ": " << solid << " bodies in the space, not the ark";
    if (colours_in_window(game) < 20)
        return ::testing::AssertionFailure()
               << when << ": the window shows " << colours_in_window(game) << " colours";
    return ::testing::AssertionSuccess();
}

} // namespace

// (It needs a skiff fight that costs no drive part: a coil or a bell gone leaves a leg that burns
// 55 with 40 in the tank at the end, and the rest of the way is refused. With the drive hit one
// time in ten, pilot 2's fight costs none.)
TEST(
    long_ebb_journeys,
    the_shortest_hand_over_is_nine_legs_eighteen_days_and_a_whole_tank_and_the_skiffs_cost_neither) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_shortest");
    ASSERT_TRUE(game.begin());
    tour log(game);
    EXPECT_EQ(game.fuel(), tank);
    EXPECT_EQ(game.var("mod.long-ebb.day"), 0);
    // Lectern: the Vellid's tide chart, for their archive carried and a seed case (one of the six
    // the tug starts with), and their treaty.
    ASSERT_TRUE(log.go(lectern));
    ASSERT_TRUE(take_the_chart_for_the_archive(game));
    ASSERT_TRUE(game.say("Leave"));
    EXPECT_EQ(game.held("tide_chart"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.day"), 4) << "the talk takes no time";
    // Anvil: the Orrow's keel weld, on the oath.
    ASSERT_TRUE(log.go(anvil));
    ASSERT_TRUE(take_the_weld_for_the_oath(game));
    ASSERT_TRUE(game.say("Leave"));
    EXPECT_EQ(game.held("keel_weld"), 1);
    // Shepherd: the Sesh's wake line is the gauntlet's wage.
    ASSERT_TRUE(log.go(shepherd));
    ASSERT_TRUE(ask_for_the_gauntlet(game));
    skiffs fought;
    ASSERT_TRUE(run_the_gauntlet(game, log, harbour, fought));
    EXPECT_EQ(game.held("wake_line"), 1);
    log.report("the shortest hand over, the gauntlet for the wake line");
    // Harbour, come to after a fight cut the way: the cockpit there shows it, and the Warden is
    // talked to.
    ASSERT_EQ(tug_at(game), harbour);
    for (int wait = 0; wait < 400 && !game.at_rest(); ++wait)
        game.walk->run_ticks(5);
    ASSERT_TRUE(game.at_rest());
    EXPECT_TRUE(harbour_is_there(game, "the arrival after the gauntlet"));
    ASSERT_TRUE(hand_over(game));
    EXPECT_EQ(game.var(story::ended_variable), 1);
    EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::handed_over));
    EXPECT_EQ(game.var(story::wronged_variable), 0);
    // Nine legs of two days: eighteen, with twenty-two days to spare; and nine legs of forty,
    // which is the tank, to the last unit. The fight on the way cost neither a leg nor a day.
    EXPECT_EQ(game.var("mod.long-ebb.day"), 18);
    EXPECT_EQ(game.fuel(), 0);
    EXPECT_EQ(log.days(), game.var("mod.long-ebb.day"));
    EXPECT_EQ(log.fuel_used(), tank - game.fuel());
}

TEST(long_ebb_journeys, every_leg_costs_two_days_and_forty_of_the_tank_and_nothing_else_does) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_legs");
    ASSERT_TRUE(game.begin());
    tour log(game);
    for (const int to : {lectern, harbour, anvil, slag, anvil, harbour}) {
        ASSERT_TRUE(log.go(to));
        if (to == harbour) {
            ASSERT_TRUE(refuel(game));
        }
    }
    for (const auto& n : log.notes) {
        EXPECT_EQ(n.days, days_a_leg * n.legs)
            << system_names[n.from] << " to " << system_names[n.to];
        EXPECT_EQ(n.fuel, burn_a_leg * n.legs)
            << system_names[n.from] << " to " << system_names[n.to];
    }
    log.report("legs");
    // Talks, a deal and a scan between journeys take no day and no fuel.
    const auto day = game.var("mod.long-ebb.day");
    const int fuel = game.fuel();
    ASSERT_TRUE(game.talk_with(5));
    ASSERT_TRUE(game.say("Leave"));
    EXPECT_EQ(game.var("mod.long-ebb.day"), day);
    ASSERT_TRUE(log.go(slag));
    const auto day_there = game.var("mod.long-ebb.day");
    const int fuel_there = game.fuel();
    ASSERT_TRUE(game.scan_here());
    EXPECT_EQ(game.var("mod.long-ebb.day"), day_there) << "a scan takes no day";
    EXPECT_EQ(game.fuel(), fuel_there);
    EXPECT_GT(day_there, day);
    EXPECT_GT(fuel, game.fuel());
}

TEST(long_ebb_journeys,
     the_vellid_orrow_and_sesh_each_take_the_ark_in_by_the_fourth_day_or_soon_after) {
    SKIP_WITHOUT_LARGE_FILES();
    {
        play game("starspeed_long_ebb_journeys_shelter_vellid");
        ASSERT_TRUE(game.begin());
        tour log(game);
        ASSERT_TRUE(log.go(lectern));
        ASSERT_TRUE(take_the_chart_for_the_archive(game));
        ASSERT_TRUE(game.say("Shelter the ark."));
        ASSERT_TRUE(game.say("Yes. Take us in."));
        EXPECT_EQ(game.var(story::ended_variable), 1);
        EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::sheltered));
        EXPECT_EQ(game.var("ebb.sheltered_by"), 2);
        EXPECT_EQ(game.var("mod.long-ebb.day"), 4);
        EXPECT_EQ(game.fuel(), tank - 2 * burn_a_leg);
        EXPECT_EQ(game.walk->screen_name(), "ending");
        log.report("sheltered by the Vellid");
    }
    {
        play game("starspeed_long_ebb_journeys_shelter_orrow");
        ASSERT_TRUE(game.begin());
        tour log(game);
        ASSERT_TRUE(log.go(anvil));
        ASSERT_TRUE(take_the_weld_for_the_oath(game));
        ASSERT_TRUE(game.say("Shelter the ark."));
        ASSERT_TRUE(game.say("Yes. Take us in."));
        EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::sheltered));
        EXPECT_EQ(game.var("ebb.sheltered_by"), 3);
        EXPECT_EQ(game.var("mod.long-ebb.day"), 4);
        EXPECT_EQ(game.walk->screen_name(), "ending");
        log.report("sheltered by the Orrow");
    }
    {
        // The Sesh take no one in who has not run their gauntlet: the wake line and the treaty
        // the even talk brings. Shepherd, the skiffs on the way home, and Shepherd again.
        play game("starspeed_long_ebb_journeys_shelter_sesh");
        ASSERT_TRUE(game.begin());
        tour log(game);
        ASSERT_TRUE(log.go(shepherd));
        ASSERT_TRUE(ask_for_the_gauntlet(game));
        skiffs fought;
        ASSERT_TRUE(run_the_gauntlet(game, log, harbour, fought));
        ASSERT_TRUE(log.go(shepherd));
        ASSERT_TRUE(game.talk_with(4));
        ASSERT_TRUE(game.say("Then we are even."));
        ASSERT_TRUE(game.say("Go on"));
        ASSERT_TRUE(game.say("Shelter the ark."));
        ASSERT_TRUE(game.say("Yes. Take us in."));
        EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::sheltered));
        EXPECT_EQ(game.var("ebb.sheltered_by"), 4);
        EXPECT_EQ(game.walk->screen_name(), "ending");
        log.report("sheltered by the Sesh");
    }
}

TEST(long_ebb_journeys, the_sesh_tent_opens_the_trade_page_and_a_player_buys_and_sells_there) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_sesh_tent");
    ASSERT_TRUE(game.begin());
    tour log(game);
    ASSERT_TRUE(log.go(shepherd));
    ASSERT_NE(game.talk_with(4), nullptr);
    ASSERT_EQ(game.state(), "tent") << "planet-side, the Sesh meet the tug in the tent";
    ASSERT_TRUE(game.say("Trade"));
    auto* const page =
        dynamic_cast<games::screens::original_trade_screen*>(game.run.session->screens().top());
    ASSERT_NE(page, nullptr) << "Trade opens the page; the top is " << game.walk->screen_name();
    game.run.session->screens().pop();
    game.walk->run_ticks(2);
    // The Sesh buy a seed case (2) and sell a gnat (2): a case for a gnat is a fair deal; the
    // page is opened as the tent opens it, by the species.
    const int cases = game.held("seed_case"), gnats = game.held("gnat");
    ASSERT_GE(cases, 1);
    EXPECT_TRUE(game.deal(4, "", {"seed_case"}, {"gnat"})) << "a sale to the Sesh";
    EXPECT_EQ(game.held("seed_case"), cases - 1);
    EXPECT_EQ(game.held("gnat"), gnats + 1);
    EXPECT_TRUE(game.deal(4, "", {"fore_screen"}, {"gnat", "gnat"})) << "a purchase from the Sesh";
    EXPECT_EQ(game.held("gnat"), gnats + 3);
}

TEST(long_ebb_journeys, flying_to_and_fro_alone_runs_the_days_out_at_the_twentieth_leg) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_deadline");
    ASSERT_TRUE(game.begin());
    tour log(game);
    // Harbour and Shepherd, two legs each way, the tank filled at each coming home: five round
    // trips are twenty legs, which is forty days.
    for (int round = 0; round < 5; ++round) {
        ASSERT_TRUE(log.go(shepherd)) << round;
        EXPECT_EQ(game.var(story::ended_variable), 0)
            << "the run goes on at day " << game.var("mod.long-ebb.day");
        ASSERT_TRUE(log.go(harbour)) << round;
        if (round < 4) {
            EXPECT_EQ(game.var(story::ended_variable), 0);
            ASSERT_TRUE(refuel(game));
        }
    }
    log.report("to and fro to the deadline");
    EXPECT_EQ(game.var("mod.long-ebb.day"), last_day);
    EXPECT_EQ(game.var(story::ended_variable), 1);
    EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::deadline));
    EXPECT_EQ(game.walk->screen_name(), "ending") << "the arrival at Harbour shows the ending";
    EXPECT_EQ(log.days(), last_day);
}

TEST(long_ebb_journeys,
     a_tug_given_up_in_the_pod_in_a_fight_is_lost_and_the_run_ends_on_the_last_day) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_lost");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(shepherd));
    const auto day = game.var("mod.long-ebb.day");
    // A fleet of the Orrow's hammers meets the tug, which sits still for half a minute (it is not
    // flown), and the pilot leaves it in the pod: Escape with a Shift held.
    auto screen = game.run.game->make_combat(3, 1, true);
    ASSERT_NE(dynamic_cast<games::screens::combat_screen*>(screen.get()), nullptr);
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(70 * 30);
    ASSERT_TRUE(press_with(*game.walk, "key:left_shift", "key:escape"));
    std::string seen;
    for (int tick = 0; tick < 70 * 150 && game.walk->screen_name() != "ending"; tick += 35) {
        game.walk->run_ticks(35);
        const auto name = game.walk->screen_name();
        if (seen.find(name) == std::string::npos)
            seen += name + " ";
    }
    EXPECT_EQ(game.var(story::ended_variable), 1) << "screens seen: " << seen;
    EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::lost))
        << "screens seen: " << seen;
    EXPECT_EQ(game.var("mod.long-ebb.day"), last_day) << "the pod comes home on the last day";
    EXPECT_GT(last_day, day);
    EXPECT_EQ(game.walk->screen_name(), "ending") << "screens seen: " << seen;
    EXPECT_EQ(tug_at(game), harbour);
}

namespace {

/// Brings the tug to Harbour on day `arrival` from `from`: it flies to `from` first as a player
/// does, the day is then put to what makes the way home end on `arrival` (by the game's own
/// variable), and the way home is flown through the chart. False if the drive does not go.
::testing::AssertionResult arrive_at_harbour(play& game, int from, int arrival) {
    if (tug_at(game) != from) {
        // (The way out is flown early in the run: the day is put back first.)
        game.vars()["mod.long-ebb.day"] = 2;
        if (auto there = game.fly_to(from); !there)
            return there;
    }
    game.vars()["mod.long-ebb.day"] = arrival - days_a_leg * legs_between(game, from, harbour);
    return game.fly_to(harbour);
}

} // namespace

TEST(long_ebb_journeys, harbour_at_the_start_shows_its_world_the_ark_and_the_warden) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_harbour_start");
    ASSERT_TRUE(game.run.start());
    game.walk = std::make_unique<games::headless_run>(*game.run.session);
    ASSERT_TRUE(through_the_title(*game.walk));
    ASSERT_TRUE(new_game(*game.walk));
    ASSERT_EQ(game.walk->screen_name(), "room.bridge");
    // The Warden's first talk is left by its way out and the bridge by Escape, to the cockpit at
    // Harbour, which is looked at as it stands.
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    EXPECT_EQ(game.var("mod.long-ebb.day"), 0);
    ASSERT_EQ(tug_at(game), harbour);
    EXPECT_TRUE(harbour_is_there(game, "day 0"));
    keep(game, "harbour_day_00");
    for (int wait = 0; wait < 400 && !game.at_rest(); ++wait)
        game.walk->run_ticks(5);
    ASSERT_TRUE(game.at_rest());
    EXPECT_TRUE(harbour_is_there(game, "day 0, at rest"));
    ASSERT_TRUE(game.probe());
    EXPECT_EQ(game.walk->screen_name(), "system_view");
    game.run.session->screens().pop();
    game.walk->run_ticks(10);
    ASSERT_TRUE(game.talk_with(5));
    EXPECT_EQ(game.state(), "status");
}

TEST(long_ebb_journeys, the_warden_sends_the_pilot_off_by_name_as_the_talk_is_left) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_named");
    ASSERT_TRUE(game.begin());
    const auto said = [&] {
        std::string all;
        if (const auto* const talk = game.talk())
            for (const auto& line : talk->transcript())
                all += line.text + " ";
        return all;
    };
    const std::string whole = "Bring her home whole, ";
    const std::string fortune = "May the prophets show you fortune,";
    // With one loan aboard, then with two.
    const std::vector<std::pair<const char*, const char*>> loans{{"tide_chart", "farewell_one"},
                                                                 {"keel_weld", "farewell_two"}};
    for (const auto& [loan, state] : loans) {
        game.view().cargo().add(game.item(loan), 1);
        ASSERT_NE(game.talk_with(5), nullptr) << loan;
        EXPECT_EQ(game.state(), "status");
        EXPECT_EQ(said().find(whole), std::string::npos) << said();
        EXPECT_EQ(said().find(fortune), std::string::npos) << said();
        ASSERT_TRUE(game.say("Leave"));
        EXPECT_EQ(game.state(), state);
        EXPECT_NE(said().find(std::string(state) == "farewell_one" ? whole : fortune),
                  std::string::npos)
            << said();
        EXPECT_EQ(said().find("{pilot}"), std::string::npos) << said();
        ASSERT_TRUE(game.say("Go on"));
        EXPECT_EQ(game.talk(), nullptr) << loan;
    }
}

TEST(long_ebb_journeys,
     harbour_arrived_at_before_the_last_day_is_never_blank_whatever_the_way_home) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_harbour_arrivals");
    ASSERT_TRUE(game.begin());
    // Each system that can send the tug home on the days named (Margin cannot send it after the
    // twenty-eighth, nor Lowwater after the fourteenth: the drive is stilled there, which the
    // refusals below show). The tank is filled at Harbour between the journeys.
    struct way {
        int from;
        std::vector<int> days;
    };
    const std::vector<way> ways{{margin, {10, 20, 27}},           {lectern, {10, 20, 36, 38, 39}},
                                {anvil, {10, 20, 36, 38, 39}},    {slag, {10, 20, 36, 38, 39}},
                                {shepherd, {10, 20, 36, 38, 39}}, {lowwater, {10, 13}}};
    for (const auto& [from, days] : ways)
        for (const int arrival : days) {
            const auto when =
                std::string("from ") + system_names[from] + " on day " + std::to_string(arrival);
            ASSERT_TRUE(arrive_at_harbour(game, from, arrival)) << when;
            EXPECT_EQ(game.var("mod.long-ebb.day"), arrival) << when;
            EXPECT_EQ(game.var(story::ended_variable), 0) << when;
            ASSERT_TRUE(game.at_rest()) << when << " on top: " << game.walk->screen_name();
            EXPECT_TRUE(harbour_is_there(game, when));
            if (from == shepherd || from == margin)
                keep(game, "harbour_" + std::to_string(arrival) + "_from_" + system_names[from]);
            // The probe brings the system's page, and the Warden's talk opens.
            ASSERT_TRUE(game.probe()) << when;
            EXPECT_GE(colours_in_picture(game), 30) << when << ": the page of Harbour is blank";
            if (from == shepherd && (arrival == 38 || arrival == 39))
                keep(game, "harbour_page_" + std::to_string(arrival));
            game.run.session->screens().pop();
            game.walk->run_ticks(10);
            ASSERT_TRUE(game.talk_with(5)) << when;
            EXPECT_EQ(game.state(), "status") << when;
            ASSERT_TRUE(game.say("Fuel")) << when;
            ASSERT_TRUE(game.say("Go on")) << when;
            ASSERT_TRUE(game.say("Leave")) << when;
            EXPECT_EQ(game.fuel(), tank) << when;
        }
}

TEST(long_ebb_journeys,
     harbour_on_the_last_day_shows_the_ending_from_every_system_that_can_send_the_tug) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const int from : {lectern, anvil, slag, shepherd}) {
        play game((std::string("starspeed_long_ebb_journeys_harbour_last_") + system_names[from])
                      .c_str());
        ASSERT_TRUE(game.begin());
        ASSERT_TRUE(arrive_at_harbour(game, from, last_day)) << system_names[from];
        EXPECT_EQ(game.var(story::ended_variable), 1) << system_names[from];
        EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::deadline));
        EXPECT_EQ(game.walk->screen_name(), "ending") << system_names[from];
        keep(game, std::string("harbour_40_from_") + system_names[from]);
    }
}

TEST(long_ebb_journeys, margin_cannot_send_the_tug_home_once_its_day_is_close) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_stilled");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(margin));
    game.vars()["mod.long-ebb.day"] = 29; // (Margin drowns on 30: a day of grace is left)
    EXPECT_FALSE(game.fly_to(harbour)) << "the drive is stilled at Margin on day 29";
    EXPECT_EQ(tug_at(game), margin);
}

TEST(long_ebb_journeys, a_jump_home_that_ends_on_or_after_the_last_day_is_warned_of_and_goes) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_late_home");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(shepherd));
    game.vars()["mod.long-ebb.day"] = 38; // (two legs home: day 42)
    auto view = game.view();
    // Harbour has no day it drowns on, so the rule that refuses a jump past a system's day has
    // nothing to say, and the jump is let go: the run ends on the arrival.
    EXPECT_EQ(story::refuse_journey(view, game.system(shepherd), game.system(harbour), 2), "");
    EXPECT_EQ(story::warning_at(view, game.system(harbour)), "");
    // It is warned of: the Ebb will be there first. The days of the arrival decide.
    const std::string words = "WARNING: the Ebb will be here before you.";
    for (const auto& [day, legs, warned] : {std::tuple{34, 2, false},
                                            {35, 2, false},
                                            {36, 2, true},
                                            {37, 2, true},
                                            {38, 2, true},
                                            {37, 1, false},
                                            {38, 1, true},
                                            {39, 1, true},
                                            {39, 3, true},
                                            {0, 1, false}}) {
        game.vars()["mod.long-ebb.day"] = day;
        EXPECT_EQ(story::journey_note(view, game.system(shepherd), game.system(harbour), legs),
                  warned ? words : "")
            << "day " << day << ", " << legs << " legs: arrival on day " << day + 2 * legs;
    }
}

TEST(long_ebb_journeys, the_chart_warns_of_a_late_arrival_in_its_bar_and_the_drive_goes_on) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_late_bar");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(legs_between(game, harbour, shepherd), 2);
    const std::string words = "WARNING: the Ebb will be here before you.";
    for (const auto& [day, warned] : {std::pair{34, false}, {35, false}, {36, true}, {38, true}}) {
        game.vars()["mod.long-ebb.day"] = day;
        auto chart = game.run.game->make_named("chart", {});
        auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
        ASSERT_NE(map, nullptr);
        game.run.session->screens().push(std::move(chart));
        game.walk->run_ticks(2);
        ASSERT_TRUE(map->select(game.system(shepherd)));
        game.walk->run_ticks(2);
        EXPECT_EQ(map->bar_line() == words, warned) << "day " << day << ": " << map->bar_line();
        if (!warned) {
            EXPECT_TRUE(map->bar_line().starts_with("Shepherd")) << map->bar_line();
        }
        game.run.session->screens().pop();
        game.walk->run_ticks(2);
    }
    // The jump still goes, and the cockpit's drive says it as it starts.
    game.vars()["mod.long-ebb.day"] = 36;
    auto chart = game.run.game->make_named("chart", {});
    auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
    ASSERT_NE(map, nullptr);
    game.run.session->screens().push(std::move(chart));
    game.walk->run_ticks(2);
    ASSERT_TRUE(map->select(game.system(shepherd)));
    ASSERT_TRUE(press(*game.walk, "key:return"));
    ASSERT_TRUE(skip_scenes(*game.walk)); // (the first departure from Harbour)
    game.walk->run_ticks(6);
    ASSERT_NE(cockpit_of(game), nullptr) << "the drive starts: " << game.walk->screen_name();
    EXPECT_TRUE(cockpit_of(game)->driving());
    EXPECT_EQ(cockpit_of(game)->banner(), words);
}

TEST(long_ebb_journeys,
     a_jump_the_tank_cannot_pay_is_refused_on_the_chart_before_the_drive_starts) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_unpaid");
    ASSERT_TRUE(game.begin());
    const int cost = burn_a_leg * legs_between(game, harbour, shepherd);
    ASSERT_GE(cost, 2 * burn_a_leg) << "the way to Shepherd is two legs";
    const auto day = game.var("mod.long-ebb.day");
    for (const int held : {0, 1, cost - 1}) {
        game.run.game->world().get<games::trade::ship_cargo>(game.player()).fuel = held;
        auto chart = game.run.game->make_named("chart", {});
        auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
        ASSERT_NE(map, nullptr);
        game.run.session->screens().push(std::move(chart));
        game.walk->run_ticks(2);
        ASSERT_TRUE(map->select(game.system(shepherd)));
        ASSERT_TRUE(press(*game.walk, "key:return"));
        game.walk->run_ticks(10);
        EXPECT_EQ(game.walk->screen_name(), "chart") << "fuel " << held << ": no drive spins up";
        EXPECT_EQ(map->status(), "Not enough fuel to cross.") << "fuel " << held;
        EXPECT_EQ(game.fuel(), held) << "nothing is spent";
        EXPECT_EQ(tug_at(game), harbour);
        EXPECT_EQ(game.var("mod.long-ebb.day"), day);
        ASSERT_TRUE(press(*game.walk, "key:escape"));
        game.walk->run_ticks(10);
    }
    // With the whole cost aboard the tug jumps as before and arrives with the tank empty.
    game.run.game->world().get<games::trade::ship_cargo>(game.player()).fuel = cost;
    ASSERT_TRUE(game.fly_to(shepherd));
    EXPECT_EQ(game.fuel(), 0);
}

TEST(long_ebb_journeys,
     a_tug_dry_between_the_stars_loads_to_open_space_and_the_pod_is_its_way_home) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_dry");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(anvil));
    // The state of a tug that ran dry on its way: at no system, the tank empty.
    game.run.game->world().get<games::location>(game.player()).system = entt::null;
    game.run.game->world().get<games::trade::ship_cargo>(game.player()).fuel = 0;
    const auto file = game.run.game->save_file_named("dry");
    ASSERT_TRUE(game.run.game->save_to(file));
    auto loaded = game.run.game->load_from(file);
    ASSERT_TRUE(loaded);
    game.run.session->screens().push(std::move(*loaded));
    game.walk->run_ticks(60);
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    EXPECT_EQ(tug_at(game), -1);
    EXPECT_EQ(game.fuel(), 0);
    ASSERT_NE(cockpit_of(game), nullptr);
    EXPECT_EQ(wide_world_of(*cockpit_of(game)).sky_count(), 0) << "open space has no sky bodies";
    // A hail buoy goes out and nothing answers: no page comes.
    ASSERT_TRUE(press(*game.walk, "key:p"));
    game.walk->run_ticks(300);
    EXPECT_EQ(game.walk->screen_name(), "cockpit");
    // The pod is the way out: it ends the run, lost, and the tug comes home on the last day.
    ASSERT_TRUE(press_with(*game.walk, "key:left_shift", "key:escape"));
    for (int tick = 0; tick < 70 * 150 && game.walk->screen_name() != "ending"; tick += 35)
        game.walk->run_ticks(35);
    EXPECT_EQ(game.walk->screen_name(), "ending");
    EXPECT_EQ(game.var(story::ended_by_variable), static_cast<int>(story::ended_by::lost));
}

TEST(long_ebb_journeys, go_at_the_system_the_tug_is_in_does_nothing_until_another_is_chosen) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_same_system");
    ASSERT_TRUE(game.begin());
    const int before = game.fuel();
    const auto day = game.var("mod.long-ebb.day");
    auto chart = game.run.game->make_named("chart", {});
    auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
    ASSERT_NE(map, nullptr);
    game.run.session->screens().push(std::move(chart));
    game.walk->run_ticks(2);
    ASSERT_TRUE(map->select(game.system(harbour)));
    ASSERT_TRUE(press(*game.walk, "key:return"));
    game.walk->run_ticks(10);
    EXPECT_EQ(game.walk->screen_name(), "chart") << "no drive spins up and no page opens";
    EXPECT_EQ(map->status(), "The tug is already there.");
    EXPECT_EQ(game.fuel(), before);
    EXPECT_EQ(game.var("mod.long-ebb.day"), day);
    EXPECT_EQ(tug_at(game), harbour);
    // Another system is chosen, and the jump goes as before.
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    game.walk->run_ticks(10);
    ASSERT_TRUE(game.fly_to(margin));
    EXPECT_EQ(tug_at(game), margin);
}

namespace {

/// The cockpit on top, with the chart's chosen system put to `index` (the drive key goes where the
/// chart's cursor was left) and the drive key pressed.
games::screens::combat_screen* press_the_drive(play& game, int index) {
    game.vars()["chart.selected"] = index + 1;
    if (!press(*game.walk, "key:j"))
        return nullptr;
    game.walk->run_ticks(10);
    return cockpit_of(game);
}

} // namespace

TEST(long_ebb_journeys,
     the_drive_key_in_the_cockpit_refuses_what_the_chart_refuses_and_goes_when_paid) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_drive_key");
    ASSERT_TRUE(game.begin());
    if (!cockpit_of(game)) { // (the first talk leaves the chart a key from the cockpit)
        ASSERT_TRUE(press(*game.walk, "key:escape"));
        game.walk->run_ticks(10);
    }
    ASSERT_NE(cockpit_of(game), nullptr) << game.walk->screen_name();
    const int cost = burn_a_leg * legs_between(game, harbour, shepherd);
    const auto day = game.var("mod.long-ebb.day");
    auto& cargo = game.run.game->world().get<games::trade::ship_cargo>(game.player());
    // At Harbour with Harbour chosen: nothing starts, nothing is spent.
    auto* cockpit = press_the_drive(game, harbour);
    ASSERT_NE(cockpit, nullptr);
    EXPECT_EQ(cockpit->banner(), "The tug is already there.");
    EXPECT_FALSE(cockpit->driving());
    EXPECT_EQ(game.fuel(), tank);
    EXPECT_EQ(game.var("mod.long-ebb.day"), day);
    EXPECT_EQ(tug_at(game), harbour);
    // Too little fuel for the journey: the fuel line, the same way.
    for (const int held : {0, 1, cost - 1}) {
        cargo.fuel = held;
        cockpit = press_the_drive(game, shepherd);
        ASSERT_NE(cockpit, nullptr) << "fuel " << held << ", on top: " << game.walk->screen_name();
        EXPECT_EQ(cockpit->banner(), "Not enough fuel to cross.") << "fuel " << held;
        EXPECT_FALSE(cockpit->driving()) << "fuel " << held;
        EXPECT_EQ(game.fuel(), held);
        EXPECT_EQ(game.var("mod.long-ebb.day"), day);
        EXPECT_EQ(tug_at(game), harbour);
        game.walk->run_ticks(70 * 4); // (the line goes out)
    }
    // With the cost aboard it jumps.
    cargo.fuel = cost;
    game.vars()["species.3.standing"] = 0; // (nobody attacks on the way)
    game.vars()["species.4.standing"] = 0;
    game.vars()["chart.selected"] = shepherd + 1;
    ASSERT_TRUE(press(*game.walk, "key:j"));
    for (int tick = 0; tick < 60000 && tug_at(game) != shepherd; tick += 10)
        game.walk->run_ticks(10);
    EXPECT_EQ(tug_at(game), shepherd);
    EXPECT_EQ(game.fuel(), 0);
}

TEST(long_ebb_journeys, the_drive_key_between_the_stars_may_choose_the_system_the_tug_left) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_journeys_drive_key_between");
    ASSERT_TRUE(game.begin());
    // The tug has no navigator to break in this game: the drive never says so.
    EXPECT_EQ(game.view().player_model().navigator(), games::combat::navigator_state::ready);
    // A tug half way to Shepherd, with the fuel of one leg left, at no system.
    game.run.game->world().get<games::location>(game.player()).system = entt::null;
    game.run.game->world().get<games::trade::ship_cargo>(game.player()).fuel = burn_a_leg;
    const auto file = game.run.game->save_file_named("between");
    ASSERT_TRUE(game.run.game->save_to(file));
    auto document = [&] {
        std::ifstream in(file);
        return nlohmann::json::parse(in);
    }();
    const auto& from = game.info(harbour);
    const auto& to = game.info(shepherd);
    document["ship"]["from"] = harbour;
    document["ship"]["space"] = {(from.x + to.x) / 2, (from.y + to.y) / 2, (from.z + to.z) / 2};
    std::ofstream(file) << document.dump();
    auto loaded = game.run.game->load_from(file);
    ASSERT_TRUE(loaded);
    game.run.session->screens().push(std::move(*loaded));
    game.walk->run_ticks(60);
    ASSERT_NE(cockpit_of(game), nullptr) << game.walk->screen_name();
    ASSERT_EQ(tug_at(game), -1);
    game.vars()["species.3.standing"] = 0; // (nobody attacks on the way)
    game.vars()["species.4.standing"] = 0;
    // Harbour, the system it left, is a place to go: the drive starts and the fuel is spent.
    game.vars()["chart.selected"] = harbour + 1;
    ASSERT_TRUE(press(*game.walk, "key:j"));
    for (int tick = 0; tick < 60000 && tug_at(game) != harbour; tick += 10)
        game.walk->run_ticks(10);
    EXPECT_EQ(tug_at(game), harbour);
    EXPECT_EQ(game.fuel(), 0);
}
