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
    enum class choice : std::uint8_t { none, leave, save, load, photo };
    choice what = choice::none;
    /// Asked over a room, a talk in one or a form, not over a cockpit: the menu opens the load
    /// dialog itself, and a game read there takes the place of everything on the screens.
    bool over_room = false;
    /// Over a room: whether the game may be saved as the room stands (else its line is dim).
    bool may_save = true;
    /// Asked over a page (a form, a talk on its own page): the game is not saved from it, whatever
    /// is under it.
    bool over_page = false;
    /// Over a cockpit that photo mode can be entered from as it stands: the menu offers it.
    bool may_photo = false;
};

} // namespace starspeed::games::screens
