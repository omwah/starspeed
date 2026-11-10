#include "core/rng.h"

namespace starspeed::core {

std::uint16_t rng::below(std::int16_t n) {
    // Signed 16x16 -> 32 multiply, then an arithmetic shift, as the CPU did.
    const std::int32_t product = static_cast<std::int32_t>(static_cast<std::int16_t>(next15())) * n;
    return static_cast<std::uint16_t>(product >> 15);
}

std::uint16_t msc_lcg::next15() {
    state_ = state_ * 214013u + 2531011u;
    return static_cast<std::uint16_t>((state_ >> 16) & 0x7FFF);
}

}  // namespace starspeed::core
