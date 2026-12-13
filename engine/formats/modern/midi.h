#pragma once

#include "core/bytes.h"

#include <span>
#include <string_view>
#include <vector>

namespace starspeed::formats {

/// An event of a MIDI track: its time in the file's ticks from the start, and its bytes (a channel
/// message with its status, or a meta event, or a system-exclusive message: its status F0 or F7 and
/// the bytes it holds, which a file gives after a length).
struct midi_event {
    std::uint32_t time = 0;
    core::byte_vector data;
};

/// A track. Events are added in the order of their times.
struct midi_track {
    std::vector<midi_event> events;

    /// A channel message. `status` is its high nibble (0x90 note on, ...); program changes and
    /// channel pressure take no second value.
    void channel(std::uint32_t time, int status, int channel, int first, int second = 0);
    /// A meta event with a text: 0x03 the track's name, 0x04 an instrument's, 0x06 a marker.
    void text(std::uint32_t time, int type, std::string_view value);
    /// The tempo, in microseconds to the quarter note.
    void tempo(std::uint32_t time, std::uint32_t microseconds);
    /// How far (in semitones) the pitch bend of a channel reaches either way.
    void bend_range(std::uint32_t time, int channel, int semitones);
    /// A pitch bend from -8192 to 8191.
    void bend(std::uint32_t time, int channel, int value);
    /// A system-exclusive message: `bytes` are what follows F0, up to and with its F7.
    void system(std::uint32_t time, std::span<const std::uint8_t> bytes);
};

/// A Standard MIDI File of format 1 with `division` ticks to the quarter note. Every track ends at
/// `end`, or at its last event if that is later.
core::byte_vector encode_midi(std::uint16_t division, std::span<const midi_track> tracks,
                              std::uint32_t end = 0);

} // namespace starspeed::formats
