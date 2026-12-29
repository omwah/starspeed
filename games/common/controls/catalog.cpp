#include "games/common/controls/catalog.h"

#include "core/words.h"
#include "games/common/controls/original_flight_controls.h"
#include "games/common/controls/quick_flight_controls.h"

#include <utility>

namespace starspeed::games::controls {

namespace {

flight_controls_factory original(std::shared_ptr<const flight_tuning>) {
    return make_original_flight_controls;
}

flight_controls_factory quick(std::shared_ptr<const flight_tuning> tuning) {
    return [tuning = std::move(tuning)] { return std::make_unique<quick_flight_controls>(tuning); };
}

} // namespace

std::span<const flight_layer> flight_layers() {
    static const flight_layer layers[] = {
        {"original", core::tr("catalog.original_games_keys_mouse_joystick"), original},
        {"quick", core::tr("catalog.same_keys_what_flown_turns"), quick},
    };
    return layers;
}

flight_controls_factory find_flight_layer(std::string_view name,
                                          std::shared_ptr<const flight_tuning> tuning) {
    for (const auto& layer : flight_layers())
        if (layer.name == name)
            return layer.make(std::move(tuning));
    return {};
}

void flight_layer_catalog::add(flight_layer_spec layer) {
    for (auto& there : layers_)
        if (there.name == layer.name) {
            there = std::move(layer);
            return;
        }
    layers_.push_back(std::move(layer));
}

flight_controls_factory
flight_layer_catalog::find(std::string_view name,
                           std::shared_ptr<const flight_tuning> tuning) const {
    for (const auto& layer : layers_)
        if (layer.name == name)
            return layer.make(std::move(tuning));
    return {};
}

const flight_layer_catalog& flight_layer_catalog::shipped() {
    static const flight_layer_catalog catalog = [] {
        flight_layer_catalog all;
        for (const auto& layer : flight_layers())
            all.add({std::string(layer.name), std::string(layer.summary), layer.make});
        return all;
    }();
    return catalog;
}

} // namespace starspeed::games::controls
