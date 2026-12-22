#include "games/common/combat/fight_object.h"

#include <utility>

namespace starspeed::games::combat {

hit_boxes::hit_boxes(core::byte_view data, std::uint16_t base, std::uint16_t pointers)
    : data_(data.begin(), data.end()), base_(base), pointers_(pointers) {}

hit_boxes::hit_boxes(lists given) : listed_(std::move(given)) {}

std::int16_t hit_boxes::word(std::uint16_t address) const {
    const auto at = static_cast<std::size_t>(static_cast<std::uint16_t>(address - base_));
    if (address < base_ || at + 1 >= data_.size())
        return static_cast<std::int16_t>(-0x8000); // off the end: stop
    return static_cast<std::int16_t>(data_[at] | data_[at + 1] << 8);
}

std::vector<hit_box> hit_boxes::boxes_for(std::uint16_t model, int species) const {
    if (listed_) {
        const auto object = static_cast<std::size_t>(model & 0x7F);
        const unsigned file = static_cast<std::int16_t>(model) >> 8;
        const auto* from = &listed_->player;
        if (file != 0) {
            if (species < 0 || static_cast<std::size_t>(species) >= listed_->species.size())
                return {};
            from = &listed_->species[static_cast<std::size_t>(species)];
        }
        return object < from->size() ? (*from)[object] : std::vector<hit_box>{};
    }
    const unsigned file = static_cast<std::int16_t>(model) >> 8;
    const std::uint16_t table =
        file == 0 ? static_cast<std::uint16_t>(word(pointers_))
                  : static_cast<std::uint16_t>(
                        word(static_cast<std::uint16_t>(pointers_ + 4 + 2 * species)));
    std::uint16_t at =
        static_cast<std::uint16_t>(word(static_cast<std::uint16_t>(table + (model & 0x7F) * 2)));
    std::vector<hit_box> out;
    while (word(at) != -0x8000 && out.size() < 64) {
        hit_box b;
        b.x = word(at), b.y = word(static_cast<std::uint16_t>(at + 2)),
        b.z = word(static_cast<std::uint16_t>(at + 4));
        b.dx = word(static_cast<std::uint16_t>(at + 6)),
        b.dy = word(static_cast<std::uint16_t>(at + 8)),
        b.dz = word(static_cast<std::uint16_t>(at + 10));
        out.push_back(b);
        at = static_cast<std::uint16_t>(at + 12);
    }
    return out;
}

} // namespace starspeed::games::combat
