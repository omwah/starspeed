#pragma once
// The pictures a star map draws its systems with: a shaded ball, a ring, a square and a star in a
// colour, and a game's own small picture of a sun, cut round or left square. Each is made once, as
// an RGBA picture larger than it is shown.

#include "content/content.h"
#include "games/common/supply/cockpit_content.h"
#include "games/common/supply/star_map_look.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::screens::star_map {

/// A colour for a system called `key` that nothing gives one: one of a fixed list, always the same.
content::rgb colour_picked_for(std::string_view key);

/// The colours of the systems' suns, palette entries by the system's name in lower case: those of
/// their dots on the radar, of the fight's sky where it has the sun, else of the places' models. A
/// system whose sun has none is not in it.
std::map<std::string, int, std::less<>> sun_colours_of(const supply::cockpit_content& cockpit);

/// `colour` as a place that has gone dark is drawn: dull and dark.
content::rgb dimmed(const content::rgb& colour);
/// An RGBA picture with each of its colours dimmed.
content::image dimmed(content::image picture);

/// The picture of a dot of the shape `form` in `colour` (a flat dot for `dot` and `picture`).
content::image dot_picture(supply::star_map_look::shape form, const content::rgb& colour);

/// A game's picture made ready: an RGBA picture at most 192 pixels wide and high (a palette
/// picture in its own palette, or in `colours`, its entry 0 clear), cut to a circle where `round`,
/// with an edge in `edge` if given. A picture that is not whole gives an empty one.
content::image framed_picture(const content::image& picture, const content::palette& colours,
                              bool round, const std::optional<content::rgb>& edge);

} // namespace starspeed::games::screens::star_map
