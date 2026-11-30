#pragma once
#include "content/tables.h"
#include "core/error.h"
#include "import/detect.h"
#include "vfs/vfs.h"

namespace starspeed::games::common {

/// What the release's manifest names in its program file: the words, tables and blocks of the game
/// found in `files`.
core::result<content::game_content> read_program_content(const vfs::vfs& files,
                                                         const import::detection& detected);

} // namespace starspeed::games::common
