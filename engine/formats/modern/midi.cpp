#include "formats/modern/midi.h"

#include <algorithm>

namespace starspeed::formats {

namespace {

std::uint8_t seven(int v) {
    return static_cast<std::uint8_t>(std::clamp(v, 0, 127));
}

/// A variable-length quantity: seven bits a byte, the high bit on all but the last.
void quantity(core::byte_vector& out, std::uint32_t v) {
    int shift = 28;
    while (shift > 0 && !(v >> shift))
        shift -= 7;
    for (; shift > 0; shift -= 7)
        out.push_back(static_cast<std::uint8_t>(0x80 | (v >> shift & 0x7F)));
    out.push_back(static_cast<std::uint8_t>(v & 0x7F));
}

void big_endian(core::byte_vector& out, std::uint32_t v, int bytes) {
    for (int i = bytes - 1; i >= 0; --i)
        out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}

} // namespace

void midi_track::channel(std::uint32_t time, int status, int channel, int first, int second) {
    midi_event e{time,
                 {static_cast<std::uint8_t>((status & 0xF0) | (channel & 0x0F)), seven(first)}};
    if ((status & 0xF0) != 0xC0 && (status & 0xF0) != 0xD0)
        e.data.push_back(seven(second));
    events.push_back(std::move(e));
}

void midi_track::text(std::uint32_t time, int type, std::string_view value) {
    midi_event e{time, {0xFF, seven(type)}};
    quantity(e.data, static_cast<std::uint32_t>(value.size()));
    e.data.insert(e.data.end(), value.begin(), value.end());
    events.push_back(std::move(e));
}

void midi_track::tempo(std::uint32_t time, std::uint32_t microseconds) {
    midi_event e{time, {0xFF, 0x51, 3}};
    big_endian(e.data, std::min<std::uint32_t>(microseconds, 0xFFFFFF), 3);
    events.push_back(std::move(e));
}

void midi_track::bend_range(std::uint32_t time, int ch, int semitones) {
    // Registered parameter 0, then none, so a later data entry changes nothing.
    for (const auto& [controller, value] :
         {std::pair{101, 0}, {100, 0}, {6, semitones}, {38, 0}, {101, 127}, {100, 127}})
        channel(time, 0xB0, ch, controller, value);
}

void midi_track::bend(std::uint32_t time, int ch, int value) {
    const int v = std::clamp(value, -8192, 8191) + 8192;
    channel(time, 0xE0, ch, v & 0x7F, v >> 7);
}

void midi_track::system(std::uint32_t time, std::span<const std::uint8_t> bytes) {
    midi_event e{time, {0xF0}};
    e.data.insert(e.data.end(), bytes.begin(), bytes.end());
    events.push_back(std::move(e));
}

core::byte_vector encode_midi(std::uint16_t division, std::span<const midi_track> tracks,
                              std::uint32_t end) {
    core::byte_vector out{'M', 'T', 'h', 'd'};
    big_endian(out, 6, 4);
    big_endian(out, 1, 2);
    big_endian(out, static_cast<std::uint32_t>(tracks.size()), 2);
    big_endian(out, division, 2);
    for (const auto& track : tracks) {
        core::byte_vector body;
        std::uint32_t now = 0;
        for (const auto& e : track.events) {
            const auto time = std::max(e.time, now);
            quantity(body, time - now);
            if (!e.data.empty() && (e.data[0] == 0xF0 || e.data[0] == 0xF7)) {
                body.push_back(e.data[0]); // (a system message gives its length after its status)
                quantity(body, static_cast<std::uint32_t>(e.data.size() - 1));
                body.insert(body.end(), e.data.begin() + 1, e.data.end());
            } else {
                body.insert(body.end(), e.data.begin(), e.data.end());
            }
            now = time;
        }
        quantity(body, std::max(end, now) - now);
        body.insert(body.end(), {0xFF, 0x2F, 0});
        out.insert(out.end(), {'M', 'T', 'r', 'k'});
        big_endian(out, static_cast<std::uint32_t>(body.size()), 4);
        out.insert(out.end(), body.begin(), body.end());
    }
    return out;
}

} // namespace starspeed::formats
