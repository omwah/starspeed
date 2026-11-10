#pragma once

#include <cstdint>
#include <span>

namespace starspeed::audio {

/// Anything that produces sound: the OPL synthesiser, a sample player, a
/// mixer combining several. The platform layer pulls from one of these on
/// its audio thread, so `render` must not block or allocate.
class audio_source {
public:
    virtual ~audio_source() = default;

    /// Fills `frames` with interleaved signed 16-bit stereo samples
    /// (left, right, left, right, ...) at `sample_rate` Hz.
    /// `frames.size()` is always even.
    virtual void render(std::span<std::int16_t> frames, int sample_rate) = 0;
};

}  // namespace starspeed::audio
