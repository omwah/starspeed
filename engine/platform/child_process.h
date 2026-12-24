#pragma once
/// Starting this program again as a process of its own, and waiting for it.

#include "core/error.h"

#include <string>
#include <utility>
#include <vector>

namespace starspeed::platform {

/// How a child's environment differs from this process's: the variables whose names start with
/// `drop_prefix` (when not empty) are left out, then `set` are put in.
struct child_environment {
    std::string drop_prefix;
    std::vector<std::pair<std::string, std::string>> set;
};

/// The file of the program that is running, in UTF-8 (empty where the system does not say).
std::string own_program();

/// Runs the program `args[0]` with the arguments after it (all UTF-8) and waits until it ends: its
/// exit status, below 0 where it did not end of itself. It writes its errors where this process
/// does; what it prints is dropped. Fails where it cannot be started.
core::result<int> run_child(const std::vector<std::string>& args,
                            const child_environment& environment);

} // namespace starspeed::platform
