#pragma once

// What the engine itself ships that belongs beside the converted files.

#include "import/detect.h"
#include "import/exporter.h"
#include "vfs/vfs.h"

namespace starspeed::tools {

/// For a build the engine runs: the conversation graphs for the dialogue files that `game` has, and
/// the table that lists them, at the paths a data mod replaces them by (`dialog/<name>.json`).
import::export_options port_files(const vfs::vfs& game, const import::known_build& build);

} // namespace starspeed::tools
