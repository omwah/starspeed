#include "games/common/flight/palette_cycle.h"

namespace starspeed::games::flight {

void palette_cycle::step() {
    const colour dropped = entries_[1];
    entries_[0] = shades_[static_cast<std::size_t>(next_)];
    entries_[1] = entries_[2];
    entries_[2] = entries_[3];
    entries_[3] = entries_[4];
    entries_[4] = dropped;
    next_ = (next_ + 1) % loop;
}

} // namespace starspeed::games::flight
