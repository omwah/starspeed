#pragma once
// A folder of its own for one run of the game, taken away with all in it.

#include "core/error.h"

#include <filesystem>
#include <string>

namespace starspeed::studio {

class scratch {
public:
    /// Makes the folder in the system's temporary folder, which must be there and not in `pack`:
    /// a copy of the pack would lie in the pack.
    explicit scratch(const std::filesystem::path& pack);
    ~scratch();
    scratch(const scratch&) = delete;
    scratch& operator=(const scratch&) = delete;
    /// Whether it was made, and else why not.
    const core::result<void>& made() const { return made_; }
    const std::filesystem::path& dir() const { return dir_; }

private:
    std::filesystem::path dir_;
    core::result<void> made_;
};

} // namespace starspeed::studio
