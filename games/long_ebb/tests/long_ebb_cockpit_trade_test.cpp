// Deals made while the tug's cockpit waits under the trade page: by a call held in it, in a room
// the pilot entered from it (docked, or by the hoist), and on a page or in a talk a script opened
// over it. What is bought is in the ship flown, what is sold is gone from it, and both are so still
// once the cockpit has given its ship back. What a talk in such a room gives is kept as well.
#include "games/common/screens/live_call.h"
#include "games/long_ebb/tests/long_ebb_play.h"

namespace long_ebb_tests {
namespace {

using games::screens::combat_screen;

constexpr int vellid = 2, warden = 5;

/// A game in a cockpit of its own, whose rooms may be given a line of script more.
struct over_a_cockpit {
    explicit over_a_cockpit(const char* saves) : game(saves) {}

    /// `text` stands after the first line that begins with `after` in scripts/boarding.lua.
    void add_to_the_rooms(const std::string& after, const std::string& text) {
        auto script = text_of("scripts/boarding.lua");
        const auto at = script.find(after);
        ASSERT_NE(at, std::string::npos);
        script.insert(script.find('\n', at) + 1, text);
        game.run.other_scripts["scripts/boarding.lua"] = script;
    }
    ::testing::AssertionResult begin() {
        if (auto ok = game.run.start(); !ok)
            return ok;
        game.run.preferences->change([](settings::settings& s) { s.video.cinematic_auto = false; });
        game.walk = std::make_unique<games::headless_run>(*game.run.session);
        if (!through_the_title(*game.walk) || !new_game(*game.walk) ||
            !leave_the_talk(*game.walk, *game.run.session))
            return ::testing::AssertionFailure() << "no new game: " << shown();
        game.walk->run_ticks(10);
        cockpit = dynamic_cast<combat_screen*>(game.run.session->screens().top());
        return cockpit ? ::testing::AssertionSuccess()
                       : ::testing::AssertionFailure() << "on top: " << shown();
    }
    /// What a script asked for, opened over what is on top.
    ::testing::AssertionResult asked(const games::hooks::script_request& request) {
        std::string why;
        auto made = game.run.game->make_requested(request, why);
        if (!made)
            return ::testing::AssertionFailure() << "it does not open: " << why;
        game.run.session->screens().push(std::move(made));
        game.walk->run_ticks(30);
        return ::testing::AssertionSuccess();
    }
    std::string shown() { return game.walk->screen_name(); }
    bool until(const std::string& name, int most = 3000) {
        for (int t = 0; t < most && shown() != name; ++t)
            game.walk->run_ticks(1);
        return shown() == name;
    }
    void button(std::size_t number) {
        const auto area = json_of("layouts/trade.json").at("page").at("buttons")[number].at("area");
        game.walk->feed({input::input_event::kind::pointer,
                         {},
                         false,
                         (area[0].get<int>() + area[2].get<int>()) / 2,
                         (area[1].get<int>() + area[3].get<int>()) / 2});
        game.walk->run_ticks(1);
        press(*game.walk, "mouse:left");
        game.walk->run_ticks(2);
    }
    /// How many of a part are loose in the ship the cockpit flies.
    int aboard(const char* id) const {
        return cockpit->ship_model().declared()->spares[static_cast<std::size_t>(game.item(id))];
    }
    /// The deal of these tests on the page that is up: `sold` for `bought`, by clicks.
    void deal() {
        ASSERT_EQ(shown(), "trade");
        auto* const page =
            dynamic_cast<games::screens::original_trade_screen*>(game.run.session->screens().top());
        ASSERT_NE(page, nullptr);
        const auto layout = json_of("layouts/trade.json");
        had_bought = aboard(bought);
        had_sold = aboard(sold);
        ASSERT_EQ(game.held(bought), had_bought);
        ASSERT_GE(had_sold, 1);
        ASSERT_TRUE(put_by_click(*game.walk, *page, layout, false, game.item(sold)));
        ASSERT_TRUE(put_by_click(*game.walk, *page, layout, true, game.item(bought)));
        button(0);
        ASSERT_EQ(game.held(bought), had_bought + 1) << "the deal was not made";
        ASSERT_EQ(game.held(sold), had_sold - 1);
    }
    /// Whether the deal still holds, in the hold and in the ship flown.
    void dealt() {
        EXPECT_EQ(game.held(bought), had_bought + 1) << "what was bought";
        EXPECT_EQ(game.held(sold), had_sold - 1) << "what was sold";
        EXPECT_EQ(aboard(bought), had_bought + 1) << "what was bought, in the cockpit";
        EXPECT_EQ(aboard(sold), had_sold - 1) << "what was sold, in the cockpit";
    }
    /// The page goes, and the engine room is opened from the cockpit and left, and the cockpit
    /// gives its ship back: each of them writes the cockpit's ship over the game's.
    void back_in_the_cockpit() {
        for (int k = 0; k < 4 && shown() != "cockpit"; ++k) {
            press(*game.walk, "key:escape");
            game.walk->run_ticks(10);
        }
        ASSERT_EQ(game.run.session->screens().top(), cockpit) << shown();
        game.walk->run_ticks(30);
        dealt();
        auto room = cockpit->engine_room();
        ASSERT_NE(room, nullptr);
        game.run.session->screens().push(std::move(room));
        game.walk->run_ticks(5);
        press(*game.walk, "key:escape");
        game.walk->run_ticks(5);
        ASSERT_EQ(shown(), "cockpit");
        dealt();
        cockpit->give_way();
        dealt();
    }

    static constexpr const char* sold = "seed_case";
    static constexpr const char* bought = "scoop_pod";
    play game;
    combat_screen* cockpit = nullptr;
    int had_bought = 0, had_sold = 0;
};

const char* const trades = "  r.trade({ species = 2 })\n";

TEST(long_ebb_cockpit_trade, a_deal_of_a_call_is_the_cockpits) {
    SKIP_WITHOUT_LARGE_FILES();
    over_a_cockpit g("starspeed_long_ebb_deal_call");
    ASSERT_TRUE(g.begin());
    for (const auto e : g.game.run.game->world().view<games::star_system_info>()) {
        const auto& info = g.game.run.game->world().get<games::star_system_info>(e);
        if (info.species == vellid && !g.game.drowned(info.index)) {
            g.game.run.game->world().get<games::location>(g.game.player()).system = e;
            games::hooks::screen_args args;
            args.system = e;
            g.game.run.session->screens().pop();
            g.game.run.session->screens().push(g.game.run.game->make_named("cockpit", args));
            break;
        }
    }
    g.game.walk->run_ticks(400);
    g.cockpit = dynamic_cast<combat_screen*>(g.game.run.session->screens().top());
    ASSERT_NE(g.cockpit, nullptr);
    g.game.speaker = vellid;
    for (int k = 0; k < 2; ++k) {
        press(*g.game.walk, "key:o");
        g.game.walk->run_ticks(60);
    }
    ASSERT_TRUE(g.cockpit->call_full());
    ASSERT_TRUE(g.game.say("Go on"));
    ASSERT_TRUE(g.game.say("Trade"));
    ASSERT_NO_FATAL_FAILURE(g.deal());
    press(*g.game.walk, "key:escape");
    g.game.walk->run_ticks(5);
    ASSERT_EQ(g.shown(), "cockpit");
    g.dealt();
    g.cockpit->give_way();
    g.dealt();
}

TEST(long_ebb_cockpit_trade, a_deal_on_a_page_a_script_opened_is_the_cockpits) {
    SKIP_WITHOUT_LARGE_FILES();
    over_a_cockpit g("starspeed_long_ebb_deal_script");
    ASSERT_TRUE(g.begin());
    games::hooks::script_request page;
    page.name = "trade";
    page.numbers["species"] = vellid;
    ASSERT_TRUE(g.asked(page));
    ASSERT_NO_FATAL_FAILURE(g.deal());
    g.dealt();
    // (The page's engine room is that of the ship flown, with what the deal left.)
    g.button(2);
    ASSERT_EQ(g.shown(), "engine_room");
    press(*g.game.walk, "key:escape");
    g.game.walk->run_ticks(5);
    ASSERT_EQ(g.shown(), "trade");
    g.dealt();
    ASSERT_NO_FATAL_FAILURE(g.back_in_the_cockpit());
}

TEST(long_ebb_cockpit_trade, a_deal_in_a_talk_a_script_opened_is_the_cockpits) {
    SKIP_WITHOUT_LARGE_FILES();
    over_a_cockpit g("starspeed_long_ebb_deal_talk");
    ASSERT_TRUE(g.begin());
    games::hooks::script_request talk;
    talk.what = games::hooks::script_request::kind::talk;
    talk.species = vellid;
    ASSERT_TRUE(g.asked(talk));
    g.game.speaker = vellid;
    ASSERT_TRUE(g.game.say("Go on"));
    ASSERT_TRUE(g.game.say("Trade"));
    ASSERT_NO_FATAL_FAILURE(g.deal());
    press(*g.game.walk, "key:escape");
    g.game.walk->run_ticks(5);
    ASSERT_NE(g.game.talk(), nullptr) << g.shown();
    ASSERT_TRUE(g.game.say("Leave"));
    ASSERT_NO_FATAL_FAILURE(g.back_in_the_cockpit());
}

TEST(long_ebb_cockpit_trade, a_deal_in_a_room_entered_from_the_docked_ship_is_the_cockpits) {
    SKIP_WITHOUT_LARGE_FILES();
    over_a_cockpit g("starspeed_long_ebb_deal_docked");
    g.add_to_the_rooms("ss.room(name, { skip", trades);
    ASSERT_TRUE(g.begin());
    ASSERT_TRUE(g.cockpit->docked_at());
    press(*g.game.walk, "key:b");
    ASSERT_TRUE(g.until("trade")) << g.shown();
    ASSERT_NO_FATAL_FAILURE(g.deal());
    press(*g.game.walk, "key:escape");
    ASSERT_TRUE(g.until("room.tug_bridge"));
    while (g.shown() != "cockpit")
        g.game.run.session->screens().pop();
    ASSERT_NO_FATAL_FAILURE(g.back_in_the_cockpit());
}

TEST(long_ebb_cockpit_trade, a_deal_in_a_room_entered_by_the_hoist_is_the_cockpits) {
    SKIP_WITHOUT_LARGE_FILES();
    over_a_cockpit g("starspeed_long_ebb_deal_hoist");
    g.add_to_the_rooms("ss.room(\"tug_cockpit\"", trades);
    ASSERT_TRUE(g.begin());
    press(*g.game.walk, "key:y");
    ASSERT_TRUE(g.until("trade")) << g.shown();
    ASSERT_NO_FATAL_FAILURE(g.deal());
    press(*g.game.walk, "key:escape");
    ASSERT_TRUE(g.until("room.tug_cockpit"));
    g.game.walk->run_ticks(30);
    ASSERT_NO_FATAL_FAILURE(g.back_in_the_cockpit());
}

TEST(long_ebb_cockpit_trade, parts_the_cockpit_has_spent_are_not_for_sale) {
    SKIP_WITHOUT_LARGE_FILES();
    over_a_cockpit g("starspeed_long_ebb_deal_spent");
    ASSERT_TRUE(g.begin());
    // (As a hit or a launch spends one in flight, which the game hears of as the ship is given.)
    auto* const flown = const_cast<games::combat::declared_ship*>(
        std::as_const(*g.cockpit).ship_model().declared());
    const auto seeds = static_cast<std::size_t>(g.game.item(over_a_cockpit::sold));
    ASSERT_GT(flown->spares[seeds], 0);
    flown->spares[seeds] = 0;
    games::hooks::script_request page;
    page.name = "trade";
    page.numbers["species"] = vellid;
    ASSERT_TRUE(g.asked(page));
    EXPECT_EQ(g.game.held(over_a_cockpit::sold), 0);
}

TEST(long_ebb_cockpit_trade, what_the_warden_gives_on_the_bridge_is_the_cockpits) {
    SKIP_WITHOUT_LARGE_FILES();
    over_a_cockpit g("starspeed_long_ebb_deal_gift");
    ASSERT_TRUE(g.begin());
    // (The tug's Gunner is lost while it lies at Harbour: the Warden's talk gives it another.)
    auto* const flown = const_cast<games::combat::declared_ship*>(
        std::as_const(*g.cockpit).ship_model().declared());
    flown->spares[static_cast<std::size_t>(g.game.item("gun_mind"))] = 0;
    g.game.run.session->screens().push(g.cockpit->engine_room());
    g.game.walk->run_ticks(5);
    press(*g.game.walk, "key:escape"); // (what leaves the room is the game's ship too)
    ASSERT_EQ(g.game.held("gun_mind"), 0);
    g.game.vars()["mod.long-ebb.day"] = 3;
    press(*g.game.walk, "key:b");
    ASSERT_EQ(g.shown(), "room.tug_bridge");
    press(*g.game.walk, "key:escape");
    ASSERT_TRUE(g.until("room.bridge"));
    auto* const room = dynamic_cast<games::room::screen*>(g.game.run.session->screens().top());
    for (int t = 0; t < 4000 && !room->waits_for_player(); ++t)
        g.game.walk->run_ticks(1);
    ASSERT_TRUE(room->act_on(room->room().find("warden")));
    for (int t = 0; t < 4000 && !g.game.talk(); ++t)
        g.game.walk->run_ticks(1);
    ASSERT_NE(g.game.talk(), nullptr);
    EXPECT_EQ(g.game.held("gun_mind"), 1);
    EXPECT_EQ(g.aboard("gun_mind"), 1);
    while (g.shown() != "cockpit")
        g.game.run.session->screens().pop();
    g.cockpit->give_way();
    EXPECT_EQ(g.game.held("gun_mind"), 1) << "the gift is kept";
}

} // namespace
} // namespace long_ebb_tests
