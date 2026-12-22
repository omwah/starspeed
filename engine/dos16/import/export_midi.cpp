// Music as Standard MIDI Files: the AdLib driver's tunes, followed note by note with the engine's
// own sequencer, and Ad Lib songs.
#include "dos16/audio/adlib_sequencer.h"
#include "dos16/import/exporter_internal.h"
#include "formats/modern/midi.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>

namespace starspeed::import::detail {

namespace {

using formats::midi_track;

constexpr std::uint16_t division = 480;
// The sequencer is stepped 60 times a second (the frame interrupt's 70, one in seven dropped). With
// 16 file ticks to a step and 30 steps to a quarter note, a quarter note lasts half a second.
constexpr std::uint32_t ticks_a_step = 16;
constexpr std::uint32_t microseconds_a_quarter = 500000;
constexpr int most_steps_a_part = 60 * 60 * 10; ///< ten minutes
constexpr int percussion_channel = 9;
constexpr int melody_program = 80; ///< General MIDI "Lead 1 (square)", which holds its notes
constexpr int noise_key = 38;      ///< General MIDI "Acoustic Snare"
constexpr int driver_bend_range = 12;

/// The chip's frequency in hertz for a frequency number and octave.
double chip_frequency(int number, int block) {
    constexpr double sample_rate = 3'579'545.0 / 72.0;
    return number * std::ldexp(sample_rate, block - 20);
}

double midi_pitch(double hertz) {
    return 69 + 12 * std::log2(hertz / 440.0);
}

/// A level of the driver's (0 to 63, 0.75 dB a step) as a MIDI volume, on General MIDI's curve of
/// 40 log10(volume / 127) decibels.
int volume_of_level(int level) {
    const double decibels = (63 - level) * 0.75;
    return std::max(1, static_cast<int>(std::lround(127 * std::pow(10.0, -decibels / 40))));
}

std::string instrument_list(const std::vector<std::string>& names) {
    std::string out;
    for (const auto& n : names)
        out += (out.empty() ? "" : ", ") + n;
    return out;
}

/// A track's name goes first, once every instrument it uses is known.
midi_track named(const std::string& name, midi_track track) {
    midi_track out;
    out.text(0, 0x03, name);
    out.events.insert(out.events.end(), track.events.begin(), track.events.end());
    return out;
}

/// What is written for one voice of the sequencer.
struct voice_track {
    midi_track track;
    std::vector<std::string> instruments;
    unsigned notes = 0; ///< the sequencer's count when last looked at
    int instrument = -1;
    int held = -1; ///< the key that is down, or -1
    int held_channel = 0;
    std::uint32_t noise_end = 0; ///< the step at which a noise has died away
    int volume = -1, bend = 0;
    bool used = false;

    void release(std::uint32_t time) {
        if (held >= 0)
            track.channel(time, 0x80, held_channel, held);
        held = -1;
    }
};

/// A repeat of at least this many times is how the driver's music goes on for as long as it is
/// wanted: each time round it counts as having been played.
constexpr int long_repeat = 32;

/// How long a part of a tune lasts, in steps of the sequencer.
struct part_span {
    std::uint32_t steps = 0;
    /// Where the loop that ends the span begins, if the whole of the music comes round.
    std::optional<std::uint32_t> loop_from;
    enum class end { stopped, loop, round, cut } how = end::cut;
};

/// Follows the sequencer through a part: it is over when every voice has stopped. If the music goes
/// on, a part with another after it lasts until every voice has been through its own music once;
/// the last part lasts until the whole comes round, or, if it does not within ten minutes, until
/// every voice has been through its own.
part_span span_of(audio::adlib_sequencer& sequencer, std::uint32_t began, bool last) {
    using positions = std::vector<std::uint16_t>;
    constexpr int voices = audio::adlib_sequencer::voices;
    std::array<std::set<positions>, voices> been;
    std::array<bool, voices> round{};
    std::map<positions, std::uint32_t> whole;
    std::optional<std::uint32_t> all_round;
    for (std::uint32_t step = began; step - began < most_steps_a_part; ++step) {
        sequencer.tick();
        if (sequencer.callback_pending())
            continue;
        bool playing = false;
        positions now{sequencer.arrangement()};
        for (int v = 0; v < voices; ++v) {
            const bool on = sequencer.report(v).playing;
            playing = playing || on;
            const auto exact = sequencer.position(v);
            now.push_back(static_cast<std::uint16_t>(exact.size()));
            now.insert(now.end(), exact.begin(), exact.end());
            if (!round[static_cast<std::size_t>(v)])
                round[static_cast<std::size_t>(v)] =
                    !on || !been[static_cast<std::size_t>(v)]
                                .insert(sequencer.position(v, long_repeat))
                                .second;
        }
        if (!playing) // (this step is the one that stops the last voice)
            return {step + 1 - began, std::nullopt, part_span::end::stopped};
        if (!all_round && std::all_of(round.begin(), round.end(), [](bool b) { return b; }))
            all_round = step;
        if (!last && all_round)
            return {*all_round - began, std::nullopt, part_span::end::round};
        // A loop ends where the music is as it was: that step is the loop's first again.
        if (const auto [it, fresh] = whole.try_emplace(std::move(now), step); !fresh)
            return {step - began, it->second, part_span::end::loop};
    }
    if (all_round)
        return {*all_round - began, std::nullopt, part_span::end::round};
    return {most_steps_a_part, std::nullopt, part_span::end::cut};
}

} // namespace

std::vector<tune_part> tune_parts(const audio::sound_scripts& scripts, int tune,
                                  const std::vector<tune_cues>& later) {
    using K = audio::script_op::kind;
    std::vector<tune_part> parts{{tune, 0, "the tune"}};

    // The cue that asks for another arrangement runs one of a pair of callbacks that belong to the
    // tune: the first for arrangement 0, the second for the others. Callbacks that a cue names
    // outright are not such pairs.
    constexpr int first_with_arrangements = 30;
    int variant_cue = -1;
    std::set<int> scheduled;
    for (std::size_t n = 0; n < scripts.effects.size(); ++n)
        for (const auto& op : scripts.effects[n]) {
            if (op.what == K::variant)
                variant_cue = static_cast<int>(n);
            if (op.what == K::schedule)
                scheduled.insert(op.a);
        }
    const int pair = 2 * (tune - first_with_arrangements);
    if (variant_cue >= 0 && pair >= 0 &&
        static_cast<std::size_t>(pair) + 1 < scripts.callbacks.size() &&
        !scheduled.contains(pair) && !scheduled.contains(pair + 1)) {
        const auto& zeroth = scripts.callbacks[static_cast<std::size_t>(pair)];
        const auto& others = scripts.callbacks[static_cast<std::size_t>(pair) + 1];
        const bool tells_apart = std::any_of(
            others.begin(), others.end(), [](const auto& op) { return op.what == K::if_variant; });
        auto add = [&](int argument) {
            parts.push_back({variant_cue, argument,
                             "cue " + std::to_string(variant_cue) + ", arrangement " +
                                 std::to_string(argument)});
        };
        if (!zeroth.empty())
            add(0);
        if (!others.empty()) {
            add(1);
            if (tells_apart)
                add(2);
        }
    }
    for (const auto& l : later)
        if (l.tune == tune)
            for (const int cue : l.cues)
                parts.push_back({cue, 0, "cue " + std::to_string(cue)});
    return parts;
}

std::optional<core::byte_vector> tune_midi(core::byte_view file, const adlib_description& d,
                                           const std::vector<tune_part>& parts,
                                           std::string& error) {
    struct silent_chip final : audio::opl_port {
        void write(std::uint8_t, std::uint8_t) override {}
    } chip;
    auto fresh = [&] {
        auto s = audio::adlib_sequencer::create(file, d.layout, d.scripts, chip, error);
        if (s)
            s->init();
        return s;
    };
    auto sequencer = fresh();
    if (!sequencer || parts.empty())
        return std::nullopt;
    // The note the driver numbers 0 is the first of its frequency numbers in the lowest octave.
    const std::vector<std::uint8_t> image = audio::driver_data(file, d.layout, error);
    const std::size_t table = d.layout.note_frequencies;
    const int first_number = image.at(table) | image.at(table + 1) << 8;
    if (first_number == 0) {
        error = "the driver has no note frequencies";
        return std::nullopt;
    }
    const int lowest = static_cast<int>(std::lround(midi_pitch(chip_frequency(first_number, 0))));

    // How long each part lasts, found by playing up to it and then through it.
    std::vector<part_span> spans;
    for (std::size_t part = 0; part < parts.size(); ++part) {
        auto ahead = fresh();
        std::uint32_t step = 0;
        for (std::size_t before = 0; before < part; ++before) {
            ahead->play(parts[before].effect, parts[before].argument);
            for (std::uint32_t i = 0; i < spans[before].steps; ++i, ++step)
                ahead->tick();
        }
        ahead->play(parts[part].effect, parts[part].argument);
        spans.push_back(span_of(*ahead, step, part + 1 == parts.size()));
    }

    midi_track conductor;
    conductor.tempo(0, microseconds_a_quarter);
    std::array<voice_track, audio::adlib_sequencer::voices> voices;
    for (int v = 0; v < audio::adlib_sequencer::voices; ++v) {
        auto& track = voices[static_cast<std::size_t>(v)].track;
        track.channel(0, 0xC0, v, melody_program);
        track.bend_range(0, v, driver_bend_range);
    }

    std::uint32_t step = 0;
    for (std::size_t part = 0; part < parts.size(); ++part) {
        const part_span& span = spans[part];
        sequencer->play(parts[part].effect, parts[part].argument);
        conductor.text(step * ticks_a_step, 0x06, parts[part].label);
        for (std::uint32_t i = 0; i < span.steps; ++i, ++step) {
            sequencer->tick();
            std::array<audio::voice_report, audio::adlib_sequencer::voices> now;
            for (int v = 0; v < audio::adlib_sequencer::voices; ++v)
                now[static_cast<std::size_t>(v)] = sequencer->report(v);
            const std::uint32_t time = step * ticks_a_step;
            for (int v = 0; v < audio::adlib_sequencer::voices; ++v) {
                const auto& r = now[static_cast<std::size_t>(v)];
                auto& t = voices[static_cast<std::size_t>(v)];
                const bool begins = r.notes != t.notes;
                t.notes = r.notes;
                // A key comes up, or a noise dies away.
                if (!begins && t.held >= 0 &&
                    (t.held_channel == percussion_channel ? step >= t.noise_end || !r.playing
                                                          : !r.key_down))
                    t.release(time);
                if (begins)
                    t.release(time);
                if (begins && r.instrument != t.instrument) {
                    t.instrument = r.instrument;
                    const std::string name = "instrument " + std::to_string(r.instrument) +
                                             (r.noise_ticks ? " (noise)" : "");
                    if (std::find(t.instruments.begin(), t.instruments.end(), name) ==
                        t.instruments.end())
                        t.instruments.push_back(name);
                    t.track.text(time, 0x04, name);
                }
                const bool noise = begins ? r.noise_ticks != 0
                                          : t.held >= 0 && t.held_channel == percussion_channel;
                // The key to strike now, if one is to be.
                int key = noise ? noise_key : std::clamp(lowest + r.note, 0, 127);
                bool strike = begins;
                if (!noise && (begins || t.held >= 0)) {
                    if (const int volume = volume_of_level(r.level); volume != t.volume) {
                        t.volume = volume;
                        t.track.channel(time, 0xB0, v, 7, volume);
                    }
                    if (!begins)
                        key = t.held;
                    // The bend is how far the chip's pitch is from the key's: the driver's tuning,
                    // detuning and slides alike. Where that is further than a bend reaches (a slide
                    // that runs over the top of the chip's frequency numbers jumps a long way), the
                    // nearest key is struck instead.
                    if (const double hertz = chip_frequency(r.frequency_number, r.block);
                        hertz > 0) {
                        const double pitch = midi_pitch(hertz);
                        if (std::abs(pitch - key) > driver_bend_range) {
                            const int nearest =
                                std::clamp(static_cast<int>(std::lround(pitch)), 0, 127);
                            strike = strike || nearest != key;
                            key = nearest;
                        }
                        const int bend = std::clamp(
                            static_cast<int>(std::lround((pitch - key) * 8192 / driver_bend_range)),
                            -8192, 8191);
                        if (bend != t.bend) {
                            t.bend = bend;
                            t.track.bend(time, v, bend);
                        }
                    }
                }
                if (strike) {
                    t.release(time);
                    t.used = true;
                    t.held_channel = noise ? percussion_channel : v;
                    t.held = key;
                    if (begins)
                        t.noise_end = step + r.noise_ticks;
                    t.track.channel(time, 0x90, t.held_channel, t.held,
                                    noise ? volume_of_level(r.level) : 127);
                }
            }
        }
        const std::uint32_t time = step * ticks_a_step;
        if (span.how == part_span::end::round)
            conductor.text(time, 0x06, "every voice has come round");
        else if (span.how == part_span::end::cut)
            conductor.text(time, 0x06, "cut off");
        else if (span.loop_from && part + 1 == parts.size()) {
            conductor.text(*span.loop_from * ticks_a_step, 0x06, "loopStart");
            conductor.text(time, 0x06, "loopEnd");
        }
    }

    const std::uint32_t end = step * ticks_a_step;
    // The markers are written in the order of their times.
    std::stable_sort(conductor.events.begin(), conductor.events.end(),
                     [](const auto& a, const auto& b) { return a.time < b.time; });
    std::vector<midi_track> tracks{std::move(conductor)};
    for (int v = 0; v < audio::adlib_sequencer::voices; ++v) {
        auto& t = voices[static_cast<std::size_t>(v)];
        t.release(end);
        if (t.used)
            tracks.push_back(
                named(instrument_list(t.instruments) + " (voice " + std::to_string(v) + ")",
                      std::move(t.track)));
    }
    return formats::encode_midi(division, tracks, end);
}

core::byte_vector song_midi(const formats::song& s) {
    // The chip's five percussion voices, in an Ad Lib song's order: bass drum, snare, tom, cymbal,
    // hi-hat.
    constexpr std::array<int, 5> drum_keys{36, 38, 45, 49, 42};
    constexpr int first_drum_voice = 6;
    constexpr int bend_range = 1; ///< a song's pitch track reaches a semitone either way
    const std::uint32_t per_beat = s.ticks_per_beat ? s.ticks_per_beat : 4;
    auto time_of = [&](std::uint32_t tick) {
        return static_cast<std::uint32_t>(std::uint64_t{tick} * division / per_beat);
    };

    std::vector<midi_track> tracks(1);
    auto tempo = [&](std::uint32_t time, float multiplier) {
        const double beats = static_cast<double>(s.tempo) * static_cast<double>(multiplier);
        if (beats > 0)
            tracks[0].tempo(time, static_cast<std::uint32_t>(std::lround(60e6 / beats)));
    };
    if (s.tempo_changes.empty() || s.tempo_changes.front().tick != 0)
        tempo(0, 1);
    for (const auto& c : s.tempo_changes)
        tempo(time_of(c.tick), c.value);

    std::uint32_t end = 0;
    for (std::size_t v = 0; v < s.voices.size(); ++v) {
        const auto& voice = s.voices[v];
        if (voice.notes.empty())
            continue;
        const bool drum =
            s.mode == 0 && v >= first_drum_voice && v - first_drum_voice < drum_keys.size();
        // (The percussion channel is left to the drums.)
        const int ch =
            drum ? percussion_channel : static_cast<int>(v < percussion_channel ? v : v + 1);

        // The voice's changes and notes, in the order of their times: at one time a note ends, then
        // the changes are made, then the next note begins.
        struct item {
            std::uint32_t tick = 0;
            int order = 0;
            int value = 0;
            std::string name;
        };
        enum { off, instrument, volume, pitch, on };
        std::vector<item> items;
        for (const auto& i : voice.instruments)
            items.push_back({i.tick, instrument, 0, to_utf8(i.name)});
        for (const auto& c : voice.volumes)
            items.push_back({c.tick,
                             volume,
                             static_cast<int>(std::lround(std::clamp(c.value, 0.0F, 1.0F) * 127)),
                             {}});
        for (const auto& c : voice.pitches)
            items.push_back(
                {c.tick,
                 pitch,
                 static_cast<int>(std::lround((std::clamp(c.value, 0.0F, 2.0F) - 1.0F) * 8192)),
                 {}});
        std::uint32_t tick = 0;
        for (const auto& n : voice.notes) {
            if (n.note != 0 && n.ticks != 0) {
                const int key = drum ? drum_keys[v - first_drum_voice] : std::min<int>(n.note, 127);
                items.push_back({tick, on, key, {}});
                items.push_back({tick + n.ticks, off, key, {}});
            }
            tick += n.ticks;
        }
        std::stable_sort(items.begin(), items.end(), [](const item& a, const item& b) {
            return a.tick != b.tick ? a.tick < b.tick : a.order < b.order;
        });

        midi_track track;
        if (!drum) {
            track.channel(0, 0xC0, ch, melody_program);
            track.bend_range(0, ch, bend_range);
        }
        std::vector<std::string> names;
        int loudness = 127;
        for (const auto& i : items) {
            const auto time = time_of(i.tick);
            end = std::max(end, time);
            switch (i.order) {
            case off:
                track.channel(time, 0x80, ch, i.value);
                break;
            case instrument:
                track.text(time, 0x04, i.name);
                if (std::find(names.begin(), names.end(), i.name) == names.end())
                    names.push_back(i.name);
                break;
            case volume:
                loudness = i.value;
                if (!drum) // the drums share a channel: their volume is each note's velocity
                    track.channel(time, 0xB0, ch, 7, i.value);
                break;
            case pitch:
                if (!drum)
                    track.bend(time, ch, i.value);
                break;
            default:
                track.channel(time, 0x90, ch, i.value, drum ? std::max(loudness, 1) : 127);
                break;
            }
        }
        tracks.push_back(
            named(instrument_list(names) + " (voice " + std::to_string(v) + ")", std::move(track)));
    }
    return formats::encode_midi(division, tracks, end);
}

} // namespace starspeed::import::detail
