// A game made of files that brings a module, a script and mods of its own: it starts, a module
// that may not be named stops it, and what it bundles is mounted, enabled and listed as its own.
#include "ext/mod_discovery.h"
#include "games/builtin_modules.h"
#include "games/common/host/game_host.h"
#include "games/common/module/builtin_module.h"
#include "games/common/pack/pack_game.h"
#include "games/common/ui/ui.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::common {
void load_module(hooks::mod_host& host);
}

namespace {

using namespace starspeed;
namespace fs = std::filesystem;

int times_loaded = 0; ///< how often the test game's module has been run

/// The test game's own module: it only counts that it ran.
void load_test_game(games::hooks::mod_host&) {
    ++times_loaded;
}

fs::path fixture() {
    return fs::path(STARSPEED_SOURCE_DIR) / "tests" / "fixtures" / "pack_game";
}

/// The fixture game, found and mounted as the launcher does.
struct own_game {
    vfs::vfs files;
    std::vector<std::string_view> modules;
    std::optional<games::pack::pack_manifest> manifest;
    ext::player_mods mods;
    std::unique_ptr<games::host::game_host> host;
    std::string failure;

    /// Starts the fixture, naming `listed` as the modules a game may run on; false (with
    /// `failure`) if it does not start.
    bool start(std::vector<std::string_view> listed,
               const std::optional<std::vector<std::string>>& enabled = {}) {
        modules = std::move(listed);
        auto source = vfs::directory_source::open(fixture());
        if (!source)
            return fail(source.error().message);
        files.mount("game", std::move(*source));
        auto read = games::pack::read_manifest(files, modules);
        if (!read)
            return fail(read.error().message);
        manifest = std::move(*read);
        auto dirs = games::pack::bundled_mod_dirs(fixture(), *manifest);
        auto script = games::pack::own_script_mod(fixture(), *manifest);
        if (!dirs)
            return fail(dirs.error().message);
        if (!script)
            return fail(script.error().message);
        ext::builtin_names builtins;
        builtins.known = {"starspeed.common", "starspeed.testgame"};
        builtins.running = builtins.known;
        auto found = ext::find_player_mods(fixture() / "nowhere", enabled, {}, builtins, *dirs);
        if (!found)
            return fail(found.error().message);
        mods = std::move(*found);
        if (auto added = games::pack::add_own_script(mods, std::move(*script)); !added)
            return fail(added.error().message);
        if (auto mounted = ext::mount_player_mods(files, mods); !mounted)
            return fail(mounted.error().message);
        host = games::host::game_host::open_pack(files, games::pack::module_of(*manifest));
        const games::builtin_module table[] = {{games::common_module_id, games::load_common_module},
                                               {"starspeed.testgame", load_test_game, true}};
        if (auto loaded = host->load_modules(table, mods); !loaded)
            return fail(loaded.error().message);
        return true;
    }
    bool fail(std::string why) {
        failure = std::move(why);
        return false;
    }
};

bool has_action(const games::host::game_host& host, std::string_view name) {
    const auto& table = host.actions()->table();
    return std::ranges::any_of(table, [&](const auto& a) { return a.action == name; });
}

} // namespace

TEST(pack_game, starts_on_a_module_of_its_own_and_runs_its_script) {
    times_loaded = 0;
    own_game game;
    ASSERT_TRUE(game.start({"starspeed.testgame"})) << game.failure;
    EXPECT_EQ(times_loaded, 1);
    EXPECT_EQ(game.manifest->runs_on, "starspeed.testgame");
    // The common module, the game's module, then the game's script and the mod it bundles.
    EXPECT_EQ(
        game.host->loaded(),
        (std::vector<std::string>{"starspeed.common", "starspeed.testgame", "own-game", "extras"}));
    EXPECT_TRUE(has_action(*game.host, "mod.own-game.hello"));
    EXPECT_TRUE(has_action(*game.host, "mod.extras.more"));
}

TEST(pack_game, a_module_that_is_not_listed_stops_it_with_a_message_naming_the_file) {
    own_game game;
    EXPECT_FALSE(game.start({}));
    EXPECT_NE(game.failure.find("game.toml:"), std::string::npos) << game.failure;
    EXPECT_NE(game.failure.find("starspeed.testgame"), std::string::npos) << game.failure;
}

TEST(pack_game, a_module_is_listed_for_games_only_if_it_says_so) {
    const games::builtin_module table[] = {{"starspeed.a", load_test_game, true},
                                           {"starspeed.b", load_test_game},
                                           {"starspeed.c", load_test_game, true}};
    EXPECT_EQ(games::pack_module_names(table),
              (std::vector<std::string_view>{"starspeed.a", "starspeed.c"}));
    // (The program's own list offers the module of The Long Ebb, which is made of files, and no
    // original game's.)
    EXPECT_EQ(games::pack_module_names(), (std::vector<std::string_view>{"starspeed.long_ebb"}));
}

TEST(pack_game, the_mod_it_bundles_is_mounted_enabled_and_listed_as_the_games) {
    own_game game;
    // (Even where the player's settings enable no mod at all.)
    ASSERT_TRUE(game.start({"starspeed.testgame"}, std::vector<std::string>{})) << game.failure;
    EXPECT_TRUE(game.files.exists("extra.txt"));
    ASSERT_EQ(game.mods.mods.size(), 2u);
    const auto& script = game.mods.mods[0];
    EXPECT_EQ(script.manifest.id, "own-game");
    EXPECT_TRUE(script.own_script);
    EXPECT_TRUE(script.by_game);
    const auto& bundled = game.mods.mods[1];
    EXPECT_EQ(bundled.manifest.id, "extras");
    EXPECT_TRUE(bundled.by_game);
    EXPECT_FALSE(bundled.own_script);
    // A saved game lists the bundled mod and its version, not the game's own script.
    ASSERT_EQ(game.host->player_mod_records().size(), 1u);
    EXPECT_EQ(game.host->player_mod_records()[0].id, "extras");
    EXPECT_EQ(game.host->player_mod_records()[0].version, "1.2.0");
}

TEST(pack_game, its_own_script_is_not_mounted_as_a_mod_over_the_game) {
    own_game game;
    ASSERT_TRUE(game.start({"starspeed.testgame"})) << game.failure;
    const auto layers = game.files.read_layers("game.toml");
    ASSERT_TRUE(layers);
    EXPECT_EQ(layers->size(), 1u);
}

TEST(pack_game, a_bundled_mod_that_is_missing_or_a_script_that_is_missing_is_refused) {
    const auto dir = test_files::temp_root() / "pack_game_missing";
    fs::remove_all(dir);
    fs::create_directories(dir / "mods" / "empty");
    games::pack::pack_manifest manifest;
    manifest.id = "g";
    manifest.bundled_mods = {"mods/absent"};
    auto absent = games::pack::bundled_mod_dirs(dir, manifest);
    ASSERT_FALSE(absent);
    EXPECT_NE(absent.error().message.find("mods/absent"), std::string::npos);
    manifest.bundled_mods = {"mods/empty"};
    auto bare = games::pack::bundled_mod_dirs(dir, manifest);
    ASSERT_FALSE(bare);
    EXPECT_NE(bare.error().message.find("mod.toml"), std::string::npos);
    manifest.script = "game.lua";
    auto script = games::pack::own_script_mod(dir, manifest);
    ASSERT_FALSE(script);
    EXPECT_NE(script.error().message.find("game.lua"), std::string::npos);
    manifest.script.clear();
    const auto none = games::pack::own_script_mod(dir, manifest);
    ASSERT_TRUE(none);
    EXPECT_FALSE(none->has_value());
}

TEST(pack_game, a_mod_toml_that_is_a_link_out_of_the_pack_is_refused) {
    const auto dir = test_files::temp_root() / "pack_game_link";
    fs::remove_all(dir);
    fs::create_directories(dir / "pack" / "mods" / "linked");
    std::ofstream(dir / "outside.toml") << "id = \"x\"\n";
    std::error_code error;
    fs::create_symlink(dir / "outside.toml", dir / "pack" / "mods" / "linked" / "mod.toml", error);
    if (error)
        GTEST_SKIP() << "no symbolic links here";
    games::pack::pack_manifest manifest;
    manifest.bundled_mods = {"mods/linked"};
    const auto refused = games::pack::bundled_mod_dirs(dir / "pack", manifest);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("mod.toml"), std::string::npos);
}

TEST(pack_game, a_bundled_mod_with_a_broken_manifest_is_refused_naming_it) {
    const auto dir = test_files::temp_root() / "pack_game_broken";
    fs::remove_all(dir);
    fs::create_directories(dir / "mods" / "bad");
    std::ofstream(dir / "mods" / "bad" / "mod.toml") << "id = 5\n";
    games::pack::pack_manifest manifest;
    manifest.bundled_mods = {"mods/bad"};
    const auto dirs = games::pack::bundled_mod_dirs(dir, manifest);
    ASSERT_TRUE(dirs);
    const auto found = ext::find_player_mods(dir / "nowhere", std::nullopt, {}, {}, *dirs);
    ASSERT_FALSE(found);
    EXPECT_NE(found.error().message.find("mod.toml"), std::string::npos) << found.error().message;
}

TEST(pack_game, a_script_whose_id_a_mod_already_has_is_refused) {
    own_game game;
    ASSERT_TRUE(game.start({"starspeed.testgame"})) << game.failure;
    auto script = games::pack::own_script_mod(fixture(), *game.manifest);
    ASSERT_TRUE(script);
    ASSERT_TRUE(script->has_value());
    ext::player_mods mods;
    mods.mods.push_back({});
    mods.mods[0].manifest.id = "own-game";
    const auto added = games::pack::add_own_script(mods, std::move(*script));
    ASSERT_FALSE(added);
    EXPECT_NE(added.error().message.find("own-game"), std::string::npos);
}
