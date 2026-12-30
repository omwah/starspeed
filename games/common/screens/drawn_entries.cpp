#include "games/common/screens/drawn_entries.h"

#include "games/common/ui/colour_places.h"

namespace starspeed::games::screens {

std::bitset<256> entries_drawn(const formats::pan_file& pan) {
    std::bitset<256> used;
    if (pan.background)
        used |= ui::entries_used(*pan.background);
    for (const auto& sprite : pan.sprites)
        used |= ui::entries_used(sprite);
    return used;
}

std::bitset<256> entries_drawn(const animation::sprite_sheet& sheet) {
    std::bitset<256> used;
    for (const auto& frame : sheet.frames)
        used |= ui::entries_used(frame.picture);
    for (const auto& layer : sheet.layers)
        if (layer.sheet)
            used |= entries_drawn(*layer.sheet);
    return used;
}

} // namespace starspeed::games::screens
