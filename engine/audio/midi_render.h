#pragma once
/// @file
/// Playing a MIDI file on a SoundFont, into a recording the mixer plays.
#include "audio/mixer.h"
#include "core/error.h"
#include "formats/modern/midi_read.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace starspeed::audio {

/// The rate MIDI files are played at.
inline constexpr int midi_render_rate = 44100;

/// The longest MIDI file played, in seconds (as for recordings).
inline constexpr int longest_midi_seconds = 10 * 60;

/// How many notes sound at once, at most.
inline constexpr int most_midi_voices = 64;

/// The most events a song may have.
inline constexpr std::size_t most_midi_events = 500'000;

/// The largest SoundFont read, in bytes.
inline constexpr std::size_t largest_soundfont = 128u * 1024u * 1024u;

/// Plays `song` on the SoundFont 2 bank `soundfont`, from its start to its end, at `rate` frames a
/// second in stereo. Channel 10 plays the bank's drums (bank 128), as General MIDI has it. The
/// same file and bank always give the same samples (with one build's mathematics). At most
/// `most_midi_voices` notes sound at once. A bank that cannot be read, or one too large, or a song
/// longer than ten minutes or of more than `most_midi_events` events, is refused.
core::result<sample_clip> render_midi(const formats::midi_file& song,
                                      std::span<const std::uint8_t> soundfont, int rate);

} // namespace starspeed::audio
