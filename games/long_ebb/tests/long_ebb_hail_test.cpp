// A fleet met on a journey in The Long Ebb: the cockpit holds the ship, a key hails the fleet, and
// the talk decides between a fight and flying on (paying, a bluff, or leaving); a fight against
// each fleet can be won, the gauntlet pays a wake line, and the cockpit's stars and names are in
// place.
#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "audio/sound_driver.h"
#include "formats/modern/png.h"
#include "formats/modern/png_read.h"
#include "formats/modern/wav.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/encounters.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/travel_subsystem.h"
#include "games/common/trade/trade_components.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/travel_rules.h"
#include "games/common/pack/pack_game.h"
#include "games/common/replay.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/supply/cockpit_content_json.h"
#include "games/common/supply/flipbook_scene.h"
#include "games/common/trade/item_table.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_story.h"
#include "games/long_ebb/long_ebb_talk.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <functional>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using nlohmann::json;

/// The game, started to a new game on its chart, and what is needed to send the tug on a leg and
/// meet a fleet.
struct hail_game {
    explicit hail_game(const char* saves) : run(fresh_dir(saves)) {}

    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk))
            return ::testing::AssertionFailure() << "the title does not end";
        if (!new_game(*walk) || walk->screen_name() != "talk" ||
            !leave_the_first_talk(*walk, *run.session, *run.game))
            return ::testing::AssertionFailure() << "a new game does not open the chart";
        return ::testing::AssertionSuccess();
    }

    entt::entity player() const {
        for (const auto e : run.game->world().view<games::player_tag>())
            return e;
        return entt::null;
    }
    entt::entity system(int index) const {
        for (const auto e : run.game->world().view<games::star_system_info>())
            if (run.game->world().get<games::star_system_info>(e).index == index)
                return e;
        return entt::null;
    }
    auto& vars() { return run.game->world().get<games::variables>(player()).values; }
    std::int64_t var(const std::string& name) {
        const auto found = vars().find(name);
        return found == vars().end() ? 0 : found->second;
    }
    long long held(const char* id) const { return run.game->hold_count_of(id).value_or(-1); }
    /// Turns the rule `meetings_warn_first` (on in the pack) on or off for this game, in the data
    /// the campaign reads. Off, every fleet met holds the tug at once: the meeting itself is tested
    /// so, whatever the fleet's rule says (on, only a fleet that engages drops the tug into it).
    void warn_first(bool on) {
        const_cast<games::hooks::game_data&>(run.game->data()).rules.meetings_warn_first = on;
    }

    /// Sets the tug off for the system at `index`, with `species` set out to find it.
    ::testing::AssertionResult depart(int index, int species) {
        games::common::campaign_view_adapter(*run.game).meet_by_force(species);
        auto chart = run.game->make_named("chart", {});
        auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
        if (!map)
            return ::testing::AssertionFailure() << "there is no chart";
        run.session->screens().push(std::move(chart));
        walk->run_ticks(2);
        if (!map->select(system(index)))
            return ::testing::AssertionFailure() << "the chart does not have system " << index;
        // (The scene of the first departure from Harbour, which comes before the drive, is
        // skipped.)
        if (!press(*walk, "key:return") || !skip_scenes(*walk))
            return ::testing::AssertionFailure() << "the drive does not start";
        return ::testing::AssertionSuccess();
    }

    /// The cockpit of the meeting with a fleet, if that is what is on top: the tug held in the
    /// drive (`in_warp`), or, after a hail the fleet ignored, dropping out of it or in its own
    /// cockpit with the time that is left (`dropped_out`).
    games::screens::combat_screen* holding() {
        auto* const cockpit =
            dynamic_cast<games::screens::combat_screen*>(run.session->screens().top());
        return cockpit && cockpit->journey_meeting() ? cockpit : nullptr;
    }
    /// The cockpit on top, if it is the meeting held in the drive: the stars rush by, the tug is
    /// not flown, the fleet's ship turns in the target's display.
    games::screens::combat_screen* in_warp() {
        auto* const cockpit =
            dynamic_cast<games::screens::combat_screen*>(run.session->screens().top());
        return cockpit && cockpit->warp_meeting() && cockpit->driving() ? cockpit : nullptr;
    }
    /// The cockpit on top, if it is a meeting that has the tug out of the drive and its own: the
    /// open meeting a hail the fleet ignored drops the tug into.
    games::screens::combat_screen* dropped_out() {
        auto* const cockpit =
            dynamic_cast<games::screens::combat_screen*>(run.session->screens().top());
        return cockpit && cockpit->meeting_open() && !cockpit->driving() && !cockpit->coming_in()
                   ? cockpit
                   : nullptr;
    }
    /// The cockpit of a fight that has begun, if that is what is on top.
    games::screens::combat_screen* fighting() {
        auto* const cockpit =
            dynamic_cast<games::screens::combat_screen*>(run.session->screens().top());
        return cockpit && !cockpit->passing() && cockpit->sim().status().phase == 2 ? cockpit
                                                                                    : nullptr;
    }
    /// The talk on top, which a hail wraps.
    games::screens::conversation_screen* talk() {
        auto* top = run.session->screens().top();
        if (auto* const wrapped = dynamic_cast<games::common::then_screen*>(top))
            top = wrapped->inner();
        return dynamic_cast<games::screens::conversation_screen*>(top);
    }
    /// Runs until `done` or the ticks are spent.
    template <class Done> bool until(int ticks, Done done) {
        for (int t = 0; t < ticks; t += 5) {
            if (done())
                return true;
            if (!walk->run_ticks(5))
                return false;
        }
        return done();
    }
    /// Runs until a fleet holds the ship (the journey meets it on its first leg).
    bool meets() {
        return until(3000, [&] { return holding() != nullptr; });
    }
    /// The cockpit on top, if it is the meeting with a fleet near (the same as `holding`: the
    /// meeting is the warning, and holds nothing).
    games::screens::combat_screen* warning() { return holding(); }
    /// Runs until the tug is warned of a fleet near (the journey meets it on its first leg).
    bool warned() {
        return until(3000, [&] { return warning() != nullptr; });
    }
    /// Whether the top screen is a cockpit that is neither in the drive nor coming out of it.
    bool at_rest() {
        const auto* const cockpit =
            dynamic_cast<games::screens::combat_screen*>(run.session->screens().top());
        return cockpit && !cockpit->driving() && !cockpit->coming_in();
    }
    /// Runs until the tug is at the system at `index`, on its page, the chart or the cockpit there.
    bool arrives(int index) {
        return until(6000, [&] {
            const auto name = walk->screen_name();
            return run.game->world().get<games::location>(player()).system == system(index) &&
                   (name == "system_view" || name == "chart" || at_rest());
        });
    }
    /// Presses the line of the talk called `label` (its words are the speaker's file); false if it
    /// is not offered.
    bool say(const char* speaker, const std::string& label) {
        auto* const t = talk();
        if (!t || !t->runner().current())
            return false;
        std::ifstream in(game_dir + "/words/" + speaker + ".json");
        std::ostringstream text;
        text << in.rdbuf();
        const auto words = json::parse(text.str());
        const auto& state = *t->runner().current();
        if (!state.continue_to.empty())
            return label == "Go on" && (t->pick(0), walk->run_ticks(30));
        const auto& lines = t->runner().lines();
        for (std::size_t k = 0; k < lines.size(); ++k)
            if (words.at("labels").at(static_cast<std::size_t>(state.list.at(lines[k]).text)) ==
                label) {
                t->pick(k);
                return walk->run_ticks(30);
            }
        // (A button the talk leaves out is not counted: the ones after it move up.)
        const auto& right = words.at("nodes").at(static_cast<std::size_t>(state.node)).at("right");
        std::size_t shown = 0;
        for (std::size_t b = 0; b < right.size(); ++b) {
            if (!state.list.empty() && b < state.choices.size() &&
                t->runner().hides(state.choices[b]) && t->shown_translator() &&
                t->shown_translator()->ship_talk)
                continue;
            if (right[b] == label) {
                t->pick(lines.size() + shown);
                return walk->run_ticks(30);
            }
            ++shown;
        }
        return false;
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
};

/// How many ships of `species` the fight's table holds.
int ships_of(const games::screens::combat_screen& screen, int species) {
    int found = 0;
    const auto& sim = screen.sim();
    for (int i = 2; i < sim.count(); ++i)
        if (sim.at(i).category == 5 && sim.at(i).owner == species)
            ++found;
    return found;
}

/// Destroys every ship of `species` the fight holds, the way a lance that hit them would.
void destroy_fleet(games::screens::combat_screen& screen, int species) {
    auto& world = wide_world_of(screen);
    for (int i = 2; i < world.count; ++i) {
        const auto& o = world.bodies[static_cast<std::size_t>(i)];
        if (o.category == 5 && o.owner == species && o.state() != 0)
            world.remove(i);
    }
}

/// The line the cockpit puts up while the fleet of `species` (by name) is met (defined below).
std::string passing_line(const char* species);

/// Whether an Orrow patrol that has set out to find the tug, left unanswered, attacks it on its
/// journey to the system at index 3. The patrol is always met in the tug's own cockpit, which is
/// never held; one that attacks opens its fight at its time; one that does not lets the tug go, and
/// the tug must arrive.
::testing::AssertionResult orrow_attack_follows(hail_game& game, bool expected) {
    if (auto ok = game.depart(3, 3); !ok)
        return ok;
    if (!game.warned())
        return ::testing::AssertionFailure() << "the patrol is not met";
    const bool attacked = game.until(3000, [&] { return game.fighting() != nullptr; });
    if (attacked != expected)
        return ::testing::AssertionFailure()
               << (attacked ? "the patrol attacked" : "the patrol let the tug go")
               << " at a grievance of " << game.var("species.3.standing");
    if (!expected && !game.arrives(3))
        return ::testing::AssertionFailure() << "the tug does not go on";
    return ::testing::AssertionSuccess();
}

/// Presses `key_name` with an Alt held.
void with_alt(hail_game& game, const char* key_name) {
    game.walk->feed(key("key:left_alt", true));
    game.walk->run_ticks(1);
    press(*game.walk, key_name);
    game.walk->feed(key("key:left_alt", false));
    game.walk->run_ticks(6);
}

/// Types `name` into the save and load dialog on top and takes it.
::testing::AssertionResult name_it(hail_game& game, const std::string& name) {
    if (game.walk->screen_name() != "file_dialog")
        return ::testing::AssertionFailure() << "no dialog; on top: " << game.walk->screen_name();
    for (const char c : name)
        press(*game.walk, ("key:" + std::string(1, c)).c_str());
    press(*game.walk, "key:return");
    game.walk->run_ticks(8);
    return ::testing::AssertionSuccess();
}

} // namespace

TEST(long_ebb_hail, the_orrow_attack_from_a_grievance_of_fourteen_and_not_below_it) {
    SKIP_WITHOUT_LARGE_FILES();
    // The design: the Orrow attack when their grievance is at least 14; a new game starts them
    // at 16.
    {
        hail_game game("starspeed_long_ebb_hail_orrow_new");
        ASSERT_TRUE(game.begin());
        EXPECT_EQ(game.var("species.3.standing"), 16);
        EXPECT_TRUE(orrow_attack_follows(game, true));
    }
    {
        hail_game game("starspeed_long_ebb_hail_orrow_fourteen");
        ASSERT_TRUE(game.begin());
        game.vars()["species.3.standing"] = 14;
        EXPECT_TRUE(orrow_attack_follows(game, true));
    }
    {
        hail_game game("starspeed_long_ebb_hail_orrow_thirteen");
        ASSERT_TRUE(game.begin());
        game.vars()["species.3.standing"] = 13;
        EXPECT_TRUE(orrow_attack_follows(game, false));
    }
}

TEST(long_ebb_hail, ice_mined_at_slag_brings_the_orrow_to_attack_once_it_lifts_the_grievance) {
    SKIP_WITHOUT_LARGE_FILES();
    {
        hail_game game("starspeed_long_ebb_hail_orrow_slag_before");
        ASSERT_TRUE(game.begin());
        game.vars()["species.3.standing"] = 11;
        EXPECT_TRUE(orrow_attack_follows(game, false));
    }
    // Mined at Slag, answered at the next arrival or talk: 11 and one deposit's 3 is 14.
    hail_game game("starspeed_long_ebb_hail_orrow_slag");
    ASSERT_TRUE(game.begin());
    game.vars()["species.3.standing"] = 11;
    game.vars()["mod.long-ebb.slag_mined"] = 1;
    games::common::campaign_view_adapter view(*game.run.game);
    games::long_ebb::story::reconcile(view);
    EXPECT_EQ(game.var("species.3.standing"), 14);
    EXPECT_TRUE(orrow_attack_follows(game, true));
}

TEST(long_ebb_hail, a_broken_oath_ends_the_treaty_and_brings_the_orrow_to_attack) {
    SKIP_WITHOUT_LARGE_FILES();
    {
        // Sworn: the treaty is held and the grievance is low, so the patrol (set out to find the
        // tug all the same) lets it go.
        hail_game sworn("starspeed_long_ebb_hail_orrow_sworn");
        ASSERT_TRUE(sworn.begin());
        sworn.vars()["ebb.oath"] = 1;
        sworn.vars()["species.3.treaty"] = 1;
        sworn.vars()["species.3.standing"] = 5;
        EXPECT_TRUE(orrow_attack_follows(sworn, false));
    }
    // A deal that breaks the oath: the treaty ends and the grievance is 20.
    hail_game game("starspeed_long_ebb_hail_orrow_oath");
    ASSERT_TRUE(game.begin());
    game.vars()["ebb.oath"] = 1;
    game.vars()["species.3.treaty"] = 1;
    game.vars()["species.3.standing"] = 5;
    game.vars()["mod.long-ebb.oath_breaches"] = 1;
    games::common::campaign_view_adapter view(*game.run.game);
    games::long_ebb::story::reconcile(view);
    EXPECT_EQ(game.var("species.3.treaty"), 0);
    EXPECT_EQ(game.var("species.3.standing"), 20);
    EXPECT_TRUE(orrow_attack_follows(game, true));
}

TEST(long_ebb_hail, a_fight_won_against_the_orrow_while_their_weld_is_held_is_a_wrong) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_orrow_wrong");
    ASSERT_TRUE(game.begin());
    games::common::campaign_view_adapter(*game.run.game)
        .cargo()
        .add(game.run.host->data().items->find("keel_weld"), 1);
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.meets());
    ASSERT_TRUE(game.until(1500, [&] { return game.fighting() != nullptr; }));
    auto* const fight = game.fighting();
    destroy_fleet(*fight, 3);
    game.walk->run_ticks(240);
    ASSERT_TRUE(fight->won());
    press(*game.walk, "key:return");
    game.walk->run_ticks(60);
    EXPECT_EQ(game.var("mod.long-ebb.fought_orrow"), 1)
        << "a won fight, the weld held: a wrong to the Orrow";
    EXPECT_EQ(game.var("mod.long-ebb.fought_sesh"), 0);
}

TEST(long_ebb_hail, an_orrow_patrol_is_hailed_and_told_the_ark_is_dying_and_the_journey_goes_on) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_orrow");
    ASSERT_TRUE(game.begin());
    game.vars()["species.3.standing"] = 13; // (a patrol that answers a hail: the Orrow attack from 14, and ignore it)
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.meets()) << "the tug's own cockpit has the patrol's line up";
    EXPECT_EQ(game.holding()->banner(), passing_line("orrow")) << "the patrol is met";
    ASSERT_TRUE(press(*game.walk, "key:o")) << "the hail key hails";
    ASSERT_NE(game.talk(), nullptr) << "the hail opens the Orrow's talk";
    EXPECT_EQ(game.var(games::long_ebb::meeting_variable), 1) << "the talk is at no system";
    ASSERT_TRUE(game.say("orrow", "My ark is dying."));
    ASSERT_TRUE(game.say("orrow", "Leave"));
    EXPECT_EQ(game.talk(), nullptr);
    EXPECT_EQ(game.var(games::long_ebb::meeting_variable), 0);
    EXPECT_EQ(game.fighting(), nullptr) << "no shot is fired";
    EXPECT_TRUE(game.arrives(3)) << "the journey goes on to the system it was bound for";
    EXPECT_EQ(game.var("species.3.standing"), 12) << "the answer is what the talk costs the Orrow";
}

TEST(long_ebb_hail, the_orrow_who_are_left_unanswered_attack_and_the_fight_is_won) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_orrow_fight");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.meets());
    ASSERT_TRUE(game.until(1000, [&] { return game.fighting() != nullptr; }))
        << "the moment passes and the patrol opens fire";
    auto* const fight = game.fighting();
    EXPECT_EQ(ships_of(*fight, 3), 2);
    destroy_fleet(*fight, 3);
    game.walk->run_ticks(240);
    EXPECT_TRUE(fight->won());
}

TEST(long_ebb_hail, a_hail_that_ends_in_an_attack_opens_the_fight) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_refuse");
    ASSERT_TRUE(game.begin());
    game.vars()["species.3.standing"] = 13; // (a patrol that answers a hail: the Orrow attack from 14, and ignore it)
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.meets());
    ASSERT_TRUE(press(*game.walk, "key:o"));
    ASSERT_NE(game.talk(), nullptr);
    ASSERT_TRUE(game.say("orrow", "I owe the forge nothing."));
    ASSERT_TRUE(game.say("orrow", "Then I will go."));
    ASSERT_TRUE(game.until(400, [&] { return game.fighting() != nullptr; }))
        << "the talk ended with the patrol attacking";
    EXPECT_EQ(game.var("species.3.standing"), 16);
}

TEST(long_ebb_hail, the_vellid_are_hailed_and_let_the_ship_go_and_their_kites_never_fire) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_vellid");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(game.warned()) << "the kites are warned of, the tug in the drive";
    ASSERT_TRUE(press(*game.walk, "key:o"));
    ASSERT_NE(game.talk(), nullptr);
    ASSERT_TRUE(game.say("vellid", "Go on"));
    ASSERT_TRUE(game.say("vellid", "Leave"));
    EXPECT_EQ(game.fighting(), nullptr);
    EXPECT_TRUE(game.arrives(3));
}

TEST(long_ebb_hail, a_hail_in_a_meeting_is_by_radio_and_spends_no_hail_buoy) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_buoy_spent");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(game.held("hail_buoy"), 6);
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(game.warned());
    ASSERT_TRUE(press(*game.walk, "key:o"));
    ASSERT_NE(game.talk(), nullptr);
    EXPECT_EQ(game.held("hail_buoy"), 6) << "the buoys are the probe's: a hail costs none";
    ASSERT_TRUE(game.say("vellid", "Go on"));
    ASSERT_TRUE(game.say("vellid", "Leave"));
    ASSERT_TRUE(game.arrives(3));
    EXPECT_EQ(game.held("hail_buoy"), 6);
}

TEST(long_ebb_hail, with_no_hail_buoy_aboard_a_hail_is_made_all_the_same) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_buoy_none");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(game.warned());
    // (Taken out on the way: Harbour makes the tug up as it sets out.)
    games::common::campaign_view_adapter(*game.run.game)
        .cargo()
        .add(game.run.host->data().items->find("hail_buoy"), -6);
    ASSERT_EQ(game.held("hail_buoy"), 0);
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(2);
    EXPECT_NE(game.talk(), nullptr) << "the hail opens the talk: it needs no buoy";
    EXPECT_EQ(game.held("hail_buoy"), 0);
    ASSERT_TRUE(game.say("vellid", "Go on"));
    ASSERT_TRUE(game.say("vellid", "Leave"));
    EXPECT_TRUE(game.arrives(3)) << "the kites are passed";
}

TEST(long_ebb_hail, a_hail_is_free_whatever_the_pack_names_as_the_probes_item_or_its_rules_say) {
    SKIP_WITHOUT_LARGE_FILES();
    // (The buoys are for probing the properties of a system: the pack's `probe_item` and its two probe rules do not
    // touch a hail, which is by radio.)
    for (const bool named : {true, false}) {
        hail_game game(named ? "starspeed_long_ebb_hail_buoy_free_named" : "starspeed_long_ebb_hail_buoy_free");
        ASSERT_TRUE(game.begin());
        if (!named) {
            const_cast<games::hooks::game_data&>(game.run.game->data()).fight_shape.probe_item.clear();
            auto& rules = const_cast<games::hooks::game_data&>(game.run.game->data()).rules;
            rules.warning_probe_spends = false;
            rules.probes_always_spend = false;
        } else {
            EXPECT_EQ(game.run.game->data().fight_shape.probe_item, "hail_buoy");
            EXPECT_TRUE(game.run.game->data().rules.probes_always_spend);
        }
        ASSERT_TRUE(game.depart(3, 2));
        ASSERT_TRUE(game.warned());
        ASSERT_TRUE(press(*game.walk, "key:o"));
        ASSERT_NE(game.talk(), nullptr);
        EXPECT_EQ(game.held("hail_buoy"), 6);
    }
}

TEST(long_ebb_hail, the_probe_key_in_a_meeting_is_no_hail_and_hailing_needs_no_buoy_in_the_hold_or_the_tug) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_buoy_meeting");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(game.meets());
    auto* const meeting = game.in_warp();
    ASSERT_NE(meeting, nullptr);
    auto view = games::common::campaign_view_adapter(*game.run.game);
    const int buoy = game.run.host->data().items->find("hail_buoy");
    // The probe key does nothing in the drive: no hail, no buoy spent, no probe.
    ASSERT_TRUE(press(*game.walk, "key:p"));
    game.walk->run_ticks(4);
    EXPECT_EQ(game.talk(), nullptr) << "the probe key is not the hail";
    EXPECT_EQ(game.in_warp(), meeting);
    EXPECT_EQ(game.held("hail_buoy"), 6);
    view.cargo().add(buoy, -6);
    ASSERT_EQ(game.held("hail_buoy"), 0);
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(2);
    EXPECT_NE(game.talk(), nullptr) << "no buoy is needed to hail";
    EXPECT_EQ(game.held("hail_buoy"), 0);
}

TEST(long_ebb_hail, the_hornet_launches_while_the_vellid_hail_and_the_lance_stays_cold) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_hornet");
    ASSERT_TRUE(game.begin());
    // (The Vellid at a hail: they do not fight, and a shot at them is refused.)
    auto screen = game.run.game->make_combat(2, 1, true);
    auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(screen.get());
    ASSERT_NE(cockpit, nullptr);
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(10);
    ASSERT_EQ(cockpit->sim().status().phase, 0) << "the Vellid have not turned on the ship";
    ASSERT_EQ(cockpit->sim().viewpoint(), 0);
    ASSERT_TRUE(press(*game.walk, "key:h"));
    game.walk->run_ticks(8);
    EXPECT_GE(cockpit->sim().viewpoint(), 2) << "the hornet is launched and flown";
    EXPECT_EQ(cockpit->sim().status().phase, 0) << "and that is no hostility";
    // The lance and the missiles are still refused, and a flown hornet's blasters are the lance.
    EXPECT_FALSE(wide_world_of(*cockpit).weapon_chosen(3));
    EXPECT_FALSE(wide_world_of(*cockpit).weapon_chosen(0));
    EXPECT_FALSE(wide_world_of(*cockpit).weapon_chosen(1));
    EXPECT_EQ(cockpit->sim().status().phase, 0);
    // The pack's number is what lets it.
    std::ifstream in(game_dir + "/rules/fight.json");
    std::ostringstream text;
    text << in.rdbuf();
    EXPECT_EQ(json::parse(text.str()).at("fighter_launch_in_hail"), 1);
}

TEST(long_ebb_hail,
     a_fleet_that_is_not_hailed_and_does_not_attack_is_passed_and_the_journey_goes_on) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_passed");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(game.warned());
    EXPECT_TRUE(game.arrives(3)) << "the moment passes and nothing is fired";
    EXPECT_EQ(game.var("species.2.met"), 0);
}

TEST(long_ebb_hail, the_sesh_toll_is_paid_in_ice_and_the_gauntlet_is_put_off) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_toll");
    ASSERT_TRUE(game.begin());
    game.vars()["ebb.gauntlet"] = 1;
    games::common::campaign_view_adapter(*game.run.game)
        .cargo()
        .add(game.run.host->data().items->find("ballast_ice"), 1);
    ASSERT_TRUE(game.depart(3, 0))
        << "the gauntlet waits: the skiffs meet the next leg, and attack";
    ASSERT_TRUE(game.meets());
    EXPECT_EQ(game.holding()->banner(), passing_line("sesh")) << "the skiffs are met";
    ASSERT_TRUE(press(*game.walk, "key:o"));
    ASSERT_NE(game.talk(), nullptr);
    ASSERT_TRUE(game.say("sesh", "One ice."));
    ASSERT_TRUE(game.say("sesh", "Go on"));
    EXPECT_EQ(game.held("ballast_ice"), 0) << "the toll is taken";
    EXPECT_EQ(game.var("ebb.toll_paid"), 1);
    EXPECT_EQ(game.fighting(), nullptr) << "paid: no fight";
    EXPECT_EQ(game.held("wake_line"), 0);
}

TEST(long_ebb_hail, the_one_ice_the_starting_pod_mines_pays_the_sesh_toll) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_toll_mined");
    ASSERT_TRUE(game.begin());
    game.vars()["ebb.gauntlet"] = 1;
    auto& world = game.run.game->world();
    world.get<games::location>(game.player()).system = game.system(6);
    world.get<games::star_system_info>(game.system(6)).trailer[1] = 1;
    world.get<games::star_system_info>(game.system(6)).trailer[2] = 1;
    auto screen = game.run.game->make_page_here();
    auto* const page = dynamic_cast<games::screens::system_screen*>(screen.get());
    ASSERT_NE(page, nullptr);
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(2);
    for (int i = 0; i < 6 && page->chosen_action() != 2; ++i)
        press(*game.walk, "key:down");
    ASSERT_EQ(page->chosen_action(), 2);
    ASSERT_TRUE(press(*game.walk, "key:return"));
    ASSERT_EQ(game.held("ballast_ice"), 1);
    game.run.session->screens().pop();
    ASSERT_TRUE(game.depart(3, 0));
    ASSERT_TRUE(game.meets());
    ASSERT_TRUE(press(*game.walk, "key:o"));
    ASSERT_NE(game.talk(), nullptr);
    ASSERT_TRUE(game.say("sesh", "One ice."));
    ASSERT_TRUE(game.say("sesh", "Go on"));
    EXPECT_EQ(game.held("ballast_ice"), 0) << "the toll is taken";
    EXPECT_EQ(game.var("ebb.toll_paid"), 1);
}

TEST(long_ebb_hail, a_wager_is_won_with_respect_and_the_sesh_let_the_ship_go) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_wager");
    ASSERT_TRUE(game.begin());
    game.vars()["ebb.gauntlet"] = 1;
    game.vars()["ebb.respect"] = 1;
    ASSERT_TRUE(game.depart(3, 0));
    ASSERT_TRUE(game.meets());
    ASSERT_TRUE(press(*game.walk, "key:o"));
    ASSERT_TRUE(game.say("sesh", "I wager I reach the dark before you."));
    ASSERT_TRUE(game.say("sesh", "Go on"));
    EXPECT_EQ(game.fighting(), nullptr) << "the bluff holds";
    EXPECT_EQ(game.var("mod.long-ebb.wagers_won"), 1);
}

TEST(long_ebb_hail, a_wager_without_respect_is_lost_and_the_skiffs_attack) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_wager_lost");
    ASSERT_TRUE(game.begin());
    game.vars()["ebb.gauntlet"] = 1;
    ASSERT_TRUE(game.depart(3, 0));
    ASSERT_TRUE(game.meets());
    ASSERT_TRUE(press(*game.walk, "key:o"));
    ASSERT_TRUE(game.say("sesh", "I wager I reach the dark before you."));
    ASSERT_TRUE(game.say("sesh", "Go on"));
    ASSERT_TRUE(game.until(400, [&] { return game.fighting() != nullptr; }));
    EXPECT_EQ(game.var("species.4.standing"), 14) << "the grievance a lost wager adds";
}

TEST(long_ebb_hail, the_gauntlet_won_puts_a_wake_line_in_the_hold_and_wrongs_no_one) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_gauntlet");
    ASSERT_TRUE(game.begin());
    game.vars()["ebb.gauntlet"] = 1;
    ASSERT_TRUE(game.depart(3, 0));
    ASSERT_TRUE(game.meets());
    ASSERT_TRUE(game.until(1000, [&] { return game.fighting() != nullptr; }))
        << "left unhailed the skiffs attack";
    auto* const fight = game.fighting();
    EXPECT_EQ(ships_of(*fight, 4), 2);
    EXPECT_EQ(game.held("wake_line"), 0);
    destroy_fleet(*fight, 4);
    game.walk->run_ticks(240);
    ASSERT_TRUE(fight->won());
    // (Leaving the won cockpit ends the fight, which is when the hold is changed.)
    press(*game.walk, "key:return");
    game.walk->run_ticks(60);
    EXPECT_EQ(game.held("wake_line"), 1) << "the wake line is the gauntlet's wage";
    EXPECT_EQ(game.var("ebb.skiffs_beaten"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.loan_sesh"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.fought_sesh"), 0) << "the wage is not a wrong";
}

TEST(long_ebb_hail, the_wingmans_wager_won_puts_a_wingman_aboard_and_wrongs_no_one) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_wing_wager");
    ASSERT_TRUE(game.begin());
    game.vars()["ebb.wing_wager"] = 1;
    games::common::campaign_view_adapter(*game.run.game)
        .cargo()
        .add(game.run.host->data().items->find("wake_line"), 1);
    ASSERT_TRUE(game.depart(3, 0)) << "the wager waits: the skiffs meet the next leg, and attack";
    ASSERT_TRUE(game.meets());
    EXPECT_EQ(game.holding()->banner(), passing_line("sesh")) << "the skiffs are met";
    ASSERT_TRUE(game.until(1500, [&] { return game.fighting() != nullptr; }))
        << "left unhailed the skiffs attack";
    auto* const fight = game.fighting();
    EXPECT_EQ(ships_of(*fight, 4), 3) << "three skiffs";
    EXPECT_EQ(game.held("wing_mind"), 0);
    destroy_fleet(*fight, 4);
    game.walk->run_ticks(240);
    ASSERT_TRUE(fight->won());
    press(*game.walk, "key:return");
    game.walk->run_ticks(60);
    EXPECT_EQ(game.held("wing_mind"), 1);
    EXPECT_EQ(game.var("ebb.wing_wager"), 0);
    EXPECT_EQ(game.var("ebb.skiffs_beaten"), 0);
    EXPECT_EQ(game.held("wake_line"), 1);
    EXPECT_EQ(game.var("mod.long-ebb.fought_sesh"), 0) << "a wager is not a wrong";
    EXPECT_EQ(game.var("mod.long-ebb.wing_prize"), 0);
}

TEST(long_ebb_hail, a_toll_puts_the_wingmans_wager_off_and_does_not_end_it) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_wing_toll");
    ASSERT_TRUE(game.begin());
    game.vars()["ebb.wing_wager"] = 1;
    games::common::campaign_view_adapter(*game.run.game)
        .cargo()
        .add(game.run.host->data().items->find("ballast_ice"), 1);
    ASSERT_TRUE(game.depart(3, 0));
    ASSERT_TRUE(game.meets());
    ASSERT_TRUE(press(*game.walk, "key:o"));
    ASSERT_TRUE(game.say("sesh", "One ice."));
    ASSERT_TRUE(game.say("sesh", "Go on"));
    EXPECT_EQ(game.fighting(), nullptr) << "paid: no fight";
    EXPECT_EQ(game.var("ebb.wing_wager"), 1);
    EXPECT_EQ(game.held("wing_mind"), 0);
}

TEST(long_ebb_hail, the_wingmans_wager_can_be_fought_by_a_friend_of_the_sesh) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const bool ready : {false, true}) {
        SCOPED_TRACE(ready ? "ready" : "not yet");
        hail_game game(ready ? "starspeed_long_ebb_hail_wing_friend"
                             : "starspeed_long_ebb_hail_wing_friend_not_yet");
        ASSERT_TRUE(game.begin());
        game.vars()["ebb.wing_wager"] = 1;
        game.vars()["ebb.gauntlet"] = 1;
        game.vars()["ebb.skiffs_beaten"] = 1;
        game.vars()["ebb.even"] = 1;
        game.vars()["species.4.treaty"] = 1;
        ASSERT_TRUE(game.depart(3, 0));
        ASSERT_TRUE(game.meets());
        ASSERT_TRUE(press(*game.walk, "key:o"));
        ASSERT_NE(game.talk(), nullptr);
        EXPECT_FALSE(game.say("sesh", "One ice.")) << "no toll of a friend";
        ASSERT_TRUE(game.say("sesh", ready ? "Ready." : "Not yet."));
        if (!ready) {
            game.walk->run_ticks(400);
            EXPECT_EQ(game.fighting(), nullptr);
            EXPECT_EQ(game.var("ebb.wing_wager"), 1);
            continue;
        }
        ASSERT_TRUE(game.until(1000, [&] { return game.fighting() != nullptr; }));
        auto* const fight = game.fighting();
        EXPECT_EQ(ships_of(*fight, 4), 3);
        destroy_fleet(*fight, 4);
        game.walk->run_ticks(240);
        ASSERT_TRUE(fight->won());
        press(*game.walk, "key:return");
        game.walk->run_ticks(60);
        EXPECT_EQ(game.held("wing_mind"), 1);
    }
}

TEST(long_ebb_hail, the_hammer_comes_on_the_skiffs_circle_and_each_fleet_hits_as_its_people_do) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_hits");
    ASSERT_TRUE(game.begin());
    EXPECT_EQ(game.run.host->data().traits(3)->hits, games::combat::hit_effect::breaks);
    EXPECT_EQ(game.run.host->data().traits(4)->hits, games::combat::hit_effect::upsets);
    // The hammer ships close on a tug that sits still, until they are at its side.
    auto screen = game.run.game->make_combat(3, 1, false);
    auto* const fight = dynamic_cast<games::screens::combat_screen*>(screen.get());
    ASSERT_NE(fight, nullptr);
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(10);
    auto gap_to_hammer = [&] {
        const auto& sim = fight->sim();
        int least = 1 << 20;
        for (int i = 2; i < sim.count(); ++i) {
            const auto o = sim.at(i);
            if (o.category == 5 && o.owner == 3 && o.radius > 1000)
                least = std::min(least, sim.wide()->world_ref().distance(0, i));
        }
        return least;
    };
    const int start = gap_to_hammer();
    game.walk->run_ticks(1500);
    EXPECT_LT(gap_to_hammer(), start - 500) << "the hammer rams its way in";
}

TEST(long_ebb_hail, the_cockpit_has_its_stars_and_names_from_the_games_own_table) {
    SKIP_WITHOUT_LARGE_FILES();
    std::ifstream in(game_dir + "/content/cockpit.json");
    std::ostringstream text;
    text << in.rdbuf();
    const auto content =
        games::supply::read_cockpit_content_json(text.str(), "content/cockpit.json");
    ASSERT_TRUE(content) << content.error().message;
    ASSERT_TRUE(content->stars.has_value());
    EXPECT_GT(content->stars->colours[4], content->stars->colours[0])
        << "stars have more than one brightness";
    EXPECT_NE(content->stars->speeds[8], 0) << "a moving ship pushes the stars";
    ASSERT_EQ(content->system_names.size(), 6u)
        << "one name for each of the ship's bays, and one for the hull";
    EXPECT_EQ(content->system_names[0], "Drive");
    EXPECT_EQ(content->system_names[5], "Hull");
}

// ---- The meeting is flown: a fleet no longer attacks as it is met ----

namespace {

/// Raises the tug's speed with the throttle key, for a few ticks.
bool throttle_up(hail_game& game) {
    return press(*game.walk, "key:=") && game.walk->run_ticks(3);
}

/// Turns the tug (the key held for a while); the turn is not made in a meeting and is no approach.
bool turn_the_tug(hail_game& game) {
    for (int i = 0; i < 20; ++i)
        if (!press(*game.walk, "key:left"))
            return false;
    return true;
}

} // namespace

TEST(long_ebb_hail,
     a_meeting_with_the_orrow_at_a_grievance_of_sixteen_does_not_open_a_fight_on_arrival) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_orrow_arrival");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(game.var("species.3.standing"), 16);
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.meets());
    game.walk->run_ticks(300);
    EXPECT_NE(game.holding(), nullptr) << "the patrol is still only met, a few seconds on";
    EXPECT_EQ(game.fighting(), nullptr);
    EXPECT_EQ(game.talk(), nullptr);
}

TEST(long_ebb_hail, the_orrow_warn_a_tug_that_speeds_up_toward_them_and_then_the_fight_begins) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_orrow_warning");
    ASSERT_TRUE(game.begin());
    // (A grievance of 13: the patrol does not attack at its time. The tug is held in the drive, and
    // the throttle is not answered there: the pilot is not warned off and the patrol does not
    // fight, and nothing the pilot does with the throttle ends the meeting early.)
    game.vars()["species.3.standing"] = 13;
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.meets());
    for (int i = 0; i < 4; ++i)
        ASSERT_TRUE(throttle_up(game));
    EXPECT_EQ(game.holding()->throttle(), games::screens::combat_screen::coming_in_speed)
        << "the drive's speed is held: the throttle is not answered in the drive";
    EXPECT_NE(game.holding()->banner(), "The Orrow signal: turn back or we fight.");
    EXPECT_EQ(game.talk(), nullptr) << "a warrior does not hail";
    game.walk->run_ticks(100);
    EXPECT_NE(game.in_warp(), nullptr) << "the meeting goes on, the tug in the drive";
    EXPECT_EQ(game.fighting(), nullptr) << "a faster tug is no cause for a fight";
    EXPECT_FALSE(game.until(1500, [&] { return game.fighting() != nullptr || game.talk(); }));
    EXPECT_TRUE(game.arrives(3)) << "the patrol lets the tug go at its time";
}

TEST(long_ebb_hail,
     a_tug_that_only_turns_is_not_warned_and_goes_on_after_the_hold_by_the_attack_rule) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_orrow_turn");
    ASSERT_TRUE(game.begin());
    game.warn_first(false); // (the meeting itself: with the rule off every fleet holds the tug)
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.meets());
    ASSERT_TRUE(turn_the_tug(game));
    ASSERT_TRUE(game.holding());
    EXPECT_NE(game.holding()->banner(), "The Orrow signal: turn back or we fight.");
    // (Standing still, it is rolled by the standing, 16: the patrol attacks.)
    EXPECT_TRUE(game.until(1500, [&] { return game.fighting() != nullptr; }));
    {
        // At 13 the same hold rolls no attack, and the tug goes on: a turn ended nothing early and
        // the hold reached its roll.
        hail_game calm("starspeed_long_ebb_hail_orrow_turn_calm");
        ASSERT_TRUE(calm.begin());
        calm.warn_first(false); // (the meeting itself: with the rule off every fleet holds the tug)
        calm.vars()["species.3.standing"] = 13;
        ASSERT_TRUE(calm.depart(3, 3));
        ASSERT_TRUE(calm.meets());
        ASSERT_TRUE(turn_the_tug(calm));
        EXPECT_NE(calm.holding(), nullptr) << "a turn is not an approach";
        EXPECT_FALSE(calm.until(1500, [&] { return calm.fighting() != nullptr; }));
        EXPECT_TRUE(calm.arrives(3));
    }
    {
        // The Vellid are never roused: the turn is no approach (no talk), and the hold ends in
        // their roll, which lets the tug go on.
        hail_game vellid("starspeed_long_ebb_hail_vellid_turn");
        ASSERT_TRUE(vellid.begin());
        vellid.warn_first(
            false); // (the meeting itself: with the rule off every fleet holds the tug)
        ASSERT_TRUE(vellid.depart(3, 2));
        ASSERT_TRUE(vellid.meets());
        ASSERT_TRUE(turn_the_tug(vellid));
        EXPECT_NE(vellid.holding(), nullptr);
        EXPECT_EQ(vellid.talk(), nullptr) << "a turn does not make the Vellid hail";
        EXPECT_FALSE(vellid.until(1500, [&] { return vellid.talk() || vellid.fighting(); }));
        EXPECT_TRUE(vellid.arrives(3));
    }
}

TEST(long_ebb_hail, the_pack_keeps_the_numbers_of_a_held_meeting_only_for_a_saved_game_that_was_made_in_one) {
    SKIP_WITHOUT_LARGE_FILES();
    // (A new meeting is never held: it is the program's flow of ten seconds. The numbers of the held meeting stay in the
    // pack's file so that a game saved in one still loads and goes on as it was; the two of a warning in the drive are
    // not given at all, there being no such warning in the pack.)
    std::ifstream in(game_dir + "/rules/fight.json");
    std::ostringstream text;
    text << in.rdbuf();
    const auto numbers = json::parse(text.str());
    EXPECT_EQ(numbers.at("meeting_max_frames"), 900) << "60 seconds at 15 frames to the second";
    EXPECT_GT(numbers.at("meeting_still_frames"), 0);
    EXPECT_FALSE(numbers.contains("meeting_warn_frames"));
    EXPECT_FALSE(numbers.contains("meeting_engage_frames"));
    hail_game game("starspeed_long_ebb_hail_held_numbers");
    ASSERT_TRUE(game.begin());
    const auto& rules = game.run.game->data().rules;
    EXPECT_TRUE(rules.journey_meetings);
    EXPECT_FALSE(rules.meetings_warn_first);
    EXPECT_FALSE(rules.meetings_never_block);
    EXPECT_FALSE(rules.meetings_show_the_fleet);
}

TEST(long_ebb_hail, the_vellid_hail_a_tug_that_speeds_up_toward_them_and_ask_what_it_is_doing) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_vellid_approach");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(game.meets());
    for (int i = 0; i < 4; ++i)
        ASSERT_TRUE(throttle_up(game));
    EXPECT_NE(game.holding()->banner(), "The Vellid hail you and ask what you are doing.")
        << "a faster tug is no approach: the Vellid do not call it to account";
    EXPECT_FALSE(game.until(1500, [&] { return game.talk() != nullptr || game.fighting(); }))
        << "the Vellid do not open a talk of their own";
    EXPECT_EQ(game.var(games::long_ebb::meeting_variable), 0);
    EXPECT_TRUE(game.arrives(3));
}

TEST(long_ebb_hail, the_sesh_hail_a_tug_that_speeds_up_toward_them) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_sesh_approach");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 4));
    ASSERT_TRUE(game.meets());
    for (int i = 0; i < 4; ++i)
        ASSERT_TRUE(throttle_up(game));
    EXPECT_FALSE(game.until(300, [&] { return game.talk() != nullptr; }))
        << "a faster tug is no approach: the Sesh do not open a talk of their own";
    EXPECT_NE(game.in_warp(), nullptr) << "and the tug is held in the drive, the meeting on";
}

TEST(long_ebb_hail, a_tug_that_stands_still_has_the_attack_rolled_again_by_each_species_rule) {
    SKIP_WITHOUT_LARGE_FILES();
    {
        // The Vellid never attack: standing still lets the tug go on.
        hail_game game("starspeed_long_ebb_hail_vellid_still");
        ASSERT_TRUE(game.begin());
        game.warn_first(false); // (the meeting itself: with the rule off every fleet holds the tug)
        ASSERT_TRUE(game.depart(3, 2));
        ASSERT_TRUE(game.meets());
        EXPECT_FALSE(game.until(1500, [&] { return game.fighting() != nullptr; }));
        EXPECT_TRUE(game.arrives(3));
    }
    {
        // The Orrow at a grievance of 13 do not either.
        hail_game game("starspeed_long_ebb_hail_orrow_still_low");
        ASSERT_TRUE(game.begin());
        game.vars()["species.3.standing"] = 13;
        EXPECT_TRUE(orrow_attack_follows(game, false));
    }
    {
        // And at 16 they do.
        hail_game game("starspeed_long_ebb_hail_orrow_still_high");
        ASSERT_TRUE(game.begin());
        EXPECT_TRUE(orrow_attack_follows(game, true));
    }
}

namespace {
/// The picture the pack's terrain scene `name` is.
std::vector<std::uint8_t> terrain_pixels(const std::string& name) {
    const auto text = [](const std::string& file) {
        std::ifstream in(long_ebb_tests::game_dir + "/" + file, std::ios::binary);
        std::ostringstream out;
        out << in.rdbuf();
        return out.str();
    };
    const auto scene = games::supply::read_terrain_scene(
        text("scenes/2d/" + name + ".json"), name,
        [&](const std::string& file) -> core::result<content::image> {
            const auto bytes = text("scenes/2d/" + file);
            return formats::decode_png(
                {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
        });
    EXPECT_TRUE(scene) << name;
    return scene ? scene->pixels : std::vector<std::uint8_t>{};
}

/// Whether an offer of the talk is a trade.
bool offers_trade(const games::screens::conversation_screen& talk) {
    const auto offers = talk.offers();
    return std::ranges::find(offers, "Trade") != offers.end();
}
} // namespace

TEST(long_ebb_hail, a_hail_met_on_a_journey_is_held_over_the_callers_ship_and_offers_no_trade) {
    SKIP_WITHOUT_LARGE_FILES();
    struct caller {
        const char* saves;
        int species;
        const char* hub;
        const char* ship;
    };
    for (const auto& c : {caller{"starspeed_long_ebb_hail_ship_orrow", 3, "hall", "orrow_ship"},
                          caller{"starspeed_long_ebb_hail_ship_vellid", 2, "hub", "vellid_ship"}}) {
        SCOPED_TRACE(c.ship);
        hail_game game(c.saves);
        ASSERT_TRUE(game.begin());
        game.vars()["species.3.standing"] = 13; // (a patrol that answers a hail: the Orrow attack from 14)
        ASSERT_TRUE(game.depart(3, c.species));
        ASSERT_TRUE(game.warned());
        ASSERT_TRUE(press(*game.walk, "key:o")) << "the hail key hails from the meeting";
        auto* const talk = game.talk();
        ASSERT_NE(talk, nullptr);
        ASSERT_NE(talk->shown_translator(), nullptr);
        EXPECT_TRUE(talk->shown_translator()->ship_talk);
        EXPECT_EQ(talk->shown_translator()->backdrop->pixels, terrain_pixels(c.ship));
        talk->jump(c.hub);
        game.walk->run_ticks(6);
        EXPECT_FALSE(offers_trade(*talk)) << "the hub of the talk has no trade";
        EXPECT_EQ(talk->offers().back(), "Leave");
        EXPECT_EQ(talk->runner().lines().size() + 1, talk->offers().size());
    }
}

TEST(long_ebb_hail, a_talk_at_a_place_keeps_its_hall_and_offers_trade) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_hall");
    ASSERT_TRUE(game.begin());
    games::hooks::screen_args args;
    args.numbers["species"] = 3;
    auto screen = game.run.game->make_named("talk", args);
    auto* const talk = dynamic_cast<games::screens::conversation_screen*>(screen.get());
    ASSERT_NE(talk, nullptr);
    game.run.session->screens().push(std::move(screen));
    game.walk->run_ticks(4);
    ASSERT_NE(talk->shown_translator(), nullptr);
    EXPECT_FALSE(talk->shown_translator()->ship_talk);
    EXPECT_EQ(talk->shown_translator()->backdrop->pixels, terrain_pixels("anvil"));
    talk->jump("hall");
    game.walk->run_ticks(6);
    EXPECT_TRUE(offers_trade(*talk)) << "a talk with a place trades";
}

TEST(long_ebb_hail, a_meeting_on_a_journey_is_saved_and_a_load_holds_the_ship_and_its_fleet_again) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_saved_meeting");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(game.meets());
    // (The meeting runs a while, so that it has a count to keep.)
    game.walk->run_ticks(120);
    ASSERT_NE(game.holding(), nullptr);
    const auto before = game.holding()->warning_now();
    ASSERT_TRUE(before);
    ASSERT_GT(before->frames, 0);
    EXPECT_EQ(before->species, 2) << "the fleet that is near is kept";
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "meeting"));
    ASSERT_NE(game.holding(), nullptr) << "the meeting goes on after the save";
    const auto saved = game.holding()->warning_now()->frames;
    // The meeting moves on, then the saved game is loaded in it.
    game.walk->run_ticks(60);
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "meeting"));
    game.walk->run_ticks(10);
    ASSERT_NE(game.in_warp(), nullptr) << "the loaded game has the tug held in the drive again";
    const auto after = game.holding()->warning_now();
    ASSERT_TRUE(after);
    EXPECT_TRUE(after->warp);
    EXPECT_GE(after->frames, before->frames) << "the count was kept, not begun again";
    EXPECT_LE(after->frames, saved + 40);
    EXPECT_EQ(after->species, 2) << "the same fleet is near";
    EXPECT_EQ(game.fighting(), nullptr);
    // The meeting leads on as it did: the Vellid let the tug go, and the journey it was on goes on
    // to the system it was bound for.
    EXPECT_TRUE(game.arrives(3)) << "the resumed journey ends at its system";
}

TEST(long_ebb_hail, a_throttle_asked_for_in_the_drive_is_not_made_and_the_meeting_is_saved_with_its_frames) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_saved_approach");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(game.meets());
    const auto speed = game.holding()->throttle();
    for (int i = 0; i < 4; ++i)
        ASSERT_TRUE(throttle_up(game));
    EXPECT_EQ(game.holding()->throttle(), speed) << "the throttle is not answered in the drive";
    game.walk->run_ticks(60);
    const auto saved = *game.holding()->warning_now();
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "approach"));
    ASSERT_NE(game.in_warp(), nullptr);
    game.walk->run_ticks(30);
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "approach"));
    game.walk->run_ticks(2);
    ASSERT_NE(game.in_warp(), nullptr) << "the load is in the drive, the meeting held";
    const auto after = game.holding()->warning_now();
    ASSERT_TRUE(after);
    EXPECT_GE(after->frames, saved.frames) << "the frames run were kept";
    EXPECT_LE(after->frames, saved.frames + 40);
    EXPECT_EQ(game.talk(), nullptr) << "the speed called no talk";
    EXPECT_FALSE(game.until(900, [&] { return game.talk() != nullptr; }))
        << "and the Vellid do not hail, whatever the tug did";
    EXPECT_TRUE(game.arrives(3));
}

TEST(long_ebb_hail, a_fleet_near_a_system_that_has_not_turned_on_the_ship_is_there_after_a_load) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_saved_near");
    ASSERT_TRUE(game.begin());
    games::hooks::screen_args args;
    args.system = game.system(3);
    args.numbers["approach"] = 1;
    auto near = game.run.game->make_named("cockpit", args);
    ASSERT_NE(near, nullptr);
    game.run.session->screens().push(std::move(near));
    game.walk->run_ticks(30);
    auto* cockpit = dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    const int owner = 3; // (Anvil's people)
    const int fleet = ships_of(*cockpit, owner);
    ASSERT_GT(fleet, 0) << "a fleet is near the ship";
    ASSERT_EQ(cockpit->sim().status().phase, 0) << "and has not turned on it";
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "nearfleet"));
    game.vars()["mod.long-ebb.day"] += 1;
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "nearfleet"));
    game.walk->run_ticks(30);
    cockpit = dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr) << "the saved game resumes in a cockpit";
    EXPECT_EQ(ships_of(*cockpit, owner), fleet) << "with the fleet near it again";
    EXPECT_EQ(cockpit->sim().status().phase, 0);
}

// ---- A fleet near warns first: the tug stays in the drive ----

namespace {

void warn_first(hail_game& game, bool on) {
    game.warn_first(on);
}
games::screens::combat_screen* warning_of(hail_game& game) {
    return game.warning();
}
bool warned(hail_game& game) {
    return game.warned();
}

/// A sound player whose only cue is the klaxon (a sounding of a second), over a mixer, to hear
/// whether it sounds.
struct klaxon_ears {
    struct quiet_driver final : audio::sound_driver {
        void play(int, int) override {}
        void stop() override {}
        void tick() override {}
    };
    audio::cue_map map;
    quiet_driver driver;
    audio::mixer mixed;
    std::unique_ptr<audio::cue_player> player;
    klaxon_ears() {
        auto parsed = audio::cue_map::parse(
            R"({"cues": {"effect.cockpit.klaxon": {"sources": [{"recording": "k.wav"}]}}})");
        EXPECT_TRUE(parsed);
        if (parsed)
            map = std::move(*parsed);
        player = std::make_unique<audio::cue_player>(map, driver);
        player->set_stop("control.stop");
        player->play_recordings(mixed, [](std::string_view) -> core::result<core::byte_vector> {
            return formats::encode_wav(std::vector<std::int16_t>(1000, 300), 1000);
        });
    }
    bool sounding() const { return mixed.effects_playing() > 0; }
    /// Lets `frames` thousandths of a second of what sounds go by.
    void listen(int frames) {
        std::vector<std::int16_t> out(2 * static_cast<std::size_t>(frames));
        mixed.render(out, 1000);
    }
};

/// The line the cockpit puts up while the fleet of `species` (by name) is near.
std::string warning_line(const char* species) {
    std::ifstream in(game_dir + "/content/fight_words.json");
    std::ostringstream text;
    text << in.rdbuf();
    const auto lines = json::parse(text.str()).at("hails").at(species);
    return lines.value("warning", lines.at("passing").get<std::string>());
}

} // namespace

TEST(long_ebb_hail, the_game_warns_of_a_fleet_first_with_its_own_lines_and_a_klaxon) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_warn_rule");
    ASSERT_TRUE(game.begin());
    EXPECT_TRUE(game.run.game->data().rules.journey_meetings) << "the pack's game.json";
    // Each people met on a journey has a line of its own for the warning, written with the
    // other words of the screens (words/screens.json, checked by tools/check_words.py).
    std::ifstream in(game_dir + "/words/screens.json");
    std::ostringstream text;
    text << in.rdbuf();
    const auto written = json::parse(text.str()).at("fight").at("warnings");
    for (const char* people : {"vellid", "orrow", "sesh"}) {
        SCOPED_TRACE(people);
        ASSERT_TRUE(written.contains(people));
        EXPECT_EQ(warning_line(people), written.at(people).get<std::string>());
        EXPECT_NE(warning_line(people).find("Press O"), std::string::npos) << "the hail key hails";
    }
    // The klaxon is a cue of the game's.
    vfs::vfs files;
    auto source = vfs::directory_source::open(game_dir);
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    games::hooks::game_data data;
    std::vector<std::string> warnings;
    ASSERT_TRUE(games::pack::read_pack_cues(files, data, warnings));
    const auto* klaxon = data.cues.find("effect.cockpit.klaxon");
    ASSERT_TRUE(klaxon);
    // It is an alarm of its own, not the hail's chirp, and its file is among the game's.
    ASSERT_EQ(klaxon->sources.size(), 1u);
    const auto* recording = std::get_if<audio::recording_source>(&klaxon->sources.front());
    ASSERT_TRUE(recording);
    EXPECT_EQ(recording->file, "audio/klaxon.wav");
    EXPECT_TRUE(files.exists(recording->file));
}

namespace {

/// Whether the top screen is the drive's view: a cockpit with the drive running, not falling out of
/// it, not an open meeting, not held by a passing or a meeting that is flown.
bool drive_view_up(hail_game& game) {
    const auto* const top =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    return top && top->driving() && !top->coming_in() && !top->meeting_open() && !top->passing() &&
           !top->meeting();
}

} // namespace

TEST(long_ebb_hail, a_fleet_met_on_a_journey_is_met_in_the_drive_and_the_drive_view_stays_up) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_warn_off");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 2));
    // From the first tick of the drive to the meeting, the top screen is the drive's view: at no
    // tick is the tug out of the drive or in an open cockpit.
    int ticks = 0;
    for (; ticks < 3000 && !game.in_warp(); ++ticks) {
        ASSERT_TRUE(drive_view_up(game)) << "tick " << ticks << ": " << game.walk->screen_name();
        game.walk->run_ticks(1);
    }
    ASSERT_NE(game.in_warp(), nullptr) << "the Vellid are met";
    auto* const meeting = game.in_warp();
    EXPECT_TRUE(drive_view_up(game)) << "and the drive view is still up as they are met";
    EXPECT_TRUE(meeting->driving()) << "the drive runs: the tug is in warp";
    EXPECT_FALSE(meeting->meeting_open()) << "it is not dropped out into an open cockpit";
    EXPECT_FALSE(meeting->coming_in());
    EXPECT_FALSE(meeting->passing() || meeting->meeting()) << "and not held by a hold";
    ASSERT_TRUE(meeting->warning_now());
    EXPECT_TRUE(meeting->warning_now()->warp);
    EXPECT_EQ(meeting->banner(), passing_line("vellid")) << "the fleet's line is up";
    EXPECT_TRUE(game.run.game->world().get<games::location>(game.player()).system == entt::null)
        << "between the stars";
}

TEST(long_ebb_hail, the_target_display_shows_one_of_the_fleets_ships_turning_while_the_tug_is_in_the_drive) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const int species : {2, 3, 4}) {
        SCOPED_TRACE(species);
        hail_game game(("starspeed_long_ebb_hail_scanner_" + std::to_string(species)).c_str());
        ASSERT_TRUE(game.begin());
        ASSERT_TRUE(game.depart(3, species));
        ASSERT_TRUE(game.warned());
        auto* const cockpit = game.in_warp();
        ASSERT_NE(cockpit, nullptr);
        ASSERT_GE(cockpit->target(), 2) << "a ship of the fleet is the target";
        EXPECT_EQ(cockpit->sim().at(cockpit->target()).owner, species)
            << "and it is one of the fleet's";
        const auto first = cockpit->target_shown();
        ASSERT_TRUE(first) << "the display has a ship in it";
        game.walk->run_ticks(15);
        ASSERT_EQ(game.in_warp(), cockpit);
        const auto second = cockpit->target_shown();
        ASSERT_TRUE(second);
        EXPECT_EQ(second->model, first->model) << "the same ship, the species' model";
        EXPECT_NE(second->heading, first->heading) << "turning: its angle changes a second on";
        game.walk->run_ticks(15);
        ASSERT_EQ(game.in_warp(), cockpit);
        EXPECT_NE(cockpit->target_shown()->heading, second->heading);
    }
}

TEST(long_ebb_hail, a_pack_may_leave_the_target_display_empty_in_the_drive) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_scanner_off");
    ASSERT_TRUE(game.begin());
    EXPECT_FALSE(game.run.game->data().rules.meeting_scanner_off)
        << "the pack leaves the scanner on";
    const_cast<games::hooks::game_data&>(game.run.game->data()).rules.meeting_scanner_off = true;
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(game.warned());
    EXPECT_LT(game.in_warp()->target(), 0);
    EXPECT_FALSE(game.in_warp()->target_shown());
    EXPECT_EQ(game.in_warp()->banner(), passing_line("vellid"))
        << "the line and the klaxon still tell of the fleet";
}

TEST(long_ebb_hail, a_fleet_near_is_met_with_the_klaxon_while_the_tug_stays_in_the_drive) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_warn_klaxon");
    ASSERT_TRUE(game.begin());
    warn_first(game, true);
    klaxon_ears ears;
    game.run.session->set_sound(ears.player.get());
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(warned(game)) << "the Vellid near are warned of";
    auto* const cockpit = warning_of(game);
    EXPECT_TRUE(cockpit->driving()) << "the tug is in the drive";
    EXPECT_TRUE(cockpit->warp_meeting());
    EXPECT_FALSE(cockpit->passing() || cockpit->meeting()) << "the tug is not held by the fleet";
    EXPECT_TRUE(game.run.game->world().get<games::location>(game.player()).system == entt::null)
        << "between the stars";
    EXPECT_TRUE(game.until(60, [&] { return ears.sounding(); })) << "the klaxon sounds";
    EXPECT_EQ(cockpit->banner(), passing_line("vellid"));
    // (It sounds again a second later: once heard out, it comes back while the warning lasts.)
    ears.listen(1100);
    ASSERT_FALSE(ears.sounding());
    EXPECT_TRUE(game.until(80, [&] { return ears.sounding(); })) << "the klaxon sounds again";
    EXPECT_NE(warning_of(game), nullptr);
}

TEST(long_ebb_hail, a_fleet_that_does_not_engage_lets_the_tug_go_with_the_drive_view_up_throughout) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_warn_passed");
    ASSERT_TRUE(game.begin());
    warn_first(game, true);
    klaxon_ears ears;
    game.run.session->set_sound(ears.player.get());
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(warned(game));
    auto* const meeting = game.in_warp();
    bool held = false, left_the_view = false;
    ASSERT_TRUE(game.until(3000, [&] {
        const auto* const top =
            dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
        held = held || (top && (top->passing() || top->meeting() || top->meeting_open())) ||
               game.talk() || game.fighting();
        left_the_view = left_the_view || (top == meeting && !drive_view_up(game));
        return top != meeting;
    }));
    EXPECT_FALSE(held) << "the Vellid never engage: the tug is never held, nor dropped out";
    EXPECT_FALSE(left_the_view) << "the drive view was up as the meeting ended, with no flash";
    EXPECT_TRUE(game.arrives(3)) << "the journey arrives as it would have";
    EXPECT_EQ(game.var("species.2.met"), 0) << "a fleet left behind is not met";
    ears.listen(1100);
    EXPECT_FALSE(ears.sounding()) << "the klaxon has stopped";
    game.walk->run_ticks(60);
    ears.listen(100);
    EXPECT_FALSE(ears.sounding()) << "and does not sound again";
    // The Orrow at a grievance of 13 do not engage either.
    hail_game calm("starspeed_long_ebb_hail_warn_passed_orrow");
    ASSERT_TRUE(calm.begin());
    warn_first(calm, true);
    calm.vars()["species.3.standing"] = 13;
    ASSERT_TRUE(calm.depart(3, 3));
    ASSERT_TRUE(warned(calm));
    EXPECT_FALSE(calm.until(3000, [&] { return calm.talk() || calm.fighting(); }));
    EXPECT_TRUE(calm.arrives(3));
}

TEST(long_ebb_hail, a_fleet_that_engages_opens_its_fight_at_its_time_dropping_the_tug_out_of_the_drive) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_warn_engage");
    ASSERT_TRUE(game.begin());
    warn_first(game, true);
    klaxon_ears ears;
    game.run.session->set_sound(ears.player.get());
    ASSERT_EQ(game.var("species.3.standing"), 16) << "the Orrow attack at 14 and above";
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(warned(game)) << "the patrol is met first";
    game.walk->run_ticks(30);
    EXPECT_NE(warning_of(game), nullptr) << "the tug is still in the meeting a moment on";
    EXPECT_TRUE(warning_of(game)->driving()) << "in the drive: it has not dropped out";
    ASSERT_TRUE(warning_of(game)->warning_now());
    EXPECT_GE(warning_of(game)->warning_now()->engage_at, 0) << "the patrol is to engage";
    bool held = false, dropped = false;
    ASSERT_TRUE(game.until(2500, [&] {
        const auto* const top =
            dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
        held = held || (top && (top->passing() || top->meeting()));
        dropped = dropped || (top && top->meeting_open());
        return game.fighting() != nullptr;
    })) << "left unanswered the patrol attacks";
    EXPECT_FALSE(held) << "and the tug was never held on the way to it";
    EXPECT_FALSE(dropped) << "nor was it dropped out into an open cockpit before the fight";
    EXPECT_TRUE(game.fighting()->coming_in()) << "the fight opens with the tug dropping out of the drive";
    EXPECT_EQ(ships_of(*game.fighting(), 3), 2) << "the patrol is in the fight's table";
    ears.listen(1100);
    EXPECT_FALSE(ears.sounding()) << "the klaxon stopped as the fight opened";
}

TEST(long_ebb_hail, the_hail_key_pressed_in_the_meeting_hails_at_once) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_warn_hail_key");
    ASSERT_TRUE(game.begin());
    warn_first(game, true);
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(warned(game));
    ASSERT_TRUE(press(*game.walk, "key:o")) << "the hail key";
    ASSERT_NE(game.talk(), nullptr) << "the hail opens the Vellid's talk";
    EXPECT_EQ(game.var(games::long_ebb::meeting_variable), 1) << "a talk between ships";
    ASSERT_TRUE(game.say("vellid", "Go on"));
    ASSERT_TRUE(game.say("vellid", "Leave"));
    EXPECT_EQ(game.fighting(), nullptr);
    EXPECT_TRUE(game.arrives(3)) << "the journey goes on to the system it was bound for";
}

TEST(long_ebb_hail, a_meeting_is_saved_and_a_load_has_the_tug_flown_with_the_fleet_near) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_warn_saved");
    ASSERT_TRUE(game.begin());
    warn_first(game, true);
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(warned(game));
    game.walk->run_ticks(60);
    ASSERT_NE(warning_of(game), nullptr);
    // (The save keeps the meeting as far run as it is as the dialog opens; the meeting goes on counting under the dialog.)
    const auto at_the_key = *warning_of(game)->warning_now();
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "warned"));
    ASSERT_NE(warning_of(game), nullptr) << "the meeting goes on after the save";
    const auto saved = *warning_of(game)->warning_now();
    EXPECT_GT(saved.frames, 0);
    EXPECT_GT(saved.frames, at_the_key.frames) << "the time under the save dialog was counted";
    EXPECT_EQ(saved.species, 2);
    EXPECT_EQ(saved.engage_at, -1) << "the Vellid never engage";
    game.walk->run_ticks(60);
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "warned"));
    game.walk->run_ticks(2);
    ASSERT_NE(warning_of(game), nullptr) << "the load is in the meeting with the fleet near";
    const auto after = *warning_of(game)->warning_now();
    EXPECT_GE(after.frames, at_the_key.frames) << "as far run as it was as the save began, not begun again";
    EXPECT_LE(after.frames, saved.frames) << "and not further than the time under the dialog it was made in";
    EXPECT_EQ(after.species, 2);
    EXPECT_TRUE(warning_of(game)->driving()) << "the load is in the drive, the drive view up";
    EXPECT_TRUE(warning_of(game)->warp_meeting());
    EXPECT_FALSE(warning_of(game)->meeting_open());
    EXPECT_TRUE(game.arrives(3)) << "the resumed journey goes on to its system";
}

TEST(long_ebb_hail, a_meeting_saved_before_the_fleet_engages_has_it_engage_after_a_load) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_warn_saved_engage");
    ASSERT_TRUE(game.begin());
    warn_first(game, true);
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(warned(game));
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "engaging"));
    ASSERT_NE(warning_of(game), nullptr);
    EXPECT_GE(warning_of(game)->warning_now()->engage_at, 0) << "the patrol is to engage";
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "engaging"));
    game.walk->run_ticks(2);
    ASSERT_NE(warning_of(game), nullptr);
    // A later save in the same meeting keeps that they are to engage.
    game.walk->run_ticks(60);
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "engaged"));
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "engaged"));
    game.walk->run_ticks(2);
    ASSERT_NE(game.holding(), nullptr);
    EXPECT_GE(game.holding()->warning_now()->engage_at, 0);
    ASSERT_TRUE(game.until(2500, [&] { return game.fighting() != nullptr; }))
        << "the loaded meeting ends as the saved one would: they engage";
}

TEST(long_ebb_hail, a_menu_or_a_file_dialog_over_a_meeting_leaves_only_the_drives_hum_and_no_fall_and_the_meeting_on) {
    SKIP_WITHOUT_LARGE_FILES();
    struct opened {
        const char *name, *key;
        bool alt;
    };
    for (const auto& o : {opened{"pause", "key:escape", false}, opened{"save", "key:g", true},
                          opened{"load", "key:l", true}}) {
        SCOPED_TRACE(o.name);
        hail_game game((std::string("starspeed_long_ebb_hail_warn_hum_") + o.name).c_str());
        ASSERT_TRUE(game.begin());
        warn_first(game, true);
        // The game's own cues over its own recordings: the klaxon is over in two seconds, the
        // drive's steady note goes on under a page (the tug is in the drive), and no fall sounds.
        games::hooks::game_data data;
        std::vector<std::string> warnings;
        ASSERT_TRUE(games::pack::read_pack_cues(game.run.files, data, warnings));
        klaxon_ears::quiet_driver driver;
        audio::mixer mixed;
        audio::cue_player player(data.cues, driver);
        player.set_stop("control.stop");
        player.play_recordings(mixed,
                               [&](std::string_view path) { return game.run.files.read(path); });
        game.run.session->set_sound(&player);
        const auto listen = [&](int milliseconds) {
            std::vector<std::int16_t> out(2 * 22050 / 1000 *
                                          static_cast<std::size_t>(milliseconds));
            mixed.render(out, 22050);
            return mixed.effects_playing();
        };
        ASSERT_TRUE(game.depart(3, 2));
        ASSERT_TRUE(warned(game));
        game.walk->run_ticks(10);
        ASSERT_NE(warning_of(game), nullptr);
        listen(3000); // (the rush's sounds are over, and the klaxon: the drive's note goes on)
        if (o.alt)
            with_alt(game, o.key);
        else
            ASSERT_TRUE(press(*game.walk, o.key));
        game.walk->run_ticks(2);
        ASSERT_EQ(warning_of(game), nullptr) << "a page is over the cockpit";
        EXPECT_LE(listen(50), 1) << "no fall is heard as the page opens";
        EXPECT_EQ(listen(3000), 1) << "only the drive's steady note goes on under the page";
        ASSERT_TRUE(press(*game.walk, "key:escape"));
        game.walk->run_ticks(4);
        ASSERT_NE(warning_of(game), nullptr) << "the meeting goes on";
        EXPECT_TRUE(warning_of(game)->driving()) << "in the drive, as it was";
        EXPECT_TRUE(warning_of(game)->warp_meeting());
    }
}

// ---- One drop-out, with the fleet in view ----

namespace {

/// What the top screen is, as the story of the journey is told: the drive's rush, the meeting
/// with a fleet near (held in the drive), an open meeting (the tug dropped out of the drive), a fall
/// or a cockpit (told apart by whether the fleet
/// is in its table), or anything else.
std::string stage_of(hail_game& game, int owner) {
    const auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    if (!cockpit)
        return "other:" + game.walk->screen_name();
    if (cockpit->warp_meeting())
        return "meeting";
    if (cockpit->meeting_open())
        return "open-meeting";
    if (cockpit->driving())
        return "rush";
    const std::string fleet = ships_of(*cockpit, owner) > 0 ? "-with-fleet" : "-empty";
    if (cockpit->coming_in())
        return "falling" + fleet;
    return std::string("cockpit") + fleet + "-ph" + std::to_string(cockpit->sim().status().phase);
}

} // namespace

TEST(long_ebb_hail, a_fleet_that_engages_is_met_in_the_drive_and_the_tug_drops_out_once_into_its_fight_with_the_fleet_in_view) {
    SKIP_WITHOUT_LARGE_FILES();
    struct fleet_case {
        const char* name;
        int species, owner, gauntlet;
    };
    for (const auto& c : {fleet_case{"sesh", 0, 4, 1}, fleet_case{"orrow", 3, 3, 0}}) {
        SCOPED_TRACE(c.name);
        hail_game game((std::string("starspeed_long_ebb_hail_one_drop_") + c.name).c_str());
        ASSERT_TRUE(game.begin());
        game.vars()["ebb.gauntlet"] = c.gauntlet;
        ASSERT_TRUE(game.depart(3, c.species));
        std::vector<std::string> story;
        for (int t = 0; t < 2500; ++t) {
            const auto now = stage_of(game, c.owner);
            if (story.empty() || story.back() != now)
                story.push_back(now);
            if (!game.walk->run_ticks(1))
                break;
        }
        std::string told;
        for (const auto& s : story)
            told += s + " > ";
        int falls = 0, rushes_after_meeting = 0, open_meetings = 0;
        bool met_yet = false, fight_with_fleet = false, fell_after_meeting = false;
        for (const auto& s : story) {
            met_yet = met_yet || s == "meeting";
            open_meetings += s == "open-meeting";
            falls += s.rfind("falling", 0) == 0;
            fell_after_meeting = fell_after_meeting || (met_yet && s.rfind("falling", 0) == 0);
            if (met_yet && s == "rush")
                ++rushes_after_meeting;
            if (met_yet && s == "cockpit-with-fleet-ph2")
                fight_with_fleet = true;
        }
        EXPECT_TRUE(met_yet) << told;
        EXPECT_EQ(rushes_after_meeting, 0) << "the drive is not entered again: " << told;
        EXPECT_EQ(open_meetings, 0) << "the tug is never dropped out into an open cockpit: " << told;
        EXPECT_EQ(falls, 1) << "the tug drops out of the drive once, as the fight opens: " << told;
        EXPECT_TRUE(fell_after_meeting) << "and the fall is after the meeting in the drive: " << told;
        EXPECT_TRUE(fight_with_fleet) << "the fight opens with the fleet in its table: " << told;
    }
}

// ---- A fleet near never holds the tug (the rule `meetings_never_block`) ----

namespace {

/// The cockpit on top, if it is the meeting with a fleet: held in the drive, or (after a hail the fleet
/// ignored) open, the tug out of the drive and its own.
games::screens::combat_screen* open_meeting_of(hail_game& game) {
    return game.holding();
}

/// Whether the cockpit on top is any of the screens that hold the tug for a fleet. (A meeting held in
/// the drive does not: the tug is not flown there, and is not blocked from the chart, the pause or the
/// save.)
bool held_by_a_fleet(hail_game& game) {
    const auto* const cockpit =
        dynamic_cast<const games::screens::combat_screen*>(game.run.session->screens().top());
    return cockpit &&
           (cockpit->passing() || cockpit->meeting() || (cockpit->warning() && !cockpit->warp_meeting()));
}

std::string passing_line(const char* species) {
    std::ifstream in(game_dir + "/content/fight_words.json");
    std::ostringstream text;
    text << in.rdbuf();
    return json::parse(text.str()).at("hails").at(species).at("passing").get<std::string>();
}

} // namespace

TEST(long_ebb_hail, the_rule_is_on_in_the_pack_and_off_by_default) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_never_block_rule");
    ASSERT_TRUE(game.begin());
    EXPECT_TRUE(game.run.game->data().rules.journey_meetings);
    EXPECT_FALSE(games::hooks::game_data{}.rules.journey_meetings);
}

TEST(long_ebb_hail, a_fleet_near_never_blocks_the_chart_the_pause_or_the_save_and_the_drive_is_not_flown) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_never_block_flown");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 2)); // (the Vellid never engage)
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }))
        << "the Vellid are met in the drive";
    auto* const cockpit = game.in_warp();
    EXPECT_EQ(cockpit->banner(), passing_line("vellid")) << "the line is up";
    EXPECT_FALSE(held_by_a_fleet(game)) << "no hold, no meeting that takes only the throttle";
    auto& body = wide_world_of(*cockpit).bodies[0];
    // The throttle and the turn are not answered in the drive: the stars rush on at its speed.
    const auto start = body.at;
    const auto heading = body.heading;
    const auto throttle = cockpit->throttle();
    for (int i = 0; i < 4; ++i)
        ASSERT_TRUE(press(*game.walk, "key:="));
    game.walk->feed(key("key:left", true));
    game.walk->run_ticks(40);
    game.walk->feed(key("key:left", false));
    game.walk->run_ticks(80);
    ASSERT_EQ(game.in_warp(), cockpit) << "the meeting is still on, in the drive";
    EXPECT_EQ(cockpit->throttle(), throttle) << "the throttle is not made";
    EXPECT_EQ(body.at, start) << "the tug did not move";
    EXPECT_EQ(body.heading, heading) << "the tug did not turn";
    // The chart opens over the drive and Escape goes back to it.
    ASSERT_TRUE(press(*game.walk, "key:n"));
    EXPECT_EQ(game.walk->screen_name(), "chart");
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_EQ(game.in_warp(), cockpit);
    // The pause menu opens, and goes.
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_EQ(game.in_warp(), nullptr) << "a menu is over the cockpit: " << game.walk->screen_name();
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_EQ(game.in_warp(), cockpit);
    // The save dialog opens, and goes.
    with_alt(game, "key:g");
    EXPECT_EQ(game.walk->screen_name(), "file_dialog");
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    EXPECT_EQ(game.in_warp(), cockpit);
}

TEST(long_ebb_hail, a_fleet_that_lets_the_tug_go_does_so_when_its_time_has_run_with_no_hold) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_never_block_passed");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    bool held = false;
    ASSERT_TRUE(game.until(3000, [&] {
        held = held || held_by_a_fleet(game) || game.talk() || game.fighting();
        return open_meeting_of(game) == nullptr;
    })) << "the meeting ends";
    EXPECT_FALSE(held) << "the Vellid never engage and never hold the tug";
    EXPECT_TRUE(game.arrives(3)) << "the journey goes on to the system it was bound for";
}

TEST(long_ebb_hail, a_fleet_that_attacks_does_so_at_its_time_and_the_hail_key_of_one_that_does_not_hails_at_once) {
    SKIP_WITHOUT_LARGE_FILES();
    {
        hail_game game("starspeed_long_ebb_hail_never_block_engage");
        ASSERT_TRUE(game.begin());
        ASSERT_EQ(game.var("species.3.standing"), 16) << "the Orrow attack at 14 and above";
        ASSERT_TRUE(game.depart(3, 3));
        ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
        EXPECT_TRUE(game.until(1500, [&] { return game.fighting() != nullptr; }))
            << "the patrol attacks when its time comes";
    }
    {
        hail_game game("starspeed_long_ebb_hail_never_block_hail");
        ASSERT_TRUE(game.begin());
        game.vars()["species.3.standing"] = 13; // (a patrol that answers a hail: the Orrow attack from 14, and ignore it)
        ASSERT_TRUE(game.depart(3, 3));
        ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
        ASSERT_TRUE(press(*game.walk, "key:o"));
        EXPECT_NE(game.talk(), nullptr) << "a press of the hail key hails at once";
        EXPECT_EQ(game.held("hail_buoy"), 6) << "and costs no buoy";
    }
}

TEST(long_ebb_hail, a_meeting_in_the_drive_is_saved_and_a_load_has_it_in_the_drive_again) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_never_block_saved");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
    game.walk->run_ticks(60);
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "openmeet"));
    game.walk->run_ticks(30);
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "openmeet"));
    game.walk->run_ticks(4);
    ASSERT_NE(game.in_warp(), nullptr) << game.walk->screen_name();
    EXPECT_TRUE(game.in_warp()->driving()) << "the load is in the drive, not in an open cockpit";
    EXPECT_FALSE(game.in_warp()->meeting_open());
}

// ---- The flow of a meeting on a journey (the rule `journey_meetings`): one attack decision, a hail
// answered only by a fleet that does not attack, and one time for the meeting ----

namespace {

/// The frames an open meeting has run and when its fleet is to attack (-1: never), as the meeting says.
games::screens::combat_screen::warning_state meeting_state(hail_game& game) {
    return *open_meeting_of(game)->warning_now();
}

/// Runs a tick at a time until the open meeting is over; the frames it had run when last seen.
int frames_until_over(hail_game& game) {
    int last = 0;
    for (int t = 0; t < 4000 && open_meeting_of(game) != nullptr; ++t) {
        last = meeting_state(game).frames;
        game.walk->run_ticks(1);
    }
    return last;
}

/// Runs a tick at a time to the end of the meeting `meeting`, which has `length` frames: at every
/// tick the top screen must be that meeting, in warp, with the screen stack as it was. True if it
/// was, to the end (the screen that follows it is then on top), and the meeting ended exactly as
/// its last frame ran: the frames it had run on the tick before the one that ended it are one short
/// of `length`.
bool stays_in_warp_to_the_end(hail_game& game, games::screens::combat_screen* meeting, int length) {
    const auto depth = game.run.session->screens().size();
    int last = 0;
    for (int t = 0; t < 4000; ++t) {
        if (game.run.session->screens().top() != meeting)
            return last == length - 1;
        if (game.run.session->screens().size() != depth || !game.in_warp())
            return false;
        last = meeting->warning_now()->frames;
        game.walk->run_ticks(1);
    }
    return false;
}

/// The time the pack's table gives a meeting, in frames.
int packs_frames(hail_game& game) {
    return game.run.game->data().encounters_of(1)->meeting_seconds * 15;
}

} // namespace

TEST(long_ebb_hail, a_meeting_lasts_the_packs_ten_seconds_and_a_fleet_that_does_not_attack_lets_the_tug_go) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_let_go");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(packs_frames(game), 150) << "ten seconds at fifteen frames a second";
    game.vars()["species.3.standing"] = 13; // (the Orrow do not attack below 14)
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    EXPECT_EQ(meeting_state(game).engage_at, -1) << "no attack was decided";
    const int frames = frames_until_over(game);
    EXPECT_GE(frames, 148);
    EXPECT_LE(frames, 150) << "the old let-go was ten seconds too, the old attack thirteen";
    EXPECT_EQ(game.fighting(), nullptr);
    EXPECT_EQ(game.talk(), nullptr);
    EXPECT_TRUE(game.arrives(3)) << "the journey goes on";
}

TEST(long_ebb_hail, a_fleet_that_decided_to_attack_ambushes_at_the_same_ten_seconds) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_ambush");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    EXPECT_EQ(meeting_state(game).engage_at, 150) << "the decision is kept for the meeting, and its time is ten seconds";
    EXPECT_LT(meeting_state(game).frames, 20) << "the meeting has just begun";
    const int frames = frames_until_over(game);
    EXPECT_GE(frames, 148);
    EXPECT_LE(frames, 150) << "the old attack came at thirteen seconds (195 frames)";
    EXPECT_NE(game.fighting(), nullptr) << "the fight opens as the time ends";
}

TEST(long_ebb_hail, the_decision_to_attack_is_made_once_and_standing_changed_after_it_does_not_unmake_it) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_once");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    ASSERT_EQ(meeting_state(game).engage_at, 150);
    game.vars()["species.3.standing"] = 0; // (a rule asked again would now say no)
    game.walk->run_ticks(60);
    ASSERT_NE(open_meeting_of(game), nullptr);
    EXPECT_EQ(meeting_state(game).engage_at, 150);
    EXPECT_TRUE(game.until(1500, [&] { return game.fighting() != nullptr; }));
}

TEST(long_ebb_hail, a_hail_of_a_fleet_that_decided_to_attack_is_ignored_the_tug_stays_in_warp_and_the_ambush_comes_at_the_time) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_ignored");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(game.held("hail_buoy"), 6);
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    auto* const meeting = game.in_warp();
    ASSERT_NE(meeting, nullptr);
    const auto stack = game.run.session->screens().size();
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(4);
    EXPECT_EQ(game.talk(), nullptr) << "the patrol does not answer";
    EXPECT_EQ(game.held("hail_buoy"), 6) << "nothing is spent";
    ASSERT_EQ(game.in_warp(), meeting) << "the tug is still in warp: it launched nothing";
    EXPECT_EQ(game.run.session->screens().size(), stack);
    EXPECT_EQ(meeting->banner(), "No reply to the hail.");
    ASSERT_TRUE(press(*game.walk, "key:o")) << "a second press";
    game.walk->run_ticks(4);
    EXPECT_EQ(game.held("hail_buoy"), 6);
    ASSERT_EQ(game.in_warp(), meeting) << "does nothing more";
    EXPECT_TRUE(meeting_state(game).hailed);
    // The tug is in warp to the last frame of the ten seconds, and the ambush opens then.
    EXPECT_TRUE(stays_in_warp_to_the_end(game, meeting, 150));
    ASSERT_NE(game.fighting(), nullptr) << "the ambush comes when the ten seconds end";
    EXPECT_TRUE(game.fighting()->coming_in()) << "the tug drops out of the drive into it";
}

TEST(long_ebb_hail, with_no_buoy_aboard_a_fleet_that_attacks_ignores_the_hail_all_the_same_and_the_timer_carries_on) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_no_buoy");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 3));
    games::common::campaign_view_adapter(*game.run.game)
        .cargo()
        .add(game.run.host->data().items->find("hail_buoy"), -6);
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    auto* const meeting = game.in_warp();
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(2);
    ASSERT_EQ(game.in_warp(), meeting) << "the tug stays in the drive";
    EXPECT_EQ(meeting->banner(), "No reply to the hail.") << "there is no buoy to be short of";
    EXPECT_FALSE(meeting->coming_in());
    EXPECT_EQ(game.talk(), nullptr);
    EXPECT_GT(meeting_state(game).frames, 0) << "the timer was not reset";
    EXPECT_TRUE(stays_in_warp_to_the_end(game, meeting, 150));
    EXPECT_NE(game.fighting(), nullptr) << "and runs on to the ambush";
}

TEST(long_ebb_hail, a_hail_of_a_fleet_that_did_not_decide_to_attack_is_answered_and_the_talk_decides) {
    SKIP_WITHOUT_LARGE_FILES();
    {
        // Peaceful: the tug drops out of the drive for the talk, and the journey goes on in warp to the next leg and
        // arrives.
        hail_game game("starspeed_long_ebb_hail_flow_answered_peace");
        ASSERT_TRUE(game.begin());
        game.vars()["species.3.standing"] = 13; // (the Orrow do not attack below 14, and answer a hail)
        ASSERT_TRUE(game.depart(3, 3));
        ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
        ASSERT_TRUE(press(*game.walk, "key:o"));
        ASSERT_NE(game.talk(), nullptr);
        EXPECT_EQ(game.held("hail_buoy"), 6) << "the hail is free";
        ASSERT_TRUE(game.say("orrow", "My ark is dying."));
        ASSERT_TRUE(game.say("orrow", "Leave"));
        EXPECT_EQ(game.fighting(), nullptr);
        EXPECT_TRUE(game.arrives(3));
    }
    {
        // Aggressive: the fight opens, though the fleet had not decided to attack.
        hail_game game("starspeed_long_ebb_hail_flow_answered_fight");
        ASSERT_TRUE(game.begin());
        game.vars()["species.3.standing"] = 13; // (the Orrow do not attack below 14, and answer a hail)
        ASSERT_TRUE(game.depart(3, 3));
        ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
        EXPECT_EQ(meeting_state(game).engage_at, -1);
        ASSERT_TRUE(press(*game.walk, "key:o"));
        ASSERT_NE(game.talk(), nullptr);
        ASSERT_TRUE(game.say("orrow", "I owe the forge nothing."));
        ASSERT_TRUE(game.say("orrow", "Then I will go."));
        EXPECT_TRUE(game.until(400, [&] { return game.fighting() != nullptr; }));
    }
}

TEST(long_ebb_hail, the_meetings_time_is_the_packs_number) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_seconds");
    ASSERT_TRUE(game.begin());
    const_cast<games::common::encounter_table*>(game.run.game->data().encounters_of(1))->meeting_seconds = 4;
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    EXPECT_EQ(meeting_state(game).engage_at, 60) << "four seconds";
    EXPECT_LE(frames_until_over(game), 60);
    EXPECT_NE(game.fighting(), nullptr);
}

TEST(long_ebb_hail, the_sesh_decide_once_by_their_rule_and_the_same_game_decides_the_same_way) {
    SKIP_WITHOUT_LARGE_FILES();
    std::vector<int> decided;
    for (const char* saves : {"starspeed_long_ebb_hail_flow_sesh_a", "starspeed_long_ebb_hail_flow_sesh_b"}) {
        hail_game game(saves);
        ASSERT_TRUE(game.begin());
        ASSERT_EQ(game.var("species.4.standing"), 10);
        ASSERT_TRUE(game.depart(3, 4));
        ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
        const int first = meeting_state(game).engage_at;
        EXPECT_TRUE(first == -1 || first == 150) << first;
        game.walk->run_ticks(60);
        ASSERT_NE(open_meeting_of(game), nullptr);
        EXPECT_EQ(meeting_state(game).engage_at, first) << "kept for the meeting";
        decided.push_back(first);
    }
    EXPECT_EQ(decided[0], decided[1]) << "the same seed, the same decision";
}

TEST(long_ebb_hail, the_sesh_of_the_gauntlet_attack_and_still_answer_a_hail_with_their_own_talk) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_gauntlet");
    ASSERT_TRUE(game.begin());
    game.vars()["ebb.gauntlet"] = 1;
    ASSERT_TRUE(game.depart(3, 4));
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    EXPECT_EQ(meeting_state(game).engage_at, 150) << "the gauntlet always attacks";
    ASSERT_TRUE(press(*game.walk, "key:o"));
    EXPECT_NE(game.talk(), nullptr) << "the game's hook has them answer";
}

namespace {

/// The rules of a journey with two of the questions of a meeting watched, and answered as a test says: how many times
/// each is asked, and what the asked function gives (it is given the number of the call).
class watched_travel final : public games::hooks::travel_rules_forward {
public:
    struct counts {
        int seconds_asked = 0, hails_asked = 0;
        std::function<int(int call, int cluster_seconds)> seconds = [](int, int s) { return s; };
        std::function<bool(int species, bool attacks, bool base)> hail = [](int, bool, bool base) {
            return base;
        };
    };
    watched_travel(std::unique_ptr<games::hooks::travel_rules> next, counts& seen)
        : travel_rules_forward(std::move(next)), seen_(seen) {}
    int meeting_seconds(int cluster, games::hooks::species_number species, int seconds) const override {
        (void)cluster, (void)species;
        return seen_.seconds(++seen_.seconds_asked, seconds);
    }
    bool answers_hail(int cluster, games::hooks::species_number species, bool attacks) const override {
        ++seen_.hails_asked;
        return seen_.hail(species, attacks, travel_rules_forward::answers_hail(cluster, species, attacks));
    }

private:
    counts& seen_;
};

void watch_the_travel(hail_game& game, watched_travel::counts& seen) {
    game.run.host->services().decorate<games::hooks::travel_rules>(
        "test", [&seen](std::unique_ptr<games::hooks::travel_rules> next) {
            return std::unique_ptr<games::hooks::travel_rules>(
                std::make_unique<watched_travel>(std::move(next), seen));
        });
}

} // namespace

TEST(long_ebb_hail, the_meetings_time_is_asked_of_the_rules_once_and_kept_across_a_save_and_a_load) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_seconds_once");
    ASSERT_TRUE(game.begin());
    // A rule that answers differently each time it is asked: 4 seconds, then 9, then 14...
    watched_travel::counts seen;
    seen.seconds = [](int call, int) { return 4 + 5 * (call - 1); };
    watch_the_travel(game, seen);
    ASSERT_TRUE(game.depart(3, 3)); // (the Orrow at 16 attack: the ambush is at the meeting's time)
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    EXPECT_EQ(seen.seconds_asked, 1) << "asked once as the meeting began, not again for the ambush's frame";
    EXPECT_EQ(meeting_state(game).length, 60) << "the first answer, four seconds";
    EXPECT_EQ(meeting_state(game).engage_at, 60) << "and the ambush is at the same time";
    game.walk->run_ticks(20);
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "keeptime"));
    game.walk->run_ticks(10);
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "keeptime"));
    game.walk->run_ticks(4);
    ASSERT_NE(open_meeting_of(game), nullptr) << game.walk->screen_name();
    EXPECT_EQ(seen.seconds_asked, 1) << "a load does not ask again";
    EXPECT_EQ(meeting_state(game).length, 60);
    EXPECT_EQ(meeting_state(game).engage_at, 60);
    EXPECT_GT(meeting_state(game).frames, 0) << "and it is as far run as it was";
    EXPECT_LE(frames_until_over(game), 60);
    EXPECT_NE(game.fighting(), nullptr) << "the ambush comes at the four seconds the meeting was given";
    EXPECT_EQ(seen.seconds_asked, 1);
}

TEST(long_ebb_hail, a_hail_that_was_ignored_is_still_ignored_after_a_save_and_a_load_with_the_tug_in_warp_throughout) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_ignored_saved");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 3)); // (the Orrow at 16 attack, and ignore a hail)
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    auto* const meeting = game.in_warp();
    game.walk->run_ticks(20);
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(4);
    ASSERT_EQ(game.in_warp(), meeting) << "the ignored hail leaves the tug in warp";
    ASSERT_EQ(game.held("hail_buoy"), 6);
    ASSERT_TRUE(meeting_state(game).hailed);
    EXPECT_EQ(meeting->banner(), "No reply to the hail.") << "the ignored hail is said";
    const auto before = meeting_state(game);
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "ignored"));
    game.walk->run_ticks(10);
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "ignored"));
    game.walk->run_ticks(4);
    ASSERT_NE(game.in_warp(), nullptr) << "the load is in the drive: " << game.walk->screen_name();
    const auto after = meeting_state(game);
    EXPECT_TRUE(after.hailed) << "the meeting remembers the hail";
    EXPECT_TRUE(after.warp);
    EXPECT_EQ(after.length, 150) << "its length is kept";
    EXPECT_EQ(after.engage_at, 150) << "and the ambush is for the end of it";
    EXPECT_GE(after.frames, before.frames) << "as far run as it was";
    EXPECT_EQ(game.held("hail_buoy"), 6);
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(4);
    EXPECT_NE(game.in_warp(), nullptr) << "a second press does nothing";
    EXPECT_EQ(game.talk(), nullptr);
    // The ambush still comes at the end of the ten seconds counted from the meeting's start.
    const int frames = frames_until_over(game);
    EXPECT_GE(frames, 148);
    EXPECT_LE(frames, 150);
    EXPECT_NE(game.fighting(), nullptr);
}

TEST(long_ebb_hail, a_meeting_saved_before_a_hail_is_loaded_as_not_hailed_and_the_hail_still_costs_nothing) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_unhailed_saved");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "unhailed"));
    game.walk->run_ticks(10);
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "unhailed"));
    game.walk->run_ticks(4);
    ASSERT_NE(open_meeting_of(game), nullptr);
    EXPECT_FALSE(meeting_state(game).hailed);
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(4);
    EXPECT_TRUE(meeting_state(game).hailed);
    EXPECT_EQ(game.held("hail_buoy"), 6);
}

TEST(long_ebb_hail, the_rules_answer_to_a_hail_is_asked_once_for_each_hail_and_decides_whether_a_talk_opens) {
    SKIP_WITHOUT_LARGE_FILES();
    {
        // A fleet that decided to attack answers where the rules say so (a game that wants a talk with one).
        hail_game game("starspeed_long_ebb_hail_flow_rule_answers");
        ASSERT_TRUE(game.begin());
        watched_travel::counts seen;
        seen.hail = [](int species, bool attacks, bool base) {
            EXPECT_EQ(species, 3);
            EXPECT_TRUE(attacks) << "what the fleet decided is what the rules are told";
            EXPECT_FALSE(base) << "the program's own answer, for a fleet that attacks";
            return true;
        };
        watch_the_travel(game, seen);
        ASSERT_TRUE(game.depart(3, 3));
        ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
        EXPECT_EQ(meeting_state(game).engage_at, 150);
        ASSERT_TRUE(press(*game.walk, "key:o"));
        EXPECT_NE(game.talk(), nullptr) << "the rules had the fleet answer";
        EXPECT_EQ(seen.hails_asked, 1);
        EXPECT_EQ(game.held("hail_buoy"), 6);
    }
    {
        // A fleet that decided not to attack is refused an answer by the rules: no buoy is spent, no talk, no fight,
        // and the tug stays in warp to the end of the time, when the fleet lets it go.
        hail_game game("starspeed_long_ebb_hail_flow_rule_refuses");
        ASSERT_TRUE(game.begin());
        game.vars()["species.3.standing"] = 13;
        watched_travel::counts seen;
        seen.hail = [](int, bool attacks, bool base) {
            EXPECT_FALSE(attacks);
            EXPECT_TRUE(base);
            return false;
        };
        watch_the_travel(game, seen);
        ASSERT_TRUE(game.depart(3, 3));
        ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
        auto* const meeting = game.in_warp();
        ASSERT_TRUE(press(*game.walk, "key:o"));
        game.walk->run_ticks(4);
        EXPECT_EQ(game.talk(), nullptr);
        EXPECT_EQ(seen.hails_asked, 1);
        EXPECT_EQ(game.held("hail_buoy"), 6);
        ASSERT_EQ(game.in_warp(), meeting) << "the tug is still in warp";
        EXPECT_EQ(meeting->banner(), "No reply to the hail.");
        EXPECT_TRUE(stays_in_warp_to_the_end(game, meeting, 150));
        EXPECT_EQ(game.fighting(), nullptr) << "a fleet that did not decide to attack does not";
        EXPECT_TRUE(game.arrives(3));
        EXPECT_EQ(seen.hails_asked, 1);
    }
}

TEST(long_ebb_hail, a_fleet_that_did_not_decide_to_attack_and_has_no_talk_is_no_fight_and_lets_the_tug_go) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_no_talk");
    ASSERT_TRUE(game.begin());
    game.vars()["species.3.standing"] = 13;
    // The Orrow have no conversation in this game (their talk is taken out of the campaign's).
    game.run.game->subsystems().get<games::common::talks_subsystem>().conversations.erase(103);
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    auto* const meeting = game.in_warp();
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(6);
    EXPECT_EQ(game.talk(), nullptr);
    EXPECT_EQ(game.fighting(), nullptr) << "no talk is no fight";
    EXPECT_EQ(game.held("hail_buoy"), 6) << "nothing is spent";
    ASSERT_EQ(game.in_warp(), meeting) << "and the tug is in warp still";
    EXPECT_EQ(meeting->banner(), "No reply to the hail.");
    EXPECT_TRUE(stays_in_warp_to_the_end(game, meeting, 150));
    EXPECT_EQ(game.fighting(), nullptr);
    EXPECT_TRUE(game.arrives(3)) << "the journey goes on";
}

TEST(long_ebb_hail, a_fleet_that_decided_to_attack_and_is_made_to_answer_with_no_talk_still_ambushes) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_no_talk_attacks");
    ASSERT_TRUE(game.begin());
    game.run.game->subsystems().get<games::common::talks_subsystem>().conversations.erase(103);
    watched_travel::counts seen;
    seen.hail = [](int, bool, bool) { return true; };
    watch_the_travel(game, seen);
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(6);
    EXPECT_EQ(game.talk(), nullptr);
    EXPECT_EQ(seen.hails_asked, 0) << "there is no talk to ask the rules about";
    frames_until_over(game);
    EXPECT_NE(game.fighting(), nullptr) << "it decided to attack: the ambush comes";
}

TEST(long_ebb_hail, a_hail_spends_nothing_whatever_the_pack_names_and_the_two_probe_rules_say) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_buoy_named");
    ASSERT_TRUE(game.begin());
    EXPECT_EQ(game.run.game->data().fight_shape.probe_item, "hail_buoy");
    auto& rules = const_cast<games::hooks::game_data&>(game.run.game->data()).rules;
    rules.warning_probe_spends = true;
    rules.probes_always_spend = true;
    game.vars()["species.3.standing"] = 13;
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(4);
    EXPECT_EQ(game.held("hail_buoy"), 6) << "the buoys are for probing, with the rules on or off";
    EXPECT_NE(game.talk(), nullptr);
}

TEST(long_ebb_hail, a_leg_that_the_chance_does_not_meet_is_still_asked_of_the_rules_which_may_meet_the_gauntlet) {
    SKIP_WITHOUT_LARGE_FILES();
    // The chance is the program's, from the table's data: with none ever met (a chance that never passes) the rules are
    // still asked, with `met` false, and the gauntlet's Sesh are met whatever the chance said.
    hail_game game("starspeed_long_ebb_hail_flow_gauntlet_chance");
    ASSERT_TRUE(game.begin());
    const_cast<games::common::encounter_table*>(game.run.game->data().encounters_of(1))->meet_one_in = 0x7fff;
    game.vars()["ebb.gauntlet"] = 1;
    ASSERT_TRUE(game.depart(3, 4));
    EXPECT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }))
        << "the gauntlet is met on a leg the chance did not pass";
    EXPECT_EQ(meeting_state(game).engage_at, 150);
}

TEST(long_ebb_hail, a_leg_whose_chance_does_not_pass_meets_no_one_unless_the_rules_say_so) {
    SKIP_WITHOUT_LARGE_FILES();
    {
        hail_game game("starspeed_long_ebb_hail_flow_no_chance");
        ASSERT_TRUE(game.begin());
        const_cast<games::common::encounter_table*>(game.run.game->data().encounters_of(1))->meet_one_in = 0x7fff;
        ASSERT_TRUE(game.depart(3, 0)); // (no people has set out to find the tug, and no gauntlet is on)
        EXPECT_FALSE(game.until(1500, [&] { return open_meeting_of(game) != nullptr; }));
        EXPECT_TRUE(game.arrives(3));
    }
    {
        // A people that has set out to find the tug is met whatever the chance says: the rules own that.
        hail_game game("starspeed_long_ebb_hail_flow_forced_no_chance");
        ASSERT_TRUE(game.begin());
        const_cast<games::common::encounter_table*>(game.run.game->data().encounters_of(1))->meet_one_in = 0x7fff;
        ASSERT_TRUE(game.depart(3, 3));
        EXPECT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    }
}

TEST(long_ebb_hail, a_species_that_cannot_be_hailed_takes_no_hail_and_the_console_says_there_is_no_reply) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_flow_not_hailable");
    ASSERT_TRUE(game.begin());
    game.vars()["species.3.standing"] = 13;
    const_cast<games::hooks::species_traits*>(game.run.game->data().traits(3))->hailable = false;
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.until(3000, [&] { return open_meeting_of(game) != nullptr; }));
    auto* const meeting = game.in_warp();
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(4);
    EXPECT_EQ(game.talk(), nullptr);
    EXPECT_EQ(game.held("hail_buoy"), 6) << "nothing is spent";
    ASSERT_EQ(game.in_warp(), meeting) << "no hail was taken: the tug stays in the drive";
    EXPECT_EQ(meeting->banner(), "No reply to the hail.");
    EXPECT_TRUE(meeting_state(game).hailed) << "the one hail is made, and the flag is kept";
    EXPECT_TRUE(stays_in_warp_to_the_end(game, meeting, 150));
}

// ---- The tug in warp, by the owner's states: what stays in warp, what drops out of it, what goes on ----

namespace {

/// Where a journey stands: the tank, the day, the legs flown and where the tug is.
struct standing {
    int fuel = 0;
    std::int64_t day = 0;
    std::size_t legs_flown = 0, legs = 0;
    std::array<std::int16_t, 3> at{};
    entt::entity bound_for = entt::null;
    bool operator==(const standing&) const = default;
};

standing standing_of(hail_game& game) {
    auto& travel = game.run.game->subsystems().get<games::common::travel_subsystem>();
    standing s;
    s.fuel = game.run.game->world().get<games::trade::ship_cargo>(game.player()).fuel;
    s.day = game.var("mod.long-ebb.day");
    s.legs_flown = travel.journey().next;
    s.legs = travel.journey().legs.size();
    s.at = travel.space_position();
    s.bound_for = travel.journey().to;
    return s;
}

/// The chance of a leg meeting a fleet made so small that only the rules' own meetings happen.
void no_chance_meetings(hail_game& game) {
    const_cast<games::common::encounter_table*>(game.run.game->data().encounters_of(1))->meet_one_in = 0x7fff;
}

/// Rules that meet `species` at the end of every leg that is asked, whatever the chance says, and whose fleet attacks
/// only in the meeting numbered `attacking` (counted from 1; 0: none does).
class every_leg_meets final : public games::hooks::travel_rules_forward {
public:
    struct plan {
        int species = 2, attacking = 0, met = 0;
    };
    every_leg_meets(std::unique_ptr<games::hooks::travel_rules> next, plan& p)
        : travel_rules_forward(std::move(next)), plan_(p) {}
    games::common::encounter roll_encounter(const games::common::encounter_world&) override {
        ++plan_.met;
        return {plan_.species, 0};
    }
    bool attacks(int, games::hooks::species_number, const games::common::attack_rule&,
                 const games::hooks::standing_fn&, const games::hooks::random15_fn&) override {
        return plan_.met == plan_.attacking;
    }

private:
    plan& plan_;
};

void meet_at_every_leg(hail_game& game, every_leg_meets::plan& p) {
    game.run.host->services().decorate<games::hooks::travel_rules>(
        "test_every_leg", [&p](std::unique_ptr<games::hooks::travel_rules> next) {
            return std::unique_ptr<games::hooks::travel_rules>(
                std::make_unique<every_leg_meets>(std::move(next), p));
        });
}

/// Legs of 20 units, so that a journey to the system at index 3 has the legs for several meetings.
void short_legs(hail_game& game) {
    const_cast<games::common::encounter_table*>(game.run.game->data().encounters_of(1))->leg_length = 20;
}

/// What a journey to the system at `index` ends with where no fleet is met on the way (`short_ones`: in short legs).
standing quiet_journey_end(const char* saves, int index, bool short_ones = false) {
    hail_game game(saves);
    standing none;
    if (!game.begin())
        return none;
    no_chance_meetings(game);
    if (short_ones)
        short_legs(game);
    if (!game.depart(index, 0) || !game.arrives(index))
        return none;
    return standing_of(game);
}

/// Runs until the meeting `meeting` is over (another screen is on top), a tick at a time, and tells whether the standing
/// of the journey was `held` at each and the tug in warp.
bool journey_stands_through(hail_game& game, games::screens::combat_screen* meeting, const standing& held) {
    for (int t = 0; t < 4000 && game.run.session->screens().top() == meeting; ++t) {
        if (!game.in_warp() || !(standing_of(game) == held))
            return false;
        game.walk->run_ticks(1);
    }
    return game.run.session->screens().top() != meeting;
}

/// The ticks, from now, that the drive view is up (a cockpit in the drive that is no meeting) until something else is
/// on top: the next meeting, or the way in to the arrival.
int drive_ticks_to_the_arrival(hail_game& game) {
    int ticks = 0;
    for (int t = 0; t < 6000; ++t) {
        const auto* const top =
            dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
        if (!top || top->warp_meeting() || !top->driving())
            return ticks;
        ++ticks;
        game.walk->run_ticks(1);
    }
    return -1;
}

/// The chart on top, if it is.
games::screens::starmap_screen* chart_on_top(hail_game& game) {
    return dynamic_cast<games::screens::starmap_screen*>(game.run.session->screens().top());
}

} // namespace

TEST(long_ebb_hail, a_meeting_adds_no_time_and_no_fuel_and_the_let_go_goes_on_in_warp_to_the_arrival) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto quiet = quiet_journey_end("starspeed_long_ebb_hail_state_control", 3);
    ASSERT_GT(quiet.day, 0);
    hail_game game("starspeed_long_ebb_hail_state_let_go");
    ASSERT_TRUE(game.begin());
    no_chance_meetings(game);
    const auto start = standing_of(game);
    ASSERT_TRUE(game.depart(3, 2)); // (only the Vellid that set out are met, once)
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
    auto* const meeting = game.in_warp();
    const auto at_the_meeting = standing_of(game);
    EXPECT_GE(at_the_meeting.legs_flown, 1u);
    EXPECT_LT(at_the_meeting.legs_flown, at_the_meeting.legs) << "legs are left to fly";
    EXPECT_LT(at_the_meeting.fuel, start.fuel) << "the legs flown so far are paid for";
    EXPECT_GT(at_the_meeting.day, start.day);
    // The meeting is a standstill of the journey's books: no time, no fuel, no move, no leg.
    ASSERT_TRUE(journey_stands_through(game, meeting, at_the_meeting));
    // The fleet has let the tug go: the screen that follows is still the drive's view, not a flash of anything else.
    ASSERT_TRUE(drive_view_up(game)) << game.walk->screen_name();
    EXPECT_FALSE(game.in_warp()) << "it is no meeting";
    EXPECT_EQ(game.talk(), nullptr);
    EXPECT_EQ(game.fighting(), nullptr);
    const auto after = standing_of(game);
    EXPECT_EQ(after.legs_flown, after.legs) << "the rest of the legs are flown, once";
    EXPECT_EQ(after.fuel, quiet.fuel) << "no double fuel: what a journey with no meeting spends";
    EXPECT_EQ(after.day, quiet.day) << "and no time added by the meeting";
    // The rest of the journey plays in the drive for the time of the legs left, and then the tug arrives.
    EXPECT_GE(drive_ticks_to_the_arrival(game), 10) << "the drive view carries on";
    EXPECT_TRUE(game.arrives(3));
    EXPECT_EQ(standing_of(game).fuel, quiet.fuel);
    EXPECT_EQ(standing_of(game).day, quiet.day);
}

TEST(long_ebb_hail, two_encounters_in_a_row_each_hold_the_tug_in_warp_and_each_leg_is_paid_once) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto quiet = quiet_journey_end("starspeed_long_ebb_hail_state_two_control", 3, true);
    hail_game game("starspeed_long_ebb_hail_state_two");
    ASSERT_TRUE(game.begin());
    every_leg_meets::plan plan;
    meet_at_every_leg(game, plan);
    short_legs(game);
    ASSERT_TRUE(game.depart(3, 0));
    ASSERT_GE(standing_of(game).legs, 3u) << "the journey has the legs for two meetings";
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
    auto* const first = game.in_warp();
    const auto one = standing_of(game);
    ASSERT_TRUE(journey_stands_through(game, first, one));
    EXPECT_TRUE(drive_view_up(game)) << "the drive carries on between the two";
    // The second meeting comes one leg on, at its own cost and no more.
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
    auto* const second = game.in_warp();
    EXPECT_NE(second, first);
    const auto two = standing_of(game);
    EXPECT_EQ(two.legs_flown, one.legs_flown + 1);
    EXPECT_LT(two.fuel, one.fuel);
    EXPECT_GT(two.day, one.day);
    EXPECT_GE(plan.met, 2);
    ASSERT_TRUE(journey_stands_through(game, second, two));
    EXPECT_TRUE(game.arrives(3));
    EXPECT_EQ(standing_of(game).fuel, quiet.fuel) << "no leg was paid twice";
    EXPECT_EQ(standing_of(game).day, quiet.day);
}

TEST(long_ebb_hail, a_peaceful_talk_goes_on_to_the_next_leg_in_warp_and_the_next_meeting) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_state_peace");
    ASSERT_TRUE(game.begin());
    game.vars()["species.3.standing"] = 13; // (the Orrow answer a hail)
    every_leg_meets::plan plan;
    plan.species = 3;
    meet_at_every_leg(game, plan);
    short_legs(game);
    ASSERT_TRUE(game.depart(3, 0));
    ASSERT_GE(standing_of(game).legs, 3u);
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
    auto* const first = game.in_warp();
    const auto one = standing_of(game);
    ASSERT_TRUE(press(*game.walk, "key:o"));
    ASSERT_NE(game.talk(), nullptr) << "the answered hail drops the tug out of the drive";
    EXPECT_NE(game.run.session->screens().top(), first);
    ASSERT_TRUE(game.say("orrow", "My ark is dying."));
    ASSERT_TRUE(game.say("orrow", "Leave"));
    EXPECT_EQ(game.fighting(), nullptr);
    // Back in warp: the drive view again, and the next leg's meeting comes.
    EXPECT_TRUE(drive_view_up(game)) << game.walk->screen_name();
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
    const auto two = standing_of(game);
    EXPECT_EQ(two.legs_flown, one.legs_flown + 1) << "the talk took no leg and no time";
    EXPECT_GE(plan.met, 2);
}

TEST(long_ebb_hail, over_a_meeting_the_chart_opens_but_refuses_every_departure_and_the_destination_stays) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_state_chart");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 3)); // (an Orrow patrol that attacks)
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
    auto* const meeting = game.in_warp();
    const auto held = standing_of(game);
    const auto plating = meeting->ship_model().plating();
    ASSERT_TRUE(press(*game.walk, "key:n"));
    auto* const map = chart_on_top(game);
    ASSERT_NE(map, nullptr) << "the chart opens over the meeting: " << game.walk->screen_name();
    ASSERT_TRUE(map->select(game.system(2)));
    // The plain spindrive, and the emergency one (the Alt held with it), are both refused with the line.
    ASSERT_TRUE(press(*game.walk, "key:return"));
    EXPECT_EQ(map->status(), "A fleet is near.");
    EXPECT_EQ(game.run.session->screens().top(), map) << "the chart stays up";
    EXPECT_EQ(standing_of(game), held) << "a refused departure changes nothing, nor the destination";
    game.walk->feed(key("key:left_alt", true));
    game.walk->run_ticks(1);
    ASSERT_TRUE(press(*game.walk, "key:return"));
    game.walk->feed(key("key:left_alt", false));
    game.walk->run_ticks(2);
    EXPECT_EQ(map->status(), "A fleet is near.");
    EXPECT_EQ(game.run.session->screens().top(), map);
    EXPECT_EQ(standing_of(game), held) << "the emergency departure is refused too, and costs nothing";
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    ASSERT_EQ(game.in_warp(), meeting) << "back in the meeting: the cockpit was never popped";
    EXPECT_EQ(meeting->ship_model().plating(), plating) << "no hit of an emergency drive was taken";
    EXPECT_EQ(game.run.game->subsystems().get<games::common::travel_subsystem>().journey().to, held.bound_for);
    EXPECT_TRUE(meeting->warning_now()) << "and the meeting runs on";
}

namespace {

/// The frames a meeting held in the drive has run.
int warp_frames(const games::screens::combat_screen& meeting) {
    return meeting.warning_now()->frames;
}

/// The frames a stretch of `ticks` of the game's clock makes: the clock misses one tick in seven and runs a frame in
/// four of the others, which is 15 frames a second of 70 ticks. (The count may be a few frames out at its edges.)
int frames_in(int ticks) {
    return ticks * 6 / 7 / 4;
}

} // namespace

TEST(long_ebb_hail, the_meetings_time_stands_still_only_while_the_pause_menu_is_open) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_state_pause_stands");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 3)); // (an Orrow patrol that attacks at ten seconds)
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
    auto* const meeting = game.in_warp();
    game.walk->run_ticks(70);
    const int before = warp_frames(*meeting);
    ASSERT_GT(before, 5);
    ASSERT_LT(before, 60);
    // The pause menu stays open for a quarter of a minute: no frame of the meeting runs, and it does not end.
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    ASSERT_EQ(game.in_warp(), nullptr) << "a menu is over the cockpit: " << game.walk->screen_name();
    game.walk->run_ticks(70 * 15);
    ASSERT_EQ(game.fighting(), nullptr);
    EXPECT_EQ(warp_frames(*meeting), before) << "nothing runs under the pause menu";
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    ASSERT_EQ(game.in_warp(), meeting) << "back in the meeting, which has not ended";
    EXPECT_LE(warp_frames(*meeting), before + 3) << "the fifteen seconds under the menu were not counted";
    // What is left of the ten seconds is run: the ambush comes at the meeting's own ten seconds, not before.
    const int left = 150 - warp_frames(*meeting);
    game.walk->run_ticks((left - 20) * 28 / 6);
    EXPECT_NE(game.in_warp(), nullptr) << "no ambush yet";
    EXPECT_TRUE(game.until(700, [&] { return game.fighting() != nullptr; })) << "the ambush at its time";
}

TEST(long_ebb_hail, the_meetings_time_runs_on_under_the_chart_and_a_file_dialog) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_state_chart_runs");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 3)); // (the ambush comes at ten seconds)
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
    auto* const meeting = game.in_warp();
    game.walk->run_ticks(30);
    int before = warp_frames(*meeting);
    // Two seconds' worth of ticks under the chart: about thirty frames of the meeting are counted on leaving it.
    ASSERT_TRUE(press(*game.walk, "key:n"));
    ASSERT_EQ(game.walk->screen_name(), "chart");
    game.walk->run_ticks(140);
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    ASSERT_EQ(game.in_warp(), meeting);
    int after = warp_frames(*meeting);
    EXPECT_GE(after - before, frames_in(140) - 2) << "the time under the chart is counted";
    EXPECT_LE(after - before, frames_in(140) + 6);
    // The same under a save dialog.
    before = after;
    with_alt(game, "key:g");
    ASSERT_EQ(game.walk->screen_name(), "file_dialog");
    game.walk->run_ticks(140);
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    ASSERT_EQ(game.in_warp(), meeting);
    after = warp_frames(*meeting);
    EXPECT_GE(after - before, frames_in(140) - 2) << "the time under the file dialog is counted";
    EXPECT_LE(after - before, frames_in(140) + 12);
    // A meeting in the cockpit alone runs frames_in(ticks) frames of ticks, counted the same.
    before = after;
    game.walk->run_ticks(140);
    EXPECT_NEAR(warp_frames(*meeting) - before, frames_in(140), 3);
}

TEST(long_ebb_hail, a_meeting_that_runs_out_under_the_chart_ends_as_the_chart_is_left) {
    SKIP_WITHOUT_LARGE_FILES();
    {
        // The patrol that attacks: its ambush comes as soon as the chart goes, the ten seconds having passed.
        hail_game game("starspeed_long_ebb_hail_state_chart_ambush");
        ASSERT_TRUE(game.begin());
        ASSERT_TRUE(game.depart(3, 3));
        ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
        ASSERT_TRUE(press(*game.walk, "key:n"));
        ASSERT_EQ(game.walk->screen_name(), "chart");
        game.walk->run_ticks(70 * 12);
        EXPECT_EQ(game.walk->screen_name(), "chart") << "the chart is not closed for the meeting";
        ASSERT_TRUE(press(*game.walk, "key:escape"));
        EXPECT_TRUE(game.until(700, [&] { return game.fighting() != nullptr; }))
            << "the ambush: " << game.walk->screen_name();
    }
    {
        // A patrol that lets the tug go does so, and the journey goes on to the end.
        hail_game game("starspeed_long_ebb_hail_state_chart_let_go");
        ASSERT_TRUE(game.begin());
        game.vars()["species.3.standing"] = 13;
        ASSERT_TRUE(game.depart(3, 3));
        ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
        ASSERT_TRUE(press(*game.walk, "key:n"));
        ASSERT_EQ(game.walk->screen_name(), "chart");
        game.walk->run_ticks(70 * 12);
        ASSERT_TRUE(press(*game.walk, "key:escape"));
        EXPECT_TRUE(game.until(700, [&] { return game.in_warp() == nullptr; })) << "the let-go";
        EXPECT_EQ(game.fighting(), nullptr);
        EXPECT_TRUE(game.arrives(3));
    }
}

TEST(long_ebb_hail, a_line_over_the_fleets_in_warp_clears_and_the_fleets_comes_back) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_state_line");
    ASSERT_TRUE(game.begin());
    game.vars()["species.3.standing"] = 13;
    watched_travel::counts seen;
    seen.hail = [](int, bool, bool) { return false; };
    watch_the_travel(game, seen);
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
    auto* const meeting = game.in_warp();
    EXPECT_NE(meeting->banner().find("Press O to hail"), std::string::npos) << meeting->banner();
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(2);
    EXPECT_EQ(meeting->banner(), "No reply to the hail.");
    ASSERT_TRUE(game.until(450, [&] { return meeting->banner() != "No reply to the hail."; }))
        << "the line goes after its time";
    ASSERT_EQ(game.in_warp(), meeting);
    EXPECT_NE(meeting->banner().find("Press O to hail"), std::string::npos)
        << "and the fleet's own line is up again: " << meeting->banner();
}

TEST(long_ebb_hail, the_fleets_ship_turns_in_the_target_display_at_every_detail) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const int detail : {1, 2, 3}) {
        SCOPED_TRACE(detail);
        hail_game game(("starspeed_long_ebb_hail_state_detail_" + std::to_string(detail)).c_str());
        ASSERT_TRUE(game.begin());
        games::common::campaign_view_adapter(*game.run.game).set_detail(detail);
        ASSERT_TRUE(game.depart(3, 2));
        ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
        auto* const cockpit = game.in_warp();
        ASSERT_GE(cockpit->target(), 2);
        game.walk->run_ticks(3);
        const auto first = cockpit->target_shown();
        ASSERT_TRUE(first);
        game.walk->run_ticks(15);
        ASSERT_EQ(game.in_warp(), cockpit);
        const auto second = cockpit->target_shown();
        ASSERT_TRUE(second);
        EXPECT_NE(second->heading, first->heading) << "turning a second on";
        game.walk->run_ticks(15);
        ASSERT_EQ(game.in_warp(), cockpit);
        EXPECT_NE(cockpit->target_shown()->heading, second->heading);
    }
}

TEST(long_ebb_hail, a_saved_meeting_keeps_its_length_and_when_the_fleet_attacks) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const bool attacking : {true, false}) {
        SCOPED_TRACE(attacking);
        hail_game game(attacking ? "starspeed_long_ebb_hail_state_saved_attack"
                                 : "starspeed_long_ebb_hail_state_saved_go");
        ASSERT_TRUE(game.begin());
        if (!attacking)
            game.vars()["species.3.standing"] = 13;
        watched_travel::counts seen;
        seen.seconds = [](int, int) { return 7; };
        watch_the_travel(game, seen);
        ASSERT_TRUE(game.depart(3, 3));
        ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
        game.walk->run_ticks(25);
        const auto saved = meeting_state(game);
        EXPECT_EQ(saved.length, 105);
        EXPECT_EQ(saved.engage_at, attacking ? 105 : -1);
        with_alt(game, "key:g");
        ASSERT_TRUE(name_it(game, attacking ? "savedattack" : "savedgo"));
        game.walk->run_ticks(10);
        with_alt(game, "key:l");
        ASSERT_TRUE(name_it(game, attacking ? "savedattack" : "savedgo"));
        game.walk->run_ticks(4);
        ASSERT_NE(game.in_warp(), nullptr) << game.walk->screen_name();
        const auto loaded = meeting_state(game);
        EXPECT_TRUE(loaded.warp);
        EXPECT_EQ(loaded.length, 105);
        EXPECT_EQ(loaded.engage_at, attacking ? 105 : -1);
        EXPECT_FALSE(loaded.hailed);
        EXPECT_GE(loaded.frames, saved.frames);
        EXPECT_LE(frames_until_over(game), 105);
        EXPECT_EQ(game.fighting() != nullptr, attacking) << "the ambush, or the let-go, at the saved time";
    }
}

TEST(long_ebb_hail, a_hail_at_the_ninth_second_leaves_the_ambush_at_the_tenth_exactly) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_state_ninth");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
    auto* const meeting = game.in_warp();
    while (meeting_state(game).frames < 9 * 15 && game.in_warp() == meeting)
        game.walk->run_ticks(1);
    ASSERT_EQ(game.in_warp(), meeting);
    ASSERT_TRUE(press(*game.walk, "key:o"));
    ASSERT_EQ(game.in_warp(), meeting) << "ignored: the tug does not drop out";
    EXPECT_EQ(game.held("hail_buoy"), 6);
    EXPECT_TRUE(stays_in_warp_to_the_end(game, meeting, 150));
    EXPECT_NE(game.fighting(), nullptr) << "the ambush opens at the ten seconds from the meeting's start";
}

TEST(long_ebb_hail, o_at_a_system_hails_by_radio_and_p_still_probes_for_a_buoy) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_state_system");
    ASSERT_TRUE(game.begin());
    no_chance_meetings(game);
    ASSERT_TRUE(game.depart(6, 0)); // (a system no one holds)
    ASSERT_TRUE(game.arrives(6));
    for (int wait = 0; wait < 400 && !game.at_rest(); ++wait)
        game.walk->run_ticks(5);
    game.walk->run_ticks(30);
    auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    const int buoys = static_cast<int>(game.held("hail_buoy"));
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(2);
    EXPECT_EQ(cockpit->banner(), "No reply to the hail.") << "no one answers at an empty system";
    EXPECT_EQ(game.held("hail_buoy"), buoys) << "the hail costs no buoy";
    EXPECT_EQ(game.talk(), nullptr);
    EXPECT_EQ(game.run.session->screens().top(), cockpit);
    // The probe is the buoy's: it is sent and brings up the system's page.
    ASSERT_TRUE(press(*game.walk, "key:p"));
    for (int wait = 0; wait < 200 && game.walk->screen_name() != "system_view"; ++wait)
        game.walk->run_ticks(5);
    EXPECT_EQ(game.walk->screen_name(), "system_view");
    EXPECT_EQ(game.held("hail_buoy"), buoys - 1);
}

namespace {

/// How many files the saved games' folder holds.
std::size_t files_saved(hail_game& game) {
    const auto folder = game.run.game->save_file_named("probe").parent_path();
    std::error_code ignored;
    if (!std::filesystem::exists(folder, ignored))
        return 0;
    return static_cast<std::size_t>(std::distance(std::filesystem::directory_iterator(folder),
                                                  std::filesystem::directory_iterator()));
}

/// The cockpit on top, if there is one.
games::screens::combat_screen* cockpit_on_top(hail_game& game) {
    return dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
}

/// Takes the tug to the system at `index` and to rest in its cockpit, no fleet being met on the
/// way.
bool at_rest_at(hail_game& game, int index) {
    no_chance_meetings(game);
    if (!game.depart(index, 0) || !game.arrives(index))
        return false;
    for (int wait = 0; wait < 400 && !game.at_rest(); ++wait)
        game.walk->run_ticks(5);
    game.walk->run_ticks(30);
    return game.at_rest() && cockpit_on_top(game) != nullptr;
}

} // namespace

TEST(long_ebb_hail,
     the_chart_opened_over_a_meeting_offers_no_save_and_a_save_in_the_meeting_still_loads) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_chart_no_save");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 2));
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
    auto* const meeting = game.in_warp();
    game.walk->run_ticks(30);
    const auto written = files_saved(game);
    // The chart opens over the meeting, and neither the save key nor the load key is offered on it:
    // a save made there would have no journey and no meeting in it.
    ASSERT_TRUE(press(*game.walk, "key:n"));
    ASSERT_EQ(game.walk->screen_name(), "chart");
    with_alt(game, "key:g");
    EXPECT_EQ(game.walk->screen_name(), "chart") << "no save dialog over a meeting's chart";
    with_alt(game, "key:l");
    EXPECT_EQ(game.walk->screen_name(), "chart") << "no load dialog either";
    EXPECT_EQ(files_saved(game), written) << "nothing was written";
    ASSERT_TRUE(press(*game.walk, "key:escape"));
    ASSERT_EQ(game.in_warp(), meeting);
    // A save made in the meeting itself keeps the journey and the meeting.
    const auto journey = standing_of(game);
    with_alt(game, "key:g");
    ASSERT_TRUE(name_it(game, "chartnosave"));
    EXPECT_EQ(files_saved(game), written + 1);
    game.walk->run_ticks(30);
    with_alt(game, "key:l");
    ASSERT_TRUE(name_it(game, "chartnosave"));
    game.walk->run_ticks(4);
    ASSERT_NE(game.in_warp(), nullptr) << game.walk->screen_name();
    EXPECT_TRUE(meeting_state(game).warp) << "the load is in the drive, the meeting held";
    const auto loaded = standing_of(game);
    EXPECT_EQ(loaded.bound_for, journey.bound_for) << "the journey was kept";
    EXPECT_EQ(loaded.legs, journey.legs);
}

TEST(long_ebb_hail, o_at_a_system_with_people_opens_their_talk_at_once_and_costs_no_buoy) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_o_people");
    ASSERT_TRUE(game.begin());
    game.vars()["species.2.standing"] = 0; // (Margin: the Vellid are at peace)
    ASSERT_TRUE(at_rest_at(game, 1));
    auto* const cockpit = cockpit_on_top(game);
    ASSERT_NE(cockpit, nullptr);
    const auto buoys = game.held("hail_buoy");
    ASSERT_EQ(game.talk(), nullptr);
    ASSERT_TRUE(press(*game.walk, "key:o"));
    ASSERT_TRUE(game.until(300, [&] { return game.talk() != nullptr; }))
        << "the people of the system answer";
    EXPECT_EQ(game.held("hail_buoy"), buoys) << "a hail by radio costs no buoy";
    EXPECT_NE(game.run.session->screens().top(), cockpit);
}

TEST(long_ebb_hail, o_does_nothing_where_the_game_has_no_journey_meetings_and_costs_no_buoy) {
    SKIP_WITHOUT_LARGE_FILES();
    // (A system with people, and one with none: the key is the hail only in the flow of
    // `journey_meetings`.)
    for (const int index : {1, 6}) {
        SCOPED_TRACE(index);
        hail_game game(("starspeed_long_ebb_hail_o_off_" + std::to_string(index)).c_str());
        ASSERT_TRUE(game.begin());
        game.vars()["species.2.standing"] = 0;
        ASSERT_TRUE(at_rest_at(game, index));
        // (The game's journey is flown, then the rule is off and the cockpit at the system is made
        // again, by a load: it is a cockpit of a game without the flow.)
        const_cast<games::hooks::game_data&>(game.run.game->data()).rules.journey_meetings = false;
        const auto file = game.run.game->save_file_named("rule_off");
        ASSERT_TRUE(game.run.game->save_to(file));
        auto loaded = game.run.game->load_from(file);
        ASSERT_TRUE(loaded);
        game.run.session->screens().push(std::move(*loaded));
        game.walk->run_ticks(60);
        for (int wait = 0; wait < 400 && !game.at_rest(); ++wait)
            game.walk->run_ticks(5);
        auto* const cockpit = cockpit_on_top(game);
        ASSERT_NE(cockpit, nullptr);
        const auto buoys = game.held("hail_buoy");
        const auto depth = game.run.session->screens().size();
        const auto banner = cockpit->banner();
        ASSERT_TRUE(press(*game.walk, "key:o"));
        game.walk->run_ticks(300);
        EXPECT_EQ(game.talk(), nullptr) << "no talk opens";
        EXPECT_EQ(game.run.session->screens().top(), cockpit);
        EXPECT_EQ(game.run.session->screens().size(), depth);
        EXPECT_EQ(cockpit->banner(), banner) << "nothing is said";
        EXPECT_EQ(game.held("hail_buoy"), buoys) << "and no buoy is spent";
    }
}

TEST(long_ebb_hail,
     a_probe_with_no_one_to_answer_says_no_reply_to_the_buoy_and_a_hail_says_no_reply_to_the_hail) {
    SKIP_WITHOUT_LARGE_FILES();
    // The words of the game say the two apart, in both of its words files.
    for (const char* file : {"/content/fight_words.json", "/words/screens.json"}) {
        SCOPED_TRACE(file);
        std::ifstream in(game_dir + file);
        std::ostringstream text;
        text << in.rdbuf();
        auto words = json::parse(text.str());
        if (words.contains("fight"))
            words = words.at("fight");
        EXPECT_EQ(words.at("probe_no_reply").get<std::string>(), "No reply to the hail buoy.");
        EXPECT_EQ(words.at("hail_no_reply").get<std::string>(), "No reply to the hail.");
    }
    // And the cockpit says them so: the hail at a system no one holds, the probe where there is no
    // system to read.
    hail_game game("starspeed_long_ebb_hail_two_no_replies");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(at_rest_at(game, 6));
    auto* const cockpit = cockpit_on_top(game);
    ASSERT_NE(cockpit, nullptr);
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(2);
    EXPECT_EQ(cockpit->banner(), "No reply to the hail.");
    game.run.game->world().get<games::location>(game.player()).system = entt::null;
    const auto file = game.run.game->save_file_named("adrift");
    ASSERT_TRUE(game.run.game->save_to(file));
    auto loaded = game.run.game->load_from(file);
    ASSERT_TRUE(loaded);
    game.run.session->screens().push(std::move(*loaded));
    game.walk->run_ticks(60);
    auto* const adrift = cockpit_on_top(game);
    ASSERT_NE(adrift, nullptr);
    ASSERT_TRUE(press(*game.walk, "key:p"));
    std::string said;
    for (int t = 0; t < 600 && said.empty() && cockpit_on_top(game) == adrift; ++t) {
        game.walk->run_ticks(1);
        if (adrift->banner().find("No reply") != std::string::npos)
            said = adrift->banner();
    }
    EXPECT_EQ(said, "No reply to the hail buoy.");
}

namespace {

/// What running a meeting out a tick at a time found.
struct meeting_end {
    int tick =
        0; ///< the number of the tick that ended it (from 1: the first run after it was first seen)
    int frames_before = 0; ///< the frames it had run before that tick
    int most_per_tick = 0; ///< the most frames any tick ran
};

/// Runs the meeting `meeting` a tick at a time to its end; with `press_at` above 0, the hail key is
/// pressed in the tick of that number (counted from 1), in that tick alone.
meeting_end run_meeting_out(hail_game& game, games::screens::combat_screen* meeting, int press_at) {
    meeting_end end;
    int last = meeting->warning_now()->frames;
    for (int tick = 1; tick <= 4000; ++tick) {
        if (game.run.session->screens().top() != meeting)
            break;
        end.frames_before = meeting->warning_now()->frames;
        end.most_per_tick = std::max(end.most_per_tick, end.frames_before - last);
        last = end.frames_before;
        if (tick == press_at) {
            game.walk->feed(key("key:o", true));
            game.walk->feed(key("key:o", false));
        }
        game.walk->run_ticks(1);
        end.tick = tick;
    }
    return end;
}

/// A new game with a meeting begun with the Orrow (`grievance`: 16 attacks, 13 does not): the
/// cockpit of it.
games::screens::combat_screen* orrow_meeting(hail_game& game, int grievance) {
    if (!game.begin())
        return nullptr;
    game.vars()["species.3.standing"] = grievance;
    if (!game.depart(3, 3) || !game.until(3000, [&] { return game.in_warp() != nullptr; }))
        return nullptr;
    return game.in_warp();
}

} // namespace

TEST(long_ebb_hail, the_ambush_opens_on_the_frame_the_meetings_length_has_run) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_exact_ambush");
    auto* const meeting = orrow_meeting(game, 16);
    ASSERT_NE(meeting, nullptr);
    const int length = packs_frames(game);
    ASSERT_EQ(length, 150);
    ASSERT_EQ(meeting_state(game).length, length);
    ASSERT_EQ(meeting_state(game).engage_at, length);
    const auto end = run_meeting_out(game, meeting, 0);
    EXPECT_LE(end.most_per_tick, 1) << "no tick ran two frames, so none was skipped over";
    EXPECT_EQ(end.frames_before, length - 1)
        << "the meeting was on top until the tick that ran its last frame";
    const auto* const next = cockpit_on_top(game);
    ASSERT_NE(next, nullptr);
    EXPECT_NE(next, meeting);
    EXPECT_FALSE(next->warp_meeting());
    EXPECT_TRUE(next->coming_in() || next->sim().status().phase == 2)
        << "the ambush's fight is opening";
}

TEST(
    long_ebb_hail,
    o_pressed_on_the_frame_the_meeting_ends_is_answered_by_a_fleet_that_answers_else_the_end_stands) {
    SKIP_WITHOUT_LARGE_FILES();
    // The outcome, chosen: the time is counted in frames and the hail is read in the same step as
    // the frame that reaches the end. A fleet that answers the hail answers it (its talk opens in
    // place of the let-go), as it would a tick earlier; a fleet that does not answer (it attacks,
    // or the rules say no) is told so, and the end that was coming comes: the ambush, or the
    // let-go.
    int ends_at = 0;
    {
        hail_game game("starspeed_long_ebb_hail_last_frame_probe");
        auto* const meeting = orrow_meeting(game, 13);
        ASSERT_NE(meeting, nullptr);
        const auto end = run_meeting_out(game, meeting, 0);
        ASSERT_EQ(end.frames_before, packs_frames(game) - 1);
        ends_at = end.tick;
    }
    ASSERT_GT(ends_at, 100);
    { // (answers: its talk opens in place of the let-go, and the journey goes on from it)
        hail_game game("starspeed_long_ebb_hail_last_frame_answered");
        auto* const meeting = orrow_meeting(game, 13);
        ASSERT_NE(meeting, nullptr);
        const auto end = run_meeting_out(game, meeting, ends_at);
        EXPECT_EQ(end.tick, ends_at) << "the same tick ended it";
        EXPECT_EQ(end.frames_before, packs_frames(game) - 1) << "on the frame the time ends";
        ASSERT_NE(game.talk(), nullptr) << "the hail was answered";
        EXPECT_EQ(game.held("hail_buoy"), 6);
        ASSERT_TRUE(game.say("orrow", "My ark is dying."));
        ASSERT_TRUE(game.say("orrow", "Leave"));
        EXPECT_EQ(game.talk(), nullptr);
        EXPECT_TRUE(game.arrives(3)) << "the journey goes on";
    }
    { // (does not answer: the let-go comes as it would have)
        hail_game game("starspeed_long_ebb_hail_last_frame_ignored");
        ASSERT_TRUE(game.begin());
        watched_travel::counts seen;
        seen.hail = [](int, bool, bool) { return false; };
        watch_the_travel(game, seen);
        game.vars()["species.3.standing"] = 13;
        ASSERT_TRUE(game.depart(3, 3));
        ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
        auto* const meeting = game.in_warp();
        const auto end = run_meeting_out(game, meeting, ends_at);
        EXPECT_EQ(end.tick, ends_at);
        EXPECT_EQ(game.talk(), nullptr);
        EXPECT_EQ(game.fighting(), nullptr);
        EXPECT_TRUE(game.arrives(3)) << "let go, the journey goes on";
    }
    { // (attacks: the ambush opens on that tick as it would have)
        hail_game plain_game("starspeed_long_ebb_hail_last_frame_attack_plain");
        auto* const meeting = orrow_meeting(plain_game, 16);
        ASSERT_NE(meeting, nullptr);
        const auto plain = run_meeting_out(plain_game, meeting, 0);
        hail_game pressed("starspeed_long_ebb_hail_last_frame_attack");
        auto* const there = orrow_meeting(pressed, 16);
        ASSERT_NE(there, nullptr);
        const auto end = run_meeting_out(pressed, there, plain.tick);
        EXPECT_EQ(end.tick, plain.tick) << "the hail did not hold the ambush back";
        EXPECT_EQ(pressed.talk(), nullptr) << "a fleet that attacks gives no answer";
        const auto* const next = cockpit_on_top(pressed);
        ASSERT_NE(next, nullptr);
        EXPECT_FALSE(next->warp_meeting());
        EXPECT_TRUE(next->coming_in() || next->sim().status().phase == 2) << "the ambush";
    }
}

namespace {

/// Writes a picture to the folder EBB_SHOTS names, if one is named (the tests keep nothing otherwise).
void keep_shot(const content::image& image, const std::string& name) {
    const char* const folder = std::getenv("EBB_SHOTS");
    if (!folder)
        return;
    if (const auto png = formats::encode_png(image)) {
        std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
        out.write(reinterpret_cast<const char*>(png->data()), static_cast<std::streamsize>(png->size()));
    }
}

} // namespace

TEST(long_ebb_hail, a_meeting_in_warp_is_drawn_before_a_hail_after_an_ignored_one_and_after_the_let_go) {
    SKIP_WITHOUT_LARGE_FILES();
    // (With EBB_SHOTS set to a folder the three pictures are kept there.)
    hail_game game("starspeed_long_ebb_hail_state_shots");
    ASSERT_TRUE(game.begin());
    game.vars()["species.3.standing"] = 13;
    watched_travel::counts seen;
    seen.hail = [](int, bool, bool) { return false; };
    watch_the_travel(game, seen);
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.until(3000, [&] { return game.in_warp() != nullptr; }));
    auto* const meeting = game.in_warp();
    game.walk->run_ticks(40);
    keep_shot(game.walk->picture(), "1_in_warp_before_a_hail");
    ASSERT_TRUE(press(*game.walk, "key:o"));
    game.walk->run_ticks(20);
    ASSERT_EQ(game.in_warp(), meeting) << "still in warp after the ignored hail";
    keep_shot(game.walk->picture(), "2_in_warp_after_an_ignored_hail");
    ASSERT_TRUE(stays_in_warp_to_the_end(game, meeting, 150));
    ASSERT_TRUE(drive_view_up(game)) << "the drive view after the let-go";
    game.walk->run_ticks(30);
    ASSERT_TRUE(drive_view_up(game));
    keep_shot(game.walk->picture(), "3_in_the_drive_after_the_let_go");
}

// A patrol that has decided to attack is a fight before its first shot: the meeting it holds the
// tug in takes no request, and a handler there draws no number, from the moment it is met.
TEST(long_ebb_hail, a_patrol_that_will_attack_is_a_fight_from_the_meeting_on) {
    SKIP_WITHOUT_LARGE_FILES();
    hail_game game("starspeed_long_ebb_hail_attack_decided");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(game.depart(3, 3));
    ASSERT_TRUE(game.meets());
    auto* const meeting = game.holding();
    ASSERT_NE(meeting, nullptr);
    const auto state = meeting->warning_now();
    ASSERT_TRUE(state);
    ASSERT_GE(state->engage_at, 0) << "the patrol attacks at a frame of the meeting";
    EXPECT_EQ(game.fighting(), nullptr) << "no shot yet";
    EXPECT_TRUE(meeting->holds_a_fight());
    EXPECT_TRUE(game.run.host->requests()->fight_on());
    EXPECT_FALSE(meeting->takes_requests());
    // What is asked meanwhile waits through the fight, and is opened over the cockpit once the
    // fight is won.
    game.run.host->requests()->ask(
        {games::hooks::script_request::kind::screen, "chart", 0, {}, {}, -1, "m", 0});
    ASSERT_TRUE(game.until(1000, [&] { return game.fighting() != nullptr; }));
    auto* const fight = game.fighting();
    EXPECT_TRUE(fight->holds_a_fight());
    game.walk->run_ticks(30);
    EXPECT_TRUE(game.run.host->requests()->openings_waiting()) << "the shooting has begun";
    destroy_fleet(*fight, 3);
    ASSERT_TRUE(game.until(600, [&] { return !game.run.host->requests()->openings_waiting(); }))
        << "on display: " << game.walk->screen_name();
    EXPECT_EQ(game.walk->screen_name(), "chart");
    EXPECT_FALSE(fight->holds_a_fight());
}
