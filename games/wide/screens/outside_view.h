#pragma once
// A picture of what is outside a ship or a station, seen from a place on it: the stars, the bodies
// of the system and the ships of a wide world, on black, drawn once off the screen (a room's
// windows show such pictures: room/window_glass.h). It draws the world as the cockpit does, through
// the same painter, from a free eye, and leaves the world as it was: the fight's hash is the same
// with and without it.

#include "content/content.h"
#include "games/common/present/presentation.h"
#include "games/wide/combat/wide_fight.h"
#include "games/wide/screens/view_lights.h"
#include "games/wide/screens/wide_view_painter.h"

#include <array>
#include <cstdint>
#include <optional>

namespace starspeed::games::screens {

/// Where a picture of what is outside is taken from, and how much it shows.
struct outside_look {
    /// The eye, in whole units from the middle of the body it is on, along that body's own axes
    /// (right, ahead, up).
    std::array<std::int32_t, 3> eye{};
    int right = 0, up = 0; ///< the way it looks: degrees to the right of the body's nose, and up
    int wide = 60;         ///< how much it shows across, in degrees
    int width = 320, height = 200; ///< the picture's size, in pixels
};

/// What the picture is drawn with. Nothing here is owned.
struct outside_assets {
    wide_view_assets view;                         ///< the models and the bodies of the system
    present::presentation* presentation = nullptr; ///< one that draws meshes
    const space3d::trig* trig = nullptr;
    content::palette
        colours{}; ///< the flight's (the stars' own, where the layout gives them, over)
    tipped_ships tipped{};
    /// The lighting it is drawn by, as the flight's is (none of it given: it is not lit).
    flight_lights::source lights;
};

/// What the place is on: a body of the world, which is left out of the picture (with the player's
/// ship, 0, its turret), or a stand where no body is, as of a ship that is not in the world.
struct outside_host {
    int body = -1;                                       ///< the body (-1: none, but the stand)
    combat::wide::vec64 at{};                            ///< the stand's place, in fine units
    combat::wide::mat facing = combat::wide::identity(); ///< and the way it is turned
};

/// The picture (RGBA, opaque) of what is seen from `place` on `host`: none where there is no such
/// body or the presentation draws no meshes. The stars are the flight's own, scattered as the
/// layout says.
std::optional<content::image> outside_view(combat::wide_fight& fight, const outside_assets& assets,
                                           const outside_host& host, const outside_look& place);

} // namespace starspeed::games::screens
