#include "studio/core/trial.h"

#include "studio/core/run_program.h"
#include "studio/core/scratch.h"

#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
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

/// Whether the program was asked to end (Ctrl+C, or a signal to end) while it holds `end_signals`.
volatile std::sig_atomic_t end_asked = 0;

void note_end(int) {
    end_asked = 1;
}

/// Has a request to end noted and not followed at once, for as long as it is there.
class end_signals {
public:
    end_signals() {
        end_asked = 0;
        for (std::size_t i = 0; i < before_.size(); ++i) {
            before_[i] = std::signal(numbers[i], note_end);
            if (before_[i] == SIG_IGN) // (what is not to end the program goes on not ending it)
                std::signal(numbers[i], SIG_IGN);
        }
    }
    ~end_signals() {
        for (std::size_t i = 0; i < before_.size(); ++i)
            if (before_[i] != SIG_ERR)
                std::signal(numbers[i], before_[i]);
    }
    end_signals(const end_signals&) = delete;
    end_signals& operator=(const end_signals&) = delete;

private:
#ifdef SIGHUP
    static constexpr std::array numbers{SIGINT, SIGTERM, SIGHUP};
#else
    static constexpr std::array numbers{SIGINT, SIGTERM};
#endif
    std::array<void (*)(int), numbers.size()> before_{};
};

} // namespace

struct trials::one {
    explicit one(const fs::path& pack) : room(std::make_unique<scratch>(pack)) {}

    std::unique_ptr<scratch> room;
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
    auto made = std::make_unique<one>(pack.dir());
    if (const auto& room = made->room->made(); !room)
        return room;
    const auto dir = made->room->dir();
    if (auto ok = pack.copy_to(dir / "pack"); !ok)
        return ok;
    for (const auto& [path, text] : what.with)
        if (auto ok = write_text(dir / "pack" / path, text); !ok)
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

core::result<void> trials::play(const project& pack, const fs::path& game, const trial_of& what) {
    // (Asked to end meanwhile, the program first ends the game and takes the copy away.)
    const end_signals told;
    if (auto ok = start(pack, game, what); !ok)
        return ok;
    while (playing() && !end_asked)
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const bool stopped = playing();
    if (stopped)
        last_->stop = true;
    last_->end();
    auto why = take_trouble();
    if (stopped || end_asked)
        return core::fail(core::errc::invalid,
                          "The fight was stopped before the game was closed. The copy of the pack "
                          "is deleted.");
    if (why)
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
