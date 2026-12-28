#pragma once
// The Long Ebb run as the launcher runs a pack, for the game's tests: its files mounted, its host
// and modules, its campaign kept in the host and a session on the front end's first screens.

#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "content/content.h"
#include "ext/mod_discovery.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/combat/fight_world.h"
#include "games/common/hooks/front_end.h"
#include "games/common/hooks/game_data.h"
#include "games/common/host/game_host.h"
#include "games/common/preferences.h"
#include "games/common/present/presentation.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/trade_page.h"
#include "games/common/session.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_module.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/room/room_screen.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace long_ebb_tests {

using namespace starspeed;

inline const std::string game_dir = std::string(STARSPEED_SOURCE_DIR) + "/games/long_ebb";

/// Whether the game's large files are the files and not Git LFS pointers (a checkout that has not
/// fetched them cannot be run).
inline bool has_its_large_files() {
    const auto title = vfs::directory_source::open(game_dir);
    if (!title)
        return false;
    const auto bytes = (*title)->read("pictures/title.png");
    return bytes && bytes->size() > 200 && (*bytes)[0] == 0x89;
}

/// Where large files are required (a build server sets CI or STARSPEED_REQUIRE_LFS), their absence
/// fails the test instead of skipping it.
inline bool large_files_are_required() {
    return std::getenv("CI") != nullptr || std::getenv("STARSPEED_REQUIRE_LFS") != nullptr;
}

#define SKIP_WITHOUT_LARGE_FILES()                                                                 \
    if (!::long_ebb_tests::has_its_large_files()) {                                                \
        if (::long_ebb_tests::large_files_are_required())                                          \
            FAIL() << "games/long_ebb holds Git LFS pointers: fetch them (git lfs pull)";          \
        GTEST_SKIP() << "games/long_ebb holds Git LFS pointers: fetch them (git lfs pull)";        \
    }

/// A key's press or release, as the session is given it.
inline input::input_event key(const char* code, bool down) {
    return {input::input_event::kind::button, code, down, 0, 0};
}

/// Puts one of an item on the table of an open trade page as a player does: the pointer over the
/// list, the wheel to bring the item's line into a row, a click on the row. False if the item is
/// not in the list or the page's table did not take it (it has only so many places).
inline bool put_by_click(games::headless_run& walk, games::screens::original_trade_screen& page,
                         const nlohmann::json& layout, bool asking, int item) {
    const auto& rows = layout.at("page").at(asking ? "right_rows" : "left_rows");
    const auto lines = asking ? page.species_lines() : page.player_lines();
    std::size_t at = lines.size();
    for (std::size_t i = 0; i < lines.size(); ++i)
        if (lines[i].item == item)
            at = i;
    if (at == lines.size())
        return false;
    const auto middle = [&](std::size_t row) {
        const auto& r = rows[row];
        return std::pair{(r[0].get<int>() + r[2].get<int>()) / 2,
                         (r[1].get<int>() + r[3].get<int>()) / 2};
    };
    const auto point = [&](std::pair<int, int> to) {
        walk.feed({input::input_event::kind::pointer, {}, false, to.first, to.second});
        walk.run_ticks(2);
    };
    const auto notch = [&](const char* code) {
        walk.feed({input::input_event::kind::button, code, true, 0, 0});
        walk.feed({input::input_event::kind::button, code, false, 0, 0});
        walk.run_ticks(2);
    };
    const auto on_table = [&] {
        using games::trade::category;
        const auto& session = page.session();
        return asking ? session.requested(category::components).size() +
                            session.requested(category::resources).size()
                      : session.offered(category::components).size() +
                            session.offered(category::resources).size();
    };
    point(middle(0));
    for (std::size_t i = 0; i < lines.size(); ++i)
        notch("mouse:wheel_up");
    const std::size_t down = at >= rows.size() ? at - rows.size() + 1 : 0;
    for (std::size_t i = 0; i < down; ++i)
        notch("mouse:wheel_down");
    point(middle(at - down));
    const auto before = on_table();
    walk.feed({input::input_event::kind::button, "mouse:left", true, 0, 0});
    walk.run_ticks(1);
    walk.feed({input::input_event::kind::button, "mouse:left", false, 0, 0});
    walk.run_ticks(2);
    return on_table() == before + 1;
}

/// The game, run as the launcher runs a pack: its host and modules (the program's own list), its
/// game kept in the host, and a session on the front end's first screens.
struct long_ebb_run {
    vfs::vfs files;
    std::unique_ptr<games::host::game_host> host;
    std::unique_ptr<games::session> session;
    std::optional<games::pack::pack_manifest> manifest;
    ext::player_mods mods;
    games::common::campaign* game = nullptr;
    /// The player's settings as the game holds them (a test changes them as the Settings do).
    std::shared_ptr<games::preferences> preferences;
    /// The pace of the fights, where a test flies them at its own (see `at_a_pace_of_100`).
    std::optional<int> pace;
    /// A change a test makes to the fight's numbers (`rules/fight_world.json`) as the pack gave
    /// them, before the game is started.
    std::function<void(games::combat::fight_world&)> change_fight_world;
    /// What the front end is asked to start with (the launcher's options; none: play from the
    /// title).
    games::hooks::launch_request request;
    /// A change to the services once the pack's presentation is in them (to wrap it, for one).
    std::function<void(ext::registry&)> change_services;
    /// Player's mods a test adds, loaded after the game's own script.
    std::vector<ext::found_mod> more_mods;
    /// Whether the game's own 3D scenes (scripts/scenes.lua) are played. A test of how the program
    /// places a mod's scenes leaves them out, so that the moments it tests are its mod's alone: the
    /// game's own script is then read from a copy of its scripts with that file empty.
    bool own_scenes = true;
    /// Lua files of the game's own script to read in place of the pack's, by their paths in it
    /// (`scripts/fights.lua`): from a copy of its scripts too.
    std::map<std::string, std::string> other_scripts;

    /// The Long Ebb, or the pack in `dir` (another pack run the same way).
    explicit long_ebb_run(std::filesystem::path saves, std::string dir = game_dir)
        : dir_(std::move(dir)), saves_(std::move(saves)) {
        auto source = vfs::directory_source::open(dir_);
        if (source)
            files.mount("pack", std::move(*source));
    }

    /// Starts it; false, with what stopped it, if it does not.
    ::testing::AssertionResult start() {
        auto read = games::pack::read_manifest(files, games::pack_module_names());
        if (!read)
            return ::testing::AssertionFailure() << read.error().message;
        manifest = std::move(*read);
        // (The game's own script is a mod that is always on, as the launcher makes it.)
        auto script = games::pack::own_script_mod(dir_, *manifest);
        if (!script)
            return ::testing::AssertionFailure() << script.error().message;
        if (!own_scenes)
            other_scripts["scripts/scenes.lua"] =
                "-- (Left out by the test: the game's own 3D scenes are not played.)\n";
        if (!other_scripts.empty() && *script) {
            const auto copied = scripts_changed();
            if (copied.empty())
                return ::testing::AssertionFailure() << "the scripts could not be copied";
            (*script)->dir = copied;
        }
        ext::builtin_names builtins;
        for (const auto& module : games::builtin_modules())
            builtins.known.emplace_back(module.id);
        builtins.running = {std::string(games::common_module_id),
                            games::pack::module_of(*manifest)};
        auto found = ext::find_player_mods(std::filesystem::path(dir_) / "nowhere", std::nullopt,
                                           {}, builtins, {});
        if (!found)
            return ::testing::AssertionFailure() << found.error().message;
        mods = std::move(*found);
        if (auto added = games::pack::add_own_script(mods, std::move(*script)); !added)
            return ::testing::AssertionFailure() << added.error().message;
        mods.mods.insert(mods.mods.end(), more_mods.begin(), more_mods.end());
        if (auto mounted = ext::mount_player_mods(files, mods); !mounted)
            return ::testing::AssertionFailure() << mounted.error().message;
        host = games::host::game_host::open_pack(files, games::pack::module_of(*manifest));
        if (auto applied = games::pack::apply_pack_options(host->data_to_set(), *manifest);
            !applied)
            return ::testing::AssertionFailure() << applied.error().message;
        // (What the launcher reads into the game's data before the modules load.)
        if (auto numbers = games::pack::read_pack_numbers(files, host->data_to_set()); !numbers)
            return ::testing::AssertionFailure() << numbers.error().message;
        if (pace)
            host->data_to_set().fight_world.pace_percent = *pace;
        if (change_fight_world)
            change_fight_world(host->data_to_set().fight_world);
        if (auto fields = games::pack::read_pack_species_fields(files, host->data_to_set());
            !fields)
            return ::testing::AssertionFailure() << fields.error().message;
        if (auto systems = games::pack::read_pack_systems(files, host->data_to_set()); !systems)
            return ::testing::AssertionFailure() << systems.error().message;
        // (Another pack on the pack module brings its species, clusters, prices and rules itself,
        // as the launcher reads them.)
        if (dir_ != game_dir)
            if (auto given = games::pack::read_pack_game_data(files, host->data_to_set()); !given)
                return ::testing::AssertionFailure() << given.error().message;
        if (auto loaded = host->load_modules(games::builtin_modules(), mods); !loaded)
            return ::testing::AssertionFailure() << loaded.error().message;
        games::pack::apply_display(host->services(), *manifest, &files);
        if (change_services)
            change_services(host->services());
        auto loaded = games::pack::load_pack(files, *manifest, saves_, host->random());
        if (!loaded)
            return ::testing::AssertionFailure() << loaded.error().message;
        game = host->keep(std::move(loaded->campaign));
        game->use_services(host->services());
        game->use_events(host->events());
        game->use_game_data(host->data());
        preferences = std::make_shared<games::preferences>(settings::settings{});
        game->set_preferences(preferences);
        auto& front = *ext::service_ref<games::hooks::front_end>(host->services());
        if (std::string why; !front.ready(*host, why))
            return ::testing::AssertionFailure() << why;
        const ext::service_ref<games::present::presentation> drawing(host->services());
        session = std::make_unique<games::session>(front.font(*host), host->actions()->defaults(),
                                                   front.cockpit_font(*host), &*drawing);
        // (The keys that open a page, the screens told of and the scripts' requests, as the
        // launcher gives them.)
        session->set_page_keys([campaign = game](const input::input_state& in) {
            return campaign->page_for_keys(in);
        });
        session->set_events(&host->events());
        session->set_requests(
            host->requests(),
            [campaign = game](const games::hooks::script_request& asked, std::string& why) {
                return campaign->make_requested(asked, why);
            });
        auto screens = front.start(*host, request);
        if (!screens)
            return ::testing::AssertionFailure() << screens.error().message;
        for (auto& screen : *screens)
            session->screens().push(std::move(screen));
        return ::testing::AssertionSuccess();
    }

    std::string dir_;
    std::filesystem::path saves_;

    /// The pack's Lua files copied to a folder beside the saves', with `other_scripts` in their
    /// places: where the game's own script is then read from (empty if they could not be copied).
    std::filesystem::path scripts_changed() const {
        namespace fs = std::filesystem;
        const auto to = saves_.parent_path() / (saves_.filename().string() + "_scripts");
        std::error_code error;
        fs::remove_all(to, error);
        for (auto it = fs::recursive_directory_iterator(dir_, error);
             !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
            if (!it->is_regular_file() || it->path().extension() != ".lua")
                continue;
            const auto at = to / fs::relative(it->path(), dir_);
            fs::create_directories(at.parent_path(), error);
            fs::copy_file(it->path(), at, fs::copy_options::overwrite_existing, error);
            if (error)
                return {};
        }
        for (const auto& [path, source] : other_scripts) {
            fs::create_directories((to / path).parent_path(), error);
            std::ofstream(to / path, std::ios::binary) << source;
        }
        return error ? fs::path{} : to;
    }
};

/// A player's mod of `main.lua` called `id`, written to a directory of its own under `root`, that
/// says it is experimental: for a test to add to `long_ebb_run::more_mods`.
inline ext::found_mod script_mod(const std::filesystem::path& root, const std::string& source,
                                 const std::string& id = "listener") {
    const auto dir = root / id;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "main.lua", std::ios::binary) << source;
    ext::found_mod mod;
    mod.manifest.id = id;
    mod.manifest.kind = ext::mod_kind::lua;
    mod.manifest.api = 1;
    mod.manifest.experimental = true;
    mod.dir = dir;
    return mod;
}

/// A player's mod's 3D scene, "burn_check", of the tug alone, its drive off and then full, seen
/// from ahead and then from behind: its ticks 5, 15, 25 and 35 are each of the four.
inline constexpr const char* burn_check_source = R"(
    local ss = starspeed
    ss.scene3d("burn_check", { set = false }, function(s)
        local tug = s.spawn({ id = "tug", model = "ships:tug", owner = "player", at = { 0, 0, 0 } })
        local ahead = s.new_camera({ id = "ahead", of = tug, at = { 0, 2600, 200 }, look = tug, fov = 40 })
        local behind = s.new_camera({ id = "behind", of = tug, at = { 300, -2600, 500 }, look = tug,
                                      fov = 40 })
        s.view(ahead)
        s.wait(10)
        tug:glow(100)
        s.wait(10)
        s.view(behind)
        tug:glow(0)
        s.wait(10)
        tug:glow(100)
        s.wait(10)
    end)
)";

/// The pixels that differ between two pictures of the same size.
inline std::size_t pixels_differing(const content::image& a, const content::image& b) {
    EXPECT_EQ(a.width, b.width);
    EXPECT_EQ(a.height, b.height);
    if (a.pixels.size() != b.pixels.size())
        return a.pixels.size();
    std::size_t n = 0;
    for (std::size_t i = 0; i + 3 < a.pixels.size(); i += 4)
        n += std::equal(a.pixels.begin() + static_cast<std::ptrdiff_t>(i),
                        a.pixels.begin() + static_cast<std::ptrdiff_t>(i + 4),
                        b.pixels.begin() + static_cast<std::ptrdiff_t>(i))
                 ? 0
                 : 1;
    return n;
}

/// The flyby's mod of tests/fixtures/scene3d (3D scenes made of the game's own models), as the
/// launcher finds it there: for a test to add to `long_ebb_run::more_mods`.
inline ext::found_mod flyby_mod() {
    ext::found_mod mod;
    mod.manifest.id = "scene3d-flyby";
    mod.manifest.kind = ext::mod_kind::lua;
    mod.manifest.api = 1;
    mod.manifest.experimental = true;
    mod.dir = std::filesystem::path(STARSPEED_SOURCE_DIR) / "tests/fixtures/scene3d/flyby";
    return mod;
}

/// Takes the mark on the target out of the cockpit's layout, before the game is started: for a
/// test that counts what the view shows of the ships and what happens to them.
inline void without_target_mark(long_ebb_run& run) {
    const auto bytes = run.files.read("layouts/cockpit.json");
    ASSERT_TRUE(bytes);
    auto layout = nlohmann::json::parse(bytes->begin(), bytes->end());
    ASSERT_EQ(layout.erase("target_mark"), 1u);
    auto source = std::make_unique<vfs::memory_source>();
    source->add("layouts/cockpit.json", layout.dump());
    run.files.mount("unmarked", std::move(source));
}

/// Flies the game's fights at a pace of 100, said before the game is started: for a test whose
/// speeds and distances are those the pack's files and its fight script write. The game itself
/// flies at `pace_percent` of `rules/fight_world.json` (`long_ebb_pace_test.cpp` tests that).
inline void at_a_pace_of_100(long_ebb_run& run) {
    run.pace = 100;
}

/// The ships' percent of the fast regime: `ship_speed_percent` of 1150 brings the farthest base in
/// about 30 seconds from rest (`tools/speed_report.md`). The game ships at 100 (`rules/
/// fight_world.json`, which `long_ebb_speed_test.cpp` checks); the tests of the fast regime put it
/// to this through `at_the_fast_ship_speed`, so that they go on testing it.
constexpr int fast_ship_speed = 1150;

/// A speed, thrust or catch-up of the pack's rules (`player_speed_percent`, `thrust_accel`,
/// `throttle_catch_up`) as the fast regime's percent takes it, before the pace.
constexpr int at_the_fast_speed(int value) {
    return static_cast<int>(static_cast<long long>(value) * fast_ship_speed / 100);
}

/// Flies the game's fights at the fast regime's ships' speed (`fast_ship_speed`, which the pack's
/// own rules do not have), said before the game is started: for a test of the fast regime itself.
inline void at_the_fast_ship_speed(long_ebb_run& run) {
    const auto before = run.change_fight_world;
    run.change_fight_world = [before](games::combat::fight_world& w) {
        if (before)
            before(w);
        w.ship_speed_percent = fast_ship_speed;
    };
}

/// Presses a key for a tick and lets it go, then runs one more tick.
inline bool press(games::headless_run& walk, const char* code) {
    walk.feed(key(code, true));
    walk.feed(key(code, false));
    return walk.run_ticks(2);
}

/// Presses `code` for a tick with the key `held` (a modifier) down, lets both go, then runs one
/// more tick.
inline bool press_with(games::headless_run& walk, const char* held, const char* code) {
    walk.feed(key(held, true));
    walk.run_ticks(1); // (the modifier is held for a tick before the key, as a hand does it)
    walk.feed(key(code, true));
    walk.run_ticks(1);
    walk.feed(key(code, false));
    walk.feed(key(held, false));
    return walk.run_ticks(2);
}

/// Presses a key at the title until its four frames are done and the menu is up.
inline bool through_the_title(games::headless_run& walk) {
    for (int frame = 0; frame < 8 && walk.screen_name() != "main_menu"; ++frame)
        if (!press(walk, "key:space"))
            return false;
    return walk.screen_name() == "main_menu";
}

/// Skips the game's own 3D scenes (scripts/scenes.lua) while one is on top, with Escape, as a
/// player who has seen them does. False if the run stops.
inline bool skip_scenes(games::headless_run& walk) {
    for (int scene = 0; scene < 8 && walk.screen_name().starts_with("scene3d."); ++scene)
        if (!press(walk, "key:escape"))
            return false;
    return true;
}

/// Watches the game's own 3D scenes on top to their ends, as a player who sees them the first time
/// does: the ticks they took, or -1 if they go on for more than `most` ticks or the run stops.
inline long watch_scenes(games::headless_run& walk, long most = 70L * 60) {
    long ticks = 0;
    for (; ticks < most && walk.screen_name().starts_with("scene3d."); ++ticks)
        if (!walk.run_ticks(1))
            return -1;
    return walk.screen_name().starts_with("scene3d.") ? -1 : ticks;
}

/// The ark's bridge on top of the session, where a new game begins (null: it is not on top).
inline games::room::screen* bridge_on_top(games::session& session) {
    return dynamic_cast<games::room::screen*>(session.screens().top());
}

/// From the title menu's New game, past the pilot page as it opens, to the game's first screen.
inline bool past_the_menu(games::headless_run& walk) {
    return press(walk, "key:return") &&
           (walk.screen_name() != "pilot" || press(walk, "key:return"));
}

/// Begins a new game from the first menu, its first line chosen, takes the pilot as the page
/// offers them, and skips the scene of the ark that plays before the pilot is on the ark's bridge.
inline bool new_game(games::headless_run& walk) {
    return past_the_menu(walk) && skip_scenes(walk);
}

/// The talk in progress, wherever it is (null: none): a talk on its own page, or the one inside a
/// screen that goes on to something else as the talk ends (a system's page's, or a hail's).
inline games::screens::conversation_screen* talk_in_progress(games::session& session) {
    auto* top = session.screens().top();
    if (auto* const cockpit = dynamic_cast<games::screens::combat_screen*>(top);
        cockpit && cockpit->call() && cockpit->call()->talking())
        return cockpit->call()->talk();
    if (auto* const wrapped = dynamic_cast<games::common::then_screen*>(top))
        top = wrapped->inner();
    // (A talk held in a room is the room's screen's own: a test chooses in it as on a page.)
    if (auto* const room = dynamic_cast<games::room::screen*>(top); room && room->talk())
        top = const_cast<starspeed::games::ui::screen*>(room->talk());
    return dynamic_cast<games::screens::conversation_screen*>(top);
}

/// Brings a new game on the bridge to the Warden's first talk: the pilot walks to the desk as the
/// Warden calls, and Return ends the call and the walk. Whether the talk is then up, in the room or
/// on its own page over it.
inline bool to_the_brief(games::headless_run& walk, games::session& session) {
    for (int tick = 0; tick < 2000; ++tick) {
        if (talk_in_progress(session))
            return true;
        if (tick % 20 == 10) {
            if (!press(walk, "key:return"))
                return false;
        } else if (!walk.run_ticks(1)) {
            return false;
        }
    }
    return false;
}

/// Ends the conversation on top of the session by taking the last option of each state it comes to
/// (the way out), until the screen is not a conversation.
/// On the bridge, where a new game begins, the Warden's first talk is heard and ended and the
/// bridge is left by Escape, for the cockpit under it.
inline bool leave_the_talk(games::headless_run& walk, games::session& session) {
    const bool on_the_bridge = bridge_on_top(session) != nullptr;
    // (A new game's bridge holds the player while the Warden calls and until the talk is up.)
    if (on_the_bridge &&
        (!walk.run_ticks(2) || (bridge_on_top(session) && bridge_on_top(session)->blocked() &&
                                !to_the_brief(walk, session))))
        return false;
    for (int step = 0; step < 80; ++step) {
        auto* const talk =
            on_the_bridge
                ? talk_in_progress(session)
                : dynamic_cast<games::screens::conversation_screen*>(session.screens().top());
        if (!talk)
            return !on_the_bridge || (press(walk, "key:escape") && !bridge_on_top(session));
        const auto* const state = talk->runner().current();
        const std::size_t count = !state
                                      ? 0
                                      : (state->continue_to.empty()
                                             ? talk->runner().lines().size() + state->choices.size()
                                             : 1);
        if (count == 0)
            return false;
        talk->pick(count - 1);
        if (!walk.run_ticks(6))
            return false;
    }
    return false;
}

/// Takes a new game off the ark's bridge and has the Warden's first talk on the talk's own page
/// instead, as a call from the cockpit would open it: for a test of that page. False if it cannot.
inline bool warden_page(games::headless_run& walk, games::session& session,
                        games::common::campaign& game) {
    if (!bridge_on_top(session))
        return false;
    session.screens().pop();
    games::hooks::screen_args args;
    args.numbers["species"] = 5;
    auto page = game.make_named("talk", args);
    if (!page)
        return false;
    session.screens().push(std::move(page));
    return walk.run_ticks(2) && walk.screen_name() == "talk";
}

/// Leaves the Warden's first talk, which ends in the cockpit, and puts the chart on the screens in
/// its place, as the tests that go from the chart expect to find it (the way from the cockpit to
/// the chart, its key N, has a test of its own).
inline bool leave_the_first_talk(games::headless_run& walk, games::session& session,
                                 games::common::campaign& game) {
    if (!leave_the_talk(walk, session) || walk.screen_name() != "cockpit")
        return false;
    session.screens().pop();
    auto chart = game.make_named("chart", {});
    if (!chart)
        return false;
    session.screens().push(std::move(chart));
    return walk.run_ticks(10) && walk.screen_name() == "chart";
}

/// A fresh folder for a test's saved games.
inline std::filesystem::path fresh_dir(const char* name) {
    const auto dir = test_files::temp_root() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

/// What a picture (1920 x 1080) of the ark's first scene shows of what is in front of what:
/// `far_windows`, the pixels in the dark of the windows on the far side of her ring where they
/// would show through the edge of its near side, at its right, as it stands at tick 104 (13 of
/// them if a face laid on another is drawn nearer though it is turned away); `tugs_side`, the
/// pixels in the colour of the tug's side where it is before her flank at tick 1000.
struct ark_order {
    int far_windows = 0, tugs_side = 0;
};
inline ark_order ark_order_seen(const content::image& picture) {
    ark_order out;
    if (picture.width != 1920 || picture.height != 1080)
        return {-1, -1};
    const auto count = [&](int x0, int y0, int x1, int y1, std::array<int, 3> colour) {
        int n = 0;
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                const auto* at = &picture.pixels[(static_cast<std::size_t>(y) * 1920 +
                                                  static_cast<std::size_t>(x)) *
                                                 4];
                bool same = true;
                for (std::size_t ch = 0; ch < 3; ++ch)
                    same = same && std::abs(int{at[ch]} - colour[ch]) <= 4;
                n += same ? 1 : 0;
            }
        return n;
    };
    out.far_windows = count(736, 508, 750, 522, {6, 6, 9});
    out.tugs_side = count(380, 740, 540, 860, {110, 68, 32});
    return out;
}

} // namespace long_ebb_tests
