#include "games/common/flight/palette_cycle.h"

#include <algorithm>
#include <cstdlib>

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

int palette_cycle::level(int place) const {
    const auto brightest = [](const colour& c) { return int{std::ranges::max(c)}; };
    int most = 0, least = 255;
    for (const auto& shade : shades_)
        most = std::max(most, brightest(shade)), least = std::min(least, brightest(shade));
    const int held = std::clamp(place, 0, length - 1);
    if (most > least)
        return std::min(100, brightest(entries_[static_cast<std::size_t>(held)]) * 100 / most);
    // (The pulse is at one place a frame, and is dimmer the farther from it.)
    const int away = std::abs(next_ - held), round = std::min(away, loop - away);
    return std::max(0, 100 - 40 * round);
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

int palette_blink::level(int light) const {
    if (light < 0 || light >= static_cast<int>(now_.size()) ||
        !set_[static_cast<std::size_t>(light)])
        return 0;
    const auto black = [](const colour& c) { return std::ranges::max(c) == 0; };
    const bool given = light == 0 || (light == 1 && !std::ranges::all_of(tables_.pulse, black)) ||
                       (light == 2 && !std::ranges::all_of(tables_.amber, black)) ||
                       (light == 3 && !std::ranges::all_of(tables_.blue, black));
    if (given) {
        const int full = 63; // (6 bits)
        return std::min(100, std::ranges::max(now_[static_cast<std::size_t>(light)]) * 100 / full);
    }
    // Up and down again: the pulse in four ticks, the sweeps in their sixteen steps.
    const int tick = count_ / 3;
    const int steps = light == 1 ? 4 : 16, step = (light == 3 ? tick * 3 / 4 : tick) % steps;
    return 100 - std::abs(2 * step - steps) * 100 / steps;
}

} // namespace starspeed::games::flight
