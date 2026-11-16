#pragma once

#include <cstddef>
#include <cstdint>

namespace starspeed::games::screens {

/// The dissolve the original's pictures come in by: a 16-bit shift register visits the screen's
/// pixels in a fixed scattered order (skipping values past the end of the screen), and a fixed
/// number of them is copied from the new picture with each frame.
class dissolve {
public:
    /// The pixels of the 320 x 200 screen.
    static constexpr int pixel_count = 0xFA00;
    /// How many pixels the display's refresh puts in with each 70 Hz frame.
    static constexpr int per_frame = 0x1C9;

    /// Starts again from the first pixel.
    void begin() {
        lfsr_ = 1;
        placed_ = 0;
    }

    /// Copies the next `count` pixels of `target` into `shown` (both of the whole screen).
    template <class Pixels>
    void step(Pixels& shown, const Pixels& target, int count = per_frame) {
        for (int n = 0; n < count && placed_ < pixel_count; ++n, ++placed_) {
            do {
                const bool carry = lfsr_ & 1;
                lfsr_ >>= 1;
                if (carry)
                    lfsr_ ^= 0xB400;
            } while (lfsr_ > pixel_count);
            const auto at = static_cast<std::size_t>(lfsr_ - 1);
            shown[at] = target[at];
        }
    }

    bool done() const { return placed_ >= pixel_count; }

private:
    std::uint16_t lfsr_ = 1;
    int placed_ = 0;
};

} // namespace starspeed::games::screens
