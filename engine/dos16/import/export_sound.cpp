// Sound: the AdLib driver (its tables as text, its effects rendered by the engine's own player) and
// Ad Lib's instrument banks and songs.
#include "dos16/audio/adlib_data.h"
#include "dos16/audio/adlib_driver.h"
#include "dos16/audio/opl_synth.h"
#include "dos16/formats/adlib_files.h"
#include "dos16/import/exporter_internal.h"
#include "formats/modern/wav.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace starspeed::import::detail {

namespace {

constexpr int ticks_a_second = 70; ///< the frame interrupt the driver is clocked by

std::string two_digits(int n) {
    char text[16];
    std::snprintf(text, sizeof text, "%02d", n);
    return text;
}

template <typename Range> toml::array numbers(const Range& r) {
    toml::array a;
    for (const auto v : r)
        a.push_back(static_cast<std::int64_t>(v));
    return a;
}

toml::table operator_toml(const std::vector<std::uint8_t>& data, std::size_t at) {
    constexpr const char* fields[] = {"attack",     "decay",
                                      "sustain",    "release",
                                      "sustaining", "key_scale_rate",
                                      "level",      "key_scale_level",
                                      "waveform",   "multiplier",
                                      "feedback",   "tremolo",
                                      "vibrato",    "frequency_modulation"};
    toml::table t;
    for (std::size_t i = 0; i < std::size(fields); ++i)
        t.insert(fields[i], data[at + i]);
    return t;
}

/// The driver's instruments and note frequencies. The instruments run from the first up to the
/// one-rest sequence that follows them.
toml::table instruments_toml(const std::vector<std::uint8_t>& data,
                             const audio::sequencer_layout& layout) {
    constexpr std::size_t size = 0x2C, operator_size = 0x16;
    toml::array list;
    const std::size_t count =
        layout.silence > layout.instruments ? (layout.silence - layout.instruments) / size : 0;
    for (std::size_t n = 0; n < count; ++n) {
        const std::size_t at = layout.instruments + n * size;
        auto word = [&](std::size_t o) { return data[at + o] | data[at + o + 1] << 8; };
        toml::table t;
        t.insert("number", static_cast<std::int64_t>(n));
        t.insert("modulator", operator_toml(data, at));
        t.insert("carrier", operator_toml(data, at + operator_size));
        if (data[at + 0xE]) { // a voice of random pitches
            toml::table random;
            random.insert("ticks", data[at + 0xE]);
            random.insert("mask", word(0x10));
            random.insert("base", word(0x12));
            random.insert("step", word(0x14));
            t.insert("random_pitch", std::move(random));
        }
        list.push_back(std::move(t));
    }
    toml::array notes;
    for (std::size_t n = 0; n < 12; ++n) {
        const std::size_t at = static_cast<std::size_t>(layout.note_frequencies) + n * 2;
        if (at + 1 < data.size())
            notes.push_back(data[at] | data[at + 1] << 8);
    }
    toml::table t;
    t.insert("note_frequencies", std::move(notes));
    t.insert("instrument", std::move(list));
    return t;
}

/// Where the sequences that the scripts name begin.
void sequences_named(const audio::script& script, std::set<std::uint16_t>& out) {
    using K = audio::script_op::kind;
    for (const auto& op : script) {
        if (op.what == K::start || op.what == K::jump || op.what == K::rebase)
            out.insert(static_cast<std::uint16_t>(op.seq));
        if (op.what == K::start && op.loop != 0 && !op.loop_from_tick)
            out.insert(static_cast<std::uint16_t>(op.loop));
        sequences_named(op.then, out);
        sequences_named(op.otherwise, out);
    }
}

toml::table sequences_toml(const std::vector<std::uint8_t>& data,
                           const audio::sound_scripts& scripts) {
    constexpr const char* names[] = {
        "note",        "volume_offset", "random_choice", "detune", "volume_slide", "volume",
        "pitch_slide", "release_gap",   "instrument",    "end",    "outer_repeat", "inner_repeat"};
    std::set<std::uint16_t> starts;
    for (const auto* list : {&scripts.effects, &scripts.callbacks})
        for (const auto& script : *list)
            sequences_named(script, starts);
    toml::array sequences;
    for (const auto start : starts) {
        toml::array steps;
        for (const auto& step : audio::read_sequence_steps(data, start)) {
            std::string line = names[static_cast<int>(step.what)];
            for (const int v : step.values)
                line += " " + std::to_string(v);
            steps.push_back(std::move(line));
        }
        toml::table t;
        t.insert("at", start);
        t.insert("steps", std::move(steps));
        sequences.push_back(std::move(t));
    }
    toml::table t;
    t.insert("sequence", std::move(sequences));
    return t;
}

/// What the engine's player makes of one effect, from a driver just started: at most `seconds`, and
/// no further than two seconds into a silence. Empty if nothing is heard.
std::vector<std::int16_t> render(core::byte_view file, const adlib_description& d, int effect,
                                 int seconds, std::uint32_t& rate) {
    constexpr int audible = 4;
    audio::opl_synth synth;
    rate = synth.native_rate();
    std::string error;
    auto driver = audio::adlib_driver::create(
        file, d.layout, d.scripts, synth,
        std::chrono::nanoseconds(std::chrono::seconds(1)) / ticks_a_second, error);
    if (!driver)
        return {};
    driver->play(effect);
    std::vector<std::int16_t> out, frames;
    std::size_t heard = 0; // the length up to the last sample that is heard
    for (int tick = 0; tick < seconds * ticks_a_second; ++tick) {
        driver->tick();
        const std::size_t n = synth.buffered();
        if (n < 2)
            continue;
        frames.assign((n - 1) * 2, 0); // (the synth keeps its last sample back, to interpolate)
        synth.render(frames, static_cast<int>(rate));
        for (std::size_t i = 0; i < frames.size(); i += 2) {
            out.push_back(frames[i]);
            if (std::abs(frames[i]) > audible)
                heard = out.size();
        }
        const std::size_t quiet = out.size() - heard;
        if (quiet > (heard ? 2u : 5u) * rate)
            break;
    }
    out.resize(heard);
    return out;
}

} // namespace

void exporter::adlib_driver_file(const std::string& file, core::byte_view data,
                                 const export_options& options) {
    if (!options.adlib)
        return skip(file,
                    "the AdLib sound driver, of which there is no description for this build");
    const auto& d = *options.adlib;
    std::string error;
    const auto image = audio::driver_data(data, d.layout, error);
    if (image.empty())
        return skip(file, error);
    const std::string dir = "sound/adlib/";
    put("sound/" + file, data); // the original
    put_toml(dir + "instruments.toml", instruments_toml(image, d.layout),
             "The instruments of " + file +
                 " and the chip's frequency numbers for the twelve notes.");
    put_toml(dir + "sequences.toml", sequences_toml(image, d.scripts),
             "The sequences of " + file +
                 " that the effects and callbacks start, by their place in its data.");

    toml::array effects;
    for (int n = 0; n < static_cast<int>(d.scripts.effects.size()); ++n) {
        const auto kind = audio::kind_of_cue(d.scripts, d.layout, n);
        const bool music = kind == audio::cue_kind::music;
        toml::table t;
        t.insert("number", n);
        t.insert("kind", music ? "music" : kind == audio::cue_kind::effect ? "effect" : "control");
        // A tune is an effect of music that starts voices (the others only move a tune on).
        const auto& script = d.scripts.effects[static_cast<std::size_t>(n)];
        if (music && std::any_of(script.begin(), script.end(), [](const auto& op) {
                return op.what == audio::script_op::kind::start;
            })) {
            const auto parts = tune_parts(d.scripts, n, options.later_cues);
            std::string why;
            if (const auto midi = tune_midi(data, d, parts, why)) {
                const std::string name = "effect_" + two_digits(n) + ".mid";
                put(dir + name, *midi);
                t.insert("midi", name);
                toml::array labels;
                for (const auto& p : parts)
                    labels.push_back(p.label);
                t.insert("midi_parts", std::move(labels));
            } else {
                skip(file, "effect " + std::to_string(n) + " has no MIDI file: " + why);
            }
        }
        std::uint32_t rate = 0;
        const auto samples =
            render(data, d, n, music ? options.music_seconds : options.effect_seconds, rate);
        if (!samples.empty()) {
            const std::string name = "effect_" + two_digits(n) + ".wav";
            put(dir + name, formats::encode_wav(samples, rate));
            t.insert("file", name);
        }
        effects.push_back(std::move(t));
    }
    toml::table t;
    t.insert("effect", std::move(effects));
    put_toml(dir + "effects.toml", t,
             "Each effect of the driver played on its own, as the engine plays it. Music that goes "
             "on is\ncut off after " +
                 std::to_string(options.music_seconds) +
                 " seconds. An effect with no `file` makes no sound by itself.");
}

void exporter::instrument_bank(const std::string& file, core::byte_view data) {
    const auto bank = formats::parse_instrument_bank(data);
    if (!bank)
        return skip(file, bank.error().message);
    auto op = [](const formats::bank_operator& o) {
        toml::table t;
        for (std::size_t i = 0; i < o.values.size(); ++i)
            t.insert(formats::bank_operator::names[i], o.values[i]);
        t.insert("waveform", o.waveform);
        return t;
    };
    toml::array list;
    for (const auto& i : bank->instruments) {
        toml::table t;
        t.insert("name", to_utf8(i.name));
        t.insert("index", i.index);
        t.insert("used", i.used);
        t.insert("percussive", i.percussive);
        t.insert("voice", i.voice);
        t.insert("modulator", op(i.modulator));
        t.insert("carrier", op(i.carrier));
        list.push_back(std::move(t));
    }
    toml::table t;
    t.insert("version", toml::array{bank->major, bank->minor});
    t.insert("instrument", std::move(list));
    put("sound/" + file, data); // the original
    put_toml("sound/" + stem(file) + "_bank.toml", t, "The Ad Lib instrument bank " + file + ".");
}

void exporter::song(const std::string& file, core::byte_view data) {
    const auto s = formats::parse_song(data);
    if (!s)
        return skip(file, s.error().message);
    auto changes = [](const std::vector<formats::song_change>& list) {
        toml::array a;
        for (const auto& c : list)
            a.push_back(toml::array{c.tick, static_cast<double>(c.value)});
        return a;
    };
    toml::array voices;
    for (const auto& v : s->voices) {
        toml::array notes, instruments;
        for (const auto& n : v.notes)
            notes.push_back(numbers(std::array{n.note, n.ticks}));
        for (const auto& i : v.instruments)
            instruments.push_back(toml::array{i.tick, to_utf8(i.name)});
        toml::table t;
        t.insert("notes", std::move(notes));
        t.insert("instruments", std::move(instruments));
        t.insert("volumes", changes(v.volumes));
        t.insert("pitches", changes(v.pitches));
        voices.push_back(std::move(t));
    }
    toml::table t;
    t.insert("ticks_per_beat", s->ticks_per_beat);
    t.insert("beats_per_measure", s->beats_per_measure);
    t.insert("mode", s->mode);
    t.insert("tempo", static_cast<double>(s->tempo));
    t.insert("tempo_changes", changes(s->tempo_changes));
    t.insert("voice", std::move(voices));
    put("sound/" + file, data); // the original
    put("sound/" + stem(file) + "_song.mid", song_midi(*s));
    put_toml("sound/" + stem(file) + "_song.toml", t,
             "The Ad Lib song " + file +
                 ". Notes are [note, ticks], note 0 a rest; the other tracks are\n"
                 "[tick, value]. Its instruments are names in an instrument bank.");
}

} // namespace starspeed::import::detail
