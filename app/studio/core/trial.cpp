#include "studio/core/trial.h"

#include "studio/core/run_program.h"
#include "studio/core/scratch.h"

#include <atomic>
#include <chrono>
#include <thread>
#include <utility>
#include <vector>

namespace starspeed::studio {

namespace fs = std::filesystem;

namespace {

/// The longest a game being tried is left open.
constexpr std::chrono::hours longest{24};

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

} // namespace

struct trials::one {
    std::unique_ptr<scratch> room = std::make_unique<scratch>();
    std::atomic<bool> stop{false}, done{false};
    std::string trouble; ///< the thread's, read once `done`
    std::thread thread;

    ~one() {
        stop = true;
        end();
    }
    void end() {
        if (thread.joinable())
            thread.join();
    }
};

trials::trials() = default;
trials::~trials() = default;

core::result<void> trials::start(const project& pack, const fs::path& game, const trial_of& what) {
    if (playing())
        return core::fail(core::errc::invalid,
                          "The game of the last fight is still open. Close it before you try "
                          "another fight.");
    last_.reset();
    auto made = std::make_unique<one>();
    if (made->room->dir().empty())
        return core::fail(core::errc::io,
                          "The studio could not make a temporary folder for a copy of the pack, "
                          "so the fight was not started. Check that the system's temporary folder "
                          "can be written to.");
    const auto dir = made->room->dir();
    if (auto ok = pack.copy_to(dir / "pack"); !ok)
        return ok;
    std::vector<std::string> args{"--data", utf8(dir / "pack")};
    if (!what.encounter.empty())
        args.insert(args.end(), {"--encounter", what.encounter});
    else
        // (The program counts a practice fight's sizes from 0.)
        args.insert(args.end(),
                    {"--fight", std::to_string(what.people) + ":" + std::to_string(what.size - 1)});
    args.insert(args.end(), {"--save-dir", utf8(dir / "saves"), "--mods", utf8(dir / "mods")});
    last_ = std::move(made);
    last_->thread = std::thread([one = last_.get(), game, args = std::move(args), dir] {
        const auto ran = run_program(game, args, dir / "printed.txt", longest, &one->stop);
        if (!ran) {
            if (!one->stop)
                one->trouble = "The fight was not played. " + ran.error().message;
        } else if (ran->status != 0) {
            constexpr std::size_t most = 1200;
            const auto& said = ran->printed;
            one->trouble = "The game stopped because of an error. The game says:\n" +
                           (said.size() > most ? "..." + said.substr(said.size() - most) : said);
        }
        // (The copy goes as soon as nobody plays it.)
        one->room.reset();
        one->done = true;
    });
    return {};
}

core::result<void> trials::wait() {
    if (last_)
        last_->end();
    if (auto why = take_trouble())
        return core::fail(core::errc::invalid, std::move(*why));
    return {};
}

bool trials::playing() const {
    return last_ && !last_->done;
}

std::optional<std::string> trials::take_trouble() {
    if (!last_ || !last_->done || last_->trouble.empty())
        return std::nullopt;
    return std::exchange(last_->trouble, {});
}

} // namespace starspeed::studio
