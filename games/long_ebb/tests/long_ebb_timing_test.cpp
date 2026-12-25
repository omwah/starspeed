// How long a whole run of The Long Ebb takes a player: the three ways it can end (a fair wind, a
// cast off and a wintering) are played from the title to the ending through the real screens, with
// fleets met on the way (one won in a fight flown with the keys, one avoided by hailing or paying),
// and what each part would cost a person is added up: the screens that are waited through in ticks,
// the talk at a reading pace, the choices and trades at a time each, the fights as the pilot flew
// them. The sums are the game's own tuning check; `tools/timing.md` has the table.
//
// Set EBB_TIMING_REPORT to a file name to have the table appended there.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/ending_screen.h"
#include "games/common/replay.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/survey/survey.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

// What a person is taken to spend, besides what the game itself waits through. These are the
// assumptions of `tools/timing.md`.
constexpr double read_chars_a_second = 15; ///< the pace talk is read at
constexpr double choice_seconds = 6;       ///< reading the lines on offer and choosing one
constexpr double deal_seconds = 40;        ///< a trade page, with the parts taken off the board
constexpr double engine_room_seconds = 30; ///< a look at the engine room
constexpr double mining_seconds = 45;      ///< a deposit mined
constexpr double chart_seconds = 20; ///< a journey planned: the chart, a page, the fuel and days
constexpr double hail_reaction_seconds = 2;   ///< to see a fleet and press the hail key
constexpr double random_meeting_seconds = 35; ///< a meeting the roll adds: its ten seconds, and for a fleet that
                                              ///< attacks an ambush at the ten seconds, and the fight

/// How a meeting on a leg is met.
enum class reply {
    hail_and_leave, ///< hail, and ask for nothing (the Vellid)
    pay_ice,        ///< hail, and pay the Sesh's toll in ice
    fight           ///< leave it unhailed: it attacks, and the pilot fights
};

/// One meeting that was played, for the table.
struct meeting_note {
    std::string what;
    double seconds = 0;
    bool fought = false, won = false;
    int parts_lost = 0;
};

/// A run being played and timed: the game as a player has it, and what is added up.
struct timed_run {
    explicit timed_run(const char* saves) : game(saves) {}

    play game;
    std::vector<meeting_note> meetings;
    double ending_seconds = 0, ending_chars = 0, extra_seconds = 0;
    int engine_rooms = 0, deposits = 0;
    std::string name;

    /// The screen on top, if it is a cockpit.
    games::screens::combat_screen* cockpit() {
        return dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    }

    /// Runs on in steps of `step` ticks until `done` or `limit` ticks, counting them as waiting.
    template <class Done> bool wait(int limit, int step, Done done) {
        for (int t = 0; t < limit; t += step) {
            if (done())
                return true;
            game.spent.journey_ticks += step;
            if (!game.walk->run_ticks(step))
                return false;
        }
        return done();
    }

    /// Whether the tug is at the system at `index` with a page or the chart on top.
    bool at(int index) {
        const auto name = game.walk->screen_name();
        return game.run.game->world().get<games::location>(game.player()).system ==
                   game.system(index) &&
               (name == "system_view" || name == "chart" || name == "ending" || game.at_rest());
    }

    /// Sets the tug off for `index` with `species` set out to meet it, and meets it as `replies`
    /// say, one meeting a reply, flying a fight with the pilot; then goes on to the system. Any
    /// other fleet the roll adds on the way is flown past, or fought, as it asks. The tug's ship is
    /// given back as it was after a fight, so that the route goes on as it was written.
    ::testing::AssertionResult leg_with_meetings(int index, int species,
                                                 const std::vector<reply>& replies) {
        games::common::campaign_view_adapter(*game.run.game).meet_by_force(species);
        auto chart = game.run.game->make_named("chart", {});
        auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
        if (!map)
            return ::testing::AssertionFailure() << "there is no chart";
        game.run.session->screens().push(std::move(chart));
        game.walk->run_ticks(2);
        if (!map->select(game.system(index)))
            return ::testing::AssertionFailure() << "the chart does not have system " << index;
        const auto day_before = game.var("mod.long-ebb.day");
        ++game.spent.journeys;
        if (!press(*game.walk, "key:return"))
            return ::testing::AssertionFailure() << "the drive does not start";
        for (const auto how : replies) {
            // (The fleet is met in the tug's own cockpit, which is never held: the probe hails it
            // from there, and one that attacks opens its fight at its time.)
            if (!wait(6000, 5,
                      [&] { return cockpit() && cockpit()->journey_meeting(); }))
                return ::testing::AssertionFailure() << "no fleet is near the ship";
            meeting_note note;
            note.what = how == reply::fight     ? "attacked, fought"
                        : how == reply::pay_ice ? "hailed, paid in ice"
                                                : "hailed, left";
            game.speaker = species;
            if (how == reply::fight) {
                const auto before = game.spent.journey_ticks;
                if (!wait(2000, 5, [&] {
                        return cockpit() && !cockpit()->passing() &&
                               cockpit()->sim().status().phase == 2;
                    }))
                    return ::testing::AssertionFailure() << "the fleet does not attack";
                auto* const fight = cockpit();
                note.seconds +=
                    static_cast<double>(game.spent.journey_ticks - before) / ticks_a_second;
                auto& ship = games::common::campaign_view_adapter(*game.run.game).player_model();
                const auto mended = ship.clone();
                const auto record = fly_cockpit(*game.walk, fight, species, 0, 1);
                note.fought = true, note.won = record.won, note.parts_lost = record.parts_lost;
                note.seconds += record.seconds();
                game.walk->run_ticks(240);
                press(*game.walk, "key:return");
                game.walk->run_ticks(60);
                games::common::campaign_view_adapter(*game.run.game).player_model().assign(*mended);
                if (!record.won)
                    return ::testing::AssertionFailure() << "the fight is not won";
            } else {
                note.seconds += hail_reaction_seconds;
                if (!press(*game.walk, "key:o") || !game.talk())
                    return ::testing::AssertionFailure() << "the hail does not open a talk";
                const auto chars = game.node_chars();
                game.spent.talk_chars += chars;
                if (how == reply::pay_ice) {
                    if (!game.say_all({"One ice.", "Go on"}))
                        return ::testing::AssertionFailure() << "the toll is not paid";
                } else {
                    // (The way out: read on, and take the last line of each state.)
                    for (int step = 0; step < 12 && game.talk(); ++step) {
                        auto* const t = game.talk();
                        const auto* const state = t->runner().current();
                        if (!state)
                            break;
                        const std::size_t count =
                            state->continue_to.empty()
                                ? t->runner().lines().size() + state->choices.size()
                                : 1;
                        t->pick(count - 1);
                        ++game.spent.choices;
                        game.walk->run_ticks(30);
                        game.spent.talk_chars += game.node_chars();
                    }
                    if (game.talk())
                        return ::testing::AssertionFailure() << "the talk does not end";
                }
            }
            meetings.push_back(note);
        }
        // A fight ends the journey where it is: the drive is started again for the system.
        if (!meetings.empty() && meetings.back().fought) {
            game.spent.days += static_cast<int>(game.var("mod.long-ebb.day") - day_before);
            return game.fly_to(index);
        }
        // The rest of the way: a fleet the roll adds is held for its moment, or fought.
        int tick = 0;
        while (!at(index) && tick < 20000) {
            if (auto* const other = cockpit();
                other && !other->passing() && other->sim().status().phase == 2) {
                auto& ship = games::common::campaign_view_adapter(*game.run.game).player_model();
                const auto mended = ship.clone();
                const auto record = fly_cockpit(*game.walk, other, other->sim().at(2).owner, 0, 2);
                game.walk->run_ticks(240);
                press(*game.walk, "key:return");
                game.walk->run_ticks(60);
                games::common::campaign_view_adapter(*game.run.game).player_model().assign(*mended);
                meetings.push_back({"met on the way, fought", record.seconds(), true, record.won,
                                    record.parts_lost});
            }
            game.spent.journey_ticks += 5;
            game.walk->run_ticks(5);
            tick += 5;
        }
        game.spent.days += static_cast<int>(game.var("mod.long-ebb.day") - day_before);
        return at(index) ? ::testing::AssertionSuccess()
                         : ::testing::AssertionFailure() << "the tug does not reach " << index;
    }

    /// Runs the ending to its hold, pressing a key where it takes one, counting the ticks, and
    /// reads its page and narration at the reading pace.
    bool watch_ending() {
        using phase = games::common::ending_screen::phase;
        std::string text;
        long ticks = 0;
        for (; ticks < 30000; ++ticks) {
            auto* const ending =
                dynamic_cast<games::common::ending_screen*>(game.run.session->screens().top());
            if (!ending)
                return false;
            if (ending->current() == phase::hold || ending->current() == phase::closing_wait)
                break;
            if (ending->current() == phase::page_wait && text.find('|') == std::string::npos)
                for (const auto& line : ending->lines())
                    text += line + "|";
            if (ending->current() == phase::scene && ending->narration().size() &&
                text.find('~') == std::string::npos)
                for (const auto& line : ending->narration())
                    text += line + "~";
            const bool takes_a_key =
                ending->current() == phase::page_wait ||
                (ending->current() == phase::scene && !ending->narration().empty() &&
                 ending->scene_steps() > 0x33 + 2);
            if (takes_a_key && ticks % 8 == 0)
                press(*game.walk, "key:space");
            else
                game.walk->run_ticks(1);
        }
        ending_seconds = static_cast<double>(ticks) / ticks_a_second;
        ending_chars = static_cast<double>(text.size());
        return ticks < 30000;
    }

    /// The seconds of the parts of the run, by name.
    struct sums {
        double title = 0, briefing_and_talks = 0, choices = 0, trading = 0, journeys = 0,
               charting = 0, meetings = 0, extras = 0, other = 0, ending = 0;
        double total() const {
            return title + briefing_and_talks + choices + trading + journeys + charting + meetings +
                   extras + other + ending;
        }
    };

    /// What the run came to, with `title_seconds` for the title and the menu.
    sums total(double title_seconds) const {
        sums s;
        const auto& spent = game.spent;
        s.title = title_seconds;
        s.briefing_and_talks = static_cast<double>(spent.talk_chars) / read_chars_a_second;
        s.choices = spent.choices * choice_seconds;
        s.trading = spent.deals * deal_seconds;
        s.journeys = static_cast<double>(spent.journey_ticks) / ticks_a_second;
        s.charting = spent.journeys * chart_seconds;
        for (const auto& m : meetings)
            s.meetings += m.seconds;
        // Meetings the roll adds: one leg in three but the last of a journey (it meets no one), and the scripted ones
        // are among them.
        const double legs = spent.days / 2.0 - spent.journeys;
        s.extras = std::max(0.0, legs / 3.0 - static_cast<double>(meetings.size())) *
                   random_meeting_seconds;
        s.other = engine_rooms * engine_room_seconds + deposits * mining_seconds;
        s.ending = ending_seconds + ending_chars / read_chars_a_second;
        return s;
    }
};

/// The ticks a title takes to reach its menu when a player presses a key to hurry it, as a time
/// (the least a player waits is ten seconds: its tune is playing).
double title_seconds() {
    play game("starspeed_long_ebb_timing_title");
    if (!game.run.start())
        return 10;
    game.walk = std::make_unique<games::headless_run>(*game.run.session);
    through_the_title(*game.walk);
    return std::max(10.0, static_cast<double>(game.walk->ticks()) / ticks_a_second);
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
    return game.fuel() == 360 ? ::testing::AssertionSuccess()
                              : ::testing::AssertionFailure() << "the tank holds " << game.fuel();
}

/// What the Vellid have to say at Margin, which the player listens to all of.
::testing::AssertionResult listen_to_the_vellid(play& game) {
    if (!game.talk_with(2))
        return ::testing::AssertionFailure() << "the Vellid's talk does not open";
    return game.say_all({"Go on", "Tell me of the Ebb.", "Go on", "Tell me of the others.",
                         "The Orrow?", "Go on", "The Sesh?", "Go on", "Enough.", "Leave"});
}

/// One run's table: its parts in seconds and its minutes.
std::string table_of(const timed_run& run, double title) {
    const auto s = run.total(title);
    std::ostringstream out;
    out << run.name << ": total " << s.total() / 60 << " min (title " << s.title << " s, talk "
        << s.briefing_and_talks << " s, choices " << s.choices << " s (" << run.game.spent.choices
        << "), trading " << s.trading << " s (" << run.game.spent.deals << "), journeys "
        << s.journeys << " s (" << run.game.spent.days / 2 << " legs), charting " << s.charting
        << " s (" << run.game.spent.journeys << " journeys), meetings " << s.meetings << " s ("
        << run.meetings.size() << "), expected more " << s.extras << " s, other " << s.other
        << " s, ending " << s.ending << " s)\n";
    for (const auto& m : run.meetings)
        out << "    " << m.what << ": " << m.seconds << " s"
            << (m.fought ? (m.won ? ", won" : ", lost") : "") << ", parts lost " << m.parts_lost
            << "\n";
    return out.str();
}

/// Records the run's table where the test is asked to, and checks it is in the range a run is
/// meant to take (the design's fifteen to thirty minutes, with room for what a table cannot tell).
void check_run(const timed_run& run, double title) {
    const auto table = table_of(run, title);
    if (const char* const file = std::getenv("EBB_TIMING_REPORT"))
        std::ofstream(file, std::ios::app) << table;
    std::fputs(table.c_str(), stderr);
    const double minutes = run.total(title).total() / 60;
    EXPECT_GE(minutes, 12) << table;
    EXPECT_LE(minutes, 35) << table;
    bool fought = false, avoided = false;
    for (const auto& m : run.meetings) {
        fought |= m.fought && m.won;
        avoided |= !m.fought;
    }
    EXPECT_TRUE(fought) << "no fight was won on the way";
    EXPECT_TRUE(avoided) << "no meeting was avoided on the way";
}

} // namespace

TEST(long_ebb_timing, a_fair_wind_run_from_the_title_to_the_ending) {
    SKIP_WITHOUT_LARGE_FILES();
    timed_run run("starspeed_long_ebb_timing_fair_wind");
    run.name = "fair wind";
    auto& game = run.game;
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(listen_to_the_vellid(game));
    ASSERT_TRUE(game.fly_to(2));
    ASSERT_TRUE(game.talk_with(2));
    ASSERT_TRUE(
        game.say_all({"We need a tide chart.", "Carry your archive out.", "Go on", "Leave"}));
    // The Vellid meet the tug on the way home: it hails them and goes on.
    ASSERT_TRUE(run.leg_with_meetings(0, 2, {reply::hail_and_leave}));
    ASSERT_TRUE(refuel(game));
    ++run.engine_rooms; // (the Warden's last line of the briefing sends the player to look)
    ASSERT_TRUE(game.fly_to(3));
    ASSERT_TRUE(game.talk_with(3));
    ASSERT_TRUE(game.say_all({"I come to incur one.", "We need a keel weld.", "I will swear.",
                              "I swear.", "Go on", "Leave"}));
    ASSERT_TRUE(game.fly_to(5));
    ASSERT_TRUE(game.talk_with(4));
    ASSERT_TRUE(game.say_all({"We need a wake line.", "Pay in drive parts."}));
    game.run.session->screens().pop();
    ASSERT_TRUE(
        game.deal(4, "sesh_wake", {"spin_coil", "spin_coil", "thrust_bell"}, {"wake_line"}));
    while (game.talk() != nullptr && game.state() != "tent" && game.say("Another matter.")) {
    }
    ASSERT_TRUE(game.say("Leave"));
    // The Sesh are asked to run the gauntlet on the way out (it is met on the first leg): a fight.
    game.vars()["ebb.gauntlet"] = 1;
    ASSERT_TRUE(run.leg_with_meetings(0, 4, {reply::fight}));
    ASSERT_TRUE(game.talk_with(5));
    ASSERT_TRUE(game.say("Cast off."));
    // (The ark leaving the Shoal, before the ending, watched to its end.)
    const long scene = watch_scenes(*game.walk);
    ASSERT_GE(scene, 0);
    game.spent.journey_ticks += scene;
    ASSERT_EQ(game.walk->screen_name(), "ending");
    ASSERT_TRUE(run.watch_ending());
    check_run(run, title_seconds());
}

TEST(long_ebb_timing, a_cast_off_run_from_the_title_to_the_ending) {
    SKIP_WITHOUT_LARGE_FILES();
    timed_run run("starspeed_long_ebb_timing_cast_off");
    run.name = "cast off";
    auto& game = run.game;
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.fly_to(1));
    ASSERT_TRUE(game.fly_to(2));
    ASSERT_TRUE(game.talk_with(2));
    ASSERT_TRUE(game.say_all({"Go on", "We need a tide chart.", "Pay in instruments."}));
    game.run.session->screens().pop();
    ASSERT_TRUE(game.deal(2, "vellid_chart", {"star_compass", "star_compass"}, {"tide_chart"}));
    while (game.talk() != nullptr && game.state() != "hub" && game.say("Another matter.")) {
    }
    ASSERT_TRUE(game.say("Leave"));
    // The Vellid meet the tug on the way home: it hails them and goes on.
    ASSERT_TRUE(run.leg_with_meetings(0, 2, {reply::hail_and_leave}));
    ASSERT_TRUE(refuel(game));
    ++run.engine_rooms;
    ASSERT_TRUE(game.fly_to(3));
    ASSERT_TRUE(game.talk_with(3));
    ASSERT_TRUE(game.say_all({"My ark is dying.", "We need a keel weld.", "Pay in guns."}));
    game.run.session->screens().pop();
    ASSERT_TRUE(game.deal(3, "orrow_weld", {"lance_emitter", "lance_emitter", "lance_lens"},
                          {"keel_weld"}));
    ASSERT_TRUE(game.say("Leave"));
    ASSERT_TRUE(game.fly_to(4));
    ASSERT_TRUE(game.scan_here());
    game.view().cargo().add(game.item("scoop_pod"), 1); // (one scoop pod aboard)
    auto* const page =
        dynamic_cast<games::screens::system_screen*>(game.run.session->screens().top());
    ASSERT_NE(page, nullptr);
    for (int i = 0; i < 6 && page->chosen_action() != 2; ++i)
        press(*game.walk, "key:down");
    ASSERT_TRUE(press(*game.walk, "key:return"));
    ++run.deposits;
    ASSERT_TRUE(game.fly_to(5));
    ASSERT_TRUE(game.talk_with(4));
    ASSERT_TRUE(game.say_all({"We need a wake line.", "Read this chart.", "Go on", "Leave"}));
    // The gauntlet is on: the leg out of Shepherd meets the skiffs, and they are fought.
    game.vars()["ebb.gauntlet"] = 1;
    ASSERT_TRUE(run.leg_with_meetings(0, 4, {reply::fight}));
    ASSERT_TRUE(game.talk_with(5));
    ASSERT_TRUE(game.say("Cast off."));
    // (The ark leaving the Shoal, before the ending, watched to its end.)
    const long scene = watch_scenes(*game.walk);
    ASSERT_GE(scene, 0);
    game.spent.journey_ticks += scene;
    ASSERT_EQ(game.walk->screen_name(), "ending");
    ASSERT_TRUE(run.watch_ending());
    check_run(run, title_seconds());
}

TEST(long_ebb_timing, a_wintering_run_from_the_title_to_the_ending) {
    SKIP_WITHOUT_LARGE_FILES();
    timed_run run("starspeed_long_ebb_timing_wintering");
    run.name = "wintering";
    auto& game = run.game;
    ASSERT_TRUE(game.begin());
    // The leg from Margin to Lowwater meets the Vellid, who are hailed and left; the leg out to
    // Anvil meets the skiffs of the gauntlet, which attack, and are fought.
    ASSERT_TRUE(game.fly_to(1));
    for (const auto& [index, species] : std::vector<std::pair<int, int>>{
             {6, 2}, {0, -1}, {3, 3}, {4, -1}, {3, -1}, {0, -1}, {5, -1}, {0, -1}}) {
        if (species == 3) {
            game.vars()["ebb.gauntlet"] = 1;
            ASSERT_TRUE(run.leg_with_meetings(index, 4, {reply::fight})) << index;
        } else if (species == 2) {
            ASSERT_TRUE(run.leg_with_meetings(index, species, {reply::hail_and_leave})) << index;
        } else {
            ASSERT_TRUE(game.fly_to(index)) << index;
        }
        if (index == 0) {
            ASSERT_TRUE(refuel(game));
        }
    }
    // (Margin has drowned and the drive will not go there: the last legs are Anvil and Slag's.)
    ASSERT_TRUE(game.fly_to(3));
    ASSERT_TRUE(game.fly_to(4));
    ASSERT_TRUE(game.fly_to(3));
    ++run.engine_rooms;
    EXPECT_TRUE(game.fly_to(4));
    EXPECT_EQ(game.var("mod.long-ebb.day"), 40);
    ASSERT_EQ(game.walk->screen_name(), "ending");
    ASSERT_TRUE(run.watch_ending());
    check_run(run, title_seconds());
}

TEST(long_ebb_timing,
     a_pending_gauntlet_meets_the_tug_on_each_journey_until_the_skiffs_are_beaten) {
    SKIP_WITHOUT_LARGE_FILES();
    // The design: with the gauntlet asked for, the next leg out meets two skiffs, and the fight is
    // the wage; a toll paid in ice puts the skiffs off but does not end the gauntlet, so they are
    // met again on the next journey, and the win ends it (a journey's last leg brings the tug in
    // without a meeting, so a journey of two legs has one).
    timed_run run("starspeed_long_ebb_timing_gauntlet");
    auto& game = run.game;
    ASSERT_TRUE(game.begin());
    game.vars()["ebb.gauntlet"] = 1;
    games::common::campaign_view_adapter(*game.run.game)
        .cargo()
        .add(game.run.host->data().items->find("ballast_ice"), 2);
    ASSERT_TRUE(run.leg_with_meetings(3, 4, {reply::pay_ice}));
    EXPECT_EQ(game.var("ebb.toll_paid"), 1);
    EXPECT_EQ(game.held("ballast_ice"), 1);
    EXPECT_EQ(game.var("ebb.skiffs_beaten"), 0);
    EXPECT_EQ(game.held("wake_line"), 0);
    // The skiffs meet the tug again on the way back, and are paid again.
    ASSERT_TRUE(run.leg_with_meetings(0, 4, {reply::pay_ice}));
    EXPECT_EQ(game.held("ballast_ice"), 0);
    EXPECT_EQ(run.meetings.size(), 2u);
    // Nothing is left to pay in: the next meeting is fought and won, and the wage is a wake line.
    ASSERT_TRUE(run.leg_with_meetings(3, 4, {reply::fight}));
    EXPECT_EQ(game.var("ebb.skiffs_beaten"), 1);
    EXPECT_EQ(game.held("wake_line"), 1);
    // The gauntlet is over: nothing holds the next journey.
    const auto before = run.meetings.size();
    ASSERT_TRUE(run.leg_with_meetings(0, 0, {}));
    EXPECT_EQ(run.meetings.size(), before) << "a fleet met after the gauntlet was won";
}
