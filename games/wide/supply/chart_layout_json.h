#pragma once
// The star chart's layout read from a game's `layouts/chart.json`.

#include "core/error.h"
#include "games/common/screens/chart_layout.h"

#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// The chart's layout as `text` (the JSON of the file named `file`) gives it: each key given
/// replaces the original games' value, and the rest are kept. A key that is not known, a value of
/// another kind or out of range, or a place outside the chart's space is refused, naming the file
/// and the place in it.
core::result<screens::chart_layout> read_chart_layout(std::string_view text,
                                                      const std::string& file);

} // namespace starspeed::games::supply
