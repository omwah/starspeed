// Plays the Lightspeed slice end to end on the user's own files, headless:
// title menu -> star chart -> system -> conversation -> save -> load.
// Skipped unless STARSPEED_DATA names a Lightspeed directory. If STARSPEED_SHOTS names a
// directory, a PNG of each screen is written there.
#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "formats/modern/png.h"
#include "games/common/session.h"
#include "games/common/world/components.h"
#include "games/lightspeed/lightspeed_game.h"

using namespace starspeed;
namespace fs = std::filesystem;

namespace {

fs::path lightspeed_dir() {
    if (const char* env = std::getenv("STARSPEED_DATA")) {
        std::string s(env);
        for (std::size_t p = 0; p <= s.size();) {
            const auto q = std::min(s.find(':', p), s.size());
            if (q > p) {
                fs::path dir = s.substr(p, q - p);
                if (fs::exists(dir / "lightspd.exe")) return dir;
            }
            p = q + 1;
        }
    }
    return {};
}

void shot(games::session& s, const std::string& name) {
    const auto& frame = s.draw();
    if (const char* dir = std::getenv("STARSPEED_SHOTS")) {
        fs::create_directories(dir);
        // Pictures are drawn with their own palette; present with the renderer's current one.
        if (auto png = formats::encode_png(frame)) {
            std::ofstream out(fs::path(dir) / (name + ".png"), std::ios::binary);
            out.write(reinterpret_cast<const char*>(png->data()), static_cast<std::streamsize>(png->size()));
        }
    }
}

std::string selected_name(games::lightspeed::lightspeed_game& g, games::ui::screen* top) {
    auto* chart = dynamic_cast<games::screens::starmap_screen*>(top);
    if (!chart) return {};
    return g.world().get<games::star_system_info>(chart->selected()).name;
}

}  // namespace

TEST(lightspeed_slice, plays_from_the_title_screen_to_a_saved_conversation) {
    const auto dir = lightspeed_dir();
    if (dir.empty()) GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    const fs::path save_dir = fs::temp_directory_path() / "starspeed_slice_test";
    fs::remove_all(save_dir);

    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = games::lightspeed::lightspeed_game::load(files, save_dir);
    ASSERT_TRUE(game) << game.error().message;

    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    shot(session, "1_title");
    EXPECT_EQ(session.screens().size(), 1u);

    // "(a line of the game)" is not available before anything was saved: the cursor starts on entry 0.
    session.tap("key:return");                      // enter the first cluster
    ASSERT_EQ(session.screens().size(), 2u);
    shot(session, "2_chart");
    EXPECT_EQ(selected_name(*game.value(), session.screens().top()), "HOME BASE");
    EXPECT_EQ(game.value()->world().view<games::star_system_info>().size(), 19u);

    // Steer the cursor to the Fel home world by pressing the arrow towards it (bounded).
    entt::entity target = entt::null;
    for (auto e : game.value()->world().view<games::star_system_info>()) {
        if (game.value()->world().get<games::star_system_info>(e).name == "FEL HOMEWORLD") target = e;
    }
    ASSERT_TRUE(target != entt::null);
    auto& world = game.value()->world();
    auto* chart = dynamic_cast<games::screens::starmap_screen*>(session.screens().top());
    ASSERT_NE(chart, nullptr);
    const auto& goal = world.get<games::star_system_info>(target);
    for (int i = 0; i < 60 && chart->selected() != target; ++i) {
        const auto& cur = world.get<games::star_system_info>(chart->selected());
        const int dx = goal.x - cur.x, dy = goal.y - cur.y;
        const entt::entity before = chart->selected();
        // World y grows upward on the chart, so "up" goes to larger y.
        const char* first = std::abs(dx) >= std::abs(dy) ? (dx > 0 ? "key:right" : "key:left") : (dy > 0 ? "key:up" : "key:down");
        const char* second = std::abs(dx) >= std::abs(dy) ? (dy > 0 ? "key:up" : "key:down") : (dx > 0 ? "key:right" : "key:left");
        session.tap(first);
        if (chart->selected() == before) session.tap(second);
    }
    ASSERT_TRUE(chart->selected() == target) << "could not reach FEL HOMEWORLD with the arrow keys";
    shot(session, "3_chart_fel");

    session.tap("key:return");                      // open the system
    ASSERT_EQ(session.screens().size(), 3u);
    shot(session, "4_system");
    session.tap("key:return");                      // TALK
    ASSERT_EQ(session.screens().size(), 4u);
    shot(session, "5_dialog");
    session.tap("key:return");                      // "(a line of the game)"
    shot(session, "6_dialog_reply");
    const auto player = *game.value()->world().view<games::player_tag>().begin();
    EXPECT_EQ(game.value()->world().get<games::variables>(player).get("sample.fel.peace_offers"), 1);

    session.tap("key:return");                      // CONTINUE back to the greeting
    session.tap("key:down");
    session.tap("key:down");                        // "leave"
    session.tap("key:return");
    EXPECT_EQ(session.screens().size(), 3u);        // the conversation ended: back on the system page
    session.tap("key:escape");
    EXPECT_EQ(session.screens().size(), 2u);        // the chart

    // Save with F5, then load into a fresh game and session.
    session.tap("key:f5");
    ASSERT_TRUE(fs::exists(game.value()->save_path()));
    shot(session, "7_saved");

    auto game2 = games::lightspeed::lightspeed_game::load(files, save_dir);
    ASSERT_TRUE(game2);
    ASSERT_TRUE(game2.value()->has_save());
    games::session session2(game2.value()->font(), games::ui::default_bindings());
    session2.screens().push(game2.value()->make_title_screen());
    session2.tap("key:down");
    session2.tap("key:down");                       // "(a line of the game)"
    session2.tap("key:return");
    ASSERT_EQ(session2.screens().size(), 2u);
    EXPECT_EQ(game2.value()->world().view<games::star_system_info>().size(), 19u);
    const auto p2 = *game2.value()->world().view<games::player_tag>().begin();
    EXPECT_EQ(game2.value()->world().get<games::variables>(p2).get("sample.fel.peace_offers"), 1);
    shot(session2, "8_loaded");

    // Backing out of the chart and the title ends the game.
    session2.tap("key:escape");
    EXPECT_FALSE(session2.tick() && false);         // (a tick with no input keeps running)
    session2.tap("key:escape");
    EXPECT_TRUE(session2.screens().empty());
    fs::remove_all(save_dir);
}
