#pragma once
/// Starting this program again as a process of its own, and waiting for it.

#include "core/error.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::platform {

/// How a child's environment differs from this process's: the variables whose names start with
/// `drop_prefix` (when not empty; on Windows, whose names ignore case, in any case) and those named
/// in `drop` are left out, then `set` are put in.
struct child_environment {
    std::string drop_prefix;
    std::vector<std::string> drop;
    std::vector<std::pair<std::string, std::string>> set;
};

/// The file of the program that is running, in UTF-8 (empty where the system does not say).
std::string own_program();

/// The number the system knows this process by.
long long process_id();

/// Whether a process of the number `id` is running (yes where that cannot be told).
bool process_runs(long long id);

/// Whether the process `parent`, which started this one, is still running.
bool parent_still_runs(long long parent);

/// The program's argument `index` in UTF-8. On Windows it is taken from the command line in wide
/// characters, which `main`'s own are not; elsewhere, and where that fails, it is `given`.
std::string argument_utf8(int index, const char* given);

/// What tells that a child still goes on: `progress` is asked now and then, and a child for which
/// it has given the same number for `silence` is stopped (empty: nothing is asked).
struct child_watch {
    std::function<std::uint64_t()> progress;
    std::chrono::milliseconds silence{0};
};

/// Runs the program `args[0]` with the arguments after it (all UTF-8) and waits until it ends: its
/// exit status, below 0 where it did not end of itself. It writes its errors where this process
/// does; what it prints is dropped. Fails where it cannot be started, and where it has not ended
/// after `limit`, when it is stopped, or where `watch` hears nothing from it for too long.
core::result<int> run_child(const std::vector<std::string>& args,
                            const child_environment& environment, std::chrono::milliseconds limit,
                            const child_watch& watch = {});

/// A program started to be given its input as it runs (as an encoder is given pictures). Its
/// output is dropped and it writes its errors where this process does. `args[0]` is looked for on
/// the system's path where it names no folder.
class fed_child {
public:
    static core::result<std::unique_ptr<fed_child>> start(const std::vector<std::string>& args);
    /// Stops the program where it has not been finished.
    ~fed_child();
    fed_child(const fed_child&) = delete;
    fed_child& operator=(const fed_child&) = delete;

    /// Gives the program `bytes`, waiting while it takes them. Fails where it takes no more.
    /// Where `give_up` (if given) says so meanwhile, it fails.
    core::result<void> write(std::span<const std::uint8_t> bytes,
                             const std::function<bool()>& give_up = {});
    /// Ends the input and waits for the program: its exit status (below 0 where it did not end of
    /// itself). Where `give_up` (if given) says so meanwhile, the program is stopped and it fails.
    core::result<int> finish(const std::function<bool()>& give_up = {});

private:
    struct state;
    explicit fed_child(std::unique_ptr<state> held);
    std::unique_ptr<state> state_;
};

} // namespace starspeed::platform
