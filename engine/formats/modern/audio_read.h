#pragma once
// Reading a recording: a WAV, Ogg Vorbis, FLAC or MP3 file.

#include "core/bytes.h"
#include "core/error.h"

#include <cstdint>
#include <span>
#include <vector>

namespace starspeed::formats {

/// A recording as 16-bit samples, the channels' samples one after another for each frame.
struct audio_clip {
    int rate = 0;     ///< frames a second
    int channels = 0; ///< 1 or 2 (or more, as the file has)
    std::vector<std::int16_t> samples;

    /// How many frames the clip holds.
    std::size_t frames() const {
        return channels > 0 ? samples.size() / static_cast<std::size_t>(channels) : 0;
    }
};

/// Decodes a recording; which kind it is the file's own bytes say. A file of none of them, or one
/// cut short, or of more than ten minutes at 48000 frames a second, is refused. May be called on
/// several threads at once.
core::result<audio_clip> decode_audio(std::span<const std::uint8_t> file);

} // namespace starspeed::formats
