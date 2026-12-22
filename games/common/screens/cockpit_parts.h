#pragma once
// Small parts of the cockpit that code outside the combat screen names (the cockpit's panel, the
// hooks' pause menu, the readers of a game's cockpit) without the combat screen itself.
#include <cstdint>

namespace starspeed::games::screens {

/// One of the lights on the cockpit's panels that show how each fitted item is doing: where it is
/// (x, y, width, height).
struct light_rect {
    int x = 0, y = 0, w = 0, h = 0;
};

/// What the pause menu asks of the cockpit as it closes.
struct pause_request {
    enum class choice : std::uint8_t { none, leave, save, load };
    choice what = choice::none;
};

} // namespace starspeed::games::screens
