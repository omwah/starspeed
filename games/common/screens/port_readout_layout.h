#pragma once
// Where a layout puts the readout that guides the pilot into a docking port.

#include <cstdint>

namespace starspeed::games::screens {

/// The readout's rows of text and its three lamps (position, angle, speed). `x` is the column the
/// rows are centred on and `y` the first row's top, in the layout's space; the colours are palette
/// entries. A lit lamp is a filled square of `lit`, an unlit one an empty square of `colour`.
struct port_readout_place {
    int x = 0, y = 0;
    int line = 12; ///< from one row's top to the next
    std::uint8_t colour = 15, lit = 10;
    int shadow = -1; ///< drawn a unit down and right of everything (-1: none)
    friend constexpr bool operator==(const port_readout_place&,
                                     const port_readout_place&) = default;
};

} // namespace starspeed::games::screens
