#pragma once
// Reading a Standard MIDI File.

#include "core/error.h"
#include "formats/modern/midi.h"

#include <span>
#include <vector>

namespace starspeed::formats {

/// A Standard MIDI File read: its ticks to the quarter note and its tracks, whose events are as
/// `midi_track` keeps them (a channel message with its status, or a meta event with its type and
/// length, or a system-exclusive message with its status, F0 or F7, and then the bytes it holds
/// after its length). The end-of-track event of each track is left out, and its time is `end` of
/// the track.
struct midi_file {
    std::uint16_t division = 0;
    std::vector<midi_track> tracks;
    std::vector<std::uint32_t> ends; ///< the time each track ends at
};

/// Reads a file of format 0 or 1 (format 2, or a time in frames to the second, is refused), with
/// running status. A file cut short, or with a track that runs past it, is refused.
core::result<midi_file> decode_midi(std::span<const std::uint8_t> file);

} // namespace starspeed::formats
