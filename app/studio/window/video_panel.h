#pragma once
// The window's maker of videos: a box that asks for the size, the frames a second and the file,
// then makes the video of the scene shown on a thread of its own (by running the game, as the
// command `scene.video` does) and says how far it has got.

#include "studio/core/preview.h"

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>

namespace starspeed::studio {

class video_panel {
public:
    video_panel() = default;
    /// Gives up a video still being made.
    ~video_panel();
    video_panel(const video_panel&) = delete;
    video_panel& operator=(const video_panel&) = delete;

    /// Opens the box for `what`; with a video being made already it shows that one.
    void ask(const preview_of& what);
    /// Draws the box, where it is open. What there is to say when a video is done, or cannot be
    /// made, is put in `said` (with `bad` set for the latter).
    void draw(const project& pack, const std::filesystem::path& game, std::string& said, bool& bad);
    bool making() const { return thread_.joinable(); }
    /// Gives up the video being made and waits until the game making it has ended.
    void give_up();
    /// Opens the box again, where another question has taken its place.
    void show_again() { wanted_ = true; }

private:
    void start(const project& pack, const std::filesystem::path& game, std::string& said,
               bool& bad);

    preview_of what_;
    bool wanted_ = false;
    bool replace_asked_ = false; ///< the file is there, and whether to replace it is asked
    int size_ = 1;               ///< of the sizes offered
    int fps_ = 60;
    std::string file_;
    std::unique_ptr<video_job> job_;
    std::thread thread_;
    std::atomic<bool> stop_{false}, done_{false};
    std::string result_; ///< the thread's, read once `done_`
    bool failed_ = false;
};

} // namespace starspeed::studio
