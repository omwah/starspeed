#include "games/common/controls/catalog.h"

#include "games/common/controls/original_flight_controls.h"

namespace starspeed::games::controls {

std::span<const flight_layer> flight_layers() {
    static const flight_layer layers[] = {
        {"original", "the original games' keys, mouse and joystick", make_original_flight_controls},
    };
    return layers;
}

flight_controls_factory find_flight_layer(std::string_view name) {
    for (const auto& layer : flight_layers())
        if (layer.name == name)
            return layer.make;
    return {};
}

} // namespace starspeed::games::controls
