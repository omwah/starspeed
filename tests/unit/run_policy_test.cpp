// How a run goes for each kind of game (games/common/host/run_policy.h): what the original games'
// policy and a pack's say of the saved games' folder, the modules, the window and the original
// games' models drawn by the GPU. (Their cadence is tested on a fight: tests/assets/
// cadence_loop_test.cpp.)
#include "games/builtin_modules.h"
#include "games/common/host/game_host.h"
#include "games/common/module/builtin_module.h"
#include "games/dos16/host/original_run.h"
#include "games/dos16/present/original_presentation.h"
#include "games/wide/host/pack_run.h"
#include "games/wide/present/mesh_painter.h"

#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace {

using namespace starspeed;

std::vector<std::string> told_by(const games::host::run_policy& policy,
                                 const games::host::gpu_models_run& run, bool* offered = nullptr) {
    std::vector<std::string> lines;
    const bool may =
        policy.offers_gpu_models(run, [&lines](const std::string& line) { lines.push_back(line); });
    if (offered)
        *offered = may;
    return lines;
}

games::host::gpu_models_run asked_in_a_window(int per_unit) {
    games::host::gpu_models_run run;
    run.asked.given = per_unit > 0;
    run.asked.per_unit = per_unit;
    return run;
}

} // namespace

TEST(run_policy, an_original_game_keeps_the_programs_folder_and_window) {
    const auto policy = games::host::make_original_run_policy();
    EXPECT_EQ(policy->save_dir_of("saves"), std::filesystem::path("saves"));
    EXPECT_EQ(policy->window_title(), "starspeed");
    EXPECT_FALSE(policy->picture());
    // (Files that hold no original game: the player's mods are taken as running with any module.)
    const vfs::vfs nothing;
    const std::vector<std::string> known{"a", "b"};
    EXPECT_EQ(policy->running_modules(nothing, known), known);
    EXPECT_FALSE(policy->open_host(nothing));
}

TEST(run_policy, a_pack_keeps_its_saved_games_apart_and_names_its_window) {
    games::pack::pack_manifest manifest;
    manifest.id = "tiny";
    manifest.name = "A Tiny Game";
    manifest.runs_on = std::string(games::common_module_id);
    auto policy = games::host::make_pack_run_policy(manifest);
    EXPECT_EQ(policy->save_dir_of("saves"), std::filesystem::path("saves") / "packs" / "tiny");
    EXPECT_EQ(policy->window_title(), "A Tiny Game");
    EXPECT_FALSE(policy->picture()) << "no [display]: a multiple of 320 x 200";
    const vfs::vfs nothing;
    EXPECT_EQ(policy->running_modules(nothing, {"a"}),
              (std::vector<std::string>{std::string(games::common_module_id),
                                        std::string(games::pack_module_id)}));
    // (As one with no [display] is read: in true colour, and still in that window.)
    manifest.display = games::pack::pack_display{};
    manifest.display->truecolour = true;
    manifest.display->own_size = false;
    policy = games::host::make_pack_run_policy(manifest);
    EXPECT_FALSE(policy->picture());
    // (A benchmark gives it a size, which is then its own.)
    EXPECT_TRUE(policy->set_picture_size(1280, 720));
    ASSERT_TRUE(policy->picture());
    EXPECT_EQ(policy->picture()->width, 1280);
    manifest.display = games::pack::pack_display{};
    manifest.display->width = 640;
    manifest.display->height = 360;
    manifest.display->smooth = true;
    policy = games::host::make_pack_run_policy(manifest);
    const auto picture = policy->picture();
    ASSERT_TRUE(picture);
    EXPECT_EQ(picture->width, 640);
    EXPECT_EQ(picture->height, 360);
    EXPECT_TRUE(picture->smooth);
}

TEST(run_policy, an_original_game_offers_its_models_on_the_gpu_only_where_they_can_be_had) {
    const auto policy = games::host::make_original_run_policy();
    bool offered = false;
    EXPECT_TRUE(told_by(*policy, asked_in_a_window(0), &offered).empty());
    EXPECT_TRUE(offered) << "a window, whether they are asked for yet or not";
    const auto refused = [&](bool games::host::gpu_models_run::* how) {
        auto run = asked_in_a_window(3);
        run.*how = true;
        bool may = true;
        const auto lines = told_by(*policy, run, &may);
        EXPECT_FALSE(may);
        return lines.size() == 1 ? lines.front() : std::string();
    };
    using run_of = games::host::gpu_models_run;
    const std::string only = "graphics: the original games' models are drawn by the gpu only ";
    const std::string instead = "; they are drawn as the original draws them";
    EXPECT_EQ(refused(&run_of::recording), only + "without --record" + instead);
    EXPECT_EQ(refused(&run_of::headless), only + "in a window" + instead);
    EXPECT_EQ(refused(&run_of::software), only + "where the renderer is not software" + instead);
    // The setting alone: a run with no window says nothing of it, a recording does.
    auto run = asked_in_a_window(0);
    run.setting = true;
    run.headless = true;
    EXPECT_TRUE(told_by(*policy, run, &offered).empty());
    EXPECT_FALSE(offered);
    run.headless = false;
    run.recording = true;
    EXPECT_EQ(told_by(*policy, run).size(), 1u);
}

TEST(run_policy, an_original_games_models_are_drawn_at_the_pixels_asked_for_or_the_windows) {
    const auto policy = games::host::make_original_run_policy();
    EXPECT_EQ(policy->gpu_models_per_unit({true, 3, {}}, 1920, 1200, false), 3);
    EXPECT_EQ(policy->gpu_models_per_unit({}, 1920, 1200, false), 6);
    EXPECT_EQ(policy->gpu_models_per_unit({}, 1728, 1080, true), 5);
    auto drawing = games::present::make_original_presentation();
    policy->use_gpu_models(*drawing, 5);
    EXPECT_EQ(drawing->pixels_per_unit({320, 200}), 5);
    EXPECT_TRUE(drawing->draws_meshes());
    policy->use_gpu_models(*drawing, 0);
    EXPECT_EQ(drawing->pixels_per_unit({320, 200}), 1);
    EXPECT_FALSE(drawing->draws_meshes());
}

TEST(run_policy, a_pack_offers_no_original_models_and_says_so_where_they_are_asked_for_by_name) {
    games::pack::pack_manifest manifest;
    manifest.id = "tiny";
    const auto policy = games::host::make_pack_run_policy(manifest);
    bool offered = true;
    EXPECT_EQ(told_by(*policy, asked_in_a_window(3), &offered),
              std::vector<std::string>{
                  "graphics: STARSPEED_GPU_MODELS is for the original games; it changes nothing in "
                  "this one"});
    EXPECT_FALSE(offered);
    auto run = asked_in_a_window(0);
    run.setting = true;
    EXPECT_TRUE(told_by(*policy, run, &offered).empty()) << "the setting is shared by the games";
    EXPECT_FALSE(offered);
    EXPECT_EQ(policy->gpu_models_per_unit({true, 3, {}}, 1920, 1200, false), 0);
}
