// TEMPORARY: the ending drawn by its layout record against the ending as it was, frame by frame,
// over the games' own content. Removed with the old code.
#include "game_data.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/ending_screen.h"
#include "games/common/campaign/old_ending_screen.h"
#include "games/common/session.h"
#include "games/common/ui/ui.h"
#include "games/hyperspeed/hyperspeed_ending.h"
#include "hyperspeed_pack.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <gtest/gtest.h>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace starspeed;
using games::common::ending_screen;
using games::common::old_ending_screen;

namespace {

/// What one tick showed.
struct tick_record {
    std::uint64_t frame = 0;
    int phase = 0, planet_y = 0, scene_steps = 0;
    bool key = false;
    friend bool operator==(const tick_record&, const tick_record&) = default;
};

std::uint64_t hash_of(const content::image& frame) {
    std::uint64_t h = 1469598103934665603ull;
    const auto mix = [&](std::uint8_t b) { h = (h ^ b) * 1099511628211ull; };
    for (const auto b : frame.pixels)
        mix(b);
    if (frame.pal)
        for (const auto& c : frame.pal->colors)
            mix(c.r), mix(c.g), mix(c.b);
    return h;
}

/// The states and keys seen over every run (each must be seen both ways).
struct coverage {
    std::set<std::string> seen;
    void note(const std::string& what, bool value) { seen.insert(what + (value ? ":yes" : ":no")); }
};

/// When a key is pressed: given the tick and the phase.
using key_policy = std::function<bool(int tick, int phase)>;

/// Plays an ending to its end; `make` makes it (with the stream where it was).
template <typename screen_type>
std::vector<tick_record>
play(games::common::campaign& game, const std::function<std::unique_ptr<games::ui::screen>()>& make,
     const key_policy& keys, coverage* cover, std::vector<std::string>* lines) {
    games::session session(game.font(), games::ui::default_bindings());
    session.screens().push(game.make_title_screen());
    auto made = make();
    EXPECT_NE(made, nullptr);
    if (!made)
        return {};
    auto* screen = dynamic_cast<screen_type*>(made.get());
    EXPECT_NE(screen, nullptr);
    if (!screen)
        return {};
    if (lines) {
        *lines = screen->lines();
        lines->insert(lines->end(), screen->narration().begin(), screen->narration().end());
    }
    session.screens().push(std::move(made));
    std::vector<tick_record> out;
    for (int i = 0; i < 60000 && session.screens().top() == screen; ++i) {
        const int before = static_cast<int>(screen->current());
        const bool key = keys(i, before);
        const int steps_before = screen->scene_steps(), y_before = screen->planet_y();
        if (key)
            session.tap("key:return");
        else
            session.tick();
        const bool gone = session.screens().top() != screen;
        tick_record r;
        r.key = key;
        r.frame = hash_of(session.draw());
        if (!gone) {
            r.phase = static_cast<int>(screen->current());
            r.planet_y = screen->planet_y();
            r.scene_steps = screen->scene_steps();
        } else {
            r.phase = -1;
        }
        out.push_back(r);
        if (cover) {
            using p = ending_screen::phase;
            cover->seen.insert("phase " + std::to_string(before));
            if (key)
                cover->seen.insert("key in phase " + std::to_string(before));
            if (before == static_cast<int>(p::hold) && !gone &&
                r.phase == static_cast<int>(p::planet_out))
                cover->note("hold left by a key", key);
            if (before == static_cast<int>(p::planet_out) && gone)
                cover->note("planet out ended before it was gone", y_before - 1 > -200);
            if (before == static_cast<int>(p::closing_scene) && gone)
                cover->note("closing scene ended by a key", key);
            if (before == static_cast<int>(p::scene) && !gone && r.phase != before) {
                cover->note("scene had words", !screen->narration().empty());
                cover->seen.insert("scene left at step " + std::to_string(steps_before));
            }
            if (before == static_cast<int>(p::closing_wait) && !gone &&
                r.phase == static_cast<int>(p::closing_scene))
                cover->note("closing scene played", true);
            if (before == static_cast<int>(p::closing_wait) && gone)
                cover->note("closing scene played", false);
        }
    }
    EXPECT_NE(session.screens().top(), screen)
        << "the ending ends; it is in phase " << static_cast<int>(screen->current())
        << " at scene step " << screen->scene_steps();
    return out;
}

/// Plays the new and the old ending from the same place in the stream and compares every frame.
void compare(games::common::campaign& game, const std::string& what,
             const std::function<std::unique_ptr<games::ui::screen>()>& make,
             const key_policy& keys, coverage& cover) {
    const auto at = game.chance().state();
    games::common::campaign::old_ending_for_test = false;
    std::vector<std::string> new_lines, old_lines;
    const auto now = play<ending_screen>(game, make, keys, &cover, &new_lines);
    game.chance().seed(at);
    games::common::campaign::old_ending_for_test = true;
    const auto was = play<old_ending_screen>(game, make, keys, nullptr, &old_lines);
    games::common::campaign::old_ending_for_test = false;
    EXPECT_EQ(new_lines, old_lines) << what;
    ASSERT_EQ(now.size(), was.size()) << what;
    ASSERT_GT(now.size(), 100u) << what;
    for (std::size_t i = 0; i < now.size(); ++i)
        ASSERT_EQ(now[i], was[i]) << what << ": tick " << i << " phase " << now[i].phase;
    cover.seen.insert("compared " + what);
}

key_policy only_to_go_on() {
    using p = ending_screen::phase;
    return [](int tick, int phase) {
        // (The second game's last scene waits for a key at its end.)
        return (phase == static_cast<int>(p::page_wait) ||
                phase == static_cast<int>(p::closing_wait)) &&
                   tick % 50 == 0 ||
               phase == static_cast<int>(p::closing_scene) && tick % 4000 == 0;
    };
}
key_policy every(int n) {
    return [n](int tick, int) { return tick % n == n - 1; };
}

} // namespace

TEST(ending_frames, lightspeed_draws_every_frame_as_before) {
    const auto dir = starspeed::test::find_game_dir("lightspd.exe");
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto game = games::common::campaign::load(files, fs::temp_directory_path() /
                                                         "starspeed_ending_frames_ls");
    ASSERT_TRUE(game) << game.error().message;
    auto& g = *game.value();
    (void)g.start_new_game(1);
    games::common::ending_words words;
    words.file = *g.content_of_game().ending_words();
    words.program = g.ending_program_words();
    coverage cover;
    for (int v = 0; v < 3; ++v) {
        games::common::ending_state state;
        games::common::ending_outcome outcome{};
        outcome.variant = v;
        const auto page = games::common::make_ending_page(state, words, outcome);
        const auto make = [&g, page, v] { return g.make_ending_screen(page, v); };
        compare(g, "ls variant " + std::to_string(v), make, only_to_go_on(), cover);
        if (v == 1) {
            compare(g, "ls keys 37", make, every(37), cover);
            compare(g, "ls keys 500", make, every(500), cover);
        }
    }
    compare(g, "ls the game's own", [&g] { return g.make_ending(); }, every(300), cover);
    // (A page with words over the scene and closing words, with this game's pictures.)
    games::common::ending_state state;
    games::common::ending_outcome outcome{};
    auto page = games::common::make_ending_page(state, words, outcome);
    page.narration = page.paragraphs.front();
    page.closing_title = "THE END";
    page.closing_line = page.prompt;
    compare(
        g, "ls with words over it", [&g, page] { return g.make_ending_screen(page, 2); }, every(97),
        cover);
    for (const auto& s : cover.seen)
        std::cout << "  covered: " << s << "\n";
    for (const char* need :
         {"hold left by a key:yes", "hold left by a key:no", "scene had words:yes",
          "scene had words:no", "planet out ended before it was gone:yes",
          "planet out ended before it was gone:no", "closing scene played:no"})
        EXPECT_TRUE(cover.seen.contains(need)) << need;
}

TEST(ending_frames, hyperspeed_draws_every_frame_as_before) {
    const auto dir = starspeed::test::find_game_dir("hyper.exe");
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto loaded = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(loaded) << loaded.error().message;
    auto& g = *loaded.value()->engine();
    ASSERT_NE(g.start_new_game(1), nullptr);
    using namespace games::hyperspeed;
    hyperspeed_ending_words words;
    words.file = *g.content_of_game().ending_words();
    words.program = g.ending_program_words();
    ASSERT_TRUE(words.complete());
    coverage cover;
    hyperspeed_ending_state s;
    s.expedition.cluster = 3;
    s.expedition.resources = {1, 0, 0, 1};
    s.expedition.score = 4 * (365 * 2 + 31);
    for (int v = 0; v < 3; ++v) {
        auto outcome = hyperspeed_outcome(s, 0);
        outcome.variant = v;
        const auto page = make_hyperspeed_ending_page(s, words, outcome);
        const auto make = [&g, page, v] { return g.make_ending_screen(page, v); };
        compare(g, "hs variant " + std::to_string(v), make, only_to_go_on(), cover);
        if (v == 2) {
            compare(g, "hs keys 37", make, every(37), cover);
            compare(g, "hs keys 500", make, every(500), cover);
            compare(g, "hs keys 3", make, every(3), cover);
        }
    }
    compare(g, "hs the game's own", [&g] { return g.make_ending(); }, every(300), cover);
    { // (Without words over the scene or closing words.)
        auto page = make_hyperspeed_ending_page(s, words, hyperspeed_outcome(s, 0));
        page.narration.clear(), page.closing_title.clear(), page.closing_scene.clear();
        compare(
            g, "hs plain", [&g, page] { return g.make_ending_screen(page, 1); }, every(211), cover);
        compare(
            g, "hs plain unhurried", [&g, page] { return g.make_ending_screen(page, 1); },
            only_to_go_on(), cover);
    }
    for (const auto& c : cover.seen)
        std::cout << "  covered: " << c << "\n";
    EXPECT_GE(
        std::ranges::count_if(
            cover.seen, [](const std::string& c) { return c.starts_with("scene left at step"); }),
        2)
        << "a scene cut short by a key, and one played out";
    using p = ending_screen::phase;
    for (const auto ph :
         {p::scene, p::page_in, p::page_wait, p::page_out, p::planet_in, p::tune, p::fades, p::hold,
          p::planet_out, p::closing_in, p::closing_wait, p::closing_scene})
        EXPECT_TRUE(cover.seen.contains("phase " + std::to_string(static_cast<int>(ph))))
            << static_cast<int>(ph);
    for (const auto ph : {p::scene, p::page_wait, p::planet_in, p::hold, p::planet_out,
                          p::closing_wait, p::closing_scene})
        EXPECT_TRUE(cover.seen.contains("key in phase " + std::to_string(static_cast<int>(ph))))
            << static_cast<int>(ph);
    for (const char* need :
         {"scene had words:yes", "scene had words:no", "closing scene ended by a key:yes",
          "closing scene played:yes", "closing scene played:no", "hold left by a key:yes",
          "hold left by a key:no"})
        EXPECT_TRUE(cover.seen.contains(need)) << need;
}

TEST(ending_frames, hyperspeed_draws_a_last_scene_that_ends_of_itself_as_before) {
    const auto dir = starspeed::test::find_game_dir("hyper.exe");
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    vfs::vfs files;
    auto src = vfs::directory_source::open(dir);
    ASSERT_TRUE(src);
    files.mount("game", std::move(*src));
    auto loaded = starspeed::test::hyperspeed_pack::load(files);
    ASSERT_TRUE(loaded) << loaded.error().message;
    auto& g = *loaded.value()->engine();
    ASSERT_NE(g.start_new_game(1), nullptr);
    using namespace games::hyperspeed;
    hyperspeed_ending_words words;
    words.file = *g.content_of_game().ending_words();
    words.program = g.ending_program_words();
    hyperspeed_ending_state s;
    s.expedition.cluster = 3;
    coverage cover;
    // (The first scene again, as the last: it ends of itself.)
    auto page = make_hyperspeed_ending_page(s, words, hyperspeed_outcome(s, 0));
    page.closing_scene = "ending";
    compare(
        g, "hs closing scene to its end", [&g, page] { return g.make_ending_screen(page, 0); },
        [](int tick, int phase) {
            return (phase == static_cast<int>(ending_screen::phase::closing_wait) ||
                    phase == static_cast<int>(ending_screen::phase::page_wait)) &&
                   tick % 50 == 0;
        },
        cover);
    EXPECT_TRUE(cover.seen.contains("closing scene ended by a key:no"));
}
