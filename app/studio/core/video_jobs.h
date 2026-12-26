#pragma once
// Videos being made while a studio that stays open (an agent's, a session's) does other things:
// each is started, asked how far it has got, and may be given up. They end with the studio.

#include "studio/core/preview.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::studio {

/// How a video started has got on.
struct video_progress {
    std::filesystem::path out;
    std::string state; ///< "making", "done", "failed" or "stopped"
    int seconds = 0;   ///< seconds of video made so far, while it is being made
    std::string says;  ///< done or failed: what the game says
};

class video_jobs {
public:
    video_jobs();
    /// Gives up every video still being made.
    ~video_jobs();
    video_jobs(const video_jobs&) = delete;
    video_jobs& operator=(const video_jobs&) = delete;

    /// Starts `job`, which writes `out`: its number. Refused where a video of that file is being
    /// made already.
    core::result<int> start(std::unique_ptr<video_job> job, const std::filesystem::path& out);
    core::result<video_progress> progress(int number) const;
    /// Gives a video up and waits until it has ended; one that has ended is left as it is.
    core::result<video_progress> stop(int number);

private:
    struct one;
    core::result<one*> numbered(int number) const;
    std::vector<std::unique_ptr<one>> all_;
};

} // namespace starspeed::studio
