#pragma once
#include "core/error.h"
#include "dos16/import/detect.h"
#include "games/common/supply/content_source.h"
#include "vfs/vfs.h"

#include <memory>

namespace starspeed::games::supply {

/// The content of the user's copy of a game, found in `files`: what the release's manifest names
/// in its program file, decoded, and its other files as they are asked for (`files` must outlive
/// what is returned).
core::result<std::unique_ptr<content_source>>
read_original_content(const vfs::vfs& files, const import::detection& detected);

} // namespace starspeed::games::supply
