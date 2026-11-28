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
};

} // namespace starspeed::audio
