// How a run goes for each kind of game (games/common/host/run_policy.h): what the original games'
// policy and a pack's say of the saved games' folder, the modules, the window and the original
// games' models drawn by the GPU. (Their cadence is tested on a fight: tests/assets/
// cadence_loop_test.cpp.)
#include "games/builtin_modules.h"
#include "games/common/host/game_host.h"
#include "games/common/host/original_run.h"
#include "games/common/host/pack_run.h"
#include "games/common/module/builtin_module.h"
#include "games/common/present/mesh_painter.h"
#include "games/common/present/original_presentation.h"

#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace {

using namespace starspeed;

std::vector<std::string> told_by(games::host::run_policy& policy,
                                 games::present::presentation& drawing,
                                 const games::host::gpu_models_run& run, bool* taken = nullptr) {
    std::vector<std::string> lines;
    const bool took = policy.take_gpu_models(
        drawing, run, [&lines](const std::string& line) { lines.push_back(line); });
    if (taken)
        *taken = took;
    return lines;
}

games::host::gpu_models_run asked_in_a_window(int per_unit) {
    games::host::gpu_models_run run;
    run.asked.per_unit = per_unit;
    run.executor_asked = true;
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

TEST(run_policy, an_original_game_takes_its_models_on_the_gpu_only_where_they_can_be_had) {
    {
        const auto policy = games::host::make_original_run_policy();
        auto drawing = games::present::make_original_presentation();
        bool taken = false;
        EXPECT_TRUE(told_by(*policy, *drawing, asked_in_a_window(3), &taken).empty());
        EXPECT_TRUE(taken);
        std::vector<std::string> lines;
        policy->use_gpu_models(*drawing, true,
                               [&lines](const std::string& line) { lines.push_back(line); });
        EXPECT_EQ(lines,
                  std::vector<std::string>{
                      "graphics: the original games' models drawn by the gpu, 3 pixels a unit"});
        EXPECT_EQ(drawing->pixels_per_unit({320, 200}), 3);
    }
    {
        const auto policy = games::host::make_original_run_policy();
        auto drawing = games::present::make_original_presentation();
        auto run = asked_in_a_window(3);
        run.recording = true;
        bool taken = true;
        EXPECT_EQ(told_by(*policy, *drawing, run, &taken),
                  std::vector<std::string>{
                      "graphics: STARSPEED_GPU_MODELS is not available with --record; the models "
                      "are drawn as the original draws them"});
        EXPECT_FALSE(taken);
        // (None taken: nothing is said as the executor comes.)
        std::vector<std::string> lines;
        policy->use_gpu_models(*drawing, true,
                               [&lines](const std::string& line) { lines.push_back(line); });
        EXPECT_TRUE(lines.empty());
        EXPECT_EQ(drawing->pixels_per_unit({320, 200}), 1);
    }
    {
        const auto policy = games::host::make_original_run_policy();
        auto drawing = games::present::make_original_presentation();
        auto run = asked_in_a_window(3);
        run.executor_asked = false;
        EXPECT_EQ(told_by(*policy, *drawing, run),
                  std::vector<std::string>{
                      "graphics: STARSPEED_GPU_MODELS is for an original game in a window with "
                      "--gpu-executor; the models are drawn as the original draws them"});
        EXPECT_TRUE(told_by(*policy, *drawing, asked_in_a_window(0)).empty()) << "not asked";
    }
}

TEST(run_policy, a_pack_takes_no_original_models_and_says_so_where_they_are_asked_for) {
    games::pack::pack_manifest manifest;
    manifest.id = "tiny";
    const auto policy = games::host::make_pack_run_policy(manifest);
    auto drawing = games::present::make_truecolour_presentation(2, {});
    bool taken = true;
    EXPECT_EQ(told_by(*policy, *drawing, asked_in_a_window(3), &taken),
              std::vector<std::string>{
                  "graphics: STARSPEED_GPU_MODELS is for an original game in a window with "
                  "--gpu-executor; the models are drawn as the original draws them"});
    EXPECT_FALSE(taken);
    auto run = asked_in_a_window(3);
    run.recording = true;
    EXPECT_EQ(told_by(*policy, *drawing, run).size(), 1u)
        << "a pack is told the models are an original game's, recording or not";
    EXPECT_TRUE(told_by(*policy, *drawing, asked_in_a_window(0)).empty()) << "not asked";
}
