// A pack's music on the emulated MT-32: a MIDI file made ready (its tempo changes as times, its
// system-exclusive messages kept), played into a sink by the time of the audio rendered (not the
// game's ticks), and a cue's `mt32` source chosen only when the device in use has an MT-32. The
// synthesiser is a test double that writes down what it is sent and when; no ROM is read, except
// by the one test that names them (STARSPEED_MT32_ROMS) and skips without.
#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "audio/mt32_music.h"
#include "audio/mt32_roms.h"
#include "audio/mt32_synth.h"
#include "formats/modern/audio_read.h"
#include "formats/modern/midi.h"
#include "formats/modern/midi_read.h"
#include "formats/modern/wav.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace audio = starspeed::audio;
namespace core = starspeed::core;
namespace formats = starspeed::formats;

namespace {

using bytes = std::vector<std::uint8_t>;
constexpr std::int64_t second = 1'000'000'000;
constexpr std::int64_t tick = second / 70;

/// A synthesiser that writes down what it is sent: each byte with the time it came at (the sum of
/// the time it was advanced by), and the gain and flushes.
struct recorder final : audio::midi_sink {
    void write(std::uint8_t byte) override { stream.push_back({now, byte}); }
    void advance(std::chrono::nanoseconds time) override { now += time.count(); }
    void set_gain(double value) override { gains.push_back(value); }
    void flush() override { ++flushes; }
    std::int64_t now = 0;
    std::vector<std::pair<std::int64_t, std::uint8_t>> stream;
    std::vector<double> gains;
    int flushes = 0;

    /// The bytes sent from `from` on, without their times.
    bytes since(std::size_t from) const {
        bytes out;
        for (std::size_t i = from; i < stream.size(); ++i)
            out.push_back(stream[i].second);
        return out;
    }
};

/// The message that resets an MT-32, which a tune begins with.
const bytes reset{0xF0, 0x41, 0x10, 0x16, 0x12, 0x7F, 0x00, 0x00, 0x00, 0x01, 0xF7};

/// The 96 bytes that release every note of every channel.
bytes released() {
    bytes out;
    for (int channel = 0; channel < 16; ++channel)
        for (const int controller : {0x40, 0x7B})
            out.insert(out.end(), {static_cast<std::uint8_t>(0xB0 | channel),
                                   static_cast<std::uint8_t>(controller), 0});
    return out;
}

/// A song of 480 ticks to the quarter note: a program change and a note at the start, a tempo
/// change to half the speed at 480, the note ending at 960 and a controller at 1440.
formats::midi_file tempo_song() {
    formats::midi_track t;
    t.channel(0, 0xC0, 1, 5);
    t.channel(0, 0x90, 1, 60, 100);
    t.tempo(480, 1'000'000);
    t.channel(960, 0x80, 1, 60, 0);
    t.channel(1440, 0xB0, 1, 7, 90);
    const std::vector<formats::midi_track> tracks{t};
    auto read = formats::decode_midi(formats::encode_midi(480, tracks));
    EXPECT_TRUE(read) << read.error().message;
    return *read;
}

std::shared_ptr<const audio::mt32_song> song_of(const formats::midi_file& file) {
    auto made = audio::mt32_song::make(file);
    EXPECT_TRUE(made) << made.error().message;
    return std::make_shared<const audio::mt32_song>(std::move(*made));
}

TEST(mt32_song, turns_tempo_changes_into_times_and_keeps_the_messages_in_order) {
    const auto song = song_of(tempo_song());
    const auto items = song->items();
    ASSERT_EQ(items.size(), 4u);
    // 480 ticks at 120 beats a minute is half a second; after the change the next 960 take two.
    EXPECT_EQ(items[0].at, 0u);
    EXPECT_EQ(items[1].at, 0u);
    EXPECT_EQ(items[2].at, 500'000'000u + 1'000'000'000u);
    EXPECT_EQ(items[3].at, 500'000'000u + 2'000'000'000u);
    EXPECT_EQ(song->length(), 2'500'000'000u);
    EXPECT_EQ(bytes(song->bytes_of(items[0]).begin(), song->bytes_of(items[0]).end()),
              (bytes{0xC1, 5}));
    EXPECT_EQ(bytes(song->bytes_of(items[1]).begin(), song->bytes_of(items[1]).end()),
              (bytes{0x91, 60, 100}));
    EXPECT_EQ(bytes(song->bytes_of(items[2]).begin(), song->bytes_of(items[2]).end()),
              (bytes{0x81, 60, 0}));
    EXPECT_DOUBLE_EQ(song->facts().seconds, 2.5);
    EXPECT_EQ(song->facts().melodic, (std::vector<int>{2}));
}

TEST(mt32_song, merges_tracks_by_time_and_sends_system_messages_whole) {
    formats::midi_track a, b;
    a.channel(0, 0x90, 1, 60, 100);
    a.channel(480, 0x80, 1, 60, 0);
    b.channel(0, 0x99, 9, 36, 100);
    const bytes patch{0x41, 0x10, 0x16, 0x12, 0x10, 0x00, 0x16, 0x07, 0x63, 0xF7};
    b.system(240, patch);
    b.events.push_back({480, {0xF7, 0x01, 0x02}}); // (bytes sent as they are)
    const std::vector<formats::midi_track> tracks{a, b};
    const auto read = formats::decode_midi(formats::encode_midi(480, tracks));
    ASSERT_TRUE(read) << read.error().message;
    const auto song = song_of(*read);
    const auto items = song->items();
    ASSERT_EQ(items.size(), 5u);
    EXPECT_EQ(bytes(song->bytes_of(items[0]).begin(), song->bytes_of(items[0]).end()),
              (bytes{0x91, 60, 100})); // (track 0 first at one time)
    EXPECT_EQ(bytes(song->bytes_of(items[1]).begin(), song->bytes_of(items[1]).end()),
              (bytes{0x99, 36, 100}));
    bytes whole{0xF0};
    whole.insert(whole.end(), patch.begin(), patch.end());
    EXPECT_EQ(items[2].at, 250'000'000u);
    EXPECT_EQ(bytes(song->bytes_of(items[2]).begin(), song->bytes_of(items[2]).end()), whole);
    EXPECT_EQ(items[3].at, 500'000'000u); // (the note off, then the bytes of track 1)
    EXPECT_EQ(bytes(song->bytes_of(items[4]).begin(), song->bytes_of(items[4]).end()),
              (bytes{0x01, 0x02}));
    EXPECT_EQ(song->facts().system_messages, 2u);
    EXPECT_EQ(song->facts().longest_system, whole.size());
    EXPECT_EQ(song->facts().foreign_system, 0u);
    EXPECT_TRUE(song->facts().rhythm);
    EXPECT_TRUE(song->facts().sets_part_channels == false); // (address 10 00 16 is not the channels)
}

TEST(mt32_song, tells_what_is_not_an_mt32s_and_what_assigns_the_channels) {
    formats::midi_track t;
    t.system(0, bytes{0x7E, 0x7F, 0x09, 0x01, 0xF7}); // (a General MIDI reset)
    t.system(0, bytes{0x41, 0x10, 0x16, 0x12, 0x10, 0x00, 0x0D, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0x40, 0xF7});
    for (int channel = 0; channel < 16; ++channel)
        t.channel(10, 0x90, channel, 60, 100);
    const std::vector<formats::midi_track> tracks{t};
    const auto read = formats::decode_midi(formats::encode_midi(480, tracks));
    ASSERT_TRUE(read);
    const auto song = song_of(*read); // (kept: its facts are its own)
    const auto& f = song->facts();
    EXPECT_EQ(f.foreign_system, 1u);
    EXPECT_TRUE(f.sets_part_channels);
    EXPECT_EQ(f.melodic.size(), 15u); // (every channel but the tenth)
    EXPECT_TRUE(f.rhythm);
}

TEST(mt32_song, refuses_what_is_too_long_too_many_or_too_large_a_message) {
    // Ten minutes at 120 beats a minute is 1200 quarter notes: one tick more is refused.
    formats::midi_track longest;
    longest.channel(0, 0x90, 1, 60, 100);
    longest.channel(1200 * 480, 0x80, 1, 60, 0);
    std::vector<formats::midi_track> tracks{longest};
    auto read = formats::decode_midi(formats::encode_midi(480, tracks));
    ASSERT_TRUE(read);
    EXPECT_TRUE(audio::mt32_song::make(*read));
    tracks[0].channel(1200 * 480 + 1, 0x80, 1, 61, 0);
    read = formats::decode_midi(formats::encode_midi(480, tracks));
    ASSERT_TRUE(read);
    const auto late = audio::mt32_song::make(*read);
    ASSERT_FALSE(late);
    EXPECT_NE(late.error().message.find("ten minutes"), std::string::npos) << late.error().message;
    // A slow tempo makes few ticks long.
    formats::midi_track slow;
    slow.tempo(0, 0xFFFFFF);
    slow.channel(40, 0x80, 1, 60, 0);
    tracks = {slow};
    read = formats::decode_midi(formats::encode_midi(1, tracks));
    ASSERT_TRUE(read);
    EXPECT_FALSE(audio::mt32_song::make(*read));

    formats::midi_track crowded;
    for (std::size_t i = 0; i <= audio::most_mt32_events; ++i)
        crowded.channel(static_cast<std::uint32_t>(i / 1000), 0xB0, 0, 7, 100);
    tracks = {crowded};
    read = formats::decode_midi(formats::encode_midi(480, tracks));
    ASSERT_TRUE(read);
    EXPECT_FALSE(audio::mt32_song::make(*read));

    formats::midi_track big;
    bytes message(audio::longest_mt32_message, 1);
    message.back() = 0xF7;
    big.system(0, message); // (the F0 and the 32768 bytes after it are one too many)
    tracks = {big};
    read = formats::decode_midi(formats::encode_midi(480, tracks));
    ASSERT_TRUE(read);
    const auto too_large = audio::mt32_song::make(*read);
    ASSERT_FALSE(too_large);
    EXPECT_NE(too_large.error().message.find("system message"), std::string::npos);
    message.pop_back();
    tracks[0].events.clear();
    tracks[0].system(0, message);
    read = formats::decode_midi(formats::encode_midi(480, tracks));
    EXPECT_TRUE(audio::mt32_song::make(*read));
}

TEST(mt32_tune, sends_each_message_at_its_own_time_whatever_the_size_of_the_steps) {
    const auto song = song_of(tempo_song());
    for (const std::int64_t step : {tick, second / 10, std::int64_t{3'000'000}}) {
        recorder sink;
        audio::mt32_tune tune;
        tune.start(sink, song, false, 1.0);
        EXPECT_EQ(sink.since(0), reset); // (a tune begins with the synthesiser reset)
        EXPECT_EQ(sink.flushes, 1);
        EXPECT_EQ(sink.gains, (std::vector<double>{1.0}));
        const auto before = sink.stream.size();
        std::int64_t played = 0;
        while (played < 3 * second) {
            tune.run(sink, std::chrono::nanoseconds(step));
            played += step;
        }
        EXPECT_EQ(sink.now, played); // (the synthesiser was advanced by exactly the time that passed)
        // The program change and note at the start, the note off at 1.5 s, the controller at 2.5 s,
        // and at 2.5 s the end: everything released.
        ASSERT_GT(sink.stream.size(), before + 11);
        const auto at = [&](std::size_t i) { return sink.stream[before + i].first; };
        EXPECT_EQ(at(0), 0);
        EXPECT_EQ(sink.since(before).size(), 2u + 3u + 3u + 3u + 96u);
        const auto sent = sink.since(before);
        EXPECT_EQ(bytes(sent.begin(), sent.begin() + 5), (bytes{0xC1, 5, 0x91, 60, 100}));
        EXPECT_EQ(at(5), 1'500'000'000);
        EXPECT_EQ(at(8), 2'500'000'000);
        EXPECT_EQ(at(11), 2'500'000'000);
        EXPECT_FALSE(tune.playing());
        const auto tail = sink.since(before + 11);
        EXPECT_EQ(tail, released());
    }
}

TEST(mt32_tune, loops_the_whole_song_from_its_first_event_at_its_end) {
    formats::midi_track t;
    t.channel(0, 0x90, 1, 60, 100);
    t.channel(240, 0x80, 1, 60, 0);
    const std::vector<formats::midi_track> tracks{t};
    const auto read = formats::decode_midi(formats::encode_midi(480, tracks, 480)); // (one second)
    ASSERT_TRUE(read);
    const auto song = song_of(*read);
    EXPECT_EQ(song->length(), 500'000'000u);
    recorder sink;
    audio::mt32_tune tune;
    tune.start(sink, song, true, 0.5);
    EXPECT_EQ(sink.gains, (std::vector<double>{0.5}));
    const auto before = sink.stream.size();
    for (int i = 0; i < 70; ++i)
        tune.run(sink, std::chrono::nanoseconds(tick));
    EXPECT_TRUE(tune.playing());
    // Every pass: note on at its start, note off a quarter second on, everything released at 0.5 s.
    std::vector<std::int64_t> note_ons;
    for (std::size_t i = before; i < sink.stream.size(); ++i)
        if (sink.stream[i].second == 0x91)
            note_ons.push_back(sink.stream[i].first);
    EXPECT_EQ(note_ons, (std::vector<std::int64_t>{0, 500'000'000}));
    EXPECT_EQ(sink.now, 70 * tick);
}

TEST(mt32_tune, a_stop_releases_the_notes_and_drops_what_was_rendered_ahead) {
    const auto song = song_of(tempo_song());
    recorder sink;
    audio::mt32_tune tune;
    tune.start(sink, song, true, 1.0);
    tune.run(sink, std::chrono::nanoseconds(tick));
    const auto before = sink.stream.size();
    const int flushes = sink.flushes;
    tune.stop(sink);
    EXPECT_FALSE(tune.playing());
    EXPECT_EQ(sink.since(before), released());
    EXPECT_EQ(sink.flushes, flushes + 1);
    // Stopped, time still passes for the synthesiser and nothing more is sent.
    const auto after = sink.stream.size();
    tune.run(sink, std::chrono::nanoseconds(tick));
    EXPECT_EQ(sink.stream.size(), after);
    EXPECT_EQ(sink.now, 2 * tick);
}

TEST(mt32_tune, a_fade_lowers_the_gain_over_its_time_and_then_stops) {
    const auto song = song_of(tempo_song());
    recorder sink;
    audio::mt32_tune tune;
    tune.start(sink, song, true, 0.8);
    tune.fade(std::chrono::seconds(1));
    tune.fade(std::chrono::seconds(10)); // (a fade under way goes on as it was)
    sink.gains.clear();
    for (int i = 0; i < 20; ++i)
        tune.run(sink, std::chrono::nanoseconds(second / 20));
    ASSERT_GE(sink.gains.size(), 3u);
    EXPECT_NEAR(sink.gains.front(), 0.8 * 19 / 20, 1e-9);
    EXPECT_TRUE(std::is_sorted(sink.gains.rbegin(), sink.gains.rend()));
    EXPECT_FALSE(tune.playing()); // (at the end of the second)
}

// --- the cue map and the player -------------------------------------------------------------

audio::cue_map map_of(std::string_view text) {
    auto map = audio::cue_map::parse(text);
    EXPECT_TRUE(map) << map.error().message;
    return map ? std::move(*map) : audio::cue_map{};
}

TEST(cue_map, reads_an_mt32_source_with_the_keys_of_the_other_kinds) {
    const auto map = map_of(R"({"cues": {
        "music.title": {"sources": [
            {"mt32": "music/title.mid", "loop": true, "length_ticks": 600},
            {"recording": "audio/title.ogg"}, {"midi": "music/title.mid"}]}}})");
    const auto* title = map.find("music.title");
    ASSERT_NE(title, nullptr);
    ASSERT_EQ(title->sources.size(), 3u);
    const auto& m = std::get<audio::mt32_source>(title->sources[0]);
    EXPECT_EQ(m.file, "music/title.mid");
    EXPECT_TRUE(m.loop);
    EXPECT_EQ(m.length_ticks, 600u);
    EXPECT_TRUE(map.has_mt32_music());
    EXPECT_FALSE(map_of(R"({"cues": {"music.a": {"sources": [{"midi": "a.mid"}]}}})").has_mt32_music());
    // (A MIDI file plays with no device of an original's; a tune for the MT-32 alone does not.)
    EXPECT_TRUE(map_of(R"({"cues": {"music.a": {"sources": [{"midi": "a.mid"}]}}})").has_files());
    EXPECT_FALSE(map_of(R"({"cues": {"music.a": {"sources": [{"mt32": "a.mid"}]}}})").has_files());
}

TEST(cue_map, refuses_an_mt32_source_that_is_not_of_that_form) {
    const auto refused = [](std::string_view source, std::string_view cue = "music.a") {
        const auto map = audio::cue_map::parse(R"({"cues": {")" + std::string(cue) +
                                               R"(": {"sources": [)" + std::string(source) +
                                               "]}}}");
        return map ? std::string() : map.error().message;
    };
    EXPECT_NE(refused(R"({"mt32": "a.wav"})").find("MIDI file"), std::string::npos);
    EXPECT_NE(refused(R"({"mt32": "../a.mid"})").find("path"), std::string::npos);
    EXPECT_NE(refused(R"({"mt32": "a.mid", "loop_start_ms": 5})").find("loop_start_ms"),
              std::string::npos);
    EXPECT_NE(refused(R"({"mt32": "a.mid", "midi": "a.mid"})").find("one of"), std::string::npos);
    EXPECT_NE(refused(R"({"mt32": "a.mid", "loop": 1})").find("true or false"), std::string::npos);
    EXPECT_NE(refused(R"({"mt32": "a.mid", "length_ticks": -1})").find("length_ticks"),
              std::string::npos);
    // It plays a tune: an effect cannot have one.
    EXPECT_NE(refused(R"({"mt32": "a.mid"})", "effect.a").find("effect"), std::string::npos);
    EXPECT_EQ(refused(R"({"mt32": "a.mid"})", "control.a"), "");
    // A closing tune needs the length of each of its sources, this one's too.
    const auto closing = audio::cue_map::parse(
        R"({"cues": {"music.end": {"closing": true, "sources": [{"mt32": "a.mid"}]}}})");
    ASSERT_FALSE(closing);
    EXPECT_NE(closing.error().message.find("length_ticks"), std::string::npos);
}

/// A sound device: a name, and the player of tunes of an MT-32 if it has one.
struct fake_device final : audio::sound_driver {
    explicit fake_device(std::string name, audio::mt32_music_player* music = nullptr)
        : name(std::move(name)), music(music) {}
    void play(int effect, int argument) override { played.push_back({effect, argument}); }
    void stop() override { ++stops; }
    void tick() override { ++ticks; }
    std::string_view device() const override { return name; }
    audio::mt32_music_player* mt32_music() override { return music; }
    std::string name;
    audio::mt32_music_player* music;
    std::vector<std::pair<int, int>> played;
    int stops = 0, ticks = 0;
};

/// Files in memory, as a game's are read.
struct game_files {
    std::map<std::string, core::byte_vector, std::less<>> held;
    int reads = 0;
    audio::cue_player::file_reader reader() {
        return [this](std::string_view path) -> core::result<core::byte_vector> {
            ++reads;
            const auto at = held.find(path);
            if (at == held.end())
                return core::fail(core::errc::not_found, "no such file");
            return at->second;
        };
    }
};

/// The song of a note, heard for a second, as a MIDI file.
core::byte_vector note_file() {
    formats::midi_track t;
    t.channel(0, 0xC0, 1, 3);
    t.channel(0, 0x90, 1, 60, 100);
    t.channel(240, 0x80, 1, 60, 0);
    const std::vector<formats::midi_track> tracks{t};
    return formats::encode_midi(480, tracks, 480);
}

constexpr auto tunes = R"({"cues": {
    "music.title": {"sources": [{"mt32": "music/title.mid", "loop": true},
                                {"recording": "audio/title.wav", "loop": true},
                                {"driver": "any", "effect": 1}]},
    "music.end": {"closing": true, "volume": 0.5,
                  "sources": [{"mt32": "music/title.mid", "length_ticks": 7},
                              {"recording": "audio/title.wav", "length_ticks": 7}]},
    "control.silence": {"sources": [{"driver": "any", "effect": 2}]},
    "control.fade": {"when_recorded": "fade_out", "sources": [{"driver": "any", "effect": 3}]},
    "control.stop": {"sources": [{"driver": "any", "effect": 4}]},
    "music.other": {"sources": [{"driver": "any", "effect": 9}]},
    "music.recorded": {"sources": [{"recording": "audio/title.wav"}]}
}})";

/// What a player is made of, for these tests.
struct rig {
    explicit rig(std::string_view cues = tunes) : map(map_of(cues)) {
        files.held["music/title.mid"] = note_file();
        files.held["audio/title.wav"] = formats::encode_wav(std::vector<std::int16_t>(2000, 700), 1000);
        player = std::make_unique<audio::cue_player>(map, device);
        player->play_recordings(mixed, files.reader());
        player->play_mt32(files.reader());
        player->set_music_off("control.silence");
        player->set_stop("control.stop");
        player->on_trouble([this](std::string_view what) { trouble.emplace_back(what); });
    }
    /// `n` ticks of the game, and as much audio as they take (the audio side's own time).
    void ticks(int n) {
        for (int i = 0; i < n; ++i) {
            player->tick();
            heard(tick);
        }
    }
    /// Audio is rendered for this long, in pieces of the size of a buffer.
    void heard(std::int64_t ns) {
        constexpr std::int64_t buffer = second / 100;
        for (; ns > 0; ns -= buffer)
            if (auto* m = device.music)
                m->run(std::chrono::nanoseconds(std::min(ns, buffer)));
    }
    audio::cue_map map;
    recorder synth;
    audio::mt32_music_player music{synth};
    fake_device device{"mt32", &music};
    audio::mixer mixed;
    game_files files;
    std::vector<std::string> trouble;
    std::unique_ptr<audio::cue_player> player;
};

TEST(cue_player, without_an_mt32_the_mt32_source_is_skipped_for_the_next_one) {
    rig r;
    r.device.music = nullptr;
    r.device.name = "software"; // (a device that has none)
    r.player->play("music.title");
    EXPECT_TRUE(r.mixed.music_playing()); // (the recording)
    EXPECT_TRUE(r.synth.stream.empty());
    EXPECT_TRUE(r.trouble.empty()); // (it was skipped without a word)
    EXPECT_EQ(r.files.reads, 1);    // (and its file was not read)
    r.ticks(5);
    EXPECT_TRUE(r.synth.stream.empty());
    EXPECT_EQ(r.synth.now, 0);

    // With no recording either, the driver's own source plays.
    rig d;
    d.device.music = nullptr;
    d.files.held.erase("audio/title.wav");
    d.player->play("music.title");
    EXPECT_EQ(d.device.played, (std::vector<std::pair<int, int>>{{1, 0}}));
    ASSERT_EQ(d.trouble.size(), 1u); // (the recording's file is missing)
}

constexpr std::int64_t look_ahead = 30'000'000; // (the synthesiser is kept this far ahead)

TEST(cue_player, on_an_mt32_the_file_is_sent_in_order_and_time_by_the_audio) {
    rig r;
    r.player->play("music.title");
    EXPECT_FALSE(r.mixed.music_playing()); // (the recording was not chosen)
    EXPECT_TRUE(r.device.played.empty());
    // The program change and the note at the very start are sent at once, with no time passing.
    EXPECT_EQ(r.synth.since(0), [] {
        auto out = reset;
        out.insert(out.end(), {0xC1, 3, 0x91, 60, 100});
        return out;
    }());
    EXPECT_EQ(r.synth.stream[reset.size()].first, 0);
    EXPECT_EQ(r.synth.now, 0); // (nothing is rendered by the start)
    r.ticks(34); // (a quarter of a second is 17.5 ticks, the note ends at its own time)
    std::int64_t off_at = -1;
    for (const auto& [at, byte] : r.synth.stream)
        if (byte == 0x81)
            off_at = at;
    EXPECT_EQ(off_at, 250'000'000);
    EXPECT_EQ(r.synth.now, 34 * tick);
    EXPECT_EQ(r.files.reads, 1); // (the song, read once: it is kept; the recording is not read)
    r.player->play("music.title");
    EXPECT_EQ(r.files.reads, 1);
}

TEST(cue_player, a_looping_tune_starts_again_at_its_end_and_a_closing_one_ends_at_its_length) {
    rig r;
    r.player->play("music.title");
    r.ticks(2 * 35 + 1); // (the song is half a second: 35 ticks, so it starts at 0, 0.5 and 1 s)
    int starts = 0;
    for (const auto& [at, byte] : r.synth.stream)
        starts += byte == 0xC1 ? 1 : 0;
    EXPECT_EQ(starts, 3);
    EXPECT_EQ(r.synth.now, (2 * 35 + 1) * tick);

    // A closing tune: the game waits for 7 ticks, however long the song is.
    rig e;
    e.player->play("music.end");
    EXPECT_EQ(e.synth.gains.back(), 0.5); // (the cue's volume)
    EXPECT_FALSE(e.player->closing_tune_done());
    e.ticks(6);
    EXPECT_FALSE(e.player->closing_tune_done());
    e.ticks(1);
    EXPECT_TRUE(e.player->closing_tune_done());
}

TEST(cue_player, a_song_that_ends_releases_its_notes_and_the_synthesiser_plays_on_a_while) {
    rig e;
    e.player->play("music.end"); // (it does not loop: the song is half a second, 35 ticks)
    e.ticks(36);
    EXPECT_EQ(e.synth.since(e.synth.stream.size() - 96), released());
    const auto sent = e.synth.stream.size();
    e.ticks(70);
    EXPECT_EQ(e.synth.stream.size(), sent);    // (nothing more is sent)
    EXPECT_EQ(e.synth.now, 106 * tick); // (but time goes on, for what rings)
    // After three seconds it is left alone.
    e.ticks(300);
    const auto then = e.synth.now;
    e.ticks(10);
    EXPECT_EQ(e.synth.now, then);
}

TEST(cue_player, another_tune_the_silencing_cue_the_stop_and_the_music_switch_end_it) {
    // Another tune, from the driver or a recording, takes its place.
    for (const char* other : {"music.other", "music.recorded"}) {
        rig a;
        a.player->play("music.title");
        a.ticks(1);
        a.player->play(other);
        EXPECT_EQ(a.synth.since(a.synth.stream.size() - 96), released()) << other;
        const auto then = a.synth.stream.size();
        a.ticks(5);
        EXPECT_EQ(a.synth.stream.size(), then) << other;
    }

    for (const char* ending : {"control.silence", "control.stop"}) {
        rig r;
        r.player->play("music.title");
        r.ticks(1);
        r.player->play(ending);
        EXPECT_EQ(r.synth.since(r.synth.stream.size() - 96), released()) << ending;
        const auto then = r.synth.stream.size();
        r.ticks(5);
        EXPECT_EQ(r.synth.stream.size(), then) << ending;
    }

    rig s;
    s.player->play("music.title");
    s.ticks(1);
    s.player->set_enabled(false, true);
    EXPECT_EQ(s.synth.since(s.synth.stream.size() - 96), released());
    const auto before = s.synth.stream.size();
    s.player->play("music.title"); // (with the music off nothing starts, as with a recording)
    s.ticks(3);
    EXPECT_EQ(s.synth.stream.size(), before);
    EXPECT_FALSE(s.mixed.music_playing());
    s.player->set_enabled(true, true);
    s.player->play("music.title");
    EXPECT_GT(s.synth.stream.size(), before);
}

TEST(cue_player, a_fade_control_cue_fades_the_tune_out_over_a_second) {
    rig r;
    r.player->play("music.title");
    r.ticks(1);
    r.player->play("control.fade");
    r.synth.gains.clear();
    r.ticks(80);
    ASSERT_FALSE(r.synth.gains.empty());
    EXPECT_LT(r.synth.gains.front(), 1.0);
    EXPECT_TRUE(std::is_sorted(r.synth.gains.rbegin(), r.synth.gains.rend()));
    const auto then = r.synth.stream.size();
    r.ticks(5);
    EXPECT_EQ(r.synth.stream.size(), then); // (it is over)
}

TEST(cue_player, a_changed_device_ends_the_tune_and_the_cue_is_chosen_again_when_next_asked_for) {
    rig r;
    recorder second_synth;
    audio::mt32_music_player second_music(second_synth);
    r.player->play("music.title");
    r.ticks(2);
    const auto sent = r.synth.stream.size();
    // The player chose another MT-32 (other ROMs): the old one is gone, the new one is silent.
    r.device.music = &second_music;
    r.ticks(5);
    EXPECT_EQ(r.synth.stream.size(), sent);
    EXPECT_TRUE(second_synth.stream.empty());
    // The next time the cue is asked for, it plays on the new one.
    r.player->play("music.title");
    ASSERT_GT(second_synth.stream.size(), reset.size());
    const auto begun = second_synth.since(0);
    EXPECT_EQ(bytes(begun.begin(), begun.begin() + 11), reset);
    r.ticks(1);
    // And on a device with none, the tune is let go with no word sent to anything.
    r.device.music = nullptr;
    r.ticks(2);
    EXPECT_FALSE(r.mixed.music_playing());
    const auto now = second_synth.stream.size();
    r.ticks(5);
    EXPECT_EQ(second_synth.stream.size(), now);
}

TEST(cue_player, a_file_that_is_no_midi_file_is_told_once_and_the_next_source_plays) {
    rig r;
    r.files.held["music/title.mid"] = core::byte_vector{'n', 'o', 'p', 'e'};
    r.player->play("music.title");
    r.player->play("music.title");
    EXPECT_TRUE(r.mixed.music_playing());
    EXPECT_TRUE(r.synth.stream.empty());
    ASSERT_EQ(r.trouble.size(), 1u);
    EXPECT_NE(r.trouble[0].find("music/title.mid"), std::string::npos) << r.trouble[0];
    EXPECT_NE(r.trouble[0].find("MIDI"), std::string::npos) << r.trouble[0];
    // A missing file is told the same way.
    rig m;
    m.files.held.erase("music/title.mid");
    m.player->play("music.title");
    EXPECT_TRUE(m.mixed.music_playing());
    ASSERT_EQ(m.trouble.size(), 1u);
}

TEST(cue_player, an_original_drivers_device_has_no_mt32_for_sources_so_nothing_changes_for_it) {
    // A driver of the original games sends to its own synthesiser and says nothing of one here.
    fake_device original("mt32");
    const auto map = map_of(tunes);
    audio::cue_player player(map, original);
    player.play_mt32(
        [](std::string_view) -> core::result<core::byte_vector> { return note_file(); });
    player.play("music.title");
    EXPECT_EQ(original.played, (std::vector<std::pair<int, int>>{{1, 0}}));
    player.tick();
    EXPECT_EQ(original.ticks, 1);
}

// --- the time of the tune is the audio's ------------------------------------------------------

TEST(mt32_music_player, keeps_the_times_of_the_file_whatever_the_size_of_the_pieces_of_audio) {
    for (const std::int64_t piece : {second / 100, std::int64_t{21'333'333}, std::int64_t{3'000'000}}) {
        recorder sink;
        audio::mt32_music_player player(sink);
        player.start(song_of(tempo_song()), false, 1.0);
        for (std::int64_t heard = 0; heard < 4 * second; heard += piece)
            player.run(std::chrono::nanoseconds(piece));
        std::vector<std::int64_t> at;
        for (const auto& [time, byte] : sink.stream)
            if (byte == 0x81 || byte == 0xB1)
                at.push_back(time);
        // (The note off at 1.5 s and the controller at 2.5 s, as the file has them.)
        ASSERT_GE(at.size(), 2u);
        EXPECT_EQ(at[0], 1'500'000'000) << piece;
        EXPECT_EQ(at[1], 2'500'000'000) << piece;
    }
}

TEST(mt32_music_player, frames_give_exact_time_at_any_rate_and_size) {
    formats::midi_track t;
    t.channel(0, 0x90, 1, 60, 100);
    t.channel(240, 0x80, 1, 60, 0);
    const std::vector<formats::midi_track> tracks{t};
    const auto read = formats::decode_midi(formats::encode_midi(480, tracks, 480));
    ASSERT_TRUE(read);
    for (const auto& [rate, frames] :
         {std::pair{44100, 441}, std::pair{48000, 1000}, std::pair{22050, 333}}) {
        recorder sink;
        audio::mt32_music_player player(sink);
        player.start(song_of(*read), true, 1.0);
        std::int64_t total = 0;
        for (int i = 0; i < 400; ++i, total += frames)
            player.run_frames(static_cast<std::size_t>(frames), rate);
        // (What was heard is whole frames of the rate; the sink was advanced by that time and the
        // look-ahead, to within a nanosecond a frame's rounding.)
        const auto heard = total * second / rate;
        EXPECT_NEAR(static_cast<double>(sink.now), static_cast<double>(heard + look_ahead), 1.0)
            << rate;
    }
}

TEST(cue_player, a_stall_of_the_game_leaves_no_gap_and_a_slow_game_does_not_slow_the_music) {
    // The game stops ticking for half a second (and then ticks in a burst) while the audio goes
    // on: the notes come at the times of the file in the audio's time.
    rig r;
    r.files.held["music/title.mid"] = [] {
        formats::midi_track t;
        t.channel(0, 0x90, 1, 60, 100);
        t.channel(480, 0x80, 1, 60, 0);   // 0.5 s
        t.channel(960, 0x90, 1, 64, 100); // 1.0 s
        t.channel(1440, 0x80, 1, 64, 0);  // 1.5 s
        const std::vector<formats::midi_track> tracks{t};
        return formats::encode_midi(480, tracks, 1440 * 2);
    }();
    r.player->play("music.end"); // (it does not loop)
    r.heard(second / 4);         // the game is stalled: no tick for the next half second
    r.heard(second / 4);
    for (int i = 0; i < 35; ++i)
        r.player->tick(); // (a burst of ticks: it moves nothing of the music)
    const auto after_burst = r.synth.now;
    r.player->tick();
    EXPECT_EQ(r.synth.now, after_burst);
    r.heard(2 * second);
    std::vector<std::pair<std::int64_t, int>> events;
    for (const auto& [at, byte] : r.synth.stream)
        if (byte == 0x91 || byte == 0x81)
            events.push_back({at, byte});
    ASSERT_GE(events.size(), 4u);
    EXPECT_EQ(events[0], (std::pair<std::int64_t, int>{0, 0x91}));
    EXPECT_EQ(events[1], (std::pair<std::int64_t, int>{500'000'000, 0x81}));
    EXPECT_EQ(events[2], (std::pair<std::int64_t, int>{1'000'000'000, 0x91}));
    EXPECT_EQ(events[3], (std::pair<std::int64_t, int>{1'500'000'000, 0x81}));

    // A game that runs slow, a tick for each four of its time, does not change them.
    rig q;
    q.files.held["music/title.mid"] = r.files.held["music/title.mid"];
    q.player->play("music.end");
    for (int i = 0; i < 40; ++i) {
        q.player->tick();
        q.heard(4 * tick);
    }
    std::vector<std::int64_t> times;
    for (const auto& [at, byte] : q.synth.stream)
        if (byte == 0x91 || byte == 0x81)
            times.push_back(at);
    EXPECT_EQ(times, (std::vector<std::int64_t>{0, 500'000'000, 1'000'000'000, 1'500'000'000}));
}

TEST(cue_player, a_fade_out_control_cue_fades_a_tune_on_the_mt32_when_it_has_a_recording_source) {
    rig r(R"({"cues": {
        "music.title": {"sources": [{"mt32": "music/title.mid", "loop": true}]},
        "control.fade": {"when_recorded": "fade_out", "sources": [{"recording": "audio/title.wav"}]}
    }})");
    r.player->play("music.title");
    r.ticks(1);
    r.player->play("control.fade");
    r.synth.gains.clear();
    r.ticks(80);
    ASSERT_FALSE(r.synth.gains.empty());
    EXPECT_LT(r.synth.gains.front(), 1.0);
    EXPECT_FALSE(r.music.playing()); // (it faded out and stopped)
}

// --- a loop that is too short ---------------------------------------------------------------------

TEST(mt32_tune, a_looping_song_a_nanosecond_long_starts_over_at_most_twice_in_any_time) {
    formats::midi_track t;
    t.tempo(0, 1); // a microsecond to the quarter note, at 32767 ticks to it: 33 ticks are 1 ns
    t.channel(0, 0x90, 1, 60, 100);
    const std::vector<formats::midi_track> tracks{t};
    const auto read = formats::decode_midi(formats::encode_midi(32767, tracks, 33));
    ASSERT_TRUE(read);
    const auto song = song_of(*read);
    EXPECT_LT(song->length(), 2u);
    recorder sink;
    audio::mt32_tune tune;
    tune.start(sink, song, true, 1.0);
    tune.run(sink, std::chrono::seconds(10));
    EXPECT_LT(sink.stream.size(), 100u);
    EXPECT_EQ(sink.now, 10 * second);
    EXPECT_TRUE(tune.playing());

    // And a song of 3 ms, in a tick of 14 ms: a pass or two, not five.
    formats::midi_track u;
    u.channel(0, 0x90, 1, 60, 100);
    u.channel(3, 0x80, 1, 60, 0);
    const std::vector<formats::midi_track> shorter{u};
    const auto small = formats::decode_midi(formats::encode_midi(1000, shorter, 6)); // 3 ms
    ASSERT_TRUE(small);
    recorder other;
    audio::mt32_tune again;
    again.start(other, song_of(*small), true, 1.0);
    const auto before = other.stream.size();
    again.run(other, std::chrono::nanoseconds(tick));
    std::size_t starts = 0;
    for (std::size_t i = before; i < other.stream.size(); ++i)
        starts += other.stream[i].second == 0x91 ? 1 : 0;
    EXPECT_LE(starts, 3u);
    EXPECT_EQ(other.now, tick);
}

TEST(cue_player, a_looping_file_that_is_too_short_is_refused_and_told_once) {
    rig r;
    formats::midi_track t;
    t.channel(0, 0x90, 1, 60, 100);
    t.channel(10, 0x80, 1, 60, 0);
    const std::vector<formats::midi_track> tracks{t};
    r.files.held["music/title.mid"] = formats::encode_midi(480, tracks, 100); // 100 ticks: 104 ms
    r.player->play("music.title");
    r.player->play("music.title");
    EXPECT_TRUE(r.mixed.music_playing()); // (the next source, the recording, plays)
    EXPECT_TRUE(r.synth.stream.empty());
    ASSERT_EQ(r.trouble.size(), 1u);
    EXPECT_NE(r.trouble[0].find("250 ms"), std::string::npos) << r.trouble[0];
    // Played once (not looping) it is as long as it is.
    r.player->play("music.end");
    EXPECT_FALSE(r.synth.stream.empty());
}

// --- on the real synthesiser ----------------------------------------------------------------------

TEST(cue_player, on_the_real_synthesiser_the_first_note_of_the_next_pass_comes_at_the_loop_point) {
    const char* named = std::getenv("STARSPEED_MT32_ROMS");
    if (!named || !*named || !audio::mt32_available())
        GTEST_SKIP() << "STARSPEED_MT32_ROMS is not set";
    const std::vector<std::filesystem::path> folders{named};
    const auto roms = audio::find_mt32_roms(folders);
    ASSERT_TRUE(roms);
    constexpr int rate = 32000;

    // One second: a note at the start that ends at 0.1 s, then a rest to the seam.
    formats::midi_track t;
    t.channel(0, 0xC0, 2, 0);
    t.channel(0, 0x90, 2, 60, 110);
    t.channel(96, 0x80, 2, 60, 0);
    const std::vector<formats::midi_track> tracks{t};
    const auto file = formats::encode_midi(480, tracks, 960);

    // The cue plays on the real synthesiser through the cue player and the audio source, three
    // seconds pulled in pieces of 512 frames. (`loop` off plays the file once: the same pass one,
    // with the notes released at its end, and the tail ringing on.)
    const auto render = [&](bool loop) {
        std::string error;
        std::shared_ptr<audio::mt32_synth> synth = audio::mt32_synth::create(*roms, rate, error);
        EXPECT_TRUE(synth) << error;
        auto source = std::make_shared<audio::mt32_music_source>(synth);
        audio::mt32_music_driver driver(source);
        const auto map = map_of(loop ? R"({"cues": {"music.title": {"sources": [{"mt32": "a.mid", "loop": true}]}}})"
                                     : R"({"cues": {"music.title": {"sources": [{"mt32": "a.mid"}]}}})");
        audio::cue_player player(map, driver);
        player.play_mt32([&](std::string_view) -> core::result<core::byte_vector> { return file; });
        player.play("music.title");
        std::vector<std::int16_t> out(static_cast<std::size_t>(rate) * 2 * 3, 0);
        for (std::size_t at = 0; at < out.size(); at += 512 * 2)
            source->render(std::span<std::int16_t>(out).subspan(
                               at, std::min<std::size_t>(512 * 2, out.size() - at)),
                           rate);
        return out;
    };
    const auto looped = render(true);
    const auto once = render(false);

    // The first millisecond from `from` seconds whose samples reach `level` (in what `a` has, less
    // what `b` has when it is given): -1 if none does.
    const auto onset = [&](const std::vector<std::int16_t>& a, const std::vector<std::int16_t>* b,
                           double from, int level) -> double {
        const int step = rate / 1000;
        for (std::size_t ms = static_cast<std::size_t>(from * 1000); ms * step * 2 + step * 2 <= a.size(); ++ms) {
            int peak = 0;
            for (std::size_t i = 0; i < static_cast<std::size_t>(step) * 2; ++i) {
                const auto at = ms * static_cast<std::size_t>(step) * 2 + i;
                peak = std::max(peak, std::abs(static_cast<int>(a[at]) - (b ? static_cast<int>((*b)[at]) : 0)));
            }
            if (peak >= level)
                return static_cast<double>(ms) / 1000.0;
        }
        return -1;
    };
    // Pass one: when the first note is first heard, after the start.
    const double first = onset(once, nullptr, 0, 100);
    ASSERT_GE(first, 0);
    ASSERT_LT(first, 0.1);
    // Until the seam the two renders are the same pass and sound alike (the same note, the same
    // tail); what the looped one has beyond the other from the seam on is the next pass's note,
    // and nothing else, so its first millisecond is when that note is first heard.
    EXPECT_GE(onset(looped, &once, 0.0, 20), 1.0) << "the renders differ before the seam";
    const double second_pass = onset(looped, &once, 1.0, 100);
    ASSERT_GE(second_pass, 0);
    EXPECT_NEAR(second_pass - 1.0, first, 0.0011);
}

// --- the audio side brings the synthesiser ahead, and the start renders nothing ---------------------

TEST(mt32_music_player, a_start_renders_nothing_and_the_next_audio_brings_the_synthesiser_ahead) {
    recorder sink;
    audio::mt32_music_player player(sink);
    player.start(song_of(tempo_song()), true, 1.0);
    EXPECT_EQ(sink.now, 0); // (nothing is rendered by the start: the game's thread does not wait)
    // The first piece of audio is advanced by its own time and the look-ahead...
    player.run_frames(480, 48000); // (10 ms)
    EXPECT_EQ(sink.now, 10'000'000 + look_ahead);
    // ...and each one after by its own, so that the lead stays.
    player.run_frames(480, 48000);
    EXPECT_EQ(sink.now, 20'000'000 + look_ahead);
    // A new start drops what was rendered ahead (it is flushed): the lead is brought back.
    const auto before = sink.now;
    player.start(song_of(tempo_song()), true, 1.0);
    EXPECT_EQ(sink.now, before);
    player.run_frames(480, 48000);
    EXPECT_EQ(sink.now, before + 10'000'000 + look_ahead);
    // Stopped, and with nothing ringing, no time passes for the synthesiser.
    player.stop();
    player.run_frames(480, 48000);
    EXPECT_EQ(sink.now, before + 10'000'000 + look_ahead);
}

// --- what a loop restores ---------------------------------------------------------------------------

TEST(mt32_tune, a_loops_seam_resets_the_controllers_and_sends_the_setup_again) {
    formats::midi_track t;
    t.channel(0, 0xC0, 1, 5);         // a program change at 0: sent again by the pass itself
    t.channel(48, 0xB0, 1, 7, 100);   // volume, after the start and before the first note
    t.channel(96, 0x90, 1, 60, 100);  // the first note
    t.channel(200, 0xB0, 1, 7, 20);   // a fade, after it
    t.channel(300, 0xE0, 1, 0, 0);    // pitch bend, after it
    t.channel(400, 0x80, 1, 60, 0);
    t.system(100, std::vector<std::uint8_t>{0x7E, 0x7F, 0x09, 0x01, 0xF7});
    const std::vector<formats::midi_track> tracks{t};
    const auto read = formats::decode_midi(formats::encode_midi(480, tracks, 960)); // one second
    ASSERT_TRUE(read);
    const auto song = song_of(*read);
    ASSERT_EQ(song->setup().size(), 1u);
    EXPECT_EQ(song->note_channels(), 1u << 1);

    recorder sink;
    audio::mt32_tune tune;
    tune.start(sink, song, true, 1.0);
    tune.run(sink, std::chrono::nanoseconds(second)); // exactly one pass: the seam is at its end
    // What is sent at the seam, at its time (1 s): reset all controllers and the bend centred on
    // the channel that has notes, then the volume it was set to before its first note. The
    // system-exclusive message is not sent again.
    bytes at_seam;
    for (const auto& [time, byte] : sink.stream)
        if (time == second)
            at_seam.push_back(byte);
    const bytes expected{0xB1, 0x79, 0, 0xE1, 0x00, 0x40, 0xB1, 7, 100,
                         // (and then the start of the next pass: the program change)
                         0xC1, 5};
    EXPECT_EQ(at_seam, expected);
}

// --- the audio's thread -------------------------------------------------------------------------------

TEST(mt32_music_player, a_start_between_pieces_of_audio_costs_one_piece_not_the_lead) {
    // A start can come between a callback's `run_frames` and its drain; the next piece brings the
    // lead back to what it was, and it is never more than `look_ahead`.
    recorder sink;
    audio::mt32_music_player player(sink);
    player.start(song_of(tempo_song()), true, 1.0);
    for (int i = 0; i < 5; ++i) {
        player.run_frames(2048, 48000); // (a long callback)
        player.start(song_of(tempo_song()), true, 1.0);
    }
    const auto before = sink.now;
    player.run_frames(2048, 48000);
    EXPECT_NEAR(static_cast<double>(sink.now - before),
                static_cast<double>(static_cast<std::int64_t>(2048) * second / 48000 + look_ahead), 1.0);
}

} // namespace
