#include "games/dos16/host/original_run.h"

#include "dos16/import/detect.h"
#include "games/common/campaign/campaign.h"
#include "games/common/host/game_host.h"
#include "games/common/module/builtin_module.h"
#include "games/common/session.h"
#include "games/dos16/present/original_meshes.h"
#include "games/dos16/present/original_presentation.h"

#include <string>
#include <utility>

namespace starspeed::games::host {

core::result<std::unique_ptr<game_host>> game_host::open(const vfs::vfs& files) {
    auto detected = import::detect_game(files);
    if (!detected)
        return std::unexpected(detected.error());
    return std::unique_ptr<game_host>(
        new game_host(files, detected->build->module_id, hooks::game_kind::original));
}

namespace {

class original_run final : public run_policy {
public:
    std::vector<std::string> running_modules(const vfs::vfs& files,
                                             const std::vector<std::string>& known) const override {
        if (const auto game = import::detect_game(files))
            return {std::string(common_module_id), game->build->module_id};
        return known;
    }
    core::result<std::unique_ptr<game_host>> open_host(const vfs::vfs& files) const override {
        return game_host::open(files);
    }
    void load_campaign(game_host& host, const vfs::vfs& files,
                       const std::filesystem::path& save_dir) const override {
        if (auto loaded = common::campaign::load(files, save_dir, host.random()); loaded)
            host.keep(std::move(*loaded));
        else
            host.no_campaign(loaded.error().message);
    }

    std::string window_title() const override { return "starspeed"; }

    bool take_gpu_models(present::presentation& drawing, const gpu_models_run& run,
                         const tell_line& tell) override {
        per_unit_ = present::original_models_wanted(run.asked, run.executor_asked, run.software,
                                                    run.headless, run.recording);
        if (run.asked.per_unit > 0 && per_unit_ == 0)
            tell(run.recording && run.executor_asked && !run.headless
                     ? "graphics: STARSPEED_GPU_MODELS is not available with --record; the "
                       "models are drawn as the original draws them"
                     : "graphics: STARSPEED_GPU_MODELS is for an original game in a window with "
                       "--gpu-executor; the models are drawn as the original draws them");
        auto* const original = present::as_original(drawing);
        taken_ = per_unit_ > 0 && original && original->take_original_meshes(per_unit_);
        return taken_;
    }
    void use_gpu_models(present::presentation& drawing, bool on_gpu_executor,
                        const tell_line& tell) override {
        if (!taken_)
            return;
        present::as_original(drawing)->use_original_meshes(on_gpu_executor);
        tell(std::string("graphics: the original games' models ") +
             (on_gpu_executor
                  ? "drawn by the gpu, " + std::to_string(per_unit_) + " pixels a unit"
                  : "drawn as the original draws them: the gpu executor is not in use"));
    }

    // Each frame of an original game's cockpit is held for the same number of refreshes on a 60 Hz
    // display with vsync (dos16/sim/frame_cadence.h): the frames its screens count.
    std::optional<std::uint64_t> cadence_frames(const session& on) const override {
        return on.frames_made();
    }

private:
    int per_unit_ = 0;   ///< the pixels a unit the models are drawn at (0: not drawn by the GPU)
    bool taken_ = false; ///< the presentation took them
};

} // namespace

std::unique_ptr<run_policy> make_original_run_policy() {
    return std::make_unique<original_run>();
}

} // namespace starspeed::games::host
