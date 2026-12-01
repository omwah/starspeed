#pragma once
#include "content/tables.h"
#include "core/error.h"
#include "games/common/supply/content_source.h"

#include <memory>

namespace starspeed::games::supply {

/// The content of the user's copy of a game: `program` is what its manifest names in the program
/// file.
core::result<std::unique_ptr<content_source>>
make_original_content(const content::game_content& program);

} // namespace starspeed::games::supply
