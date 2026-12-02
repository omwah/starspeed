// TEMPORARY: the translator drawn from its layout against the translator as it was drawn, frame by
// frame, over scripted talks of both games.
#include "game_data.h"
#include "games/common/campaign/campaign.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "hyperspeed_pack.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace starspeed;

namespace {

using talk_screen = games::screens::conversation_screen;

struct sweep {
    // How often each predicate came out true and false.
    std::map<std::string, std::array<int, 2>> seen;
    int frames = 0, grids = 0;
    void note(const std::string& what, bool v) { ++seen[what][v ? 1 : 0]; }
};

std::uint32_t next(std::uint32_t& s) {
    s = s * 1103515245u + 12345u;
    return (s >> 16) & 0x7fff;
}

/// Draws the screen on top both ways and compares the pictures and the palettes.
void compare_frame(games::session& session, talk_screen& talk, sweep& sw, const std::string& what) {
    talk_screen::draw_as_before = false;
    const auto now = session.draw();
    const auto now_palette = session.renderer().palette().colors;
    talk_screen::draw_as_before = true;
    const auto before = session.draw();
    const auto before_palette = session.renderer().palette().colors;
    talk_screen::draw_as_before = false;
    ASSERT_EQ(now.width, before.width);
    ASSERT_EQ(now.pixels, before.pixels) << what << " frame " << sw.frames;
    for (std::size_t i = 0; i < now_palette.size(); ++i)
        ASSERT_TRUE(now_palette[i].r == before_palette[i].r &&
                    now_palette[i].g == before_palette[i].g &&
                    now_palette[i].b == before_palette[i].b)
            << what << " colour " << i << " frame " << sw.frames;
    ++sw.frames;
    const auto p = talk.compare_probe();
    const int elapsed = static_cast<int>(static_cast<long long>(p[4]) * 182065 / 700000);
    sw.note("the pointer is on a place", p[0] >= 1 && p[0] <= 10);
    sw.note("the place is drawn lit", p[9] != 0);
    sw.note("scroll up place", p[0] == 1);
    sw.note("scroll down place", p[0] == 2);
    sw.note("a choice's place", p[0] >= 3 && p[0] <= 10);
    sw.note("scrolled", p[1] > 0);
    sw.note("scrolling", p[2] != 0);
    sw.note("scrolling down", p[2] == 2);
    sw.note("scrolling up", p[2] == 1);
    sw.note("red", elapsed >= p[3] && elapsed < p[3] + 2);
    sw.note("centred", p[6] != 0);
    sw.note("flickers", p[7] != 0);
    sw.note("recoloured", p[8] != 0);
}

/// Compares the places, moves and the start for the node shown.
void compare_places(talk_screen& talk, sweep& sw, const std::string& what) {
    for (int y = -2; y < 202; ++y)
        for (int x = -2; x < 322; ++x) {
            const int o = talk.old_place_at(x, y), n = talk.new_place_at(x, y);
            ASSERT_EQ(o, n) << what << " at " << x << "," << y;
            sw.note("a point is in a place", n != 99);
        }
    ASSERT_EQ(talk.old_start(), talk.new_start()) << what;
    const int was = talk.compare_probe()[0];
    for (int p = 0; p <= 11; ++p) {
        talk.put_place(p);
        for (int d = 0; d < 4; ++d) {
            const int o = talk.old_move(d), n = talk.new_move(d);
            ASSERT_EQ(o, n) << what << " place " << p << " way " << d;
            sw.note("a key moves", n != p);
        }
    }
    talk.put_place(was);
    for (int first = 0; first < 8; ++first)
        for (int y = -30; y <= 30; ++y) {
            ASSERT_EQ(talk.old_below(first, y), talk.new_below(first, y)) << what;
            sw.note("words below", talk.new_below(first, y));
        }
    ++sw.grids;
}

/// Runs one talk with a scripted mix of ticks, keys, pointer moves and choices.
void run_talk(games::session& session, std::unique_ptr<games::ui::screen> screen,
              std::uint32_t seed, sweep& sw, const std::string& what) {
    auto* talk = dynamic_cast<talk_screen*>(screen.get());
    ASSERT_NE(talk, nullptr) << what;
    if (!talk->has_translator())
        return;
    ASSERT_TRUE(talk->compare_moves_agree()) << what;
    // The terrain's colours both ways, at many turns.
    std::array<content::rgb, 256> base{};
    for (int i = 0; i < 256; ++i)
        base[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i),
                                             static_cast<std::uint8_t>(255 - i),
                                             static_cast<std::uint8_t>(i * 7)};
    ASSERT_EQ(talk->compare_probe()[7] != 0, talk->old_flickers()) << what;
    const std::size_t depth = session.screens().size();
    session.screens().push(std::move(screen));
    int node = -2;
    for (int step = 0; step < 420; ++step) {
        if (session.screens().size() <= depth)
            break; // the talk is over
        if (session.screens().top() != talk) {
            session.tap("key:escape"); // (a page the talk opened: back to it)
            session.tick();
            continue;
        }
        if (talk->runner().node() != node) {
            node = talk->runner().node();
            if (node >= 0)
                compare_places(*talk, sw, what);
        }
        const auto c = next(seed) % 100;
        if (talk->compare_probe()[1] > 0 && c < 8) {
            session.tap("key:pageup");
            continue;
        }
        static const char* keys[] = {"key:up",    "key:down",   "key:left",
                                     "key:right", "key:pageup", "key:pagedown"};
        if (c < 18) {
            session.tap(keys[next(seed) % 6]);
        } else if (c < 30) {
            input::input_event e;
            e.type = input::input_event::kind::pointer;
            e.x = static_cast<int>(next(seed) % 320);
            e.y = static_cast<int>(0x60 + next(seed) % 0x68);
            session.feed(e);
            session.tick();
        } else if (c < 31) {
            talk->put_place(99); // (as where a node's start is no place)
            session.tick();
        } else if (c < 33 && step > 60) {
            session.tap("key:return");
        } else {
            session.tick();
        }
        if (session.screens().size() > depth && session.screens().top() == talk) {
            compare_frame(session, *talk, sw, what);
            const auto old_c = talk->compare_colours(base, true), new_c = talk->compare_colours(base, false);
            for (std::size_t i = 0; i < 256; ++i)
                ASSERT_TRUE(old_c[i].r == new_c[i].r && old_c[i].g == new_c[i].g &&
                            old_c[i].b == new_c[i].b)
                    << what;
        }
        if (::testing::Test::HasFatalFailure())
            return;
    }
    while (session.screens().size() > depth)
        session.screens().pop();
}

void check_sweep(const sweep& sw) {
    EXPECT_GT(sw.frames, 1000);
    for (const auto& [what, counts] : sw.seen) {
        EXPECT_GT(counts[0], 0) << what << " never false";
        EXPECT_GT(counts[1], 0) << what << " never true";
    }
    std::printf("frames %d, nodes %d, predicates %zu\n", sw.frames, sw.grids, sw.seen.size());
}

} // namespace

void hyperspeed(sweep& sw);

TEST(talk_layout_compare, both_games_draw_as_before) {
    const auto dir = starspeed::test::find_game_dir("lightspd.exe");
    if (dir.empty())
        GTEST_SKIP();
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game =
        games::common::campaign::load(files, fs::temp_directory_path() / "starspeed_talk_compare");
    ASSERT_TRUE(game) << game.error().message;
    games::session session(game.value()->font(), games::ui::default_bindings());
    session.screens().push(game.value()->make_title_screen());
    session.tap("key:return");
    sweep sw;
    for (int species = 2; species <= 20; ++species)
        for (const int kind : {1, 2, 3, 4, 5, 6, 8, 9, 10, 13, 15, 19}) {
            if (kind != 1 && species != 5 && species != 9)
                continue;
            auto talk = game.value()->meet(species, kind);
            if (!talk)
                continue;
            run_talk(session, std::move(talk), static_cast<std::uint32_t>(species * 100 + kind), sw,
                     "LS species " + std::to_string(species) + " kind " + std::to_string(kind));
            if (HasFatalFailure())
                return;
        }
    hyperspeed(sw);
    if (HasFatalFailure())
        return;
    check_sweep(sw);
}

void hyperspeed(sweep& sw) {
    const auto dir = starspeed::test::find_game_dir("hyper.exe");
    if (dir.empty())
        return;
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(game) << game.error().message;
    auto* engine = game.value()->engine();
    (void)engine->begin_new_game(1);
    games::session session(game.value()->font(), games::ui::default_bindings());
    for (int cluster = 1; cluster <= 4; ++cluster) {
        engine->speak_as_cluster(cluster);
        for (int species = 2; species <= 30; ++species)
            for (int kind = 1; kind <= 22; ++kind) {
                if (kind != 1 && species != 5 && species != 20)
                    continue;
                auto talk = engine->meet(species, kind);
                if (!talk)
                    continue;
                run_talk(session, std::move(talk),
                         static_cast<std::uint32_t>(cluster * 10000 + species * 100 + kind), sw,
                         "HS cluster " + std::to_string(cluster) + " species " +
                             std::to_string(species) + " kind " + std::to_string(kind));
                if (::testing::Test::HasFatalFailure())
                    return;
            }
    }
}
