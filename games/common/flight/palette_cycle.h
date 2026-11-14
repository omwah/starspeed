#pragma once

#include <array>
#include <cstdint>

namespace starspeed::games::flight {

/// The glow that runs along the cockpit's red lights: five palette entries whose colours move one
/// place along each game frame, the first taking a new shade from a short loop of six, so a pulse
/// seems to travel down the line.
class palette_cycle {
public:
    static constexpr int length = 5, loop = 6;
    using colour = std::array<std::uint8_t, 3>;

    /// The five entries as they are at the start, and the six shades the first one takes in turn.
    palette_cycle() = default;
    palette_cycle(const std::array<colour, length>& start, const std::array<colour, loop>& shades)
        : entries_(start), shades_(shades) {}

    /// One game frame: the first entry gets the next shade, the second drops to the end of the
    /// line, and the rest each move up one.
    void step();

    const std::array<colour, length>& entries() const { return entries_; }

private:
    std::array<colour, length> entries_{};
    std::array<colour, loop> shades_{};
    int next_ = 0;
};

} // namespace starspeed::games::flight
