#pragma once

// The two file formats of Ad Lib's Visual Composer: instrument banks (.BNK) and songs (.ROL).

#include "core/bytes.h"
#include "core/error.h"

#include <array>
#include <string>
#include <vector>

namespace starspeed::formats {

/// One operator of a bank's instrument.
struct bank_operator {
    /// The thirteen bytes in the file's order.
    static constexpr std::array<const char*, 13> names{"key_scale_level",
                                                       "multiplier",
                                                       "feedback",
                                                       "attack",
                                                       "sustain",
                                                       "sustaining",
                                                       "decay",
                                                       "release",
                                                       "level",
                                                       "tremolo",
                                                       "vibrato",
                                                       "key_scale_rate",
                                                       "frequency_modulation"};
    std::array<std::uint8_t, 13> values{};
    std::uint8_t waveform = 0;
};

struct bank_instrument {
    std::string name;
    std::uint16_t index = 0; ///< which data record it is
    bool used = false;
    std::uint8_t percussive = 0;
    std::uint8_t voice = 0; ///< the percussion voice
    bank_operator modulator, carrier;
};

/// An instrument bank.
///
///   version: 2 bytes, "ADLIB-", used:u16, count:u16, names:u32, data:u32, 8 bytes
///   names: count records of 12 bytes: index:u16, used:u8, name[9]
///   data: records of 30 bytes: percussive:u8, voice:u8, modulator[13], carrier[13],
///         modulator waveform:u8, carrier waveform:u8
struct instrument_bank {
    std::uint8_t major = 0, minor = 0;
    std::vector<bank_instrument> instruments; ///< in the order of the name records
};

core::result<instrument_bank> parse_instrument_bank(core::byte_view file);

struct song_note {
    std::uint16_t note = 0; ///< 0 is a rest
    std::uint16_t ticks = 0;
};

/// A change at a tick: of the tempo, a voice's volume or its pitch (a multiplier).
struct song_change {
    std::uint16_t tick = 0;
    float value = 0;
};

struct song_instrument {
    std::uint16_t tick = 0;
    std::string name; ///< an instrument of a bank
};

struct song_voice {
    std::vector<song_note> notes;
    std::vector<song_instrument> instruments;
    std::vector<song_change> volumes;
    std::vector<song_change> pitches;
};

/// A song, version 0.4: a header of 182 bytes, the tempo track, then for each of the eleven voices
/// its notes, instruments, volumes and pitches, each under a 15-byte track name.
struct song {
    std::uint16_t ticks_per_beat = 0;
    std::uint16_t beats_per_measure = 0;
    std::uint8_t mode = 0; ///< 0 percussive (eleven voices), 1 melodic
    float tempo = 0;       ///< beats a minute
    std::vector<song_change> tempo_changes;
    std::vector<song_voice> voices;
};

/// Parses a song; the file must end where the last voice does.
core::result<song> parse_song(core::byte_view file);

} // namespace starspeed::formats
