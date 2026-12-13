#pragma once

#include <chrono>
#include <cstdint>

namespace starspeed::audio {

/// Where a driver for a MIDI synthesiser sends its bytes: a stream as it would go down the cable,
/// running status and system-exclusive messages included.
class midi_sink {
public:
    virtual ~midi_sink() = default;
    virtual void write(std::uint8_t byte) = 0;
    /// Time passes: what is written next belongs this much later.
    virtual void advance(std::chrono::nanoseconds time) { (void)time; }
    /// How loud what it renders is, from 0 to 1 (1 unless a cue's tune asks otherwise); heard at
    /// once, also in what was rendered ahead. A sink that cannot be turned down ignores it.
    virtual void set_gain(double gain) { (void)gain; }
    /// Drops what was rendered ahead and not yet heard (a tune that is cut off).
    virtual void flush() {}
};

} // namespace starspeed::audio
