#pragma once

#include "settings/settings.h"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games {

/// The player's settings while the game runs: what they are, who is to be told when one changes, and the file that
/// remembers them.
class preferences {
public:
    using listener = std::function<void(const settings::settings&)>;

    /// `values` are those in force from the start (the file's, with what the command line says over them: that is not
    /// written unless it is changed here). `file` is where changes are kept (empty: nowhere).
    explicit preferences(settings::settings values, std::filesystem::path file = {});

    const settings::settings& values() const { return values_; }

    /// Tells `apply` the values now and after every change.
    void listen(listener apply);

    /// Changes the values; everyone listening hears of it.
    void change(const std::function<void(settings::settings&)>& alter);

    /// Writes what has been changed since the last save into the file. A failure is said on the error stream, and the
    /// changes are tried again at the next save.
    void save();

    /// The largest window size (as a multiple of 320x200) that the screen has room for.
    int largest_scale() const { return largest_scale_; }
    void set_largest_scale(int scale) { largest_scale_ = scale; }

    /// The largest window, as a percent of the picture a game names for itself, that the screen has
    /// room for; 0 while the game does not name one (its window is a multiple of 320x200,
    /// `largest_scale`).
    int largest_percent() const { return largest_percent_; }
    void set_largest_percent(int percent) { largest_percent_ = percent; }

    /// Why MT-32 sound cannot be chosen, in the few words of the settings menu ("no MT-32 ROMs"); empty when it can.
    const std::string& mt32_missing() const { return mt32_missing_; }
    void set_mt32_missing(std::string why) { mt32_missing_ = std::move(why); }

    /// The graphics path, as the settings menu tells it ("vulkan, <device>, <driver>"); told afresh
    /// at each look (the GPU may be lost meanwhile). Empty text: not told.
    std::string graphics() const { return graphics_ ? graphics_() : std::string(); }
    void set_graphics(std::function<std::string()> tell) { graphics_ = std::move(tell); }

    /// Whether the run shows its pictures on a display, so that the settings menu offers the way
    /// they are paced (vsync or low latency); a run with no window has none to offer.
    bool vsync_offered() const { return vsync_offered_; }
    void set_vsync_offered(bool offered) { vsync_offered_ = offered; }

    /// The graphics path this run started on, where the settings menu offers the choice of it (a
    /// run with a window, of a game that draws on the GPU); none where it does not. The choice the
    /// menu makes holds from the next start, and the menu says so while it is not this one.
    const std::optional<settings::renderer_choice>& renderer_started() const {
        return renderer_started_;
    }
    void set_renderer_started(std::optional<settings::renderer_choice> started) {
        renderer_started_ = started;
    }

    /// Whether this run has a graphics card to draw with (told with the graphics path): what
    /// the lighting's "auto" goes by.
    bool card() const { return card_; }
    void set_card(bool card) { card_ = card; }

    /// Whether the settings menu offers the picture's scaling (a run with a window), and the
    /// correction of the aspect too (a window whose game's picture is 320x200).
    bool scaling_offered() const { return scaling_offered_; }
    bool aspect_offered() const { return aspect_offered_; }
    void set_picture_offered(bool scaling, bool aspect) {
        scaling_offered_ = scaling;
        aspect_offered_ = aspect;
    }

    /// Whether the settings menu offers the original games' models drawn by the GPU: a run of an
    /// original game that can (a window, no recording, a renderer not software) says so with what
    /// finds out whether there is a GPU, asked once, as the page is first opened. And whether they
    /// were asked for and could not be had, which the menu's line then says.
    bool gpu_models_offered() {
        if (gpu_models_likely_)
            gpu_models_offered_ = std::exchange(gpu_models_likely_, nullptr)();
        return gpu_models_offered_;
    }
    void set_gpu_models_offered(std::function<bool()> likely) {
        gpu_models_likely_ = std::move(likely);
    }
    bool gpu_models_failed() const { return gpu_models_failed_; }
    void set_gpu_models_failed(bool failed) { gpu_models_failed_ = failed; }

private:
    std::function<std::string()> graphics_;
    std::function<bool()> gpu_models_likely_;
    bool gpu_models_offered_ = false;
    bool gpu_models_failed_ = false;
    bool card_ = false;
    bool scaling_offered_ = false;
    bool aspect_offered_ = false;
    std::optional<settings::renderer_choice> renderer_started_;
    bool vsync_offered_ = false;
    settings::settings values_, saved_;
    std::filesystem::path file_;
    std::vector<listener> listeners_;
    int largest_scale_ = 6;
    int largest_percent_ = 0;
    std::string mt32_missing_;
};

} // namespace starspeed::games
