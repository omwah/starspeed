#pragma once
// Recordings made into videos and filmed: what a recording keeps of where it started, a recording
// as `--video` plays it (seen through its camera file where it has one), and `--film`, a window in
// which a recording plays while a free camera is flown over it.

#include "core/error.h"
#include "games/common/replay.h"
#include "games/wide/screens/film_camera.h"
#include "input/input.h"
#include "input/recording.h"
#include "video_command.h"

#include <filesystem>
#include <optional>
#include <string>

#ifdef STARSPEED_HAVE_SDL
#include "platform/sdl_platform.h"
#endif

namespace starspeed::launcher {

/// The folder beside a recording that holds where it started: the saved games (`save`) and the
/// settings (`settings.toml`) there were.
std::filesystem::path start_folder(const std::filesystem::path& recording);
/// The camera file beside a recording (`run.txt.camera`).
std::filesystem::path camera_file(const std::filesystem::path& recording);

/// Writes the start folder of `recording`, in place of an earlier one.
core::result<void> keep_start(const std::filesystem::path& recording,
                              const std::filesystem::path& save_dir,
                              const std::filesystem::path& settings_file);

/// A copy of the saved games a recording started from, for its replay to read and write: taken
/// away again with this.
class start_copy {
public:
    start_copy() = default;
    ~start_copy();
    start_copy(const start_copy&) = delete;
    start_copy& operator=(const start_copy&) = delete;
    /// Copies the saved games of the start folder `start`. @return where they are now.
    core::result<std::filesystem::path> make(const std::filesystem::path& start);

private:
    std::filesystem::path made_;
};

/// Reads a camera file (a whole sentence where it cannot be).
core::result<games::screens::camera_path> read_camera(const std::filesystem::path& file);

/// Whether a recording holds checks, so that a replay that parts from it is found out.
bool has_checks(const input::recording& recording);

/// Why a replay that has parted from its recording is stopped, as whole sentences; `then` says
/// what comes of it ("so no video was made").
std::string parted_words(const games::headless_run& run, const input::recording& recording,
                         int tick_rate, const std::string& then);

/// A recording as a video is made of it, through `camera` where the path has the free camera on.
class replay_story final : public video_story {
public:
    /// (All of it outlives this.)
    replay_story(games::session& session, games::headless_run& run,
                 const input::recording& recording, const games::screens::camera_path& camera,
                 int tick_rate)
        : session_(session), run_(run), recording_(recording), camera_(camera),
          tick_rate_(tick_rate) {}

    long long length() const override { return static_cast<long long>(recording_.end); }
    bool tick() override;
    std::string failure() const override { return failure_; }
    void before_picture(long long ran) override;
    void after_picture() override;

private:
    games::session& session_;
    games::headless_run& run_;
    const input::recording& recording_;
    const games::screens::camera_path& camera_;
    int tick_rate_;
    std::string failure_;
    games::screens::filmable* shown_through_ = nullptr;
};

#ifdef STARSPEED_HAVE_SDL
/// What `--film` needs of the launcher.
struct film_stage {
    games::session& session;
    games::headless_run& run;
    games::present::presentation& drawing;
    audio::cue_player& sound;
    audio::mixer& mixed;
    const input::recording& recording;
    int tick_rate = 70;
    double volume = 0.8;          ///< the player's
    std::filesystem::path camera; ///< where the take is written
    double mouse_speed = 1.0;     ///< the player's, for the camera
    bool airplane = false;        ///< and whether up and down are turned round
};

/// Plays the recording in a window made as `window` says, the player's keys flying the free camera
/// over it, and writes the take to the camera file. Returns the program's exit status.
int film_recording(const film_stage& stage, const platform::platform_config& window);
#endif

} // namespace starspeed::launcher
