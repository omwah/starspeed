#pragma once
/// @file
/// Mixing recordings over the sound of a driver: one bus for music, one for effects.
#include "audio/audio_source.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

namespace starspeed::audio {

/// A recording in memory: 16-bit samples, the channels' samples one after another for each frame.
struct sample_clip {
    int rate = 0;     ///< frames a second
    int channels = 0; ///< 1 or 2 (beyond 2, the first two are heard)
    std::vector<std::int16_t> samples;

    /// How many frames it holds.
    std::size_t frames() const {
        return channels > 0 ? samples.size() / static_cast<std::size_t>(channels) : 0;
    }
};

/// What a recording is played with.
struct voice_settings {
    double volume = 1.0;        ///< 0 to 1
    bool loop = false;          ///< it starts again at `loop_start` when it ends
    std::size_t loop_start = 0; ///< the frame a loop starts again at
    int priority = 1;           ///< effects: see `mixer::play_effect`
};

/// Plays recordings over another source (the driver's synthesiser), mixing them into what that
/// source renders. With nothing playing, what is rendered is that source's sound unchanged.
///
/// Everything is deterministic: what is rendered depends only on what was asked for, never on time
/// or on the sizes of the pieces it is pulled in. Recordings are resampled to the output's rate by
/// straight lines between samples.
///
/// `render` may be called from the audio thread; the rest from the game's. A clip given to it must
/// be kept alive elsewhere too, so that the audio thread never frees one.
class mixer final : public audio_source {
public:
    /// How many recorded effects may sound at once.
    static constexpr int effect_voices = 8;

    /// Makes a mixer over `under` (null: silence beneath), which must outlive it.
    explicit mixer(audio_source* under = nullptr) : under_(under) {}

    /// Plays a tune, in place of the one playing.
    void play_music(std::shared_ptr<const sample_clip> clip, const voice_settings& how);
    /// Plays an effect on a free voice; with none free, in place of the oldest of the lowest
    /// priority, if that is lower than its own; otherwise it is not played. Returns whether it is.
    bool play_effect(std::shared_ptr<const sample_clip> clip, const voice_settings& how);
    /// Stops the tune.
    void stop_music();
    /// Lowers the tune to nothing over `seconds`, then stops it. While a fade is under way, another
    /// changes nothing.
    void fade_music(double seconds);
    /// Stops everything.
    void stop_all();
    /// The player's switches: a bus switched off is silent, and what it played is stopped.
    void set_enabled(bool music, bool effects);
    /// Whether a tune is playing.
    bool music_playing() const;
    /// How many effects are playing.
    int effects_playing() const;

    /// Renders the source beneath, then adds what is playing (audio thread).
    void render(std::span<std::int16_t> frames, int sample_rate) override;

private:
    struct voice {
        std::shared_ptr<const sample_clip> clip;
        voice_settings how;
        std::uint64_t position = 0;  ///< in clip frames, 32.32 fixed point
        std::uint64_t started = 0;   ///< the order voices began in
        std::int64_t fade_left = -1; ///< output frames until silent (-1: no fade)
        std::int64_t fade_length = 0;
        double fade_seconds = 0; ///< asked for, made into frames at the next render
        /// Whether it is playing.
        bool active() const { return clip != nullptr; }
    };

    /// Adds `v` into `frames`; false when it has ended.
    static bool mix(voice& v, std::span<std::int16_t> frames, int sample_rate);

    audio_source* under_;
    mutable std::mutex mutex_;
    voice music_;
    std::array<voice, effect_voices> effects_;
    std::uint64_t next_ = 0;
    bool music_on_ = true, effects_on_ = true;
};

} // namespace starspeed::audio
