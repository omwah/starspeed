#pragma once

// What the engine itself ships that belongs beside the converted files.

#include "dos16/import/detect.h"
#include "dos16/import/exporter.h"
#include "vfs/vfs.h"

namespace starspeed::tools {

/// For a build the engine runs: the description of its AdLib driver (`sound.json`), the conversation
/// graphs for the dialogue files that `game` has and the table that lists them, each at the path a
/// data mod replaces it by (`dialog/<name>.json`).
import::export_options port_files(const vfs::vfs& game, const import::known_build& build);

} // namespace starspeed::tools
