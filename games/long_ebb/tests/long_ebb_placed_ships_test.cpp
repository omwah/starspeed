// The Long Ebb's ships placed one by one by an encounter, of one species and of several.
#include "games/common/screens/screens.h"
#include "games/common/supply/place_encounter.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
namespace supply = games::supply;
namespace wide = games::combat::wide;

constexpr int margin = 1;
constexpr int vellid = 2, orrow = 3, sesh = 4;

supply::encounter_ship kite(std::array<int, 3> at) { return {"vellid", {"kite", at, 32768, 0}}; }
supply::encounter_ship hammer(std::array<int, 3> at) { return {"orrow", {"hammer", at, 32768, 0}}; }
supply::encounter_ship spark(std::array<int, 3> at) { return {"orrow", {"spark", at, 32768, 0}}; }
supply::encounter_ship skiff(std::array<int, 3> at) { return {"sesh", {"skiff", at, 32768, 0}}; }

std::vector<supply::encounter_ship> ships_of_species(int species) {
    if (species == vellid)
        return {kite({-2250, 5400, 600}), kite({2250, 6300, -500})};
    if (species == orrow)
        return {hammer({0, 18000, 0}), spark({-5200, 18800, 1500})};
    return {skiff({9000, 15000, 0}), skiff({-9000, 15000, 0})};
}

struct placed : play {
    using play::play;
    std::vector<std::string> told;

    ::testing::AssertionResult start() {
        if (auto ok = begin(); !ok)
            return ok;
        auto& events = run.host->events();
        events.subscribe<games::hooks::fight_started>([this](games::hooks::fight_started& e) {
            told.push_back("started " + std::to_string(e.species));
        });
        events.subscribe<games::hooks::fight_ended>([this](games::hooks::fight_ended& e) {
            told.push_back("ended " + std::to_string(e.species) + " " + std::string(e.outcome));
        });
        events.subscribe<games::hooks::encounter_ended>([this](games::hooks::encounter_ended& e) {
            told.push_back("encounter " + e.outcome);
        });
        return ::testing::AssertionSuccess();
    }
    /// The pack's encounters give way to `one` at Margin, and the ship flies there.
    games::screens::combat_screen* meet(supply::place_encounter one) {
        one.at = {"Margin"};
        if (one.speaks.empty() && !one.ships.empty())
            one.speaks = one.ships.front().species;
        auto& all = const_cast<std::vector<supply::place_encounter>&>(
            run.game->content_of_game().place_encounters());
        all = {std::move(one)};
        run.game->world().get<games::trade::ship_cargo>(player()).fuel = 2000;
        vars()["mod.long-ebb.day"] = 4;
        if (!fly_to(margin))
            return nullptr;
        return dynamic_cast<games::screens::combat_screen*>(run.session->screens().top());
    }
    games::screens::combat_screen* meet(const std::vector<int>& species, bool fight = true) {
        supply::place_encounter one;
        one.name = "mixed";
        one.fight = fight;
        for (const int s : species) {
            const auto more = ships_of_species(s);
            one.ships.insert(one.ships.end(), more.begin(), more.end());
        }
        return meet(std::move(one));
    }
};

std::vector<int> ships_in(const wide::wide_world& w, int species) {
    std::vector<int> out;
    for (int i = 2; i < w.count; ++i) {
        const auto& o = w.bodies[static_cast<std::size_t>(i)];
        if (o.category == 5 && o.owner == species && o.state() != 0)
            out.push_back(i);
    }
    return out;
}

void destroy(wide::wide_world& w, int species) {
    for (const int i : ships_in(w, species))
        w.remove(i);
}

/// Runs `ticks` with the tug's hull kept whole.
void run_safely(placed& game, games::screens::combat_screen& screen, int ticks) {
    for (int done = 0; done < ticks; done += 10) {
        const_cast<games::combat::ship_model&>(screen.ship_model()).declared()->hull = 100;
        game.walk->run_ticks(10);
    }
}

TEST(long_ebb_placed, each_ship_and_your_own_are_where_the_file_says) {
    SKIP_WITHOUT_LARGE_FILES();
    placed game("starspeed_long_ebb_placed_where");
    ASSERT_TRUE(game.start());
    supply::place_encounter one;
    one.name = "where";
    one.player = supply::encounter_start{{100, -20000, 50}, 16384, 0};
    one.ships = {{"orrow", {"hammer", {0, 18000, 0}, 32768, 0}},
                 {"sesh", {"skiff", {9000, 15000, -700}, 16384, 1000}}};
    auto* const screen = game.meet(one);
    ASSERT_NE(screen, nullptr);
    const auto& w = wide_world_of(*screen);
    // (Nobody has moved yet: the cockpit has not run a frame.)
    EXPECT_EQ(w.bodies[0].at.x, 100 * fine_units);
    EXPECT_EQ(w.bodies[0].at.y, -20000 * fine_units);
    EXPECT_EQ(w.bodies[0].at.z, 50 * fine_units);
    EXPECT_EQ(w.bodies[0].heading16(), 16384);
    const auto hammers = ships_in(w, orrow), skiffs = ships_in(w, sesh);
    ASSERT_EQ(hammers.size(), 1u);
    ASSERT_EQ(skiffs.size(), 1u);
    const auto& h = w.bodies[static_cast<std::size_t>(hammers[0])];
    EXPECT_EQ(h.at.y, 18000 * fine_units) << "the pack's pace does not move it";
    EXPECT_EQ(h.heading16(), 32768);
    const auto& s = w.bodies[static_cast<std::size_t>(skiffs[0])];
    EXPECT_EQ(s.at.x, 9000 * fine_units);
    EXPECT_EQ(s.at.z, -700 * fine_units);
    EXPECT_EQ(s.heading16(), 16384);
    EXPECT_EQ(s.pitch16(), 1000);
}

TEST(long_ebb_placed, every_mix_flies_each_ship_as_its_own_and_is_won_when_all_are_gone) {
    SKIP_WITHOUT_LARGE_FILES();
    const std::vector<std::vector<int>> mixes{
        {vellid, orrow}, {vellid, sesh}, {orrow, sesh}, {sesh, orrow, vellid}};
    for (std::size_t m = 0; m < mixes.size(); ++m) {
        const auto& mix = mixes[m];
        SCOPED_TRACE(m);
        placed game(("starspeed_long_ebb_placed_mix" + std::to_string(m)).c_str());
        ASSERT_TRUE(game.start());
        auto* const screen = game.meet(mix);
        ASSERT_NE(screen, nullptr);
        auto& w = wide_world_of(*screen);
        run_safely(game, *screen, 60);
        std::set<int> files;
        for (const int species : mix) {
            const auto there = ships_in(w, species);
            ASSERT_EQ(there.size(), 2u) << species;
            const auto model = w.bodies[static_cast<std::size_t>(there[0])].model;
            files.insert(model >> 8);
            EXPECT_EQ(w.box_species(model), species) << "struck by its own species' boxes";
            EXPECT_EQ(model >> 8 == 1, species == mix.front()) << "the speaker's models are first";
        }
        EXPECT_EQ(files.size(), mix.size());
        // (The target key goes round every ship of every species.)
        std::set<int> targets;
        int at = -1;
        for (int step = 0; step < 40; ++step)
            if ((at = w.next_target(at, {}, mix.front())) >= 0)
                targets.insert(w.bodies[static_cast<std::size_t>(at)].owner);
        for (const int species : mix)
            EXPECT_TRUE(targets.contains(species)) << species;
        for (std::size_t k = 0; k + 1 < mix.size(); ++k) {
            destroy(w, mix[k]);
            run_safely(game, *screen, 30);
            EXPECT_FALSE(screen->won()) << "one species is left";
        }
        destroy(w, mix.back());
        game.walk->run_ticks(240);
        EXPECT_TRUE(screen->won());
        std::vector<int> sorted = mix;
        std::ranges::sort(sorted);
        std::vector<std::string> expected;
        for (const int s : sorted)
            expected.push_back("started " + std::to_string(s));
        for (const int s : sorted)
            expected.push_back("ended " + std::to_string(s) + " won");
        expected.push_back("encounter won");
        EXPECT_EQ(game.told, expected) << "once for each species, lowest number first";
    }
}

TEST(long_ebb_placed, the_same_mixed_fight_played_twice_is_the_same_at_every_tick) {
    SKIP_WITHOUT_LARGE_FILES();
    std::vector<std::uint64_t> first;
    for (int go = 0; go < 2; ++go) {
        placed game(go ? "starspeed_long_ebb_placed_again" : "starspeed_long_ebb_placed_once");
        ASSERT_TRUE(game.start());
        auto* const screen = game.meet({vellid, orrow, sesh});
        ASSERT_NE(screen, nullptr);
        std::vector<std::uint64_t> hashes;
        for (int i = 0; i < 300; ++i) {
            game.walk->run_ticks(3);
            hashes.push_back(screen->sim().hash());
        }
        if (go == 0)
            first = hashes;
        else
            EXPECT_EQ(first, hashes);
    }
}

TEST(long_ebb_placed, skiffs_run_when_a_skiff_is_lost_and_not_when_a_hammer_is) {
    SKIP_WITHOUT_LARGE_FILES();
    // (How far the skiff left is from the tug after twenty seconds.)
    double far[2] = {};
    for (const int lost : {orrow, sesh}) {
        placed game(lost == orrow ? "starspeed_long_ebb_placed_hammer_lost"
                                  : "starspeed_long_ebb_placed_skiff_lost");
        ASSERT_TRUE(game.start());
        auto* const screen = game.meet({orrow, sesh});
        ASSERT_NE(screen, nullptr);
        auto& w = wide_world_of(*screen);
        run_safely(game, *screen, 70);
        w.remove(ships_in(w, lost).front());
        run_safely(game, *screen, 1400);
        const auto left = ships_in(w, sesh);
        far[lost == sesh] =
            left.empty() ? 1e9 : static_cast<double>(w.distance(0, left.back()));
        if (lost == sesh) {
            EXPECT_EQ(w.phase, 2) << "the hammers are still fighting";
        }
    }
    EXPECT_GT(far[1], far[0] * 2) << far[0] << " " << far[1];
}

TEST(long_ebb_placed, each_species_runs_on_its_own_and_the_fight_retreats_when_all_have) {
    SKIP_WITHOUT_LARGE_FILES();
    placed game("starspeed_long_ebb_placed_running");
    ASSERT_TRUE(game.start());
    auto* const screen = game.meet({orrow, sesh});
    ASSERT_NE(screen, nullptr);
    auto& w = wide_world_of(*screen);
    run_safely(game, *screen, 70);
    ASSERT_EQ(w.phase, 2);
    w.flee(ships_in(w, sesh).front(), 0);
    EXPECT_EQ(w.phase, 2) << "the hammers are still fighting";
    w.thinking = sesh;
    EXPECT_EQ(w.phase_seen(), 3) << "the skiffs are in their retreat, as alone";
    w.thinking = orrow;
    EXPECT_EQ(w.phase_seen(), 2);
    w.thinking = 0;
    w.flee(ships_in(w, orrow).front(), 0);
    EXPECT_EQ(w.phase, 3) << "both have run, though both still have ships";
}

TEST(long_ebb_placed, a_shot_of_one_species_hits_another_and_its_kill_is_not_the_players) {
    SKIP_WITHOUT_LARGE_FILES();
    placed game("starspeed_long_ebb_placed_shot");
    ASSERT_TRUE(game.start());
    auto* const screen = game.meet({orrow, sesh}, false);
    ASSERT_NE(screen, nullptr);
    auto& w = wide_world_of(*screen);
    const int shooter = ships_in(w, orrow).front(), other = ships_in(w, sesh).front();
    const auto wounded = [&](int owner) {
        auto& a = w.bodies[static_cast<std::size_t>(shooter)];
        auto& b = w.bodies[static_cast<std::size_t>(other)];
        a.at = a.previous = {0, 40000 * fine_units, 0};
        a.drift = {};
        w.face(shooter, 0, 0, 0);
        b.at = b.previous = {0, 43000 * fine_units, 0};
        b.drift = {};
        b.speed = b.want_speed = 0;
        a.speed = a.want_speed = 0;
        b.damage_taken = 0;
        const int bolt = w.fire_bolt(shooter, 0, 3000, 80, 60);
        EXPECT_GE(bolt, 0);
        auto& shot = w.bodies[static_cast<std::size_t>(bolt)];
        shot.category = 1, shot.owner = static_cast<std::uint8_t>(owner), shot.model = 0x11;
        shot.speed = 1000;
        // (Set down clear of the ship that fired it, short of the other.)
        shot.at = shot.previous = {0, 42000 * fine_units, 0};
        for (int i = 0; i < 200; ++i) {
            b.at = b.previous = {0, 43000 * fine_units, 0};
            game.walk->run_ticks(1);
            if (b.damage_taken > 0)
                return true;
        }
        return false;
    };
    EXPECT_TRUE(wounded(orrow));
    EXPECT_EQ(w.bodies[static_cast<std::size_t>(shooter)].owner, orrow) << "no side is changed";

    // (A kill by another species is none of the player's; the same kill by the tug is.)
    auto& target = w.bodies[static_cast<std::size_t>(other)];
    target.hull = 1;
    const int before = w.score;
    ASSERT_TRUE(wounded(orrow));
    EXPECT_EQ(target.state(), 0) << "destroyed";
    EXPECT_EQ(w.score, before);
    EXPECT_TRUE(w.wrecks.empty());
}

TEST(long_ebb_placed, peace_by_the_one_that_speaks_ends_it_for_all_and_the_ships_stay) {
    SKIP_WITHOUT_LARGE_FILES();
    placed game("starspeed_long_ebb_placed_peace");
    ASSERT_TRUE(game.start());
    supply::place_encounter one;
    one.name = "last_copies"; // (the Vellid's talk about the case starts from it)
    one.ships = ships_of_species(vellid);
    one.ships.push_back(hammer({0, 18000, 0}));
    one.speaks = "vellid";
    ASSERT_NE(game.meet(one), nullptr);
    game.walk->run_ticks(30);
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(30);
    game.speaker = vellid;
    ASSERT_NE(game.talk(), nullptr);
    ASSERT_TRUE(game.say_all({"Not today."}));
    const auto* const talk = game.talk();
    game.say(talk && talk->runner().current() && !talk->runner().current()->continue_to.empty()
                 ? "Go on"
                 : "Leave");
    game.walk->run_ticks(30);
    EXPECT_EQ(game.told.back(), "encounter peace");
    EXPECT_TRUE(game.run.game->may_save_on("cockpit"));
    auto* const screen =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(screen, nullptr);
    const auto& w = wide_world_of(*screen);
    EXPECT_EQ(ships_in(w, vellid).size(), 2u);
    EXPECT_EQ(ships_in(w, orrow).size(), 1u);
    EXPECT_LT(w.phase, 2);
}

} // namespace
