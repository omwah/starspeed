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

    /// How bright place `place` of the line is now, in per cent of the brightest shade: what an
    /// overlay in full colour is drawn by in place of the entry. Where the shades are all as
    /// bright as one another (a game that gives none) a pulse runs down the line of itself.
    int level(int place) const;

private:
    std::array<colour, length> entries_{};
    std::array<colour, loop> shades_{};
    int next_ = 0;
};

} // namespace starspeed::games::flight

namespace starspeed::games::flight {

/// The cockpit's blinking lights: four palette entries that change colour every tick of the game's
/// clock. Entry 13 flashes between light red, red and yellow at random (the alarm and "hit"
/// colour); entries 16, 17 and 18 step through short tables (a blue and white pulse, an amber
/// sweep, a blue sweep), each at its own pace.
class palette_blink {
public:
    using colour = std::array<std::uint8_t, 3>; ///< 6-bit red, green, blue
    static constexpr int flash_entry = 13, pulse_entry = 16, amber_entry = 17, blue_entry = 18;
    struct tables {
        std::array<colour, 4> pulse{};  ///< entry 16, one step every tick
        std::array<colour, 16> amber{}; ///< entry 17, a step every second tick
        std::array<colour, 16> blue{};  ///< entry 18, a step every fourth tick
    };

    palette_blink() = default;
    explicit palette_blink(const tables& t) : tables_(t) {}

    /// The palette entries the four lights blink: the flash, the pulse, the amber sweep and the
    /// blue sweep, in that order (the constants above unless a game's cockpit says otherwise).
    using entry_set = std::array<int, 4>;
    const entry_set& entries() const { return entries_; }
    void set_entries(const entry_set& entries) { entries_ = entries; }

    /// One tick of the game's clock.
    void step();

    /// The colour an entry has now (6-bit), and whether it has been set yet.
    bool has(int entry) const;
    colour at(int entry) const;

    /// How bright light `light` is now (0 to 3, in the order of `entries`), in per cent of full:
    /// what an overlay in full colour is drawn by. A light whose table is all black (a game that
    /// gives none) comes and goes of itself, at the pace its table would have.
    int level(int light) const;

    /// Shakes the screen for `ticks` ticks of the clock: each tick the picture is moved left by
    /// 0 to 3 steps of four pixels, picked by the same generator that flashes colour 13.
    void shake(int ticks) { shaking_ = static_cast<std::uint8_t>(ticks); }
    /// How far the picture is moved left now, in pixels (0, 4, 8 or 12).
    int scroll() const { return scroll_ * 4; }

private:
    int slot(int entry) const;
    entry_set entries_{flash_entry, pulse_entry, amber_entry, blue_entry};
    tables tables_{};
    std::uint16_t seed_ = 1234; ///< the flash's generator
    std::uint16_t count_ = 0;   ///< three steps of this per tick
    std::array<colour, 4> now_{};
    std::array<bool, 4> set_{};
    std::uint8_t shaking_ = 0; ///< ticks of shaking left
    std::uint8_t scroll_ = 0;  ///< the shift now, in steps of four pixels
};

} // namespace starspeed::games::flight
