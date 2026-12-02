#pragma once
#include <cstdint>

namespace starspeed::games::dialog {

/// A run of the picture's palette shown in place of another: `count` colours from `from` on, at
/// `to`.
struct colour_run {
    std::uint8_t to = 0, from = 0, count = 0;
};

} // namespace starspeed::games::dialog
