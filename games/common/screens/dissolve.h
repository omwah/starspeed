#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace starspeed::games::screens {

/// The dissolve the original's pictures come in by: a 16-bit shift register visits the screen's
/// pixels in a fixed scattered order (skipping values past the end of the screen), and a fixed
/// number of them is copied from the new picture with each frame.
///
/// A picture of another size is dissolved the same way by a maximal-length shift register as
/// wide as its pixel count needs, skipping values past its end, with as many pixels a frame as
/// make it take the same number of frames: it visits every pixel once. The original's size keeps
/// the original's register and count exactly.
class dissolve {
public:
    /// The pixels of the 320 x 200 screen.
    static constexpr int pixel_count = 0xFA00;
    /// How many pixels the display's refresh puts in with each 70 Hz frame.
    static constexpr int per_frame = 0x1C9;
    /// The frames the original's dissolve takes.
    static constexpr int frames = (pixel_count + per_frame - 1) / per_frame;

    /// The original's: over the 320 x 200 screen.
    dissolve() : dissolve(pixel_count) {}
    /// Over a picture of `pixels` pixels (at least 1).
    explicit dissolve(int pixels) : pixels_(pixels < 1 ? 1 : pixels) {
        if (pixels_ == pixel_count) {
            taps_ = 0xB400;
            per_frame_ = per_frame;
            return;
        }
        int bits = 2;
        while (bits < 32 && (std::uint64_t{1} << bits) - 1 < static_cast<std::uint64_t>(pixels_))
            ++bits;
        taps_ = maximal_taps[static_cast<std::size_t>(bits)];
        per_frame_ = (pixels_ + frames - 1) / frames;
    }

    /// Starts again from the first pixel.
    void begin() {
        lfsr_ = 1;
        placed_ = 0;
    }

    /// The pixels it dissolves over.
    int pixels() const { return pixels_; }
    /// How many pixels a frame takes in.
    int pixels_per_frame() const { return per_frame_; }

    /// The next pixel in the order (row-major, from 0), or -1 once every one has come.
    long long next() {
        if (placed_ >= pixels_)
            return -1;
        ++placed_;
        do {
            const bool carry = lfsr_ & 1;
            lfsr_ >>= 1;
            if (carry)
                lfsr_ ^= taps_;
        } while (lfsr_ > static_cast<std::uint32_t>(pixels_));
        return static_cast<long long>(lfsr_) - 1;
    }

    /// Copies the next `count` pixels of `target` into `shown` (both of the whole picture).
    template <class Pixels>
    void step(Pixels& shown, const Pixels& target, int count = per_frame) {
        for (int n = 0; n < count && placed_ < pixels_; ++n) {
            const auto at = static_cast<std::size_t>(next());
            shown[at] = target[at];
        }
    }

    /// Tells the next `count` pixels to `take(at)`; by default a frame's: the original's count at
    /// its size, else the next frame's share of the picture, so that it ends with frame `frames`.
    template <class Take> void step_with(Take&& take, int count = 0) {
        if (count <= 0) {
            if (pixels_ == pixel_count) {
                count = per_frame;
            } else {
                const auto through = [&](long long frame) {
                    return static_cast<int>(
                        std::min<long long>(pixels_, (frame * pixels_ + frames - 1) / frames));
                };
                const long long frame = (static_cast<long long>(placed_) * frames) / pixels_ + 1;
                count = std::max(1, through(frame) - placed_);
            }
        }
        for (int n = 0; n < count && placed_ < pixels_; ++n)
            take(static_cast<std::size_t>(next()));
    }

    bool done() const { return placed_ >= pixels_; }

private:
    /// For each width of register, the taps of a maximal-length one (a Galois register shifting
    /// right: it runs through every value from 1 to 2^bits - 1 once).
    static constexpr std::array<std::uint32_t, 33> maximal_taps = {
        0,         0,          0x3,        0x6,        0xC,        0x14,      0x30,
        0x60,      0xB8,       0x110,      0x240,      0x500,      0x829,     0x100D,
        0x2015,    0x6000,     0xD008,     0x12000,    0x20400,    0x40023,   0x90000,
        0x140000,  0x300000,   0x420000,   0xE10000,   0x1200000,  0x2000023, 0x4000013,
        0x9000000, 0x14000000, 0x20000029, 0x48000000, 0x80200003,
    };

    int pixels_;
    std::uint32_t taps_ = 0xB400;
    int per_frame_ = per_frame;
    std::uint32_t lfsr_ = 1;
    int placed_ = 0;
};

} // namespace starspeed::games::screens
