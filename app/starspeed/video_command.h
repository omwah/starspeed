#pragma once
// The maker of videos of 3D scenes and of recordings (`--video`): the scene or the recording is
// played off line, a tick at a time, its frames are drawn at their own times (between the ticks
// where they fall there), by the graphics card where there is one, and its sound is mixed tick by
// tick as it goes, so that the two are in step however slowly the machine draws. The FFmpeg
// program writes the file. The studio's commands and buttons make their videos by running the
// game with it.

#include "content/content.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games {
class session;
}
namespace starspeed::games::present {
class presentation;
}
namespace starspeed::audio {
class cue_player;
class mixer;
} // namespace starspeed::audio

namespace starspeed::launcher {

/// The samples a second of a video's sound.
inline constexpr int video_sound_rate = 48000;

/// What `--video` and the options beside it ask for.
struct video_request {
    std::filesystem::path out;           ///< .mp4, .mkv or .mov; .png for one picture
    std::string size = "1080p";          ///< 720p, 1080p, 1440p or 4k
    int fps = 60;                        ///< 30 or 60
    std::optional<long long> most_ticks; ///< the video stops after this many ticks of the scene
    long long still_tick = 0;            ///< a .png: the tick it is of
    std::vector<int> answers;            ///< the answers taken at the scene's choices, in order
    bool software = false;               ///< drawn by the processor whatever the machine has
    bool card_asked = false; ///< `--renderer gpu`: a Vulkan drawn in software serves too
    /// `--video-owner`: the process that asked for the video; it is given up when that one ends
    /// (0: nobody is watched).
    long long owner = 0;
};

/// The longest video, in seconds: its sound still fits in a WAV file.
inline constexpr long long longest_video_seconds = 6 * 60 * 60;

struct video_size {
    int width = 0, height = 0;
};

/// `picture` (RGBA) as large as it fits into `to`, its shape kept, in the middle of black. Nothing
/// where it is no picture: no size, or pixels that are not of it.
std::optional<content::image> fitted_picture(const content::image& picture, video_size to);

/// The size the pictures of a video are given to FFmpeg in: `said`, the game's own (0: none), or
/// that of the `first` picture where the game's own would make it smaller (a game of 256 colours
/// draws its screens in their own spaces, whatever size it names).
video_size video_pictures_size(video_size said, video_size first);

/// The size a name means (none: it names none).
std::optional<video_size> video_size_named(std::string_view name);

/// Why `request` cannot be made, as a whole sentence, before anything is loaded (empty: it can).
std::string video_refusal(const video_request& request);

/// The size the game is to draw at for `request`, where the game's own picture is `own`: the
/// least whole number of times it that is at least as large as the video.
video_size video_drawing_size(const video_request& request, video_size own);

/// A recording of a game as a video is made of it.
class video_story {
public:
    virtual ~video_story() = default;
    /// The ticks the recording lasts.
    virtual long long length() const = 0;
    /// One tick. False where the game has ended, or has parted from the recording.
    virtual bool tick() = 0;
    /// Why nothing is to be written, as whole sentences (empty: nothing is wrong).
    virtual std::string failure() const = 0;
    /// Before the picture of the tick `ran` (the ticks done), and after it: what the picture is
    /// seen through.
    virtual void before_picture(long long ran) = 0;
    virtual void after_picture() = 0;
};

/// What a video is made of. `sound` and `mixed` are null where the run has no sound.
struct video_stage {
    games::session& session;
    games::present::presentation& drawing;
    audio::cue_player* sound = nullptr;
    audio::mixer* mixed = nullptr;
    int tick_rate = 70;
    /// Why the scene ended in an error of its script's, filled in as it ends (empty: none).
    const std::string* failure = nullptr;
    /// The size of the pictures the game draws (0: that of the first one drawn). A screen laid out
    /// in a space of another shape or size gives another, which is fitted into this one.
    video_size picture{};
    /// The recording the video is of (null: the 3D scene on top of the session's screens).
    video_story* replay = nullptr;
};

/// Makes what `request` asks of the recording, or of the 3D scene on top of the session's
/// screens. Returns the program's exit status, and says on the output streams what it made or why
/// it could not.
int make_video(const video_stage& stage, const video_request& request);

} // namespace starspeed::launcher
