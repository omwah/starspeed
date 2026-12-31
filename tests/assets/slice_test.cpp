// Plays the Lightspeed slice end to end on the user's own files, headless:
// title menu -> star chart -> system -> conversation -> save -> load.
// Skipped unless STARSPEED_DATA names a Lightspeed directory. If STARSPEED_SHOTS names a
// directory, a PNG of each screen is written there.
#include "dos16/formats/cat.h"
#include "dos16/formats/cluster.h"
#include "dos16/formats/exe.h"
#include "dos16/formats/packed.h"
#include "dos16/formats/sav.h"
#include "dos16/import/manifest.h"
#include "engine/settings/settings.h"
#include "ext/event_bus.h"
#include "fixtures/game_text.h"
#include "formats/modern/png.h"
#include "formats/original/dialog_bin.h"
#include "formats/original/model.h"
#include "formats/original/pic.h"
#include "game_data.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/ending_screen.h"
#include "games/common/campaign/species.h"
#include "games/common/campaign/subsystem_services.h"
#include "games/common/dialog/shipped_dialogs.h"
#include "games/common/hooks/events.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/script_requests.h"
#include "games/common/preferences.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/session.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/survey/survey.h"
#include "games/common/trade/trade.h"
#include "games/common/ui/quit_prompt.h"
#include "games/common/world/components.h"
#include "games/dos16/combat/combat.h"
#include "games/dos16/combat/dos_fight.h"
#include "games/dos16/screens/opening_screen.h"
#include "games/dos16/space3d/object_renderer.h"
#include "games/dos16/supply/original_content.h"
#include "games/lightspeed/lightspeed_sound.h"
#include "games/originals/events.h"
#include "games/originals/standing.h"
#include "menu_helpers.h"
#include "original_campaign.h"
#include "render/indexed_renderer.h"
#include "render/two_plane_renderer.h"
#include "shipped_species.h"
#include "talk_action_coverage.h"
#include "temp_root.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <set>

using namespace starspeed;
namespace fs = std::filesystem;

namespace {

fs::path lightspeed_dir() { return starspeed::test::find_game_dir("lightspd.exe"); }

void shot(games::session& s, const std::string& name) {
    const auto& frame = s.draw();
    if (const char* dir = std::getenv("STARSPEED_SHOTS")) {
        fs::create_directories(dir);
        // Pictures are drawn with their own palette; present with the renderer's current one.
        if (auto png = formats::encode_png(frame)) {
            std::ofstream out(fs::path(dir) / (name + ".png"), std::ios::binary);
            out.write(reinterpret_cast<const char*>(png->data()),
                      static_cast<std::streamsize>(png->size()));
        }
    }
}

std::string selected_name(games::common::campaign& g, games::ui::screen* top) {
    auto* chart = dynamic_cast<games::screens::starmap_screen*>(top);
    if (!chart)
        return {};
    return g.world().get<games::star_system_info>(chart->selected()).name;
}

} // namespace

namespace {
/// A new game opens in the cockpit with its opening fight; these tests are about the chart after it,
/// so they take the fight's place with the chart (the stack the same as the menu leaves it).
void into_chart(games::session& session, games::common::campaign& game) {
    starspeed::testing::leave_menu(session);
    session.screens().pop();
    session.screens().push(game.make_chart());
}
} // namespace

// The spindrive's rush (the stars streaming past the cockpit) runs before a journey's result shows, and a cockpit
// reached by it takes no orders until the ship has come in.
static void let_the_drive_rush(games::session& session) {
    for (int i = 0; i < 4000; ++i) {
        auto* rush = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        if (!rush || (!rush->driving() && !rush->coming_in()))
            return;
        session.tick();
    }
}

TEST(lightspeed_slice, plays_from_the_title_screen_to_a_saved_conversation) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_slice_test";
    fs::remove_all(save_dir);

    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;

    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    shot(session, "1_title");
    EXPECT_EQ(session.screens().size(), 1u);

    // Loading is not available before anything was saved: the cursor starts on entry 0.
    session.tap("key:return"); // enter the first cluster
    into_chart(session, *game.value());
    ASSERT_EQ(session.screens().size(), 2u);
    shot(session, "2_chart");
    EXPECT_EQ(selected_name(*game.value(), session.screens().top()), "HOME BASE");
    EXPECT_EQ(game.value()->world().view<games::star_system_info>().size(), 19u);

    // Choose the Fel home world with the key that goes on to the next system out (bounded).
    entt::entity target = entt::null;
    for (auto e : game.value()->world().view<games::star_system_info>()) {
        if (game.value()->world().get<games::star_system_info>(e).name == "FEL HOMEWORLD")
            target = e;
    }
    ASSERT_TRUE(target != entt::null);
    auto* chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
    ASSERT_NE(chart, nullptr);
    for (int i = 0; i < 25 && chart->selected() != target; ++i)
        session.tap("key:.");
    ASSERT_TRUE(chart->selected() == target) << "could not reach FEL HOMEWORLD with the next-system key";
    shot(session, "3_chart_fel");

    // (The ship is already there: the journey has its own tests.)
    game.value()->world().get<games::location>(*game.value()->world().view<games::player_tag>().begin()).system = target;
    session.screens().push(game.value()->make_page_here()); // (the original has no page for the chart's current system; it is the probe's)
    ASSERT_EQ(session.screens().size(), 3u);
    shot(session, "4_system");
    session.tap("key:return"); // TALK
    ASSERT_EQ(session.screens().size(), 4u);
    shot(session, "5_dialog");
    auto* talk = dynamic_cast<games::screens::conversation_screen*>(session.screens().top());
    ASSERT_NE(talk, nullptr);
    // A new game starts the Fel at standing 12, their second band: the state that offers
    // information, trade, a treaty talk, leaving and a fight.
    EXPECT_EQ(talk->runner().current()->id, "s2");
    const auto player = *game.value()->world().view<games::player_tag>().begin();
    EXPECT_EQ(game.value()->world().get<games::variables>(player).get("fel_stage"),
              0); // not enough contact to sign

    // (A choice takes effect a few ticks of the original's clock after it is made.)
    auto settle = [&] {
        for (int i = 0; i < 24; ++i)
            session.tick();
    };
    session.tap("key:return"); // INFORMATION: the topic list
    settle();
    EXPECT_EQ(talk->runner().current()->id, "hub_n");
    shot(session, "6_dialog_info");
    session.tap("key:return"); // the first topic
    settle();
    EXPECT_EQ(talk->runner().current()->id, "tn0");
    talk->pick(6); // the last option leaves the topics
    settle();
    EXPECT_EQ(talk->runner().current()->id, "s2"); // back at the menu it came from

    session.tap("key:down");
    session.tap("key:return"); // TRADE: opens the trade table
    settle();
    EXPECT_EQ(session.screens().size(), 5u);
    session.tap("key:escape");
    EXPECT_EQ(session.screens().size(), 4u);
    EXPECT_EQ(talk->runner().current()->id, "s2"); // and returns to the menu

    session.tap("key:down");
    session.tap("key:down"); // (the third choice, a treaty: they do not know us well enough yet)
    session.tap("key:return");
    settle();
    EXPECT_EQ(talk->runner().current()->id, "s5a");
    shot(session, "6_dialog_treaty");
    talk->pick(2); // LEAVE
    settle();
    EXPECT_EQ(session.screens().size(), 3u); // the conversation ended: back on the system page

    // VIEW SHIP: the 3D viewer turns with the arrow keys and steps through the catalog.
    session.tap("key:up"); // the cursor wraps from TALK to LEAVE...
    session.tap("key:up"); // ...to VIEW SHIP...
    session.tap("key:up"); // ...and FLY
    session.tap("key:return");
    auto* flying = dynamic_cast<games::screens::flight_screen*>(session.screens().top());
    EXPECT_NE(flying, nullptr);
    if (flying) {
        session.tap("key:+"); // full throttle
        EXPECT_GT(flying->throttle(), 0);
        const auto heading = flying->attitude().heading;
        session.tap("key:right"); // one step of yaw
        EXPECT_NE(flying->attitude().heading, heading);
        shot(session, "6_flight");
        session.tap("key:escape");
    }
    EXPECT_EQ(session.screens().size(), 3u);
    session.tap("key:down"); // VIEW SHIP
    session.tap("key:return");
    auto* ships = dynamic_cast<games::screens::ship_view_screen*>(session.screens().top());
    EXPECT_NE(ships, nullptr);
    if (ships) {
        session.tick();
        // The player's own ships first, each coming closer out of the distance and turning.
        EXPECT_EQ(ships->species(), 0u);
        const auto first = ships->showing().model;
        const int far = ships->distance();
        for (int i = 0; i < 80; ++i)
            session.tick();
        EXPECT_LT(ships->distance(), far);
        EXPECT_NE(ships->spin(), 0);
        shot(session, "6_ship");
        session.tap("key:return"); // the next
        EXPECT_NE(ships->showing().model, first);
        // Through the first seven species, after the last of which it ends by itself.
        std::set<std::size_t> shown;
        std::map<std::size_t, int>
            lit; // the parts that show, a bit each, by place (first ship seen)
        for (int i = 0; i < 40 && dynamic_cast<games::screens::ship_view_screen*>(session.screens().top()); ++i) {
            shown.insert(ships->species());
            const auto pose = ships->posed();
            int bits = 0;
            for (int bit = 0; bit < 8; ++bit)
                bits |= pose.animation[static_cast<std::size_t>(1 + bit)] << bit;
            lit.try_emplace(ships->species(), bits);
            session.tap("key:return");
        }
        EXPECT_EQ(shown, (std::set<std::size_t>{0, 1, 2, 3, 4, 5, 6}));
        // Which parts are lit is fixed for the first alien, the third and the fifth.
        EXPECT_TRUE(lit[1] == 3 || lit[1] == 0x3F) << lit[1];
        EXPECT_EQ(lit[2], 0xFF);
        EXPECT_EQ(lit[3], 1);
        EXPECT_EQ(lit[5], 0);
    }
    EXPECT_EQ(session.screens().size(), 3u);
    session.tap("key:escape");
    EXPECT_EQ(session.screens().size(), 2u); // the chart

    // Save, then load into a fresh game and session.
    ASSERT_TRUE(game.value()->save_game());
    ASSERT_TRUE(fs::exists(game.value()->save_path()));
    shot(session, "7_saved");

    auto game2 = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game2);
    ASSERT_TRUE(game2.value()->has_save());
    games::session session2(game2.value()->font(), games::ui::default_bindings());
    session2.screens().push(game2.value()->make_plain_title_screen());
    session2.tap("key:down");
    session2.tap("key:down"); // (the line that loads a game)
    session2.tap("key:return");
    ASSERT_EQ(session2.screens().size(), 2u);
    EXPECT_EQ(game2.value()->world().view<games::star_system_info>().size(), 19u);
    const auto p2 = *game2.value()->world().view<games::player_tag>().begin();
    EXPECT_EQ(game2.value()->world().get<games::variables>(p2).get("species.5.standing"), 12);
    shot(session2, "8_loaded");

    // The loaded game goes on in the cockpit. Backing out of the title asks whether to end the game.
    ASSERT_NE(dynamic_cast<games::screens::combat_screen*>(session2.screens().top()), nullptr);
    session2.screens().pop();
    EXPECT_TRUE(session2.tick());
    session2.tap("key:escape");
    session2.tap("key:y");
    session2.tick();
    EXPECT_TRUE(session2.screens().empty());
    fs::remove_all(save_dir);
}

namespace {

/// Steers the chart cursor to a named system with the arrow keys (bounded).
bool go_to(games::session& session, games::common::campaign& game,
           const std::string& name) {
    auto& world = game.world();
    entt::entity target = entt::null;
    for (auto e : world.view<games::star_system_info>()) {
        if (world.get<games::star_system_info>(e).name == name)
            target = e;
    }
    auto* chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
    if (target == entt::null || !chart)
        return false;
    return chart->select(target);
}

// Arriving at a system leaves the ship in its cockpit; the probe (P) reads the system.
// (The page where talk and trade are reached from is opened directly here, a shortcut to the trade
// table; the probe's own way, by the conversation, has its own test.)
void read_by_probe(games::session& session, games::common::campaign& game) {
    if (!dynamic_cast<games::screens::combat_screen*>(session.screens().top()))
        return;
    if (auto page = game.make_page_here()) {
        session.screens().pop();
        session.screens().push(std::move(page));
    }
}

} // namespace

TEST(lightspeed_slice, trades_with_the_broodmasters_and_keeps_the_cargo_across_a_save) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_trade_slice_test";
    fs::remove_all(save_dir);

    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;

    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return"); // enter the first cluster
    into_chart(session, *game.value());
    game.value()->seed_random(1); // (a stream on which the journey meets nobody)
    const auto player = *game.value()->world().view<games::player_tag>().begin();
    const auto& start = game.value()->world().get<games::trade::ship_cargo>(player);
    EXPECT_EQ(start.goods.count(games::trade::currency_item), 15); // the program's starting grid
    EXPECT_EQ(start.fuel, games::trade::full_fuel);

    ASSERT_TRUE(go_to(session, *game.value(), "BROODMASTER HOME"));
    session.tap("key:return"); // the way there, then the probe reads the system
    read_by_probe(session, *game.value());
    ASSERT_EQ(session.screens().size(), 3u);
    session.tap("key:down"); // the cursor starts on TALK: move to TRADE
    session.tap("key:return");
    ASSERT_EQ(session.screens().size(), 4u);
    shot(session, "9_trade");

    auto* table = dynamic_cast<games::screens::original_trade_screen*>(session.screens().top());
    ASSERT_NE(table, nullptr);
    // Ask for the first thing the Broodmasters sell; pay with data casings, one unit at a time.
    session.tap("key:right");
    session.tap("key:return");
    ASSERT_EQ(table->session().requested(games::trade::category::components).size(), 1u);
    const int wanted = table->session().requested(games::trade::category::components)[0];
    const int price = table->session().prices().sells[static_cast<std::size_t>(wanted)];
    ASSERT_GT(price, 0);
    session.tap("key:left");
    int pay = 0;
    for (int i = 0;
         i < price + 3 && !table->session().acceptable(games::trade::category::components);
         ++i, ++pay)
        session.tap("key:return");
    EXPECT_TRUE(table->session().acceptable(games::trade::category::components));
    shot(session, "10_trade_offer");
    session.tap("key:a"); // settle the deal
    shot(session, "11_trade_done");

    const auto& cargo = game.value()->world().get<games::trade::ship_cargo>(player);
    EXPECT_EQ(cargo.goods.count(wanted), 1);
    EXPECT_EQ(cargo.goods.count(games::trade::currency_item), 15 - pay);
    EXPECT_EQ(game.value()->world().get<games::variables>(player).get("trade.deals"), 1);

    // Leave, save, and load into a new game: the cargo is still there.
    session.tap("key:escape");
    session.tap("key:escape");
    ASSERT_TRUE(game.value()->save_game());
    auto game2 = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game2);
    games::session session2(game2.value()->font(), games::ui::default_bindings());
    session2.screens().push(game2.value()->make_plain_title_screen());
    session2.tap("key:down");
    session2.tap("key:down");
    session2.tap("key:return");
    ASSERT_EQ(session2.screens().size(), 2u);
    const auto p2 = *game2.value()->world().view<games::player_tag>().begin();
    const auto& cargo2 = game2.value()->world().get<games::trade::ship_cargo>(p2);
    EXPECT_EQ(cargo2.goods.count(wanted), 1);
    EXPECT_EQ(cargo2.goods.count(games::trade::currency_item), 15 - pay);
    fs::remove_all(save_dir);
}

TEST(lightspeed_conversations, every_node_and_option_the_graphs_use_exists_in_the_dialogue_files) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    const auto species_list = nlohmann::json::parse(games::dialogs::shipped("species"));
    for (const auto& species : species_list) {
        const std::string name = species.at("graph");
        if (!(*src)->exists(species.at("bin").get<std::string>()))
            continue;
        auto conv = games::dialog::parse_conversation(
            nlohmann::json::parse(games::dialogs::shipped(name)));
        ASSERT_TRUE(conv) << name;
        auto bytes = (*src)->read(conv->bin);
        ASSERT_TRUE(bytes) << conv->bin;
        auto bin = formats::parse_dialog_bin(*bytes);
        ASSERT_TRUE(bin) << conv->bin;
        for (const int node : games::dialog::conversation_runner::nodes_used(*conv))
            ASSERT_LT(static_cast<std::size_t>(node), bin->nodes.size())
                << name << " node " << node;
        for (const auto& [id, st] : conv->states) {
            if (st.node < 0 || st.continue_to != "")
                continue;
            // Every option the file offers for a node leads somewhere.
            EXPECT_GE(st.choices.size(), bin->option_count(static_cast<std::size_t>(st.node)))
                << name << " state " << id;
        }
    }
}

// A fight met on a journey, won, leaves the ship in its cockpit: it does not fall back to what is
// under it (once the title menu).
TEST(lightspeed_slice, a_won_journey_fight_stays_in_the_cockpit) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_won_fight_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    (void)game.value()->start_new_game(1);
    session.screens().push(game.value()->make_plain_title_screen());
    auto made = game.value()->make_combat(2, 2);
    auto* fight = dynamic_cast<games::screens::combat_screen*>(made.get());
    ASSERT_NE(fight, nullptr);
    fight->set_stays_after_win(true);
    session.screens().push(std::move(made));
    auto kept = [&] {
        std::map<std::string, std::int64_t> all;
        for (const auto e : game.value()->world().view<games::variables>())
            for (const auto& [name, value] : game.value()->world().get<games::variables>(e).values)
                all[name] = value;
        return all;
    };
    const auto before = kept();
    session.tap("key:+");
    for (int ticks = 0; ticks < 40000 && !fight->won(); ++ticks) {
        const auto& w = fight->sim().dos()->world_ref();
        int best = -1, best_distance = 1 << 30;
        for (int i = 2; i < w.count; ++i) {
            const auto& o = w.objects[static_cast<std::size_t>(i)];
            if (o.state() == 0 || o.category != 5 || o.owner != 2)
                continue;
            const int d = std::abs(o.x - w.objects[0].x) + std::abs(o.y - w.objects[0].y) +
                          std::abs(o.z - w.objects[0].z);
            if (d < best_distance)
                best = i, best_distance = d;
        }
        if (best < 0)
            break;
        const auto a = games::combat::aim_at(w.objects[0], w.objects[static_cast<std::size_t>(best)]);
        const auto yaw = static_cast<int>(a.yaw_error), pitch = static_cast<int>(a.pitch_error);
        if (std::abs(yaw) > 0x0300)
            session.tap(yaw > 0 ? "key:right" : "key:left");
        else if (std::abs(pitch) > 0x0300)
            session.tap(pitch > 0 ? "key:up" : "key:down");
        else
            session.tap("key:return");
    }
    ASSERT_TRUE(fight->won()) << "the scripted pilot should win";
    // The species take stock at once, not when the line of the win goes: a probe sent meanwhile sees it.
    EXPECT_NE(kept(), before);
    for (int i = 0; i < 1500; ++i) // (well past the time the line of the win is up)
        session.tap("key:f24");
    EXPECT_EQ(session.screens().top(), fight);
}

// The fight a new game begins with, won, goes on in the same cockpit: the ship keeps its way.
TEST(lightspeed_slice, the_first_fight_of_a_new_game_won_leaves_the_ship_flying_as_it_was) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_first_fight_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_plain_title_screen());
    session.screens().push(game.value()->begin_new_game(1));
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    for (int i = 0; i < 10; ++i)
        session.tick();
    for (int i = 0; i < 6; ++i)
        session.tap("key:+");
    for (int i = 0; i < 200; ++i)
        session.tick();
    const auto speed = fight->sim().dos()->world_ref().objects[0].speed;
    ASSERT_GT(speed, 0);
    auto& world = const_cast<games::combat::world&>(fight->sim().dos()->world_ref());
    for (int i = world.count - 1; i >= 2; --i)
        if (world.objects[static_cast<std::size_t>(i)].state() != 0 && world.objects[static_cast<std::size_t>(i)].owner != 1)
            world.remove(i);
    for (int i = 0; i < 12 && !fight->won(); ++i)
        session.tap("key:f12");
    ASSERT_TRUE(fight->won());
    for (int i = 0; i < 1500; ++i) // (well past the time the line of the win is up)
        session.tick();
    ASSERT_EQ(session.screens().top(), fight);
    EXPECT_EQ(fight->sim().dos()->world_ref().objects[0].speed, speed);
}

// A scripted pilot flies the practice fight: it turns toward the nearest enemy with the arrow keys,
// holds full throttle and fires. The Brood ships fight back by the original's rules; the test needs
// the fight to run its course: shots fly, and the pilot's cannon destroys the enemy ships.
TEST(lightspeed_slice, a_scripted_pilot_wins_the_practice_fight) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_combat_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_plain_title_screen());
    for (int i = 0; i < 5; ++i)
        session.tap("key:up"); // counting back from the end: the second species' fleet and fight,
                               // FLEET FIGHT, VIEW STARSHIPS, PRACTICE COMBAT
    session.tap("key:return");
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    session.tap("key:+");
    int destroyed = 0, ticks = 0;
    bool took_close_shot = false;
    for (; ticks < 40000 && !fight->won(); ++ticks) {
        const auto& w = fight->sim().dos()->world_ref();
        int best = -1, best_distance = 1 << 30;
        for (int i = 2; i < w.count; ++i) {
            const auto& o = w.objects[static_cast<std::size_t>(i)];
            if (o.state() == 0 || o.category != 5 || o.owner != 2)
                continue;
            const int d = std::abs(o.x - w.objects[0].x) + std::abs(o.y - w.objects[0].y) +
                          std::abs(o.z - w.objects[0].z);
            if (d < best_distance)
                best = i, best_distance = d;
        }
        if (best < 0)
            break;
        if (best_distance < 450 && !took_close_shot) {
            took_close_shot = true;
            shot(session, "7_combat_close");
        }
        const auto a =
            games::combat::aim_at(w.objects[0], w.objects[static_cast<std::size_t>(best)]);
        const auto yaw = static_cast<int>(a.yaw_error), pitch = static_cast<int>(a.pitch_error);
        if (std::abs(yaw) > 0x0300)
            session.tap(yaw > 0 ? "key:right" : "key:left");
        else if (std::abs(pitch) > 0x0300)
            session.tap(pitch > 0 ? "key:up" : "key:down");
        else
            session.tap("key:return");
        for (const auto& o : w.objects)
            if (o.state() == 0x8000 && o.cooldown <= 1) // (an explosion in its first frame, already shown)
                ++destroyed;
    }
    shot(session, "7_combat_end");
    EXPECT_TRUE(fight->won()) << "the scripted pilot should win";
    EXPECT_GT(fight->sim().dos()->world_ref().score, 0);
    EXPECT_GT(destroyed, 0) << "the pilot should have destroyed something";
    std::printf("practice fight: %d ticks, won %d, hits %d, score %d\n", ticks, int(fight->won()),
                fight->hits_taken(), fight->sim().dos()->world_ref().score);
}

TEST(lightspeed_slice, the_cockpits_slider_follows_the_ships_speed) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_slider_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_plain_title_screen());
    for (int i = 0; i < 5; ++i)
        session.tap("key:up");
    session.tap("key:return");
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    // The slider's column (10 wide from x = 0x127, rows 0x3D to 0x63) as the frame has it.
    auto column = [&] {
        const auto& frame = session.draw();
        std::vector<std::uint8_t> pixels;
        for (int y = 0x3D; y < 0x64; ++y)
            for (int x = 0x127; x < 0x131; ++x)
                pixels.push_back(frame.pixels[static_cast<std::size_t>(y) * frame.width +
                                              static_cast<std::size_t>(x)]);
        return pixels;
    };
    const auto at_rest = column();
    session.tap("key:+");
    for (int i = 0; i < 200; ++i)
        session.tick();
    EXPECT_GT(fight->sim().dos()->world_ref().objects[0].speed, 0);
    EXPECT_NE(column(), at_rest) << "the slider should have risen with the speed";
}

TEST(lightspeed_slice, a_ram_shakes_the_cockpit_for_half_a_second) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_shake_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_plain_title_screen());
    for (int i = 0; i < 5; ++i)
        session.tap("key:up");
    session.tap("key:return");
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    // The bottom rows of the cockpit picture do not change from one frame to the next.
    // (Not the target's display, which shows the enemy ship turning.)
    auto bottom = [&] {
        const auto& frame = session.draw();
        std::vector<std::uint8_t> rows;
        for (int y = frame.height - 8; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x)
                if (x < 56 || x > 164)
                    rows.push_back(frame.pixels[static_cast<std::size_t>(y * frame.width + x)]);
        return rows;
    };
    session.tick();
    const auto still = bottom();
    EXPECT_EQ(bottom(), still);
    // (A ram is what the Balath do; the test puts one in the screen's hands.)
    const_cast<games::combat::world&>(fight->sim().dos()->world_ref())
        .emit(games::combat::event::kind::rammed);
    int shaken = 0;
    for (int i = 0; i < 40; ++i) {
        session.tick();
        shaken += bottom() != still;
    }
    EXPECT_GT(shaken, 10);
    EXPECT_LT(shaken, 31); // it stops: the picture is back in place after thirty ticks
    EXPECT_EQ(bottom(), still);
}

TEST(lightspeed_slice, every_kind_of_missile_comes_out_of_one_store_of_ten) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_store_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_plain_title_screen());
    for (int i = 0; i < 5; ++i)
        session.tap("key:up");
    session.tap("key:return");
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    EXPECT_EQ(fight->missiles(), 10);
    // Four kamikazes or fighters may fly at once (the two kinds that are not guided), so the fifth is not made and
    // costs nothing.
    auto launch = [&](const char* key) {
        session.tap(key);
        for (int t = 0; t < 14; ++t)
            session.tick();
        // (An unguided one is flown: back to the ship to launch the next.)
        for (int i = 0; i < 6 && fight->sim().dos()->world_ref().viewpoint != 0; ++i)
            session.tap("key:space");
    };
    for (int i = 0; i < 6; ++i)
        launch(i % 2 ? "key:k" : "key:f");
    EXPECT_EQ(fight->missiles(), 6);
    // A homing one takes its place in the same store.
    session.tap("key:t");
    for (int i = 0; i < 3; ++i)
        launch("key:g");
    EXPECT_EQ(fight->missiles(), 3);
}

TEST(lightspeed_slice, an_unguided_missile_is_flown_until_it_is_given_up_or_hits) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir =
        starspeed::test_files::temp_root() / "starspeed_flown_missile_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_plain_title_screen());
    for (int i = 0; i < 5; ++i)
        session.tap("key:up");
    session.tap("key:return");
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    EXPECT_EQ(fight->sim().dos()->world_ref().viewpoint, 0);
    // An unguided missile is flown from the moment it is launched.
    session.tap("key:k");
    const int missile = fight->sim().dos()->world_ref().viewpoint;
    ASSERT_NE(missile, 0);
    EXPECT_EQ(fight->missiles(), 9);
    // It is steered by the controls: the ship's heading does not change while it turns.
    const auto ship_heading = fight->sim().dos()->world_ref().objects[0].heading;
    for (int i = 0; i < 12; ++i) {
        session.tick();
        session.tap("key:left");
    }
    EXPECT_EQ(fight->sim().dos()->world_ref().objects[0].heading, ship_heading);
    EXPECT_NE(fight->sim().dos()->world_ref().objects[static_cast<std::size_t>(missile)].heading,
              ship_heading);
    (void)session.draw(); // the view from the missile draws
    // A hit on the ship while the missile is flown: the name of what it took goes up on the panel.
    const_cast<games::combat::world&>(fight->sim().dos()->world_ref())
        .events.push_back({games::combat::event::kind::player_hit, 1});
    for (int i = 0; i < 5; ++i)
        session.tick();
    shot(session, "missile_system_hit");
    // The next view is the ship; then the blaster turret; the one after is the missile again.
    session.tap("key:space");
    EXPECT_EQ(fight->sim().dos()->world_ref().viewpoint, 0);
    session.tap("key:space");
    EXPECT_EQ(fight->sim().dos()->world_ref().viewpoint, 1);
    session.tap("key:space");
    EXPECT_EQ(fight->sim().dos()->world_ref().viewpoint, missile);
    // Giving it up takes it out of the sky and puts it back in the store.
    session.tap("key:r");
    session.tick();
    EXPECT_EQ(fight->sim().dos()->world_ref().viewpoint, 0);
    EXPECT_EQ(fight->missiles(), 10);
    EXPECT_TRUE(fight->sim().dos()->world_ref().unguided.empty());
    // One that is left to fly goes on until it hits something or the fight ends; the ship is
    // never left without a view.
    session.tap("key:k");
    ASSERT_NE(fight->sim().dos()->world_ref().viewpoint, 0);
    for (int i = 0; i < 2000 && fight->sim().dos()->world_ref().viewpoint != 0; ++i)
        session.tick();
    (void)session.draw();
}

TEST(lightspeed_slice, a_missile_that_hits_whites_out_the_view_for_a_moment_and_shakes_it) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_flash_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_plain_title_screen());
    for (int i = 0; i < 5; ++i)
        session.tap("key:up");
    session.tap("key:return");
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    session.tap("key:k");
    ASSERT_NE(fight->sim().dos()->world_ref().viewpoint, 0);
    // (The world's own hit is tested with the world; here the screen is told of one.)
    auto& world = const_cast<games::combat::world&>(fight->sim().dos()->world_ref());
    world.last_struck = world.viewpoint;
    world.viewpoint = 0;
    world.emit(games::combat::event::kind::missile_struck);
    session.tick();
    session.tick();
    session.tick();
    session.tick();
    // The view is one colour from corner to corner while it lasts, and the panel is still the
    // missile's (its picture has no cockpit window).
    const auto& flash = session.draw();
    const auto at = [&](int x, int y) {
        return flash.pixels[static_cast<std::size_t>(y) * flash.width + static_cast<std::size_t>(x)];
    };
    EXPECT_EQ(at(0, 0), at(300, 100));
    EXPECT_EQ(at(0, 0), at(150, 50));
    const auto flash_colour = at(0, 0);
    // The mouse's movement in these moments is lost: it does not turn the ship afterwards.
    const auto heading = fight->sim().dos()->world_ref().objects[0].heading;
    session.feed({input::input_event::kind::pointer, {}, false, 10, 100});
    session.tick();
    session.feed({input::input_event::kind::pointer, {}, false, 300, 100});
    session.tick();
    for (int i = 0; i < 20; ++i)
        session.tick();
    const auto& after = session.draw();
    EXPECT_NE(after.pixels[0], flash_colour) << "the white-out is over";
    EXPECT_EQ(fight->sim().dos()->world_ref().objects[0].heading, heading);
}

TEST(lightspeed_slice, a_fighter_fires_blasters_in_bursts_the_charge_allows_and_a_kamikaze_has_none) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_blaster_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_plain_title_screen());
    for (int i = 0; i < 5; ++i)
        session.tap("key:up");
    session.tap("key:return");
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    auto bolts = [&] {
        int n = 0;
        for (int i = 0; i < fight->sim().dos()->world_ref().count; ++i) {
            const auto& o = fight->sim().dos()->world_ref().objects[static_cast<std::size_t>(i)];
            n += o.state() == 0x101 && o.model == 3;
        }
        return n;
    };
    // The blasters charge up while the fight goes on.
    for (int i = 0; i < 500; ++i)
        session.tick();
    EXPECT_EQ(fight->blaster_charge(), 0x800);
    // A kamikaze has no blasters: the fire key does nothing from it.
    session.tap("key:k");
    ASSERT_NE(fight->sim().dos()->world_ref().viewpoint, 0);
    session.tick();
    session.tap("key:return");
    EXPECT_EQ(bolts(), 0);
    EXPECT_EQ(fight->blaster_charge(), 0x800);
    session.tap("key:r"); // gives it up
    session.tick();
    ASSERT_EQ(fight->sim().dos()->world_ref().viewpoint, 0);
    for (int i = 0; i < 14; ++i)
        session.tick(); // (a launch has to wait for the last one)
    // A fighter has two: a volley is two bolts and takes a part of the charge, and the key has to be
    // let go after the view changes before it fires.
    session.tap("key:f");
    const int fighter = fight->sim().dos()->world_ref().viewpoint;
    ASSERT_NE(fighter, 0);
    EXPECT_EQ(fight->sim().dos()->world_ref().objects[static_cast<std::size_t>(fighter)].weapons,
              2);
    session.tick();
    session.tap("key:return");
    EXPECT_EQ(bolts(), 2);
    EXPECT_LE(fight->blaster_charge(), 0x800 - 0x155 + 40) << "less a volley, and a little charged since";
    EXPECT_GE(fight->blaster_charge(), 0x800 - 0x155);
    (void)session.draw(); // the fighter's view, with the blaster gauge
}

// The blaster turret: the space bar goes to it from the ship; it turns on its own while the ship
// goes straight on; its barrels have shots to give, one coming back every so often.
TEST(lightspeed_slice, the_blaster_turret_turns_by_itself_and_fires_from_its_barrels_in_turn) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_turret_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_plain_title_screen());
    for (int i = 0; i < 5; ++i)
        session.tap("key:up");
    session.tap("key:return");
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    auto bolts = [&] {
        int n = 0;
        for (int i = 0; i < fight->sim().dos()->world_ref().count; ++i) {
            const auto& o = fight->sim().dos()->world_ref().objects[static_cast<std::size_t>(i)];
            n += o.state() == 0x101 && o.model == 3;
        }
        return n;
    };
    const auto ship_heading = fight->sim().dos()->world_ref().objects[0].heading;
    session.tap("key:space");
    ASSERT_EQ(fight->sim().dos()->world_ref().viewpoint, 1);
    EXPECT_EQ(fight->sim().dos()->world_ref().objects[1].heading, ship_heading);
    for (int i = 0; i < 6; ++i)
        session.tap("key:left");
    EXPECT_NE(fight->sim().dos()->world_ref().objects[1].heading, ship_heading)
        << "the turret turns";
    EXPECT_EQ(fight->sim().dos()->world_ref().objects[0].heading, ship_heading)
        << "the ship does not";
    (void)session.draw(); // the turret's view draws
    // At the start no barrel has a shot in it.
    session.tick();
    session.tap("key:return");
    EXPECT_EQ(bolts(), 0);
    for (int i = 0; i < 600; ++i)
        session.tick();
    // The new ship has two barrels, which take it in turn while the key is held, one every twelve
    // ticks; the two empty places of the four come between them and fire nothing.
    const auto hold = [&](bool down) {
        session.feed({input::input_event::kind::button, "key:return", down, 0, 0});
    };
    int most = 0;
    hold(true);
    for (int i = 0; i < 12 * 8; ++i) {
        session.tick();
        most = std::max(most, bolts());
    }
    hold(false);
    EXPECT_GE(most, 1);
    // The turret goes on at the ship's speed, and the next view is the ship.
    session.tap("key:space");
    EXPECT_EQ(fight->sim().dos()->world_ref().viewpoint, 0);
}

// A picture of each enemy ship model in its own colours (written when STARSPEED_SHOTS is set).
TEST(lightspeed_slice, draws_the_brood_ships_in_their_own_colours) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const char* out_dir = std::getenv("STARSPEED_SHOTS");
    if (!out_dir)
        GTEST_SKIP() << "STARSPEED_SHOTS not set";
    auto read = [&](const char* name) {
        std::ifstream in(dir / name, std::ios::binary);
        return core::byte_vector((std::istreambuf_iterator<char>(in)), {});
    };
    auto exe = read("lightspd.exe");
    auto prog = formats::build_program_image(exe);
    ASSERT_TRUE(prog);
    auto manifest = import::shipped_manifest("lightspeed-1990");
    ASSERT_TRUE(manifest);
    auto content = import::extract_content(*prog, *manifest);
    ASSERT_TRUE(content);
    core::byte_vector tables;
    for (const auto& part : content->blobs.at("math.tables"))
        tables.insert(tables.end(), part.begin(), part.end());
    std::array<std::uint16_t, 16> octants{};
    const auto& oct = content->blobs.at("math.octants").at(0);
    for (int i = 0; i < 16; ++i)
        octants[static_cast<std::size_t>(i)] =
            static_cast<std::uint16_t>(oct[2 * i] | oct[2 * i + 1] << 8);
    const games::space3d::trig trig(tables, octants);

    auto models = formats::unpack_data_file(
        read(std::getenv("BROOD_FILE") ? std::getenv("BROOD_FILE") : "brood13d.zdt"));
    ASSERT_TRUE(models);
    auto catalog = formats::parse_model_catalog(*models);
    ASSERT_TRUE(catalog);
    auto cat_bytes = read("pal3d.cat");
    auto members = formats::parse_cat(cat_bytes);
    ASSERT_TRUE(members);
    content::palette palette;
    for (const auto& want : {"US3D.PAL", "BROOD13D.PAL"}) {
        for (const auto& m : *members) {
            std::string name = m.name;
            for (auto& c : name)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (name != want)
                continue;
            auto pic = formats::parse_pic(formats::cat_member(cat_bytes, m));
            ASSERT_TRUE(pic && pic->palette);
            for (int i = pic->palette->first; i <= pic->palette->last; ++i)
                palette.colors[static_cast<std::size_t>(i)] =
                    pic->palette->colors.colors[static_cast<std::size_t>(i)];
        }
    }
    games::space3d::object_renderer renderer(trig);
    std::array<std::uint8_t, 256> identity{};
    for (int i = 0; i < 256; ++i)
        identity[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
    renderer.set_colours(identity);
    renderer.set_window({0, 0, 319, 199, 160, 100});
    renderer.set_view(games::space3d::mat3{{{32767, 0, 0}, {0, 32767, 0}, {0, 0, 32767}}}, 0x80,
                      true);
    content::image sheet;
    sheet.width = 4 * 160;
    sheet.height = 2 * 100;
    sheet.pixels.assign(static_cast<std::size_t>(sheet.width) * sheet.height, 0);
    sheet.pal = palette;
    std::array<std::int16_t, 32> animation{};
    animation[1] = animation[2] =
        1; // the ships' lights, as the game sets them when a ship is spawned
    for (std::size_t k = 0; k < 8 && k < catalog->objects.size(); ++k) {
        if (catalog->objects[k].detail.empty())
            continue;
        std::vector<std::uint8_t> tile(320 * 200, 0);
        const auto& object = catalog->objects[k];
        const int radius = object.detail.front().body.radius;
        renderer.draw({tile.data(), 320}, object, 0, 0,
                      static_cast<std::int16_t>(-std::max(radius * 3, 64)),
                      games::space3d::rotation_zyx(trig, 0x2000, 0x0800, 0), animation);
        for (int y = 0; y < 100; ++y)
            for (int x = 0; x < 160; ++x)
                sheet.pixels[static_cast<std::size_t>((k / 4 * 100 + y) * sheet.width +
                                                      (k % 4) * 160 + x)] =
                    tile[static_cast<std::size_t>(y * 2 * 320 + x * 2)];
    }
    fs::create_directories(out_dir);
    auto png = formats::encode_png(sheet);
    ASSERT_TRUE(png);
    std::ofstream out(fs::path(out_dir) / "brood_models.png", std::ios::binary);
    out.write(reinterpret_cast<const char*>(png->data()),
              static_cast<std::streamsize>(png->size()));
}

// The fleet fight: a carrier with six turrets and an escort. The pilot flies at the carrier, firing
// the main gun and launching homing missiles; the turrets wear missiles down.
TEST(lightspeed_slice, the_fleet_fight_has_a_carrier_with_turrets_that_shoot_missiles_down) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_fleet_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_plain_title_screen());
    for (int i = 0; i < 3; ++i)
        session.tap(
            "key:up"); // counting back from the end: the second species' fleet and fight, FLEET FIGHT
    session.tap("key:return");
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    const auto& w = fight->sim().dos()->world_ref();
    ASSERT_EQ(w.objects[2].category, 6) << "the carrier";
    int turrets = 0;
    for (int i = 3; i < 9; ++i)
        turrets += w.objects[static_cast<std::size_t>(i)].category == 7;
    EXPECT_EQ(turrets, 6);
    session.tap("key:+");
    int brought_down = 0;
    std::vector<bool> seen(30, false);
    for (int ticks = 0; ticks < 6000; ++ticks) {
        const auto a = games::combat::aim_at(w.objects[0], w.objects[2]);
        if (std::abs(static_cast<int>(a.yaw_error)) > 0x0300)
            session.tap(a.yaw_error > 0 ? "key:right" : "key:left");
        if (ticks % 40 == 0)
            session.tap("key:t");
        session.tap("key:g");
        for (int i = 0; i < w.count; ++i) {
            const auto& o = w.objects[static_cast<std::size_t>(i)];
            if (o.state() != 0 && (o.category == 2 || o.category == 3) && o.owner == 1 &&
                !seen[static_cast<std::size_t>(i)])
                seen[static_cast<std::size_t>(i)] = true;
            if (o.state() != 0 && (o.owner & 0x80) && (o.category == 2 || o.category == 3) &&
                seen[static_cast<std::size_t>(i)]) {
                ++brought_down;
                seen[static_cast<std::size_t>(i)] = false;
            }
        }
    }
    EXPECT_LT(fight->missiles(), games::trade::full_missiles) << "missiles were launched";
    EXPECT_GT(brought_down, 0) << "the turrets bring down some of the missiles";
}

// The second species' fights: a fleet with a mothership, and the fighters that dive at the player.
TEST(lightspeed_slice, the_second_species_fleet_has_a_mothership_ships_and_fighters) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_species3_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_plain_title_screen());
    session.tap("key:up"); // the last entry: the second species' fleet
    session.tap("key:return");
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    const auto& w = fight->sim().dos()->world_ref();
    EXPECT_EQ(w.objects[2].category, 6) << "the mothership";
    int ships = 0, fighters = 0;
    for (int i = 2; i < w.count; ++i) {
        ships += w.objects[static_cast<std::size_t>(i)].category == 4;
        fighters += w.objects[static_cast<std::size_t>(i)].category == 3;
    }
    EXPECT_EQ(ships, 2);
    EXPECT_EQ(fighters, 3);
    session.tap("key:+");
    int bolts = 0;
    for (int ticks = 0; ticks < 3000 && !fight->won(); ++ticks) {
        session.tap("key:down"); // keep turning so the fight is not static
        for (int i = 0; i < w.count; ++i) {
            const auto& o = w.objects[static_cast<std::size_t>(i)];
            if (o.state() == 0x301)
                ++bolts;
        }
    }
    EXPECT_GT(bolts, 0) << "the fighters fire at the player";
}

// Every enemy species' practice fight can be built from the game's own files and runs for a while
// without anything falling over.
TEST(lightspeed_slice, every_species_practice_fight_starts_and_runs) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir =
        starspeed::test_files::temp_root() / "starspeed_allspecies_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    for (int species = 2; species <= 18; ++species) {
        for (int level = 0; level < 4; ++level) {
            auto screen = game.value()->make_combat(species, level);
            ASSERT_NE(screen, nullptr) << "species " << species << " level " << level;
            games::session session(game.value()->font(), games::ui::default_bindings());
            session.screens().push(std::move(screen));
            auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
            ASSERT_NE(fight, nullptr);
            EXPECT_GE(fight->sim().dos()->world_ref().count, 3)
                << "species " << species << " level " << level;
            for (int ticks = 0; ticks < 200; ++ticks)
                session.tap("key:down");
            session.draw();
        }
    }
}

// A fight that starts with the approach: the enemy does nothing until it has warned the player off
// and five seconds have run out, or the player fires first.
TEST(lightspeed_slice, an_approach_fight_waits_for_the_warning_or_a_first_shot) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_approach_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    {
        games::session session(game.value()->font(), games::ui::default_bindings());
        session.screens().push(game.value()->make_combat(2, 2, true));
        auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        ASSERT_NE(fight, nullptr);
        EXPECT_EQ(fight->sim().dos()->world_ref().phase, 0);
        for (int ticks = 0; ticks < 8; ++ticks)
            session.tap("key:+"); // a few frames: the warning goes up
        EXPECT_EQ(fight->sim().dos()->world_ref().phase, 1);
        for (int ticks = 0; ticks < 400; ++ticks)
            session.tap("key:+");
        EXPECT_EQ(fight->sim().dos()->world_ref().phase, 2) << "the countdown has run out";
    }
    {
        games::session session(game.value()->font(), games::ui::default_bindings());
        session.screens().push(game.value()->make_combat(2, 2, true));
        auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        ASSERT_NE(fight, nullptr);
        session.tick();
        session.tap("key:return"); // the main gun
        EXPECT_EQ(fight->sim().dos()->world_ref().phase, 2);
    }
}

// A species that makes demands (the last one): jettisoning what it asks for ends the fight and costs
// the ship that many things.
TEST(lightspeed_slice, jettisoning_meets_a_demand_and_costs_the_ship_components) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_jettison_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_combat(18, 2));
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    const int before = fight->ship().fitted_count() + fight->ship().armour();
    EXPECT_GT(before, 20) << "a new ship is fitted out";
    EXPECT_EQ(fight->sim().dos()->world_ref().phase, 2);
    session.tap("key:j");
    EXPECT_EQ(fight->sim().dos()->world_ref().phase, 4);
    for (int ticks = 0; ticks < 8; ++ticks)
        session.tap("key:+"); // a frame or two, in which the screen hears of it
    EXPECT_TRUE(fight->won());
    EXPECT_LT(fight->ship().fitted_count() + fight->ship().armour(), before);
}

// The title backdrop is a conversation scene whose alien is drawn by an animation over the
// picture; without it the head is missing and the middle of the picture is bare.
TEST(lightspeed_slice, the_title_backdrop_has_the_aliens_head_in_it) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_backdrop_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    const auto backdrop = game.value()->backdrop();
    ASSERT_NE(backdrop, nullptr);
    int lit = 0;
    for (int y = 10; y < 70; ++y)
        for (int x = 130; x < 190; ++x)
            lit += backdrop->pixels[static_cast<std::size_t>(y * backdrop->width + x)] != 0;
    EXPECT_GT(lit, 2000) << "the head fills the middle of the top of the picture";
}

// The alien on the title screen moves: its head and tentacles are not where they were a moment ago.
TEST(lightspeed_slice, the_title_aliens_tentacles_move) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir =
        starspeed::test_files::temp_root() / "starspeed_title_anim_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_plain_title_screen());
    const auto first = session.draw().pixels;
    for (int ticks = 0; ticks < 100; ++ticks)
        session.tap("key:+");
    const auto later = session.draw().pixels;
    int differing = 0;
    for (std::size_t i = 0; i < first.size() && i < later.size(); ++i)
        differing += first[i] != later[i];
    EXPECT_GT(differing, 500);
}

TEST(lightspeed_slice, the_original_sound_driver_makes_sound) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));

    audio::opl_synth synth;
    std::string error;
    auto driver = games::lightspeed::make_sound_driver(files, synth, std::chrono::microseconds(14286), error);
    ASSERT_NE(driver, nullptr) << error;

    // A hit's sound: a burst of noise-like notes that dies away.
    driver->play(0xD);
    for (int i = 0; i < 70; ++i)
        driver->tick();
    std::vector<std::int16_t> out(2 * 22050);
    synth.render(out, 44100);
    int loud = 0;
    for (auto v : out)
        loud += std::abs(v) > 200;
    EXPECT_GT(loud, 500) << "the effect is heard";

    driver->stop();
    for (int i = 0; i < 70; ++i)
        driver->tick();
    synth.render(out, 44100);
    out.assign(out.size(), 0);
    for (int i = 0; i < 70; ++i)
        driver->tick();
    synth.render(out, 44100);
    int after = 0;
    for (auto v : out)
        after += std::abs(v) > 200;
    EXPECT_EQ(after, 0) << "and stops";

    // The driver of the other game is refused.
    auto other = games::lightspeed::sound_layout();
    other.data_paragraph = 0x1D0;
    auto bytes = files.read("asound.lt");
    ASSERT_TRUE(bytes);
    EXPECT_EQ(audio::adlib_driver::create(*bytes, other, games::lightspeed::sound_scripts(), synth,
                                          std::chrono::microseconds(14286), error),
              nullptr);
}

// A fight runs at the original's pace: frames of four ticks of its 60 Hz clock (which misses one
// simulation tick in seven), so fifteen a second. The stars and the AI are given the frame rate the
// original works out for such a frame (15), and what moves goes by the frame's four ticks.
TEST(lightspeed_slice, a_fight_runs_at_the_pace_of_the_original) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_pace_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_combat(2, 2));
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    session.tick();
    EXPECT_EQ(fight->sim().dos()->world_ref().env().frame_ticks, 15); // frames in a second
    EXPECT_EQ(fight->sim().dos()->world_ref().env().move_ticks, 4);   // ticks in a frame
    const int before = fight->frames();
    for (int i = 0; i < 70; ++i)
        session.tap("key:f12"); // a second of the simulation's 70 ticks
    EXPECT_EQ(fight->frames() - before, 15);

}

// One of the enemy ships is the target from the start (the manual: "one of them is always
// targeted"), so a guided missile can be launched at once, and it flies towards it.
TEST(lightspeed_slice, a_guided_missile_is_launched_at_the_chosen_target_and_closes_on_it) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_guided_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_combat(2, 2));
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    session.tick();
    ASSERT_GE(fight->target(), 0) << "an enemy ship is the target from the start";
    const int missiles = fight->missiles();
    session.tap("key:g");
    EXPECT_EQ(fight->missiles(), missiles - 1) << "the launch took a chassis";
    ASSERT_FALSE(fight->sim().dos()->world_ref().launched.empty());
    const int made = fight->sim().dos()->world_ref().launched.back();
    auto gap = [&] {
        const auto& m = fight->sim().dos()->world_ref().objects[static_cast<std::size_t>(made)];
        const auto& t =
            fight->sim().dos()->world_ref().objects[static_cast<std::size_t>(fight->target())];
        return std::abs(m.x - t.x) + std::abs(m.y - t.y) + std::abs(m.z - t.z);
    };
    const int first = gap();
    for (int i = 0; i < 140; ++i)
        session.tap("key:f12");
    EXPECT_LT(gap(), first) << "the missile closes on its target";
}

// When the last enemy ship is gone the fight says so in the original's words and is over once the
// line has been up its four seconds (nothing waits for a key).
TEST(lightspeed_slice, a_won_fight_says_so_in_the_originals_words_and_ends_by_itself) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_won_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_combat(2, 2));
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    session.tick();
    auto& world = const_cast<games::combat::world&>(fight->sim().dos()->world_ref());
    for (int i = world.count - 1; i >= 2; --i)
        if (world.objects[static_cast<std::size_t>(i)].state() != 0 && world.objects[static_cast<std::size_t>(i)].owner != 1)
            world.remove(i);
    for (int i = 0; i < 12 && !fight->won(); ++i)
        session.tap("key:f12");
    ASSERT_TRUE(fight->won());
    EXPECT_TRUE(starspeed::testing::is_words(std::string_view(fight->banner()).substr(0, 6), {6, 0x418EDF1C46EC374Dull})) << fight->banner();
    EXPECT_TRUE(starspeed::testing::has_words(fight->banner(), {17, 0xAF221FEA555ECEF3ull})) << fight->banner();
    // The line is set in the small font (five rows, rows 109..113 of the screen) and centred in the
    // bar that is 174 wide from column 73, as the original draws it.
    {
        const auto& frame = session.draw();
        int first = 1000, last = -1, top = 1000, bottom = -1;
        for (int y = 108; y < 115; ++y)
            for (int x = 73; x < 73 + 174; ++x)
                if (frame.pixels[static_cast<std::size_t>(y * frame.width + x)] != 0) {
                    first = std::min(first, x), last = std::max(last, x);
                    top = std::min(top, y), bottom = std::max(bottom, y);
                }
        EXPECT_EQ(top, 109);
        EXPECT_LE(bottom, 114) << "(five rows and a comma's tail)";
        EXPECT_NEAR(first + last, 2 * 74 + 174, 8) << "centred";
        EXPECT_LT(last - first, 174);
    }
    for (int i = 0; i < 70 * 3; ++i)
        session.tap("key:f12");
    EXPECT_EQ(session.screens().size(), 1u) << "the line is still up";
    for (int i = 0; i < 70 * 2; ++i)
        session.tap("key:f12");
    EXPECT_EQ(session.screens().size(), 0u) << "and then the fight is over";
}

// The main gun's wait is counted in ticks of the game's 60 Hz clock, as in the original: 13 seconds
// for the bare gun, 2 seconds less for each of the five fitted items that speed it up (the manual).
TEST(lightspeed_slice, the_main_gun_fires_once_in_its_delay_of_the_originals_clock) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_gun_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    struct recorder final : audio::sound_driver {
        int gun = 0;
        void play(int effect, int) override { gun += effect == 6; }
        void stop() override {}
        void tick() override {}
    } sound;
    games::session session(game.value()->font(), games::ui::default_bindings());
    audio::cue_player player(game.value()->data().cues, sound);
    session.set_sound(&player);
    session.screens().push(game.value()->make_combat(2, 2));
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    const int delay = fight->ship().main_gun_delay(); // ticks of the 60 Hz clock
    EXPECT_GE(delay, 180);
    EXPECT_LE(delay, 780);
    // Fire is held for six delays' worth of time (70 simulation ticks a second).
    const int seconds = delay * 6 / 60;
    session.tick(); // (the key has to have been up first)
    session.feed({input::input_event::kind::button, "key:return", true, 0, 0});
    for (int i = 0; i < seconds * 70; ++i)
        session.tick();
    EXPECT_GE(sound.gun, 5);
    EXPECT_LE(sound.gun, 7);
}

// The sounds the fight asks for reach the sound driver the session was given.
TEST(lightspeed_slice, a_fight_starts_its_sounds_in_the_sound_driver) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_cue_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;

    struct recorder final : audio::sound_driver {
        std::vector<int> played;
        void play(int effect, int) override { played.push_back(effect); }
        void stop() override {}
        void tick() override {}
    } sound;
    games::session session(game.value()->font(), games::ui::default_bindings());
    audio::cue_player player(game.value()->data().cues, sound);
    session.set_sound(&player);
    session.screens().push(game.value()->make_combat(2, 2));
    session.tick();
    for (int i = 0; i < 12; ++i)
        session.tap("key:return"); // the main gun
    for (int i = 0; i < 20; ++i)
        session.tap("key:f12");
    EXPECT_FALSE(sound.played.empty());
}

TEST(lightspeed_slice, the_opening_movie_plays_to_its_clock_the_credits_follow_and_keys_cut_it_short) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_slice_test";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;

    struct recorder final : audio::sound_driver {
        std::vector<int> played;
        void play(int effect, int) override { played.push_back(effect); }
        void stop() override {}
        void tick() override {}
    } sound;
    games::session session(game.value()->font(), games::ui::default_bindings());
    audio::cue_player player(game.value()->data().cues, sound);
    session.set_sound(&player);
    session.screens().push(game.value()->make_title_screen());
    auto opening = game.value()->make_opening();
    ASSERT_NE(opening, nullptr);
    session.screens().push(std::move(opening));
    ASSERT_EQ(session.screens().size(), 2u);
    shot(session, "opening_0");
    // About two and a half minutes (the movie, the bay dissolving in and its animation playing out;
    // the movie's clock gains a tick every seventh simulation tick), then the bay's doors and five pages
    // of credits.
    int ticks = 0, shots = 0, doors_at = 0;
    while (session.screens().size() == 2u && ticks < 14000) {
        session.tick();
        if (!doors_at && sound.played.size() > 1)
            doors_at = ticks;
        if (++ticks % 1500 == 0)
            shot(session, "opening_" + std::to_string(++shots));
    }
    EXPECT_EQ(session.screens().size(), 1u);
    EXPECT_GT(doors_at, 9550); // (the original: the doors appear 2536 ticks of the PC clock after the movie begins)
    EXPECT_LT(doors_at, 9900);
    EXPECT_NEAR(ticks - doors_at, (58 + 5 * 55) * 700000 / 182065, 30);
    EXPECT_EQ(sound.played, (std::vector<int>{2, 28, 60, 61, 61, 61, 61, 61, 0}));

    // A key during the stream of stars brings the title; one during the title ends it all.
    sound.played.clear();
    session.screens().push(game.value()->make_opening());
    session.tick();
    session.tap("key:space");
    session.tick();
    EXPECT_EQ(session.screens().size(), 2u);
    session.tap("key:space");
    session.tick();
    EXPECT_EQ(session.screens().size(), 1u);
    EXPECT_EQ(sound.played, (std::vector<int>{2, 28, 0}));
}

/// The movie's bay, with the doors of the cockpit after it, where the game has its cockpit in full
/// colour: that picture is seen round the window, and the doors in it.
TEST(lightspeed_slice, the_bays_doors_are_seen_in_a_cockpit_in_full_colour) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_doors_test");
    ASSERT_TRUE(game) << game.error().message;
    const auto& from = (*game)->content_of_game();

    // (A colour that is in no palette of the game's.)
    const content::rgb painted{203, 17, 142};
    auto art = std::make_shared<content::image>();
    art->width = 320, art->height = 200, art->format = content::pixel_format::rgba8;
    for (int i = 0; i < 320 * 200; ++i)
        art->pixels.insert(art->pixels.end(), {painted.r, painted.g, painted.b, 255});
    games::screens::opening_parts parts;
    parts.models = from.model_set("title");
    const auto turns = games::space3d::computed_trig_tables();
    parts.trig = std::make_shared<const games::space3d::trig>(turns.tables, turns.octants);
    parts.math =
        std::make_shared<const games::flight::flight_math>(games::space3d::computed_sine_table());
    ASSERT_TRUE(from.cockpit().stars);
    parts.star_tables = *from.cockpit().stars;
    if (from.cockpit().blink)
        parts.blink_tables = *from.cockpit().blink;
    parts.bay_animation = from.animation("bay");
    parts.cockpit = from.picture(from.cockpit().picture);
    ASSERT_TRUE(parts.models && parts.cockpit && parts.cockpit->pal);
    parts.palette = *parts.cockpit->pal;
    parts.cockpit_view = std::make_shared<games::screens::cockpit_picture>(std::move(art));
    parts.doors_animation = from.animation("title.doors");
    const auto made = games::screens::make_original_opening_maker()->make(
        std::move(parts), core::shared_rng(std::uint32_t{7}), true);

    const input::bindings keys;
    const input::input_state input(keys);
    const games::ui::theme colours;
    render::two_plane_renderer full(1);
    render::indexed_renderer few;
    games::ui::screen_context seen{full, input, (*game)->font(), colours};
    games::ui::screen_context plain{few, input, (*game)->font(), colours};
    int ticks = 0, with_it = 0;
    while (made.screen->update(seen).what == games::ui::screen_action::kind::none &&
           ++ticks < 14000) {
        if (ticks % 7 != 0)
            continue;
        made.screen->draw(seen);
        const auto& shown = full.screen_image();
        const auto at = [&](int x, int y) {
            const auto* const c = &shown.pixels[static_cast<std::size_t>(y * 320 + x) * 4];
            return content::rgb{c[0], c[1], c[2]};
        };
        if (!(at(2, 198) == painted))
            continue;
        ++with_it;
        EXPECT_EQ(at(317, 1), painted);
        EXPECT_EQ(at(160, 150), painted);
        EXPECT_FALSE(at(160, 50) == painted); // (the window: the doors, or what is past them)
        made.screen->draw(plain);
        EXPECT_EQ(few.get_pixel(0, 2, 198),
                  from.picture(from.cockpit().picture)->pixels[198 * 320 + 2]);
    }
    EXPECT_GT(with_it, 10);
}

TEST(lightspeed_slice, a_new_game_is_written_in_the_originals_format) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_ls_new_sav_test";
    fs::remove_all(save_dir);
    fs::create_directories(save_dir);
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    ASSERT_NE(game.value()->start_new_game(1), nullptr);
    const auto out = save_dir / "LSNEW.SAV";
    ASSERT_TRUE(game.value()->export_original_save(out));
    if (const char* keep = std::getenv("EXPORT_SAV_DIR"))
        fs::copy_file(out, fs::path(keep) / out.filename(), fs::copy_options::overwrite_existing);
    EXPECT_EQ(fs::file_size(out), 4775u); // (a new game of the first cluster, 19 systems)
}

TEST(lightspeed_slice, starts_from_a_saved_game_of_the_original) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_import_slice_test";
    fs::remove_all(save_dir);
    fs::create_directories(save_dir);
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;

    // A saved game is a version, the cluster's file, and the blocks after it. This one is made of
    // the cluster's own file and blocks of zeros, with 300 units of fuel, 4 missiles and the ship
    // at the third system.
    std::ifstream in(dir / "clust1.bin", std::ios::binary);
    std::vector<std::uint8_t> file{1, 0};
    file.insert(file.end(), std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    using F = formats::original_save;
    const std::size_t blocks_at = file.size();
    for (std::size_t f = 0; f < F::field_count; ++f) {
        const auto [size, count] = formats::sav_field_shape(static_cast<F::field>(f));
        std::size_t put = 0;
        for (; put < std::size_t{size} * count; ++put)
            file.push_back(0);
        if (f == F::fuel)
            file[file.size() - put] = 0x2C, file[file.size() - put + 1] = 0x01; // 300
        if (f == F::missiles)
            file[file.size() - put] = 4;
        if (f == F::engine_class)
            file[file.size() - put] = 7;              // mining pods
        if (f == F::current_system)
            file[file.size() - put] = 2;
        if (f == F::species_records)
            file[file.size() - put + 2 * 29 + 8] = 1; // a treaty with species 4
        if (f == F::resource_counts)
            file[file.size() - put] = 7;
        if (f == F::species_records_b)
            file[file.size() - put + 23 * 3 + 5] = 9; // what the ship has done to species 5
        if (f == F::byte_e)
            file[file.size() - put] = 4;              // a standing the conversations read
        if (f == F::stage)
            file[file.size() - put] = 21;
        if (f == F::eight_words)
            file[file.size() - put + 2 * 3] = 2;      // the fourth place lit
        if (f == F::ship_group_1)
            file[file.size() - put + 3] = 3;          // a part fitted in the second group's fourth place
        if (f == F::second_unknown)
            file[file.size() - put] = 77;             // the ship's place in space, off its system
        if (f == F::score)
            file[file.size() - put] = 100;
        if (f == F::score_pending)
            file[file.size() - put] = 23;             // scored since it was last added up
        if (f == F::triple)
            file[file.size() - put + 2] = 41;         // something this game has no use for
        if (f == F::long_a)
            file[file.size() - put] = 55;             // the score at the last talk with the Jot
    }
    (void)blocks_at;
    const fs::path sav = save_dir / "TEST.SAV";
    std::ofstream(sav, std::ios::binary).write(reinterpret_cast<const char*>(file.data()),
                                               static_cast<std::streamsize>(file.size()));
    auto chart = game.value()->import_original_save(sav);
    ASSERT_TRUE(chart) << chart.error().message;
    EXPECT_EQ(game.value()->world().view<games::star_system_info>().size(), 19u);
    const auto player = *game.value()->world().view<games::player_tag>().begin();
    const auto& cargo = game.value()->world().get<games::trade::ship_cargo>(player);
    EXPECT_EQ(cargo.fuel, 300);
    EXPECT_EQ(cargo.missiles, 4);
    EXPECT_EQ(game.value()->world().get<games::survey::mining_hold>(player).pods, 7);
    {   // The pods go out as the ship holds them now.
        game.value()->world().get<games::survey::mining_hold>(player).pods = 5;
        const fs::path out = save_dir / "PODS.SAV";
        ASSERT_TRUE(game.value()->export_original_save(out));
        std::ifstream written(out, std::ios::binary);
        const std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(written)), std::istreambuf_iterator<char>());
        auto read = formats::parse_sav(data);
        ASSERT_TRUE(read);
        EXPECT_EQ(read->word(F::engine_class), 5);
        game.value()->world().get<games::survey::mining_hold>(player).pods = 7;
    }
    {   // The ending reckons with what the saved game holds.
        auto ending = game.value()->make_ending();
        ASSERT_NE(ending, nullptr);
        const auto* screen = dynamic_cast<games::common::ending_screen*>(ending.get());
        ASSERT_NE(screen, nullptr);
        std::string page;
        for (const auto& line : screen->lines())
            page += line + " ";
        EXPECT_TRUE(starspeed::testing::has_words(page, {27, 0x74A1B9AAAB440E66ull})) << page;
        EXPECT_TRUE(starspeed::testing::has_words(page, {25, 0xFC03E1018F3E7138ull})) << page;
        EXPECT_NE(page.find("Didinium"), std::string::npos) << page;
    }
    { // An outcome the layout declares is asked for by name; one it does not declare is refused.
        auto named = game.value()->make_ending("supremacy");
        ASSERT_NE(named, nullptr);
        EXPECT_NE(dynamic_cast<games::common::ending_screen*>(named.get()), nullptr);
        EXPECT_EQ(game.value()->make_ending("no_such_outcome"), nullptr);
    }
    {   // A treaty signed in a species' conversation (the Cicis' graph writes the byte of its record).
        game.value()->world().get<games::variables>(player).values["species.3.treaty"] = 1;
        auto ending = game.value()->make_ending();
        const auto* screen = dynamic_cast<games::common::ending_screen*>(ending.get());
        ASSERT_NE(screen, nullptr);
        std::string page;
        for (const auto& line : screen->lines())
            page += line + " ";
        EXPECT_TRUE(starspeed::testing::has_words(page, {27, 0xCB739AA31A843053ull})) << page;
    }
    const auto where = game.value()->world().get<games::location>(player).system;
    std::ifstream again(dir / "clust1.bin", std::ios::binary);
    const std::vector<std::uint8_t> cluster_bytes((std::istreambuf_iterator<char>(again)),
                                                  std::istreambuf_iterator<char>());
    auto cluster = formats::parse_cluster(cluster_bytes);
    ASSERT_TRUE(cluster);
    EXPECT_EQ(game.value()->world().get<games::star_system_info>(where).name, cluster->systems[2].name);

    {   // The game writes the original's format too, and reads its own file back.
        const fs::path out = save_dir / "OUT.SAV";
        fs::remove(out);
        ASSERT_TRUE(game.value()->export_original_save(out));
        EXPECT_FALSE(game.value()->export_original_save(out)); // (it does not write over a saved game)
        // The ship's place, the whole score and what this game does not use come out again.
        std::ifstream first(out, std::ios::binary);
        const std::vector<std::uint8_t> written((std::istreambuf_iterator<char>(first)), std::istreambuf_iterator<char>());
        auto parsed = formats::parse_sav(written);
        ASSERT_TRUE(parsed);
        EXPECT_EQ(parsed->word(F::second_unknown), 77);
        EXPECT_EQ(parsed->dword(F::score), 123u);
        EXPECT_EQ(parsed->word(F::score_pending), 0);
        EXPECT_EQ(parsed->word(F::triple, 1), 41);
        EXPECT_EQ(parsed->dword(F::long_a), 55u);
        EXPECT_EQ(game.value()->world().get<games::variables>(player).values["jot.last_contact"], 55);
        game.value()->world().get<games::trade::ship_cargo>(player).fuel = 1;
        auto again_chart = game.value()->import_original_save(out);
        ASSERT_TRUE(again_chart) << again_chart.error().message;
        const auto p2 = *game.value()->world().view<games::player_tag>().begin();
        const auto& c2 = game.value()->world().get<games::trade::ship_cargo>(p2);
        EXPECT_EQ(c2.fuel, 300);
        EXPECT_EQ(c2.missiles, 4);
        EXPECT_EQ(game.value()->world().get<games::variables>(p2).values["treaty.4"], 1);
    }
    {   // What the species keep, the lit places and the engine room's fittings are read, and written back.
        const auto now = *game.value()->world().view<games::player_tag>().begin();
        const auto& values = game.value()->world().get<games::variables>(now).values;
        EXPECT_EQ(values.at("tally.5.5"), 9);   // (the counters are 23 to a species: species 5, the sixth byte)
        EXPECT_EQ(values.at("cicis_stage"), 4);
        EXPECT_EQ(values.at("saved.stage.low"), 21);
        const fs::path out = save_dir / "OUT2.SAV";
        fs::remove(out);
        ASSERT_TRUE(game.value()->export_original_save(out));
        std::ifstream f(out, std::ios::binary);
        const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        auto parsed = formats::parse_sav(bytes);
        ASSERT_TRUE(parsed);
        EXPECT_EQ(parsed->byte(F::species_records_b, 23 * 3 + 5), 9);
        EXPECT_EQ(parsed->byte(F::byte_e), 4);
        EXPECT_EQ(parsed->word(F::stage), 21);
        EXPECT_EQ(parsed->word(F::eight_words, 3), 2);
        EXPECT_EQ(parsed->blocks[F::ship_group_1].bytes[3], 3);
        // Read back and written again, it is the same file (what the port keeps of a saved game is all of this one).
        auto chart = game.value()->import_original_save(out);
        ASSERT_TRUE(chart) << chart.error().message;
        const fs::path out3 = save_dir / "OUT3.SAV";
        fs::remove(out3);
        ASSERT_TRUE(game.value()->export_original_save(out3));
        std::ifstream f3(out3, std::ios::binary);
        const std::vector<std::uint8_t> bytes3((std::istreambuf_iterator<char>(f3)), std::istreambuf_iterator<char>());
        EXPECT_EQ(bytes3, bytes);
        // (STARSPEED_KEEP_SAV=file keeps the written file, for another program to read.)
        if (const char* keep = std::getenv("STARSPEED_KEEP_SAV"))
            fs::copy_file(out, keep, fs::copy_options::overwrite_existing);
    }

    {   // A new game after one has been played has a new ship, as a new run of the program would.
        auto fresh = test_support::load_original(files, save_dir);
        ASSERT_TRUE(fresh);
        ASSERT_NE(fresh.value()->start_new_game(1), nullptr);
        ASSERT_NE(game.value()->player_ship().raw, fresh.value()->player_ship().raw) << "the saved ship differs";
        ASSERT_NE(game.value()->start_new_game(1), nullptr);
        EXPECT_EQ(game.value()->player_ship().raw, fresh.value()->player_ship().raw);
        EXPECT_EQ(game.value()->player_ship().spares, fresh.value()->player_ship().spares);
    }

    // A file that is not one is refused.
    std::ofstream(save_dir / "BAD.SAV", std::ios::binary) << "no";
    EXPECT_FALSE(game.value()->import_original_save(save_dir / "BAD.SAV"));
}

TEST(lightspeed_slice, the_ending_plays_its_scene_its_page_the_planet_and_the_fades) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_ending_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    (void)game.value()->start_new_game(1);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    auto ending = game.value()->make_ending();
    ASSERT_NE(ending, nullptr);
    auto* screen = dynamic_cast<games::common::ending_screen*>(ending.get());
    ASSERT_NE(screen, nullptr);
    session.screens().push(std::move(ending));
    using phase = games::common::ending_screen::phase;
    auto run_until = [&](phase wanted, int limit) {
        for (int i = 0; i < limit && screen->current() != wanted; ++i)
            session.tick();
        return screen->current() == wanted;
    };
    ASSERT_TRUE(run_until(phase::page_in, 20000)) << "the scene ends of itself";
    EXPECT_EQ(screen->colour(10), (std::array<int, 3>{0, 0, 0}));
    ASSERT_TRUE(run_until(phase::page_wait, 100));
    shot(session, "ending_1_page");
    EXPECT_EQ(screen->colour(10), (std::array<int, 3>{0, 63, 0}));
    EXPECT_FALSE(screen->lines().empty());
    session.tap("key:return");
    ASSERT_TRUE(run_until(phase::planet_in, 200));
    ASSERT_TRUE(run_until(phase::fades, 2000));
    EXPECT_EQ(screen->planet_y(), 2) << "the planet rises to the top";
    shot(session, "ending_2_planet");
    ASSERT_TRUE(run_until(phase::hold, 2000));
    ASSERT_TRUE(run_until(phase::planet_out, 2000));
    shot(session, "ending_3_held");
    // (The screen is gone once the ending leaves: it is not asked anything more.)
    for (int i = 0; i < 2000 && session.screens().size() > 1u; ++i)
        session.tick();
    EXPECT_EQ(session.screens().size(), 1u) << "the ending leaves when the planet is gone";
    EXPECT_NE(dynamic_cast<games::screens::cockpit_menu_screen*>(session.screens().top()), nullptr)
        << "the game is back at its first menu";
}

TEST(lightspeed_slice, the_colony_ship_waits_once_the_goals_page_has_been_read) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_win_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return"); // a new game in the first cluster
    into_chart(session, *game.value());
    ASSERT_EQ(session.screens().size(), 2u);
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    for (auto& r : world.get<games::trade::ship_cargo>(player).goods.resources)
        r = 5;
    const auto site = *world.view<games::system_deposits>().begin();
    world.get<games::system_deposits>(site).slots[0] = 0x14;
    session.tick();
    EXPECT_EQ(session.screens().size(), 2u) << "the goals met do not end it by themselves";
    EXPECT_FALSE(game.value()->colony_ship_waits(site)) << "the page has not been read";
    auto page = game.value()->make_status_page();
    ASSERT_NE(page, nullptr);
    session.screens().push(std::move(page));
    for (int i = 0; i < 3; ++i)
        session.tick();
    session.tap("key:return");
    EXPECT_EQ(session.screens().size(), 3u) << "the congratulation is up";
    session.tap("key:return");
    EXPECT_EQ(session.screens().size(), 2u);
    EXPECT_TRUE(game.value()->colony_ship_waits(site));
    int elsewhere = 0;
    for (const auto e : world.view<games::system_deposits>())
        elsewhere += e != site && game.value()->colony_ship_waits(e);
    EXPECT_EQ(elsewhere, 0) << "only where a colony site has been mined";
}

TEST(lightspeed_slice, a_conversation_that_ends_in_hostilities_opens_the_fight_and_a_won_one_takes_the_system) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_conquest_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    starspeed::testing::leave_menu(session);
    ASSERT_EQ(session.screens().size(), 2u);
    auto& world = game.value()->world();
    // The Fel's home: find the first system of species 5.
    entt::entity fel = entt::null;
    std::size_t index = 0, found = 0;
    for (const auto e : world.view<games::star_system_info>()) {
        (void)index;
        if (world.get<games::star_system_info>(e).species == 5)
            fel = e, ++found;
    }
    ASSERT_TRUE(fel != entt::null);
    // A conversation that ends at once, and a stand-in for the fight it opens.
    struct ends_at_once final : games::ui::screen {
        std::string_view name() const override { return "ends_at_once"; }
        games::ui::screen_action update(games::ui::screen_context&) override { return games::ui::screen_action::pop(); }
        void draw(games::ui::screen_context&) override {}
    };
    struct a_fight final : games::ui::screen {
        std::string_view name() const override { return "a_fight"; }
        games::ui::screen_action update(games::ui::screen_context&) override { return games::ui::screen_action::none(); }
        void draw(games::ui::screen_context&) override {}
    };
    int fights = 0;
    const auto player = *world.view<games::player_tag>().begin();
    session.screens().push(std::make_unique<games::screens::system_screen>(
        games::screens::environment{world, game.value()->strings()}, fel,
        [](int) -> std::unique_ptr<games::ui::screen> { return std::make_unique<ends_at_once>(); }, nullptr, nullptr,
        nullptr, [&](int species, entt::entity) -> std::unique_ptr<games::ui::screen> {
            ++fights;
            EXPECT_EQ(species, 5);
            return std::make_unique<a_fight>();
        }));
    ASSERT_EQ(session.screens().size(), 3u);
    world.get<games::variables>(player).values["hostile"] = 2;
    session.tap("key:return"); // TALK
    session.tick();            // it ends at once
    session.tick();            // back at the system
    EXPECT_EQ(fights, 1) << "hostilities open the fight";
    EXPECT_EQ(session.screens().size(), 4u);
    EXPECT_EQ(world.get<games::variables>(player).get("hostile"), 0);

    // A won fight takes the system.
    game.value()->take_system(fel, 5);
    const auto& info = world.get<games::star_system_info>(fel);
    EXPECT_EQ(info.trailer[3], 1);
    EXPECT_EQ(info.kind, 0xFF);
    EXPECT_TRUE(starspeed::testing::is_words(std::string_view(info.name).substr(0, 7), {7, 0xCFCC24015E474214ull})) << info.name;
    EXPECT_EQ(world.get<games::trade::ship_cargo>(player).fuel, games::trade::full_fuel);
}

TEST(lightspeed_slice, the_cicisbeo_s_time_runs_while_their_standing_is_high) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_cicis_time_test");
    ASSERT_TRUE(game) << game.error().message;
    ASSERT_NE(game.value()->start_new_game(1), nullptr);
    auto& world = game.value()->world();
    auto& vars = world.get<games::variables>(*world.view<games::player_tag>().begin()).values;
    vars["time.cicis"] = 0;
    vars["species.3.standing"] = 10;
    games::originals::first_cluster_events(*game.value(), 7);
    EXPECT_EQ(vars["time.cicis"], 0);
    vars["species.3.standing"] = 20;
    games::originals::first_cluster_events(*game.value(), 7);
    EXPECT_EQ(vars["time.cicis"], 7);
}

TEST(lightspeed_slice, the_fel_count_a_contact_when_the_score_has_moved_on_since_the_last_talk) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_contact_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    into_chart(session, *game.value());
    auto& world = game.value()->world();
    entt::entity fel = entt::null;
    for (const auto e : world.view<games::star_system_info>())
        if (world.get<games::star_system_info>(e).species == 5)
            fel = e;
    ASSERT_TRUE(fel != entt::null);
    const auto player = *world.view<games::player_tag>().begin();
    auto& vars = world.get<games::variables>(player).values;
    EXPECT_EQ(vars["fel.last_contact"], -100) << "as a new game of the original has it";
    vars["score.total"] = 60;
    auto* chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
    ASSERT_NE(chart, nullptr);
    ASSERT_TRUE(chart->select(fel));
    world.get<games::location>(player).system = fel; // (already there)
    session.screens().push(game.value()->make_page_here()); // the system
    session.tap("key:return"); // TALK
    EXPECT_NE(dynamic_cast<games::screens::conversation_screen*>(session.screens().top()), nullptr);
    EXPECT_EQ(vars["species.5.contacts"], 1) << "the score has moved on by more than fifty";
    EXPECT_EQ(vars["fel.last_contact"], 60);
}

TEST(lightspeed_slice, the_spindrive_takes_the_ship_to_the_system_burning_fuel_and_time) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_travel_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    into_chart(session, *game.value());
    game.value()->seed_random(1); // (a stream on which the journey meets nobody)
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    const auto home = world.get<games::location>(player).system;
    entt::entity far = entt::null;
    for (const auto e : world.view<games::star_system_info>())
        if (e != home) far = e;
    ASSERT_TRUE(far != entt::null);
    auto* chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
    ASSERT_NE(chart, nullptr);
    ASSERT_TRUE(chart->select(far));
    auto& cargo = world.get<games::trade::ship_cargo>(player);
    const int fuel = cargo.fuel;
    session.tap("key:return");
    EXPECT_EQ(world.get<games::location>(player).system, far);
    EXPECT_LT(cargo.fuel, fuel);
    EXPECT_GT(world.get<games::variables>(player).get("score.total"), 0);
    EXPECT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr)
        << "the ship is in its cockpit near the system on arrival";
    read_by_probe(session, *game.value());
    EXPECT_EQ(session.screens().size(), 3u) << "the probe opens the system";
    // With the tanks empty it will not go.
    session.tap("key:escape"); // back to the chart
    cargo.fuel = 0;
    ASSERT_TRUE(chart->select(home));
    session.tap("key:return");
    EXPECT_EQ(world.get<games::location>(player).system, far);
    EXPECT_EQ(session.screens().size(), 2u);
}

namespace {

/// A game that has flown from home to another system, in the cockpit the drive has led to: the ship
/// flown has a panel broken, which the game's own count of the ship has not heard of. The other
/// system is the one numbered `number`.
struct flown_there {
    static constexpr int broodmaster_home = 1; ///< (its ships are in sight as the drive ends)
    static constexpr int cold_system_2 = 16;   ///< nobody's

    vfs::vfs files;
    std::unique_ptr<games::common::campaign> game;
    std::optional<games::session> session;
    games::screens::combat_screen* cockpit = nullptr;
    entt::entity home = entt::null;

    void fly(const std::string& dir, const char* saves, int number = broodmaster_home) {
        auto src = vfs::directory_source::open(dir);
        ASSERT_TRUE(src);
        files.mount("game", std::move(*src));
        auto made = test_support::load_original(files, starspeed::test_files::temp_root() / saves);
        ASSERT_TRUE(made) << made.error().message;
        game = std::move(*made);
        session.emplace(game->font(), games::ui::default_bindings());
        session->screens().push(game->make_title_screen());
        session->tap("key:return");
        into_chart(*session, *game);
        game->seed_random(1); // (a stream on which the journey meets nobody)
        auto& world = game->world();
        home = world.get<games::location>(*world.view<games::player_tag>().begin()).system;
        entt::entity far = entt::null;
        for (const auto e : world.view<games::star_system_info>())
            if (world.get<games::star_system_info>(e).index == number)
                far = e;
        auto* const chart = dynamic_cast<games::screens::starmap_screen*>(session->screens().top());
        ASSERT_NE(chart, nullptr);
        ASSERT_TRUE(chart->select(far));
        session->tap("key:return");
        let_the_drive_rush(*session);
        cockpit = dynamic_cast<games::screens::combat_screen*>(session->screens().top());
        ASSERT_NE(cockpit, nullptr);
        ASSERT_FALSE(cockpit->driving());
        ASSERT_TRUE(world.get<games::location>(*world.view<games::player_tag>().begin()).system ==
                    far)
            << "nobody was met on the way";
        core::msc_lcg rng;
        const_cast<games::combat::ship_model&>(cockpit->ship_model()).break_panel(rng);
        ASSERT_NE(kept()->panels_broken(), cockpit->ship_model().panels_broken());
    }
    /// The ship as the game itself has it.
    games::combat::ship_holder& kept() {
        return dynamic_cast<games::common::ship_access&>(*game->subsystem("ship")).player_model();
    }
};

} // namespace

TEST(lightspeed_slice, a_script_opens_the_engine_room_of_the_cockpit_the_drive_led_to) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    flown_there there;
    ASSERT_NO_FATAL_FAILURE(there.fly(dir, "starspeed_engine_room_after_drive_test"));
    games::hooks::script_request asked;
    asked.name = "engine_room";
    std::string why;
    auto room = there.game->make_requested(asked, why);
    ASSERT_NE(room, nullptr) << why;
    there.session->screens().push(std::move(room));
    there.session->tick();
    there.session->tap("key:escape");
    ASSERT_EQ(there.session->screens().top(), there.cockpit);
    EXPECT_EQ(there.kept()->panels_broken(), there.cockpit->ship_model().panels_broken())
        << "the room was that of the ship flown";
}

TEST(lightspeed_slice,
     no_engine_room_of_the_games_own_copy_opens_over_the_cockpit_the_drive_led_to) {
    // (As a talk's action opens it, `{open = "engine_room"}`: what was moved there would be lost as
    // the cockpit gives its ship back.)
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    flown_there there;
    ASSERT_NO_FATAL_FAILURE(there.fly(dir, "starspeed_named_room_after_drive_test"));
    EXPECT_EQ(there.game->make_named("engine_room", {}), nullptr);
    there.session->screens().pop();
    EXPECT_NE(there.game->make_named("engine_room", {}), nullptr) << "with no cockpit it opens";
}

TEST(lightspeed_slice,
     a_trade_page_over_the_cockpit_the_drive_led_to_opens_that_ships_engine_room) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    flown_there there;
    ASSERT_NO_FATAL_FAILURE(there.fly(dir, "starspeed_trade_room_after_drive_test"));
    games::hooks::script_request asked;
    asked.name = "trade";
    std::string why;
    auto made = there.game->make_requested(asked, why);
    auto* const page = dynamic_cast<games::screens::original_trade_screen*>(made.get());
    ASSERT_NE(page, nullptr) << why;
    auto& session = *there.session;
    session.screens().push(std::move(made));
    session.tick();
    // (The buttons are deal, clear, the resources, the engine room; no resources, no such button.)
    using games::screens::trade_page;
    const auto& layout = page->page_assets().layout;
    const auto press_engine_room = [&](std::size_t button) {
        const auto& area = layout.buttons[button].area;
        session.feed({input::input_event::kind::pointer,
                      {},
                      false,
                      (area.x0 + area.x1) / 2,
                      (area.y0 + area.y1) / 2});
        session.tick();
        session.tap("mouse:left");
    };
    press_engine_room(3);
    ASSERT_EQ(session.screens().top()->name(), "engine_room");
    session.tick();
    session.tap("key:escape");
    ASSERT_EQ(session.screens().top(), page) << "the player is back on the page";
    EXPECT_EQ(there.kept()->panels_broken(), there.cockpit->ship_model().panels_broken())
        << "the room was that of the ship flown";
}

TEST(lightspeed_slice, a_deal_on_a_trade_page_over_the_cockpit_the_drive_led_to_is_that_ships) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    flown_there there;
    ASSERT_NO_FATAL_FAILURE(there.fly(dir, "starspeed_deal_after_drive_test"));
    games::hooks::script_request asked;
    asked.name = "trade";
    std::string why;
    auto made = there.game->make_requested(asked, why);
    auto* const page = dynamic_cast<games::screens::original_trade_screen*>(made.get());
    ASSERT_NE(page, nullptr) << why;
    auto& session = *there.session;
    session.screens().push(std::move(made));
    session.tick();
    const auto held = [&] {
        auto& world = there.game->world();
        return world.get<games::trade::ship_cargo>(*world.view<games::player_tag>().begin())
            .goods.components;
    };
    const auto before = held();
    // The first thing the species sells is asked for, and paid for with data casings.
    using games::trade::category;
    session.tap("key:right");
    session.tap("key:return");
    ASSERT_EQ(page->session().requested(category::components).size(), 1u);
    session.tap("key:left");
    for (int i = 0; i < 15 && !page->session().acceptable(category::components); ++i)
        session.tap("key:return");
    session.tap("key:a");
    ASSERT_TRUE(page->session().requested(category::components).empty()) << "no deal was made";
    const auto after = held();
    ASSERT_NE(after, before);
    session.tap("key:escape");
    ASSERT_EQ(session.screens().top(), there.cockpit);
    there.cockpit->give_way();
    EXPECT_EQ(held(), after) << "what was bought is kept and what was sold is gone";
}

TEST(lightspeed_slice, a_ship_a_script_moves_is_the_one_the_cockpit_the_drive_led_to_has) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    flown_there there;
    ASSERT_NO_FATAL_FAILURE(there.fly(dir, "starspeed_ship_move_after_drive_test"));
    const auto broken = there.cockpit->ship_model().panels_broken();
    games::hooks::script_request asked;
    asked.what = games::hooks::script_request::kind::move;
    asked.system = there.game->world().get<games::star_system_info>(there.home).index;
    std::string why;
    auto going = there.game->make_requested(asked, why);
    ASSERT_NE(going, nullptr) << why;
    there.session->screens().push(std::move(going));
    there.session->tick();
    EXPECT_EQ(there.kept()->panels_broken(), broken) << "the harm the ship came to goes with it";
}

TEST(lightspeed_slice, a_notice_for_now_shows_at_once_in_the_cockpit_the_drive_led_to) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    flown_there there;
    ASSERT_NO_FATAL_FAILURE(there.fly(dir, "starspeed_notice_after_drive_test"));
    EXPECT_TRUE(there.game->say_notice_now("The gate is closing."));
    EXPECT_EQ(there.cockpit->banner(), "The gate is closing.");
}

namespace {

/// Counts how often the lines of a system's page are asked for.
class counted_lines final : public games::hooks::menu_lines_forward {
public:
    counted_lines(std::unique_ptr<menu_lines> next, int& asked)
        : menu_lines_forward(std::move(next)), asked_(asked) {}
    std::vector<games::hooks::menu_line> below(games::hooks::campaign_view& view,
                                               std::string_view menu) override {
        if (menu == "system_view")
            ++asked_;
        return base().below(view, menu);
    }

private:
    int& asked_;
};

/// How often the added lines are asked for as a script opens the page of the system the ship has
/// flown to, over the cockpit there.
void lines_asked_for(const std::string& dir, const char* saves, int number, int& asked) {
    asked = 0;
    flown_there there;
    ASSERT_NO_FATAL_FAILURE(there.fly(dir, saves, number));
    ASSERT_EQ(there.cockpit->may_fight(), number == flown_there::broodmaster_home);
    there.game->services().decorate<games::hooks::menu_lines>(
        "test.lines",
        [&](std::unique_ptr<games::hooks::menu_lines> next)
            -> std::unique_ptr<games::hooks::menu_lines> {
            return std::make_unique<counted_lines>(std::move(next), asked);
        });
    games::hooks::script_request page;
    page.name = "system_view";
    page.system = number;
    std::string why;
    ASSERT_NE(there.game->make_requested(page, why), nullptr) << why;
}

} // namespace

TEST(lightspeed_slice,
     a_systems_page_has_no_added_lines_with_a_fleet_by_the_cockpit_the_drive_led_to) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    int asked = 0;
    ASSERT_NO_FATAL_FAILURE(
        lines_asked_for(dir, "starspeed_lines_at_peace_test", flown_there::cold_system_2, asked));
    EXPECT_EQ(asked, 1) << "with nobody about the lines are there";
    ASSERT_NO_FATAL_FAILURE(lines_asked_for(dir, "starspeed_lines_by_a_fleet_test",
                                            flown_there::broodmaster_home, asked));
    EXPECT_EQ(asked, 0) << "a fight may come in the cockpit under the page";
}

TEST(lightspeed_slice, the_cockpits_drive_key_goes_where_the_charts_cursor_was_left) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_drive_key_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    into_chart(session, *game.value());
    // The cockpit of a ship adrift, as a saved game gives it.
    const auto file = starspeed::test_files::temp_root() / "starspeed_drive_key_test.json";
    ASSERT_TRUE(game.value()->save_to(file));
    auto cockpit = game.value()->load_from(file);
    ASSERT_TRUE(cockpit) << cockpit.error().message;
    session.screens().pop();
    session.screens().push(std::move(*cockpit));
    let_the_drive_rush(session);
    session.tap("key:n");
    ASSERT_NE(dynamic_cast<games::screens::starmap_screen*>(session.screens().top()), nullptr);
    game.value()->seed_random(1); // (a stream on which the journey meets nobody)
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    const int fuel = world.get<games::trade::ship_cargo>(player).fuel;
    session.tap("key:."); // the cursor to the next star out
    session.tap("key:escape"); // and the chart left, nothing asked of it
    ASSERT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr);
    EXPECT_EQ(world.get<games::trade::ship_cargo>(player).fuel, fuel);
    session.tap("key:s");
    let_the_drive_rush(session);
    EXPECT_LT(world.get<games::trade::ship_cargo>(player).fuel, fuel);
}

TEST(lightspeed_slice, the_dacians_conversation_signs_their_treaty_where_the_original_does) {
    auto c = games::dialog::parse_conversation(
        nlohmann::json::parse(games::dialogs::shipped("dacian2"), nullptr, false));
    ASSERT_TRUE(c) << c.error().message;
    const auto* state = c->find("s15_c1");
    ASSERT_NE(state, nullptr);
    bool signs = false;
    for (const auto& e : state->on_enter)
        signs = signs || (e.variable == "species.12.treaty" && e.value == 1);
    EXPECT_TRUE(signs);
}

TEST(lightspeed_slice, every_action_the_conversations_ask_for_is_known) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_talk_actions_test");
    ASSERT_TRUE(game) << game.error().message;
    ASSERT_NE(game.value()->start_new_game(1), nullptr);
    starspeed::testing::expect_every_action_known(*game.value(), "lightspeed");
}

TEST(lightspeed_slice, what_a_talk_writes_of_a_system_is_carried_to_the_cluster) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_talk_systems_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    into_chart(session, *game.value());
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    const auto system = games::systems_in_file_order(world).at(3);
    world.get<games::star_system_info>(system).trailer[1] = 0;
    // Written as a talk writes it, and carried out as the talk opens.
    world.get_or_emplace<games::variables>(player).values["system.3.visited"] = 1;
    auto talk = game.value()->meet(2, 1);
    ASSERT_NE(talk, nullptr);
    EXPECT_EQ(world.get<games::star_system_info>(system).trailer[1], 1);
    EXPECT_FALSE(world.get<games::variables>(player).values.contains("system.3.visited"));

    // A game saved with such a variable still in it (by a version that left them) loads without
    // carrying it out.
    world.get<games::star_system_info>(system).trailer[1] = 0;
    world.get<games::variables>(player).values["system.3.visited"] = 1;
    ASSERT_TRUE(game.value()->save_game());
    ASSERT_TRUE(game.value()->load_game());
    auto& loaded = game.value()->world();
    EXPECT_EQ(
        loaded.get<games::star_system_info>(games::systems_in_file_order(loaded).at(3)).trailer[1],
        0);
    EXPECT_FALSE(loaded.get<games::variables>(*loaded.view<games::player_tag>().begin())
                     .values.contains("system.3.visited"));
}

TEST(lightspeed_slice, the_dignee_sign_their_treaty_in_the_offer_made_at_their_system) {
    auto c = games::dialog::parse_conversation(
        nlohmann::json::parse(games::dialogs::shipped("dignee2"), nullptr, false));
    ASSERT_TRUE(c) << c.error().message;
    const auto* pick = c->find("s9");
    ASSERT_NE(pick, nullptr);
    ASSERT_FALSE(pick->branches.empty());
    const auto* offer = c->find("s9_home");
    ASSERT_NE(offer, nullptr);
    EXPECT_EQ(offer->node, 8);
    bool signs = false;
    for (const auto& e : offer->choices[0].effects)
        signs = signs || (e.variable == "species.13.treaty" && e.value == 1);
    EXPECT_TRUE(signs);
    EXPECT_EQ(c->world_inputs, (std::vector<std::string>{"system.row", "species_color.0"}));
}

TEST(lightspeed_slice, a_journey_can_meet_a_ship_that_attacks_or_one_the_player_may_attack) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    int arrived = 0, offered = 0, attacked = 0, fought = 0;
    for (std::uint32_t seed = 1; seed <= 60 && (!offered || !attacked || !arrived || !fought); ++seed) {
        auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                           "starspeed_meet_slice_test");
        ASSERT_TRUE(game) << game.error().message;
        game.value()->seed_random(seed);
        games::session session(game.value()->font(), games::ui::default_bindings());
        session.screens().push(game.value()->make_title_screen());
        session.tap("key:return");
    into_chart(session, *game.value());
        auto& world = game.value()->world();
        const auto player = *world.view<games::player_tag>().begin();
        const auto home = world.get<games::location>(player).system;
        entt::entity far = entt::null;
        int best = 0;
        for (const auto e : world.view<games::star_system_info>()) {
            const auto& a = world.get<games::star_system_info>(home);
            const auto& b = world.get<games::star_system_info>(e);
            const int d = games::common::system_distance(b.x - a.x, b.y - a.y, b.z - a.z);
            if (d > best) best = d, far = e;
        }
        auto* chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
        ASSERT_NE(chart, nullptr);
        ASSERT_TRUE(chart->select(far));
        session.tap("key:return");
        let_the_drive_rush(session);
        auto* top = session.screens().top();
        auto* cockpit = dynamic_cast<games::screens::combat_screen*>(top);
        if (cockpit && !cockpit->passing() && world.get<games::location>(player).system != entt::null) {
            ++arrived;
            EXPECT_EQ(world.get<games::location>(player).system, far);
            continue;
        }
        // Met someone on the way: the ship is in space.
        EXPECT_TRUE(world.get<games::location>(player).system == entt::null);
        if (auto* passing = dynamic_cast<games::screens::combat_screen*>(top); passing && passing->passing()) {
            // The other fleet goes by, seen from the cockpit.
            EXPECT_TRUE(starspeed::testing::is_words(std::string_view(passing->banner()).substr(0, 9), {9, 0x73C5B640BB74C342ull})) << passing->banner();
            ++offered;
            session.tap("key:return"); // attack it
        } else {
            ++attacked;
        }
        auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        ASSERT_NE(fight, nullptr);
        EXPECT_TRUE(starspeed::testing::has_words(fight->banner(), {9, 0xB9842AE2B6158E43ull})) << fight->banner();
        ++fought;
    }
    EXPECT_GT(arrived, 0);
    EXPECT_GT(offered, 0);
    EXPECT_GT(attacked, 0);
    EXPECT_GT(fought, 0);
}

TEST(lightspeed_slice, a_ship_that_runs_dry_on_a_journey_is_stranded_and_the_escape_pod_brings_it_home) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_pod_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    into_chart(session, *game.value());
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    const auto home = world.get<games::location>(player).system;
    entt::entity far = entt::null;
    int best = 0;
    for (const auto e : world.view<games::star_system_info>()) {
        const auto& a = world.get<games::star_system_info>(home);
        const auto& b = world.get<games::star_system_info>(e);
        const int d = games::common::system_distance(b.x - a.x, b.y - a.y, b.z - a.z);
        if (d > best) best = d, far = e;
    }
    auto* chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
    ASSERT_NE(chart, nullptr);
    auto& cargo = world.get<games::trade::ship_cargo>(player);
    cargo.fuel = 20; // not enough for the farthest system
    ASSERT_TRUE(chart->select(far));
    session.tap("key:return");
    let_the_drive_rush(session);
    // Stranded (an encounter on the way may come first; the seed here lets the ship fly).
    // Adrift: the cockpit in open space says so; the pod is there (Shift and Escape).
    auto* adrift = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(adrift, nullptr);
    if (!starspeed::testing::has_words(adrift->banner(), {11, 0x32395A0F1267D364ull}))
        GTEST_SKIP() << "met someone on the way with this seed";
    EXPECT_EQ(cargo.fuel, 0);
    EXPECT_TRUE(world.get<games::location>(player).system == entt::null);
    const auto score = world.get<games::variables>(player).get("score.total");
    const auto since_home = world.get<games::variables>(player).get("time.since_home");
    EXPECT_GT(since_home, 0);
    session.feed({input::input_event::kind::button, "key:left_shift", true, 0, 0});
    session.tap("key:escape");
    session.feed({input::input_event::kind::button, "key:left_shift", false, 0, 0});
    for (int i = 0; i < 2000 && dynamic_cast<games::screens::combat_screen*>(session.screens().top()); ++i)
        session.tick();
    EXPECT_EQ(world.get<games::location>(player).system, home);
    EXPECT_EQ(cargo.fuel, games::trade::full_fuel);
    EXPECT_EQ(world.get<games::variables>(player).get("score.total"), score - since_home + 2000);
}

TEST(lightspeed_slice, the_escape_pod_in_a_fight_takes_the_player_home_to_a_new_ship) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_pod_fight_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    starspeed::testing::leave_menu(session);
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    const auto home = world.get<games::location>(player).system;
    entt::entity elsewhere = entt::null;
    for (const auto e : world.view<games::star_system_info>())
        if (e != home) elsewhere = e;
    world.get<games::location>(player).system = elsewhere;
    world.get<games::trade::ship_cargo>(player).fuel = 100;
    auto fight = game.value()->make_combat(2, 2);
    ASSERT_NE(fight, nullptr);
    session.screens().push(std::move(fight));
    const auto size = session.screens().size();
    session.feed({input::input_event::kind::button, "key:left_shift", true, 0, 0});
    session.tap("key:escape");
    session.feed({input::input_event::kind::button, "key:left_shift", false, 0, 0});
    EXPECT_EQ(session.screens().size(), size) << "the pod flies a while before the fight is left";
    // On the pod's way only the stars are in its view (ships are drawn in the colours from 192 on).
    int ship_pixels = 0, star_pixels = 0, frames_looked_at = 0;
    for (int i = 0; i < 2000 && dynamic_cast<games::screens::combat_screen*>(session.screens().top()); ++i) {
        session.tick();
        if (i < 200 || i % 25 != 0 || !dynamic_cast<games::screens::combat_screen*>(session.screens().top()))
            continue;
        const auto& frame = session.draw();
        ++frames_looked_at;
        for (int at = 0; at < 320 * 0x72; ++at) {
            ship_pixels += frame.pixels[static_cast<std::size_t>(at)] >= 192;
            star_pixels += frame.pixels[static_cast<std::size_t>(at)] != 0;
        }
    }
    EXPECT_GT(frames_looked_at, 10);
    EXPECT_GT(star_pixels, 0);
    EXPECT_EQ(ship_pixels, 0);
    // (The way ends at the home base: the docking takes the fight's place.)
    EXPECT_EQ(session.screens().size(), size);
    EXPECT_EQ(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr);
    EXPECT_EQ(world.get<games::location>(player).system, home);
    EXPECT_EQ(world.get<games::trade::ship_cargo>(player).fuel, games::trade::full_fuel);
    EXPECT_EQ(world.get<games::variables>(player).get("score.total"), 2000);
}

TEST(lightspeed_slice, the_pod_home_tells_the_fights_end_the_pod_home_and_the_bay_once_each) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    ext::event_bus bus;
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_pod_moments_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    namespace hooks = games::hooks;
    std::vector<std::string> told;
    bus.subscribe<hooks::fight_ended>(
        [&](hooks::fight_ended& e) { told.push_back("fight_ended " + std::string(e.outcome)); });
    bus.subscribe<hooks::ship_lost>([&](hooks::ship_lost&) { told.push_back("ship_lost"); });
    bus.subscribe<hooks::docked>([&](hooks::docked& e) {
        told.push_back("docked " + std::to_string(e.system) + " " + e.body);
    });
    bus.subscribe<hooks::undocked>([&](hooks::undocked& e) {
        told.push_back("undocked " + std::to_string(e.system) + " " + e.body);
    });
    bus.subscribe<hooks::cockpit_opened>([&](hooks::cockpit_opened& e) {
        told.push_back("cockpit_opened " + std::to_string(e.system));
    });
    game.value()->use_events(bus);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    starspeed::testing::leave_menu(session);
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    const auto home = world.get<games::location>(player).system;
    const int home_place = world.get<games::star_system_info>(home).index;
    entt::entity elsewhere = entt::null;
    for (const auto e : world.view<games::star_system_info>())
        if (e != home)
            elsewhere = e;
    world.get<games::location>(player).system = elsewhere;
    auto fight = game.value()->make_combat(2, 2);
    ASSERT_NE(fight, nullptr);
    session.screens().push(std::move(fight));
    bool started = false;
    bus.subscribe<hooks::fight_started>([&](hooks::fight_started&) { started = true; });
    for (int i = 0; i < 4000 && !started; ++i)
        session.tick(); // (until the shooting has begun)
    ASSERT_TRUE(started);
    told.clear();
    session.feed({input::input_event::kind::button, "key:left_shift", true, 0, 0});
    session.tap("key:escape");
    session.feed({input::input_event::kind::button, "key:left_shift", false, 0, 0});
    // The pod's way, then the docking at home, then the cockpit that leaves the bay.
    for (int i = 0;
         i < 20000 && std::ranges::count(told, "cockpit_opened " + std::to_string(home_place)) == 0;
         ++i) {
        session.tick();
        // (Keys move the bay's pictures on.)
        if (i % 50 == 49 && !dynamic_cast<games::screens::combat_screen*>(session.screens().top()))
            session.tap("key:space");
    }
    const auto at = std::to_string(home_place);
    EXPECT_EQ(told, (std::vector<std::string>{
                        "fight_ended lost", "ship_lost", "docked " + at + " sys.bay",
                        "undocked " + at + " sys.bay", "cockpit_opened " + at}));
}

TEST(lightspeed_slice, the_probe_key_in_a_fight_launches_a_probe_and_the_fight_goes_on) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_probe_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    auto fight = game.value()->make_combat(2, 2);
    ASSERT_NE(fight, nullptr);
    session.screens().push(std::move(fight));
    const auto size = session.screens().size();
    session.tap("key:p");
    for (int i = 0; i < 400; ++i)
        session.tick();
    EXPECT_EQ(session.screens().size(), size) << "the probe is no way out of a fight";
}

// The probe at a system with a species opens the conversation (the original's probe handler asks for
// the species' dialog while no enemy is out), not a fight; leaving it brings the ship back to its
// cockpit.
TEST(lightspeed_slice, the_probe_at_a_system_with_a_species_opens_its_conversation_and_leaving_it_returns_to_the_cockpit) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_contact_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    starspeed::testing::leave_menu(session);
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    entt::entity site = entt::null;
    for (const auto e : world.view<games::star_system_info>()) {
        const auto& info = world.get<games::star_system_info>(e);
        if (info.species == 2 && info.trailer[3] == 0)
            site = e;
    }
    ASSERT_TRUE(site != entt::null);
    world.get<games::location>(player).system = site;
    auto cockpit = game.value()->make_combat(2, 2, false, site, true);
    ASSERT_NE(cockpit, nullptr);
    session.screens().push(std::move(cockpit));
    const auto size = session.screens().size();
    session.tap("key:p");
    bool opened = false;
    for (int i = 0; i < 600 && !opened; ++i) {
        session.tick();
        opened = !dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    }
    ASSERT_TRUE(opened) << "the probe's time is up and the conversation opens";
    EXPECT_EQ(session.screens().size(), size) << "it takes the cockpit's place";
    shot(session, "contact_0");
    // Whatever the first screen offers, the last choice leaves: pick it until the cockpit is back.
    for (int i = 0; i < 40 && !dynamic_cast<games::screens::combat_screen*>(session.screens().top()); ++i) {
        static const char* const moves[] = {"key:right", "key:down", "key:down", "key:left", "key:up"};
        session.tap(moves[i % 5]);
        session.tap("key:return");
        for (int j = 0; j < 12; ++j)
            session.tick();
    }
    EXPECT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr)
        << "leaving the conversation returns to the cockpit";
}

// The hail key is the hail only in a game with journey meetings: in the original game it does
// nothing at a system with people (the probe key is the hail there), whatever the key is bound to.
TEST(lightspeed_slice, the_hail_key_does_nothing_at_a_system_with_people_in_the_original_game) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_hail_key_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    starspeed::testing::leave_menu(session);
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    entt::entity site = entt::null;
    for (const auto e : world.view<games::star_system_info>()) {
        const auto& info = world.get<games::star_system_info>(e);
        if (info.species == 2 && info.trailer[3] == 0)
            site = e;
    }
    ASSERT_TRUE(site != entt::null);
    world.get<games::location>(player).system = site;
    auto cockpit = game.value()->make_combat(2, 2, false, site, true);
    ASSERT_NE(cockpit, nullptr);
    auto* const top = dynamic_cast<games::screens::combat_screen*>(cockpit.get());
    ASSERT_NE(top, nullptr);
    session.screens().push(std::move(cockpit));
    const auto size = session.screens().size();
    for (int i = 0; i < 30; ++i)
        session.tick();
    const auto banner = top->banner();
    session.tap("key:o");
    for (int i = 0; i < 600; ++i)
        session.tick();
    EXPECT_EQ(session.screens().size(), size) << "no conversation opens";
    EXPECT_EQ(session.screens().top(), top);
    EXPECT_EQ(top->banner(), banner) << "nothing is said";
}

// A species with no talk answers the probe with nothing: the cockpit stays (no engine-made page).
TEST(lightspeed_slice, the_probe_at_a_species_with_no_talk_gets_no_reply) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_noreply_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    starspeed::testing::leave_menu(session);
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    entt::entity site = entt::null;
    for (const auto e : world.view<games::star_system_info>())
        if (world.get<games::star_system_info>(e).trailer[3] == 0)
            site = e;
    ASSERT_TRUE(site != entt::null);
    world.get<games::star_system_info>(site).species = 60; // (a species nobody talks to)
    ASSERT_EQ(game.value()->meet(60, 1), nullptr);
    world.get<games::location>(player).system = site;
    session.screens().push(game.value()->make_combat(2, 2, false, site, true));
    const auto size = session.screens().size();
    session.tap("key:p");
    for (int i = 0; i < 600; ++i)
        session.tick();
    EXPECT_EQ(session.screens().size(), size);
    EXPECT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr);
}

// Lightspeed's conversations are drawn as the original's translator display too, and their choices
// are reached with its keys.
TEST(lightspeed_slice, the_species_conversations_are_the_translator_display) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_translator_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    int shown = 0;
    for (int species = 2; species <= 20; ++species) {
        auto talk = game.value()->meet(species, 1);
        if (!talk)
            continue;
        auto* convo = dynamic_cast<games::screens::conversation_screen*>(talk.get());
        ASSERT_NE(convo, nullptr);
        EXPECT_TRUE(convo->has_translator()) << "species " << species;
        session.screens().push(std::move(talk));
        for (int i = 0; i < 30; ++i)
            session.tick();
        const auto& frame = session.draw();
        // The words are in the window (the original's text colour, 10, is in it).
        bool words = false;
        for (int y = 0x6f; y < 0x6f + 0x3d && !words; ++y)
            for (int x = 0x3f; x < 0x3f + 0xf8; ++x)
                if (frame.pixels[static_cast<std::size_t>(y * 320 + x)] == 10)
                    words = true;
        EXPECT_TRUE(words) << "species " << species;
        session.tap("key:escape");
        session.screens().pop();
        ++shown;
    }
    EXPECT_GT(shown, 0);
}

TEST(lightspeed_slice, the_probe_at_an_empty_system_shows_its_information_where_the_mine_key_mines) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_mine_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    starspeed::testing::leave_menu(session);
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    // An empty system with a deposit not yet mined.
    entt::entity site = entt::null;
    std::size_t planet = 0;
    for (const auto e : world.view<games::star_system_info, games::system_deposits>()) {
        if (world.get<games::star_system_info>(e).species != 0)
            continue;
        const auto& slots = world.get<games::system_deposits>(e).slots;
        for (std::size_t i = 0; i < slots.size() && site == entt::null; ++i)
            if (slots[i] != 0xFF && slots[i] < 0x10)
                site = e, planet = i + 1;
    }
    if (site == entt::null)
        GTEST_SKIP() << "no empty system with a deposit";
    world.get<games::location>(player).system = site;
    world.get<games::star_system_info>(site).trailer[1] = 1;
    auto cockpit = game.value()->make_combat(2, 2, false, site, true);
    ASSERT_NE(cockpit, nullptr);
    session.screens().push(std::move(cockpit));
    const auto size = session.screens().size();
    session.tap("key:p");
    for (int i = 0; i < 600 && session.screens().size() == size; ++i)
        session.tick();
    auto* chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
    ASSERT_NE(chart, nullptr) << "the probe opens the chart over the cockpit";
    EXPECT_TRUE(chart->informing());
    EXPECT_NE(world.get<games::star_system_info>(site).trailer[2], 0) << "and the system is surveyed";
    int before = 0;
    for (const auto r : world.get<games::trade::ship_cargo>(player).goods.resources) before += r;
    for (std::size_t i = 0; i < planet; ++i)
        session.tap("key:.");
    session.tap("key:m");
    int after = 0;
    for (const auto r : world.get<games::trade::ship_cargo>(player).goods.resources) after += r;
    const auto deposit = world.get<games::system_deposits>(site).slots[planet - 1];
    EXPECT_GE(deposit, 0x10) << "the deposit is claimed";
    EXPECT_GE(after, before);
    session.tap("key:escape"); // out of the information, to the chart
    session.tap("key:escape"); // and out of the chart
    EXPECT_EQ(session.screens().size(), size) << "back in the cockpit";
}

TEST(lightspeed_slice, a_saved_game_keeps_the_ship_and_where_it_is_between_systems) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_ship_save_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    ASSERT_TRUE(game.value()->save_game());
    std::ifstream in(game.value()->save_path());
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const auto doc = nlohmann::json::parse(text, nullptr, false);
    ASSERT_TRUE(doc.contains("ship"));
    EXPECT_EQ(doc["ship"]["space"].size(), 3u);
    EXPECT_FALSE(doc["ship"]["raw"].empty());
    ASSERT_EQ(doc["ship"]["flash"].size(), 8u);
    {   // The engine room's lit places are kept: one lit in the file comes out lit in the original's format.
        auto edited = doc;
        edited["ship"]["flash"][2] = 3;
        std::ofstream(game.value()->save_path()) << edited.dump();
    }
    auto again = test_support::load_original(files, save_dir);
    ASSERT_TRUE(again);
    ASSERT_TRUE(again.value()->load_game());
    const fs::path out = save_dir / "LIT.SAV";
    ASSERT_TRUE(again.value()->export_original_save(out));
    std::ifstream f(out, std::ios::binary);
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto parsed = formats::parse_sav(bytes);
    ASSERT_TRUE(parsed);
    EXPECT_EQ(parsed->word(formats::original_save::eight_words, 2), 3);
}

// The information page of the first system made an empty one of the planet class 1, as the original's
// chart was set (a frame of it is compared by hand: STARSPEED_SHOTS).
TEST(lightspeed_slice, the_information_page_shows_the_star_then_the_planets) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_info_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    starspeed::testing::leave_menu(session);
    auto& world = game.value()->world();
    const auto in_file_order = games::systems_in_file_order(world);
    const auto first = in_file_order.front();
    auto& info = world.get<games::star_system_info>(first);
    info.species = 0;
    // (The planets come from the per-system state the class names: the second system's.)
    world.get<games::system_state>(first) = world.get<games::system_state>(in_file_order[1]);
    info.trailer[1] = info.trailer[2] = 1;
    auto chart = game.value()->make_chart();
    auto* map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
    ASSERT_NE(map, nullptr);
    map->show_information(first);
    session.screens().push(std::move(chart));
    for (int i = 0; i < 60; ++i)
        session.tick();
    shot(session, "info_star");
    session.tap("key:right");
    for (int i = 0; i < 60; ++i)
        session.tick();
    EXPECT_EQ(map->body(), 1);
    shot(session, "info_planet_1");
}

TEST(lightspeed_slice, the_status_key_in_the_cockpit_shows_the_cluster_page_and_a_key_closes_it) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_status_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    auto cockpit = game.value()->make_combat(2, 2, false, entt::null, true);
    ASSERT_NE(cockpit, nullptr);
    session.screens().push(std::move(cockpit));
    const auto size = session.screens().size();
    session.tap("key:c");
    ASSERT_EQ(session.screens().size(), size + 1) << "the status page opens over the cockpit";
    session.tick();
    shot(session, "status_page");
    session.tap("key:space");
    EXPECT_EQ(session.screens().size(), size) << "and a key closes it";
    // With some of the hold's resources found, two mining pods left and some time gone.
    for (const auto e : game.value()->world().view<games::trade::ship_cargo>()) {
        auto& resources = game.value()->world().get<games::trade::ship_cargo>(e).goods.resources;
        resources[0] = 3, resources[1] = 1, resources[2] = 10, resources[3] = 0;
    }
    for (const auto e : game.value()->world().view<games::variables>())
        game.value()->world().get<games::variables>(e).values["score.total"] = 1234;
    for (const auto e : game.value()->world().view<games::trade::ship_cargo>())
        game.value()->world().get_or_emplace<games::survey::mining_hold>(e).pods = 2;
    session.tap("key:c");
    session.tick();
    shot(session, "status_page_found");
    session.tap("key:space");
    // And a colony settled.
    for (const auto e : game.value()->world().view<games::system_deposits>()) {
        game.value()->world().get<games::system_deposits>(e).slots[0] = 0x14;
        break;
    }
    session.tap("key:c");
    session.tick();
    shot(session, "status_page_colony");
    session.tap("key:space");
}

TEST(lightspeed_slice, the_menu_is_the_cockpit_and_practice_combat_asks_which_alien_and_the_pause_leaves_the_fight) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_picker_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    ASSERT_NE(dynamic_cast<games::screens::cockpit_menu_screen*>(session.screens().top()), nullptr);
    session.tick();
    shot(session, "menu_options");
    for (int i = 0; i < 3; ++i)
        session.tap("key:down");
    session.tap("key:return"); // practice combat
    ASSERT_EQ(session.screens().size(), 2u);
    session.tick();
    shot(session, "menu_alien");
    session.tap("key:down");   // the second species
    session.tap("key:return");
    ASSERT_EQ(session.screens().size(), 2u) << "the picker gives way to the fight";
    ASSERT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr);
    auto* fight = session.screens().top();
    for (int i = 0; i < 20; ++i)
        session.tick();
    // Escape pauses, with Shift too (the pod's key, which left a practice fight in the original).
    for (const bool shift : {false, true}) {
        if (shift)
            session.feed({input::input_event::kind::button, "key:left_shift", true, 0, 0});
        session.tap("key:escape");
        if (shift)
            session.feed({input::input_event::kind::button, "key:left_shift", false, 0, 0});
        session.tick();
        auto* pause = dynamic_cast<games::screens::cockpit_menu_screen*>(session.screens().top());
        ASSERT_NE(pause, nullptr);
        ASSERT_TRUE(pause->is_pause());
        shot(session, "pause_practice");
        session.tap("key:return"); // Resume
        session.tick();
        ASSERT_EQ(session.screens().top(), fight);
    }
    session.tap("key:escape");
    session.tick();
    session.tap("key:down"); // Leave practice
    session.tick();
    session.tap("key:return");
    session.tick();
    session.tick();
    EXPECT_EQ(session.screens().size(), 1u) << "back to the menu";
}

TEST(lightspeed_slice, the_load_dialog_lists_saved_games_takes_a_name_and_says_when_it_cannot_open_one) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_dialog_slice_test";
    fs::remove_all(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    struct shots final : audio::sound_driver {
        int main_gun = 0;
        void play(int effect, int) override { main_gun += effect == 6; }
        void stop() override {}
        void tick() override {}
    } heard;
    audio::cue_player player(game.value()->data().cues, heard);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.set_sound(&player);
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return"); // a new game, which is saved under a name from the cockpit
    into_chart(session, *game.value());
    ASSERT_TRUE(game.value()->save_to(game.value()->save_file_named("first")));
    ASSERT_EQ(game.value()->saved_names().size(), 1u);
    session.tap("key:escape"); // back to the menu
    ASSERT_EQ(session.screens().size(), 1u);
    session.tap("key:down");
    session.tap("key:down");
    session.tap("key:return"); // load saved game: the dialog
    ASSERT_EQ(session.screens().size(), 2u);
    auto* dialog = dynamic_cast<games::screens::file_dialog_screen*>(session.screens().top());
    ASSERT_NE(dialog, nullptr);
    session.tick();
    shot(session, "load_dialog");
    session.tap("key:x");
    session.tap("key:y");
    EXPECT_EQ(dialog->typed(), "XY");
    session.tap("key:return"); // a name that is not there
    ASSERT_EQ(session.screens().size(), 2u) << "the error stays";
    session.tap("key:space");  // a key, and it begins again
    EXPECT_EQ(dialog->typed(), "");
    // The file chosen from the list, the key held on into the loaded game: no shot.
    session.feed({input::input_event::kind::button, "key:return", true, 0, 0});
    session.tick();
    starspeed::testing::leave_menu(session);
    for (int i = 0; i < 60; ++i)
        session.tick();
    EXPECT_EQ(session.screens().size(), 2u) << "the dialog gives way to the loaded game";
    EXPECT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr) << "the cockpit";
    EXPECT_EQ(heard.main_gun, 0);
}

TEST(lightspeed_slice, the_chart_over_a_fight_chooses_where_the_spindrive_goes_and_is_refused_while_the_enemy_fights) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_nav_fight_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    starspeed::testing::leave_menu(session);
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    const auto here = world.get<games::location>(player).system;
    world.get<games::trade::ship_cargo>(player).fuel = games::trade::full_fuel;
    entt::entity there = entt::null;
    for (const auto e : world.view<games::star_system_info>())
        if (e != here) there = e;
    const auto size = session.screens().size();
    // In the approach (nobody fights yet) the spindrive is allowed.
    session.screens().push(game.value()->make_combat(2, 2, true));
    session.tap("key:n");
    auto* chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
    ASSERT_NE(chart, nullptr) << "Navigate opens the chart over the fight";
    session.tap("key:escape");
    EXPECT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr)
        << "and Escape goes back to it";
    session.tap("key:n");
    chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
    ASSERT_NE(chart, nullptr);
    ASSERT_TRUE(chart->select(there));
    session.tap("key:s");
    for (int i = 0; i < 10 && dynamic_cast<games::screens::combat_screen*>(session.screens().top()) == nullptr &&
                    dynamic_cast<games::screens::starmap_screen*>(session.screens().top()) != nullptr; ++i)
        session.tick();
    EXPECT_EQ(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr);
    EXPECT_EQ(dynamic_cast<games::screens::starmap_screen*>(session.screens().top()), nullptr)
        << "the fight and the chart are both left for the journey";
    (void)size;
}

TEST(lightspeed_slice, the_emergency_spindrive_leaves_a_fight_for_the_chosen_system_at_a_cost) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    bool done = false;
    for (std::uint32_t seed = 1; seed <= 80 && !done; ++seed) {
        auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                           "starspeed_emergency_slice_test");
        ASSERT_TRUE(game) << game.error().message;
        game.value()->seed_random(seed);
        games::session session(game.value()->font(), games::ui::default_bindings());
        session.screens().push(game.value()->make_title_screen());
        session.tap("key:return");
    into_chart(session, *game.value());
        auto& world = game.value()->world();
        const auto player = *world.view<games::player_tag>().begin();
        const auto home = world.get<games::location>(player).system;
        entt::entity far = entt::null;
        int best = 0;
        for (const auto e : world.view<games::star_system_info>()) {
            const auto& a = world.get<games::star_system_info>(home);
            const auto& b = world.get<games::star_system_info>(e);
            const int d = games::common::system_distance(b.x - a.x, b.y - a.y, b.z - a.z);
            if (d > best) best = d, far = e;
        }
        auto* chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
        ASSERT_NE(chart, nullptr);
        ASSERT_TRUE(chart->select(far));
        session.tap("key:return");
        let_the_drive_rush(session);
        auto* met = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        if (!met || !starspeed::testing::has_words(met->banner(), {9, 0xB9842AE2B6158E43ull}))
            continue;
        let_the_drive_rush(session);
        done = true;
        const auto size = session.screens().size();
        session.feed({input::input_event::kind::button, "key:left_alt", true, 0, 0});
        session.tap("key:s"); // the emergency spindrive (Alt and S)
        session.feed({input::input_event::kind::button, "key:left_alt", false, 0, 0});
        session.tick();
        auto* lost = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        ASSERT_NE(lost, nullptr);
        EXPECT_TRUE(starspeed::testing::has_words(lost->banner(), {15, 0xDD92C7742E5E4B79ull})) << lost->banner();
        EXPECT_EQ(session.screens().size(), size);
        EXPECT_EQ(world.get<games::variables>(player).get("escape_cost"), 0x18 + 6);
        const auto fuel = world.get<games::trade::ship_cargo>(player).fuel;
        for (int i = 0; i < 10 * 35 + 2; ++i) // the ten hits, and on to the system (or the next meeting)
            session.tick();
        let_the_drive_rush(session);
        EXPECT_LE(world.get<games::trade::ship_cargo>(player).fuel, fuel);
        EXPECT_FALSE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()) == nullptr &&
                     dynamic_cast<games::screens::system_screen*>(session.screens().top()) == nullptr);
    }
    EXPECT_TRUE(done) << "no seed met an attacker";

    // With nowhere chosen to go it will not do.
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_emergency_slice_test");
    ASSERT_TRUE(game);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    session.screens().push(game.value()->make_combat(2, 2));
    const auto size = session.screens().size();
    session.feed({input::input_event::kind::button, "key:left_alt", true, 0, 0});
    session.tap("key:s");
    session.feed({input::input_event::kind::button, "key:left_alt", false, 0, 0});
    EXPECT_EQ(session.screens().size(), size);
    EXPECT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr);
    // The ship's top speed is what its engines give.
    const auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    EXPECT_EQ(fight->sim().dos()->world_ref().objects[0].top_speed, fight->ship().power_capacity());
    // A long sweep of the mouse turns the ship no further in a frame than a share of what it can turn.
    const int heading = fight->sim().dos()->world_ref().objects[0].heading;
    session.feed({input::input_event::kind::pointer, {}, false, 10, 100});
    ASSERT_TRUE(session.tick());
    session.feed({input::input_event::kind::pointer, {}, false, 300, 100});
    for (int i = 0; i < 40; ++i)
        ASSERT_TRUE(session.tick());
    const int turned = std::abs(
        static_cast<std::int16_t>(fight->sim().dos()->world_ref().objects[0].heading - heading));
    EXPECT_GT(turned, 0x40);
    EXPECT_LE(turned, 0x120); // (two frames' shares at the most: the sweeps may fall in different frames)
    // A steering key turns the ship for one frame, however long it is held without repeating.
    const int before_key = fight->sim().dos()->world_ref().objects[0].heading;
    session.feed({input::input_event::kind::button, "key:left", true, 0, 0});
    for (int i = 0; i < 20; ++i)
        ASSERT_TRUE(session.tick());
    const int by_press =
        static_cast<std::int16_t>(fight->sim().dos()->world_ref().objects[0].heading - before_key);
    EXPECT_NE(by_press, 0);
    EXPECT_LE(std::abs(by_press), 0x90); // (a fifteenth of the 0x800 the ship turns in a second)
    for (int i = 0; i < 20; ++i)
        ASSERT_TRUE(session.tick());
    EXPECT_EQ(
        static_cast<std::int16_t>(fight->sim().dos()->world_ref().objects[0].heading - before_key),
        by_press);
    session.feed({input::input_event::kind::button, "key:left", true, 0, 0, true}); // (the key repeats)
    for (int i = 0; i < 20; ++i)
        ASSERT_TRUE(session.tick());
    EXPECT_GT(std::abs(static_cast<std::int16_t>(
                  fight->sim().dos()->world_ref().objects[0].heading - before_key)),
              std::abs(by_press));
    session.feed({input::input_event::kind::button, "key:left", false, 0, 0});
    // A throttle key held goes on working as it repeats, and Home puts the ship back at the middle, standing.
    {
        session.tap("key:_");
        session.feed({input::input_event::kind::button, "key:=", true, 0, 0});
        ASSERT_TRUE(session.tick());
        const auto once = fight->throttle();
        for (int i = 0; i < 8; ++i)
            ASSERT_TRUE(session.tick());
        EXPECT_EQ(fight->throttle(), once) << "held without repeating";
        session.feed({input::input_event::kind::button, "key:=", true, 0, 0, true});
        ASSERT_TRUE(session.tick());
        EXPECT_GT(fight->throttle(), once);
        session.feed({input::input_event::kind::button, "key:=", false, 0, 0});
        session.tap("key:home");
        EXPECT_EQ(fight->sim().dos()->world_ref().objects[0].speed, 0);
        EXPECT_EQ(fight->sim().dos()->world_ref().objects[0].x, 0);
    }
    // Alt-Z says ten times the frames in a second.
    session.feed({input::input_event::kind::button, "key:left_alt", true, 0, 0});
    session.tap("key:z");
    session.feed({input::input_event::kind::button, "key:left_alt", false, 0, 0});
    EXPECT_TRUE(starspeed::testing::is_words(fight->banner(), {20, 0x65363B9F45229868ull})) << fight->banner();
    // Alt-D steps the graphics detail down, and round again to the most.
    for (const int want : {2, 1, 3}) {
        session.feed({input::input_event::kind::button, "key:left_alt", true, 0, 0});
        session.tap("key:d");
        session.feed({input::input_event::kind::button, "key:left_alt", false, 0, 0});
        EXPECT_EQ(fight->detail(), want);
        EXPECT_TRUE(starspeed::testing::is_words(std::string_view(fight->banner()).substr(0, 13), {13, 0x6DAB1C2350821C66ull}));
        EXPECT_EQ(fight->banner().substr(13), games::screens::detail_name(want));
        for (int i = 0; i < 20; ++i)
            ASSERT_TRUE(session.tick());
    }
    // The engine room opens over the cockpit, in a fight as well, and gives the cockpit back.
    session.tap("key:e");
    EXPECT_NE(dynamic_cast<games::screens::engine_room_screen*>(session.screens().top()), nullptr);
    session.tap("key:escape");
    EXPECT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr);
}

// A fire key still held as a page over the cockpit closes (Enter after a saved game's name) is not a shot.
TEST(lightspeed_slice, a_fire_key_held_while_a_page_over_the_cockpit_closes_does_not_fire) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_held_fire_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    struct shots final : audio::sound_driver {
        int main_gun = 0;
        void play(int effect, int) override { main_gun += effect == 6; }
        void stop() override {}
        void tick() override {}
    } heard;
    audio::cue_player player(game.value()->data().cues, heard);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.set_sound(&player);
    session.screens().push(game.value()->make_title_screen());
    session.screens().push(game.value()->make_combat(2, 2));
    for (int i = 0; i < 40; ++i)
        session.tick();
    session.tap("key:e");
    ASSERT_NE(dynamic_cast<games::screens::engine_room_screen*>(session.screens().top()), nullptr);
    session.feed({input::input_event::kind::button, "key:return", true, 0, 0});
    session.tick();
    session.tap("key:escape");
    ASSERT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr);
    for (int i = 0; i < 60; ++i)
        session.tick();
    EXPECT_EQ(heard.main_gun, 0) << "held since the page: not a shot";
    session.feed({input::input_event::kind::button, "key:return", false, 0, 0});
    session.tick();
    session.feed({input::input_event::kind::button, "key:return", true, 0, 0});
    for (int i = 0; i < 60; ++i)
        session.tick();
    EXPECT_GT(heard.main_gun, 0) << "pressed again: it fires";
}

// Alt-Q asks, from any screen, whether to end the game; only Y ends it.
TEST(lightspeed_slice, alt_q_asks_whether_to_end_the_game) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_quit_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings(),
                           game.value()->cockpit_font());
    session.set_quit_prompt([](bool holds_mouse) -> std::unique_ptr<games::ui::screen> {
        return std::make_unique<games::ui::quit_prompt>(holds_mouse);
    });
    session.screens().push(game.value()->make_title_screen());
    session.screens().push(game.value()->make_combat(2, 2));
    auto* fight = session.screens().top();
    const auto feed = [&](const char* code, bool down) {
        session.feed({input::input_event::kind::button, code, down, 0, 0});
        return session.tick();
    };
    for (int i = 0; i < 10; ++i)
        ASSERT_TRUE(session.tick());
    session.tap("key:q"); // (without Alt it is not the way out)
    EXPECT_EQ(session.screens().top(), fight);
    ASSERT_TRUE(feed("key:left_alt", true));
    ASSERT_TRUE(feed("key:q", true));
    EXPECT_NE(session.screens().top(), fight);
    EXPECT_TRUE(session.captures_mouse());
    shot(session, "quit_prompt");
    // The question has as many clear rows below its letters as above them.
    {
        const auto& picture = session.draw();
        const auto lit = [&](int x, int y) { return picture.pixels[static_cast<std::size_t>(y * picture.width + x)]; };
        // (The box's middle columns: one colour across a row of its frame, another across a clear row inside.)
        const auto across = [&](int y) -> int {
            for (int x = 121; x < 200; ++x)
                if (lit(x, y) != lit(120, y))
                    return -1;
            return lit(120, y);
        };
        int top = 60;
        while (top < 120 && !(across(top) >= 0 && across(top + 1) >= 0 && across(top + 1) != across(top)))
            ++top;
        const int frame = across(top), ground = across(top + 1);
        std::vector<int> inked;
        int bottom = top + 1;
        for (; bottom < 140 && across(bottom) != frame; ++bottom)
            if (across(bottom) != ground)
                inked.push_back(bottom);
        ASSERT_FALSE(inked.empty());
        EXPECT_EQ(inked.front() - top, bottom - inked.back());
    }
    ASSERT_TRUE(feed("key:q", false));
    ASSERT_TRUE(feed("key:left_alt", false));
    EXPECT_NE(session.screens().top(), fight) << "the question stays until it is answered";
    ASSERT_TRUE(feed("key:return", true));
    EXPECT_NE(session.screens().top(), fight) << "it waits for the key to be let up";
    ASSERT_TRUE(feed("key:return", false));
    EXPECT_EQ(session.screens().top(), fight);
    ASSERT_TRUE(feed("key:left_alt", true));
    ASSERT_TRUE(feed("key:q", true));
    ASSERT_TRUE(feed("key:q", false));
    ASSERT_TRUE(feed("key:left_alt", false));
    ASSERT_TRUE(feed("key:y", true));
    EXPECT_FALSE(feed("key:y", false));
    EXPECT_FALSE(session.tick()) << "a further tick of the same picture does not undo it";
}

// The ship comes out of the spindrive slowing, and after the surge out of the bay it stands.
TEST(lightspeed_slice, the_ship_slows_to_a_stand_out_of_the_drive_and_out_of_the_bay) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_slowing_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    {
        games::session session(game.value()->font(), games::ui::default_bindings());
        session.screens().push(game.value()->make_title_screen());
        session.screens().push(game.value()->make_combat(2, 2, false, entt::null, true));
        auto* cockpit = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        ASSERT_NE(cockpit, nullptr);
        cockpit->come_out_of_drive();
        std::vector<int> speeds;
        for (int i = 0; i < 400 && cockpit->coming_in(); ++i) {
            speeds.push_back(cockpit->sim().dos()->world_ref().objects[0].speed);
            session.tick();
        }
        EXPECT_EQ(speeds.front(), 190);
        EXPECT_TRUE(std::is_sorted(speeds.rbegin(), speeds.rend())) << "it only slows";
        EXPECT_LE(speeds.back(), 10);
        EXPECT_EQ(cockpit->sim().dos()->world_ref().objects[0].speed, 0);
    }
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    (void)game.value()->start_new_game(1);
    entt::entity home = entt::null;
    for (const auto e : game.value()->world().view<games::star_system_info>())
        if (game.value()->world().get<games::star_system_info>(e).species == 1)
            home = e;
    ASSERT_TRUE(home != entt::null);
    session.screens().push(game.value()->make_arrival(home));
    int fastest = 0;
    games::screens::combat_screen* cockpit = nullptr;
    for (int i = 0; i < 20000; ++i) {
        session.tick();
        if (!cockpit)
            cockpit = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        if (cockpit) {
            fastest = std::max<int>(fastest, cockpit->sim().dos()->world_ref().objects[0].speed);
            if (fastest > 0)
                break;
        }
    }
    ASSERT_NE(cockpit, nullptr);
    for (int i = 0; i < 700; ++i) {
        session.tick();
        fastest = std::max<int>(fastest, cockpit->sim().dos()->world_ref().objects[0].speed);
    }
    EXPECT_EQ(fastest, 150) << "the surge out of the bay";
    EXPECT_EQ(cockpit->sim().dos()->world_ref().objects[0].speed, 0);
}

// Escape pauses a cockpit; the mouse is free there, and resuming takes it back.
TEST(lightspeed_slice, escape_pauses_a_cockpit_with_the_mouse_free_and_resuming_takes_it_back) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_mouse_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    struct shots final : audio::sound_driver {
        int main_gun = 0;
        void play(int effect, int) override { main_gun += effect == 6; }
        void stop() override {}
        void tick() override {}
    } heard;
    audio::cue_player player(game.value()->data().cues, heard);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.set_sound(&player);
    session.screens().push(game.value()->make_title_screen());
    session.screens().push(game.value()->make_combat(2, 2));
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    for (int i = 0; i < 40; ++i)
        session.tick();
    EXPECT_TRUE(session.captures_mouse());
    session.feed({input::input_event::kind::button, "key:left_shift", true, 0, 0});
    session.feed({input::input_event::kind::button, "key:escape", true, 0, 0}); // (the pod's key keeps the mouse)
    EXPECT_TRUE(session.captures_mouse());
    session.feed({input::input_event::kind::button, "key:escape", false, 0, 0});
    session.feed({input::input_event::kind::button, "key:left_shift", false, 0, 0});

    games::session free(game.value()->font(), games::ui::default_bindings());
    free.set_sound(&player);
    free.screens().push(game.value()->make_title_screen());
    free.screens().push(game.value()->make_combat(2, 2));
    auto* flown = dynamic_cast<games::screens::combat_screen*>(free.screens().top());
    for (int i = 0; i < 40; ++i)
        free.tick();
    free.feed({input::input_event::kind::pointer, {}, false, 100, 100});
    free.tick();
    free.tap("key:escape"); // the pause, with the mouse free
    free.tick();
    auto* pause = dynamic_cast<games::screens::cockpit_menu_screen*>(free.screens().top());
    ASSERT_NE(pause, nullptr);
    EXPECT_TRUE(pause->is_pause());
    EXPECT_FALSE(free.captures_mouse());
    // The pointer goes to the middle of the lines, once, and the first stays chosen until it moves.
    const auto place = free.take_pointer_place();
    ASSERT_TRUE(place);
    EXPECT_NEAR(place->first, 160, 8);
    EXPECT_GT(place->second, 0x28);
    EXPECT_LT(place->second, 0x28 + 10 * 6);
    EXPECT_FALSE(free.take_pointer_place());
    free.tick();
    const int heading = flown->sim().dos()->world_ref().objects[0].heading,
              frames = flown->frames();
    free.feed({input::input_event::kind::pointer, {}, false, 310, 150});
    for (int i = 0; i < 20; ++i)
        free.tick();
    free.tap("mouse:left"); // (beside the lines)
    free.tick();
    EXPECT_EQ(free.screens().top(), pause);
    EXPECT_EQ(flown->frames(), frames) << "nothing goes on while paused";
    const int before = heard.main_gun;
    free.tap("key:escape"); // and on again
    free.tick();
    ASSERT_EQ(free.screens().top(), flown);
    EXPECT_TRUE(free.captures_mouse());
    EXPECT_EQ(flown->frames(), frames);
    for (int i = 0; i < 20; ++i)
        free.tick();
    EXPECT_GT(flown->frames(), frames);
    EXPECT_EQ(flown->sim().dos()->world_ref().objects[0].heading, heading)
        << "where the pointer went is no steering";
    EXPECT_EQ(heard.main_gun, before);
    free.feed({input::input_event::kind::button, "mouse:left", true, 0, 0});
    for (int i = 0; i < 40; ++i)
        free.tick();
    EXPECT_GT(heard.main_gun, before);
}

TEST(lightspeed_slice, the_broodmasters_settle_a_taken_system_again_after_the_time_it_takes) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_brood_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    into_chart(session, *game.value());
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    // A system of another species is taken (a fight won), then the ship flies for a long time.
    entt::entity taken = entt::null;
    for (const auto e : world.view<games::star_system_info>())
        if (world.get<games::star_system_info>(e).species == 5)
            taken = e;
    ASSERT_TRUE(taken != entt::null);
    game.value()->take_system(taken, 5);
    ASSERT_EQ(world.get<games::star_system_info>(taken).trailer[3], 1);
    game.value()->seed_random(7);
    const auto home = world.get<games::location>(player).system;
    for (int trip = 0; trip < 40 && world.get<games::star_system_info>(taken).species != 2; ++trip) {
        world.get<games::trade::ship_cargo>(player).fuel = games::trade::full_fuel;
        auto* chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
        if (!chart) { session.tap("key:escape"); continue; }
        entt::entity far = entt::null;
        int best = 0;
        for (const auto e : world.view<games::star_system_info>()) {
            const auto& a = world.get<games::star_system_info>(world.get<games::location>(player).system != entt::null ? world.get<games::location>(player).system : home);
            const auto& b = world.get<games::star_system_info>(e);
            const int d = games::common::system_distance(b.x - a.x, b.y - a.y, b.z - a.z);
            if (d > best) best = d, far = e;
        }
        chart->select(far);
        session.tap("key:return");
        while (!dynamic_cast<games::screens::starmap_screen*>(session.screens().top()) && session.screens().size() > 1) {
            if (dynamic_cast<games::screens::combat_screen*>(session.screens().top())) {
                const auto* cockpit = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
                if (cockpit->sim().dos()->world_ref().phase != 2) {
                    // (An empty cockpit, as the pod's way ends in: N opens the chart.)
                    session.tap("key:n");
                    for (int i = 0; i < 120; ++i)
                        session.tick();
                    continue;
                }
                // (A fight is left by the escape pod: Shift and Escape.)
                session.feed({input::input_event::kind::button, "key:left_shift", true, 0, 0});
                session.tap("key:escape");
                session.feed({input::input_event::kind::button, "key:left_shift", false, 0, 0});
                for (int i = 0; i < 2000 && dynamic_cast<games::screens::combat_screen*>(session.screens().top()); ++i)
                    session.tick();
            } else {
                session.tap("key:escape");
            }
        }
    }
    const auto& after = world.get<games::star_system_info>(taken);
    EXPECT_EQ(after.species, 2);
    EXPECT_EQ(after.trailer[3], 0);
    EXPECT_EQ(after.trailer[5], 1);
    EXPECT_EQ(after.name.find("BROOD") != std::string::npos, true) << after.name;
}

TEST(second_cluster_species, a_won_fight_changes_the_standings_of_the_species_involved) {
    std::map<std::string, std::int64_t> vars;
    games::common::species_bytes bytes(vars);
    // Beating a base of the species numbered 8 (species 10) at a home world: its own standing rises...
    EXPECT_FALSE(
        games::originals::second_cluster_fight(bytes, shipped_species_vars(), 10, 0, true, 1, 18));
    EXPECT_EQ(bytes.get("tally.12.9"), 1);   // (one more fight with it)
    EXPECT_EQ(bytes.get("species.15.standing"), 2);   // (the species it is bound to)
    EXPECT_EQ(bytes.get("species.12.standing"), 1);   // (standings are kept between 1 and 24)
    EXPECT_EQ(bytes.get("species.2.standing"), 1);
    EXPECT_EQ(bytes.get("tally.17.12"), 1);   // (and a message to tell)
    EXPECT_EQ(bytes.get("species.9.stage"), 3);   // (the Athdalde's talk has moved on)
    // ...and the next time a message is already waiting.
    games::originals::second_cluster_fight(bytes, shipped_species_vars(), 10, 2, true, 1, 18);
    EXPECT_EQ(bytes.get("tally.16.8"), 1);
    // A species of a number with no worlds left is noted (the Monad's remains are cleared for 13).
    EXPECT_TRUE(
        games::originals::second_cluster_fight(bytes, shipped_species_vars(), 13, 2, false, 0, 18));
    EXPECT_EQ(bytes.get("tally.16.7"), 1);
    // Species 16 is never counted at all.
    std::map<std::string, std::int64_t> none;
    games::common::species_bytes quiet(none);
    EXPECT_FALSE(
        games::originals::second_cluster_fight(quiet, shipped_species_vars(), 16, 0, true, 0, 18));
    EXPECT_TRUE(none.empty());
}

TEST(second_cluster_species, the_athdalde_homeworld_moves_and_a_taken_system_is_settled_again) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_c2_events_test");
    ASSERT_TRUE(game) << game.error().message;
    game.value()->start_new_game(2);
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    auto& vars = world.get<games::variables>(player).values;
    game.value()->seed_random(5);
    auto home_of = [&](int species) {
        entt::entity found = entt::null;
        for (const auto e : world.view<games::star_system_info>())
            if (const auto& s = world.get<games::star_system_info>(e); s.species == species && s.trailer[3] == 0)
                found = e;
        return found;
    };
    const auto athdalde = home_of(9);
    ASSERT_TRUE(athdalde != entt::null);
    // A taken system for the Broodmasters or the Dacians to settle again.
    entt::entity taken = entt::null;
    for (const auto e : world.view<games::star_system_info>())
        if (const auto& s = world.get<games::star_system_info>(e); s.species > 2 && s.species != 9 && s.species != 12 && s.trailer[3] == 0)
            taken = e;
    ASSERT_TRUE(taken != entt::null);
    game.value()->take_system(taken, 4);
    vars["score.total"] = 2001;
    games::originals::second_cluster_events(*game.value());
    // The Athdalde's homeworld has moved on: the old one is a husk of no species, and another is theirs.
    const auto& old = world.get<games::star_system_info>(athdalde);
    EXPECT_EQ(old.species, 0);
    EXPECT_EQ(old.trailer[3], 2);
    EXPECT_EQ(old.trailer[5], 0xFF);
    const auto moved = home_of(9);
    ASSERT_TRUE(moved != entt::null);
    EXPECT_NE(moved, athdalde);
    EXPECT_EQ(world.get<games::star_system_info>(moved).trailer[5], 2);
    // Not again until another 2000 days have passed.
    vars["score.total"] = 3000;
    games::originals::second_cluster_events(*game.value());
    EXPECT_EQ(home_of(9), moved);
    // Some time later the taken system is settled again.
    for (int step = 0; step < 40 && world.get<games::star_system_info>(taken).trailer[3] != 0; ++step) {
        vars["score.total"] += 700;
        games::originals::second_cluster_events(*game.value());
    }
    const auto& again = world.get<games::star_system_info>(taken);
    EXPECT_EQ(again.trailer[3], 0);
    EXPECT_TRUE(again.species == 2 || again.species == 12) << int(again.species);
    EXPECT_NE(again.name.find("NEW "), std::string::npos) << again.name;
}

TEST(lightspeed_slice, with_no_species_named_for_them_the_development_fights_start_nothing) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_no_development_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    // How many of the title's entries start a fight.
    const auto fights = [&] {
        int started = 0;
        for (int line = 0; line < 12; ++line) {
            games::session session(game.value()->font(), games::ui::default_bindings());
            session.screens().push(game.value()->make_plain_title_screen());
            for (int k = 0; k < line; ++k)
                session.tap("key:down");
            session.tap("key:return");
            started +=
                dynamic_cast<games::screens::combat_screen*>(session.screens().top()) != nullptr;
        }
        return started;
    };
    // (Without an opening fight, a new game starts no fight either.)
    auto data = game.value()->data();
    data.fights.opening.species.clear();
    game.value()->use_game_data(data);
    EXPECT_GT(fights(), 0);
    data.fights.development.clear();
    game.value()->use_game_data(data);
    EXPECT_EQ(fights(), 0);
}

TEST(lightspeed_slice, a_game_with_no_table_of_goals_keeps_the_first_games) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_no_goals_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    game.value()->start_new_game(2);
    auto data = game.value()->data();
    data.rules.resource_goals_by_cluster = true;
    game.value()->use_game_data(data);
    EXPECT_EQ(game.value()->resource_goal(), 10);
}

TEST(lightspeed_slice, a_world_to_settle_that_the_cluster_does_not_have_is_forgotten) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_far_target_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    game.value()->start_new_game(2);
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    auto& vars = world.get<games::variables>(player).values;
    // A mod can run these events in a second cluster of its own, with fewer worlds than the number
    // kept.
    vars["c2.target"] = 100000;
    vars["c2.target_time"] = 0;
    vars["score.total"] = 100000;
    games::originals::second_cluster_events(*game.value());
    EXPECT_LE(vars["c2.target"],
              static_cast<std::int64_t>(world.view<games::star_system_info>().size()));
}

TEST(lightspeed_slice, arriving_at_the_home_base_docks_and_leaves_the_ship_in_its_cockpit) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_docking_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    auto arrival = game.value()->make_arrival(entt::null);
    ASSERT_NE(arrival, nullptr);
    session.screens().push(std::move(arrival));
    bool cockpit = false;
    for (int i = 0; i < 8000 && !cockpit; ++i) {
        session.tick();
        const auto* top = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        cockpit = top != nullptr;
        if (i < 50) {
            EXPECT_FALSE(cockpit) << "the movie comes first";
        }
    }
    EXPECT_TRUE(cockpit) << "the ship leaves the bay into its cockpit";
}

TEST(lightspeed_slice, a_journey_begins_with_the_stars_rushing_past_the_cockpit) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_rush_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    into_chart(session, *game.value());
    auto& world = game.value()->world();
    const auto player = *world.view<games::player_tag>().begin();
    const auto home = world.get<games::location>(player).system;
    entt::entity far = entt::null;
    int best = 0;
    for (const auto e : world.view<games::star_system_info>()) {
        const auto& a = world.get<games::star_system_info>(home);
        const auto& b = world.get<games::star_system_info>(e);
        const int d = games::common::system_distance(b.x - a.x, b.y - a.y, b.z - a.z);
        if (d > best) best = d, far = e;
    }
    auto* chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
    ASSERT_NE(chart, nullptr);
    ASSERT_TRUE(chart->select(far));
    session.tap("key:return");
    auto* rush = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(rush, nullptr);
    EXPECT_TRUE(rush->driving());
    const auto before = rush->stars().at(0);
    for (int i = 0; i < 30; ++i)
        session.tick();
    EXPECT_TRUE(before.x != rush->stars().at(0).x || before.y != rush->stars().at(0).y);
    // The rush holds its speed to the end, and what follows takes it up: no step down and up again between them.
    int last = 0;
    games::screens::combat_screen* top = rush;
    for (int i = 0; i < 4000 && top == rush; ++i) {
        last = rush->sim().dos()->world_ref().objects[0].speed;
        session.tick();
        top = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    }
    EXPECT_EQ(last, 190);
    if (top && top->coming_in()) {
        EXPECT_EQ(top->sim().dos()->world_ref().objects[0].speed, 190);
    }
    let_the_drive_rush(session);
    EXPECT_FALSE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()) != nullptr &&
                 dynamic_cast<games::screens::combat_screen*>(session.screens().top())->driving());
}

TEST(lightspeed_slice, the_spindrive_asked_for_from_the_cockpits_chart_rushes_and_arrives_at_the_new_sector) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_navdrive_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    into_chart(session, *game.value());
    session.tap("key:s");
    for (int i = 0; i < 12000; ++i) {
        session.tick();
        auto* top = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        if (top && !top->driving())
            break;
    }
    ASSERT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr);
    for (int i = 0; i < 400; ++i)
        session.tick(); // (the doors and the line)
    session.tap("key:n");
    for (int i = 0; i < 5; ++i)
        session.tick();
    ASSERT_NE(dynamic_cast<games::screens::starmap_screen*>(session.screens().top()), nullptr);
    session.tap("key:.");
    session.tap("key:s");
    for (int i = 0; i < 3; ++i)
        session.tick();
    auto* rush = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(rush, nullptr) << "the drive from the cockpit's chart shows the rush";
    EXPECT_TRUE(rush->driving());
}

TEST(lightspeed_slice, the_drive_key_on_the_system_the_ship_is_at_opens_no_page) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_nodest_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    into_chart(session, *game.value());
    // (A new game's ship is adrift near the home base, which the chart has chosen: the drive takes
    // it there, the docking plays, and the cockpit follows.)
    session.tap("key:s");
    bool cockpit = false;
    for (int i = 0; i < 12000 && !cockpit; ++i) {
        session.tick();
        auto* top = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        cockpit = top != nullptr && !top->driving();
    }
    ASSERT_TRUE(cockpit);
    session.tap("key:n");
    for (int i = 0; i < 20; ++i)
        session.tick();
    ASSERT_NE(dynamic_cast<games::screens::starmap_screen*>(session.screens().top()), nullptr);
    const auto depth = session.screens().size();
    session.tap("key:s");
    for (int i = 0; i < 20; ++i)
        session.tick();
    EXPECT_EQ(session.screens().size(), depth) << "the original says there is nowhere to go and opens nothing";
    EXPECT_NE(dynamic_cast<games::screens::starmap_screen*>(session.screens().top()), nullptr);
}

// The rules of the flight controls, as they are seen from outside: what a fight does with keys, mouse and joystick.
TEST(lightspeed_slice, the_flight_controls_keep_their_rules) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_controls_slice_test");
    ASSERT_TRUE(game);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    session.screens().push(game.value()->make_combat(2, 2));
    auto* fight = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
    ASSERT_NE(fight, nullptr);
    const auto key = [&](const char* code, bool down, bool repeat = false) {
        session.feed({input::input_event::kind::button, code, down, 0, 0, repeat});
    };
    const auto ticks = [&](int n) {
        for (int i = 0; i < n; ++i)
            ASSERT_TRUE(session.tick());
    };
    const auto next_frame = [&] {
        for (const int at = fight->frames(); fight->frames() == at;)
            ASSERT_TRUE(session.tick());
    };
    const auto me = [&]() -> const games::combat::object& {
        return fight->sim().dos()->world_ref().objects[0];
    };
    // Level, at the middle, with nothing asked.
    const auto level = [&] {
        next_frame();
        session.tap("key:home");
        next_frame();
        ASSERT_EQ(me().heading, 0);
        ASSERT_EQ(me().pitch, 0);
    };
    const auto signed_of = [](std::uint16_t angle) { return static_cast<int>(static_cast<std::int16_t>(angle)); };

    while (fight->coming_in())
        ASSERT_TRUE(session.tick());

    // One steering key a frame: the first one counts, in the same tick or a later one.
    level();
    key("key:up", true), key("key:left", true);
    ticks(1);
    key("key:up", false), key("key:left", false);
    ticks(12);
    const int pitched = signed_of(me().pitch);
    EXPECT_NE(pitched, 0);
    EXPECT_EQ(me().heading, 0);
    level();
    session.tap("key:up");
    session.tap("key:left");
    ticks(12);
    EXPECT_EQ(signed_of(me().pitch), pitched);
    EXPECT_EQ(me().heading, 0);

    // With Alt-A up and down are the other way round, and again to put them back.
    for (const int sign : {-1, 1}) {
        key("key:left_alt", true);
        session.tap("key:a");
        key("key:left_alt", false);
        level();
        session.tap("key:up");
        ticks(12);
        EXPECT_EQ(signed_of(me().pitch), sign * pitched);
    }

    // The mouse's second button turns sideways movement into a roll.
    level();
    session.feed({input::input_event::kind::pointer, {}, false, 100, 100});
    next_frame();
    level();
    key("mouse:right", true);
    session.feed({input::input_event::kind::pointer, {}, false, 140, 100});
    ticks(12);
    key("mouse:right", false);
    EXPECT_NE(me().roll, 0);
    EXPECT_EQ(me().heading, 0);

    // A joystick turns in proportion; the pointer it moves with it does not turn the ship as well.
    level();
    session.feed({input::input_event::kind::stick, {}, false, 20, 0});
    next_frame();
    next_frame();
    const int before_stick = signed_of(me().heading);
    next_frame();
    const int by_stick = signed_of(me().heading) - before_stick;
    session.feed({input::input_event::kind::stick, {}, false, 0, 0});
    EXPECT_NE(by_stick, 0);
    EXPECT_LE(std::abs(by_stick), 0x90);

    // The throttle: a step up and down, all the way up, and a stop.
    session.tap("key:_");
    key("key:left_shift", true);
    session.tap("key:_");
    key("key:left_shift", false);
    EXPECT_EQ(fight->throttle(), 0);
    session.tap("key:=");
    EXPECT_EQ(fight->throttle(), 10);
    session.tap("key:=");
    EXPECT_EQ(fight->throttle(), std::min<int>(20, me().top_speed));
    session.tap("key:_");
    EXPECT_EQ(fight->throttle(), std::min<int>(20, me().top_speed) - 10);
    key("key:left_shift", true);
    session.tap("key:=");
    EXPECT_EQ(fight->throttle(), me().top_speed);
    session.tap("key:_");
    key("key:left_shift", false);
    EXPECT_EQ(fight->throttle(), 0);
    session.tap("key:+");
    EXPECT_EQ(fight->throttle(), me().top_speed);

    // Alt-G is the save dialog's key, not the guided missile's.
    const int missiles = fight->missiles();
    key("key:left_alt", true);
    session.tap("key:g");
    key("key:left_alt", false);
    EXPECT_EQ(fight->missiles(), missiles);
}

TEST(lightspeed_slice, the_pause_refuses_saving_in_battle_and_goes_to_the_main_menu_when_told_yes) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_pause_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    const auto press = [&](const char* code) {
        session.tap(code);
        for (int i = 0; i < 3; ++i)
            session.tick();
    };
    const auto menu = [&] { return dynamic_cast<games::screens::cockpit_menu_screen*>(session.screens().top()); };
    for (const bool battle : {true, false}) {
        session.screens().push(game.value()->make_combat(2, 2, false, entt::null, !battle));
        auto* cockpit = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        ASSERT_NE(cockpit, nullptr);
        for (int i = 0; i < 400 && cockpit->coming_in(); ++i)
            session.tick();
        for (int i = 0; i < 20; ++i)
            session.tick();
        press("pad:start");
        ASSERT_NE(menu(), nullptr);
        shot(session, battle ? "pause_battle" : "pause_quiet");
        press("key:down"); // Save game
        press("key:return");
        if (battle) {
            ASSERT_NE(menu(), nullptr) << "no saving in battle";
            shot(session, "pause_refused");
            press("key:escape");
            ASSERT_EQ(session.screens().top(), cockpit);
        } else {
            ASSERT_NE(dynamic_cast<games::screens::file_dialog_screen*>(session.screens().top()), nullptr);
            press("key:escape");
            ASSERT_EQ(session.screens().top(), cockpit);
        }
        session.screens().pop();
        session.tick();
    }
    session.screens().push(game.value()->make_combat(2, 2, false, entt::null, true));
    auto* cockpit = session.screens().top();
    for (int i = 0; i < 40; ++i)
        session.tick();
    press("key:escape");
    auto* pause = menu();
    ASSERT_NE(pause, nullptr);
    for (int i = 0; i < 3; ++i)
        press("key:down"); // Main menu (without settings: there is no line for them)
    press("key:return");
    press("key:n");
    ASSERT_EQ(session.screens().top(), pause) << "no: still paused";
    press("key:return");
    shot(session, "pause_ask");
    press("key:y");
    EXPECT_EQ(session.screens().size(), 1u);
    ASSERT_NE(menu(), nullptr);
    EXPECT_FALSE(menu()->is_pause());
    EXPECT_NE(session.screens().top(), cockpit);
}

// With the program's own menus the first menu ends with Quit game, and practice combat and the ship viewer ask
// for a cluster first: every species of every cluster can be fought and looked at.
TEST(lightspeed_slice, the_first_menu_offers_every_clusters_aliens_and_ships_and_can_quit) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_cluster_menus_test");
    ASSERT_TRUE(game) << game.error().message;
    EXPECT_EQ(game.value()->cluster_species(1), (std::vector<int>{2, 3, 4, 5, 6, 7}));
    EXPECT_EQ(game.value()->cluster_species(2),
              (std::vector<int>{2, 3, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18}));
    game.value()->set_preferences(std::make_shared<games::preferences>(starspeed::settings::settings{}, fs::path{}));
    games::session session(game.value()->font(), games::ui::default_bindings(), game.value()->cockpit_font());
    session.screens().push(game.value()->make_title_screen());
    const auto menu = [&] { return dynamic_cast<games::screens::cockpit_menu_screen*>(session.screens().top()); };
    const auto press = [&](const char* code, int times = 1) {
        for (int i = 0; i < times; ++i) {
            session.tap(code);
            for (int k = 0; k < 400 && menu() == nullptr &&
                            !dynamic_cast<games::screens::combat_screen*>(session.screens().top()) &&
                            !dynamic_cast<games::screens::ship_view_screen*>(session.screens().top());
                 ++k)
                session.tick();
            session.tick();
        }
    };
    session.tick();
    shot(session, "menu_first");
    press("key:down", 6); // Quit game, the seventh line
    press("key:return");
    ASSERT_NE(dynamic_cast<games::ui::quit_prompt*>(session.screens().top()), nullptr);
    press("key:n");
    ASSERT_EQ(session.screens().size(), 1u);
    press("key:up", 3); // Practice Combat
    press("key:return");
    ASSERT_EQ(session.screens().size(), 2u);
    shot(session, "menu_clusters");
    press("key:down"); // Cerberus
    press("key:return");
    ASSERT_EQ(session.screens().size(), 3u);
    shot(session, "menu_cluster_aliens");
    press("key:down", 6); // More aliens
    press("key:return");
    ASSERT_EQ(session.screens().size(), 3u);
    shot(session, "menu_cluster_aliens_2");
    session.tap("key:return"); // the first of the second page
    ASSERT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr)
        << "practice begins at once: the stars rush past only as a game is started";
    session.tick();
    press("key:escape");
    press("key:down");
    press("key:return"); // Leave practice
    ASSERT_EQ(session.screens().size(), 3u) << "back at the list of aliens";
    press("key:escape", 2);
    ASSERT_EQ(session.screens().size(), 1u);
    press("key:down"); // View Ships
    press("key:return");
    press("key:down");
    press("key:return");
    auto* viewer = dynamic_cast<games::screens::ship_view_screen*>(session.screens().top());
    ASSERT_NE(viewer, nullptr);
    std::set<std::size_t> seen;
    for (int i = 0; i < 100 && dynamic_cast<games::screens::ship_view_screen*>(session.screens().top()); ++i) {
        seen.insert(viewer->species());
        session.tap("key:space");
        session.tick();
    }
    EXPECT_EQ(seen, (std::set<std::size_t>{0, 1, 2, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17}));
    EXPECT_EQ(session.screens().size(), 2u) << "the last ship leads back to the clusters";
}

// As a game is started from the first menu the stars rush past the empty view: streaks are seen all
// the way.
TEST(lightspeed_slice, the_stars_are_seen_rushing_past_as_a_game_is_started) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_star_rush_test");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tick();
    session.tap("key:return"); // enter the first cluster
    // The pixels lit in the middle of the view's upper half, well inside the window and clear of
    // its middle.
    const auto lit = [&] {
        const auto& frame = session.draw();
        int n = 0;
        for (int y = 12; y < 40; ++y)
            for (int x = 70; x < 250; ++x) {
                const auto at = static_cast<std::size_t>(y * frame.width + x);
                n += frame.pixels[at] != 0;
            }
        return n;
    };
    for (int i = 0; i < 40; ++i)
        session.tick();
    shot(session, "menu_star_rush");
    for (int i = 0; i < 8; ++i) {
        EXPECT_GT(lit(), 10) << "tick " << 40 + i * 10;
        for (int k = 0; k < 10; ++k)
            session.tick();
    }
}

// A conversation of the game tells whoever listens who it is with, where, what is said and what is
// chosen.
TEST(lightspeed_slice, a_conversation_tells_what_is_said_and_chosen) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    ext::event_bus bus;
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_talk_events_test");
    ASSERT_TRUE(game) << game.error().message;
    namespace hooks = games::hooks;
    std::vector<std::string> told;
    hooks::talk_opened opened;
    hooks::talk_said said;
    bus.subscribe<hooks::talk_opened>(
        [&](hooks::talk_opened& e) { opened = e, told.push_back("opened"); });
    bus.subscribe<hooks::talk_said>([&](hooks::talk_said& e) { said = e, told.push_back("said"); });
    bus.subscribe<hooks::talk_chose>([&](hooks::talk_chose& e) {
        EXPECT_FALSE(e.text.empty());
        EXPECT_GE(e.text_id, 0);
        told.push_back("chose");
    });
    game.value()->use_events(bus);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tick();
    session.tap("key:return"); // enter the first cluster
    into_chart(session, *game.value());
    auto talk = game.value()->meet(5, 2);
    ASSERT_NE(talk, nullptr);
    session.screens().push(std::move(talk));
    session.tick();
    ASSERT_EQ(told, (std::vector<std::string>{"opened", "said"}));
    EXPECT_EQ(opened.species, 5);
    EXPECT_EQ(opened.graph, said.graph);
    EXPECT_FALSE(opened.graph.empty());
    EXPECT_FALSE(opened.species_name.empty());
    EXPECT_EQ(opened.system_name, "HOME BASE");
    EXPECT_NE(opened.system.value, 0xFFFF);
    EXPECT_FALSE(said.text.empty());
    EXPECT_EQ(said.text.find('\r'), std::string::npos);
    EXPECT_EQ(said.text.find("%s"), std::string::npos);
    session.tap("key:return"); // the first choice
    for (int i = 0; i < 24; ++i)
        session.tick();
    EXPECT_EQ(told, (std::vector<std::string>{"opened", "said", "chose", "said"}));
}

namespace {
/// A Lightspeed cockpit in a fight, drawn after every tick as the program draws it.
struct drawn_fight {
    vfs::vfs files;
    std::unique_ptr<games::common::campaign> game;
    std::unique_ptr<games::session> session;
    drawn_fight(const fs::path& dir, const char* name, bool best_engines) {
        auto src = vfs::directory_source::open(dir);
        if (!src)
            return;
        files.mount("game", std::move(*src));
        auto loaded = test_support::load_original(files, starspeed::test_files::temp_root() / name);
        if (!loaded)
            return;
        game = std::move(*loaded);
        session = std::make_unique<games::session>(game->font(), games::ui::default_bindings());
        session->screens().push(game->make_title_screen());
        session->tap("key:return");
        starspeed::testing::leave_menu(*session);
        if (best_engines) {
            auto& ship = const_cast<games::combat::ship_systems&>(game->player_ship());
            for (const auto& [slot, tier] :
                 {std::pair{0, 2}, {1, 2}, {6, 3}, {7, 3}, {8, 3}, {9, 3}})
                ship.fitted_at(0, slot) = static_cast<std::uint8_t>(tier);
            ship.refresh();
        }
        session->screens().push(game->make_combat(2, 2));
        run(100);
    }
    const content::image& run(int ticks) {
        for (int i = 0; i < ticks; ++i) {
            session->tick();
            session->draw();
        }
        return session->draw();
    }
};
} // namespace

TEST(lightspeed_slice, the_cockpit_has_its_own_colours_again_after_the_star_chart) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    drawn_fight fight(dir, "starspeed_chart_colours_slice_test", false);
    ASSERT_TRUE(fight.session);
    // The enemy's ships are drawn in the colours from 192 on.
    const auto colours = [&] {
        const auto& frame = fight.run(1);
        std::vector<int> out;
        for (int i = 192; frame.pal && i < 256; ++i) {
            const auto c = frame.pal->colors[static_cast<std::size_t>(i)];
            out.insert(out.end(), {c.r, c.g, c.b});
        }
        return out;
    };
    const auto before = colours();
    ASSERT_FALSE(before.empty());
    const auto cockpit = fight.session->screens().size();
    fight.session->tap("key:n");
    fight.run(600);
    ASSERT_GT(fight.session->screens().size(), cockpit) << "the chart is over the cockpit";
    EXPECT_NE(colours(), before) << "the chart colours its star";
    fight.session->tap("key:escape");
    fight.run(100);
    ASSERT_EQ(fight.session->screens().size(), cockpit);
    EXPECT_EQ(colours(), before);
}

TEST(lightspeed_slice, the_speed_slider_reaches_its_top_only_with_the_best_engines) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    // The highest row of the slider's column with anything in it, at full throttle.
    const auto slider_at = [&](bool best) {
        drawn_fight fight(dir, "starspeed_speed_slider_slice_test", best);
        if (!fight.session)
            return -1;
        fight.session->tap("key:+");
        const auto& frame = fight.run(1500);
        for (int y = 0x3d; y <= 99; ++y)
            for (int x = 0x127; x < 0x127 + 10; ++x)
                if (frame.pixels[static_cast<std::size_t>(y * 320 + x)] != 0)
                    return y;
        return 200;
    };
    const int usual = slider_at(false), best = slider_at(true);
    EXPECT_GE(best, 0x3d);
    EXPECT_LT(best, 0x3d + 4) << "at the top";
    EXPECT_GT(usual, best) << "below the top";
    EXPECT_LE(usual, 99);
}

TEST(lightspeed_slice, every_species_ships_can_be_hit) {
    const auto dir = lightspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = test_support::load_original(files, starspeed::test_files::temp_root() /
                                                       "starspeed_hit_boxes_slice_test");
    ASSERT_TRUE(game) << game.error().message;
    const auto* boxes = game.value()->hit_boxes();
    ASSERT_NE(boxes, nullptr);
    for (int species = 2; species <= 18; ++species)
        EXPECT_FALSE(boxes->boxes_for(0x100, species).empty()) << "species " << species;
}

// The tables a game with no original makes in code stand for the ones the originals keep: the
// angle arithmetic of each differs from them by no more than a thousandth or so.
TEST(game_content, computed_angle_tables_stand_for_the_games_own) {
    int seen = 0;
    for (const char* marker : {"lightspd.exe", "hyper.exe"}) {
        const auto dir = starspeed::test::find_game_dir(marker);
        if (dir.empty())
            continue;
        ++seen;
        vfs::vfs files;
        auto src = vfs::directory_source::open(dir);
        ASSERT_TRUE(src);
        files.mount("game", std::move(*src));
        auto detected = import::detect_game(files);
        ASSERT_TRUE(detected);
        auto content = games::supply::read_original_content(files, *detected);
        ASSERT_TRUE(content);
        const auto& angles = (*content)->ships().angles;
        ASSERT_TRUE(angles && angles->trig);
        const auto made = games::space3d::computed_trig_tables();
        const games::space3d::trig ours(made.tables, made.octants);
        const auto& theirs = *angles->trig;
        int sine = 0, arc = 0, length = 0, perspective = 0;
        for (std::uint32_t a = 0; a < 0x10000; a += 7) {
            const auto angle = static_cast<std::uint16_t>(a);
            sine = std::max({sine, std::abs(ours.sin(angle) - theirs.sin(angle)),
                             std::abs(ours.cos(angle) - theirs.cos(angle))});
        }
        for (int x = -2000; x <= 2000; x += 97)
            for (int y = -2000; y <= 2000; y += 89) {
                if (x == 0 && y == 0)
                    continue;
                const auto cx = static_cast<std::int16_t>(x), cy = static_cast<std::int16_t>(y);
                int gap = std::abs(static_cast<std::uint16_t>(ours.atan2(cy, cx)) -
                                   static_cast<std::uint16_t>(theirs.atan2(cy, cx)));
                arc = std::max(arc, std::min(gap, 65536 - gap));
                length = std::max(length, std::abs(static_cast<int>(ours.length2(cx, cy)) -
                                                   static_cast<int>(theirs.length2(cx, cy))));
            }
        for (int v = -30000; v <= 30000; v += 101)
            perspective =
                std::max(perspective, std::abs(ours.scale_lookup(static_cast<std::int16_t>(v)) -
                                               theirs.scale_lookup(static_cast<std::int16_t>(v))));
        const auto& their_flight = (*content)->ships().flight_math;
        ASSERT_TRUE(their_flight);
        const games::flight::flight_math our_flight(games::space3d::computed_sine_table());
        int flight = 0;
        for (std::uint32_t a = 0; a < 0x10000; a += 5)
            flight = std::max(flight, std::abs(our_flight.sin(static_cast<std::uint16_t>(a)) -
                                               their_flight->sin(static_cast<std::uint16_t>(a))));
        EXPECT_LE(flight, 8) << marker;
        EXPECT_LE(sine, 16) << marker; // (the game's own sine is that far from the circle's)
        EXPECT_LE(arc, 2) << marker;
        EXPECT_LE(length, 2) << marker;
        EXPECT_LE(perspective, 40) << marker;
    }
    if (seen == 0)
        GTEST_SKIP() << "STARSPEED_DATA has no game directory";
}
