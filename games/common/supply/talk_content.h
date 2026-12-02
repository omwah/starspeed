#pragma once
// What the translator display of a conversation is laid out from.

#include "core/bytes.h"
#include "games/common/screens/talk_layout.h"

#include <optional>

namespace starspeed::games::supply {

/// The translator display's layout; none where a game has no translator.
struct translator_content {
    std::optional<screens::talk_layout> layout;
    core::byte_vector old_regions, old_classes,
        old_navigation; // TEMPORARY: the tables as they were
};

/// The original games' layout of the translator: the places, arrangements and moves from the
/// program's tables (`regions`: eleven places of seven 16-bit words each; `arrangements`: a byte
/// for each count of choices; `moves`: four bytes a place, ten places an arrangement), and every
/// other part where the original puts it. None if a table is too short.
std::optional<screens::talk_layout> original_talk_layout(const core::byte_vector& regions,
                                                         const core::byte_vector& arrangements,
                                                         const core::byte_vector& moves);

} // namespace starspeed::games::supply
