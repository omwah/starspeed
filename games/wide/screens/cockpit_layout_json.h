#pragma once
// A pack's cockpit layout record, `layouts/cockpit.json`.

#include "core/error.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/ui/colour_places.h"

#include <string>
#include <string_view>

namespace starspeed::games::screens {

/// Reads the record `text` of the file `file` (named in what is wrong). What it leaves out is the
/// original games' value; a key it does not know, a value of the wrong kind or a number out of its
/// range is refused, and so is a record any of whose places does not lie inside its space (see
/// `docs/modding/experimental/layouts-cockpit.md`).
core::result<cockpit_layout> read_cockpit_layout(std::string_view text, std::string_view file,
                                                 const ui::own_colours& own = {});

/// Why `layout` cannot be drawn (a place outside its space), or empty if it can.
std::string cockpit_layout_problem(const cockpit_layout& layout);

/// `layout` as a record of a pack would give it, with every key.
std::string write_cockpit_layout(const cockpit_layout& layout);

} // namespace starspeed::games::screens
