#include "games/common/controls/catalog.h"

#include "games/common/controls/original_flight_controls.h"
#include "games/common/controls/quick_flight_controls.h"

#include <utility>

namespace starspeed::games::controls {

namespace {

flight_controls_factory original(std::shared_ptr<const flight_tuning>) { return make_original_flight_controls; }

flight_controls_factory quick(std::shared_ptr<const flight_tuning> tuning) {
    return [tuning = std::move(tuning)] { return std::make_unique<quick_flight_controls>(tuning); };
}

} // namespace

std::span<const flight_layer> flight_layers() {
    static const flight_layer layers[] = {
        {"original", "the original games' keys, mouse and joystick", original},
        {"quick", "the same keys; what is flown turns much faster, by the mouse, keys and joystick", quick},
    };
    return layers;
}

flight_controls_factory find_flight_layer(std::string_view name, std::shared_ptr<const flight_tuning> tuning) {
    for (const auto& layer : flight_layers())
        if (layer.name == name)
            return layer.make(std::move(tuning));
    return {};
}

} // namespace starspeed::games::controls
