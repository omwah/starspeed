#pragma once
// How the people of a room are drawn among its things: the soft shadow on the floor under their
// feet, and the light of the room's lamps on them. Only the picture is made of this: nothing of the
// room reads it, and nothing of it is saved.

#include "content/content.h"
#include "games/common/animation/sprite.h"
#include "games/common/screens/sprite_colour.h"
#include "games/wide/room/room_set.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace starspeed::games::room {

/// How strongly a room's people have it, in per cent of the usual look (0: not at all).
struct people_strengths {
    int shadow = 0, light = 0;
};

/// What a sprite's figure measures, in units at a scale of 100 percent.
struct figure_shape {
    int half = 0;          ///< half of how wide it is at its feet
    int tall = 0;          ///< how high it reaches over its origin
    bool hangs = false;    ///< its picture ends clear of the floor its origin is on
    bool shadowed = false; ///< its picture has a soft shadow painted at its feet
};

/// Measures `sheet`'s figure as it stands (`stand_s`, else `idle`, else its first frame).
figure_shape figure_shape_of(const animation::sprite_sheet& sheet);

/// How strong the shadow of a person is: what it says itself (`own`), else none where one is
/// painted in its picture or it hangs over the floor (a thing carried, a lamp), else the room's.
int shadow_strength(std::optional<int> own, const figure_shape& shape, int rooms);

/// Half the width and half the height of the shadow of a figure drawn at `percent`, in units.
struct shadow_size {
    int across = 0, down = 0;
    friend bool operator==(const shadow_size&, const shadow_size&) = default;
};
shadow_size shadow_of(const figure_shape& shape, int percent);

/// The most pixels a shadow's picture has either way: as it is soft all over, a larger one shows
/// nothing more, and is this one drawn larger.
constexpr int shadow_side = 1024;
/// The shadow's picture, `per_unit` pixels to a unit: `2 * across + 1` units by `2 * down + 1`,
/// darkest in the middle and clear at its edge (of fewer pixels where that is over `shadow_side`).
content::image shadow_picture(const shadow_size& size, int strength, int per_unit);

/// A thing of a room in the order it is drawn, as a shadow on the floor meets it.
struct floor_thing {
    int layer = 0, y = 0; ///< its layer and its baseline
    /// It stands on the floor there: a person, or a walk-behind (the room's other objects may lie
    /// flat, a rug or a lift's floor, and a shadow falls on them).
    bool stands = false;
    int reach = 0; ///< how far up the floor from its baseline its own shadow goes (0: no farther)
};

/// For each of `things` (in the order they are drawn), the one its shadow is drawn before: itself,
/// or the first of those that stand so near behind it that the shadow would lie over their feet.
std::vector<std::size_t> shadow_places(const std::vector<floor_thing>& things);

/// How brightly `lamp` burns at the room's tick `tick`, 0 to 256: by the level it is at, less what
/// it flickers.
int brightness(const lamp& lamp, std::int64_t tick);

/// The light of `lamps` on a figure whose feet are at (`x`, `foot`) and whose head is `tall` units
/// above them, `strength` per cent of the usual. Each lamp gives the more the nearer the nearest
/// point of the figure is to it, down to nothing at its reach. However many and strong they are,
/// the figure keeps some of each of its colours, and what is dark on it stays darker than what is
/// light.
screens::sprite_light light_on(std::span<const lamp> lamps, std::int64_t tick, int x, int foot,
                               int tall, int strength);

} // namespace starspeed::games::room
