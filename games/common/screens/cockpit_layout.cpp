#include "games/common/screens/cockpit_layout.h"

#include <cstddef>
#include <cstdint>

namespace starspeed::games::screens {

flight::radar::tables with_layout_ranges(const cockpit_layout& layout,
                                         flight::radar::tables tables) {
    if (layout.radar_ranges)
        for (std::size_t i = 0; i < tables.range.size(); ++i)
            tables.range[i] = static_cast<std::int16_t>((*layout.radar_ranges)[i]);
    return tables;
}

const cockpit_layout& original_cockpit_layout() {
    // (The record's own values are the original games'.)
    static const cockpit_layout original{};
    return original;
}

} // namespace starspeed::games::screens
