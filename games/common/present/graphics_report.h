#pragma once
/// What the game says of the path it draws on (the GPU or the software painter), and the frame-time
/// readout the player can switch on.

#include "content/content.h"
#include "core/frame_stages.h"
#include "render/gpu_surface.h"
#include "settings/settings.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::present {

/// Why the software painter is in use, in a few words, from what went wrong in making the GPU. The
/// GPU is had in steps, and the first that fails gives the reason: the device ("no vulkan device";
/// "device creation failed" for a failure that names no step), a feature the game needs that the
/// device lacks ("no <feature>", from `render::missing_feature`: "no depth format", "no storage
/// buffers"), the shaders and pipelines made on it ("pipelines not made"). No message is "unknown".
std::string software_reason(std::string_view creation_error);

/// Whether the software path is forced: by the command-line flag, or by an environment variable
/// that is set to something other than empty, "0", "false", "no" or "off" (in any case).
bool software_forced(bool flag, const char* environment_value);

/// What was said of the GPU executor: yes (`--gpu-executor`, or STARSPEED_GPU_EXECUTOR set to
/// something `software_forced` takes), no (`--no-gpu-executor`, or the variable set to "0",
/// "false", "no" or "off", in any case), or nothing (no flag, and the variable unset or empty),
/// which leaves it to the game. The command line's (`flag`) is taken over the environment's.
std::optional<bool> gpu_executor_asked(std::optional<bool> flag, const char* environment_value);

/// What `STARSPEED_GPU_MODELS` asks for, the original games' models drawn by the GPU (the
/// launcher reads it over the settings' `[video] gpu_models`; nothing here reads the environment).
/// `given` false for none or an empty value: the settings' choice stands. `per_unit` 0 (off) for
/// "0", "false", "no" or "off"; 4 for "1", "on", "true" or "yes"; a whole number 2 to 16 as it is
/// (each in any case). Anything else is not given, with `warning` saying so. (Whether a run draws
/// them is the original games' to say: run_policy.h.)
struct original_models_choice {
    bool given = false;
    int per_unit = 0;
    std::string warning;
};
original_models_choice original_models_asked(const char* value);

/// Where the graphics path in force was chosen.
enum class renderer_source { usual, settings, environment, command_line };

/// The graphics path a run asks for, and where that was chosen.
struct renderer_decision {
    settings::renderer_choice choice = settings::renderer_choice::automatic;
    renderer_source source = renderer_source::usual;
    /// What was set and not taken (an environment variable naming no path), for the log; empty
    /// when nothing was.
    std::string warning;
};

/// The graphics path of a run: the command line's (`--renderer`, or `--software`, given as
/// `command_line`), else the environment's (STARSPEED_RENDERER, `environment_renderer`: "auto",
/// "gpu" or "software" in any case; else STARSPEED_SOFTWARE, `environment_software`, as
/// `software_forced` takes it), else the settings' (`[video] renderer`). A STARSPEED_RENDERER that
/// names no path is not taken (the decision's warning says so), and the others are asked.
renderer_decision choose_renderer(std::optional<settings::renderer_choice> command_line,
                                  const char* environment_renderer,
                                  const char* environment_software,
                                  settings::renderer_choice from_settings);

/// The reason for the software path where the decision chose it: "forced" from the command line
/// or the environment, "chosen" in the settings.
std::string chosen_software_reason(const renderer_decision& decision);

/// The decision as the log tells it: "renderer <word> (<where>)", the word "auto", "gpu" or
/// "software", where "default", "settings", "environment" or "command line".
std::string renderer_words(const renderer_decision& decision);

/// Whether the GPU executor makes the pictures: never on the software path; else as `asked` says
/// (`gpu_executor_asked`), and where nothing was said, for a game that draws on the GPU
/// (`game_draws_on_gpu`: a pack game) on "auto" and "gpu" alike, and not for the original games.
bool executor_on_gpu_path(settings::renderer_choice choice, std::optional<bool> asked,
                          bool game_draws_on_gpu);

/// Whether a run with a window opens the GPU: for a game that draws on it (`game_draws_on_gpu`, a
/// pack game's meshes) on a path that is not software; and for one that does not (the original
/// games, whose pictures are 320x200 of palette indices drawn on the processor) only where the GPU
/// executor was asked for (`executor_asked`), which then shows
/// them on the GPU (the palette looked up and the picture scaled there).
bool gpu_opened(bool game_draws_on_gpu, settings::renderer_choice choice, bool executor_asked);

/// The scaling in use for the scaling chosen (`[video] scaling`): that one, or for "auto" the
/// game's own (linear where it asks for a smooth picture, `game_smooth`, else the nearest pixel).
/// Never `automatic`.
settings::scaling_choice scaling_in_use(settings::scaling_choice chosen, bool game_smooth);

/// The path as the log and the settings menu tell it: "vulkan, <device>, <driver>" with a working
/// `gpu`; "software (<reason>)" without one, or "software (device lost)" with one that has been
/// lost.
std::string graphics_path(const render::gpu_surface* gpu, std::string_view why_software);

/// "graphics: " and the path.
std::string graphics_line(const render::gpu_surface* gpu, std::string_view why_software);

/// Which executor makes the pictures, as the readout and the log tell it: "frames made by the gpu
/// executor" (the GPU composes them and shows them on the window), "frames made in software" (the
/// renderer makes the picture and the window's renderer shows it).
std::string executor_words(bool gpu_executor);

/// `text` cut to at most `most` characters, with "..." in place of what is cut (a `most` under 3
/// just cuts it).
std::string ellipsize(std::string_view text, std::size_t most);

/// `text` cut so that it is at most `pixels` wide drawn in `font` (the font's real glyph widths,
/// in units), with "..." in place of what is cut. Text that fits is returned as it is; when not
/// even the dots fit, as many of them as do (none, when not one does).
std::string ellipsize_to_width(std::string_view text, const content::font& font, int pixels);

/// The way pictures reach the display, as the readout tells it: "vsync on"; "vsync asked, not
/// possible: paced" where the display cannot sync; "low latency (no vsync)"; "low latency not
/// possible: vsync" where the window has no present mode that does not wait.
std::string pacing_words(bool vsync_asked, bool vsync_working);

/// What `--vsync` or the environment variable STARSPEED_VSYNC asks for: "on", "1" or "vsync" vsync
/// (true); "low-latency", "low_latency", "off" or "0" low latency (false); in any case. None for
/// anything else (an empty or unset value too).
std::optional<bool> vsync_choice(const char* words);

/// What `--interpolation` or the environment variable STARSPEED_INTERPOLATION asks for: "on" or
/// "1" pictures drawn between the ticks (true); "off" or "0" each at its last tick (false); in any
/// case. None for anything else (an empty or unset value too).
std::optional<bool> interpolation_choice(const char* words);

/// What `--antialias` or the environment variable STARSPEED_ANTIALIAS asks for: the samples a pixel
/// the 3D scenes of a pack are smoothed with: "off" or "0" none (0); "4", "4x" or "on" four; "8" or
/// "8x" eight; in any case. None for anything else (an empty or unset value too).
std::optional<int> antialias_choice(const char* words);

/// The times of the frames of the last second, for the readout.
class frame_meter {
public:
    /// One pass of the loop, ending at `now`: its whole length, and the parts of it spent on the
    /// simulation, drawing the picture, and presenting it (all in nanoseconds), and what the
    /// stages of drawing and presenting it cost (`core::stages_end`; none when not measured).
    void add(std::uint64_t now, std::uint64_t frame, std::uint64_t simulation,
             std::uint64_t drawing, std::uint64_t present, const core::stage_totals& stages = {});
    void clear() { samples_.clear(); }
    bool empty() const { return samples_.empty(); }

    /// The readout's lines for the path `path` (see `graphics_path`); empty before a first frame.
    /// With stages measured, six lines more: the stages' ms a frame, and the MB a frame sent to
    /// the GPU (and the window's texture) and read back from it; where the GPU executor made the
    /// pictures, a seventh with its stages, and after the MB the share of its frames whose layer
    /// of meshes had a pass drawn on the processor.
    std::string text_lines(std::string_view path) const;
    /// That share, in whole per cent of the frames of the last second (0 with none).
    int cpu_layer_percent() const;

    /// The stages of the frames of the last second added up and divided by their number (whole
    /// nanoseconds and bytes); all zero before a first frame.
    core::stage_totals average_stages() const;
    /// The log's line of the stages: each stage's ms a frame, in order, then the kB a frame
    /// uploaded and read back, and the share of frames whose layer had a pass drawn on the
    /// processor (`cpu_layer_percent`); empty before a first frame.
    std::string stages_log_line() const;

    double average_frame_ms() const;
    /// Frames per second over the last second: the gaps between the frames held, divided by the
    /// time from the first to the last (0 with fewer than two frames).
    double average_fps() const;
    double worst_frame_ms() const;

private:
    struct sample {
        std::uint64_t at, frame, simulation, drawing, present;
        core::stage_totals stages;
    };
    std::deque<sample> samples_;
};

/// Whether the environment variable STARSPEED_TICK_STATS asks for the tick statistics on the
/// standard error stream: only the value "1" does.
bool tick_stats_wanted(const char* environment_value);

/// How the simulation's ticks met the pictures of the last second, for the readout and the log. The
/// simulation runs 70 ticks a second whatever the display does; a pass of the main loop that runs
/// two ticks or more draws only the last of them, and the others are never seen (in smooth motion,
/// a judder). This only counts: it changes nothing in the game.
class tick_meter {
public:
    /// One pass of the loop, whose picture was presented at `now` (nanoseconds) after `ticks` ticks
    /// had been run for it.
    void add(std::uint64_t now, int ticks);
    void clear();
    bool empty() const { return samples_.empty(); }

    /// Over the last second: the ticks run, the pictures presented, the ticks never drawn (the ticks
    /// of each pass but the one that is drawn), and the longest time between two presents in ms (0
    /// before a second one).
    int ticks_run() const;
    int frames() const;
    int never_drawn() const;
    double longest_gap_ms() const;

    /// The readout's two lines (each under 40 characters); empty before a first picture.
    std::string text_lines() const;
    /// The one line of the log: "ticks N/s, frames N/s, never drawn N/s, longest gap X ms".
    std::string log_line() const;

private:
    struct sample {
        std::uint64_t at;
        int ticks;
        std::uint64_t gap; // from the picture before it (0 for the first)
    };
    std::deque<sample> samples_;
    std::uint64_t last_at_ = 0;
    bool has_last_ = false;
};

} // namespace starspeed::games::present
