// The Long Ebb, started from its own directory as the launcher starts a pack: it names its module,
// shows a 1920 by 1080 picture, plays its title with the tune, and goes from its menu to the chart
// of the Shoal. Nothing here needs a file of an original game.
#include <cstdlib>
#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/front_end.h"
#include "games/common/hooks/game_data.h"
#include "games/common/host/game_host.h"
#include "games/common/pack/pack_game.h"
#include "games/common/preferences.h"
#include "games/common/present/presentation.h"
#include "games/common/replay.h"
#include "games/common/session.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_module.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace starspeed;

const std::string game_dir = std::string(STARSPEED_SOURCE_DIR) + "/games/long_ebb";

/// Whether the game's large files are the files and not Git LFS pointers (a checkout that has not
/// fetched them cannot be run).
bool has_its_large_files() {
    const auto title = vfs::directory_source::open(game_dir);
    if (!title)
        return false;
    const auto bytes = (*title)->read("pictures/title.png");
    return bytes && bytes->size() > 200 && (*bytes)[0] == 0x89;
}

/// Where large files are required (a build server sets CI or STARSPEED_REQUIRE_LFS), their absence fails
/// the test instead of skipping it.
bool large_files_are_required() {
    return std::getenv("CI") != nullptr || std::getenv("STARSPEED_REQUIRE_LFS") != nullptr;
}

#define SKIP_WITHOUT_LARGE_FILES()                                                                 \
    if (!has_its_large_files()) {                                                                  \
        if (large_files_are_required())                                                            \
            FAIL() << "games/long_ebb holds Git LFS pointers: fetch them (git lfs pull)";          \
        GTEST_SKIP() << "games/long_ebb holds Git LFS pointers: fetch them (git lfs pull)";        \
    }

/// A key's press or release, as the session is given it.
input::input_event key(const char* code, bool down) {
    return {input::input_event::kind::button, code, down, 0, 0};
}

/// The game, run as the launcher runs a pack: its host and modules (the program's own list), its
/// game kept in the host, and a session on the front end's first screens.
struct long_ebb_run {
    vfs::vfs files;
    std::unique_ptr<games::host::game_host> host;
    std::unique_ptr<games::session> session;
    std::optional<games::pack::pack_manifest> manifest;
    games::common::campaign* game = nullptr;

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
        host = games::host::game_host::open_pack(files, games::pack::module_of(*manifest));
        if (auto applied = games::pack::apply_pack_options(host->data_to_set(), *manifest);
            !applied)
            return ::testing::AssertionFailure() << applied.error().message;
        if (auto loaded = host->load_modules(games::builtin_modules()); !loaded)
            return ::testing::AssertionFailure() << loaded.error().message;
        games::pack::apply_display(host->services(), *manifest);
        auto loaded = games::pack::load_pack(files, *manifest, saves_, host->random());
        if (!loaded)
            return ::testing::AssertionFailure() << loaded.error().message;
        game = host->keep(std::move(loaded->campaign));
        game->use_services(host->services());
        game->use_events(host->events());
        game->use_game_data(host->data());
        game->set_preferences(std::make_shared<games::preferences>(settings::settings{}));
        auto& front = *ext::service_ref<games::hooks::front_end>(host->services());
        if (std::string why; !front.ready(*host, why))
            return ::testing::AssertionFailure() << why;
        const ext::service_ref<games::present::presentation> drawing(host->services());
        session = std::make_unique<games::session>(front.font(*host), host->actions()->defaults(),
                                                   front.cockpit_font(*host), &*drawing);
        auto screens = front.start(*host, {});
        if (!screens)
            return ::testing::AssertionFailure() << screens.error().message;
        for (auto& screen : *screens)
            session->screens().push(std::move(screen));
        return ::testing::AssertionSuccess();
    }

    std::filesystem::path saves_;
};

/// Presses a key for a tick and lets it go, then runs one more tick.
bool press(games::headless_run& walk, const char* code) {
    walk.feed(key(code, true));
    walk.feed(key(code, false));
    return walk.run_ticks(2);
}

/// Presses a key at the title until its four frames are done and the menu is up.
bool through_the_title(games::headless_run& walk) {
    for (int frame = 0; frame < 8 && walk.screen_name() != "main_menu"; ++frame)
        if (!press(walk, "key:space"))
            return false;
    return walk.screen_name() == "main_menu";
}

/// A fresh folder for a test's saved games.
std::filesystem::path fresh_dir(const char* name) {
    const auto dir = test_files::temp_root() / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

} // namespace

TEST(long_ebb, names_its_module_and_the_picture_it_is_drawn_in) {
    SKIP_WITHOUT_LARGE_FILES();
    vfs::vfs files;
    auto source = vfs::directory_source::open(game_dir);
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    const auto manifest = games::pack::read_manifest(files, games::pack_module_names());
    ASSERT_TRUE(manifest) << manifest.error().message;
    EXPECT_EQ(manifest->id, "long-ebb");
    EXPECT_EQ(manifest->name, "The Long Ebb");
    EXPECT_EQ(manifest->runs_on, games::long_ebb::module_id);
    EXPECT_EQ(games::pack::module_of(*manifest), "starspeed.long_ebb");
    ASSERT_TRUE(manifest->display);
    EXPECT_EQ(manifest->display->width, 1920);
    EXPECT_EQ(manifest->display->height, 1080);
    EXPECT_TRUE(manifest->display->truecolour);
    // (All eight parts of the campaign are the game's.)
    ASSERT_TRUE(manifest->subsystems);
    EXPECT_EQ(manifest->subsystems->size(), 8u);
    // (The module is one a game made of files may run on, and it is one of the program's.)
    const auto names = games::pack_module_names();
    EXPECT_NE(std::ranges::find(names, games::long_ebb::module_id), names.end());
}

TEST(long_ebb, starts_to_its_title_then_its_menu_and_a_new_game_opens_the_chart_of_the_shoal) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_start"));
    ASSERT_TRUE(run.start());
    games::headless_run walk(*run.session);
    EXPECT_EQ(walk.screen_name(), "sequence.title");
    ASSERT_TRUE(walk.tick());
    const auto& title = run.session->draw();
    EXPECT_EQ(title.width, 1920);
    EXPECT_EQ(title.height, 1080);

    // A key ends the title; the menu is over the same picture.
    ASSERT_TRUE(through_the_title(walk));
    const auto menu_hash = walk.picture_hash();
    EXPECT_EQ(run.session->draw().width, 1920);

    // New game, its first line: the chart, in the same frame, listing the seven systems.
    ASSERT_TRUE(press(walk, "key:return"));
    EXPECT_EQ(walk.screen_name(), "chart");
    EXPECT_NE(walk.picture_hash(), menu_hash);
    const auto& chart = run.session->draw();
    EXPECT_EQ(chart.width, 1920);
    EXPECT_EQ(chart.height, 1080);
    EXPECT_EQ(run.game->world().view<games::star_system_info>().size(), 7u);
}

TEST(long_ebb, the_settings_page_is_drawn_in_the_games_own_frame_at_the_same_size) {
    SKIP_WITHOUT_LARGE_FILES();
    long_ebb_run run(fresh_dir("starspeed_long_ebb_pages"));
    ASSERT_TRUE(run.start());
    games::headless_run walk(*run.session);
    ASSERT_TRUE(through_the_title(walk));
    const auto menu_hash = walk.picture_hash();
    // Settings is the third line, and the second (Load game, with no saved game) is passed over.
    ASSERT_TRUE(press(walk, "key:down"));
    ASSERT_TRUE(press(walk, "key:return"));
    for (int i = 0; i < 3 && walk.screen_name() != "settings"; ++i)
        ASSERT_TRUE(walk.run_ticks(1));
    ASSERT_EQ(walk.screen_name(), "settings");
    const auto& page = run.session->draw();
    EXPECT_EQ(page.width, 1920);
    EXPECT_EQ(page.height, 1080);
    // (The window is drawn over the menu: the picture is another.)
    EXPECT_NE(walk.picture_hash(), menu_hash);
}

TEST(long_ebb, plays_its_tune_at_the_title_from_its_own_files) {
    SKIP_WITHOUT_LARGE_FILES();
    vfs::vfs files;
    auto source = vfs::directory_source::open(game_dir);
    ASSERT_TRUE(source);
    files.mount("pack", std::move(*source));
    games::hooks::game_data data;
    std::vector<std::string> warnings;
    ASSERT_TRUE(games::pack::read_pack_cues(files, data, warnings));
    EXPECT_TRUE(warnings.empty());
    EXPECT_EQ(data.cues.soundfont(), "music/ebb.sf2");

    struct no_driver final : audio::sound_driver {
        void play(int, int) override { ++played; }
        void stop() override {}
        void tick() override {}
        int played = 0;
    } driver;
    audio::mixer mixed;
    audio::cue_player player(data.cues, driver);
    std::vector<std::string> trouble;
    player.on_trouble([&](std::string_view what) { trouble.emplace_back(what); });
    player.play_recordings(mixed, [&files](std::string_view path) { return files.read(path); });
    player.play("music.title");
    EXPECT_TRUE(mixed.music_playing());
    EXPECT_EQ(driver.played, 0) << "the tune is played from the game's files, not a driver";
    // (It is heard: the tune, played through the game's bank, is not silence.)
    std::vector<std::int16_t> out(2 * 22050);
    mixed.render(out, 22050);
    EXPECT_TRUE(std::ranges::any_of(out, [](std::int16_t sample) { return sample != 0; }));
    EXPECT_TRUE(trouble.empty()) << (trouble.empty() ? "" : trouble.front());
    // The effects the screens ask for by the program's own names are there, and so is the ending's
    // closing tune.
    for (const char* name :
         {"music.talk.vellid", "music.talk.orrow", "music.talk.sesh", "music.talk.warden",
          "music.ending.outcome_1", "music.ending.outcome_2", "music.ending.outcome_3",
          "effect.cockpit.main_gun", "effect.cockpit.explosion", "effect.cockpit.launch",
          "effect.cockpit.hit", "effect.cockpit.system_damaged", "effect.ui.confirm"})
        EXPECT_TRUE(data.cues.find(name)) << name;
    for (const int number : {5, 6, 9, 10, 15})
        EXPECT_TRUE(data.cues.by_number(number)) << number;
}
