#include "audio/midi_render.h"

#include "audio/soundfont_check.h"
#include "core/words.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <vector>

#define TSF_IMPLEMENTATION
#define TSF_NO_STDIO
#include "tsf.h"

namespace starspeed::audio {

namespace {

/// An event of the song with the track it is in, so that events at one time keep the files' order.
struct timed {
    std::uint32_t time = 0;
    std::size_t track = 0;
    std::size_t index = 0;
};

/// A variable-length quantity at `at` (moved past it); 0 if cut short.
std::uint32_t quantity(const core::byte_vector& data, std::size_t& at) {
    std::uint32_t v = 0;
    for (int i = 0; i < 4 && at < data.size(); ++i) {
        const auto b = data[at++];
        v = (v << 7) | (b & 0x7Fu);
        if (!(b & 0x80u))
            return v;
    }
    return 0;
}

/// Sends one event to the synthesiser; a tempo changes `tempo`.
void send(tsf* synth, const core::byte_vector& data, std::uint32_t& tempo) {
    if (data.empty())
        return;
    const int status = data[0];
    if (status == 0xFF) {
        if (data.size() >= 2 && data[1] == 0x51) {
            std::size_t at = 2;
            if (quantity(data, at) == 3 && at + 3 <= data.size())
                tempo = (std::uint32_t{data[at]} << 16) | (std::uint32_t{data[at + 1]} << 8) |
                        data[at + 2];
            if (tempo == 0)
                tempo = 500000;
        }
        return;
    }
    const int channel = status & 0x0F;
    const int first = data.size() > 1 ? data[1] : 0;
    const int second = data.size() > 2 ? data[2] : 0;
    switch (status & 0xF0) {
    case 0x80:
        tsf_channel_note_off(synth, channel, first);
        break;
    case 0x90:
        if (second == 0)
            tsf_channel_note_off(synth, channel, first);
        else
            tsf_channel_note_on(synth, channel, first, static_cast<float>(second) / 127.0f);
        break;
    case 0xB0:
        tsf_channel_midi_control(synth, channel, first, second);
        break;
    case 0xC0:
        tsf_channel_set_presetnumber(synth, channel, first, channel == 9 ? 1 : 0);
        break;
    case 0xE0:
        tsf_channel_set_pitchwheel(synth, channel, first | (second << 7));
        break;
    default: // (key and channel pressure are not played)
        break;
    }
}

} // namespace

core::result<sample_clip> render_midi(const formats::midi_file& song,
                                      std::span<const std::uint8_t> soundfont, int rate) {
    if (soundfont.size() > largest_soundfont)
        return core::fail(core::errc::invalid,
                          core::tr("midi_render.soundfont_larger_than_game_reads"));
    if (rate <= 0 || song.division == 0)
        return core::fail(core::errc::invalid, core::tr("midi_render.song_has_no_time"));
    if (auto checked = check_soundfont(soundfont); !checked)
        return std::unexpected(checked.error());
    const std::unique_ptr<tsf, decltype(&tsf_close)> synth(
        tsf_load_memory(soundfont.data(), static_cast<int>(soundfont.size())), &tsf_close);
    if (!synth)
        return core::fail(core::errc::invalid, core::tr("midi_render.soundfont_cannot_read"));
    tsf_set_output(synth.get(), TSF_STEREO_INTERLEAVED, rate, 0.0f);
    // (A fixed number of voices: a note beyond them takes the place of one in its release, or is
    // not played, so neither the memory nor the time a render takes grows with the notes held.)
    if (!tsf_set_max_voices(synth.get(), most_midi_voices))
        return core::fail(core::errc::invalid,
                          core::tr("midi_render.synthesiser_has_no_room_voices"));
    for (int channel = 0; channel < 16; ++channel)
        tsf_channel_set_presetnumber(synth.get(), channel, 0, channel == 9 ? 1 : 0);

    std::vector<timed> events;
    std::uint32_t end = 0;
    for (std::size_t t = 0; t < song.tracks.size(); ++t) {
        for (std::size_t i = 0; i < song.tracks[t].events.size(); ++i)
            events.push_back({song.tracks[t].events[i].time, t, i});
        if (t < song.ends.size())
            end = std::max(end, song.ends[t]);
    }
    std::stable_sort(events.begin(), events.end(),
                     [](const timed& a, const timed& b) { return a.time < b.time; });
    if (!events.empty())
        end = std::max(end, events.back().time);

    sample_clip out;
    out.rate = rate;
    out.channels = 2;
    const std::uint64_t most =
        static_cast<std::uint64_t>(longest_midi_seconds) * static_cast<std::uint64_t>(rate);
    std::uint32_t tempo = 500000; // (microseconds to the quarter note)
    std::uint32_t now = 0;        // (in the file's ticks)
    double frames_due = 0;        // (frames the song has reached, whole and part)
    std::uint64_t made = 0;
    const auto play_to = [&](std::uint32_t time) -> bool {
        frames_due += static_cast<double>(time - now) * tempo / 1e6 / song.division * rate;
        now = time;
        const auto target = static_cast<std::uint64_t>(frames_due);
        if (target > most)
            return false;
        if (target > made) {
            const auto count = static_cast<std::size_t>(target - made);
            out.samples.resize(out.samples.size() + count * 2);
            tsf_render_short(synth.get(), out.samples.data() + made * 2, static_cast<int>(count),
                             0);
            made = target;
        }
        return true;
    };
    if (events.size() > most_midi_events)
        return core::fail(core::errc::invalid, core::tr("midi_render.song_has_more_events_than"));
    for (const auto& e : events) {
        if (!play_to(e.time))
            return core::fail(core::errc::invalid,
                              core::tr("midi_render.song_longer_than_ten_minutes"));
        send(synth.get(), song.tracks[e.track].events[e.index].data, tempo);
    }
    if (!play_to(end))
        return core::fail(core::errc::invalid,
                          core::tr("midi_render.song_longer_than_ten_minutes"));
    return out;
}

} // namespace starspeed::audio
