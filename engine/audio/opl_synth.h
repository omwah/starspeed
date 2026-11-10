#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

#include "audio/audio_source.h"

namespace starspeed::audio {

/// A Yamaha YM3812 (OPL2), the sound chip on AdLib cards, emulated with ymfm.
///
/// The game's sound driver programs the chip through register writes made at
/// simulation time. The synth renders audio *ahead* to the same moment
/// (`advance`), so every write lands on the right sample whatever the audio
/// device's buffer size is, and the audio thread (`render`) only drains what
/// has been produced. All members may be called from any thread.
class opl_synth final : public audio_source {
public:
    /// The AdLib crystal and the chip's divider give its native sample rate.
    static constexpr std::uint32_t clock_hz = 3'579'545;
    static constexpr std::uint32_t clock_divider = 72;

    opl_synth();
    ~opl_synth() override;
    opl_synth(const opl_synth&) = delete;
    opl_synth& operator=(const opl_synth&) = delete;

    /// The chip's own sample rate (about 49716 Hz).
    std::uint32_t native_rate() const;

    /// Resets the chip: all channels off, registers cleared, buffer emptied.
    void reset();

    /// Writes a register. The change is heard from the next sample generated.
    void write(std::uint8_t reg, std::uint8_t value);

    /// Generates `out.size()` native-rate mono samples straight from the chip.
    /// For tools and tests; the buffered path below is for playback.
    void generate(std::span<std::int16_t> out);

    /// Renders the chip forward by `elapsed` of simulation time into the buffer.
    /// Time is tracked exactly (in native samples), so no drift accumulates.
    /// Output beyond `max_buffered` is dropped, so a stalled consumer or a
    /// fast-forwarded simulation cannot build up latency.
    void advance(std::chrono::nanoseconds elapsed,
                 std::chrono::milliseconds max_buffered = std::chrono::milliseconds(250));

    /// Number of native samples waiting in the buffer.
    std::size_t buffered() const;

    /// audio_source: fills interleaved stereo at `sample_rate` from the buffer
    /// (linear interpolation). Silence when the buffer runs dry.
    void render(std::span<std::int16_t> frames, int sample_rate) override;

private:
    struct chip;
    std::unique_ptr<chip> chip_;
    mutable std::mutex mutex_;
    std::vector<std::int16_t> buffer_;  // pending native samples
    std::size_t read_pos_ = 0;
    double phase_ = 0;                  // fractional position between buffer samples
    std::int64_t carry_ns_samples_ = 0; // sub-sample remainder of `advance`, in ns * clock units
};

/// An overridable sound driver: what the game calls to start tunes and sound
/// effects. The default does nothing; a driver for the original's AdLib
/// sequences, or one that plays samples, is registered over it.
class sound_driver {
public:
    virtual ~sound_driver() = default;
    /// Starts tune or effect `effect` (with a driver-specific argument).
    virtual void play(int effect, int argument = 0) = 0;
    /// Stops everything.
    virtual void stop() = 0;
    /// Called once per simulation tick; sequencers step here.
    virtual void tick() = 0;
};

/// The default driver: silence.
class silent_driver final : public sound_driver {
public:
    void play(int, int) override {}
    void stop() override {}
    void tick() override {}
};

}  // namespace starspeed::audio
