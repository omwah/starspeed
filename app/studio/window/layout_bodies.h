#pragma once
// Where the layout views get the sun and worlds from, and where a moved one goes: the one place to
// join them to the commands that keep such a move. As it stands they are those the game shows for
// the system, and a move is not kept.

#include "studio/window/layout_scene.h"
#include "studio/window/strings.h"

#include <array>
#include <string>
#include <vector>

namespace starspeed::studio {

class layout_bodies {
public:
    virtual ~layout_bodies() = default;
    /// The bodies as the views show them; `game` is what the game shows for the system.
    virtual std::vector<layout_body> get(const std::vector<layout_body>& game) const {
        return game;
    }
    /// Keeps the body `id` at `to` (units from the encounter's origin) for the encounter
    /// `encounter`; false where it is not kept, with `why` in words.
    virtual bool move(const std::string& encounter, const std::string& id,
                      const std::array<double, 3>& to, std::string& why) {
        static_cast<void>(encounter);
        static_cast<void>(id);
        static_cast<void>(to);
        why = tr("layout.body_not_kept");
        return false;
    }
};

} // namespace starspeed::studio
