#include "formats/modern/audio_read.h"

#include <dr_flac.h>
#include <dr_mp3.h>
#include <dr_wav.h>

#define STB_VORBIS_HEADER_ONLY
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include <cstring>
#include <limits>
#include <stb_vorbis.c>
#include <string>

namespace starspeed::formats {

namespace {

constexpr std::uint64_t most_frames = 600ull * 48000ull;

/// Takes the samples of a decoder that gave them in a buffer of its own.
template <class Sample>
core::result<audio_clip> take(Sample* data, std::uint64_t frames, unsigned channels, unsigned rate,
                              void (*release)(void*), const char* what) {
    if (!data)
        return core::fail(core::errc::bad_format, std::string("bad ") + what + " file");
    audio_clip clip;
    const bool fits =
        channels >= 1 && channels <= 8 && rate > 0 && frames > 0 && frames <= most_frames;
    if (fits) {
        clip.rate = static_cast<int>(rate);
        clip.channels = static_cast<int>(channels);
        clip.samples.assign(data, data + frames * channels);
    }
    release(data);
    if (!fits)
        return core::fail(core::errc::bad_format,
                          std::string("a ") + what +
                              " file of a size or kind the game does not read");
    return clip;
}

bool starts_with(std::span<const std::uint8_t> file, const char* tag, std::size_t at = 0) {
    const std::size_t n = std::strlen(tag);
    return file.size() >= at + n && std::memcmp(file.data() + at, tag, n) == 0;
}

} // namespace

core::result<audio_clip> decode_audio(std::span<const std::uint8_t> file) {
    if (file.size() > 256u * 1024u * 1024u)
        return core::fail(core::errc::bad_format, "an audio file of a size the game does not read");
    if (starts_with(file, "RIFF") && starts_with(file, "WAVE", 8)) {
        unsigned channels = 0, rate = 0;
        drwav_uint64 frames = 0;
        auto* data = drwav_open_memory_and_read_pcm_frames_s16(file.data(), file.size(), &channels,
                                                               &rate, &frames, nullptr);
        return take(data, frames, channels, rate, [](void* p) { drwav_free(p, nullptr); }, "WAV");
    }
    if (starts_with(file, "OggS")) {
        int channels = 0, rate = 0;
        short* data = nullptr;
        if (file.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
            return core::fail(core::errc::bad_format,
                              "an audio file of a size the game does not read");
        const int frames = stb_vorbis_decode_memory(file.data(), static_cast<int>(file.size()),
                                                    &channels, &rate, &data);
        return take(
            data, frames > 0 ? static_cast<std::uint64_t>(frames) : 0,
            static_cast<unsigned>(channels), static_cast<unsigned>(rate),
            [](void* p) { std::free(p); }, "Ogg");
    }
    if (starts_with(file, "fLaC")) {
        unsigned channels = 0, rate = 0;
        drflac_uint64 frames = 0;
        auto* data = drflac_open_memory_and_read_pcm_frames_s16(file.data(), file.size(), &channels,
                                                                &rate, &frames, nullptr);
        return take(data, frames, channels, rate, [](void* p) { drflac_free(p, nullptr); }, "FLAC");
    }
    // An MP3 file starts with a tag or a frame's sync bits.
    if (starts_with(file, "ID3") ||
        (file.size() > 2 && file[0] == 0xFF && (file[1] & 0xE0) == 0xE0)) {
        drmp3_config config{};
        drmp3_uint64 frames = 0;
        auto* data = drmp3_open_memory_and_read_pcm_frames_s16(file.data(), file.size(), &config,
                                                               &frames, nullptr);
        return take(
            data, frames, config.channels, config.sampleRate,
            [](void* p) { drmp3_free(p, nullptr); }, "MP3");
    }
    return core::fail(core::errc::bad_format, "not a WAV, Ogg, FLAC or MP3 file");
}

} // namespace starspeed::formats
