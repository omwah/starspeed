// Random walks through each game: keys at random from the first menu on, and a few things that must hold
// wherever they lead. They say nothing about what the original does, only that the screens hang together:
//   - the game does not end unasked (no walk can answer the question that ends it);
//   - no screen but the cockpit holds a walk for ever: it is left by the keys that leave;
//   - when the way into a system gives the ship back, its speed is what the throttle is set to.
// STARSPEED_WALKS sets how many walks each game gets, STARSPEED_WALK_SEED which one comes first.
#include "games/common/campaign/campaign.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/hyperspeed/hyperspeed_game.h"
#include "vfs/vfs.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <typeinfo>
#include <vector>

using namespace starspeed;
namespace fs = std::filesystem;

namespace {

constexpr int walk_ticks = 5000, held_too_long = 3000;

fs::path game_dir(const char* marker) {
    const char* env = std::getenv("STARSPEED_DATA");
    if (!env)
        return {};
    const std::string all = env;
    for (std::size_t at = 0; at <= all.size();) {
        const auto end = std::min(all.find(':', at), all.size());
        const fs::path dir = all.substr(at, end - at);
        if (end > at && fs::exists(dir / marker))
            return dir;
        at = end + 1;
    }
    return {};
}

int from_env(const char* name, int otherwise) {
    const char* value = std::getenv(name);
    return value ? std::atoi(value) : otherwise;
}

// The keys a walk presses. (No Y: it is what answers the question about ending the game.)
const std::vector<std::string> keys{
    "return", "return", "return", "escape", "escape", "up",     "down",   "left",   "right",  "space",  "tab",
    "period", "comma",  "a",      "b",      "c",      "e",      "f",      "m",      "n",      "n",      "p",
    "r",      "s",      "t",      "v",      "z",      "1",      "2",      "3",      "4",      "5",      "backspace",
    "keypad_plus",      "keypad_minus"};
const std::vector<std::string> with_alt{"s", "g", "l", "v"};
const std::vector<std::string> leaving{"escape", "return", "space", "escape", "n", "down", "return", "escape"};

void button(games::session& session, const std::string& code, bool down) {
    session.feed({input::input_event::kind::button, "key:" + code, down, 0, 0});
}

void walk(games::session& session, std::uint32_t seed, std::set<std::string>& seen) {
    std::mt19937 random(seed);
    const auto below = [&](std::size_t n) { return static_cast<std::size_t>(random() % n); };
    std::vector<std::pair<int, std::string>> held; // (when each is let go)
    std::uint64_t serial = 0;
    int since = 0;
    const games::screens::combat_screen* cockpit = nullptr;
    bool was_coming_in = false;
    for (int t = 0; t < walk_ticks; ++t) {
        for (auto it = held.begin(); it != held.end();) {
            if (it->first > t) {
                ++it;
                continue;
            }
            button(session, it->second, false);
            it = held.erase(it);
        }
        auto* top = session.screens().top();
        ASSERT_NE(top, nullptr) << "seed " << seed << ", tick " << t << ": the game ended unasked";
        if (top->screen_serial() != serial)
            serial = top->screen_serial(), since = t;
        seen.insert(typeid(*top).name());
        const int stayed = t - since;
        const bool stuck = stayed >= held_too_long && !dynamic_cast<games::screens::combat_screen*>(top);
        ASSERT_LT(stayed >= held_too_long && stuck ? stayed : 0, 2 * held_too_long)
            << "seed " << seed << ", tick " << t << ": no key leaves " << typeid(*top).name();
        if (stuck) {
            if (t % 20 == 0) {
                const auto& key = leaving[static_cast<std::size_t>(t / 20) % leaving.size()];
                button(session, key, true);
                held.emplace_back(t + 2, key);
            }
        } else if (below(12) == 0) {
            // A key, now and then held a while, now and then with a modifier.
            const int length = below(8) == 0 ? 20 + static_cast<int>(below(200)) : 1 + static_cast<int>(below(3));
            std::string key = keys[below(keys.size())];
            if (below(15) == 0) {
                key = with_alt[below(with_alt.size())];
                button(session, "left_alt", true);
                held.emplace_back(t + length + 1, "left_alt");
            } else if (below(25) == 0) {
                button(session, "left_shift", true);
                held.emplace_back(t + length + 1, "left_shift");
            }
            button(session, key, true);
            held.emplace_back(t + length, key);
        }
        ASSERT_TRUE(session.tick()) << "seed " << seed << ", tick " << t << ": the game ended unasked";
        (void)session.draw();
        const auto* now = dynamic_cast<const games::screens::combat_screen*>(session.screens().top());
        if (now && now == cockpit && was_coming_in && !now->coming_in())
            ASSERT_EQ(now->world().objects[0].speed, now->throttle())
                << "seed " << seed << ", tick " << t << ": the speed the way in leaves the ship with";
        cockpit = now;
        was_coming_in = now && now->coming_in();
    }
}

void walks(const char* marker, bool hyperspeed) {
    const auto dir = game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto saves = fs::temp_directory_path() / (std::string("starspeed_walk_") + (hyperspeed ? "2" : "1"));
    const int first = from_env("STARSPEED_WALK_SEED", 1), count = from_env("STARSPEED_WALKS", 12);
    std::set<std::string> seen;
    for (int n = 0; n < count && !::testing::Test::HasFailure(); ++n) {
        const auto seed = static_cast<std::uint32_t>(first + n);
        fs::remove_all(saves);
        if (hyperspeed) {
            auto game = games::hyperspeed::hyperspeed_game::load(files, saves);
            ASSERT_TRUE(game) << game.error().message;
            (*game)->engine()->seed_random(seed);
            games::session session((*game)->font(), games::ui::default_bindings());
            session.screens().push((*game)->make_title_screen());
            if (auto menu = (*game)->make_options_menu())
                session.screens().push(std::move(menu));
            walk(session, seed, seen);
        } else {
            auto game = games::common::campaign::load(files, saves);
            ASSERT_TRUE(game) << game.error().message;
            (*game)->seed_random(seed);
            games::session session((*game)->font(), games::ui::default_bindings());
            session.screens().push((*game)->make_title_screen());
            walk(session, seed, seen);
        }
    }
    std::string all;
    for (const auto& name : seen)
        all += " " + name;
    ::testing::Test::RecordProperty("screens", all);
    if (std::getenv("STARSPEED_WALK_LOG"))
        std::printf("%zu kinds of screen:%s\n", seen.size(), all.c_str());
}

} // namespace

TEST(walks, random_keys_through_the_first_game) { walks("lightspd.exe", false); }
TEST(walks, random_keys_through_the_second_game) { walks("HYPER.EXE", true); }
