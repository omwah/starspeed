#pragma once

#include "games/common/screens/cockpit_menu.h"
#include "games/common/session.h"

namespace starspeed::testing {

/// Waits while the first menu is being left for a game (in the earlier game the stars rush past first).
inline void leave_menu(games::session& session) {
    for (int i = 0; i < 1000; ++i) {
        const auto* menu = dynamic_cast<games::screens::cockpit_menu_screen*>(session.screens().top());
        if (!menu || !menu->leaving())
            return;
        session.tick();
    }
}

} // namespace starspeed::testing
