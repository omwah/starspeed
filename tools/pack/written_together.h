#pragma once
// Files a command writes together, whole or not at all: each into a new file beside its place, then
// all put in their places.

#include "core/error.h"

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace starspeed::tools::pack {

/// Files written together. Each is first written into a file of its own beside its place, of a name
/// nobody can have put a file or a link at beforehand. `put` then moves them there; where one
/// cannot be moved, those there before are put back.
class written_together {
public:
    using mover = std::function<void(const std::filesystem::path& from,
                                     const std::filesystem::path& to, std::error_code& error)>;

    /// `move` renames a file over another (a test may give one that fails).
    explicit written_together(mover move = {});
    written_together(const written_together&) = delete;
    written_together& operator=(const written_together&) = delete;
    ~written_together();

    core::result<void> add(const std::filesystem::path& place, std::string_view bytes);
    core::result<void> put();

private:
    struct file {
        std::filesystem::path place, fresh, old; ///< `old`: a copy of the one there before, if any
    };
    mover move_;
    std::vector<file> files_;
};

} // namespace starspeed::tools::pack
