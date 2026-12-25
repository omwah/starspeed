// The encounters of The Long Ebb: what an arrival at Margin finds, the talk about the last copies
// and what follows it, what keeps an encounter from happening, and how one that fights ends.
#include "formats/modern/png.h"
#include "games/common/screens/live_call.h"
#include "games/common/screens/screens.h"
#include "games/common/supply/place_encounter.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "games/wide/supply/place_encounter_json.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

constexpr int harbour = 0, margin = 1, lectern = 2;

/// The game on its chart, hearing what its encounters and talks tell.
struct met : play {
    using play::play;
    std::vector<std::string> told;
    std::string shown; ///< the words of the node the talk showed last

    ::testing::AssertionResult start() {
        if (auto ok = begin(); !ok)
            return ok;
        auto& events = run.host->events();
        events.subscribe<games::hooks::encounter_started>(
            [this](games::hooks::encounter_started& e) { told.push_back("started " + e.name); });
        events.subscribe<games::hooks::encounter_ended>([this](games::hooks::encounter_ended& e) {
            told.push_back("ended " + e.name + " " + e.outcome);
        });
        events.subscribe<games::hooks::talk_said>(
            [this](games::hooks::talk_said& e) { shown = e.text; });
        return ::testing::AssertionSuccess();
    }
    games::trade::ship_cargo& cargo() {
        return run.game->world().get<games::trade::ship_cargo>(player());
    }
    void set_name(const std::string& name) {
        games::set_text(vars(), run.game->world().get<games::variables>(player()).texts,
                        "pilot.name", name);
    }
    /// Flies to Margin so as to arrive on `day` (there and back first, to learn what the way
    /// takes).
    ::testing::AssertionResult to_margin(int day) {
        cargo().fuel = 2000;
        const auto from = var("mod.long-ebb.day");
        if (auto flown = fly_to(margin); !flown)
            return flown;
        const auto took = var("mod.long-ebb.day") - from;
        if (auto flown = fly_to(harbour); !flown)
            return flown;
        return to(margin, day - static_cast<int>(took));
    }
    /// Flies to `index`, setting out on `day` with the tank filled.
    ::testing::AssertionResult to(int index, int day) {
        cargo().fuel = 2000;
        vars()["mod.long-ebb.day"] = day;
        return fly_to(index);
    }
    games::screens::combat_screen* cockpit() {
        return dynamic_cast<games::screens::combat_screen*>(run.session->screens().top());
    }
    bool may_save() { return run.game->may_save_on("cockpit"); }
    /// The hail key at the cockpit, and the talk it opens.
    ::testing::AssertionResult hail() {
        walk->run_ticks(30);
        if (!press(*walk, "key:o"))
            return ::testing::AssertionFailure() << "no hail";
        walk->run_ticks(30);
        speaker = 2;
        return talk() ? ::testing::AssertionSuccess()
                      : ::testing::AssertionFailure() << "on top: " << walk->screen_name();
    }
    /// The talk with the Vellid that a call from a system's page opens.
    ::testing::AssertionResult call() {
        return talk_with(2) ? ::testing::AssertionSuccess()
                            : ::testing::AssertionFailure() << "no talk";
    }
    /// Ends the talk: by the button of a last word, or by its Leave.
    void hang_up() {
        const auto* const t = talk();
        const bool last = t && t->runner().current() && !t->runner().current()->continue_to.empty();
        say(last ? "Go on" : "Leave");
        walk->run_ticks(30);
    }
    /// Writes the picture as `name`.png into the folder EBB_SHOTS names, if it names one.
    void picture(const std::string& name) {
        const char* const folder = std::getenv("EBB_SHOTS");
        if (!folder)
            return;
        // (A talk's words come a page at a time, and its replies stand under the last.)
        for (auto* t = talk(); t && t->caption_page() + 1 < t->caption_pages(); t = talk())
            if (!press(*walk, "key:return"))
                break;
        walk->run_ticks(60);
        if (const auto png = formats::encode_png(walk->picture())) {
            std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
            out.write(reinterpret_cast<const char*>(png->data()),
                      static_cast<std::streamsize>(png->size()));
        }
    }
};

/// The rows of a page as one text: a long note stands on two of them.
std::string joined(const std::vector<std::string>& rows) {
    std::string out;
    for (const auto& row : rows)
        out += row;
    return out;
}

const std::string log_note = "A case of Margin's copies is aboard, for Lectern.";

TEST(long_ebb_encounter, the_kites_wait_at_margin_and_the_case_goes_to_lectern) {
    SKIP_WITHOUT_LARGE_FILES();
    met game("starspeed_long_ebb_encounter_case");
    ASSERT_TRUE(game.start());
    game.set_name("Juno Ricard");
    // (The first way to Margin is before day 12: nobody is there with anything to ask.)
    ASSERT_TRUE(game.to_margin(14));
    ASSERT_EQ(game.var("mod.long-ebb.day"), 14);
    ASSERT_EQ(game.var("encounter.last_copies.seen"), 1);
    ASSERT_EQ(game.var("encounter.last_copies.on"), 1);
    EXPECT_EQ(game.told, (std::vector<std::string>{"started last_copies"}));
    ASSERT_NE(game.cockpit(), nullptr);
    EXPECT_FALSE(game.may_save());
    game.picture("1_cockpit");

    ASSERT_TRUE(game.hail());
    ASSERT_EQ(game.state(), "copies");
    EXPECT_FALSE(game.run.game->may_save_on("talk"));
    game.picture("2_offer");
    ASSERT_TRUE(game.say_all({"What is it worth to you?"}));
    ASSERT_EQ(game.state(), "copies_worth");
    game.picture("3_worth");
    ASSERT_TRUE(game.say_all({"I will carry it."}));
    ASSERT_EQ(game.state(), "copies_name");
    game.picture("4_name_asked");
    ASSERT_TRUE(game.say_all({"{pilot}."}));
    ASSERT_EQ(game.state(), "copies_named");
    EXPECT_NE(game.shown.find("Juno Ricard."), std::string::npos) << game.shown;
    game.picture("5_named");
    game.hang_up();
    EXPECT_EQ(game.told.back(), "ended last_copies peace");
    EXPECT_EQ(game.var("encounter.last_copies.on"), 0);
    EXPECT_EQ(game.var("ebb.case_copies"), 1);
    EXPECT_EQ(game.var("ebb.vellid_name"), 1);
    EXPECT_TRUE(game.may_save());
    const auto page = game.log_lines();
    EXPECT_NE(joined(page).find(log_note), std::string::npos);

    // (Once: back at Margin there is no encounter.)
    ASSERT_TRUE(game.to(harbour, 14));
    ASSERT_TRUE(game.to(margin, 14));
    EXPECT_EQ(game.var("encounter.last_copies.seen"), 1);
    EXPECT_EQ(game.var("encounter.last_copies.on"), 0);

    ASSERT_TRUE(game.to(lectern, 16));
    const auto standing = game.var("species.2.standing");
    ASSERT_TRUE(game.call());
    ASSERT_EQ(game.state(), "copies_whole");
    EXPECT_NE(game.shown.find("Juno Ricard."), std::string::npos) << game.shown;
    game.picture("6_lectern");
    EXPECT_EQ(game.var("species.2.standing"), std::max<std::int64_t>(standing - 4, 0));
    ASSERT_TRUE(game.say_all({"Go on"}));
    EXPECT_EQ(game.state(), "hub");
    EXPECT_EQ(game.option_for("My name, for your record."), -1);
    game.hang_up();
    EXPECT_EQ(joined(game.log_lines()).find(log_note), std::string::npos);
}

TEST(long_ebb_encounter, a_case_carried_unnamed_and_late_is_entered_and_the_recording_says_so) {
    SKIP_WITHOUT_LARGE_FILES();
    met game("starspeed_long_ebb_encounter_late");
    ASSERT_TRUE(game.start());
    ASSERT_TRUE(game.to_margin(20));
    ASSERT_TRUE(game.hail());
    ASSERT_TRUE(game.say_all({"I will carry it.", "Enter the ship."}));
    ASSERT_EQ(game.state(), "copies_unnamed");
    game.picture("7_unnamed");
    game.hang_up();
    EXPECT_EQ(game.var("ebb.vellid_name"), 0);
    // (Kites met on a journey after day 30, the case still aboard.)
    game.vars()["mod.long-ebb.day"] = 32;
    const auto standing = game.var("species.2.standing");
    ASSERT_TRUE(game.call());
    ASSERT_EQ(game.state(), "copies_late");
    game.picture("8_late");
    EXPECT_EQ(game.var("species.2.standing"), standing + 6);
    game.hang_up();
    // (The sun drowns with the tug there.)
    game.run.game->world().get<games::system_fields>(game.system(margin)).values["drowned"] = 1;
    ASSERT_TRUE(game.call());
    EXPECT_EQ(game.state(), "closed_short");
    game.picture("9_drowned");
}

TEST(long_ebb_encounter, the_name_can_be_given_at_lectern) {
    SKIP_WITHOUT_LARGE_FILES();
    met game("starspeed_long_ebb_encounter_name");
    ASSERT_TRUE(game.start());
    game.set_name("Juno Ricard");
    ASSERT_TRUE(game.to(lectern, 4));
    ASSERT_TRUE(game.call());
    ASSERT_TRUE(game.say_all({"Go on"}));
    ASSERT_EQ(game.state(), "hub");
    game.picture("10_lectern_hub");
    ASSERT_TRUE(game.say_all({"My name, for your record."}));
    ASSERT_EQ(game.state(), "name");
    game.picture("11_name_asked");
    ASSERT_TRUE(game.say_all({"{pilot}."}));
    EXPECT_NE(game.shown.find("Juno Ricard."), std::string::npos) << game.shown;
    EXPECT_EQ(game.var("ebb.vellid_name"), 1);
    ASSERT_TRUE(game.say_all({"Go on"}));
    EXPECT_EQ(game.state(), "hub");
    EXPECT_EQ(game.option_for("My name, for your record."), -1);
}

TEST(long_ebb_encounter, the_days_the_grievance_and_the_chart_keep_it_away) {
    SKIP_WITHOUT_LARGE_FILES();
    met game("starspeed_long_ebb_encounter_when");
    ASSERT_TRUE(game.start());
    ASSERT_TRUE(game.to_margin(10));
    // (What the way takes, learnt early enough that nothing is met on the way.)
    ASSERT_TRUE(game.to(harbour, 0));
    ASSERT_TRUE(game.to(margin, 0));
    const auto took = static_cast<int>(game.var("mod.long-ebb.day"));
    EXPECT_EQ(game.var("encounter.last_copies.seen"), 0);
    EXPECT_TRUE(game.may_save());
    const auto again = [&](int out) {
        ASSERT_TRUE(game.to(harbour, out));
        ASSERT_TRUE(game.to(margin, out));
    };
    again(29 - took); // (arrives on day 29)
    EXPECT_EQ(game.var("mod.long-ebb.day"), 29) << "took " << took;
    EXPECT_EQ(game.var("encounter.last_copies.seen"), 0);
    game.vars()["species.2.standing"] = 18;
    again(14);
    EXPECT_EQ(game.var("encounter.last_copies.seen"), 0);
    game.vars()["species.2.standing"] = 4;
    game.vars()["ebb.showed_chart"] = 1;
    again(14);
    EXPECT_EQ(game.var("encounter.last_copies.seen"), 0);
    game.vars()["ebb.showed_chart"] = 0;
    again(14);
    EXPECT_EQ(game.var("encounter.last_copies.seen"), 1);
    // (Declining changes nothing, and uses it up.)
    ASSERT_TRUE(game.hail());
    ASSERT_TRUE(game.say_all({"Not today."}));
    game.walk->run_ticks(30);
    EXPECT_EQ(game.told.back(), "ended last_copies peace");
    EXPECT_EQ(game.var("ebb.case_copies"), 0);
}

TEST(long_ebb_encounter, setting_out_ends_it_and_the_next_game_saved_keeps_its_count) {
    SKIP_WITHOUT_LARGE_FILES();
    met game("starspeed_long_ebb_encounter_left");
    ASSERT_TRUE(game.start());
    ASSERT_TRUE(game.to_margin(14));
    ASSERT_EQ(game.var("encounter.last_copies.on"), 1);
    ASSERT_TRUE(game.to(harbour, 14));
    EXPECT_EQ(game.told.back(), "ended last_copies left");
    EXPECT_EQ(game.var("encounter.last_copies.on"), 0);
    EXPECT_TRUE(game.may_save());
    const auto number = game.var("encounter.game");
    const auto arrivals = game.var("encounter.arrivals");
    EXPECT_NE(number, 0);
    EXPECT_EQ(arrivals, 4);
    const auto file = game.run.game->save_file_named("counted");
    ASSERT_TRUE(game.run.game->save_to(file));
    game.vars()["encounter.game"] = 0;
    ASSERT_TRUE(game.run.game->load_from(file));
    EXPECT_EQ(game.var("encounter.game"), number);
    EXPECT_EQ(game.var("encounter.arrivals"), arrivals);
    EXPECT_EQ(game.var("encounter.last_copies.seen"), 1);
}

/// Puts a fight of the Sesh at Margin, keeping what `keeps` says, in place of the pack's own.
void a_fight_at_margin(met& game, games::supply::encounter_keeps keeps) {
    auto& all = const_cast<std::vector<games::supply::place_encounter>&>(
        game.run.game->content_of_game().place_encounters());
    games::supply::place_encounter fight;
    fight.name = "ambush";
    fight.at = {"Margin"};
    fight.ships = {{"sesh", {"skiff", {-5000, 8500, 0}, 32768, 0}},
                   {"sesh", {"skiff", {5000, 8500, 0}, 32768, 0}}};
    fight.speaks = "sesh";
    fight.fight = true;
    fight.keeps = keeps;
    all = {fight};
}

void destroy_sesh(games::screens::combat_screen& screen) {
    auto& world = wide_world_of(screen);
    for (int i = 2; i < world.count; ++i)
        if (const auto& o = world.bodies[static_cast<std::size_t>(i)];
            o.category == 5 && o.owner == 4 && o.state() != 0)
            world.remove(i);
}

games::combat::declared_ship& flown(games::screens::combat_screen& screen) {
    return *const_cast<games::combat::ship_model&>(screen.ship_model()).declared();
}

/// The parts in the ship's sockets, bay by bay.
std::vector<std::vector<int>> fitted(const games::combat::declared_ship& ship) {
    std::vector<std::vector<int>> out;
    for (const auto& list : ship.bays) {
        out.emplace_back();
        for (const auto& socket : list)
            out.back().push_back(socket.part);
    }
    return out;
}

/// Gives the pack's own encounter at Margin parts and a hull lent for as long as it lasts.
void lend_at_margin(met& game, bool damage_stays) {
    auto& all = const_cast<std::vector<games::supply::place_encounter>&>(
        game.run.game->content_of_game().place_encounters());
    for (auto& one : all)
        if (one.name == "last_copies") {
            one.numbers.fitted["power"] = {"cell_stack", "cell_stack", "cell_stack",
                                           "cell_stack"};
            one.numbers.hull = 60;
            one.keeps.damage = damage_stays;
        }
}

TEST(long_ebb_encounter, a_call_that_ends_at_peace_leaves_nothing_lent_on_the_ship) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const bool hung_up : {false, true})
        for (const bool damage_stays : {true, false}) {
            SCOPED_TRACE(std::string(hung_up ? "hung up" : "talked out") +
                         (damage_stays ? ", the damage stays" : ", no damage stays"));
            met game("starspeed_long_ebb_encounter_lent_call");
            ASSERT_TRUE(game.start());
            lend_at_margin(game, damage_stays);
            const auto own = *game.view().player_model().declared();
            ASSERT_TRUE(game.to_margin(14));
            auto* const screen = game.cockpit();
            ASSERT_NE(screen, nullptr);
            ASSERT_NE(fitted(flown(*screen)), fitted(own)) << "the parts are lent";
            ASSERT_EQ(flown(*screen).hull, 60);
            ASSERT_TRUE(game.hail());
            ASSERT_NE(screen->call(), nullptr);
            flown(*screen).hull = 45; // (15 percent lost as the call goes on)
            if (hung_up) {
                using state = games::screens::live_call::state;
                const auto until = [&](state wanted) {
                    for (int tick = 0; tick < 6000 && screen->call() &&
                                       screen->call()->where() != wanted;
                         ++tick)
                        game.walk->run_ticks(1);
                    return screen->call() && screen->call()->where() == wanted;
                };
                ASSERT_TRUE(until(state::waiting));
                ASSERT_TRUE(press(*game.walk, "key:o"));
                ASSERT_TRUE(until(state::full));
                ASSERT_TRUE(press(*game.walk, "key:q"));
            } else {
                ASSERT_TRUE(game.say_all({"Not today."}));
            }
            game.walk->run_ticks(240);
            EXPECT_EQ(game.told.back(), "ended last_copies peace");
            const int hull = damage_stays ? own.hull - 15 : own.hull;
            const auto& kept = *game.view().player_model().declared();
            EXPECT_EQ(fitted(kept), fitted(own));
            EXPECT_EQ(kept.hull, hull);
            EXPECT_EQ(kept.spares, own.spares);
            ASSERT_NE(game.cockpit(), nullptr);
            EXPECT_EQ(fitted(flown(*game.cockpit())), fitted(own));
            EXPECT_EQ(flown(*game.cockpit()).hull, hull);
        }
}

TEST(long_ebb_encounter, a_call_cut_short_does_not_end_the_encounter) {
    SKIP_WITHOUT_LARGE_FILES();
    met game("starspeed_long_ebb_encounter_lent_cut");
    ASSERT_TRUE(game.start());
    lend_at_margin(game, true);
    const auto own = *game.view().player_model().declared();
    ASSERT_TRUE(game.to_margin(14));
    auto* const screen = game.cockpit();
    ASSERT_NE(screen, nullptr);
    ASSERT_TRUE(game.hail());
    ASSERT_NE(screen->call(), nullptr);
    screen->call()->cut(nullptr); // (as a fight beginning, or the tug's loss, cuts it)
    game.walk->run_ticks(10);
    EXPECT_EQ(game.var("encounter.last_copies.on"), 1);
    EXPECT_NE(fitted(flown(*screen)), fitted(own)) << "still lent";
    // (Setting out ends it, and the loan with it.)
    ASSERT_TRUE(game.to(harbour, 14));
    EXPECT_EQ(game.told.back(), "ended last_copies left");
    EXPECT_EQ(fitted(*game.view().player_model().declared()), fitted(own));
}

TEST(long_ebb_encounter, a_fight_won_is_no_victory_over_the_place_and_keeps_what_it_says) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const bool kept : {true, false}) {
        SCOPED_TRACE(kept ? "all kept" : "nothing kept");
        met game(kept ? "starspeed_long_ebb_encounter_kept" : "starspeed_long_ebb_encounter_not");
        ASSERT_TRUE(game.start());
        a_fight_at_margin(game, {kept, kept, kept});
        ASSERT_TRUE(game.to(margin, 4));
        ASSERT_EQ(game.var("encounter.ambush.on"), 1);
        auto* const screen = game.cockpit();
        ASSERT_NE(screen, nullptr);
        game.walk->run_ticks(20);
        EXPECT_FALSE(game.may_save());
        const auto fuel = game.cargo().fuel;
        const auto mark = game.info(margin).trailer[3];
        game.cargo().fuel = fuel - 5; // (burnt or lost while it lasts)
        flown(*screen).hull = 40;
        destroy_sesh(*screen);
        game.walk->run_ticks(240);
        ASSERT_TRUE(screen->won());
        EXPECT_EQ(game.told.back(), "ended ambush won");
        EXPECT_EQ(game.var("encounter.ambush.on"), 0);
        EXPECT_TRUE(game.may_save());
        EXPECT_EQ(game.info(margin).trailer[3], mark) << "the system is not taken";
        EXPECT_EQ(game.var("visit.fleet_beaten"), 0) << "its usual fleet is not beaten";
        EXPECT_EQ(game.cargo().fuel, kept ? fuel - 5 : fuel) << "nor is the tank filled";
        const auto* const ship = game.view().player_model().declared();
        EXPECT_EQ(ship->hull, kept ? 40 : 100);
        EXPECT_EQ(flown(*screen).hull, kept ? 40 : 100) << "the cockpit's ship is the same";
    }
}

TEST(long_ebb_encounter, a_tug_lost_where_no_losses_stay_is_back_at_the_system) {
    SKIP_WITHOUT_LARGE_FILES();
    met game("starspeed_long_ebb_encounter_lost");
    ASSERT_TRUE(game.start());
    a_fight_at_margin(game, {true, true, false});
    ASSERT_TRUE(game.to(margin, 4));
    auto* const screen = game.cockpit();
    ASSERT_NE(screen, nullptr);
    game.walk->run_ticks(20);
    flown(*screen).hull = 0;
    for (int i = 0; i < 200 && game.var("encounter.ambush.on") == 1; ++i)
        game.walk->run_ticks(5);
    game.walk->run_ticks(30);
    EXPECT_EQ(game.told.back(), "ended ambush lost");
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    EXPECT_GT(game.view().player_model().declared()->hull, 0);
    EXPECT_GT(flown(*game.cockpit()).hull, 0);
    EXPECT_TRUE(game.may_save());
}

TEST(long_ebb_encounter, its_chance_passes_about_as_often_as_said_and_the_same_every_time) {
    int passed = 0;
    for (int game = 1; game <= 4000; ++game) {
        const bool one = games::supply::encounter_chance_passes(game * 7919, 3, "slag", 40);
        EXPECT_EQ(one, games::supply::encounter_chance_passes(game * 7919, 3, "slag", 40));
        passed += one ? 1 : 0;
    }
    EXPECT_NEAR(passed, 1600, 120);
    EXPECT_TRUE(games::supply::encounter_chance_passes(1, 1, "a", 100));
}

TEST(long_ebb_encounter, a_wrong_file_is_refused) {
    const auto read = [](const std::string& text) {
        return games::supply::read_place_encounter(text, "x", "encounters/x.json");
    };
    const std::string kite = R"("ships": [{"species": "vellid", "kind": "kite", "place": [0, 6000, 0]}])";
    EXPECT_TRUE(read(R"({"at": "Margin", )" + kite + "}"));
    EXPECT_TRUE(read(R"({"at": "Margin"})"));
    for (const std::string& bad : std::vector<std::string>{
             "{" + kite + "}", R"({"at": [], )" + kite + "}",
             R"({"at": "Margin", "chance": 0})", R"({"at": "Margin", "repeat": "twice"})",
             R"({"at": "Margin", "begins": "soon"})", R"({"at": "Margin", "keeps": {"hull": true}})",
             R"({"at": "Margin", "species": "vellid"})", R"({"at": "Margin", "level": 1})",
             R"({"at": "Margin", "when": [{"var": "a"}]})",
             R"({"at": "Margin", "ships": [{"species": "vellid", "kind": "kite"}]})",
             R"({"at": "Margin", "ships": [{"species": "vellid", "place": [0, 1, 0]}]})",
             R"({"at": "Margin", "ships": [{"species": "vellid", "kind": "kite", "place": [0, 1]}]})",
             R"({"at": "Margin", "player": {"heading": 0}})",
             R"({"at": "Margin", "speaks": "orrow", )" + kite + "}"})
        EXPECT_FALSE(read(bad)) << bad;
}

} // namespace
