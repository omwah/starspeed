#pragma once
// The Long Ebb run as the launcher runs a pack, for the game's tests: its files mounted, its host
// and modules, its campaign kept in the host and a session on the front end's first screens.

#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "ext/mod_discovery.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/fight_world.h"
#include "games/common/hooks/front_end.h"
#include "games/common/hooks/game_data.h"
#include "games/common/host/game_host.h"
#include "games/common/pack/pack_game.h"
#include "games/common/preferences.h"
#include "games/common/present/presentation.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_module.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <gtest/gtest.h>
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

    explicit long_ebb_run(std::filesystem::path saves) : saves_(std::move(saves)) {
        auto source = vfs::directory_source::open(game_dir);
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
        auto script = games::pack::own_script_mod(game_dir, *manifest);
        if (!script)
            return ::testing::AssertionFailure() << script.error().message;
        ext::builtin_names builtins;
        for (const auto& module : games::builtin_modules())
            builtins.known.emplace_back(module.id);
        builtins.running = {std::string(games::common_module_id),
                            games::pack::module_of(*manifest)};
        auto found = ext::find_player_mods(std::filesystem::path(game_dir) / "nowhere",
                                           std::nullopt, {}, builtins, {});
        if (!found)
            return ::testing::AssertionFailure() << found.error().message;
        mods = std::move(*found);
        if (auto added = games::pack::add_own_script(mods, std::move(*script)); !added)
            return ::testing::AssertionFailure() << added.error().message;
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
        if (auto loaded = host->load_modules(games::builtin_modules(), mods); !loaded)
            return ::testing::AssertionFailure() << loaded.error().message;
        games::pack::apply_display(host->services(), *manifest, &files);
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
        // (The keys that open a page, as the launcher gives them.)
        session->set_page_keys([campaign = game](const input::input_state& in) {
            return campaign->page_for_keys(in);
        });
        auto screens = front.start(*host, {});
        if (!screens)
            return ::testing::AssertionFailure() << screens.error().message;
        for (auto& screen : *screens)
            session->screens().push(std::move(screen));
        return ::testing::AssertionSuccess();
    }

    std::filesystem::path saves_;
};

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

/// The ships' percent the game ships at: `ship_speed_percent` of `rules/fight_world.json`, which
/// the tests of the shipped speeds expect to find there (`long_ebb_speed_test.cpp` checks it, and
/// `tools/speed_report.md` says why it is 1150: the farthest base in about 30 seconds).
constexpr int shipped_ship_speed = 1150;

/// A speed, thrust or catch-up of the pack's rules (`player_speed_percent`, `thrust_accel`,
/// `throttle_catch_up`) as the game's own percent takes it, before the pace: what a test of the
/// tug's numbers at the shipped speed expects of a number it knew as the file gave it.
constexpr int at_the_ships_speed(int value) {
    return static_cast<int>(static_cast<long long>(value) * shipped_ship_speed / 100);
}

/// The tug's top speed for `power`, as the shipped rules give it at a pace of `pace`: the power at
/// `player_speed_percent` (125 in the file), taken by the ships' percent and then by the pace,
/// rounded toward zero as the fight does.
constexpr int tug_top_speed(int power, int pace = 100) {
    return static_cast<int>(static_cast<long long>(power) *
                            (static_cast<long long>(at_the_ships_speed(125)) * pace / 100) / 100);
}

/// Flies the game's fights at a ships' speed of 100 (`ship_speed_percent` of
/// `rules/fight_world.json`, which the game ships at 1150), said before the game is started: for a
/// test of the balance of the fights, whose bounds were set for the ships' old speed, or of the old
/// speed itself. The fights are not rebalanced for the fast setting yet; the tests that run at the
/// shipped setting say so by not calling this.
inline void at_a_ship_speed_of_100(long_ebb_run& run) {
    const auto before = run.change_fight_world;
    run.change_fight_world = [before](games::combat::fight_world& w) {
        if (before)
            before(w);
        w.ship_speed_percent = 100;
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

/// Ends the conversation on top of the session by taking the last option of each state it comes to
/// (the way out), until the screen is not a conversation.
inline bool leave_the_talk(games::headless_run& walk, games::session& session) {
    for (int step = 0; step < 80; ++step) {
        auto* const talk =
            dynamic_cast<games::screens::conversation_screen*>(session.screens().top());
        if (!talk)
            return true;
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

} // namespace long_ebb_tests
