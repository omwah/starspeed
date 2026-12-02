// Hyperspeed's opening after the briefing: the credits in the docking bay's cockpit, then the
// first menu. Skipped without a Hyperspeed copy in STARSPEED_DATA.
#include "engine/settings/settings.h"
#include "fixtures/game_text.h"
#include "formats/modern/png.h"
#include "formats/original/sav.h"
#include "game_data.h"
#include "games/common/campaign/species_ratings.h"
#include "games/common/dialog/dialog.h"
#include "games/common/dialog/shipped_dialogs.h"
#include "games/common/preferences.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/screens/credits_screen.h"
#include "games/common/screens/dissolve_into.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/status_screen.h"
#include "games/common/session.h"
#include "games/common/survey/survey.h"
#include "games/common/trade/trade.h"
#include "games/common/world/components.h"
#include "games/common/world/world_fields.h"
#include "games/hyperspeed/briefing_screen.h"
#include "games/hyperspeed/hyperspeed_ending.h"
#include "games/hyperspeed/hyperspeed_events.h"
#include "hyperspeed_pack.h"
#include "menu_helpers.h"
#include "shipped_species.h"
#include "talk_action_coverage.h"
#include "temp_root.h"

#include <algorithm>
#include <cstdlib>
#include <entt/entt.hpp>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <map>
#include <nlohmann/json.hpp>
#include <vector>

namespace fs = std::filesystem;
using namespace starspeed;

namespace {

fs::path hyperspeed_dir() { return starspeed::test::find_game_dir("hyper.exe"); }

void shot(games::session& s, const std::string& name) {
    const auto& frame = s.draw();
    if (const char* dir = std::getenv("STARSPEED_SHOTS")) {
        fs::create_directories(dir);
        if (auto png = formats::encode_png(frame)) {
            std::ofstream out(fs::path(dir) / (name + ".png"), std::ios::binary);
            out.write(reinterpret_cast<const char*>(png->data()), static_cast<std::streamsize>(png->size()));
        }
    }
}

} // namespace

TEST(hyperspeed_slice, the_briefing_ends_by_dissolving_into_the_credits) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game) << game.error().message;

    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_options_menu());
    session.screens().push(game.value()->make_briefing());
    // (The briefing runs about 8,000 ticks of the 18.2 Hz clock; the dissolve and the credits follow.)
    bool dissolved = false;
    for (int i = 0; i < 40000 && !dissolved; ++i) {
        session.tick();
        dissolved = dynamic_cast<games::screens::dissolve_into*>(session.screens().top()) != nullptr;
    }
    ASSERT_TRUE(dissolved);
    shot(session, "hs_dissolve_0");
    for (int i = 0; i < 70; ++i)
        session.tick();
    shot(session, "hs_dissolve_70");
    // (About 140 updates of 457 pixels cover the screen; then the credits are up.)
    for (int i = 0; i < 100; ++i)
        session.tick();
    EXPECT_NE(dynamic_cast<games::screens::credits_screen*>(session.screens().top()), nullptr);
    EXPECT_EQ(session.screens().size(), 2u);
}

TEST(hyperspeed_slice, escape_leaves_the_briefing_for_its_closing_animations_and_a_key_ends_those) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game) << game.error().message;

    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_options_menu());
    session.screens().push(game.value()->make_briefing());
    auto* briefing = session.screens().top();
    for (int i = 0; i < 10; ++i)
        session.tick();
    session.tap("key:return"); // ends a wait; the briefing goes on
    EXPECT_EQ(session.screens().top(), briefing);
    session.tap("key:escape"); // to the closing animations
    EXPECT_EQ(session.screens().top(), briefing);
    for (int i = 0; i < 100; ++i)
        session.tick();
    session.tap("key:return"); // and any key ends those; the menu follows, without the credits
    EXPECT_EQ(session.screens().size(), 1u);
    EXPECT_NE(dynamic_cast<games::screens::cockpit_menu_screen*>(session.screens().top()), nullptr);
}

// A key that cuts a page of words short does not leave the two officers behind the ships.
TEST(hyperspeed_slice, a_key_on_the_page_before_the_ships_still_takes_the_officers_away) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game) << game.error().message;

    // A strip at the left edge, where the officers' portrait is and no ship or caption is drawn.
    const auto strip = [](const games::hyperspeed::briefing_screen& b) {
        std::vector<std::uint8_t> out;
        for (int y = 8; y < 80; ++y)
            for (int x = 8; x < 22; ++x)
                out.push_back(b.image().pixels[static_cast<std::size_t>(y * 320 + x)]);
        return out;
    };
    constexpr int last_page_before_ships = 4;
    const auto run = [&](bool keys) {
        games::session session(game.value()->font(), games::ui::default_bindings());
        session.screens().push(game.value()->make_options_menu());
        session.screens().push(game.value()->make_briefing());
        auto* b = dynamic_cast<games::hyperspeed::briefing_screen*>(session.screens().top());
        std::vector<std::uint8_t> portrait, now;
        for (int i = 0; i < 40000; ++i) {
            if (keys && i % 30 == 29 && portrait.empty())
                session.tap("key:return");
            else
                session.tick();
            if (b->page() != last_page_before_ships)
                continue;
            if (portrait.empty()) {
                portrait = strip(*b);
                if (keys)
                    session.tap("key:return"); // cuts this page short as it comes up
            } else if (strip(*b) != portrait) {
                break; // the picture behind has changed: the officers are going, or a ship page is up
            }
        }
        for (int i = 0; i < 200; ++i) // into the first ship page
            session.tick();
        now = strip(*b);
        return std::pair{portrait, now};
    };
    const auto [portrait, left_alone] = run(false);
    const auto [hurried_portrait, hurried] = run(true);
    ASSERT_NE(left_alone, portrait);
    EXPECT_EQ(hurried_portrait, portrait);
    EXPECT_EQ(hurried, left_alone);
}

TEST(hyperspeed_slice, a_key_during_the_logos_ends_them_and_one_during_the_title_ends_the_opening) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game) << game.error().message;

    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_options_menu());
    session.screens().push(game.value()->make_opening());
    for (int i = 0; i < 10; ++i)
        session.tick();
    session.tap("key:return"); // the logos
    for (int i = 0; i < 10; ++i)
        session.tick();
    EXPECT_EQ(session.screens().size(), 2u) << "the title's animation plays";
    session.tap("key:return");
    session.tick();
    EXPECT_EQ(session.screens().size(), 1u) << "and the menu follows";
}

TEST(hyperspeed_slice, the_credits_page_through_the_cockpit_and_the_first_menu_follows) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game) << game.error().message;

    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_options_menu());
    session.screens().push(game.value()->make_credits());
    auto* credits = dynamic_cast<games::screens::credits_screen*>(session.screens().top());
    ASSERT_NE(credits, nullptr);
    EXPECT_EQ(credits->current(), 0u);
    for (int i = 0; i < 100; ++i)
        session.tick();
    shot(session, "hs_credits_1");
    // Five pages of about fifty-four ticks of the 18.2 Hz clock (about 208 updates) each.
    for (int i = 0; i < 5 * 208 + 20; ++i)
        session.tick();
    EXPECT_NE(dynamic_cast<games::screens::cockpit_menu_screen*>(session.screens().top()), nullptr)
        << "the credits are over";
    shot(session, "hs_menu");
    // The last choice shows the ships; Escape comes back.
    session.tap("key:down");
    session.tap("key:down");
    session.tap("key:down");
    session.tap("key:return");
    ASSERT_EQ(session.screens().size(), 2u);
    EXPECT_NE(dynamic_cast<games::screens::ship_view_screen*>(session.screens().top()), nullptr);
    shot(session, "hs_ships");
    session.tap("key:escape");
    EXPECT_EQ(session.screens().size(), 1u);
}

TEST(hyperspeed_slice, the_ending_leads_back_to_the_first_menu) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game) << game.error().message;
    auto* engine = game.value()->engine();
    ASSERT_NE(engine, nullptr);
    ASSERT_NE(engine->start_new_game(1), nullptr);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    auto ending = engine->make_ending();
    ASSERT_NE(ending, nullptr);
    auto* shown = ending.get();
    session.screens().push(std::move(ending));
    for (int i = 0; i < 60000 && session.screens().top() == shown; ++i) {
        if (i % 500 == 499)
            session.tap("key:return");
        else
            session.tick();
    }
    ASSERT_EQ(session.screens().size(), 1u) << "every screen of the game before is gone";
    EXPECT_NE(dynamic_cast<games::screens::cockpit_menu_screen*>(session.screens().top()), nullptr);
}

TEST(hyperspeed_slice, practice_combat_picks_an_alien_and_fights_it) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_options_menu());
    for (int i = 0; i < 3; ++i) // (the menu's first tick makes it ready)
        session.tick();
    session.tap("key:down");
    session.tap("key:down");
    session.tap("key:return");
    ASSERT_EQ(session.screens().size(), 2u);
    shot(session, "hs_aliens");
    session.tap("key:return"); // the first of the six: the Broodmasters
    starspeed::testing::leave_menu(session);
    ASSERT_EQ(session.screens().size(), 2u);
    EXPECT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr);
    for (int i = 0; i < 200; ++i)
        session.tick();
    shot(session, "hs_fight");
    // Escape pauses; the pause's second line leaves the practice fight.
    for (const char* key : {"key:escape", "key:down", "key:return"}) {
        session.tap(key);
        session.tick();
    }
    session.tick();
    EXPECT_EQ(session.screens().size(), 1u);
}

TEST(hyperspeed_slice, every_alien_can_be_fought_at_every_level) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game);
    for (int species = 2; species <= 30; ++species)
        for (int level = 0; level < 4; ++level) {
            games::session session(game.value()->font(), games::ui::default_bindings());
            auto fight = game.value()->engine()->make_combat(species, level);
            ASSERT_NE(fight, nullptr) << "species " << species << " level " << level;
            session.screens().push(std::move(fight));
            for (int i = 0; i < 300; ++i)
                session.tick();
            if (level == 1)
                shot(session, ("hs_fight_" + std::to_string(species)).c_str());
        }
}

TEST(hyperspeed_slice, a_new_cluster_is_chosen_and_its_chart_opens) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_options_menu());
    for (int i = 0; i < 3; ++i)
        session.tick();
    session.tap("key:return"); // ENTER NEW CLUSTER
    ASSERT_EQ(session.screens().size(), 2u);
    shot(session, "hs_clusters");
    session.tap("key:down");
    session.tap("key:down"); // the third cluster (new to Hyperspeed)
    session.tap("key:return");
    ASSERT_EQ(session.screens().size(), 2u);
    for (int i = 0; i < 100; ++i)
        session.tick();
    // The first screen of a new game is the opening fight, not the chart.
    EXPECT_EQ(dynamic_cast<games::screens::starmap_screen*>(session.screens().top()), nullptr);
    session.screens().pop();
    session.screens().push(game.value()->engine()->make_chart());
    shot(session, "hs_chart");
    EXPECT_NE(dynamic_cast<games::screens::starmap_screen*>(session.screens().top()), nullptr);
}

TEST(hyperspeed_slice, a_saved_game_of_the_original_is_loaded_from_the_menu) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_hs_load_slice_test";
    fs::remove_all(save_dir);
    fs::create_directories(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    // A saved game of the first cluster as the original lays it out (version 3), with the ship at
    // the second system and fuel 321.
    std::ifstream in(dir / "CLUST1.BIN", std::ios::binary);
    std::vector<std::uint8_t> file{3, 0};
    file.insert(file.end(), std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    using F = formats::original_save;
    for (std::size_t f = 0; f < F::field_count + F::extra_blocks; ++f) {
        const auto [size, count] = formats::sav_field_shape(static_cast<F::field>(f), 3);
        std::vector<std::uint8_t> block(std::size_t{size} * count, 0);
        if (f == F::current_system)
            block[0] = 1;
        if (f == F::fuel)
            block[0] = 321 & 255, block[1] = 321 >> 8;
        file.insert(file.end(), block.begin(), block.end());
    }
    {
        std::ofstream out(save_dir / "TEST.SAV", std::ios::binary);
        out.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
    }
    if (const char* real = std::getenv("STARSPEED_HS_SAVE")) // (a save the original wrote, to try)
        fs::copy_file(real, save_dir / "TEST.SAV", fs::copy_options::overwrite_existing);
    auto game = starspeed::test::hyperspeed_pack::load(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_options_menu());
    for (int i = 0; i < 3; ++i)
        session.tick();
    session.tap("key:down");
    session.tap("key:return"); // (the line that loads a game)
    ASSERT_EQ(session.screens().size(), 2u);
    shot(session, "hs_load_dialog");
    session.tap("key:return"); // the file from the list
    starspeed::testing::leave_menu(session);
    ASSERT_EQ(session.screens().size(), 2u) << "the dialog gives way to the loaded game";
    EXPECT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr) << "the cockpit";
}

TEST(hyperspeed_slice, a_system_of_the_new_cluster_opens_its_page_and_leaving_returns_to_the_chart) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_options_menu());
    for (int i = 0; i < 3; ++i) session.tick();
    session.tap("key:return");
    session.tap("key:return");
    session.screens().pop(); // (the opening fight; this is about the chart after it)
    session.screens().push(game.value()->engine()->make_chart());
    for (int i = 0; i < 100; ++i) session.tick();
    session.screens().push(game.value()->engine()->make_page_here()); // (the page of the system the ship is at: the chart has none for it)
    for (int i = 0; i < 50; ++i) session.tick();
    shot(session, "hs_sys1");
    ASSERT_EQ(session.screens().size(), 3u);
    EXPECT_NE(dynamic_cast<games::screens::system_screen*>(session.screens().top()), nullptr);
    session.tap("key:escape");
    EXPECT_NE(dynamic_cast<games::screens::starmap_screen*>(session.screens().top()), nullptr);
}

TEST(hyperspeed_slice, the_status_page_of_a_new_cluster) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_options_menu());
    for (int i = 0; i < 3; ++i)
        session.tick();
    session.tap("key:return");
    session.tap("key:return"); // the first cluster
    for (int i = 0; i < 100; ++i)
        session.tick();
    auto cockpit = game.value()->engine()->make_combat(2, 2, false, entt::null, true);
    ASSERT_NE(cockpit, nullptr);
    session.screens().push(std::move(cockpit));
    const auto size = session.screens().size();
    session.tap("key:c");
    for (int i = 0; i < 5; ++i)
        session.tick();
    ASSERT_EQ(session.screens().size(), size + 1) << "the status page opens over the cockpit";
    EXPECT_NE(dynamic_cast<games::screens::status_screen*>(session.screens().top()), nullptr);
    shot(session, "hs_status");
    session.tap("key:space");
    EXPECT_EQ(session.screens().size(), size);
}

TEST(hyperspeed_slice, the_status_page_shows_what_has_been_done) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_options_menu());
    for (int i = 0; i < 3; ++i)
        session.tick();
    session.tap("key:return");
    session.tap("key:down");
    session.tap("key:down"); // the third choice: the fourth cluster
    session.tap("key:return");
    for (int i = 0; i < 100; ++i)
        session.tick();
    auto& world = game.value()->engine()->world();
    // Every species gone, treaties with five, two colonies, some of each resource, a circuit, a trade
    // permit and the trajans, one mining pod and a score of 5,000.
    for (const auto e : world.view<games::star_system_info>())
        world.get<games::star_system_info>(e).trailer[3] = 1;
    int colonies = 0;
    for (const auto e : world.view<games::system_deposits>())
        if (colonies < 2 && !world.get<games::system_deposits>(e).slots.empty())
            world.get<games::system_deposits>(e).slots[0] = 0x14, ++colonies;
    for (const auto p : world.view<games::player_tag>()) {
        auto& vars = world.get<games::variables>(p).values;
        vars["score.total"] = 5000;
        for (const unsigned at : {8u, 0x5Fu, 0xB6u, 0x164u, 0x24Cu, 0xF6u, 0x2FFu, 0x26Eu}) {
            vars[games::common::state_field(at)] = 1;
        }
        auto& cargo = world.get<games::trade::ship_cargo>(p);
        cargo.goods.resources = {3, 0, 12, 7};
        world.emplace_or_replace<games::survey::mining_hold>(p).pods = 1;
    }
    auto cockpit = game.value()->engine()->make_combat(2, 2, false, entt::null, true);
    ASSERT_NE(cockpit, nullptr);
    session.screens().push(std::move(cockpit));
    session.tap("key:c");
    for (int i = 0; i < 5; ++i)
        session.tick();
    EXPECT_NE(dynamic_cast<games::screens::status_screen*>(session.screens().top()), nullptr);
    shot(session, "hs_status_busy");
}

TEST(hyperspeed_slice, a_cluster_with_its_goals_met_is_congratulated_after_the_status_page) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_options_menu());
    for (int i = 0; i < 3; ++i)
        session.tick();
    session.tap("key:return");
    session.tap("key:return"); // the first cluster (goals of 5)
    for (int i = 0; i < 100; ++i)
        session.tick();
    auto& world = game.value()->engine()->world();
    int colonies = 0;
    for (const auto e : world.view<games::system_deposits>())
        if (colonies < 1 && !world.get<games::system_deposits>(e).slots.empty())
            world.get<games::system_deposits>(e).slots[0] = 0x14, ++colonies;
    for (const auto p : world.view<games::player_tag>())
        world.get<games::trade::ship_cargo>(p).goods.resources = {5, 6, 7, 5};
    auto cockpit = game.value()->engine()->make_combat(2, 2, false, entt::null, true);
    ASSERT_NE(cockpit, nullptr);
    session.screens().push(std::move(cockpit));
    session.tap("key:c");
    for (int i = 0; i < 5; ++i)
        session.tick();
    auto* status = dynamic_cast<games::screens::status_screen*>(session.screens().top());
    ASSERT_NE(status, nullptr);
    const auto depth = session.screens().size();
    session.tap("key:return");
    EXPECT_EQ(session.screens().size(), depth); // the congratulation is up
    shot(session, "hs_congratulation");
    session.tap("key:return");
    EXPECT_EQ(session.screens().size(), depth - 1);
    // Reading the page sets the flag the colony ship follows.
    for (const auto p : world.view<games::player_tag>())
        EXPECT_EQ(world.get<games::variables>(p).values["status.congratulated"], 1);
}

TEST(hyperspeed_slice, a_game_in_each_cluster_is_saved_and_loaded_again) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_hs_save_slice_test";
    fs::remove_all(save_dir);
    fs::create_directories(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files, save_dir);
    ASSERT_TRUE(game);
    auto& engine = *game.value()->engine();
    for (int cluster = 1; cluster <= 4; ++cluster) {
        ASSERT_NE(engine.start_new_game(cluster), nullptr);
        std::size_t systems = 0;
        for (const auto e : engine.world().view<games::star_system_info>()) {
            (void)e;
            ++systems;
        }
        for (const auto p : engine.world().view<games::player_tag>())
            engine.world().get<games::variables>(p).values["c3.moved"] = 1234 + cluster;
        const auto file = save_dir / ("c" + std::to_string(cluster) + ".json");
        ASSERT_TRUE(engine.save_to(file));
        {   // A game of the original whose systems have been renamed since it began is still of this cluster.
            auto& first = engine.world().get<games::star_system_info>(*engine.world().view<games::star_system_info>().begin());
            const auto name = first.name;
            first.name = "RENAMED" + name.substr(0, 20);
            const auto renamed = save_dir / ("R" + std::to_string(cluster) + ".SAV");
            ASSERT_TRUE(engine.export_original_save(renamed));
            auto again = engine.load_from(renamed);
            ASSERT_TRUE(again) << again.error().message;
            ASSERT_TRUE(engine.load_from(file));
        }
        {   // The original's format too (with EXPORT_SAV_DIR set the file is kept for the original's own loader).
            const auto sav = save_dir / ("C" + std::to_string(cluster) + ".SAV");
            ASSERT_TRUE(engine.export_original_save(sav));
            if (const char* keep = std::getenv("EXPORT_SAV_DIR"))
                fs::copy_file(sav, fs::path(keep) / sav.filename(), fs::copy_options::overwrite_existing);
        }
        ASSERT_NE(engine.start_new_game(cluster == 4 ? 1 : cluster + 1), nullptr); // (a different game in between)
        auto loaded = engine.load_from(file);
        ASSERT_TRUE(loaded) << loaded.error().message;
        std::size_t again = 0;
        for (const auto e : engine.world().view<games::star_system_info>()) {
            (void)e;
            ++again;
        }
        EXPECT_EQ(again, systems) << "cluster " << cluster;
        for (const auto p : engine.world().view<games::player_tag>())
            EXPECT_EQ(engine.world().get<games::variables>(p).values["c3.moved"], 1234 + cluster);
    }
}

TEST(hyperspeed_slice, changed_prices_are_kept_by_a_saved_game) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_hs_prices_slice_test";
    fs::remove_all(save_dir);
    fs::create_directories(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files, save_dir);
    ASSERT_TRUE(game);
    auto& engine = *game.value()->engine();
    // The price rows as a saved game of the original holds them.
    const auto prices_of = [&](const char* name) {
        const auto file = save_dir / name;
        EXPECT_TRUE(engine.export_original_save(file));
        std::ifstream in(file, std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        auto saved = formats::parse_sav({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
        EXPECT_TRUE(saved);
        return std::move(*saved);
    };
    constexpr auto field = formats::original_save::prices;
    ASSERT_NE(engine.start_new_game(1), nullptr);
    const auto fresh_file = save_dir / "fresh.json";
    ASSERT_TRUE(engine.save_to(fresh_file));
    auto changed = prices_of("A.SAV");
    const auto standard = changed.blocks[field].bytes;
    changed.blocks[field].bytes[13 * 46 + 19] = 7;
    const auto bytes = formats::write_sav(changed);
    ASSERT_TRUE(bytes);
    std::ofstream(save_dir / "B.SAV", std::ios::binary)
        .write(reinterpret_cast<const char*>(bytes->data()), static_cast<std::streamsize>(bytes->size()));
    ASSERT_TRUE(engine.load_from(save_dir / "B.SAV"));
    ASSERT_TRUE(engine.save_to(save_dir / "changed.json"));

    ASSERT_NE(engine.start_new_game(1), nullptr);
    EXPECT_EQ(prices_of("C.SAV").blocks[field].bytes, standard);
    ASSERT_TRUE(engine.load_from(save_dir / "changed.json"));
    EXPECT_EQ(prices_of("D.SAV").blocks[field].bytes, changed.blocks[field].bytes);
    // A game saved with the program's own prices has them again.
    ASSERT_TRUE(engine.load_from(fresh_file));
    EXPECT_EQ(prices_of("E.SAV").blocks[field].bytes, standard);
}

TEST(hyperspeed_slice, a_saved_game_tells_its_goal_and_names) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    const fs::path save_dir = starspeed::test_files::temp_root() / "starspeed_hs_about_slice_test";
    fs::remove_all(save_dir);
    fs::create_directories(save_dir);
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files, save_dir);
    ASSERT_TRUE(game);
    auto& engine = *game.value()->engine();
    const int goals[] = {5, 10, 9, 4};
    for (int cluster = 1; cluster <= 4; ++cluster) {
        ASSERT_NE(engine.start_new_game(cluster), nullptr);
        const auto file = save_dir / "about.json";
        ASSERT_TRUE(engine.save_to(file));
        std::ifstream in(file);
        const auto about = nlohmann::json::parse(in).at("about");
        EXPECT_EQ(about.at("resource_goal"), goals[cluster - 1]) << "cluster " << cluster;
        EXPECT_EQ(about.at("item_names").size(), 23u);
        EXPECT_EQ(about.at("species_names").size(), 29u);
    }
}

TEST(hyperspeed_slice, the_ending_reads_the_expedition_in_the_words_of_the_original) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto data = files.read("ending.bin");
    ASSERT_TRUE(data);
    using namespace games::hyperspeed;
    using namespace games::common;
    hyperspeed_ending_words words;
    words.file = parse_ending_strings(std::vector<std::uint8_t>(data->begin(), data->end()));
    ASSERT_EQ(words.file.size(), 67u);
    const auto loaded = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(loaded);
    words.program = loaded.value()->engine()->ending_program_words();
    hyperspeed_ending_state s;
    s.expedition.cluster = 3;
    s.expedition.weights = rating_weights_of<29>(loaded.value()->engine()->data().species_list, 3);
    s.expedition.resources = {1, 0, 0, 1};
    s.expedition.score = 4 * (365 * 2 + 31);
    s.expedition.treaty[5] = true;
    s.expedition.destroyed[9] = true;
    s.in_cluster[5] = s.in_cluster[9] = true;
    const auto page = make_hyperspeed_ending_page(s, words, hyperspeed_outcome(s, 0));
    ASSERT_EQ(page.paragraphs.size(), 4u);
    EXPECT_TRUE(starspeed::testing::has_words(page.paragraphs[0], {27, 0x156FDB85F5313179ull}));
    EXPECT_TRUE(starspeed::testing::has_words(page.paragraphs[0], {43, 0xD79DC6270CBCAD27ull}));
    EXPECT_TRUE(starspeed::testing::has_words(page.paragraphs[1], {88, 0xAD0B253EF3BA1E05ull}));
    EXPECT_TRUE(starspeed::testing::has_words(page.paragraphs[1], {67, 0x4B79B4EF937C9C86ull}));
    EXPECT_TRUE(starspeed::testing::has_words(page.paragraphs[1], {44, 0x53D9102466166359ull}));
    EXPECT_TRUE(starspeed::testing::has_words(page.paragraphs[2], {16, 0x80C5D44719BFA238ull}));
    EXPECT_TRUE(starspeed::testing::is_words(page.prompt, {28, 0xF539791C0E639927ull})) << page.prompt;
}

TEST(hyperspeed_slice, every_action_the_conversations_ask_for_is_known) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game);
    ASSERT_NE(game.value()->engine()->start_new_game(1), nullptr);
    starspeed::testing::expect_every_action_known(*game.value()->engine(), "hyperspeed",
                                                  games::hyperspeed::default_rules());
}

TEST(hyperspeed_slice, every_name_a_talk_gives_a_system_is_in_the_games_data) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game);
    const auto& names = game.value()->engine()->talk_names();
    for (const std::string graph : {"hs_collect4", "hs_trajan4"}) {
        auto c = games::dialog::parse_conversation(
            nlohmann::json::parse(games::dialogs::shipped(graph), nullptr, false));
        ASSERT_TRUE(c) << c.error().message;
        int renames = 0;
        for (const auto& [id, state] : c->states)
            for (const auto& action : state.enter_actions)
                if (action.starts_with("rename_system:")) {
                    ++renames;
                    const auto name = names.find(action.substr(action.rfind(':') + 1));
                    ASSERT_NE(name, names.end()) << graph << ": " << action;
                    EXPECT_FALSE(name->second.empty()) << graph << ": " << action;
                }
        EXPECT_GT(renames, 0) << graph;
    }
}

TEST(hyperspeed_slice, a_species_of_the_first_cluster_is_talked_to_from_its_systems_page) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game);
    auto& engine = *game.value()->engine();
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(engine.start_new_game(1));
    for (int i = 0; i < 100; ++i) session.tick();
    auto* chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
    ASSERT_NE(chart, nullptr);
    entt::entity cicis = entt::null;
    for (const auto e : engine.world().view<games::star_system_info>())
        if (engine.world().get<games::star_system_info>(e).species == 3)
            cicis = e;
    ASSERT_TRUE(cicis != entt::null);
    ASSERT_TRUE(chart->select(cicis));
    for (const auto p : engine.world().view<games::player_tag, games::location>())
        engine.world().get<games::location>(p).system = cicis; // (the ship is there)
    session.screens().push(engine.make_page_here());
    for (int i = 0; i < 20; ++i) session.tick();
    ASSERT_NE(dynamic_cast<games::screens::system_screen*>(session.screens().top()), nullptr);
    session.tap("key:return"); // TALK
    for (int i = 0; i < 20; ++i) session.tick();
    EXPECT_NE(dynamic_cast<games::screens::conversation_screen*>(session.screens().top()), nullptr);
}

// The species that can be talked to in each cluster, as in the original; the fourth cluster's Lutin say what the
// first's do, from the same file.
TEST(hyperspeed_slice, every_cluster_has_the_talks_of_the_original) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    const std::map<int, std::vector<int>> talkers{
        {1, {2, 3, 4, 5, 6, 7}},
        {2, {2, 3, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18}},
        {3, {4, 7, 9, 10, 11, 12, 15, 16, 18, 19, 20, 21, 22, 23, 24, 25}},
        {4, {2, 5, 6, 8, 10, 11, 14, 17, 22, 23, 24, 25, 26, 27, 28, 29, 30}}};
    for (const auto& [cluster, species_list] : talkers) {
        auto game = starspeed::test::hyperspeed_pack::load(files);
        ASSERT_TRUE(game) << game.error().message;
        auto* engine = game.value()->engine();
        ASSERT_NE(engine, nullptr);
        (void)engine->begin_new_game(cluster);
        for (int species = 2; species <= 30; ++species) {
            const bool talks = std::find(species_list.begin(), species_list.end(), species) != species_list.end();
            EXPECT_EQ(engine->meet(species, 1) != nullptr, talks) << "cluster " << cluster << " species " << species;
        }
    }
}

TEST(hyperspeed_slice, a_new_game_starts_in_the_cockpit_with_the_opening_fight) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game);
    auto& engine = *game.value()->engine();
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(engine.begin_new_game(1));
    for (int i = 0; i < 100; ++i) {
        session.tick();
        if (i == 0 || i == 40 || i == 99) shot(session, "hs_opening_" + std::to_string(i));
    }
    // (The original's first screen after choosing a cluster is a fight, not the chart.)
    ASSERT_NE(session.screens().top(), nullptr);
    EXPECT_EQ(dynamic_cast<games::screens::starmap_screen*>(session.screens().top()), nullptr);
}

TEST(hyperspeed_slice, the_approach_to_a_fight_has_hyperspeeds_own_lines) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game);
    const auto& lines = game.value()->engine()->combat_messages();
    EXPECT_TRUE(starspeed::testing::is_words(lines[0], {33, 0x452B68CBA5C962A1ull})) << 0;
    EXPECT_TRUE(starspeed::testing::is_words(lines[1], {19, 0x178F3A32E2DD999Aull})) << 1;
    EXPECT_TRUE(starspeed::testing::is_words(lines[2], {40, 0x007803F1FA5DF618ull})) << 2;
    EXPECT_TRUE(starspeed::testing::is_words(lines[3], {24, 0xE8C996B647E80A9Eull})) << 3;
    EXPECT_TRUE(starspeed::testing::is_words(lines[11], {26, 0x90B145DC8C2C9DADull})) << 11;
}

namespace {
std::string record_name(unsigned offset) {
    return games::common::state_field(offset);
}
} // namespace

TEST(hyperspeed_slice, the_species_take_stock_of_the_expedition_when_a_conversation_opens) {
    using games::hyperspeed::hyperspeed_species_events;
    std::map<std::string, std::int64_t> v;
    hyperspeed_species_events(v, shipped_species_vars());
    EXPECT_EQ(v["expedition_stage"], 0);
    EXPECT_EQ(v[record_name(0x1)], 1); // a standing is kept between 1 and 24
    // A species already allied is the first stage; talking to the second and third species, the fifth.
    v[record_name(0x25)] = 1;
    hyperspeed_species_events(v, shipped_species_vars());
    EXPECT_EQ(v["conversation_stage"], 1);
    v[record_name(0x25)] = 0;
    v[record_name(0x5c)] = 1;
    hyperspeed_species_events(v, shipped_species_vars());
    EXPECT_EQ(v["conversation_stage"], 5);
    EXPECT_EQ(v["fel_contact_stage"], 0);
    // The one-time events in the table are used up: they raise a standing once and are cleared.
    v[record_name(0x349)] = 1;
    hyperspeed_species_events(v, shipped_species_vars());
    EXPECT_EQ(v[record_name(0x1)], 7);
    EXPECT_EQ(v[record_name(0x349)], 0);
    hyperspeed_species_events(v, shipped_species_vars());
    EXPECT_EQ(v[record_name(0x1)], 7);
}

// The terrain kinds the original has no picture for (17 and 18 name empty slots of its table, 20 to
// 22 point past it at the species' names) abort the original's talk; the port draws a plain
// conversation instead, and the kinds with a picture (1 to 16 and 19) draw the translator.
TEST(hyperspeed_slice, a_talk_on_ground_with_no_picture_is_plain_and_one_with_a_picture_is_the_translator) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game) << game.error().message;
    auto* engine = game.value()->engine();
    ASSERT_NE(engine, nullptr);
    (void)engine->begin_new_game(1);
    for (const int kind : {1, 8, 16, 19}) {
        auto talk = engine->meet(5, kind);
        auto* convo = dynamic_cast<games::screens::conversation_screen*>(talk.get());
        ASSERT_NE(convo, nullptr) << kind;
        EXPECT_TRUE(convo->has_translator()) << "kind " << kind;
    }
    for (const int kind : {17, 18, 20, 21, 22}) {
        auto talk = engine->meet(5, kind);
        auto* convo = dynamic_cast<games::screens::conversation_screen*>(talk.get());
        ASSERT_NE(convo, nullptr) << kind;
        EXPECT_FALSE(convo->has_translator()) << "kind " << kind;
    }
}

TEST(hyperspeed_slice, the_humans_installations_take_from_the_hold_and_give_it_back) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game) << game.error().message;
    auto* engine = game.value()->engine();
    ASSERT_NE(engine, nullptr);
    (void)engine->begin_new_game(1);
    engine->speak_as_cluster(3);
    entt::entity player = entt::null;
    for (const auto e : engine->world().view<games::player_tag>())
        player = e;
    ASSERT_TRUE(player != entt::null);
    auto& cargo = engine->world().get_or_emplace<games::trade::ship_cargo>(player);
    cargo.goods.resources = {3, 3, 3, 3}; // radioactives, water, organics, metal

    games::session session(game.value()->font(), games::ui::default_bindings());
    auto screen = engine->meet(20, 1);
    auto* talk = dynamic_cast<games::screens::conversation_screen*>(screen.get());
    ASSERT_NE(talk, nullptr);
    session.screens().push(std::move(screen));
    auto choose = [&](std::size_t option, const char* state) {
        talk->pick(option);
        for (int i = 0; i < 24; ++i)
            session.tick();
        ASSERT_EQ(talk->runner().current()->id, state);
    };
    ASSERT_EQ(talk->runner().current()->id, "s1");
    choose(0, "s2");
    choose(0, "s5"); // the first installation, which lacks 2 metal, 1 water, 1 radioactives and 4 parts
    shot(session, "hs_humans_dock");
    choose(0, "s5"); // hand over the resources: the parts are still lacking
    const auto& held = engine->world().get<games::trade::ship_cargo>(player).goods.resources;
    EXPECT_EQ(held[0], 2);
    EXPECT_EQ(held[1], 2);
    EXPECT_EQ(held[2], 3);
    EXPECT_EQ(held[3], 1);
    // With nothing of theirs left to hand over: the four other installations, then taking back and leaving.
    ASSERT_EQ(talk->runner().lines().size(), 4u);
    choose(4, "s12");
    shot(session, "hs_humans_recover");
    choose(0, "s12"); // the metal back
    EXPECT_EQ(engine->world().get<games::trade::ship_cargo>(player).goods.resources[3], 3);
    choose(4, "s5");
}

// The cockpit a talk returns to names the system; after a talk that moves the ship it is in empty space by
// another system and says so.
TEST(hyperspeed_slice, the_cockpit_after_a_talk_names_the_system_or_the_teleportation) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game) << game.error().message;
    auto* engine = game.value()->engine();
    for (const bool moved : {false, true}) {
        ASSERT_NE(engine->start_new_game(1), nullptr);
        auto& world = engine->world();
        entt::entity theirs = entt::null;
        for (const auto e : world.view<games::star_system_info>())
            if (world.get<games::star_system_info>(e).species >= 2 && world.get<games::star_system_info>(e).trailer[3] == 0)
                theirs = e;
        ASSERT_TRUE(theirs != entt::null);
        games::session session(game.value()->font(), games::ui::default_bindings());
        session.screens().push(engine->make_combat(2, 2, false, theirs, true));
        session.tick();
        session.tap("key:p");
        // (The cockpit gives way to the talk.)
        const auto* cockpit = session.screens().top();
        for (int i = 0; i < 2000 && session.screens().top() == cockpit; ++i)
            session.tick();
        ASSERT_EQ(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr);
        if (moved)
            engine->apply_event("4");
        games::screens::combat_screen* back = nullptr;
        // (Choices are tried one after another until one ends the talk.)
        unsigned keys = 1;
        for (int i = 0; i < 4000 && !back; ++i) {
            keys = keys * 75 + 74;
            for (unsigned k = 0; k < keys / 7 % 5; ++k)
                session.tap(std::array{"key:up", "key:down", "key:left", "key:right"}[(keys >> (3 + 2 * k)) % 4]);
            session.tap("key:return");
            for (int t = 0; t < 40; ++t)
                session.tick();
            back = dynamic_cast<games::screens::combat_screen*>(session.screens().top());
        }
        ASSERT_NE(back, nullptr);
        session.tick();
        if (moved)
            EXPECT_TRUE(starspeed::testing::is_words(back->banner(), {23, 0xCAABEBAA4504420Aull})) << back->banner();
        else
            EXPECT_EQ(back->banner(), world.get<games::star_system_info>(theirs).name);
    }
}

// Practice from the cluster menus leaves the first menu as the game's own practice does: with the
// sound that ends the opening's tune, and no rush of stars.
TEST(hyperspeed_slice,
     practice_from_the_cluster_menus_leaves_with_the_menus_sound_and_begins_at_once) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game) << game.error().message;
    auto& engine = *(*game)->engine();
    engine.set_preferences(
        std::make_shared<games::preferences>(starspeed::settings::settings{}, fs::path{}));
    struct recorder final : audio::sound_driver {
        std::vector<int> played;
        void play(int effect, int) override { played.push_back(effect); }
        void stop() override {}
        void tick() override {}
    } sound;
    games::session session((*game)->font(), games::ui::default_bindings(), engine.cockpit_font());
    audio::cue_player player(engine.data().cues, sound);
    session.set_sound(&player);
    session.screens().push((*game)->make_options_menu());
    auto made = engine.make_practice_clusters();
    ASSERT_NE(made, nullptr);
    session.screens().push(std::move(made));
    session.tick();
    session.tap("key:return"); // the first cluster
    session.tick();
    sound.played.clear();
    session.tap("key:return"); // its first alien
    session.tick();            // (no stars rush: the next tick has left)
    ASSERT_NE(dynamic_cast<games::screens::combat_screen*>(session.screens().top()), nullptr);
    EXPECT_NE(std::find(sound.played.begin(), sound.played.end(), 1), sound.played.end());
}

TEST(hyperspeed_slice, every_clusters_ships_can_be_looked_at) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game) << game.error().message;
    auto& engine = *(*game)->engine();
    games::session session((*game)->font(), games::ui::default_bindings(), engine.cockpit_font());
    session.screens().push((*game)->make_options_menu());
    std::set<int> everyone;
    for (int cluster = 1; cluster <= 4; ++cluster) {
        const auto species_list = engine.cluster_species(cluster);
        ASSERT_FALSE(species_list.empty()) << cluster;
        everyone.insert(species_list.begin(), species_list.end());
        auto made = engine.make_cluster_ship_view(cluster);
        ASSERT_NE(made, nullptr);
        auto* view = dynamic_cast<games::screens::ship_view_screen*>(made.get());
        session.screens().push(std::move(made));
        std::set<int> seen;
        for (int i = 0; i < 200 && session.screens().size() == 2; ++i) {
            session.tick();
            seen.insert(static_cast<int>(view->species()) + 1);
            for (int k = 0; k < 400; ++k)
                session.tick();
            shot(session, "view_" + std::to_string(view->species() + 1) + "_" + std::to_string(view->showing().model));
            session.tap("key:space");
        }
        std::set<int> wanted(species_list.begin(), species_list.end());
        wanted.insert(1);
        EXPECT_EQ(seen, wanted) << cluster;
    }
    EXPECT_EQ(everyone.size(), 29u);
}

TEST(hyperspeed_slice, every_species_ships_can_be_hit) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game) << game.error().message;
    const auto* boxes = game.value()->engine()->hit_boxes();
    ASSERT_NE(boxes, nullptr);
    // (The Archzeveult is one craft, the fourth model of its file.)
    for (int species = 2; species <= 30; ++species)
        EXPECT_FALSE(boxes->boxes_for(species == 30 ? 0x103 : 0x100, species).empty()) << "species " << species;
}

TEST(hyperspeed_slice, the_pages_in_the_cockpits_frame_read_as_the_cockpit_does) {
    const auto dir = hyperspeed_dir();
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game);
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_options_menu());
    for (int i = 0; i < 3; ++i)
        session.tick();
    session.tap("key:return");
    session.tap("key:return");
    for (int i = 0; i < 100; ++i)
        session.tick();
    auto& world = game.value()->engine()->world();
    auto made = game.value()->engine()->make_combat(2, 2, false, entt::null, true);
    auto* cockpit = dynamic_cast<games::screens::combat_screen*>(made.get());
    ASSERT_NE(cockpit, nullptr);
    session.screens().push(std::move(made));
    for (int i = 0; i < 20; ++i)
        session.tick();
    session.tap("key:+"); // full throttle
    for (int i = 0; i < 300; ++i)
        session.tick();
    // What changes while the cockpit stands: the tank, the store of missiles and the ship's state.
    for (const auto p : world.view<games::player_tag>())
        world.get<games::trade::ship_cargo>(p).fuel = 120;
    session.tap("key:g");
    starspeed::core::msc_lcg dice(7);
    auto& ship = const_cast<games::combat::ship_systems&>(cockpit->ship());
    for (int i = 0; i < 8; ++i)
        ship.damage(1, dice);
    // (A frame of the fight takes several ticks; the lights are repainted with the next picture of the ship.)
    // (Long enough for the speed to settle at what the damaged ship can still do.)
    for (int i = 0; i < 900; ++i)
        session.tick();
    ASSERT_GT(cockpit->instruments().speed, 0);

    // The panels either side of the view: the lights, the gun's meter, the missiles, the speed and the fuel.
    const auto sides = [&] {
        const auto frame = session.draw();
        std::vector<std::uint8_t> out;
        for (int y = 0; y < 107; ++y)
            for (int x = 0; x < frame.width; ++x)
                if (x < 0x20 || x >= 0x120)
                    out.push_back(frame.pixels[static_cast<std::size_t>(y * frame.width + x)]);
        return out;
    };
    const auto in_flight = sides();
    shot(session, "hs_panel_cockpit");
    for (const char* key : {"key:c", "key:n"}) {
        session.tap(key);
        for (int i = 0; i < 5; ++i)
            session.tick();
        ASSERT_NE(session.screens().top(), static_cast<games::ui::screen*>(cockpit)) << key;
        shot(session, std::string("hs_panel_") + (key[4] == 'c' ? "status" : "chart"));
        const auto page = sides();
        ASSERT_EQ(page.size(), in_flight.size());
        std::size_t differing = 0;
        for (std::size_t i = 0; i < page.size(); ++i)
            differing += page[i] != in_flight[i];
        EXPECT_EQ(differing, 0u) << key;
        session.tap("key:escape");
        for (int i = 0; i < 5; ++i)
            session.tick();
        ASSERT_EQ(session.screens().top(), static_cast<games::ui::screen*>(cockpit)) << key;
    }
}
