#pragma once
// Running another program of ours and reading what it prints.

#include "core/error.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

namespace starspeed::studio {

struct program_run {
    int status = -1;     ///< its exit status; below 0 where it did not end of itself
    std::string printed; ///< what it wrote to its output and its errors
};

/// The number the system knows this process by.
long long own_process_id();

/// Runs `program` with `args` (UTF-8, no shell), its output and errors written to the file
/// `capture`, and waits until it ends. Fails where it cannot be started, and where it has not
/// ended after `limit`, when it is stopped, and where `stop` (if given) is set meanwhile, when it
/// is stopped too. A program is stopped by asking it to end, and killed after 5 seconds where it
/// has not (on Windows it and every program it started are ended at once).
core::result<program_run> run_program(const std::filesystem::path& program,
                                      const std::vector<std::string>& args,
                                      const std::filesystem::path& capture,
                                      std::chrono::seconds limit,
                                      const std::atomic<bool>* stop = nullptr);

} // namespace starspeed::studio
