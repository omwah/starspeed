#pragma once

#include "games/common/controls/flight_controls.h"

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::controls {

/// A control layer that can be chosen by name.
struct flight_layer {
    std::string_view name, summary;
    flight_controls_factory (*make)(std::shared_ptr<const flight_tuning> tuning);
};

/// A layer as a module registers it: its names are kept.
struct flight_layer_spec {
    std::string name;    ///< what `[controls] flight` and `--flight-controls` choose it by
    std::string summary; ///< one line about it
    /// Makes the layer's controls, which read `tuning` as they go (null: the usual values).
    std::function<flight_controls_factory(std::shared_ptr<const flight_tuning>)> make;
};

/// The layers a run can choose from, in the order they were registered; the first is the one used when none is
/// chosen.
class flight_layer_catalog {
public:
    /// Adds a layer; one of the same name is replaced where it stands.
    void add(flight_layer_spec layer);
    std::span<const flight_layer_spec> layers() const { return layers_; }
    /// The factory of the layer `name`, or an empty one if there is no such layer.
    flight_controls_factory find(std::string_view name, std::shared_ptr<const flight_tuning> tuning = {}) const;
    /// The program's own layers, for what runs without modules.
    static const flight_layer_catalog& shipped();

private:
    std::vector<flight_layer_spec> layers_;
};

/// The program's own layers.
std::span<const flight_layer> flight_layers();
/// The factory of the layer `name`, or an empty one if there is no such layer. A layer with something to set reads
/// `tuning` as it goes (null: the usual values).
flight_controls_factory find_flight_layer(std::string_view name, std::shared_ptr<const flight_tuning> tuning = {});

} // namespace starspeed::games::controls
