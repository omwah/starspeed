#pragma once
/// How a run of the program goes for the kind of game it runs: one of the original games (their
/// side's policy: the files' detection, their saved games read by their front end, their models
/// drawn by the GPU on request, each frame of their cockpit held to the refreshes of a 60 Hz
/// display) or a game made of files (a pack: the wide side's policy). The program picks one as it
/// finds the game (`games::run_policy_for`, builtin_modules.h) and asks it at each point where the
/// kinds differ, in the order of the members below; it tests the kind nowhere else.

#include "core/error.h"
#include "ext/mod_discovery.h"
#include "games/common/present/graphics_report.h"
#include "vfs/vfs.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::games {
class session;
}

namespace starspeed::games::present {
class presentation;
}

namespace starspeed::games::host {

class game_host;

/// Where a policy tells the player a line (the program writes it to the standard error stream).
using tell_line = std::function<void(const std::string&)>;

/// The picture a game names its own size for: the window shows it whole, a percent of it.
struct own_picture {
    int width = 0;
    int height = 0;
    bool smooth = false; ///< shown filtered where it is scaled, unless the player chose otherwise
};

/// What a run asks of the original games' models drawn by the GPU, and how it runs.
struct gpu_models_run {
    present::original_models_choice asked; ///< what `STARSPEED_GPU_MODELS` says
    bool setting = false;                  ///< asked for in the settings (`[video] gpu_models`)
    bool software = false;                 ///< the software path is chosen
    bool headless = false;                 ///< no window
    bool recording = false;                ///< the input is recorded
};

class run_policy {
public:
    virtual ~run_policy() = default;

    /// The folder the game's saved games are kept in, where the player named none: `usual`, the
    /// program's, or one of the game's own under it.
    virtual std::filesystem::path save_dir_of(std::filesystem::path usual) const { return usual; }
    /// The built-in modules the player's mods are taken as running with, out of `known` (every
    /// one the program has), as `files` (the game's own) say.
    virtual std::vector<std::string>
    running_modules(const vfs::vfs& files, const std::vector<std::string>& known) const = 0;
    /// The directories of the mods the game in `game_dir` brings, which are always on (none of
    /// them is the game's own script, which `mods_found` adds).
    virtual core::result<std::vector<std::filesystem::path>>
    bundled_mods(const std::filesystem::path& game_dir) {
        (void)game_dir;
        return std::vector<std::filesystem::path>{};
    }
    /// What the game does with the mods found, before they are mounted: adds its own script, and
    /// leaves out those it no longer takes (each said in `mods.left_out`).
    virtual core::result<void> mods_found(ext::player_mods& mods) {
        (void)mods;
        return {};
    }
    /// What the game refuses of the files once the mods are mounted over them.
    virtual core::result<void> mods_mounted(const vfs::vfs& files) const {
        (void)files;
        return {};
    }
    /// The host of the game in `files` (which outlive it), or why there is none.
    virtual core::result<std::unique_ptr<game_host>> open_host(const vfs::vfs& files) const = 0;
    /// What the game gives its data itself, before the modules load (warnings told to `tell`).
    virtual core::result<void> before_modules(game_host& host, const vfs::vfs& files,
                                              const tell_line& tell) const {
        (void)host, (void)files, (void)tell;
        return {};
    }
    /// What the game says, once the modules have loaded, of how it is drawn.
    virtual void after_modules(game_host& host, const vfs::vfs& files) const {
        (void)host, (void)files;
    }
    /// Loads the game's campaign into `host` (or tells it why there is none), its saved games in
    /// `save_dir`.
    virtual void load_campaign(game_host& host, const vfs::vfs& files,
                               const std::filesystem::path& save_dir) const = 0;

    /// The window's title.
    virtual std::string window_title() const = 0;
    /// The picture the game names its own size for (none: a multiple of 320 x 200).
    virtual std::optional<own_picture> picture() const { return std::nullopt; }

    /// The game's own name for saves and files, where it is a game made of files (empty: not).
    virtual std::string pack_id() const { return {}; }
    /// Has the game drawn in a picture of `width` x `height` pixels in place of the size it names,
    /// each screen at the whole pixels to a unit that fill it: before the modules load. False for
    /// a game whose picture's size cannot be chosen.
    virtual bool set_picture_size(int width, int height) {
        (void)width, (void)height;
        return false;
    }

    /// Whether `run` may draw the original games' models with the GPU, now or once the player asks
    /// for it in the settings; where it may not and they are asked for, `tell` is told so.
    virtual bool offers_gpu_models(const gpu_models_run& run, const tell_line& tell) const = 0;
    /// The pixels a unit those models are drawn at in a window that shows the game's picture
    /// `shown_w` x `shown_h` of the display's pixels large: those of `asked` where it names some,
    /// else by that size (`whole`: a whole number of times the picture's own size that fits in it,
    /// for a scaling that blends the rest).
    virtual int gpu_models_per_unit(const present::original_models_choice& asked, int shown_w,
                                    int shown_h, bool whole) const {
        (void)asked, (void)shown_w, (void)shown_h, (void)whole;
        return 0;
    }
    /// Has `drawing` draw those models with the GPU at `per_unit` pixels a unit from here on, or,
    /// with 0, as the original draws them. (The session's renderer is then to be made anew.)
    virtual void use_gpu_models(present::presentation& drawing, int per_unit) const {
        (void)drawing, (void)per_unit;
    }

    /// The frames the screen on display in `on` has made, where each is held for the same number
    /// of refreshes of a 60 Hz display (dos16/sim/frame_cadence.h); none where the frames are shown
    /// as they come.
    virtual std::optional<std::uint64_t> cadence_frames(const session& on) const = 0;
};

} // namespace starspeed::games::host
