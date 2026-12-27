#pragma once
// Pictures and timelines of a scene or a room, made by the game itself: `starspeed` is run with
// no window on the pack as it is, or on a copy of it with the changes held.

#include "studio/core/project.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::studio {

/// What to play.
struct preview_of {
    bool room = false;
    std::string name;
    std::string args;          ///< what the script is given, as JSON (empty: nothing)
    std::vector<int> answers;  ///< the answers taken at its choices
    std::string entry{};       ///< a room: the entry it is entered by (empty: none)
    std::string clicks{};      ///< a room: the places clicked, as `x,y;x,y` (empty: none)
    bool no_particles = false; ///< a room: its emitters left out
    bool encounter = false;    ///< an encounter of the pack, tried: `name` is its file's
    /// How the lighting is drawn: off, medium or high, or no-card, what a computer without a
    /// graphics card draws (empty: as the game chooses). For what is drawn at a size.
    std::string lights{};
};

/// Writes the pictures of `what` after each of `ticks` to the files of `ticks`. Changes held are
/// in a copy of the pack that the game is run on (none held: the pack itself). With `size` (720p,
/// 1080p, 1440p or 4k; a 3D scene only) they are of that size and drawn by the graphics card
/// where there is one. The answer is what the game says drew them (empty without `size`).
core::result<std::string>
render(const project& pack, const std::filesystem::path& game, const preview_of& what,
       const std::vector<std::pair<std::int64_t, std::filesystem::path>>& ticks,
       const std::string& size = {});

/// A video of a 3D scene being made by the game (`starspeed --video`), with its sound. The
/// sound device is the player's own, as their settings have it.
class video_job {
public:
    /// Makes ready: the pack as it is now, changes held included, so that it may be changed while
    /// the video is made. `out` ends in .mp4, .mkv or .mov.
    static core::result<std::unique_ptr<video_job>>
    prepare(const project& pack, const std::filesystem::path& game, const preview_of& what,
            const std::string& size, int fps, const std::filesystem::path& out);
    ~video_job();
    video_job(const video_job&) = delete;
    video_job& operator=(const video_job&) = delete;

    /// Makes it, waiting until it is done (may be called on a thread of its own, with `stop` to
    /// give it up): the line in which the game says what it made.
    core::result<std::string> run(const std::atomic<bool>* stop = nullptr);
    /// The seconds of video made so far (may be asked while it runs).
    int seconds_made() const;

private:
    struct state;
    explicit video_job(std::unique_ptr<state> held);
    std::unique_ptr<state> state_;
};

/// The calls a 3D scene makes, each with its tick, as the game prints them (`--log`).
core::result<std::vector<std::string>> timeline(const project& pack,
                                                const std::filesystem::path& game,
                                                const preview_of& what, std::int64_t most_ticks);

} // namespace starspeed::studio
