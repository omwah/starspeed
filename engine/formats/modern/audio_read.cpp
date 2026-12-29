#include "formats/modern/audio_read.h"

#include "core/words.h"

#include <dr_flac.h>
#include <dr_mp3.h>
#include <dr_wav.h>

#define STB_VORBIS_HEADER_ONLY
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <mutex>
#include <stb_vorbis.c>
#include <string>
#include <vector>

namespace starspeed::formats {

namespace {

constexpr std::uint64_t most_frames = 600ull * 48000ull;
constexpr std::size_t chunk_frames = 4096;

core::error refused(const char* what) {
    return core::error{core::errc::bad_format,
                       core::tr("audio_read.file_size_kind_game_does", {what})};
}

bool starts_with(std::span<const std::uint8_t> file, const char* tag, std::size_t at = 0) {
    const std::size_t n = std::strlen(tag);
    return file.size() >= at + n && std::memcmp(file.data() + at, tag, n) == 0;
}

/// Held as a decoder is opened: the Ogg one fills a table and the FLAC one asks what the processor
/// can do as they open, for the whole program, and files may be decoded on several threads. (What
/// is read after that is each decoder's own, or never written again.)
std::mutex& opening() {
    static std::mutex one;
    return one;
}

/// Reads a decoder's frames a chunk at a time, so that no more than `most_frames` are ever held:
/// `read(buffer, n)` gives how many frames it put in the buffer (0 at the end).
template <class Read>
core::result<audio_clip> collect(int channels, int rate, const char* what, Read read) {
    if (channels < 1 || channels > 8 || rate < 1000 || rate > 400000)
        return std::unexpected(refused(what));
    audio_clip clip;
    clip.rate = rate;
    clip.channels = channels;
    std::vector<std::int16_t> buffer(chunk_frames * static_cast<std::size_t>(channels));
    for (;;) {
        const std::uint64_t got = read(buffer.data(), chunk_frames);
        if (got == 0)
            break;
        if (clip.frames() + got > most_frames)
            return std::unexpected(refused(what));
        clip.samples.insert(clip.samples.end(), buffer.begin(),
                            buffer.begin() + static_cast<std::ptrdiff_t>(got) * channels);
    }
    if (clip.samples.empty())
        return core::fail(core::errc::bad_format, core::tr("audio_read.bad_file", {what}));
    return clip;
}

} // namespace

core::result<audio_clip> decode_audio(std::span<const std::uint8_t> file) {
    if (file.size() > 256u * 1024u * 1024u ||
        file.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        return core::fail(core::errc::bad_format, core::tr("audio_read.audio_file_size_game_does"));
    if (starts_with(file, "RIFF") && starts_with(file, "WAVE", 8)) {
        drwav wav;
        if (!drwav_init_memory(&wav, file.data(), file.size(), nullptr))
            return core::fail(core::errc::bad_format, core::tr("audio_read.bad_wav_file"));
        if (wav.totalPCMFrameCount > most_frames) {
            drwav_uninit(&wav);
            return std::unexpected(refused("WAV"));
        }
        auto clip = collect(static_cast<int>(wav.channels), static_cast<int>(wav.sampleRate), "WAV",
                            [&](std::int16_t* out, std::size_t n) {
                                return drwav_read_pcm_frames_s16(&wav, n, out);
                            });
        drwav_uninit(&wav);
        return clip;
    }
    if (starts_with(file, "OggS")) {
        int error = 0;
        stb_vorbis* const ogg = [&] {
            const std::lock_guard lock(opening());
            return stb_vorbis_open_memory(file.data(), static_cast<int>(file.size()), &error,
                                          nullptr);
        }();
        if (!ogg)
            return core::fail(core::errc::bad_format, core::tr("audio_read.bad_ogg_file"));
        const stb_vorbis_info info = stb_vorbis_get_info(ogg);
        auto clip =
            collect(info.channels, static_cast<int>(info.sample_rate), "Ogg",
                    [&](std::int16_t* out, std::size_t n) {
                        return static_cast<std::uint64_t>(std::max(
                            0, stb_vorbis_get_samples_short_interleaved(
                                   ogg, info.channels, out, static_cast<int>(n) * info.channels)));
                    });
        stb_vorbis_close(ogg);
        return clip;
    }
    if (starts_with(file, "fLaC")) {
        drflac* const flac = [&] {
            const std::lock_guard lock(opening());
            return drflac_open_memory(file.data(), file.size(), nullptr);
        }();
        if (!flac)
            return core::fail(core::errc::bad_format, core::tr("audio_read.bad_flac_file"));
        core::result<audio_clip> clip = std::unexpected(refused("FLAC"));
        if (flac->totalPCMFrameCount <= most_frames)
            clip = collect(static_cast<int>(flac->channels), static_cast<int>(flac->sampleRate),
                           "FLAC", [&](std::int16_t* out, std::size_t n) {
                               return drflac_read_pcm_frames_s16(flac, n, out);
                           });
        drflac_close(flac);
        return clip;
    }
    // An MP3 file starts with a tag or a frame's sync bits.
    if (starts_with(file, "ID3") ||
        (file.size() > 2 && file[0] == 0xFF && (file[1] & 0xE0) == 0xE0)) {
        drmp3 mp3;
        if (!drmp3_init_memory(&mp3, file.data(), file.size(), nullptr))
            return core::fail(core::errc::bad_format, core::tr("audio_read.bad_mp3_file"));
        auto clip = collect(static_cast<int>(mp3.channels), static_cast<int>(mp3.sampleRate), "MP3",
                            [&](std::int16_t* out, std::size_t n) {
                                return drmp3_read_pcm_frames_s16(&mp3, n, out);
                            });
        drmp3_uninit(&mp3);
        return clip;
    }
    return core::fail(core::errc::bad_format, core::tr("audio_read.not_wav_ogg_flac_mp3"));
}

} // namespace starspeed::formats
