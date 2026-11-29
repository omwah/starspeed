// Random walks through each game: keys, pointer movements and clicks at random from the first menu on (and from
// saved games, if any are given), and a few things that must hold wherever they lead. They say nothing about what the original does, only that the screens hang together:
//   - the game does not end unasked (no walk can answer the question that ends it);
//   - no screen but the cockpit holds a walk for ever: it is left by the keys that leave;
//   - when the way into a system gives the ship back, its speed is what the throttle is set to.
// A walk also starts from each game's ending, and every other walk from a save begins by sending the probe.
// STARSPEED_WALKS sets how many walks each start gets, STARSPEED_WALK_SEED which one comes first.
// STARSPEED_WALK_SAVES lists saved games to walk from as well (separated as STARSPEED_DATA's directories are);
// each game takes the ones it can load. STARSPEED_WALK_DUMP names a directory for each walk's record: the screens
// in order with their ticks, fingerprints of the picture now and then, where the random stream ended, and the game
// as saved at the end.
// STARSPEED_WALK_LOG prints the kinds of screen reached and the saves passed over.
#include "games/common/campaign/campaign.h"
#include "games/common/preferences.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/hyperspeed/hyperspeed_game.h"
#include "vfs/vfs.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "game_data.h"

using namespace starspeed;
namespace fs = std::filesystem;

namespace {

constexpr int walk_ticks = 5000, held_too_long = 3000;

int from_env(const char* name, int otherwise) {
    const char* value = std::getenv(name);
    return value ? std::atoi(value) : otherwise;
}

// The keys a walk presses. (No Y: it is what answers the question about ending the game.)
const std::vector<std::string> keys{
    "return", "return", "return", "escape", "escape", "up",     "down",   "left",   "right",  "space",  "tab",
    ".",      ",",      "a",      "b",      "c",      "e",      "f",      "h",      "i",      "m",      "n",
    "n",      "p",      "p",      "x",      "=",      "_",
    "r",      "s",      "t",      "v",      "z",      "1",      "2",      "3",      "4",      "5",      "backspace",
    "keypad_plus",      "keypad_minus"};
const std::vector<std::string> with_alt{"s", "g", "l", "v"};
const std::vector<std::string> leaving{"escape", "return", "space", "escape", "n", "down", "return", "escape"};

void button(games::session& session, const std::string& code, bool down) {
    session.feed({input::input_event::kind::button, "key:" + code, down, 0, 0});
}

/// A screen coming to the front: when, and which.
struct transition {
    int tick;
    std::string name;
};

void pointer(games::session& session, int x, int y) {
    session.feed({input::input_event::kind::pointer, "", false, x, y});
}

/// What a picture on show looked like: a fingerprint of its pixels and colours.
std::uint64_t fingerprint(const content::image& shown) {
    std::uint64_t hash = 0xcbf29ce484222325ull; // (FNV-1a)
    const auto add = [&hash](std::uint8_t byte) { hash = (hash ^ byte) * 0x100000001b3ull; };
    for (const auto byte : shown.pixels)
        add(byte);
    if (shown.pal)
        for (const auto& colour : shown.pal->colors)
            add(colour.r), add(colour.g), add(colour.b);
    return hash;
}

constexpr int ticks_a_picture = 50;

/// @param pictures one line for a picture in every `ticks_a_picture` ticks: when, its fingerprint, the screen
/// @param probe_first whether the walk begins by sending the probe and waiting for what answers
/// @param ticks how many ticks the walk ran
void walk(games::session& session, std::uint32_t seed, bool probe_first, std::vector<transition>& seen,
          std::vector<std::string>& pictures, int& ticks) {
    std::mt19937 random(seed);
    const auto below = [&](std::size_t n) { return static_cast<std::size_t>(random() % n); };
    std::vector<std::pair<int, std::string>> held;    // (when each is let go)
    std::vector<std::pair<int, std::string>> clicked; // (the mouse's buttons, likewise)
    int x = 160, y = 100;
    int quiet_until = 0; // (a walk now and then waits: a probe or a journey takes its time)
    if (probe_first) {
        constexpr int cockpit_settles = 200, probe_answers = 1500;
        for (int t = 0; t < cockpit_settles; ++t)
            ASSERT_TRUE(session.tick());
        button(session, "p", true);
        held.emplace_back(2, "p");
        quiet_until = probe_answers;
    }
    std::uint64_t serial = 0;
    int since = 0;
    const games::screens::combat_screen* cockpit = nullptr;
    bool was_coming_in = false;
    for (int t = 0; t < walk_ticks; ++t) {
        ticks = t;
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
        const bool another = top->screen_serial() != serial;
        if (another)
            serial = top->screen_serial(), since = t;
        if (another || seen.empty() || seen.back().name != top->name())
            seen.push_back({t, std::string(top->name())});
        const int stayed = t - since;
        const bool stuck = stayed >= held_too_long && !dynamic_cast<games::screens::combat_screen*>(top);
        ASSERT_LT(stayed >= held_too_long && stuck ? stayed : 0, 2 * held_too_long)
            << "seed " << seed << ", tick " << t << ": no key leaves " << top->name();
        if (stuck) {
            if (t % 20 == 0) {
                const auto& key = leaving[static_cast<std::size_t>(t / 20) % leaving.size()];
                button(session, key, true);
                held.emplace_back(t + 2, key);
            }
        } else if (t < quiet_until) {
        } else if (below(1500) == 0) {
            quiet_until = t + 300 + static_cast<int>(below(1500));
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
        } else if (below(40) == 0) {
            // The pointer, moved a little or to anywhere in the picture.
            if (below(2) == 0)
                x = static_cast<int>(below(320)), y = static_cast<int>(below(200));
            else
                x = std::clamp(x + static_cast<int>(below(65)) - 32, 0, 319),
                y = std::clamp(y + static_cast<int>(below(65)) - 32, 0, 199);
            pointer(session, x, y);
        } else if (below(60) == 0) {
            const std::string click = below(4) == 0 ? "mouse:right" : "mouse:left";
            session.feed({input::input_event::kind::button, click, true, 0, 0});
            clicked.emplace_back(t + 1 + static_cast<int>(below(4)), click);
        }
        for (auto it = clicked.begin(); it != clicked.end();) {
            if (it->first > t) {
                ++it;
                continue;
            }
            session.feed({input::input_event::kind::button, it->second, false, 0, 0});
            it = clicked.erase(it);
        }
        ASSERT_TRUE(session.tick()) << "seed " << seed << ", tick " << t << ": the game ended unasked";
        const auto& shown = session.draw();
        if (t % ticks_a_picture == 0) {
            std::ostringstream line;
            line << t << ' ' << std::hex << fingerprint(shown) << ' ' << session.screens().top()->name();
            pictures.push_back(line.str());
        }
        const auto* now = dynamic_cast<const games::screens::combat_screen*>(session.screens().top());
        if (now && now == cockpit && was_coming_in && !now->coming_in())
            ASSERT_EQ(now->world().objects[0].speed, now->throttle())
                << "seed " << seed << ", tick " << t << ": the speed the way in leaves the ship with";
        cockpit = now;
        was_coming_in = now && now->coming_in();
    }
}

/// A game loaded afresh, with the screens it starts with. With a save, the saved cockpit is on top of them.
struct started {
    std::unique_ptr<games::hyperspeed::hyperspeed_game> second;
    std::unique_ptr<games::common::campaign> first;
    std::unique_ptr<games::session> session;
    games::common::campaign* engine = nullptr;
};

void start(started& out, vfs::vfs& files, bool hyperspeed, const fs::path& save_dir, std::uint32_t seed) {
    // As the program starts it: with settings, so the menus it adds are there. (No file: nothing is written.)
    const auto kept = std::make_shared<games::preferences>(settings::settings{});
    if (hyperspeed) {
        auto game = games::hyperspeed::hyperspeed_game::load(files, save_dir);
        ASSERT_TRUE(game) << game.error().message;
        out.second = std::move(*game);
        out.engine = out.second->engine();
        out.engine->seed_random(seed);
        out.engine->set_preferences(kept);
        out.session = std::make_unique<games::session>(out.second->font(), games::ui::default_bindings());
        out.session->set_preferences(kept);
        out.session->screens().push(out.second->make_title_screen());
        if (auto menu = out.second->make_options_menu())
            out.session->screens().push(std::move(menu));
    } else {
        auto game = games::common::campaign::load(files, save_dir);
        ASSERT_TRUE(game) << game.error().message;
        out.first = std::move(*game);
        out.engine = out.first.get();
        out.engine->seed_random(seed);
        out.engine->set_preferences(kept);
        out.session = std::make_unique<games::session>(out.first->font(), games::ui::default_bindings());
        out.session->set_preferences(kept);
        out.session->screens().push(out.first->make_title_screen());
    }
}

void dump(const fs::path& to, const std::string& name, started& game, const std::vector<transition>& transitions,
          const std::vector<std::string>& pictures, int ticks) {
    fs::create_directories(to);
    std::ofstream out(to / (name + ".txt"));
    for (const auto& t : transitions)
        out << t.tick << ' ' << t.name << '\n';
    for (const auto& line : pictures)
        out << "picture " << line << '\n';
    out << "ticks " << ticks + 1 << '\n';
    out << "random " << game.engine->chance().state() << '\n';
    const auto saved = game.engine->save_to(to / (name + ".json"));
    out << "save " << (saved ? "written" : saved.error().message) << '\n';
    EXPECT_TRUE(out) << "cannot write " << (to / name).string() << ".txt";
}

void walks(const char* marker, bool hyperspeed) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const std::string game_name = hyperspeed ? "2" : "1";
    const auto saves = fs::temp_directory_path() / ("starspeed_walk_" + game_name);
    const int first = from_env("STARSPEED_WALK_SEED", 1), count = from_env("STARSPEED_WALKS", 12);
    const char* list = std::getenv("STARSPEED_WALK_SAVES");
    const char* dump_to = std::getenv("STARSPEED_WALK_DUMP");
    const bool log = std::getenv("STARSPEED_WALK_LOG") != nullptr;

    // Where the walks start: the first menu, the ending, and each listed save this game can load.
    const fs::path menu, ending = "ending";
    std::vector<fs::path> starts{menu, ending};
    const auto listed = starspeed::test::split_data_list(list ? list : "");
    for (const auto& file : listed) {
        ASSERT_TRUE(fs::is_regular_file(file)) << "no saved game at " << file.string();
        fs::remove_all(saves);
        started game;
        ASSERT_NO_FATAL_FAILURE(start(game, files, hyperspeed, saves, 1));
        if (const auto loaded = game.engine->load_from(file))
            starts.push_back(file);
        else if (log)
            std::printf("not for this game: %s (%s)\n", file.string().c_str(), loaded.error().message.c_str());
    }
    EXPECT_TRUE(listed.empty() || starts.size() > 2) << "this game could load none of STARSPEED_WALK_SAVES";

    std::set<std::string> seen;
    for (const auto& from : starts) {
        for (int n = 0; n < count && !::testing::Test::HasFailure(); ++n) {
            const auto seed = static_cast<std::uint32_t>(first + n);
            fs::remove_all(saves);
            started game;
            ASSERT_NO_FATAL_FAILURE(start(game, files, hyperspeed, saves, seed));
            // (A save's file name, with the folder it is in: two folders may use the same names.)
            std::string label = "game" + game_name;
            if (from == ending) {
                auto screen = game.engine->make_ending();
                ASSERT_TRUE(screen) << "no ending";
                game.session->screens().push(std::move(screen));
                label += "_ending";
            } else if (from != menu) {
                auto cockpit = game.engine->load_from(from);
                ASSERT_TRUE(cockpit) << from.string() << ": " << cockpit.error().message;
                game.session->screens().push(std::move(*cockpit));
                game.engine->seed_random(seed);
                label += "_" + from.parent_path().filename().string() + "_" + from.stem().string();
            }
            SCOPED_TRACE(label);
            std::vector<transition> transitions;
            std::vector<std::string> pictures;
            int ticks = 0;
            walk(*game.session, seed, from != menu && from != ending && n % 2 == 0, transitions,
                 pictures, ticks);
            for (const auto& t : transitions)
                seen.insert(t.name);
            if (dump_to && !::testing::Test::HasFailure())
                dump(dump_to, label + "_" + std::to_string(seed), game, transitions, pictures, ticks);
        }
    }
    std::string all;
    for (const auto& name : seen)
        all += " " + name;
    ::testing::Test::RecordProperty("screens", all);
    if (log)
        std::printf("%zu kinds of screen:%s\n", seen.size(), all.c_str());
}

} // namespace

TEST(walks, random_keys_through_the_first_game) { walks("lightspd.exe", false); }
TEST(walks, random_keys_through_the_second_game) { walks("HYPER.EXE", true); }
