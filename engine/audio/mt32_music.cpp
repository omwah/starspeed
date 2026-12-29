#include "audio/mt32_music.h"

#include "audio/mt32_synth.h"
#include "core/words.h"

#include <algorithm>

namespace starspeed::audio {

namespace {

/// An event of the file with the track it is in, so that events at one time keep the tracks' order.
struct timed {
    std::uint32_t time = 0;
    std::size_t track = 0;
    std::size_t index = 0;
};

/// The tempo a meta event sets, in microseconds to the quarter note: 0 if it is not one.
std::uint32_t tempo_of(const core::byte_vector& data) {
    if (data.size() < 6 || data[0] != 0xFF || data[1] != 0x51 || data[2] != 3)
        return 0;
    return (std::uint32_t{data[3]} << 16) | (std::uint32_t{data[4]} << 8) | data[5];
}

/// Roland's system-exclusive messages for an MT-32: F0, 41, a device number, 16, a command.
bool is_roland_mt32(std::span<const std::uint8_t> m) {
    return m.size() >= 5 && m[0] == 0xF0 && m[1] == 0x41 && m[3] == 0x16;
}

/// Whether the message writes (command 12) a part of the system area (address 10 00 xx) that holds
/// the part channels (at 0D to 15).
bool assigns_channels(std::span<const std::uint8_t> m) {
    if (!is_roland_mt32(m) || m.size() < 9 || m[4] != 0x12 || m[5] != 0x10 || m[6] != 0x00)
        return false;
    const std::size_t data = m.size() - 8 - 2; // (the bytes between the address and the checksum)
    return data > 0 && m[7] <= 0x15 && std::size_t{m[7]} + data > 0x0D;
}

/// The message that puts an MT-32 back as it is switched on: the "reset" address, with its
/// checksum.
constexpr std::uint8_t reset_message[] = {0xF0, 0x41, 0x10, 0x16, 0x12, 0x7F,
                                          0x00, 0x00, 0x00, 0x01, 0xF7};

} // namespace

core::result<mt32_song> mt32_song::make(const formats::midi_file& file) {
    if (file.division == 0)
        return core::fail(core::errc::invalid, core::tr("mt32_music.song_has_no_time"));
    std::size_t count = 0;
    for (const auto& t : file.tracks)
        count += t.events.size();
    if (count > most_mt32_events)
        return core::fail(core::errc::invalid, core::tr("mt32_music.song_has_more_events_than"));
    std::vector<timed> events;
    events.reserve(count);
    std::uint32_t last = 0;
    for (std::size_t t = 0; t < file.tracks.size(); ++t) {
        for (std::size_t i = 0; i < file.tracks[t].events.size(); ++i)
            events.push_back({file.tracks[t].events[i].time, t, i});
        if (t < file.ends.size())
            last = std::max(last, file.ends[t]);
    }
    std::stable_sort(events.begin(), events.end(),
                     [](const timed& a, const timed& b) { return a.time < b.time; });
    if (!events.empty())
        last = std::max(last, events.back().time);

    mt32_song out;
    out.facts_.events = count;
    const std::uint64_t division = file.division;
    // (Time is counted in microseconds times `division`, which a tempo change keeps whole.)
    const std::uint64_t most_units =
        static_cast<std::uint64_t>(longest_mt32_seconds) * 1'000'000u * division;
    std::uint64_t units = 0;
    std::uint32_t tempo = 500000, now = 0;
    const auto advance_to = [&](std::uint32_t time) -> bool {
        units += static_cast<std::uint64_t>(time - now) * tempo;
        now = time;
        return units <= most_units;
    };
    std::vector<bool> melodic(16, false);
    std::vector<std::uint64_t> short_times; // (when each short message is sent)
    constexpr auto never = static_cast<std::size_t>(-1);
    std::size_t first_note[16];
    std::fill(std::begin(first_note), std::end(first_note), never);
    for (const auto& e : events) {
        if (!advance_to(e.time))
            return core::fail(core::errc::invalid,
                              core::tr("mt32_music.song_longer_than_ten_minutes"));
        const auto& data = file.tracks[e.track].events[e.index].data;
        if (data.empty())
            continue;
        const auto at = units * 1000u / division;
        const auto status = data[0];
        if (status == 0xFF) {
            if (data.size() >= 3 && data[1] == 0x51 &&
                data[2] == 3) // (a tempo of 0 is the default)
                tempo = tempo_of(data) ? tempo_of(data) : 500000;
            continue;
        }
        std::span<const std::uint8_t> sent = data;
        const bool system = status == 0xF0 || status == 0xF7;
        if (system) {
            if (data.size() > longest_mt32_message)
                return core::fail(core::errc::invalid,
                                  core::tr("mt32_music.system_message_longer_than_mt"));
            ++out.facts_.system_messages;
            out.facts_.longest_system = std::max(out.facts_.longest_system, data.size());
            if (status == 0xF0) {
                if (!is_roland_mt32(data))
                    ++out.facts_.foreign_system;
                if (assigns_channels(data))
                    out.facts_.sets_part_channels = true;
            } else {
                sent = sent.subspan(1); // (an F7 message is the bytes alone)
            }
        } else if (status >= 0x80 && status < 0xF0) {
            if ((status & 0xF0) == 0x90 && data.size() >= 3 && data[2] != 0) {
                if (first_note[status & 0x0F] == never)
                    first_note[status & 0x0F] = out.items_.size();
                out.note_channels_ =
                    static_cast<std::uint16_t>(out.note_channels_ | (1u << (status & 0x0F)));
                if ((status & 0x0F) == 9)
                    out.facts_.rhythm = true;
                else
                    melodic[status & 0x0F] = true;
            }
        } else {
            continue;
        }
        if (sent.empty())
            continue;
        out.items_.push_back({at, static_cast<std::uint32_t>(out.bytes_.size()),
                              static_cast<std::uint32_t>(sent.size()), system});
        if (!system)
            short_times.push_back(at);
        out.bytes_.insert(out.bytes_.end(), sent.begin(), sent.end());
    }
    if (!advance_to(last))
        return core::fail(core::errc::invalid, core::tr("mt32_music.song_longer_than_ten_minutes"));
    // What a loop's seam sends again: the setup of a channel that comes after the start of the
    // file.
    for (std::size_t i = 0; i < out.items_.size(); ++i) {
        const auto& item = out.items_[i];
        if (item.system || item.at == 0 || item.size == 0)
            continue;
        const auto status = out.bytes_[item.first];
        const auto kind = status & 0xF0;
        if ((kind == 0xB0 || kind == 0xC0 || kind == 0xE0) && i < first_note[status & 0x0F])
            out.setup_.push_back(static_cast<std::uint32_t>(i));
    }
    out.length_ = units * 1000u / division;
    out.facts_.seconds = static_cast<double>(out.length_) / 1e9;
    // (The most short messages in any quarter of a second: a window is from each message on.)
    std::size_t from = 0, most = 0;
    for (std::size_t i = 0; i < short_times.size(); ++i) {
        while (short_times[i] - short_times[from] >= 250'000'000u)
            ++from;
        most = std::max(most, i - from + 1);
    }
    out.facts_.peak_messages = static_cast<int>(most * 4);
    for (int c = 0; c < 16; ++c)
        if (melodic[static_cast<std::size_t>(c)])
            out.facts_.melodic.push_back(c + 1);
    return out;
}

void mt32_tune::release(midi_sink& sink) {
    for (int channel = 0; channel < 16; ++channel)
        for (const int controller : {0x40, 0x7B}) { // (the hold pedal up, then all notes off)
            sink.write(static_cast<std::uint8_t>(0xB0 | channel));
            sink.write(static_cast<std::uint8_t>(controller));
            sink.write(0);
        }
    for (auto& notes : held_)
        notes.reset();
    pedal_.reset();
}

void mt32_tune::release_sounding(midi_sink& sink) {
    for (int channel = 0; channel < 16; ++channel) {
        const auto c = static_cast<std::size_t>(channel);
        if (!held_[c].any() && !pedal_[c])
            continue;
        for (const int controller : {0x40, 0x7B}) {
            sink.write(static_cast<std::uint8_t>(0xB0 | channel));
            sink.write(static_cast<std::uint8_t>(controller));
            sink.write(0);
        }
        held_[c].reset();
        pedal_.reset(c);
    }
}

void mt32_tune::restore(midi_sink& sink) {
    const auto channels = song_->note_channels();
    for (int channel = 0; channel < 16; ++channel) {
        if (!(channels & (1u << channel)))
            continue;
        for (const int byte : {0xB0 | channel, 0x79, 0})
            sink.write(static_cast<std::uint8_t>(byte));
        for (const int byte : {0xE0 | channel, 0x00, 0x40})
            sink.write(static_cast<std::uint8_t>(byte));
    }
    for (const auto index : song_->setup())
        send(sink, song_->items()[index]);
}

void mt32_tune::send(midi_sink& sink, const mt32_song::item& item) {
    const auto bytes = song_->bytes_of(item);
    if (!item.system && bytes.size() >= 3) {
        const auto channel = static_cast<std::size_t>(bytes[0] & 0x0F);
        switch (bytes[0] & 0xF0) {
        case 0x90:
            held_[channel].set(bytes[1], bytes[2] != 0);
            break;
        case 0x80:
            held_[channel].reset(bytes[1]);
            break;
        case 0xB0:
            if (bytes[1] == 0x40)
                pedal_.set(channel, bytes[2] >= 64);
            else if (bytes[1] >= 0x7B)
                held_[channel].reset(), pedal_.reset(channel);
            break;
        default:
            break;
        }
    }
    for (const auto byte : bytes)
        sink.write(byte);
}

void mt32_tune::start(midi_sink& sink, std::shared_ptr<const mt32_song> song, bool loop,
                      double volume) {
    song_.reset();
    sink.flush();
    for (const auto byte : reset_message)
        sink.write(byte);
    volume_ = std::clamp(volume, 0.0, 1.0);
    sink.set_gain(volume_);
    song_ = std::move(song);
    loop_ = loop;
    position_ = 0;
    next_ = 0;
    fade_total_ = fade_left_ = 0;
    for (auto& notes : held_)
        notes.reset();
    pedal_.reset();
}

void mt32_tune::stop(midi_sink& sink) {
    if (song_) {
        release(sink);
        sink.flush();
    }
    song_.reset();
    fade_total_ = fade_left_ = 0;
}

void mt32_tune::fade(std::chrono::nanoseconds time) {
    if (!song_ || fade_total_ > 0)
        return;
    fade_total_ = fade_left_ = std::max<std::int64_t>(1, time.count());
}

void mt32_tune::run(midi_sink& sink, std::chrono::nanoseconds time) {
    std::int64_t left = std::max<std::int64_t>(0, time.count());
    const std::int64_t whole = left;
    while (true) {
        if (!song_) {
            if (left > 0)
                sink.advance(std::chrono::nanoseconds(left));
            return;
        }
        const auto items = song_->items();
        const std::uint64_t end = song_->length();
        while (next_ < items.size() && items[next_].at <= position_)
            send(sink, items[next_++]);
        if (position_ >= end) {
            if (loop_ && end > 0) {
                release_sounding(sink);
                restore(sink);
                position_ = 0, next_ = 0; // (from the start, at once)
                // However short the song is, the passes that fit whole in the time left are not
                // played one by one: only the time of them goes by.
                const auto length = static_cast<std::int64_t>(end);
                if (left / length >= 2) {
                    const std::int64_t skipped = (left / length - 1) * length;
                    sink.advance(std::chrono::nanoseconds(skipped));
                    left -= skipped;
                }
                continue;
            }
            release(sink);
            song_.reset();
            fade_total_ = fade_left_ = 0;
            continue;
        }
        if (left <= 0)
            break;
        const std::uint64_t until = std::min(next_ < items.size() ? items[next_].at : end, end);
        const auto step = static_cast<std::int64_t>(
            std::min<std::uint64_t>(static_cast<std::uint64_t>(left), until - position_));
        sink.advance(std::chrono::nanoseconds(step));
        position_ += static_cast<std::uint64_t>(step);
        left -= step;
    }
    if (fade_total_ > 0 && song_) {
        fade_left_ -= whole;
        if (fade_left_ <= 0) {
            stop(sink);
        } else {
            sink.set_gain(volume_ * static_cast<double>(fade_left_) /
                          static_cast<double>(fade_total_));
        }
    }
}

void mt32_music_player::start(std::shared_ptr<const mt32_song> song, bool loop, double volume) {
    std::lock_guard lock(mutex_);
    tune_.start(sink_, std::move(song), loop, volume);
    tail_left_ = 0;
    lead_ = 0; // (the start dropped what was rendered ahead)
    // What the song sends at its very start is queued now; no time passes and nothing is rendered
    // here, so the audio side is never held up by it. The first `run_frames` brings the
    // synthesiser `look_ahead` ahead.
    step(std::chrono::nanoseconds(0));
}

void mt32_music_player::step(std::chrono::nanoseconds time) {
    if (tune_.playing()) {
        tune_.run(sink_, time);
        if (!tune_.playing())
            tail_left_ = std::chrono::duration_cast<std::chrono::nanoseconds>(tail_time).count();
    } else if (tail_left_ > 0) {
        sink_.advance(time);
        tail_left_ -= time.count();
    }
}

void mt32_music_player::stop() {
    std::lock_guard lock(mutex_);
    tune_.stop(sink_);
    tail_left_ = 0;
    lead_ = 0;
}

void mt32_music_player::fade(std::chrono::nanoseconds time) {
    std::lock_guard lock(mutex_);
    tune_.fade(time);
}

bool mt32_music_player::playing() const {
    std::lock_guard lock(mutex_);
    return tune_.playing();
}

void mt32_music_player::run(std::chrono::nanoseconds time) {
    std::lock_guard lock(mutex_);
    step(time);
}

void mt32_music_player::run_frames(std::size_t frames, int rate) {
    if (rate <= 0)
        return;
    std::lock_guard lock(mutex_);
    const std::int64_t total = static_cast<std::int64_t>(frames) * 1'000'000'000 + carry_;
    const std::int64_t whole = total / rate;
    carry_ = total % rate;
    constexpr std::int64_t ahead =
        std::chrono::duration_cast<std::chrono::nanoseconds>(look_ahead).count();
    const bool active = tune_.playing() || tail_left_ > 0;
    const std::int64_t extra = active ? std::max<std::int64_t>(0, ahead - lead_) : 0;
    step(std::chrono::nanoseconds(whole + extra));
    lead_ = tune_.playing() || tail_left_ > 0 ? ahead : 0;
}

mt32_music_source::mt32_music_source(std::shared_ptr<mt32_synth> synth)
    : synth_(std::move(synth)), player_(std::make_unique<mt32_music_player>(*synth_)) {
    synth_->set_immediate_midi(true);
}

mt32_music_source::~mt32_music_source() = default;

void mt32_music_source::render(std::span<std::int16_t> frames, int sample_rate) {
    player_->run_frames(frames.size() / 2, sample_rate);
    synth_->render(frames, sample_rate);
}

} // namespace starspeed::audio
