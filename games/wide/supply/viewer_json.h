#pragma once
// The ships the ship viewer shows, as a pack lists them in JSON.

#include "core/error.h"
#include "games/common/supply/ship_tables.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// A reader's bounds: places (the player's craft and each species), ships to a place, and the
/// letters of a ship's name and of its line.
constexpr std::size_t viewer_most_places = 64;
constexpr std::size_t viewer_most_ships = 64;
constexpr std::size_t viewer_longest_name = 40;
constexpr std::size_t viewer_longest_about = 200;

/// Reads the viewer's list from `text` (the file named `where`):
///
///     {"pitch": 2048,
///      "ships": [[{"model": 1, "name": "Work boat", "about": "A small work boat.", "distance":
///      600}],
///                [{"model": 0, "name": "Scout", "about": "A fast scout."}]]}
///
/// `ships` has a list for the player's own craft (models of the `ships` set), then one for each
/// species from the second on, in order (models of that species' own set; an empty list for a
/// species with none to show). A ship has its `model` (0 to 127), a `name` and an `about` line
/// (printable letters), and the `distance` it comes to in the game's units (1 to 16383; left out,
/// the viewer takes the model's own radius). `pitch` (0 to 65535, a whole turn being 65536) is how
/// far the eye looks down on the ships. `space` (two whole numbers from 16 to 4096, across and
/// down) and `shape` ("tall" or "square" pixels) lay the page out in a space of its own, with each
/// ship's name and line under its picture; left out, the page is the original's, the picture alone.
/// `loop` (true or false, false left out) has the first ship come again after the last, so that
/// only Escape leaves the viewer. Every key may be left out. A key not named, a value of the wrong
/// kind or out of range, or more places, ships or letters than the bounds above are refused, naming
/// `where` and the place.
core::result<viewer_list> read_viewer_json(std::string_view text, const std::string& where);

} // namespace starspeed::games::supply
