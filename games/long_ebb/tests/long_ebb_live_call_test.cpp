// The Long Ebb's calls over the live cockpit, held where the talk layout asks for them
// (`live_call` of layouts/talk.json). A call placed by the hail key is on
// the view screen while the tug flies on; the key again takes it full screen, where it is answered,
// hung up or paused.
#include "formats/modern/png.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/live_call.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace long_ebb_tests {
namespace {

using games::screens::combat_screen;
using games::screens::live_call;

/// The game with calls over the cockpit, its tug at rest at a system of `species`.
struct call_game {
    explicit call_game(const char* saves, bool calls = true) : game(saves) {
        if (calls)
            return;
        const auto bytes = game.run.files.read("layouts/talk.json");
        auto layout = json::parse(bytes->begin(), bytes->end());
        layout.erase("live_call");
        auto source = std::make_unique<vfs::memory_source>();
        source->add("layouts/talk.json", layout.dump());
        game.run.files.mount("calls", std::move(source));
    }

    ::testing::AssertionResult at_system_of(int species) {
        if (auto ok = game.begin(); !ok)
            return ok;
        for (const auto e : game.run.game->world().view<games::star_system_info>()) {
            const auto& info = game.run.game->world().get<games::star_system_info>(e);
            if (info.species != species || game.drowned(info.index))
                continue;
            game.run.game->world().get<games::location>(game.player()).system = e;
            games::hooks::screen_args args;
            args.system = e;
            auto made = game.run.game->make_named("cockpit", args);
            if (!made)
                return ::testing::AssertionFailure() << "there is no cockpit";
            game.run.session->screens().pop();
            game.run.session->screens().push(std::move(made));
            game.speaker = species;
            // (The arrival is let go by.)
            run(400);
            return cockpit() ? ::testing::AssertionSuccess()
                             : ::testing::AssertionFailure() << "no cockpit on top";
        }
        return ::testing::AssertionFailure() << "no system has that people";
    }

    void run(int ticks) { EXPECT_TRUE(game.walk->run_ticks(static_cast<std::uint64_t>(ticks))); }
    void press_key(const char* code) { EXPECT_TRUE(press(*game.walk, code)); }
    void hold(const char* code) { game.walk->feed(key(code, true)); }
    void let_go(const char* code) { game.walk->feed(key(code, false)); }
    combat_screen* cockpit() {
        return dynamic_cast<combat_screen*>(game.run.session->screens().top());
    }
    live_call* call() { return cockpit() ? cockpit()->call() : nullptr; }
    live_call::state where() { return call() ? call()->where() : live_call::state::ended; }
    bool until(live_call::state wanted, int most = 6000) {
        for (int i = 0; i < most && where() != wanted; ++i)
            run(1);
        return where() == wanted;
    }
    /// Places a call and takes it to full screen.
    bool full_screen() {
        press_key("key:o");
        run(60);
        press_key("key:o");
        run(60);
        return where() == live_call::state::full;
    }
    int talks_open() const { return game.run.game->talks_open(); }

    play game;
};

constexpr int vellid = 2;

TEST(long_ebb_live_call, without_the_layouts_key_the_hail_opens_the_talk_in_the_cockpits_place) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_off", false);
    ASSERT_TRUE(g.at_system_of(vellid));
    g.press_key("key:o");
    g.run(10);
    EXPECT_EQ(g.cockpit(), nullptr);
    EXPECT_EQ(g.game.walk->screen_name(), "talk");
}

TEST(long_ebb_live_call, a_call_never_answered_leaves_the_flight_as_it_would_have_been) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game with("starspeed_long_ebb_call_same_a"), without("starspeed_long_ebb_call_same_b");
    ASSERT_TRUE(with.at_system_of(vellid));
    ASSERT_TRUE(without.at_system_of(vellid));
    ASSERT_EQ(with.cockpit()->sim().hash(), without.cockpit()->sim().hash());
    with.press_key("key:o");
    without.run(2);
    ASSERT_NE(with.call(), nullptr);
    with.hold("key:left");
    without.hold("key:left");
    for (int tick = 0; tick < 1500; ++tick) {
        with.run(1);
        without.run(1);
        ASSERT_NE(with.cockpit(), nullptr);
        ASSERT_EQ(with.cockpit()->sim().hash(), without.cockpit()->sim().hash()) << tick;
    }
    EXPECT_EQ(with.where(), live_call::state::waiting) << "a caller waits";
}

TEST(long_ebb_live_call, a_call_is_answered_at_full_screen_and_leaves_the_same_cockpit) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_through");
    ASSERT_TRUE(g.at_system_of(vellid));
    auto* const cockpit = g.cockpit();
    g.press_key("key:o");
    ASSERT_NE(g.call(), nullptr);
    EXPECT_EQ(g.talks_open(), 1);
    EXPECT_TRUE(cockpit->captures_mouse());
    ASSERT_TRUE(g.until(live_call::state::speaking));
    ASSERT_TRUE(g.until(live_call::state::waiting));
    g.press_key("key:o");
    ASSERT_TRUE(g.until(live_call::state::full));
    EXPECT_FALSE(cockpit->captures_mouse());
    for (int step = 0; step < 40 && g.call() && g.call()->talking(); ++step) {
        const auto offers = g.call()->talk()->offers();
        g.call()->talk()->pick(offers.empty() ? 0 : offers.size() - 1);
        g.run(12);
    }
    g.run(120); // (the picture goes away)
    EXPECT_EQ(g.call(), nullptr) << "the talk has ended";
    EXPECT_EQ(g.cockpit(), cockpit) << "and the cockpit is the one the call was held in";
    EXPECT_EQ(g.talks_open(), 0);
}

TEST(long_ebb_live_call, at_full_screen_the_tug_is_given_no_order) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game held("starspeed_long_ebb_call_full_a"), idle("starspeed_long_ebb_call_full_b");
    ASSERT_TRUE(held.at_system_of(vellid));
    ASSERT_TRUE(idle.at_system_of(vellid));
    ASSERT_TRUE(held.full_screen());
    ASSERT_TRUE(idle.full_screen());
    held.hold("key:left");
    held.hold("key:s");
    held.run(200);
    idle.run(200);
    EXPECT_EQ(held.where(), live_call::state::full);
    EXPECT_EQ(held.cockpit()->sim().hash(), idle.cockpit()->sim().hash());
}

TEST(long_ebb_live_call, escape_tapped_does_nothing_and_held_hangs_up) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_escape");
    ASSERT_TRUE(g.at_system_of(vellid));
    auto* const cockpit = g.cockpit();
    ASSERT_TRUE(g.full_screen());
    g.press_key("key:escape");
    g.run(60);
    EXPECT_EQ(g.cockpit(), cockpit) << "no pause";
    EXPECT_EQ(g.where(), live_call::state::full);
    g.press_key("mouse:right");
    g.run(60);
    EXPECT_EQ(g.where(), live_call::state::full);
    g.hold("key:escape");
    g.run(20);
    EXPECT_EQ(g.where(), live_call::state::full);
    g.run(20);
    EXPECT_EQ(g.where(), live_call::state::closing) << "the picture goes back to the view screen";
    g.run(100);
    EXPECT_EQ(g.call(), nullptr);
    EXPECT_EQ(g.cockpit(), cockpit) << "the key still held does not open the pause";
    EXPECT_EQ(g.talks_open(), 0);
    g.run(100);
    EXPECT_EQ(g.cockpit(), cockpit);
}

TEST(long_ebb_live_call, escape_on_the_view_screen_pauses_as_ever) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_escape_overlay");
    ASSERT_TRUE(g.at_system_of(vellid));
    g.press_key("key:o");
    g.run(50);
    const int page = g.call()->page();
    g.press_key("key:escape");
    ASSERT_EQ(g.cockpit(), nullptr) << "the pause is over the cockpit";
    g.run(600);
    g.press_key("key:escape");
    g.run(2);
    ASSERT_NE(g.call(), nullptr);
    EXPECT_EQ(g.call()->page(), page) << "the call stood still";
}

TEST(long_ebb_live_call, q_hangs_up_only_on_a_fresh_press_at_full_screen) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_q");
    ASSERT_TRUE(g.at_system_of(vellid));
    g.hold("key:q"); // (the tug rolls)
    g.press_key("key:o");
    g.run(60);
    g.press_key("key:o");
    g.run(100);
    ASSERT_EQ(g.where(), live_call::state::full) << "Q held through the opening does not hang up";
    g.let_go("key:q");
    g.run(5);
    ASSERT_EQ(g.where(), live_call::state::full);
    g.press_key("key:q");
    g.run(2);
    EXPECT_EQ(g.where(), live_call::state::closing);
    g.run(120);
    EXPECT_EQ(g.call(), nullptr);
}

TEST(long_ebb_live_call, alt_q_does_not_hang_up_and_p_pauses) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_p");
    ASSERT_TRUE(g.at_system_of(vellid));
    ASSERT_TRUE(g.full_screen());
    g.hold("key:left_alt");
    g.press_key("key:q");
    g.let_go("key:left_alt");
    g.run(2);
    if (!g.cockpit()) { // (the program asks whether to leave: it is told no)
        g.press_key("key:n");
        g.run(2);
    }
    ASSERT_EQ(g.where(), live_call::state::full);
    g.press_key("key:p");
    ASSERT_EQ(g.cockpit(), nullptr) << "the pause";
    g.run(300);
    g.press_key("key:escape");
    g.run(2);
    EXPECT_EQ(g.where(), live_call::state::full) << "the same talk, at the same size";
}

TEST(long_ebb_live_call, a_key_while_it_grows_ends_the_growing_and_nothing_more) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const char* code : {"key:o", "key:escape", "key:q", "key:p", "key:return"}) {
        SCOPED_TRACE(code);
        call_game g("starspeed_long_ebb_call_grow");
        ASSERT_TRUE(g.at_system_of(vellid));
        g.press_key("key:o");
        g.run(60);
        g.press_key("key:o");
        ASSERT_EQ(g.where(), live_call::state::growing);
        g.press_key(code);
        g.run(80);
        EXPECT_EQ(g.where(), live_call::state::full);
    }
}

TEST(long_ebb_live_call, what_is_done_to_the_ship_while_a_talk_acts_is_kept_both_ways) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_ship");
    ASSERT_TRUE(g.at_system_of(vellid));
    ASSERT_TRUE(g.full_screen());
    const auto spares = [](const games::combat::ship_model& ship) {
        return ship.declared()->spares;
    };
    auto view = g.game.view();
    // (A choice hands the cockpit's ship to the campaign, as it is.)
    const auto at_call = spares(g.cockpit()->ship_model());
    g.call()->talk()->pick(0);
    g.run(12);
    ASSERT_NE(g.call(), nullptr);
    EXPECT_EQ(spares(view.player_model()), at_call);
    EXPECT_EQ(spares(g.cockpit()->ship_model()), at_call);
}

/// Saves through the Pause menu on top as `name`: the line "Save game", then the name typed.
::testing::AssertionResult save_from_pause(call_game& g, const std::string& name) {
    auto* const menu =
        dynamic_cast<games::screens::cockpit_menu_screen*>(g.game.run.session->screens().top());
    if (!menu)
        return ::testing::AssertionFailure() << "no menu: " << g.game.walk->screen_name();
    for (std::size_t step = 0; step < 12 && menu->items()[menu->selected()].label != "Save game";
         ++step)
        g.press_key("key:down");
    g.press_key("key:return");
    g.run(6);
    if (g.game.walk->screen_name() != "file_dialog")
        return ::testing::AssertionFailure() << "no dialog: " << g.game.walk->screen_name();
    for (const char c : name)
        g.press_key(("key:" + std::string(1, c)).c_str());
    g.press_key("key:return");
    g.run(8);
    return ::testing::AssertionSuccess();
}

TEST(long_ebb_live_call, a_call_is_saved_at_its_speech_and_size) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const bool full : {false, true}) {
        SCOPED_TRACE(full ? "full screen" : "view screen");
        call_game g(full ? "starspeed_long_ebb_call_save_full" : "starspeed_long_ebb_call_save");
        ASSERT_TRUE(g.at_system_of(vellid));
        if (full) {
            ASSERT_TRUE(g.full_screen());
        } else {
            g.press_key("key:o");
            g.run(60);
        }
        const auto state = g.call()->talk()->runner().current()->id;
        const auto standing = g.game.var("species.2.standing");
        g.press_key(full ? "key:p" : "key:escape");
        g.run(6);
        const std::string name = full ? "callfull" : "callview";
        ASSERT_TRUE(save_from_pause(g, name));
        auto loaded = g.game.run.game->load_from(g.game.run.game->save_file_named(name));
        ASSERT_TRUE(loaded.has_value());
        g.game.run.session->screens().pop();
        g.game.run.session->screens().push(std::move(*loaded));
        g.run(20);
        ASSERT_NE(g.call(), nullptr);
        EXPECT_EQ(g.where() == live_call::state::full, full);
        EXPECT_EQ(g.call()->talk()->runner().current()->id, state);
        EXPECT_EQ(g.game.var("species.2.standing"), standing);
        EXPECT_EQ(g.talks_open(), 1);
    }
}

/// Writes the picture as `name`.png into the folder EBB_SHOTS names.
void keep(call_game& g, const std::string& name) {
    const auto png = formats::encode_png(g.game.walk->picture());
    ASSERT_TRUE(png.has_value());
    std::ofstream out(std::filesystem::path(std::getenv("EBB_SHOTS")) / (name + ".png"),
                      std::ios::binary);
    out.write(reinterpret_cast<const char*>(png->data()),
              static_cast<std::streamsize>(png->size()));
}

void keep_if_asked(call_game& g, const std::string& name) {
    if (std::getenv("EBB_SHOTS"))
        keep(g, name);
}

constexpr int warden = 5;

/// What hangs a call up at full screen: Q, let go of again.
void hang_up(call_game& g) {
    ASSERT_TRUE(g.full_screen());
    g.press_key("key:q");
    g.run(150);
    ASSERT_EQ(g.call(), nullptr);
}

TEST(long_ebb_live_call, a_caller_left_waiting_drops_the_call_and_says_so_next_time) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_drop");
    ASSERT_TRUE(g.at_system_of(vellid));
    const auto standing = g.game.var("species.2.standing");
    g.press_key("key:o");
    ASSERT_TRUE(g.until(live_call::state::waiting));
    g.run(40);
    keep_if_asked(g, "drop_1_waiting");
    g.run(1960);
    EXPECT_EQ(g.where(), live_call::state::waiting);
    g.run(250);
    ASSERT_EQ(g.call(), nullptr) << "thirty seconds, and the caller drops it";
    g.run(20);
    keep_if_asked(g, "drop_2_dropped");
    EXPECT_EQ(g.game.var("mod.long-ebb.cut_vellid"), 1);
    EXPECT_EQ(g.game.var("species.2.standing"), standing) << "it costs nothing";
    g.press_key("key:o");
    ASSERT_NE(g.call(), nullptr);
    EXPECT_EQ(g.call()->talk()->runner().current()->id, "cut_off");
    g.run(150);
    keep_if_asked(g, "drop_3_next_greeting");
    EXPECT_EQ(g.game.var("mod.long-ebb.cut_vellid"), 0) << "it is said once";
}

TEST(long_ebb_live_call, hanging_up_is_noticed) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_cut");
    ASSERT_TRUE(g.at_system_of(vellid));
    hang_up(g);
    EXPECT_EQ(g.game.var("mod.long-ebb.cut_vellid"), 1);
}

/// The cockpit of the system the tug is at, put on top.
::testing::AssertionResult cockpit_here(call_game& g) {
    games::hooks::screen_args args;
    args.system = g.game.run.game->world().get<games::location>(g.game.player()).system;
    auto made = g.game.run.game->make_named("cockpit", args);
    if (!made)
        return ::testing::AssertionFailure() << "there is no cockpit";
    while (!g.game.run.session->screens().empty())
        g.game.run.session->screens().pop();
    g.game.run.session->screens().push(std::move(made));
    g.run(400);
    return g.cockpit() ? ::testing::AssertionSuccess()
                       : ::testing::AssertionFailure() << "no cockpit on top";
}

TEST(long_ebb_live_call, the_warden_calls_as_a_loan_comes_home) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_hail");
    ASSERT_TRUE(g.game.begin());
    g.game.view().cargo().add(g.game.item("tide_chart"), 1);
    ASSERT_TRUE(g.game.fly_to(1));
    ASSERT_TRUE(g.game.fly_to(0));
    EXPECT_EQ(g.game.var("mod.long-ebb.hails"), 1);
    EXPECT_EQ(g.game.var("mod.long-ebb.hail"), 1);
    ASSERT_EQ(g.game.run.game->offered_call(), warden);
    ASSERT_TRUE(cockpit_here(g));
    keep_if_asked(g, "warden_1_ringing");
    g.press_key("key:o");
    ASSERT_NE(g.call(), nullptr);
    EXPECT_EQ(g.call()->species(), warden);
    EXPECT_EQ(g.call()->talk()->runner().current()->id, "hail_first");
    EXPECT_EQ(g.game.var("mod.long-ebb.hail"), 0);
    EXPECT_FALSE(g.game.run.game->offered_call());
    g.run(150);
    keep_if_asked(g, "warden_2_speaking");
    // (The same loan brought home again is not called about.)
    g.game.run.session->screens().pop();
    ASSERT_TRUE(g.game.fly_to(1));
    ASSERT_TRUE(g.game.fly_to(0));
    EXPECT_EQ(g.game.var("mod.long-ebb.hails"), 1);
    EXPECT_FALSE(g.game.run.game->offered_call());
}

TEST(long_ebb_live_call, with_all_three_aboard_the_warden_offers_the_bridge) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_third");
    ASSERT_TRUE(g.game.begin());
    for (const char* const loan : {"tide_chart", "keel_weld", "wake_line"})
        g.game.view().cargo().add(g.game.item(loan), 1);
    ASSERT_TRUE(g.game.fly_to(1));
    ASSERT_TRUE(g.game.fly_to(0));
    ASSERT_TRUE(cockpit_here(g));
    ASSERT_TRUE(g.full_screen());
    ASSERT_EQ(g.call()->talk()->runner().current()->id, "hail_aboard");
    g.run(30);
    keep_if_asked(g, "warden_3_come_aboard");
    ASSERT_TRUE(g.game.say("I'll come aboard."));
    for (int tick = 0; tick < 600 && g.game.walk->screen_name() != "room.bridge"; ++tick)
        g.run(1);
    EXPECT_EQ(g.game.walk->screen_name(), "room.bridge") << "the bridge opens as the call ends";
    EXPECT_EQ(g.game.var("mod.long-ebb.cut_warden"), 0);
}

TEST(long_ebb_live_call, the_bridge_is_not_opened_for_a_tug_that_has_left_harbour) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_third_away");
    ASSERT_TRUE(g.game.begin());
    for (const char* const loan : {"tide_chart", "keel_weld", "wake_line"})
        g.game.view().cargo().add(g.game.item(loan), 1);
    ASSERT_TRUE(g.game.fly_to(1));
    ASSERT_TRUE(g.game.fly_to(0));
    ASSERT_TRUE(cockpit_here(g));
    ASSERT_TRUE(g.full_screen());
    ASSERT_EQ(g.call()->talk()->runner().current()->id, "hail_aboard");
    auto& world = g.game.run.game->world();
    auto& at = world.get<games::location>(g.game.player()).system;
    const auto harbour = at;
    for (const auto e : world.view<games::star_system_info>())
        if (world.get<games::star_system_info>(e).index == 1)
            at = e;
    ASSERT_NE(at, harbour);
    ASSERT_TRUE(g.game.say("I'll come aboard."));
    g.run(300);
    EXPECT_EQ(g.call(), nullptr) << "the call has ended";
    world.get<games::location>(g.game.player()).system = harbour;
    g.run(300);
    EXPECT_EQ(g.game.walk->screen_name(), "cockpit") << "nothing was left waiting";
}

TEST(long_ebb_live_call, a_call_ringing_rings_out_and_a_story_call_tries_again) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game with("starspeed_long_ebb_call_ring_a"), without("starspeed_long_ebb_call_ring_b");
    ASSERT_TRUE(with.at_system_of(vellid));
    ASSERT_TRUE(without.at_system_of(vellid));
    std::string why;
    ASSERT_TRUE(with.game.run.game->offer_call(vellid, {false, -1, 100, 200}, why)) << why;
    EXPECT_FALSE(with.game.run.game->offer_call(vellid, {}, why)) << "one at a time";
    for (int tick = 0; tick < 300; ++tick) {
        with.run(1);
        without.run(1);
        ASSERT_EQ(with.cockpit()->sim().hash(), without.cockpit()->sim().hash()) << tick;
    }
    EXPECT_FALSE(with.game.run.game->offered_call()) << "rung out";
    ASSERT_TRUE(with.game.run.game->offer_call(vellid, {true, -1, 100, 200}, why)) << why;
    with.run(150);
    EXPECT_EQ(with.game.run.game->offered_call(), vellid) << "a story call is kept";
    with.run(200);
    with.press_key("key:o");
    ASSERT_NE(with.call(), nullptr) << "it rings again";
    EXPECT_FALSE(with.game.run.game->offered_call());
}

TEST(long_ebb_live_call, an_offered_call_is_kept_with_the_saved_game) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_offer_save");
    ASSERT_TRUE(g.at_system_of(vellid));
    std::string why;
    ASSERT_TRUE(g.game.run.game->offer_call(vellid, {}, why)) << why;
    g.run(10);
    g.press_key("key:escape");
    g.run(6);
    ASSERT_TRUE(save_from_pause(g, "callrung"));
    g.game.run.game->cancel_call();
    auto loaded = g.game.run.game->load_from(g.game.run.game->save_file_named("callrung"));
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(g.game.run.game->offered_call(), vellid);
}

TEST(long_ebb_live_call, a_call_goes_on_through_a_fight_with_trade_closed) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_fight");
    ASSERT_TRUE(g.at_system_of(vellid));
    // (A cockpit as an arrival makes it, whose fleet may fight.)
    games::hooks::screen_args args;
    args.system = g.game.run.game->world().get<games::location>(g.game.player()).system;
    args.numbers["approach"] = 1;
    g.game.run.session->screens().pop();
    g.game.run.session->screens().push(g.game.run.game->make_named("cockpit", args));
    g.run(60);
    auto* const cockpit = g.cockpit();
    ASSERT_NE(cockpit, nullptr);
    g.press_key("key:o");
    g.run(100);
    ASSERT_NE(g.call(), nullptr);
    // (The shooting begins while the captain talks.)
    wide_world_of(*cockpit).phase = 2;
    g.run(20);
    ASSERT_TRUE(cockpit->holds_a_fight());
    ASSERT_NE(g.call(), nullptr) << "the fight does not cut it";
    keep_if_asked(g, "fight_1_view_screen");
    g.press_key("key:o");
    g.run(60);
    ASSERT_EQ(g.where(), live_call::state::full);
    keep_if_asked(g, "fight_2_full");
    bool trade_seen = false;
    for (int step = 0; step < 8 && !trade_seen && g.call() && g.call()->talk(); ++step) {
        const auto offers = g.call()->talk()->offers();
        for (std::size_t k = 0; k < offers.size(); ++k)
            if (offers[k] == "Trade") {
                trade_seen = true;
                EXPECT_EQ(g.call()->talk()->offer_closed(k), "not in a fight");
                g.run(2);
                keep_if_asked(g, "fight_3_trade_closed");
            }
        if (!trade_seen) {
            g.call()->talk()->pick(offers.empty() ? 0 : offers.size() - 1);
            g.run(12);
        }
    }
    EXPECT_TRUE(trade_seen);
}

TEST(long_ebb_live_call, the_tug_holds_still_for_a_trade_and_takes_what_it_changed) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_trade");
    ASSERT_TRUE(g.at_system_of(vellid));
    auto* const cockpit = g.cockpit();
    ASSERT_TRUE(g.full_screen());
    ASSERT_TRUE(g.game.say("Go on"));
    ASSERT_GT(cockpit->store_missiles(), 0);
    ASSERT_TRUE(g.game.say("Trade"));
    ASSERT_EQ(g.game.walk->screen_name(), "trade");
    // (What the trade page lowers is lowered in the cockpit too.)
    for (const auto e : g.game.run.game->world().view<games::trade::ship_cargo>())
        g.game.run.game->world().get<games::trade::ship_cargo>(e).missiles = 0;
    g.run(300);
    g.press_key("key:escape");
    g.run(2);
    ASSERT_EQ(g.cockpit(), cockpit);
    EXPECT_EQ(g.where(), live_call::state::full);
    EXPECT_EQ(cockpit->store_missiles(), 0);
}

TEST(long_ebb_live_call, the_engine_room_of_a_calls_trade_has_what_was_bought_and_the_cockpit_too) {
    SKIP_WITHOUT_LARGE_FILES();
    call_game g("starspeed_long_ebb_call_trade_room");
    ASSERT_TRUE(g.at_system_of(vellid));
    auto* const cockpit = g.cockpit();
    ASSERT_TRUE(g.full_screen());
    ASSERT_TRUE(g.game.say("Go on"));
    ASSERT_TRUE(g.game.say("Trade"));
    ASSERT_EQ(g.game.walk->screen_name(), "trade");
    const int coil = g.game.run.host->data().items->find("spin_coil");
    const auto loose = [&] {
        return cockpit->ship_model().declared()->spares[static_cast<std::size_t>(coil)];
    };
    const int before = loose();
    // (The ship is the game's own while the page is up: a coil in its hold is as one bought.)
    for (const auto e : g.game.run.game->world().view<games::trade::ship_cargo>())
        g.game.run.game->world().get<games::trade::ship_cargo>(e).goods.add(coil, 1);
    const auto click = [&](const json& box) {
        g.game.walk->feed({input::input_event::kind::pointer,
                           {},
                           false,
                           (box[0].get<int>() + box[2].get<int>()) / 2,
                           (box[1].get<int>() + box[3].get<int>()) / 2});
        g.run(2);
        g.press_key("mouse:left");
        g.run(3);
    };
    const auto read = [&](const char* file) {
        const auto bytes = g.game.run.files.read(file);
        return json::parse(bytes->begin(), bytes->end());
    };
    click(read("layouts/trade.json").at("page").at("buttons")[2].at("area"));
    ASSERT_EQ(g.game.walk->screen_name(), "engine_room");
    click(read("layouts/engine_room.json").at("picks")[0][0].at("area")); // (a coil taken out)
    g.press_key("key:escape");
    g.run(3);
    ASSERT_EQ(g.game.walk->screen_name(), "trade");
    g.press_key("key:escape");
    g.run(2);
    ASSERT_EQ(g.cockpit(), cockpit);
    EXPECT_EQ(loose(), before + 2) << "the coil bought and the one taken out";
}

} // namespace
} // namespace long_ebb_tests
