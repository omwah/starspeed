// Videos made while the studio does other things (see the header).
#include "studio/core/video_jobs.h"

#include "studio/core/strings.h"

#include <atomic>
#include <system_error>
#include <thread>

namespace starspeed::studio {

struct video_jobs::one {
    std::filesystem::path out;
    std::unique_ptr<video_job> job;
    std::atomic<bool> stop{false}, done{false};
    std::string says; ///< the thread's, read once `done`
    bool failed = false;
    std::thread thread;

    void end() {
        if (thread.joinable())
            thread.join();
    }
    video_progress progress() const {
        if (!done)
            return {out, "making", job->seconds_made(), {}};
        if (failed && stop)
            return {out, "stopped", 0, {}};
        return {out, failed ? "failed" : "done", 0, says};
    }
};

video_jobs::video_jobs() = default;

video_jobs::~video_jobs() {
    for (auto& job : all_)
        job->stop = true;
    for (auto& job : all_)
        job->end();
}

core::result<int> video_jobs::start(std::unique_ptr<video_job> job,
                                    const std::filesystem::path& out) {
    std::error_code error;
    const auto file = std::filesystem::absolute(out, error).lexically_normal();
    for (const auto& other : all_)
        if (!other->done && other->out == file)
            return core::fail(core::errc::invalid, tr("video_jobs.video_file_being_made_already"));
    auto& made = *all_.emplace_back(std::make_unique<one>());
    made.out = file;
    made.job = std::move(job);
    made.thread = std::thread([&made] {
        const auto said = made.job->run(&made.stop);
        made.failed = !said.has_value();
        made.says = said ? *said : said.error().message;
        made.done = true;
    });
    return static_cast<int>(all_.size());
}

core::result<video_jobs::one*> video_jobs::numbered(int number) const {
    if (number < 1 || static_cast<std::size_t>(number) > all_.size())
        return core::fail(core::errc::invalid, tr("video_jobs.there_no_video_number_scene"));
    return all_[static_cast<std::size_t>(number) - 1].get();
}

core::result<video_progress> video_jobs::progress(int number) const {
    const auto found = numbered(number);
    if (!found)
        return std::unexpected(found.error());
    return (*found)->progress();
}

core::result<video_progress> video_jobs::stop(int number) {
    const auto found = numbered(number);
    if (!found)
        return std::unexpected(found.error());
    if (!(*found)->done)
        (*found)->stop = true;
    (*found)->end();
    return (*found)->progress();
}

} // namespace starspeed::studio
