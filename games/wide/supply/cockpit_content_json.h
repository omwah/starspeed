#pragma once
// What the cockpit is drawn from, as JSON: its pictures' names and the tables of its stars, radar,
// lights, gauges and blinking colours.

#include "core/error.h"
#include "games/common/supply/cockpit_content.h"
#include "games/common/ui/colour_places.h"

#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// Reads the cockpit's content from `text` (the file named `where`). Every key may be left out;
/// what is left out is empty, and the cockpit's screens need what they ask for:
///
///  - `picture`, `full_colour`, `bracket_picture`: the names of the pictures (plain names;
///  `pictures/<name>.png`);
///  - `stars`: `{"colours": [5 palette entries, by how bright a star is], "speeds": [25 numbers:
///    how hard the ship's speed, in tens, pushes the stars out], "vga_ramp": true or false}`;
///  - `radar`: `{"range": [3 distances, nearest first], "box_width": [7], "box_height": [7]}`, the
///    sizes of the box round the chosen mark by kind of thing;
///  - `blink`: `{"pulse": [4 colours], "amber": [16], "blue": [16]}`, each colour three numbers
///    from 0 to 63 (red, green, blue);
///  - `lights`: rectangles of the cockpit's picture, `{"x", "y", "width", "height"}`, at most 128;
///  - `gauge_bars`: the width of each gauge's bar, at most 64 numbers from 0 to 255;
///  - `system_names`: the ship's systems as the cockpit names them, at most 64 texts of printable
///    ASCII, none longer than 32 characters;
///  - `glow_shades`: at most six palette entries.
///
/// A colour may be given as red, green and blue or by name too: `own` says how it is read.
///
/// A key not named here, a value of the wrong kind or out of range, or a list of the wrong length
/// is refused, naming `where` and the place.
core::result<cockpit_content> read_cockpit_content_json(std::string_view text,
                                                        const std::string& where,
                                                        const ui::own_colours& own = {});

} // namespace starspeed::games::supply
