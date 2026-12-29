// Cues played from recordings and MIDI files, mixed over a driver's sound.
#include "audio/cue_map.h"
#include "audio/midi_render.h"
#include "audio/mixer.h"
#include "audio/soundfont_check.h"
#include "formats/modern/midi.h"
#include "formats/modern/midi_read.h"
#include "formats/modern/wav.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace audio = starspeed::audio;
namespace core = starspeed::core;
namespace formats = starspeed::formats;

namespace {

/// A source that renders one value everywhere (a driver's synthesiser).
struct steady final : audio::audio_source {
    std::int16_t value = 0;
    void render(std::span<std::int16_t> frames, int) override {
        std::fill(frames.begin(), frames.end(), value);
    }
};

/// A clip of these mono samples.
std::shared_ptr<audio::sample_clip> clip_of(std::vector<std::int16_t> samples, int rate = 100) {
    auto c = std::make_shared<audio::sample_clip>();
    c->rate = rate;
    c->channels = 1;
    c->samples = std::move(samples);
    return c;
}

/// Renders `frames` stereo frames, as the platform pulls them.
std::vector<std::int16_t> pull(audio::audio_source& from, std::size_t frames, int rate = 100) {
    std::vector<std::int16_t> out(frames * 2);
    from.render(out, rate);
    return out;
}

/// The left channel of stereo samples.
std::vector<std::int16_t> left(const std::vector<std::int16_t>& stereo) {
    std::vector<std::int16_t> out;
    for (std::size_t i = 0; i < stereo.size(); i += 2)
        out.push_back(stereo[i]);
    return out;
}

TEST(mixer, with_nothing_playing_passes_the_drivers_sound_through_unchanged) {
    steady under;
    under.value = -1234;
    audio::mixer mixed(&under);
    EXPECT_EQ(pull(mixed, 64), std::vector<std::int16_t>(128, -1234));
    audio::mixer alone;
    EXPECT_EQ(pull(alone, 4), std::vector<std::int16_t>(8, 0));
}

TEST(mixer, adds_an_effect_over_the_driver_and_stops_it_at_its_end) {
    steady under;
    under.value = 10;
    audio::mixer mixed(&under);
    ASSERT_TRUE(mixed.play_effect(clip_of({100, 200, 300}), {}));
    const auto out = pull(mixed, 5);
    EXPECT_EQ(out, (std::vector<std::int16_t>{110, 110, 210, 210, 310, 310, 10, 10, 10, 10}));
    EXPECT_EQ(mixed.effects_playing(), 0);
}

TEST(mixer, keeps_the_sum_within_sixteen_bits_and_follows_the_volume) {
    steady under;
    under.value = 30000;
    audio::mixer mixed(&under);
    audio::voice_settings half;
    half.volume = 0.5;
    mixed.play_effect(clip_of({10000, -20000}), half);
    EXPECT_EQ(left(pull(mixed, 2)), (std::vector<std::int16_t>{32767, 20000}));
}

TEST(mixer, plays_a_recording_of_another_rate_by_straight_lines_between_its_samples) {
    audio::mixer mixed;
    mixed.play_effect(clip_of({0, 100, 200}, 50), {});
    EXPECT_EQ(left(pull(mixed, 7)), (std::vector<std::int16_t>{0, 50, 100, 150, 200, 200, 0}));
}

TEST(mixer, loops_from_the_loop_start_until_stopped) {
    audio::mixer mixed;
    audio::voice_settings looped;
    looped.loop = true;
    looped.loop_start = 1;
    mixed.play_music(clip_of({1, 2, 3}), looped);
    EXPECT_EQ(left(pull(mixed, 8)), (std::vector<std::int16_t>{1, 2, 3, 2, 3, 2, 3, 2}));
    EXPECT_TRUE(mixed.music_playing());
    mixed.stop_music();
    EXPECT_EQ(left(pull(mixed, 2)), (std::vector<std::int16_t>{0, 0}));
}

TEST(mixer, renders_the_same_whatever_the_size_of_the_pieces_pulled) {
    const auto play = [](audio::mixer& m) {
        audio::voice_settings looped;
        looped.loop = true;
        m.play_music(clip_of({5, -7, 11, 13, -17}, 37), looped);
        m.play_effect(clip_of({1000, 2000, 3000, 4000}, 61), {});
        m.fade_music(0.5);
    };
    audio::mixer whole, pieces;
    play(whole);
    play(pieces);
    const auto all = pull(whole, 90);
    std::vector<std::int16_t> joined;
    for (const std::size_t size : {1u, 7u, 30u, 52u}) {
        const auto part = pull(pieces, size);
        joined.insert(joined.end(), part.begin(), part.end());
    }
    EXPECT_EQ(joined, all);
}

TEST(mixer, fades_a_tune_out_to_nothing) {
    audio::mixer mixed;
    audio::voice_settings looped;
    looped.loop = true;
    mixed.play_music(clip_of({1000}), looped);
    mixed.fade_music(0.04); // (four frames at 100 a second)
    EXPECT_EQ(left(pull(mixed, 2)), (std::vector<std::int16_t>{1000, 750}));
    mixed.fade_music(1.0); // (it goes on as it was)
    EXPECT_EQ(left(pull(mixed, 4)), (std::vector<std::int16_t>{500, 250, 0, 0}));
    EXPECT_FALSE(mixed.music_playing());
}

TEST(mixer, gives_eight_voices_to_effects_by_priority) {
    audio::mixer mixed;
    const auto clip = clip_of(std::vector<std::int16_t>(50, 1));
    audio::voice_settings low, high;
    low.priority = 1;
    high.priority = 2;
    for (int i = 0; i < audio::mixer::effect_voices; ++i)
        EXPECT_TRUE(mixed.play_effect(clip, low));
    EXPECT_EQ(mixed.effects_playing(), 8);
    EXPECT_FALSE(mixed.play_effect(clip, low)); // (no lower priority to make way)
    EXPECT_TRUE(mixed.play_effect(clip, high)); // (the oldest of the lowest makes way)
    EXPECT_EQ(mixed.effects_playing(), 8);
    EXPECT_EQ(left(pull(mixed, 1)), std::vector<std::int16_t>{8});
    for (int i = 0; i < 7; ++i)
        EXPECT_TRUE(mixed.play_effect(clip, high));
    EXPECT_FALSE(mixed.play_effect(clip, high));
}

TEST(mixer, a_bus_switched_off_is_silent) {
    audio::mixer mixed;
    audio::voice_settings looped;
    looped.loop = true;
    mixed.play_music(clip_of({5}), looped);
    mixed.set_enabled(false, true);
    EXPECT_FALSE(mixed.music_playing());
    mixed.play_music(clip_of({5}), looped);
    EXPECT_FALSE(mixed.music_playing());
    EXPECT_TRUE(mixed.play_effect(clip_of({7}), {}));
    mixed.set_enabled(true, false);
    EXPECT_EQ(mixed.effects_playing(), 0);
    EXPECT_FALSE(mixed.play_effect(clip_of({7}), {}));
}

/// A driver that notes what it is given.
struct noted final : audio::sound_driver {
    void play(int effect, int argument) override { played.push_back({effect, argument}); }
    void stop() override { ++stops; }
    void tick() override { ++ticks; }
    bool closing_tune_done() const override { return done; }
    std::string_view device() const override { return name; }
    std::vector<std::pair<int, int>> played;
    int stops = 0, ticks = 0;
    bool done = true;
    std::string name = "adlib";
};

/// Files in memory, as a game's are read.
struct files {
    std::map<std::string, core::byte_vector, std::less<>> held;
    std::vector<std::string> asked;
    audio::cue_player::file_reader reader() {
        return [this](std::string_view path) -> core::result<core::byte_vector> {
            asked.emplace_back(path);
            const auto at = held.find(path);
            if (at == held.end())
                return core::fail(core::errc::not_found, "no such file");
            return at->second;
        };
    }
};

/// A WAV file of these samples at 1000 frames a second.
core::byte_vector wav_of(std::vector<std::int16_t> samples) {
    return formats::encode_wav(samples, 1000);
}

audio::cue_map map_of(std::string_view text) {
    auto map = audio::cue_map::parse(text);
    EXPECT_TRUE(map) << map.error().message;
    return map ? std::move(*map) : audio::cue_map{};
}

constexpr auto with_recordings = R"({"cues": {
    "effect.ui.confirm": {"sources": [{"recording": "audio/confirm.wav"}, {"driver": "any", "effect": 26}]},
    "effect.ui.refused": {"sources": [{"recording": "audio/refused.wav"}, {"driver": "any", "effect": 27}]},
    "music.title": {"sources": [{"recording": "audio/title.ogg", "loop": true}, {"driver": "any", "effect": 1}]},
    "music.ending.outcome_1": {"closing": true,
        "sources": [{"recording": "audio/end.wav", "length_ticks": 3}, {"driver": "any", "effect": 9}]},
    "control.silence": {"sources": [{"driver": "any", "effect": 2}]},
    "control.next": {"when_recorded": "stop_music", "sources": [{"driver": "any", "effect": 3}]},
    "effect.bay.doors": {"sources": [{"driver": "mt32", "effect": 40}, {"driver": "adlib", "effect": 41}]}
}})";

TEST(cue_player, a_recording_replaces_one_cue_and_the_driver_plays_the_others) {
    const auto map = map_of(with_recordings);
    noted driver;
    audio::mixer mixed;
    files game;
    game.held["audio/confirm.wav"] = wav_of({100, 100});
    audio::cue_player player(map, driver);
    player.play_recordings(mixed, game.reader());
    std::vector<std::string> trouble;
    player.on_trouble([&](std::string_view what) { trouble.emplace_back(what); });
    player.play("effect.ui.confirm");
    EXPECT_TRUE(driver.played.empty());
    EXPECT_EQ(left(pull(mixed, 3, 1000)), (std::vector<std::int16_t>{100, 100, 0}));
    // The other has no recording in the files: its driver source plays, and that is told of once.
    player.play("effect.ui.refused");
    player.play("effect.ui.refused");
    EXPECT_EQ(driver.played, (std::vector<std::pair<int, int>>{{27, 0}, {27, 0}}));
    ASSERT_EQ(trouble.size(), 1u);
    EXPECT_NE(trouble[0].find("audio/refused.wav"), std::string::npos) << trouble[0];
    // A file is read once, however often it plays.
    player.play("effect.ui.confirm");
    EXPECT_EQ(std::count(game.asked.begin(), game.asked.end(), "audio/confirm.wav"), 1);
}

TEST(cue_player, without_a_mixer_plays_only_from_the_driver) {
    const auto map = map_of(with_recordings);
    noted driver;
    audio::cue_player player(map, driver);
    player.play("effect.ui.confirm");
    player.play("music.title");
    EXPECT_EQ(driver.played, (std::vector<std::pair<int, int>>{{26, 0}, {1, 0}}));
}

TEST(cue_player, picks_the_driver_source_of_the_device_in_use) {
    const auto map = map_of(with_recordings);
    noted driver;
    audio::cue_player player(map, driver);
    player.play("effect.bay.doors");
    driver.name = "mt32";
    player.play("effect.bay.doors");
    driver.name = "";
    player.play("effect.bay.doors"); // (no device: nothing can play it)
    EXPECT_EQ(driver.played, (std::vector<std::pair<int, int>>{{41, 0}, {40, 0}}));
}

TEST(cue_player, a_recorded_tune_silences_the_drivers_and_a_control_cue_can_stop_it) {
    const auto map = map_of(with_recordings);
    noted driver;
    audio::mixer mixed;
    files game;
    game.held["audio/title.ogg"] = wav_of({5, 6}); // (the reader goes by the bytes, not the name)
    audio::cue_player player(map, driver);
    player.play_recordings(mixed, game.reader());
    player.set_music_off("control.silence");
    player.play("music.ending.outcome_1"); // (no recording of it: the driver's tune)
    player.play("music.title");
    EXPECT_EQ(driver.played, (std::vector<std::pair<int, int>>{{9, 0}, {2, 0}}));
    EXPECT_TRUE(mixed.music_playing());
    EXPECT_EQ(left(pull(mixed, 3, 1000)), (std::vector<std::int16_t>{5, 6, 5}));
    player.play("control.next");
    EXPECT_FALSE(mixed.music_playing());
    EXPECT_EQ(driver.played.back(), (std::pair<int, int>{3, 0}));
    // Stopping stops both.
    player.play("music.title");
    player.stop();
    EXPECT_FALSE(mixed.music_playing());
    EXPECT_EQ(driver.stops, 1);
}

TEST(cue_player, counts_a_recorded_closing_tune_in_ticks_and_asks_the_driver_otherwise) {
    const auto map = map_of(with_recordings);
    noted driver;
    driver.done = false;
    audio::mixer mixed;
    files game;
    game.held["audio/end.wav"] = wav_of(std::vector<std::int16_t>(1000, 1));
    audio::cue_player player(map, driver);
    EXPECT_FALSE(player.closing_tune_done()); // (the driver's answer)
    player.play_recordings(mixed, game.reader());
    player.play("music.ending.outcome_1");
    EXPECT_TRUE(driver.played.empty());
    for (int i = 0; i < 3; ++i) {
        EXPECT_FALSE(player.closing_tune_done()) << i;
        player.tick();
    }
    EXPECT_TRUE(player.closing_tune_done()); // (however long the recording itself is)
    EXPECT_EQ(driver.ticks, 3);
    player.play("music.title"); // (it has no recording here: the driver plays it)
    EXPECT_FALSE(player.closing_tune_done());
}

TEST(cue_player, the_stop_and_silencing_cues_stop_recordings_even_when_the_game_has_none) {
    const auto map = map_of(R"({"cues": {
        "music.title": {"sources": [{"recording": "audio/title.wav", "loop": true}]},
        "effect.hum": {"sources": [{"recording": "audio/hum.wav", "loop": true}]}}})");
    noted driver;
    audio::mixer mixed;
    files game;
    game.held["audio/title.wav"] = wav_of({5});
    game.held["audio/hum.wav"] = wav_of({100});
    audio::cue_player player(map, driver);
    player.play_recordings(mixed, game.reader());
    player.set_stop("control.stop");
    player.set_music_off("control.silence");
    std::vector<std::string> unknown;
    player.on_unknown([&](std::string_view name) { unknown.emplace_back(name); });
    player.play("music.title");
    player.play("effect.hum");
    EXPECT_EQ(left(pull(mixed, 2, 1000)), (std::vector<std::int16_t>{105, 105}));
    player.play("control.silence"); // (the tune stops; the effect plays on)
    EXPECT_EQ(left(pull(mixed, 2, 1000)), (std::vector<std::int16_t>{100, 100}));
    player.play("music.title");
    player.play("control.stop");
    player.play("control.stop");
    EXPECT_EQ(left(pull(mixed, 2, 1000)), (std::vector<std::int16_t>{0, 0}));
    EXPECT_EQ(unknown, (std::vector<std::string>{"control.silence", "control.stop"}));
    EXPECT_TRUE(driver.played.empty());
}

TEST(cue_player, a_music_off_cue_that_says_to_fade_fades_the_tune_over_a_second) {
    // A game whose silencing cue fades: asked for by name or by its number, the tune is still heard
    // half a second on, and gone after the second; the driver is sent the cue's effect as before.
    const auto fading = map_of(R"({"cues": {
        "music.title": {"sources": [{"recording": "audio/title.wav", "loop": true}]},
        "control.silence": {"when_recorded": "fade_out", "sources": [{"driver": "any", "effect": 240}]}},
        "numbers": {"240": "control.silence"}})");
    for (const bool by_number : {false, true}) {
        SCOPED_TRACE(by_number ? "by its number" : "by its name");
        noted driver;
        audio::mixer mixed;
        files game;
        game.held["audio/title.wav"] = wav_of({1000});
        audio::cue_player player(fading, driver);
        player.play_recordings(mixed, game.reader());
        player.set_music_off("control.silence");
        player.play("music.title");
        EXPECT_TRUE(mixed.music_playing());
        if (by_number)
            player.play_number(240);
        else
            player.play("control.silence");
        const auto half = left(pull(mixed, 500, 1000));
        EXPECT_TRUE(mixed.music_playing()) << "it fades, and is not cut";
        EXPECT_GT(half.front(), half.back());
        EXPECT_GT(half.back(), 0);
        pull(mixed, 600, 1000);
        EXPECT_FALSE(mixed.music_playing()) << "a second on, it is gone";
        EXPECT_EQ(driver.played, (std::vector<std::pair<int, int>>{{240, 0}}));
    }
    // A silencing cue that does not say to fade cuts the tune at once, as before.
    const auto cutting = map_of(R"({"cues": {
        "music.title": {"sources": [{"recording": "audio/title.wav", "loop": true}]},
        "control.silence": {"sources": [{"driver": "any", "effect": 2}]}}})");
    noted driver;
    audio::mixer mixed;
    files game;
    game.held["audio/title.wav"] = wav_of({1000});
    audio::cue_player player(cutting, driver);
    player.play_recordings(mixed, game.reader());
    player.set_music_off("control.silence");
    player.play("music.title");
    player.play("control.silence");
    EXPECT_FALSE(mixed.music_playing());
}

TEST(cue_player, tells_the_tune_asked_for_until_something_ends_it_and_reads_one_ahead) {
    const auto map = map_of(R"({"cues": {
        "music.flight": {"sources": [{"recording": "flight.wav", "loop": true}]},
        "effect.ui.confirm": {"sources": [{"recording": "confirm.wav"}]}
    }})");
    noted driver;
    audio::mixer mixed;
    files game;
    game.held["flight.wav"] = wav_of({5, 6});
    game.held["confirm.wav"] = wav_of({7});
    audio::cue_player player(map, driver);
    player.play_recordings(mixed, game.reader());
    player.set_stop("control.stop");
    player.set_music_off("control.silence");
    // Read ahead, the file is read and nothing plays; it is not read again as it starts.
    player.prepare("music.flight");
    player.prepare("music.no_such");
    EXPECT_EQ(game.asked, std::vector<std::string>{"flight.wav"});
    EXPECT_FALSE(mixed.music_playing());
    EXPECT_EQ(player.tune(), "");
    player.play("music.flight");
    EXPECT_EQ(game.asked.size(), 1u);
    EXPECT_EQ(player.tune(), "music.flight");
    player.play("effect.ui.confirm"); // (an effect is no tune)
    EXPECT_EQ(player.tune(), "music.flight");
    // Each thing that ends a tune.
    for (const char* cut : {"control.stop", "control.silence"}) {
        player.play("music.flight");
        player.play(cut);
        EXPECT_EQ(player.tune(), "") << cut;
    }
    player.play("music.flight");
    player.fade_out_music(1.0);
    EXPECT_EQ(player.tune(), "");
    player.play("music.flight");
    player.stop();
    EXPECT_EQ(player.tune(), "");
    // The switch: told of again once it is turned, so that who keeps the tune asks once more.
    player.play("music.flight");
    player.set_enabled(false, true);
    EXPECT_EQ(player.tune(), "");
    player.play("music.flight");
    EXPECT_EQ(player.tune(), "music.flight");
    EXPECT_FALSE(mixed.music_playing());
    player.set_enabled(false, true);
    EXPECT_EQ(player.tune(), "music.flight") << "nothing was turned";
    player.set_enabled(true, true);
    EXPECT_EQ(player.tune(), "");
}

/// Has `player` tick until `done` says so (false: it did not within ten seconds).
template <class Done> bool tick_until(audio::cue_player& player, Done done) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!done()) {
        if (std::chrono::steady_clock::now() > until)
            return false;
        player.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

/// A player that decodes its tunes in the background, with nothing decoded yet.
struct decoding_behind {
    audio::cue_map map = map_of(R"({"cues": {
        "music.flight": {"sources": [{"recording": "flight.wav", "loop": true}]},
        "music.fight": {"sources": [{"recording": "fight.wav", "loop": true}]},
        "music.broken": {"sources": [{"recording": "broken.wav"}, {"recording": "fight.wav", "loop": true}]},
        "music.missing": {"sources": [{"recording": "missing.wav"}, {"driver": "any", "effect": 9}]},
        "music.end": {"closing": true, "sources": [{"recording": "end.wav", "length_ticks": 3}]},
        "control.silence": {"sources": [{"driver": "any", "effect": 2}]},
        "effect.ui.confirm": {"sources": [{"recording": "confirm.wav"}]}}})");
    noted driver;
    audio::mixer mixed;
    files game;
    std::vector<std::string> trouble;
    audio::cue_player player{map, driver};

    decoding_behind() {
        game.held["flight.wav"] = wav_of({5});
        game.held["fight.wav"] = wav_of({8});
        game.held["broken.wav"] = {'R', 'I', 'F', 'F'};
        game.held["end.wav"] = wav_of(std::vector<std::int16_t>(50, 3));
        game.held["confirm.wav"] = wav_of({100});
        player.on_trouble([this](std::string_view what) { trouble.emplace_back(what); });
        player.play_recordings(mixed, game.reader());
        player.set_stop("control.stop");
        player.set_music_off("control.silence");
        player.decode_in_background(true);
    }
    /// What is heard now.
    std::int16_t sample() { return left(pull(mixed, 1, 1000)).front(); }
    /// Ticks until `done` says so (false: it did not within ten seconds).
    bool tick_until(const std::function<bool()>& done) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!done()) {
            if (std::chrono::steady_clock::now() > until)
                return false;
            player.tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }
    bool tick_until_heard() {
        return tick_until([this] { return mixed.music_playing(); });
    }
};

TEST(cue_player, a_tune_decoded_in_the_background_starts_at_the_tick_that_finds_it_done) {
    decoding_behind on;
    auto& player = on.player;
    // Read ahead, asking does not wait for the decoding: only a tick keeps what was decoded.
    player.prepare("music.flight");
    player.prepare("music.fight");
    player.prepare("music.flight");
    EXPECT_EQ(on.game.asked, (std::vector<std::string>{"flight.wav", "fight.wav"}));
    EXPECT_EQ(player.clip_bytes(), 0u);
    // Asked for before that, the tune is told of at once and heard from a later tick.
    player.play("music.flight");
    EXPECT_EQ(player.tune(), "music.flight");
    EXPECT_FALSE(on.mixed.music_playing());
    ASSERT_TRUE(on.tick_until_heard());
    EXPECT_EQ(on.sample(), 5);
    // One decoded already starts at once, and neither file was read again.
    ASSERT_TRUE(on.tick_until([&] { return player.clip_bytes() == 4u; }));
    player.play("music.fight");
    EXPECT_EQ(on.sample(), 8);
    EXPECT_EQ(on.game.asked.size(), 2u);
    // Let go of for room, a tune is decoded again; the one before it plays until then.
    player.set_clip_budget(0);
    player.play("effect.ui.confirm"); // (an effect is heard at once, as ever)
    EXPECT_EQ(on.sample(), 108);
    player.play("music.flight");
    EXPECT_EQ(on.game.asked.size(), 4u);
    EXPECT_EQ(on.sample(), 8);
    ASSERT_TRUE(on.tick_until([&] { return on.sample() == 5; }));
}

TEST(cue_player, what_ends_a_tune_ends_the_wait_for_one_being_decoded) {
    using ending = std::function<void(audio::cue_player&)>;
    const std::vector<ending> ends{
        [](auto& p) { p.play("control.stop"); },
        [](auto& p) { p.play("control.silence"); },
        [](auto& p) { p.silence_recorded_music(); },
        [](auto& p) { p.fade_out_music(1.0); },
        [](auto& p) { p.stop(); },
        [](auto& p) { p.set_enabled(false, true), p.set_enabled(true, true); },
    };
    for (std::size_t i = 0; i < ends.size(); ++i) {
        decoding_behind on;
        on.player.play("music.flight");
        ends[i](on.player);
        EXPECT_EQ(on.player.tune(), "") << i;
        ASSERT_TRUE(on.tick_until([&] { return on.player.clip_bytes() > 0; })) << i;
        on.player.tick();
        EXPECT_FALSE(on.mixed.music_playing()) << i;
    }
    // Of two asked for, the last is heard.
    decoding_behind on;
    on.player.play("music.flight");
    on.player.play("music.fight");
    ASSERT_TRUE(on.tick_until_heard());
    EXPECT_EQ(on.sample(), 8);
    EXPECT_EQ(on.player.tune(), "music.fight");
}

TEST(cue_player, a_tune_that_cannot_be_decoded_in_the_background_gives_way_to_the_next_source) {
    decoding_behind on;
    on.player.play("music.broken");
    ASSERT_TRUE(on.tick_until_heard());
    EXPECT_EQ(on.sample(), 8);
    ASSERT_EQ(on.trouble.size(), 1u);
    EXPECT_NE(on.trouble[0].find("broken.wav"), std::string::npos) << on.trouble[0];
    on.player.play("music.missing");
    EXPECT_EQ(on.driver.played, (std::vector<std::pair<int, int>>{{9, 0}}));
    EXPECT_EQ(on.trouble.size(), 2u);
}

TEST(cue_player, a_closing_tune_is_decoded_as_it_is_asked_for_and_so_are_all_with_no_background) {
    // (The game waits for its end, which must not hang on how long the decoding takes.)
    decoding_behind on;
    on.player.play("music.end");
    EXPECT_EQ(on.sample(), 3);
    EXPECT_FALSE(on.player.closing_tune_done());
    for (int i = 0; i < 3; ++i)
        on.player.tick();
    EXPECT_TRUE(on.player.closing_tune_done());
    // Switched off with a file under way, it is waited for and not read twice. (And a player that
    // goes with one under way waits for it too.)
    on.player.prepare("music.flight");
    on.player.prepare("music.fight");
    on.player.decode_in_background(false);
    on.player.play("music.fight");
    EXPECT_EQ(on.sample(), 8);
    EXPECT_EQ(on.game.asked, (std::vector<std::string>{"end.wav", "flight.wav", "fight.wav"}));
}

TEST(cue_player, the_screens_starting_afresh_silence_a_recorded_tune_as_the_music_off_cue_does) {
    files game;
    game.held["audio/title.wav"] = wav_of({1000});
    // Fading, with nothing sent to the driver.
    const auto fading = map_of(R"({"cues": {
        "music.title": {"sources": [{"recording": "audio/title.wav", "loop": true}]},
        "control.silence": {"when_recorded": "fade_out", "sources": [{"driver": "any", "effect": 240}]}}})");
    {
        noted driver;
        audio::mixer mixed;
        audio::cue_player player(fading, driver);
        player.play_recordings(mixed, game.reader());
        player.set_music_off("control.silence");
        player.play("music.title");
        player.silence_recorded_music();
        pull(mixed, 500, 1000);
        EXPECT_TRUE(mixed.music_playing());
        pull(mixed, 600, 1000);
        EXPECT_FALSE(mixed.music_playing());
        EXPECT_TRUE(driver.played.empty());
    }
    // Cut, where the cue does not fade.
    const auto cutting = map_of(R"({"cues": {
        "music.title": {"sources": [{"recording": "audio/title.wav", "loop": true}]},
        "control.silence": {"sources": [{"driver": "any", "effect": 2}]}}})");
    {
        noted driver;
        audio::mixer mixed;
        audio::cue_player player(cutting, driver);
        player.play_recordings(mixed, game.reader());
        player.set_music_off("control.silence");
        player.play("music.title");
        player.silence_recorded_music();
        EXPECT_FALSE(mixed.music_playing());
        EXPECT_TRUE(driver.played.empty());
    }
    // Nothing, where the game has no such cue or none is set.
    const auto none = map_of(R"({"cues": {
        "music.title": {"sources": [{"recording": "audio/title.wav", "loop": true}]}}})");
    for (const bool set : {false, true}) {
        noted driver;
        audio::mixer mixed;
        audio::cue_player player(none, driver);
        player.play_recordings(mixed, game.reader());
        if (set)
            player.set_music_off("control.silence");
        player.play("music.title");
        player.silence_recorded_music();
        EXPECT_TRUE(mixed.music_playing());
    }
}

/// A WAV file of `channels` channels, each frame's samples `value`, at 1000 frames a second.
core::byte_vector wav_of_channels(int channels, int frames, std::int16_t value) {
    core::byte_vector out;
    const auto put = [&](std::uint32_t v, int size) {
        for (int i = 0; i < size; ++i)
            out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
    };
    const auto text = [&](const char* t) { out.insert(out.end(), t, t + 4); };
    const auto data = static_cast<std::uint32_t>(channels * frames * 2);
    text("RIFF"), put(36 + data, 4), text("WAVE"), text("fmt "), put(16, 4), put(1, 2);
    put(static_cast<std::uint32_t>(channels), 2), put(1000, 4);
    put(static_cast<std::uint32_t>(1000 * channels * 2), 4),
        put(static_cast<std::uint32_t>(channels * 2), 2);
    put(16, 2), text("data"), put(data, 4);
    for (int i = 0; i < channels * frames; ++i)
        put(static_cast<std::uint16_t>(value), 2);
    return out;
}

TEST(cue_player, plays_one_or_two_channels_and_refuses_more) {
    const auto map = map_of(R"({"cues": {
        "effect.stereo": {"sources": [{"recording": "two.wav"}]},
        "effect.surround": {"sources": [{"recording": "six.wav"}, {"driver": "any", "effect": 5}]}}})");
    noted driver;
    audio::mixer mixed;
    files game;
    game.held["two.wav"] = wav_of_channels(2, 3, 50);
    game.held["six.wav"] = wav_of_channels(6, 3, 50);
    audio::cue_player player(map, driver);
    player.play_recordings(mixed, game.reader());
    std::vector<std::string> trouble;
    player.on_trouble([&](std::string_view what) { trouble.emplace_back(what); });
    player.play("effect.stereo");
    EXPECT_EQ(pull(mixed, 1, 1000), (std::vector<std::int16_t>{50, 50}));
    player.play("effect.surround");
    EXPECT_EQ(driver.played, (std::vector<std::pair<int, int>>{{5, 0}}));
    ASSERT_EQ(trouble.size(), 1u);
    EXPECT_NE(trouble[0].find("6 channels"), std::string::npos) << trouble[0];
}

TEST(cue_player, keeps_decoded_recordings_within_a_budget_but_never_lets_go_of_one_playing) {
    const auto map = map_of(R"({"cues": {
        "music.title": {"sources": [{"recording": "title.wav", "loop": true}]},
        "effect.a": {"sources": [{"recording": "a.wav"}]},
        "effect.b": {"sources": [{"recording": "b.wav"}]}}})");
    noted driver;
    audio::mixer mixed;
    files game;
    game.held["title.wav"] = wav_of(std::vector<std::int16_t>(100, 1));
    game.held["a.wav"] = wav_of(std::vector<std::int16_t>(100, 2));
    game.held["b.wav"] = wav_of(std::vector<std::int16_t>(100, 3));
    audio::cue_player player(map, driver);
    player.play_recordings(mixed, game.reader());
    player.set_clip_budget(250); // (one clip of 200 bytes)
    player.play("effect.a");
    pull(mixed, 100, 1000); // (it has played to its end)
    player.play("effect.b");
    EXPECT_EQ(player.clip_bytes(), 200u); // (a, not playing, made way)
    pull(mixed, 100, 1000);
    player.play("effect.a");
    EXPECT_EQ(std::count(game.asked.begin(), game.asked.end(), "a.wav"), 2); // (read again)
    pull(mixed, 100, 1000);
    player.play("music.title"); // (it loops: it is playing whenever another is read)
    player.play("effect.b");
    EXPECT_EQ(player.clip_bytes(), 400u);
    EXPECT_EQ(left(pull(mixed, 1, 1000)), std::vector<std::int16_t>{4});
}

TEST(cue_player, loops_from_the_start_when_the_loop_start_is_past_the_end) {
    const auto map = map_of(R"({"cues": {
        "music.title": {"sources": [{"recording": "title.wav", "loop": true, "loop_start_ms": 5000}]}}})");
    noted driver;
    audio::mixer mixed;
    files game;
    game.held["title.wav"] = wav_of({1, 2, 3});
    audio::cue_player player(map, driver);
    player.play_recordings(mixed, game.reader());
    std::vector<std::string> trouble;
    player.on_trouble([&](std::string_view what) { trouble.emplace_back(what); });
    player.play("music.title");
    EXPECT_EQ(left(pull(mixed, 7, 1000)), (std::vector<std::int16_t>{1, 2, 3, 1, 2, 3, 1}));
    ASSERT_EQ(trouble.size(), 1u);
    EXPECT_NE(trouble[0].find("loop_start_ms"), std::string::npos) << trouble[0];
}

TEST(cue_player, the_players_switches_keep_recordings_quiet) {
    const auto map = map_of(with_recordings);
    noted driver;
    audio::mixer mixed;
    files game;
    game.held["audio/confirm.wav"] = wav_of({100});
    game.held["audio/title.ogg"] = wav_of({5});
    audio::cue_player player(map, driver);
    player.play_recordings(mixed, game.reader());
    player.set_enabled(false, false);
    player.play("effect.ui.confirm");
    player.play("music.title");
    EXPECT_EQ(mixed.effects_playing(), 0);
    EXPECT_FALSE(mixed.music_playing());
    EXPECT_TRUE(
        driver.played.empty()); // (the recording was the cue's sound: the driver is not asked)
}

TEST(mixer, stops_one_effect_voice_over_a_fade_and_leaves_the_others) {
    audio::mixer mixed;
    audio::voice_settings looped;
    looped.loop = true;
    const auto hum = mixed.play_effect_voice(clip_of({100}), looped);
    const auto other = mixed.play_effect_voice(clip_of({7}), looped);
    ASSERT_NE(hum, 0u);
    ASSERT_NE(other, 0u);
    EXPECT_NE(hum, other);
    EXPECT_TRUE(mixed.effect_playing(hum));
    EXPECT_EQ(left(pull(mixed, 2)), (std::vector<std::int16_t>{107, 107}));
    // A fade of 0.04 seconds at 100 frames a second is four frames, a quarter less each: asked for
    // the first time, it goes on as it was when asked for again.
    mixed.stop_effect(hum, 0.04);
    mixed.stop_effect(hum, 1.0);
    EXPECT_TRUE(mixed.effect_playing(hum)) << "it is fading, not gone";
    EXPECT_EQ(left(pull(mixed, 5)), (std::vector<std::int16_t>{107, 82, 57, 32, 7}));
    EXPECT_FALSE(mixed.effect_playing(hum));
    EXPECT_TRUE(mixed.effect_playing(other));
    EXPECT_EQ(mixed.effects_playing(), 1);
    // A voice that has ended is harmless to stop, as is a handle that was never one.
    mixed.stop_effect(hum, 0.0);
    mixed.stop_effect(0, 0.0);
    mixed.stop_effect(9999, 0.0);
    EXPECT_TRUE(mixed.effect_playing(other));
    // Without a fade it goes at once, and a voice begun later has a handle of its own.
    mixed.stop_effect(other, 0.0);
    EXPECT_FALSE(mixed.effect_playing(other));
    const auto later = mixed.play_effect_voice(clip_of({3}), looped);
    EXPECT_NE(later, hum);
    EXPECT_NE(later, other);
    EXPECT_EQ(mixed.play_effect_voice(nullptr, looped), 0u);
}

TEST(mixer, a_stop_of_everything_lets_a_voice_that_is_fading_out_finish) {
    audio::mixer mixed;
    audio::voice_settings looped;
    looped.loop = true;
    const auto hum = mixed.play_effect_voice(clip_of({100}), looped);
    mixed.play_effect(clip_of({7}), looped);
    mixed.play_music(clip_of({1}), looped);
    mixed.stop_effect(hum, 0.04);
    mixed.stop_all();
    EXPECT_EQ(mixed.effects_playing(), 1) << "the voice that is fading goes on, the other stops";
    EXPECT_FALSE(mixed.music_playing());
    EXPECT_EQ(left(pull(mixed, 5)), (std::vector<std::int16_t>{100, 75, 50, 25, 0}));
    EXPECT_EQ(mixed.effects_playing(), 0);
}

TEST(cue_player, starts_a_looping_effect_as_a_voice_that_is_stopped_alone) {
    const auto map = map_of(R"({"cues": {
        "effect.hum": {"sources": [{"recording": "audio/hum.wav", "loop": true}]},
        "effect.blip": {"sources": [{"recording": "audio/blip.wav", "loop": true}]},
        "effect.beep": {"sources": [{"driver": "any", "effect": 4}]}}})");
    noted driver;
    audio::mixer mixed;
    files game;
    game.held["audio/hum.wav"] = wav_of({100});
    game.held["audio/blip.wav"] = wav_of({7});
    audio::cue_player player(map, driver);
    EXPECT_EQ(player.play_voice("effect.hum"), 0u) << "with no mixer there is no voice";
    player.play_recordings(mixed, game.reader());
    EXPECT_TRUE(player.has_cue("effect.hum"));
    EXPECT_FALSE(player.has_cue("effect.nothing"));
    const auto hum = player.play_voice("effect.hum");
    const auto blip = player.play_voice("effect.blip");
    ASSERT_NE(hum, 0u);
    ASSERT_NE(blip, 0u);
    EXPECT_TRUE(player.voice_playing(hum));
    EXPECT_EQ(left(pull(mixed, 2, 1000)), (std::vector<std::int16_t>{107, 107}));
    // Stopped with a fade of 3 frames, only the one voice goes.
    player.stop_voice(hum, 0.003);
    EXPECT_EQ(left(pull(mixed, 4, 1000)), (std::vector<std::int16_t>{107, 73, 40, 7}));
    EXPECT_FALSE(player.voice_playing(hum));
    EXPECT_TRUE(player.voice_playing(blip));
    // A name with no cue, and a cue played by the driver, give no voice (the driver's plays).
    EXPECT_EQ(player.play_voice("effect.nothing"), 0u);
    EXPECT_EQ(player.play_voice("effect.beep"), 0u);
    EXPECT_EQ(driver.played, (std::vector<std::pair<int, int>>{{4, 0}}));
    player.stop_voice(0, 0.0);
    player.stop_voice(hum, 0.0);
    EXPECT_TRUE(player.voice_playing(blip));
    // The stop of everything still takes a voice with no fade begun.
    player.set_stop("control.stop");
    player.play("control.stop");
    EXPECT_FALSE(player.voice_playing(blip));
}

/// What a SoundFont made in code is made of (a good bank, unless changed).
struct bank_parts {
    unsigned last_zone = 1;  ///< where the list of instruments says its zones end
    unsigned data = 246;     ///< samples of data (a sample of 200 and 46 of silence)
    unsigned stop = 200;     ///< where the sample ends
    unsigned loop_end = 180; ///< where its loop ends
    std::vector<std::pair<unsigned, int>> moves{}; ///< generators the instrument's zone adds
};

/// A SoundFont of one preset, a looped square wave, made in code.
core::byte_vector tiny_soundfont(const bank_parts& parts = {}) {
    core::byte_vector out;
    const auto u16 = [](core::byte_vector& v, unsigned x) {
        v.push_back(static_cast<std::uint8_t>(x)), v.push_back(static_cast<std::uint8_t>(x >> 8));
    };
    const auto u32 = [&](core::byte_vector& v, unsigned x) { u16(v, x & 0xFFFF), u16(v, x >> 16); };
    const auto name = [](core::byte_vector& v, const char* n) {
        char field[20] = {};
        std::strncpy(field, n, sizeof field - 1);
        v.insert(v.end(), field, field + 20);
    };
    const auto chunk = [&](const char* id, const core::byte_vector& body) {
        core::byte_vector c(id, id + 4);
        u32(c, static_cast<unsigned>(body.size()));
        c.insert(c.end(), body.begin(), body.end());
        if (body.size() % 2)
            c.push_back(0);
        return c;
    };
    const auto list = [&](const char* kind, std::vector<core::byte_vector> parts) {
        core::byte_vector body(kind, kind + 4);
        for (const auto& p : parts)
            body.insert(body.end(), p.begin(), p.end());
        return chunk("LIST", body);
    };
    core::byte_vector ifil;
    u16(ifil, 2), u16(ifil, 1);
    core::byte_vector smpl;
    for (unsigned i = 0; i < parts.data; ++i)
        u16(smpl, i >= 200 ? 0u : static_cast<std::uint16_t>((i / 10) % 2 ? 12000 : -12000));
    core::byte_vector phdr, pbag, pmod(10, 0), pgen, inst, ibag, imod(10, 0), igen, shdr;
    name(phdr, "square"), u16(phdr, 0), u16(phdr, 0), u16(phdr, 0), u32(phdr, 0), u32(phdr, 0),
        u32(phdr, 0);
    name(phdr, "EOP"), u16(phdr, 0), u16(phdr, 0), u16(phdr, 1), u32(phdr, 0), u32(phdr, 0),
        u32(phdr, 0);
    u16(pbag, 0), u16(pbag, 0), u16(pbag, 1), u16(pbag, 0);
    u16(pgen, 41), u16(pgen, 0), u16(pgen, 0), u16(pgen, 0); // (instrument 0)
    name(inst, "square"), u16(inst, 0);
    name(inst, "EOI"), u16(inst, parts.last_zone);
    u16(ibag, 0), u16(ibag, 0), u16(ibag, static_cast<unsigned>(2 + parts.moves.size())),
        u16(ibag, 0);
    for (const auto& [oper, amount] : parts.moves)
        u16(igen, oper), u16(igen, static_cast<std::uint16_t>(amount));
    u16(igen, 54), u16(igen, 1); // (it loops)
    u16(igen, 53), u16(igen, 0); // (sample 0)
    u16(igen, 0), u16(igen, 0);
    name(shdr, "square"), u32(shdr, 0), u32(shdr, parts.stop), u32(shdr, 20),
        u32(shdr, parts.loop_end), u32(shdr, 22050);
    shdr.push_back(60), shdr.push_back(0), u16(shdr, 0), u16(shdr, 1);
    name(shdr, "EOS");
    shdr.resize(shdr.size() + 26, 0);
    core::byte_vector body{'s', 'f', 'b', 'k'};
    for (const auto& part :
         {list("INFO", {chunk("ifil", ifil)}), list("sdta", {chunk("smpl", smpl)}),
          list("pdta", {chunk("phdr", phdr), chunk("pbag", pbag), chunk("pmod", pmod),
                        chunk("pgen", pgen), chunk("inst", inst), chunk("ibag", ibag),
                        chunk("imod", imod), chunk("igen", igen), chunk("shdr", shdr)})})
        body.insert(body.end(), part.begin(), part.end());
    return chunk("RIFF", body);
}

TEST(soundfont_check, refuses_a_bank_whose_parts_point_outside_it) {
    EXPECT_TRUE(audio::check_soundfont(tiny_soundfont()));
    EXPECT_FALSE(audio::check_soundfont(tiny_soundfont({.last_zone = 2}))); // (zones past the list)
    auto bank = tiny_soundfont();
    EXPECT_FALSE(audio::check_soundfont(std::span(bank).first(bank.size() - 4)));
    EXPECT_FALSE(audio::check_soundfont(std::vector<std::uint8_t>{'R', 'I', 'F', 'F'}));
    // A sample that ends past the sample data.
    auto broken = bank;
    const auto shdr =
        std::search(broken.begin(), broken.end(), std::begin("shdr"), std::end("shdr") - 1);
    ASSERT_NE(shdr, broken.end());
    const auto stop = static_cast<std::size_t>(shdr - broken.begin()) + 8 + 24;
    broken[stop] = 0xFF, broken[stop + 1] = 0xFF;
    EXPECT_FALSE(audio::check_soundfont(broken));
}

TEST(soundfont_check, leaves_room_for_the_sample_read_after_the_last_one_played) {
    // (The synthesiser reads one sample ahead: a sample must end two before the end of the data.)
    EXPECT_TRUE(audio::check_soundfont(tiny_soundfont({.data = 202})));
    EXPECT_FALSE(audio::check_soundfont(tiny_soundfont({.data = 201})));
    EXPECT_FALSE(audio::check_soundfont(tiny_soundfont({.data = 200})));
    EXPECT_FALSE(audio::check_soundfont(tiny_soundfont({.stop = 0, .loop_end = 0})));
}

TEST(soundfont_check, refuses_generators_that_move_an_end_outside_the_data) {
    const auto with = [](std::vector<std::pair<unsigned, int>> moves) {
        return audio::check_soundfont(tiny_soundfont({.moves = std::move(moves)}));
    };
    EXPECT_TRUE(with({{1, 40}}));   // (the end 40 later: 240 of 246)
    EXPECT_FALSE(with({{1, 50}}));  // (past the data)
    EXPECT_FALSE(with({{12, 1}}));  // (32768 later)
    EXPECT_TRUE(with({{1, -150}})); // (earlier, still after its start)
    EXPECT_FALSE(
        with({{1, -200}}));         // (to 0, which the synthesiser takes for "the end of the data")
    EXPECT_FALSE(with({{12, -1}})); // (before 0: it would wrap round)
    EXPECT_TRUE(with({{3, 20}}));   // (the loop's end, 200)
    EXPECT_FALSE(with({{3, 70}}));  // (the loop's end pushed out past the data: 250)
    EXPECT_FALSE(with({{50, 1}}));
    EXPECT_FALSE(with({{3, -181}})); // (the loop's end before 0)
}

/// A MIDI file of one note held for half a second (at the default tempo).
core::byte_vector one_note() {
    formats::midi_track track;
    track.channel(0, 0xC0, 0, 0);
    track.channel(0, 0x90, 0, 60, 100);
    track.channel(480, 0x80, 0, 60, 0);
    const std::vector<formats::midi_track> tracks{track};
    return formats::encode_midi(480, tracks);
}

TEST(midi_render, plays_a_song_on_a_soundfont_the_same_every_time) {
    const auto song = formats::decode_midi(one_note());
    ASSERT_TRUE(song) << song.error().message;
    const auto bank = tiny_soundfont();
    const auto first = audio::render_midi(*song, bank, 44100);
    ASSERT_TRUE(first) << first.error().message;
    EXPECT_EQ(first->channels, 2);
    EXPECT_EQ(first->frames(), 22050u); // (480 ticks of 480 to the beat, at 120 beats a minute)
    EXPECT_TRUE(std::any_of(first->samples.begin(), first->samples.end(),
                            [](std::int16_t s) { return s > 1000; }));
    const auto second = audio::render_midi(*song, bank, 44100);
    ASSERT_TRUE(second);
    EXPECT_EQ(first->samples, second->samples);
    EXPECT_FALSE(audio::render_midi(*song, std::vector<std::uint8_t>{1, 2, 3}, 44100));
    EXPECT_FALSE(
        audio::render_midi(*song, tiny_soundfont({.last_zone = 2}), 44100)); // (checked first)
}

TEST(midi_render, holds_a_fixed_number_of_voices_however_many_notes_are_struck) {
    // Twenty thousand notes struck at once and held for a second: only the synthesiser's voices
    // sound, so the render takes as long as one of a few notes would.
    formats::midi_track track;
    for (int i = 0; i < 20000; ++i)
        track.channel(0, 0x90, i % 16 == 9 ? 0 : i % 16, 20 + i % 100, 100);
    track.channel(960, 0x80, 0, 60, 0);
    const std::vector<formats::midi_track> tracks{track};
    const auto song = formats::decode_midi(formats::encode_midi(480, tracks));
    ASSERT_TRUE(song) << song.error().message;
    const auto clip = audio::render_midi(*song, tiny_soundfont(), 44100);
    ASSERT_TRUE(clip) << clip.error().message;
    EXPECT_EQ(clip->frames(), 44100u);
    EXPECT_LE(audio::most_midi_voices, 256);

    formats::midi_track crowded;
    for (std::size_t i = 0; i <= audio::most_midi_events; ++i)
        crowded.channel(static_cast<std::uint32_t>(i / 1000), 0xB0, 0, 7, 100);
    const std::vector<formats::midi_track> many{crowded};
    const auto big = formats::decode_midi(formats::encode_midi(480, many));
    ASSERT_TRUE(big) << big.error().message;
    EXPECT_FALSE(audio::render_midi(*big, tiny_soundfont(), 44100));
}

TEST(cue_player, plays_a_midi_cue_on_the_soundfont_and_falls_back_without_one) {
    const auto with_bank = map_of(R"({"soundfont": "music/bank.sf2", "cues": {
        "music.title": {"sources": [{"midi": "music/title.mid"}, {"driver": "any", "effect": 1}]}}})");
    const auto without = map_of(R"({"cues": {
        "music.title": {"sources": [{"midi": "music/title.mid"}, {"driver": "any", "effect": 1}]}}})");
    files game;
    game.held["music/title.mid"] = one_note();
    game.held["music/bank.sf2"] = tiny_soundfont();
    {
        noted driver;
        audio::mixer mixed;
        audio::cue_player player(with_bank, driver);
        player.play_recordings(mixed, game.reader());
        player.play("music.title");
        EXPECT_TRUE(driver.played.empty());
        EXPECT_TRUE(mixed.music_playing());
        const auto out = pull(mixed, 4410, 44100);
        EXPECT_TRUE(std::any_of(out.begin(), out.end(), [](std::int16_t s) { return s != 0; }));
    }
    noted driver;
    audio::mixer mixed;
    audio::cue_player player(without, driver);
    player.play_recordings(mixed, game.reader());
    std::vector<std::string> trouble;
    player.on_trouble([&](std::string_view what) { trouble.emplace_back(what); });
    player.play("music.title");
    EXPECT_EQ(driver.played, (std::vector<std::pair<int, int>>{{1, 0}}));
    ASSERT_EQ(trouble.size(), 1u);
    EXPECT_NE(trouble[0].find("soundfont"), std::string::npos) << trouble[0];
}

} // namespace
