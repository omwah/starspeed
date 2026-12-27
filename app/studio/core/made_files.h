#pragma once
// The files of a pack that a tool of the pack's writes, as the pack lists them in
// `tools/made_files.json`. The studio only reads such a file, since the tool would write over a
// change to it, and after a change says which tools are to be run again.

#include "core/error.h"
#include "studio/core/project.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio {

inline constexpr std::string_view made_files_path = "tools/made_files.json";

/// One tool: how it is run (from the pack's folder), what it writes and what it is made from. A
/// file is a path in the pack, whose last part may have one `*` for any letters; `#key` after it
/// is only what the file has under that key.
struct maker {
    std::string run;
    std::vector<std::string> writes, reads;
};

/// The tools the pack lists; none where it has no list. A list that cannot be read is an error.
core::result<std::vector<maker>> makers_of(const project& pack);

/// Why the change of the file `path` from `before` to `after` may not be made: a tool writes what
/// it changes. Nothing where it may.
std::optional<std::string> written_by_a_tool(const std::vector<maker>& makers,
                                             const std::string& path, std::string_view before,
                                             std::string_view after);

/// How the tool is run that writes the file `path`, or what the file has under its key `key`;
/// empty where none does.
std::string tool_that_writes(const std::vector<maker>& makers, std::string_view path,
                             std::string_view key);

/// How the tools that read the file `path` are run.
std::vector<std::string> tools_to_run(const std::vector<maker>& makers, const std::string& path);

} // namespace starspeed::studio
