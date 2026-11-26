#pragma once

#include "games/common/controls/flight_controls.h"

#include <span>
#include <string_view>

namespace starspeed::games::controls {

/// A control layer that can be chosen by name.
struct flight_layer {
    std::string_view name, summary;
    flight_controls_factory make;
};

/// The layers there are; the first is the one used when none is chosen.
std::span<const flight_layer> flight_layers();
/// The factory of the layer `name`, or an empty one if there is no such layer.
flight_controls_factory find_flight_layer(std::string_view name);

} // namespace starspeed::games::controls
