#include "formats/modern/midi_read.h"

#include "core/words.h"

#include <cstdint>
#include <string>

namespace starspeed::formats {

namespace {

constexpr std::size_t most_events = 2000000;

/// A reader of the bytes of one chunk.
class cursor {
public:
    explicit cursor(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
    bool done() const { return at_ >= bytes_.size(); }
    bool has(std::size_t n) const { return bytes_.size() - at_ >= n; }
    std::uint8_t peek() const { return bytes_[at_]; }
    std::uint8_t byte() { return bytes_[at_++]; }
    std::span<const std::uint8_t> take(std::size_t n) {
        const auto out = bytes_.subspan(at_, n);
        at_ += n;
        return out;
    }
    /// A variable-length quantity of at most four bytes; false when it is cut short or too long.
    bool quantity(std::uint32_t& out) {
        out = 0;
        for (int i = 0; i < 4; ++i) {
            if (done())
                return false;
            const auto b = byte();
            out = out << 7 | (b & 0x7Fu);
            if (!(b & 0x80))
                return true;
        }
        return false;
    }

private:
    std::span<const std::uint8_t> bytes_;
    std::size_t at_ = 0;
};

std::uint32_t big(std::span<const std::uint8_t> p, int n) {
    std::uint32_t v = 0;
    for (int i = 0; i < n; ++i)
        v = v << 8 | p[static_cast<std::size_t>(i)];
    return v;
}

core::error bad(const std::string& why) {
    return core::error{core::errc::bad_format, core::tr("midi_read.bad_midi_file", {why})};
}

} // namespace

core::result<midi_file> decode_midi(std::span<const std::uint8_t> file) {
    if (file.size() < 14 || big(file.subspan(0, 4), 4) != 0x4D546864 ||
        big(file.subspan(4, 4), 4) < 6)
        return std::unexpected(bad(core::tr("midi_read.no_header")));
    const auto format = big(file.subspan(8, 2), 2);
    const auto count = big(file.subspan(10, 2), 2);
    if (big(file.subspan(4, 4), 4) > file.size())
        return std::unexpected(bad(core::tr("midi_read.header_longer_than_file")));
    midi_file out;
    out.division = static_cast<std::uint16_t>(big(file.subspan(12, 2), 2));
    if (format > 1 || (format == 0 && count != 1))
        return std::unexpected(bad(core::tr("midi_read.format_game_does_not_read")));
    if (out.division == 0 || (out.division & 0x8000))
        return std::unexpected(bad(core::tr("midi_read.time_game_does_not_read")));
    std::size_t at = 8 + big(file.subspan(4, 4), 4);
    std::size_t events = 0, system_bytes = 0;
    while (out.tracks.size() < count) {
        if (file.size() < at + 8)
            return std::unexpected(bad(core::tr("midi_read.track_missing")));
        const auto size = big(file.subspan(at + 4, 4), 4);
        const bool is_track = big(file.subspan(at, 4), 4) == 0x4D54726B;
        at += 8;
        if (size > file.size() - at)
            return std::unexpected(bad(core::tr("midi_read.track_runs_past_end")));
        const auto body = file.subspan(at, size);
        at += size;
        if (!is_track)
            continue; // (a chunk of another kind is passed over)
        midi_track track;
        std::uint32_t now = 0, end = 0;
        int running = 0;
        cursor in(body);
        bool ended = false;
        while (!in.done() && !ended) {
            std::uint32_t delta = 0;
            if (!in.quantity(delta))
                return std::unexpected(bad(core::tr("midi_read.time_cut_short")));
            if (delta > 0xFFFFFFFFu - now)
                return std::unexpected(bad(core::tr("midi_read.time_beyond_what_game_reads")));
            now += delta;
            if (++events > most_events)
                return std::unexpected(bad(core::tr("midi_read.more_events_than_game_reads")));
            if (in.done())
                return std::unexpected(bad(core::tr("midi_read.event_cut_short")));
            int status = in.peek();
            if (status & 0x80)
                in.byte();
            else if (running)
                status = running;
            else
                return std::unexpected(bad(core::tr("midi_read.message_has_no_status")));
            midi_event event{now, {static_cast<std::uint8_t>(status)}};
            if (status == 0xFF) {
                running = 0; // (a meta event ends running status)
                if (in.done())
                    return std::unexpected(bad(core::tr("midi_read.meta_event_cut_short")));
                const auto type = in.byte();
                std::uint32_t length = 0;
                if (!in.quantity(length) || !in.has(length))
                    return std::unexpected(bad(core::tr("midi_read.meta_event_cut_short")));
                const auto data = in.take(length);
                if (type == 0x2F) {
                    end = now;
                    ended = true;
                    continue;
                }
                event.data.push_back(type);
                // (the length goes in again as the writer puts it)
                std::uint32_t v = length;
                core::byte_vector q;
                int shift = 28;
                while (shift > 0 && !(v >> shift))
                    shift -= 7;
                for (; shift > 0; shift -= 7)
                    q.push_back(static_cast<std::uint8_t>(0x80 | (v >> shift & 0x7F)));
                q.push_back(static_cast<std::uint8_t>(v & 0x7F));
                event.data.insert(event.data.end(), q.begin(), q.end());
                event.data.insert(event.data.end(), data.begin(), data.end());
            } else if (status == 0xF0 || status == 0xF7) {
                running = 0;
                std::uint32_t length = 0;
                if (!in.quantity(length) || !in.has(length))
                    return std::unexpected(bad(core::tr("midi_read.system_message_cut_short")));
                // (Kept as the status and then the bytes the message holds after its length: an F0
                // message ends in F7 in a whole one; an F7 message is bytes sent as they are. The
                // length is judged before the bytes are copied.)
                system_bytes += length + 1;
                if (system_bytes > most_system_bytes)
                    return std::unexpected(
                        bad(core::tr("midi_read.more_system_messages_than_game")));
                const auto data = in.take(length);
                event.data.insert(event.data.end(), data.begin(), data.end());
            } else if (status >= 0xF8) {
                continue; // (a real-time byte in a file means nothing)
            } else if (status >= 0xF1) {
                return std::unexpected(bad(core::tr("midi_read.message_kind_file_does_not")));
            } else {
                running = status;
                const int n = (status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0 ? 1 : 2;
                if (!in.has(static_cast<std::size_t>(n)))
                    return std::unexpected(bad(core::tr("midi_read.message_cut_short")));
                for (int i = 0; i < n; ++i) {
                    const auto b = in.byte();
                    if (b & 0x80)
                        return std::unexpected(bad(core::tr("midi_read.messages_data_out_range")));
                    event.data.push_back(b);
                }
            }
            track.events.push_back(std::move(event));
        }
        if (!ended)
            end = now;
        out.ends.push_back(end);
        out.tracks.push_back(std::move(track));
    }
    return out;
}

} // namespace starspeed::formats
