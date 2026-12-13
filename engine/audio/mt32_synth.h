#pragma once

#include "audio/audio_source.h"
#include "audio/midi_sink.h"
#include "audio/mt32_roms.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace starspeed::audio {

/// A Roland MT-32, emulated by libmt32emu from the player's ROMs.
///
/// As the OPL2 synthesiser does, it renders *ahead* to the simulation's time (`advance`), so each message lands on the
/// right sample whatever the audio device's buffer size is, and the audio thread (`render`) only drains what has been
/// produced. All members may be called from any thread.
class mt32_synth final : public audio_source, public midi_sink {
public:
    /// Switches on a synthesiser with the ROMs `roms`, rendering at `output_rate` Hz. Returns nullptr and says why in
    /// `error` if it cannot (which in a build without the synthesiser is always).
    static std::unique_ptr<mt32_synth> create(const mt32_rom_set& roms, int output_rate, std::string& error);
    ~mt32_synth() override;
    mt32_synth(const mt32_synth&) = delete;
    mt32_synth& operator=(const mt32_synth&) = delete;

    /// midi_sink: a byte of the MIDI stream, heard from the next sample generated.
    void write(std::uint8_t byte) override;
    /// midi_sink: renders forward by `time` into the buffer. Output beyond a quarter of a second is dropped, so a
    /// stalled consumer cannot build up latency.
    void advance(std::chrono::nanoseconds time) override;
    /// midi_sink: how loud it is heard, from 0 to 1, at once (what was rendered ahead too). 1 is the
    /// synthesiser's own level, which is exact: nothing is multiplied.
    void set_gain(double gain) override;
    /// midi_sink: drops what was rendered ahead and not yet heard.
    void flush() override;
    /// Whether it takes each message at the time it is given, rather than after the time a real
    /// MT-32's serial input takes to carry it (about a third of a millisecond a byte, one message
    /// after another). Off, as the original games' drivers want it, unless this is switched on
    /// (for music that is written in times of its own).
    void set_immediate_midi(bool on);

    /// audio_source: stereo from the buffer, silence when it runs dry.
    void render(std::span<std::int16_t> frames, int sample_rate) override;

    /// The synthesiser's memory at a system-exclusive address (three bytes of seven bits, as a message gives it).
    void read_memory(std::uint32_t address, std::span<std::uint8_t> out) const;
    /// What its display shows.
    std::string display() const;

    /// Starts counting, after each piece it renders, how many of its partials sound (they are what
    /// a real MT-32 runs out of: it has 32); `peak_partials` is the most seen since.
    void count_partials(bool on);
    /// The most partials that sounded at once since `count_partials` was switched on (0 if never,
    /// or in a build without the synthesiser).
    int peak_partials() const;

private:
    struct impl;
    explicit mt32_synth(std::unique_ptr<impl> i);
    std::unique_ptr<impl> i_;
};

} // namespace starspeed::audio
