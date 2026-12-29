#include "games/dos16/host/original_run.h"

#include "core/words.h"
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

    bool offers_gpu_models(const gpu_models_run& run, const tell_line& tell) const override {
        if (!run.headless && !run.software && !run.recording)
            return true;
        // (A run with no window says nothing of the setting: its pictures never depend on it.)
        if (run.asked.per_unit > 0 || (run.setting && !run.headless))
            tell(std::string("graphics: the original games' models are drawn by the gpu only ") +
                 (run.headless    ? core::tr("original_run.window")
                  : run.recording ? core::tr("original_run.without_record")
                                  : core::tr("original_run.where_renderer_not_software")) +
                 "; they are drawn as the original draws them");
        return false;
    }
    int gpu_models_per_unit(const present::original_models_choice& asked, int shown_w, int shown_h,
                            bool whole) const override {
        return asked.per_unit > 0 ? asked.per_unit
                                  : present::original_models_per_unit(shown_w, shown_h, whole);
    }
    void use_gpu_models(present::presentation& drawing, int per_unit) const override {
        if (auto* const original = present::as_original(drawing))
            original->use_original_meshes(per_unit);
    }

    // Each frame of an original game's cockpit is held for the same number of refreshes on a 60 Hz
    // display with vsync (dos16/sim/frame_cadence.h): the frames its screens count.
    std::optional<std::uint64_t> cadence_frames(const session& on) const override {
        return on.frames_made();
    }
};

} // namespace

std::unique_ptr<run_policy> make_original_run_policy() {
    return std::make_unique<original_run>();
}

} // namespace starspeed::games::host
