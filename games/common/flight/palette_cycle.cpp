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

namespace starspeed::games::flight {

namespace {
// The flash picks one of four EGA colours: light red, red, light red and yellow.
constexpr palette_blink::colour flash_colours[4] = {
    {63, 21, 21}, {42, 0, 0}, {63, 21, 21}, {63, 63, 21}};
} // namespace

int palette_blink::slot(int entry) const {
    for (std::size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i] == entry)
            return static_cast<int>(i);
    return -1;
}

void palette_blink::step() {
    seed_ = static_cast<std::uint16_t>(seed_ * 5 + 1);
    now_[0] = flash_colours[seed_ & 3];
    set_[0] = true;
    if (shaking_ != 0) {
        scroll_ = static_cast<std::uint8_t>((seed_ >> 8) & 3);
        if (--shaking_ == 0)
            scroll_ = 0;
    }
    // Three steps of the counter a tick: the blue sweep on every fourth, the amber on every
    // odd one, the pulse on each.
    std::uint16_t c = count_++;
    if ((c & 3) == 0) {
        now_[3] = tables_.blue[(c >> 2) & 0xF];
        set_[3] = true;
    }
    c = count_++;
    if (c & 1) {
        now_[2] = tables_.amber[(c >> 1) & 0xF];
        set_[2] = true;
    }
    c = count_++;
    now_[1] = tables_.pulse[c & 3];
    set_[1] = true;
}

bool palette_blink::has(int entry) const {
    const int i = slot(entry);
    return i >= 0 && set_[static_cast<std::size_t>(i)];
}

palette_blink::colour palette_blink::at(int entry) const {
    const int i = slot(entry);
    return i < 0 ? colour{} : now_[static_cast<std::size_t>(i)];
}

} // namespace starspeed::games::flight
