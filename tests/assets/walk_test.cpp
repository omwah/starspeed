// Random walks through each game: keys, pointer movements and clicks at random from the first menu
// on (and from saved games, if any are given), and a few things that must hold wherever they lead.
// They say nothing about what the original does, only that the screens hang together:
//   - the game does not end unasked (no walk can answer the question that ends it);
//   - no screen but the cockpit holds a walk for ever: it is left by the keys that leave;
//   - when the way into a system gives the ship back, its speed is what the throttle is set to.
// A walk also starts from each game's ending, and every other walk from a save begins by sending
// the probe. STARSPEED_WALKS sets how many walks each start gets, STARSPEED_WALK_SEED which one
// comes first. STARSPEED_WALK_SAVES lists saved games to walk from as well (separated as
// STARSPEED_DATA's directories are); each game takes the ones it can load. STARSPEED_WALK_DUMP
// names a directory for each walk's record: the screens in order with their ticks, fingerprints of
// the picture now and then, the sounds asked for with their ticks, where the random stream ended,
// and the game as saved at the end. STARSPEED_WALK_LOG prints the kinds of screen reached and the
// saves passed over.
#include "audio/cue_map.h"
#include "audio/sound_driver.h"
#include "ext/mod_manifest.h"
#include "game_data.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/hooks/front_end.h"
#include "games/common/host/game_host.h"
#include "games/common/preferences.h"
#include "games/common/replay.h"
#include "games/common/screens/engine_room.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/dos16/combat/combat.h"
#include "games/dos16/combat/dos_fight.h"
#include "hyperspeed_pack.h"
#include "input/recording.h"
#include "original_campaign.h"
#include "temp_root.h"
#include "test_presentations.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace starspeed;
namespace fs = std::filesystem;

namespace {

// What `screen_order` gives for each game (recorded before the campaign asked a flow where to go
// next).
const std::string kept_order_first =
    "main_menu quit_prompt main_menu quit_prompt main_menu quit_prompt main_menu quit_prompt "
    "main_menu settings main_menu quit_prompt main_menu settings main_menu quit_prompt main_menu "
    "quit_prompt main_menu settings main_menu quit_prompt main_menu view_clusters main_menu "
    "view_clusters main_menu view_clusters ship_view view_clusters main_menu cockpit chart cockpit "
    "chart\n"
    "main_menu quit_prompt main_menu view_clusters main_menu quit_prompt main_menu view_clusters "
    "main_menu view_clusters ship_view view_clusters ship_view view_clusters main_menu "
    "view_clusters ship_view view_clusters ship_view view_clusters ship_view view_clusters "
    "ship_view view_clusters ship_view view_clusters ship_view view_clusters main_menu quit_prompt "
    "main_menu quit_prompt main_menu quit_prompt main_menu quit_prompt main_menu settings "
    "main_menu settings main_menu quit_prompt main_menu quit_prompt main_menu quit_prompt "
    "main_menu file_dialog main_menu quit_prompt main_menu file_dialog main_menu quit_prompt "
    "main_menu cockpit chart cockpit pause_menu cockpit\n"
    "main_menu cockpit pause_menu cockpit engine_room cockpit chart handoff chart cockpit docking "
    "cockpit engine_room cockpit status_page cockpit file_dialog cockpit pause_menu cockpit "
    "pause_menu cockpit chart system_page chart cockpit\n";
const std::string kept_order_second =
    "main_menu cluster_menu cockpit chart cockpit chart cockpit pause_menu cockpit chart cockpit "
    "chart system_page chart system_page chart cockpit chart cockpit pause_menu cockpit\n"
    "main_menu settings main_menu settings main_menu settings settings_keys settings main_menu "
    "settings main_menu quit_prompt main_menu quit_prompt main_menu quit_prompt main_menu settings "
    "main_menu settings main_menu cluster_menu main_menu file_dialog main_menu quit_prompt "
    "main_menu quit_prompt main_menu settings main_menu quit_prompt main_menu practice_clusters "
    "alien_menu practice_clusters main_menu practice_clusters\n"
    "main_menu file_dialog main_menu file_dialog main_menu file_dialog main_menu file_dialog "
    "main_menu file_dialog main_menu cluster_menu cockpit pause_menu cockpit chart cockpit chart "
    "handoff chart cockpit pause_menu cockpit chart handoff chart cockpit\n";
constexpr std::uint64_t kept_ticks_first = 0x414bdbfc8377fc1cull,
                        kept_ticks_second = 0xdbd754da559c5e3full;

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

/// Puts the pointer at a unit of the screen, where `per_unit` pixels of the picture make one: at
/// its first. (A move by whole units steers alike in both walks; moves by parts of one steer by
/// what the pixels add up to.)
void pointer(games::session& session, int x, int y, int per_unit) {
    session.feed({input::input_event::kind::pointer, "", false, x * per_unit, y * per_unit});
}

/// A picture of `per_unit` pixels to a unit brought down to one.
content::image reduced(const content::image& shown, int per_unit) {
    content::image out = shown;
    out.width = shown.width / per_unit;
    out.height = shown.height / per_unit;
    out.pixels.resize(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height));
    for (int y = 0; y < out.height; ++y)
        for (int x = 0; x < out.width; ++x)
            out.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) +
                       static_cast<std::size_t>(x)] =
                shown.pixels[static_cast<std::size_t>(y * per_unit) *
                                 static_cast<std::size_t>(shown.width) +
                             static_cast<std::size_t>(x * per_unit)];
    return out;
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

/// A driver that plays nothing and notes what it is asked for, and at which tick of the walk.
struct play_log final : audio::sound_driver {
    void play(int effect, int argument) override {
        lines.push_back(std::to_string(at) + ' ' + std::to_string(effect) + ' ' +
                        std::to_string(argument));
    }
    void stop() override { lines.push_back(std::to_string(at) + " stop"); }
    void tick() override {}

    int at = -1; ///< the walk's tick (-1: before its first)
    std::vector<std::string> lines;
};

/// @param pictures one line for a picture in every `ticks_a_picture` ticks: when, its fingerprint,
/// the screen
/// @param probe_first whether the walk begins by sending the probe and waiting for what answers
/// @param ticks how many ticks the walk ran
/// @param draws how often the picture is drawn after each tick (empty: once)
/// @param after called after each tick and its drawing
/// @param per_unit the pixels of the picture to a unit of the screen, as the session's presentation
/// has it
/// @param sounds told which tick it is, when the session's sounds go to it
void walk(games::session& session, std::uint32_t seed, bool probe_first,
          std::vector<transition>& seen, std::vector<std::string>& pictures, int& ticks,
          const std::function<int()>& draws = {}, const std::function<void(int)>& after = {},
          int per_unit = 1, play_log* sounds = nullptr) {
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
            pointer(session, x, y, per_unit);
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
        if (sounds)
            sounds->at = t;
        ASSERT_TRUE(session.tick()) << "seed " << seed << ", tick " << t << ": the game ended unasked";
        const content::image* shown = nullptr;
        for (int n = draws ? draws() : 1; n > 0; --n)
            shown = &session.draw();
        if (shown && t % ticks_a_picture == 0) {
            std::ostringstream line;
            line << t << ' ' << std::hex
                 << fingerprint(per_unit > 1 ? reduced(*shown, per_unit) : *shown) << ' '
                 << session.screens().top()->name();
            pictures.push_back(line.str());
        }
        if (after)
            after(t);
        const auto* now = dynamic_cast<const games::screens::combat_screen*>(session.screens().top());
        if (now && now == cockpit && was_coming_in && !now->coming_in()) {
            ASSERT_EQ(now->sim().dos()->world_ref().objects[0].speed, now->throttle())
                << "seed " << seed << ", tick " << t
                << ": the speed the way in leaves the ship with";
        }
        cockpit = now;
        was_coming_in = now && now->coming_in();
    }
}

/// A game loaded afresh, with the screens it starts with. With a save, the saved cockpit is on top of them.
struct started {
    std::unique_ptr<starspeed::test::hyperspeed_pack> second;
    std::unique_ptr<games::common::campaign> first;
    std::unique_ptr<play_log> sounds = std::make_unique<play_log>();
    std::unique_ptr<audio::cue_player> player; ///< what plays the game's cues into `sounds`
    std::unique_ptr<games::session> session;
    games::common::campaign* engine = nullptr;
};

std::unique_ptr<games::session> session_of(games::common::campaign& engine,
                                           const content::font& font,
                                           const std::function<void(ext::registry&)>& drawing) {
    games::present::presentation* presentation = nullptr;
    if (drawing) {
        drawing(engine.services());
        presentation = &engine.presentation_service();
    }
    return std::make_unique<games::session>(font, games::ui::default_bindings(), content::font{},
                                            presentation);
}

/// @param drawing where the session and the game take their presentation from, in place of the
/// program's own: what it gives is put over the game's
void start(started& out, vfs::vfs& files, bool hyperspeed, const fs::path& save_dir,
           std::uint32_t seed, const std::function<void(ext::registry&)>& drawing = {}) {
    // As the program starts it: with settings, so the menus it adds are there. (No file: nothing is written.)
    const auto kept = std::make_shared<games::preferences>(settings::settings{});
    if (hyperspeed) {
        auto game = starspeed::test::hyperspeed_pack::load(files, save_dir);
        ASSERT_TRUE(game) << game.error().message;
        out.second = std::move(*game);
        out.engine = out.second->engine();
        out.engine->seed_random(seed);
        out.engine->set_preferences(kept);
        out.session = session_of(*out.engine, out.second->font(), drawing);
        out.session->set_preferences(kept);
        out.player = std::make_unique<audio::cue_player>(out.engine->data().cues, *out.sounds);
        out.session->set_sound(out.player.get());
        out.session->screens().push(out.second->make_title_screen());
        if (auto menu = out.second->make_options_menu())
            out.session->screens().push(std::move(menu));
    } else {
        auto game = test_support::load_original(files, save_dir);
        ASSERT_TRUE(game) << game.error().message;
        out.first = std::move(*game);
        out.engine = out.first.get();
        out.engine->seed_random(seed);
        out.engine->set_preferences(kept);
        out.session = session_of(*out.engine, out.first->font(), drawing);
        out.session->set_preferences(kept);
        out.player = std::make_unique<audio::cue_player>(out.engine->data().cues, *out.sounds);
        out.session->set_sound(out.player.get());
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
    for (const auto& line : game.sounds->lines)
        out << "sound " << line << '\n';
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
    const auto saves = starspeed::test_files::temp_root() / ("starspeed_walk_" + game_name);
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
                 pictures, ticks, {}, {}, 1, game.sounds.get());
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

/// The numbers a fight and the game stand at.
void note(std::ostringstream& out, int tick, const started& game) {
    out << tick << " random " << game.engine->chance().state();
    if (const auto* cockpit = dynamic_cast<const games::screens::combat_screen*>(game.session->screens().top())) {
        const auto& world = cockpit->sim().dos()->world_ref();
        for (int i = 0; i < world.count; ++i) {
            const auto& o = world.objects[static_cast<std::size_t>(i)];
            out << " | " << o.x << ' ' << o.y << ' ' << o.z << ' ' << o.state() << ' ' << o.model << ' ' << o.cooldown
                << ' ' << int{o.flash} << ' ' << o.hull << ' ' << o.damage_taken;
        }
    }
    out << '\n';
}

/// Walks twice with the same keys from the first menu, a fight and the ending: once as the program
/// draws, and once with two pixels of the picture to a unit and the pointer told in those. The
/// screens, the ticks, the random stream, the models asked for, the game as saved, and the picture
/// brought down to a pixel a unit must come out the same.
void drawn_larger(const char* marker, bool hyperspeed) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto saves = starspeed::test_files::temp_root() /
                       (std::string("starspeed_larger_") + (hyperspeed ? "2" : "1"));
    const int first = from_env("STARSPEED_WALK_SEED", 1), count = from_env("STARSPEED_WALKS", 2);
    enum class from { menu, fight, ending };
    std::size_t models = 0;
    for (const auto start_at : {from::menu, from::fight, from::ending}) {
        for (int n = 0; n < count; ++n) {
            const auto seed = static_cast<std::uint32_t>(first + n);
            std::array<std::string, 2> went;
            for (int run = 0; run < 2; ++run) {
                const int per_unit =
                    run == 0 ? 1 : 2 + n % 3; // (two pixels to a unit, three, four)
                fs::remove_all(saves);
                std::vector<std::string> drawn;
                started game;
                ASSERT_NO_FATAL_FAILURE(
                    start(game, files, hyperspeed, saves, seed, [&](ext::registry& services) {
                        services.decorate<games::present::presentation>(
                            "test",
                            [&](std::unique_ptr<games::present::presentation> below)
                                -> std::unique_ptr<games::present::presentation> {
                                return std::make_unique<starspeed::test::test_presentation>(
                                    std::move(below), per_unit, drawn);
                            });
                    }));
                if (start_at == from::fight) {
                    auto fight = game.engine->make_combat(2, 2);
                    ASSERT_TRUE(fight);
                    game.session->screens().push(std::move(fight));
                } else if (start_at == from::ending) {
                    auto screen = game.engine->make_ending();
                    ASSERT_TRUE(screen);
                    game.session->screens().push(std::move(screen));
                }
                std::vector<transition> transitions;
                std::vector<std::string> pictures;
                std::ostringstream out;
                int ticks = 0;
                walk(
                    *game.session, seed, false, transitions, pictures, ticks, {},
                    [&](int t) {
                        // A stick is pushed now and then, and the pointer is put where a screen
                        // asks for it, as the program puts it. (Only left and up: stopped at the
                        // other edges, the pointer would rest at a unit's last pixel in one walk,
                        // and the next move would steer a step differently.)
                        constexpr int every = 400, held = 12;
                        if (t % every == every / 2) {
                            const int turn = (t / every + static_cast<int>(seed)) % 4;
                            game.session->feed({input::input_event::kind::stick,
                                                {},
                                                false,
                                                turn < 2 ? (turn ? -120 : -50) : 0,
                                                turn >= 2 ? (turn == 2 ? -90 : -30) : 0});
                        } else if (t % every == every / 2 + held) {
                            game.session->feed({input::input_event::kind::stick, {}, false, 0, 0});
                        }
                        if (const auto place = game.session->take_pointer_place()) {
                            EXPECT_EQ(place->first % per_unit, 0);
                            out << t << " pointer put at " << place->first / per_unit << ' '
                                << place->second / per_unit << '\n';
                        }
                        if (t % 10 == 0)
                            note(out, t, game);
                    },
                    per_unit);
                ASSERT_FALSE(::testing::Test::HasFailure()) << "seed " << seed;
                const auto& shown = game.session->draw();
                const auto space = game.session->screens().layout();
                EXPECT_EQ(shown.width, space.width * per_unit);
                EXPECT_EQ(shown.height, space.height * per_unit);
                for (const auto& t : transitions)
                    out << t.tick << ' ' << t.name << '\n';
                for (const auto& line : pictures)
                    out << "picture " << line << '\n';
                for (const auto& line : drawn)
                    out << "model " << line << '\n';
                out << "ticks " << ticks + 1 << '\n';
                const auto file = saves / "walked.json";
                fs::create_directories(saves);
                if (game.engine->save_to(file)) {
                    std::ifstream in(file);
                    out << in.rdbuf();
                }
                models += drawn.size();
                went[static_cast<std::size_t>(run)] = out.str();
            }
            std::istringstream once(went[0]), larger(went[1]);
            std::string a, b;
            while (std::getline(once, a) && std::getline(larger, b) && a == b) {
            }
            ASSERT_TRUE(went[0] == went[1]) << "start " << static_cast<int>(start_at) << ", seed "
                                            << seed << "\nas drawn: " << a << "\nlarger:   " << b;
        }
    }
    EXPECT_GT(models, 0u) << "no walk drew a model";
}

/// Walks twice with the same keys from the first menu, from fights and from the status page with a planet settled,
/// drawing once after every tick and then none to three times: the screens, the random stream, the fights and the
/// game as saved must come out the same.
void drawn_however_often(const char* marker, bool hyperspeed) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto saves = starspeed::test_files::temp_root() /
                       (std::string("starspeed_drawn_") + (hyperspeed ? "2" : "1"));
    const int first = from_env("STARSPEED_WALK_SEED", 1), count = from_env("STARSPEED_WALKS", 2);
    enum class from { menu, fight, other_fight, status };
    for (const auto start_at : {from::menu, from::fight, from::other_fight, from::status}) {
        for (int n = 0; n < count; ++n) {
            const auto seed = static_cast<std::uint32_t>(first + n);
            std::array<std::string, 2> went;
            for (int often = 0; often < 2; ++often) {
                fs::remove_all(saves);
                started game;
                ASSERT_NO_FATAL_FAILURE(start(game, files, hyperspeed, saves, seed));
                if (start_at == from::fight || start_at == from::other_fight) {
                    auto fight = start_at == from::fight ? game.engine->make_combat(2, 2)
                                                         : game.engine->make_combat(5, 3);
                    ASSERT_TRUE(fight);
                    game.session->screens().push(std::move(fight));
                } else if (start_at == from::status) {
                    game.session->screens().push(game.engine->make_plain_title_screen());
                    game.session->tap("key:return");
                    auto& world = game.engine->world();
                    for (const auto e : world.view<games::system_deposits>()) {
                        world.get<games::system_deposits>(e).slots[0] = 0x14; // (a planet settled)
                        break;
                    }
                    auto page = game.engine->make_status_page();
                    ASSERT_TRUE(page);
                    game.session->screens().push(std::move(page));
                }
                std::mt19937 chance(seed + 1000);
                std::function<int()> draws;
                // (A page just opened goes undrawn for a while, so that a key can close it before it was ever drawn.)
                int undrawn = start_at == from::status ? 200 : 0;
                if (often)
                    draws = [&chance, &undrawn] { return undrawn-- > 0 ? 0 : static_cast<int>(chance() % 4); };
                std::vector<transition> transitions;
                std::vector<std::string> pictures;
                std::ostringstream out;
                int ticks = 0;
                walk(*game.session, seed, false, transitions, pictures, ticks, draws, [&](int t) {
                    if (t % 10 == 0)
                        note(out, t, game);
                });
                ASSERT_FALSE(::testing::Test::HasFailure()) << "seed " << seed;
                for (const auto& t : transitions)
                    out << t.tick << ' ' << t.name << '\n';
                const auto file = saves / "walked.json";
                fs::create_directories(saves);
                if (game.engine->save_to(file)) {
                    std::ifstream in(file);
                    out << in.rdbuf();
                }
                went[static_cast<std::size_t>(often)] = out.str();
            }
            // (The first line that differs says where the two parted.)
            std::istringstream once(went[0]), often(went[1]);
            std::string a, b;
            while (std::getline(once, a) && std::getline(often, b) && a == b) {
            }
            ASSERT_TRUE(went[0] == went[1]) << "start " << static_cast<int>(start_at) << ", seed " << seed
                                            << "\nonce:   " << a << "\nrandom: " << b;
        }
    }
}

/// A fight flown by a pilot that turns to the nearest enemy and fires, drawn once after every tick and then none to
/// three times, at each graphics detail: the ships, their explosions and flashes and the random stream stay the same.
void fought_however_often_drawn(const char* marker, bool hyperspeed) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto saves = starspeed::test_files::temp_root() /
                       (std::string("starspeed_fought_") + (hyperspeed ? "2" : "1"));
    int exploded = 0;
    // (Nine rounds, each fight at each detail; with STARSPEED_WALKS=1 three, in which each fight
    // and each detail comes once.)
    const int apart = from_env("STARSPEED_WALKS", 9) == 1 ? 4 : 1;
    for (int round = 0; round < 9; round += apart) {
        // (single ships of two species, and the first one's carrier with its turrets)
        const int detail_steps = round % 3, species = round / 3 == 1 ? 5 : 2;
        const int level = round / 3 == 0 ? 2 : round / 3 == 1 ? 3 : 0;
        std::array<std::vector<std::string>, 2> went;
        for (int often = 0; often < 2; ++often) {
            fs::remove_all(saves);
            started game;
            ASSERT_NO_FATAL_FAILURE(start(game, files, hyperspeed, saves, 7));
            game.session->screens().push(game.engine->make_plain_title_screen());
            auto pushed = game.engine->make_combat(species, level);
            auto* fight = dynamic_cast<games::screens::combat_screen*>(pushed.get());
            ASSERT_NE(fight, nullptr);
            game.session->screens().push(std::move(pushed));
            std::mt19937 chance(1000);
            const auto step = [&](const std::string& key, bool down) {
                button(*game.session, key, down);
                game.session->tick();
                for (int n = often ? static_cast<int>(chance() % 4) : 1; n > 0; --n)
                    game.session->draw();
                std::ostringstream line;
                note(line, static_cast<int>(went[static_cast<std::size_t>(often)].size()), game);
                went[static_cast<std::size_t>(often)].push_back(line.str());
            };
            for (int n = 0; n < detail_steps; ++n) { // (Alt-D: a step down in detail)
                button(*game.session, "left_alt", true);
                step("d", true);
                step("d", false);
                button(*game.session, "left_alt", false);
            }
            step("keypad_plus", true);
            step("keypad_plus", false);
            for (int t = 0; t < 6000 && game.session->screens().top() == fight && !fight->won(); ++t) {
                const auto& w = fight->sim().dos()->world_ref();
                int best = -1, nearest = 1 << 30;
                const auto& from = w.objects[static_cast<std::size_t>(w.viewpoint)];
                for (int i = 2; i < w.count; ++i) {
                    const auto& o = w.objects[static_cast<std::size_t>(i)];
                    // (A missile or a fighter being flown goes for the parts on the ships, category 7, whose turrets
                    // fire on it; the ship itself goes for the ships.)
                    const bool craft = w.viewpoint > 1 && w.objects[static_cast<std::size_t>(w.viewpoint)].category < 4;
                    if (o.state() == 0 || (o.category == 7) != craft || (o.owner & 0x7F) != species)
                        continue;
                    const int d = std::abs(o.x - from.x) + std::abs(o.y - from.y) + std::abs(o.z - from.z);
                    if (d < nearest)
                        best = i, nearest = d;
                }
                if (best < 0)
                    break;
                for (const auto& o : w.objects)
                    exploded += o.state() == 0x8000;
                // (steered from whatever is being flown: a missile or a fighter once one is launched)
                const auto a = games::combat::aim_at(w.objects[static_cast<std::size_t>(w.viewpoint)],
                                                     w.objects[static_cast<std::size_t>(best)]);
                const int yaw = static_cast<int>(a.yaw_error), pitch = static_cast<int>(a.pitch_error);
                const std::string key = std::abs(yaw) > 0x0300     ? (yaw > 0 ? "right" : "left")
                                        : std::abs(pitch) > 0x0300 ? (pitch > 0 ? "up" : "down")
                                                                   : "return";
                step(key, true);
                step(key, false);
                if (t % 23 == 22) {
                    // (Weapons, missiles and views, none of which opens a page.)
                    static const std::array<const char*, 12> others{"1",   "2", "3", "4", "5",     "v",
                                                                    "tab", "m", "f", "k", "space", "g"};
                    const std::string other = others[static_cast<std::size_t>(t / 23) % others.size()];
                    step(other, true);
                    step(other, false);
                    if (game.session->screens().top() != fight) {
                        step("escape", true);
                        step("escape", false);
                    }
                }
            }
        }
        EXPECT_GT(went[0].size(), 500u) << "species " << species << ", level " << level << ": hardly flown";
        std::size_t at = 0;
        while (at < went[0].size() && at < went[1].size() && went[0][at] == went[1][at])
            ++at;
        ASSERT_TRUE(went[0] == went[1]) << "species " << species << ", detail stepped down " << detail_steps
                                        << " times\nonce:   "
                                        << (at < went[0].size() ? went[0][at] : "") << "random: "
                                        << (at < went[1].size() ? went[1][at] : "");
    }
    EXPECT_GT(exploded, 0) << "nothing was destroyed";
}

/// Conversations answered at random, each new node's words scrolled down at once, drawn after every tick and then only
/// after each scroll: the same pictures and the same random stream.
void talked_hardly_drawn(const char* marker, bool hyperspeed) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto saves = starspeed::test_files::temp_root() /
                       (std::string("starspeed_talked_") + (hyperspeed ? "2" : "1"));
    int talks = 0;
    for (int species = 5; species <= 6; ++species) { // (two whose talks reach long speeches)
        for (int way = 0; way < 12; ++way) { // (the answers differ from way to way)
            const int kind = way % 3;
            std::array<std::string, 2> went;
            for (int hardly = 0; hardly < 2; ++hardly) {
                fs::remove_all(saves);
                started game;
                ASSERT_NO_FATAL_FAILURE(start(game, files, hyperspeed, saves, 3));
                game.session->screens().push(game.engine->make_plain_title_screen());
                game.session->tap("key:return");
                auto talk = game.engine->meet(species, kind);
                if (!talk)
                    continue;
                const auto* talking = talk.get();
                game.session->screens().push(std::move(talk));
                std::mt19937 random(static_cast<std::uint32_t>(species * 16 + way));
                std::ostringstream out;
                const auto tick = [&](int many) {
                    for (int n = 0; n < many && game.session->screens().top() == talking; ++n) {
                        game.session->tick();
                        if (!hardly)
                            game.session->draw();
                    }
                };
                const auto tap = [&](const std::string& key) {
                    button(*game.session, key, true);
                    tick(1);
                    button(*game.session, key, false);
                };
                for (int node = 0; node < 20 && game.session->screens().top() == talking; ++node) {
                    tick(25);
                    tap("pagedown");
                    tick(15);
                    out << std::hex << fingerprint(game.session->draw()) << std::dec << " random "
                        << game.engine->chance().state() << '\n';
                    for (int n = static_cast<int>(random() % 4); n > 0; --n) {
                        tap(random() % 2 ? "right" : "down");
                        tick(2);
                    }
                    tap("return");
                }
                went[static_cast<std::size_t>(hardly)] = out.str();
                talks += hardly;
            }
            EXPECT_TRUE(went[1] == went[0]) << "species " << species << ", way " << way;
        }
    }
    EXPECT_GT(talks, 5);
}

/// Page Down before the words are up does nothing to them; once they are, it scrolls a long speech.
void early_page_down(const char* marker, bool hyperspeed) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto saves = starspeed::test_files::temp_root() /
                       (std::string("starspeed_early_") + (hyperspeed ? "2" : "1"));
    // The words' window after Page Down at the given tick (never, for 0), the talk starting in the given state.
    const auto words = [&](const std::string& state, int at, std::vector<std::string>* states) {
        fs::remove_all(saves);
        std::vector<std::uint8_t> window;
        started game;
        start(game, files, hyperspeed, saves, 3);
        game.session->screens().push(game.engine->make_plain_title_screen());
        game.session->tap("key:return");
        auto talk = game.engine->meet(5, 0);
        auto* talking = dynamic_cast<games::screens::conversation_screen*>(talk.get());
        if (!talking)
            return window;
        if (states)
            for (const auto& [id, unused] : talking->script().states)
                states->push_back(id);
        else
            talking->jump(state);
        game.session->screens().push(std::move(talk));
        for (int tick = 1; tick <= 60 && game.session->screens().top() == talking; ++tick) {
            button(*game.session, "pagedown", tick == at);
            game.session->tick();
            game.session->draw();
        }
        const auto& shown = game.session->draw();
        for (int y = 0x6f; y < 0x6f + 0x3d; ++y)
            window.insert(window.end(), shown.pixels.begin() + y * shown.width + 0x3f,
                          shown.pixels.begin() + y * shown.width + 0x3f + 0xf8);
        return window;
    };
    std::vector<std::string> states;
    words({}, 0, &states);
    int scrolled = 0;
    for (std::size_t n = 0; n < states.size() && scrolled < 3; ++n) {
        const auto still = words(states[n], 0, nullptr);
        if (words(states[n], 25, nullptr) == still)
            continue; // (nothing to scroll here)
        ++scrolled;
        for (int at = 1; at <= 4; ++at)
            EXPECT_TRUE(words(states[n], at, nullptr) == still) << "state " << states[n] << ", tick " << at;
    }
    EXPECT_GT(scrolled, 0) << "no speech was long enough to scroll";
}

/// Choosing to fight in a conversation the probe opened leaves the ship in a battle.
void fight_chosen_in_a_talk_turns_the_aliens_hostile(const char* marker, bool hyperspeed, int species) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto saves = starspeed::test_files::temp_root() /
                       (std::string("starspeed_hostile_") + (hyperspeed ? "2" : "1"));
    fs::remove_all(saves);
    started game;
    ASSERT_NO_FATAL_FAILURE(start(game, files, hyperspeed, saves, 3));
    game.session->screens().push(game.engine->make_plain_title_screen());
    game.session->screens().push(game.engine->start_new_game(1));
    for (int t = 0; t < 100; ++t)
        game.session->tick();
    auto& world = game.engine->world();
    entt::entity theirs = entt::null;
    for (const auto e : world.view<games::star_system_info>())
        if (world.get<games::star_system_info>(e).species == species)
            theirs = e;
    ASSERT_TRUE(theirs != entt::null);
    for (const auto p : world.view<games::player_tag, games::location>())
        world.get<games::location>(p).system = theirs; // (the ship is there)
    auto cockpit = game.engine->make_combat(species, 0, true, theirs);
    ASSERT_NE(cockpit, nullptr);
    game.session->screens().push(std::move(cockpit));
    for (int t = 0; t < 20; ++t)
        game.session->tick();
    button(*game.session, "p", true); // (the probe)
    for (int t = 0; t < 2; ++t)
        game.session->tick();
    button(*game.session, "p", false);
    games::screens::conversation_screen* talking = nullptr;
    for (int t = 0; t < 3000 && !talking; ++t) {
        game.session->tick();
        if (const auto* shown = dynamic_cast<games::common::then_screen*>(game.session->screens().top()))
            talking = dynamic_cast<games::screens::conversation_screen*>(shown->inner());
    }
    ASSERT_NE(talking, nullptr) << "no one answered the probe";
    std::string fight;
    for (const auto& [id, state] : talking->script().states)
        for (const auto& effect : state.on_enter)
            if (effect.variable == "hostile")
                fight = id;
    ASSERT_FALSE(fight.empty()) << "this conversation has no way to a fight";
    talking->jump(fight);
    for (int t = 0; t < 100; ++t)
        game.session->tick();
    const auto* battle = dynamic_cast<const games::screens::combat_screen*>(game.session->screens().top());
    ASSERT_NE(battle, nullptr);
    EXPECT_GE(battle->sim().dos()->world_ref().phase, 2) << "the aliens did not turn hostile";
}

/// The beams and rays of a frame are still there once its tick is over, to be drawn.
void lights_are_left_to_draw(const char* marker, bool hyperspeed) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto saves = starspeed::test_files::temp_root() /
                       (std::string("starspeed_lights_") + (hyperspeed ? "2" : "1"));
    fs::remove_all(saves);
    started game;
    ASSERT_NO_FATAL_FAILURE(start(game, files, hyperspeed, saves, 7));
    game.session->screens().push(game.engine->make_plain_title_screen());
    auto pushed = game.engine->make_combat(4, 2); // (a species whose ships fire beams)
    auto* fight = dynamic_cast<games::screens::combat_screen*>(pushed.get());
    ASSERT_NE(fight, nullptr);
    game.session->screens().push(std::move(pushed));
    const auto lights = [&] {
        return !fight->sim().dos()->world_ref().beams.empty() ||
               fight->sim().dos()->world_ref().ray.has_value();
    };
    int lit = 0;
    for (int t = 0; t < 6000 && game.session->screens().top() == fight && !(lit > 0 && lights());
         ++t) {
        game.session->tick();
        game.session->draw();
        lit += lights();
    }
    EXPECT_GT(lit, 0);
    // The drive's hits think no frame, so the last one's lights are not drawn over them.
    ASSERT_TRUE(lights());
    fight->show_drive_hits({{"1", false, {}}}, {});
    game.session->tick();
    EXPECT_FALSE(lights());
}

/// The engine room clicked at random on its fittings and spares, with a row of spares empty to begin with, drawn
/// after every tick and never: the same spares are fitted.
void fitted_without_drawing(const char* marker, bool hyperspeed) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto saves = starspeed::test_files::temp_root() /
                       (std::string("starspeed_fitted_") + (hyperspeed ? "2" : "1"));
    started game;
    ASSERT_NO_FATAL_FAILURE(start(game, files, hyperspeed, saves, 1));
    const auto* assets = game.engine->engine_room_assets();
    ASSERT_NE(assets, nullptr);
    const auto room = std::make_shared<const games::screens::engine_room>(*assets);
    std::vector<std::pair<int, int>> places;
    for (int y = 2; y < 200; y += 4)
        for (int x = 2; x < 320; x += 4)
            if (room->at(x, y).what != games::screens::engine_room::target::kind::none)
                places.emplace_back(x, y);
    ASSERT_FALSE(places.empty());
    int changed = 0;
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        std::array<games::combat::ship_systems, 2> ships;
        for (int unseen = 0; unseen < 2; ++unseen) {
            auto& ship = ships[static_cast<std::size_t>(unseen)];
            std::mt19937 random(seed);
            for (std::size_t i = 11; i < ship.spares.size(); ++i) // (the first row stays empty)
                ship.spares[i] = static_cast<std::int16_t>(random() % 3);
            const auto before = ship.spares;
            games::session session(game.engine->font(), games::ui::default_bindings());
            session.screens().push(std::make_unique<games::screens::engine_room_screen>(room, ship));
            const auto tick = [&] {
                ASSERT_TRUE(session.tick());
                if (!unseen)
                    session.draw();
            };
            for (int n = 0; n < 200; ++n) {
                const auto [x, y] = places[random() % places.size()];
                pointer(session, x, y, 1);
                tick();
                session.feed({input::input_event::kind::button, "mouse:left", true, 0, 0});
                tick();
                session.feed({input::input_event::kind::button, "mouse:left", false, 0, 0});
                tick();
            }
            changed += ship.spares != before;
        }
        EXPECT_EQ(ships[1].spares, ships[0].spares) << "seed " << seed;
        EXPECT_EQ(ships[1].kind_counts, ships[0].kind_counts) << "seed " << seed;
    }
    EXPECT_GT(changed, 0) << "nothing was fitted";
}

#ifdef STARSPEED_HAVE_LUA
/// What a walk through the program's own set-up came to, with the player's mods of `names` from the
/// examples.
void hosted_walk(vfs::vfs& files, const std::vector<std::string>& names, const fs::path& save_dir,
                 std::uint32_t seed, std::string& out, std::set<std::string>& screens) {
    fs::remove_all(save_dir);
    fs::create_directories(save_dir);
    auto host = games::host::game_host::open(files);
    ASSERT_TRUE(host) << host.error().message;
    ext::player_mods mods;
    for (const auto& name : names) {
        const auto dir = fs::path(STARSPEED_SOURCE_DIR) / "mods/examples" / name;
        std::ifstream toml(dir / "mod.toml", std::ios::binary);
        const auto manifest =
            ext::parse_manifest(std::string(std::istreambuf_iterator<char>(toml), {}));
        ASSERT_TRUE(manifest) << manifest.error().message;
        mods.mods.push_back({*manifest, dir});
    }
    const auto loaded = (*host)->load_modules(games::builtin_modules(), mods);
    ASSERT_TRUE(loaded) << loaded.error().message;
    if (auto made = games::common::campaign::load(files, save_dir, (*host)->random()))
        (*host)->keep(std::move(*made));
    else
        (*host)->no_campaign(made.error().message);
    auto* const engine = (*host)->campaign();
    ASSERT_NE(engine, nullptr) << (*host)->why_no_campaign();
    const ext::service_ref<games::hooks::front_end> front((*host)->services());
    std::string why;
    ASSERT_TRUE(front->ready(**host, why)) << why;
    const auto kept = std::make_shared<games::preferences>(settings::settings{});
    engine->use_services((*host)->services());
    engine->use_events((*host)->events());
    engine->use_game_data((*host)->data());
    engine->set_player_mods((*host)->player_mod_records());
    engine->set_mod_states((*host)->mod_states());
    engine->set_actions((*host)->actions());
    engine->set_flight_layers((*host)->flight_layers());
    engine->set_preferences(kept);
    (*host)->random().seed(seed);
    games::session session(front->font(**host), (*host)->actions()->defaults(),
                           front->cockpit_font(**host));
    session.set_actions((*host)->actions());
    session.set_preferences(kept);
    session.set_page_keys(
        [engine](const input::input_state& in) { return engine->page_for_keys(in); });
    auto first = front->start(**host, {});
    ASSERT_TRUE(first) << first.error().message;
    for (auto& screen : *first)
        session.screens().push(std::move(screen));

    std::vector<transition> transitions;
    std::vector<std::string> pictures;
    int ticks = 0;
    walk(session, seed, false, transitions, pictures, ticks);
    std::ostringstream told;
    for (const auto& t : transitions) {
        told << t.tick << ' ' << t.name << '\n';
        screens.insert(t.name);
    }
    for (const auto& line : pictures)
        told << "picture " << line << '\n';
    told << "ticks " << ticks << "\nrandom " << engine->chance().state() << '\n';
    // The saved game, but for the record of the mods it was played with.
    const auto saved = engine->save_to(save_dir / "walk.json");
    if (saved) {
        std::ifstream in(save_dir / "walk.json", std::ios::binary);
        auto document = nlohmann::json::parse(in);
        document.erase("mods");
        told << "save " << document.dump() << '\n';
    } else {
        told << "no save: " << saved.error().message << '\n';
    }
    for (const auto& record : (*host)->player_mod_records())
        EXPECT_TRUE(std::find(names.begin(), names.end(), record.id) != names.end());
    out = told.str();
}

/// A mod that takes part in everything and changes nothing: the game goes the same with it as
/// without.
void passed_through(const char* marker) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    ASSERT_TRUE(source);
    files.mount("game", std::move(*source));
    const auto saves =
        starspeed::test_files::temp_root() / (std::string("starspeed_through_") + marker);
    const int first = from_env("STARSPEED_WALK_SEED", 1), count = from_env("STARSPEED_WALKS", 12);
    std::set<std::string> screens;
    for (int n = 0; n < count && !::testing::Test::HasFailure(); ++n) {
        const auto seed = static_cast<std::uint32_t>(first + n);
        std::string without, with;
        testing::internal::CaptureStderr();
        hosted_walk(files, {}, saves, seed, without, screens);
        hosted_walk(files, {"pass-through"}, saves, seed, with, screens);
        const std::string log = testing::internal::GetCapturedStderr();
        EXPECT_EQ(log.find("switched off"), std::string::npos) << log;
        ASSERT_EQ(with, without) << "seed " << seed;
    }
    std::string all;
    for (const auto& name : screens)
        all += " " + name;
    ::testing::Test::RecordProperty("screens", all);
    if (std::getenv("STARSPEED_WALK_LOG"))
        std::printf("%zu kinds of screen:%s\n", screens.size(), all.c_str());
}
#endif

/// A game loaded from `seed`, played for a number of ticks with the keys and pointer moves of a
/// walk drawn at random from `walk_seed`, with a mark every hundred ticks. With a recording, plays
/// that instead. @return the marks, and (when not replaying) the recording of what was given.
std::vector<games::state_mark> played(const char* marker, bool hyperspeed, std::uint32_t seed,
                                      std::uint32_t walk_seed, const input::recording* replay,
                                      input::recording* made, bool no_input = false) {
    const auto dir = starspeed::test::find_game_dir(marker);
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    EXPECT_TRUE(source);
    if (!source)
        return {};
    files.mount("game", std::move(*source));
    const auto saves = starspeed::test_files::temp_root() /
                       (std::string("starspeed_replay_") + (hyperspeed ? "2" : "1"));
    fs::remove_all(saves);
    started game;
    start(game, files, hyperspeed, saves, seed);
    if (!game.session)
        return {};
    games::headless_run run(*game.session, [&game] { return game.engine->state_hash(); });
    if (replay) {
        run.play(*replay);
        return run.marks();
    }
    input::recorder recorder;
    run.record_to(&recorder);
    std::mt19937 random(walk_seed);
    constexpr int ticks = 900;
    for (int t = 0; t < ticks; ++t) {
        if (t % 100 == 0)
            run.mark("tick" + std::to_string(t));
        if (!no_input && t % 3 == 0) {
            const auto& key = keys[random() % keys.size()];
            run.feed({input::input_event::kind::button, "key:" + key, true, 0, 0});
            if (random() % 4 == 0)
                run.feed({input::input_event::kind::pointer, "", false,
                          static_cast<int>(random() % 320), static_cast<int>(random() % 200)});
            if (!run.tick())
                break;
            run.feed({input::input_event::kind::button, "key:" + key, false, 0, 0});
        } else if (!run.tick())
            break;
    }
    run.mark("end");
    if (made)
        *made = recorder.finish(run.ticks());
    return run.marks();
}

/// A walk recorded and played again gives the same hash at every mark (through the recording's
/// text, as a file); a walk with other input does not.
void replayed_walk(const char* marker, bool hyperspeed) {
    if (starspeed::test::find_game_dir(marker).empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << marker;
    input::recording made;
    const auto live = played(marker, hyperspeed, 7, 3, nullptr, &made);
    ASSERT_GE(live.size(), 9u);
    const auto read = input::parse_recording(input::recording_text(made), "walk");
    ASSERT_TRUE(read) << read.error().message;
    const auto again = played(marker, hyperspeed, 7, 0, &*read, nullptr);
    EXPECT_EQ(games::marks_text(again), games::marks_text(live));
    // (Another walk of the same game, and no walk at all, end elsewhere.)
    const auto other = played(marker, hyperspeed, 7, 4, nullptr, nullptr);
    EXPECT_NE(games::marks_text(other), games::marks_text(live));
    const auto idle = played(marker, hyperspeed, 7, 3, nullptr, nullptr, true);
    EXPECT_NE(games::marks_text(idle), games::marks_text(live));
    EXPECT_EQ(idle.front(), live.front()) << "the start is the same";
}

} // namespace

TEST(walks, talks_of_the_first_game_go_the_same_hardly_drawn) { talked_hardly_drawn("lightspd.exe", false); }
TEST(walks, talks_of_the_second_game_go_the_same_hardly_drawn) { talked_hardly_drawn("HYPER.EXE", true); }
TEST(walks, page_down_before_the_first_games_words_are_up_scrolls_nothing) { early_page_down("lightspd.exe", false); }
TEST(walks, page_down_before_the_second_games_words_are_up_scrolls_nothing) { early_page_down("HYPER.EXE", true); }
TEST(walks, the_first_games_fights_leave_their_beams_to_be_drawn) { lights_are_left_to_draw("lightspd.exe", false); }
TEST(walks, the_second_games_fights_leave_their_beams_to_be_drawn) { lights_are_left_to_draw("HYPER.EXE", true); }
TEST(walks, the_first_games_engine_room_fits_the_same_undrawn) { fitted_without_drawing("lightspd.exe", false); }
TEST(walks, the_second_games_engine_room_fits_the_same_undrawn) { fitted_without_drawing("HYPER.EXE", true); }
TEST(walks, a_fight_of_the_first_game_goes_the_same_however_often_it_is_drawn) {
    fought_however_often_drawn("lightspd.exe", false);
}
TEST(walks, a_fight_of_the_second_game_goes_the_same_however_often_it_is_drawn) {
    fought_however_often_drawn("HYPER.EXE", true);
}
TEST(walks, the_first_game_goes_the_same_however_often_it_is_drawn) { drawn_however_often("lightspd.exe", false); }
TEST(walks, the_second_game_goes_the_same_however_often_it_is_drawn) { drawn_however_often("HYPER.EXE", true); }
TEST(walks, the_first_games_fight_chosen_in_a_talk_starts) {
    fight_chosen_in_a_talk_turns_the_aliens_hostile("lightspd.exe", false, 3);
}
TEST(walks, the_second_games_fight_chosen_in_a_talk_starts) {
    fight_chosen_in_a_talk_turns_the_aliens_hostile("HYPER.EXE", true, 3);
}
TEST(walks, a_recorded_walk_of_the_first_game_played_again_gives_the_same_hashes) {
    replayed_walk("lightspd.exe", false);
}
TEST(walks, a_recorded_walk_of_the_second_game_played_again_gives_the_same_hashes) {
    replayed_walk("HYPER.EXE", true);
}
/// The order of screens the walks of seeds 1 to 3 pass through from the first menu: each screen's
/// name once as it comes up, one line to a walk, and a fingerprint of the ticks they came at. With
/// no flow of a game's own it is what the campaign has always done.
std::string screen_order(const char* marker, bool hyperspeed, std::uint64_t& ticks_fingerprint) {
    const auto dir = starspeed::test::find_game_dir(marker);
    if (dir.empty())
        return {};
    vfs::vfs files;
    auto source = vfs::directory_source::open(dir);
    if (!source)
        return {};
    files.mount("game", std::move(*source));
    const auto saves =
        starspeed::test_files::temp_root() / (std::string("starspeed_order_") + marker);
    std::string out;
    ticks_fingerprint = 0xcbf29ce484222325ull;
    const auto add = [&](const std::string& text) {
        for (const unsigned char c : text)
            ticks_fingerprint = (ticks_fingerprint ^ c) * 0x100000001b3ull;
    };
    for (std::uint32_t seed = 1; seed <= 3; ++seed) {
        fs::remove_all(saves);
        started game;
        start(game, files, hyperspeed, saves, seed);
        if (!game.session)
            return {};
        std::vector<transition> transitions;
        std::vector<std::string> pictures;
        int ticks = 0;
        walk(*game.session, seed, false, transitions, pictures, ticks);
        std::string previous;
        for (const auto& t : transitions) {
            add(std::to_string(t.tick) + " " + t.name + "\n");
            if (t.name != previous)
                out += (previous.empty() ? "" : " ") + t.name;
            previous = t.name;
        }
        out += '\n';
    }
    return out;
}

TEST(walks, the_first_games_screens_come_in_the_order_they_always_did) {
    std::uint64_t ticks = 0;
    const auto order = screen_order("lightspd.exe", false, ticks);
    if (order.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Lightspeed directory";
    if (std::getenv("STARSPEED_RECORD_ORDER"))
        std::printf("ORDER1\n%sTICKS1 %llx\n", order.c_str(),
                    static_cast<unsigned long long>(ticks));
    EXPECT_EQ(order, kept_order_first);
    EXPECT_EQ(ticks, kept_ticks_first);
}
TEST(walks, the_second_games_screens_come_in_the_order_they_always_did) {
    std::uint64_t ticks = 0;
    const auto order = screen_order("HYPER.EXE", true, ticks);
    if (order.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no Hyperspeed directory";
    if (std::getenv("STARSPEED_RECORD_ORDER"))
        std::printf("ORDER2\n%sTICKS2 %llx\n", order.c_str(),
                    static_cast<unsigned long long>(ticks));
    EXPECT_EQ(order, kept_order_second);
    EXPECT_EQ(ticks, kept_ticks_second);
}
TEST(walks, random_keys_through_the_first_game) { walks("lightspd.exe", false); }
TEST(walks, random_keys_through_the_second_game) { walks("HYPER.EXE", true); }
TEST(walks, the_first_game_goes_the_same_with_a_larger_picture) {
    drawn_larger("lightspd.exe", false);
}
TEST(walks, the_second_game_goes_the_same_with_a_larger_picture) {
    drawn_larger("HYPER.EXE", true);
}
#ifdef STARSPEED_HAVE_LUA
TEST(walks, the_first_game_goes_the_same_with_the_pass_through_example) {
    passed_through("lightspd.exe");
}
TEST(walks, the_second_game_goes_the_same_with_the_pass_through_example) {
    passed_through("HYPER.EXE");
}
#endif
