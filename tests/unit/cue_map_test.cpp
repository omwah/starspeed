#include "audio/cue_map.h"
#include "games/common/audio/cue_names.h"
#include "games/common/campaign/game_data_files.h"
#include "games/dos16/audio/embedded_sound.h"
#include "games/dos16/audio/sound_data.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace audio = starspeed::audio;
namespace cues = starspeed::games::cues;
namespace sound_data = starspeed::games::sound_data;
using starspeed::games::common::shipped_game_data;

namespace {

/// A driver that notes what it is given.
struct noted final : audio::sound_driver {
    void play(int effect, int argument) override { played.push_back({effect, argument}); }
    void stop() override { ++stops; }
    void tick() override {}
    bool closing_tune_done() const override { return done; }
    std::vector<std::pair<int, int>> played;
    int stops = 0;
    bool done = true;
};

constexpr auto two =
    R"({"cues": {"effect.a": {"sources": [{"driver": "any", "effect": 3, "argument": 2}]},
    "control.b": {"class": "effect", "sources": [{"driver": "any", "effect": 4}]}}, "numbers": {"3": "effect.a"}})";

TEST(cue_map, reads_names_classes_sources_and_numbers) {
    const auto map = audio::cue_map::parse(two);
    ASSERT_TRUE(map) << map.error().message;
    EXPECT_EQ(map->names(), (std::vector<std::string>{"control.b", "effect.a"}));
    ASSERT_TRUE(map->find("effect.a"));
    EXPECT_EQ(map->find("effect.a")->effect, 3);
    EXPECT_EQ(map->find("effect.a")->argument, 2);
    EXPECT_EQ(map->find("control.b")->kind, audio::cue_class::effect);
    EXPECT_FALSE(map->find("effect.c"));
    EXPECT_EQ(map->by_number(3), map->find("effect.a"));
    EXPECT_FALSE(map->by_number(4));
}

TEST(cue_map, refuses_what_it_does_not_read) {
    const auto one = [](const std::string& name, const std::string& entry) {
        return audio::cue_map::parse("{\"cues\": {\"" + name + "\": " + entry + "}}");
    };
    const std::string good = R"({"sources": [{"driver": "any", "effect": 1}]})";
    EXPECT_TRUE(one("effect.x", good));
    for (const char* name :
         {"sound.x", "effect", "effect.", "effect..x", "Effect.x", "effect.X", ""})
        EXPECT_FALSE(one(name, good)) << name;
    for (const char* entry :
         {"{}", R"({"sources": []})", R"({"sources": [{"driver": "opl", "effect": 1}]})",
          R"({"sources": [{"recording": "a.txt"}]})", R"({"sources": [{"recording": "../a.wav"}]})",
          R"({"sources": [{"recording": "/a.wav"}]})", R"({"sources": [{"midi": "a.wav"}]})",
          R"({"sources": [{"recording": "a.wav", "driver": "any", "effect": 1}]})",
          R"({"sources": [{"recording": "a.wav", "speed": 2}]})",
          R"({"sources": [{"driver": "any"}]})",
          R"({"sources": [{"driver": "any", "effect": 256}]})",
          R"({"sources": [{"driver": "any", "effect": -1}]})",
          R"({"sources": [{"driver": "any", "effect": 1.5}]})",
          R"({"volume": 2, "sources": [{"driver": "any", "effect": 1}]})",
          R"({"priority": -1, "sources": [{"driver": "any", "effect": 1}]})",
          R"({"when_recorded": "later", "sources": [{"driver": "any", "effect": 1}]})",
          R"({"closing": true, "sources": [{"recording": "a.ogg"}]})",
          R"({"new": true, "sources": [{"driver": "any", "effect": 1}]})",
          R"({"class": "tune", "sources": [{"driver": "any", "effect": 1}]})"}) {
        const auto read = one("effect.x", entry);
        ASSERT_FALSE(read) << entry;
        EXPECT_NE(read.error().message.find("effect.x"), std::string::npos) << read.error().message;
    }
    EXPECT_FALSE(audio::cue_map::parse("[]"));
    EXPECT_FALSE(audio::cue_map::parse("{}"));
    EXPECT_FALSE(audio::cue_map::parse(R"({"cues": {}, "numbers": {"1": "effect.x"}})"));
    EXPECT_FALSE(audio::cue_map::parse(R"({"cues": {}, "numbers": {"one": "effect.x"}})"));
}

TEST(cue_map, reads_recordings_midi_and_how_a_cue_is_played) {
    std::vector<std::string> warnings;
    const auto map = audio::cue_map::parse(R"({"soundfont": "music/bank.sf2", "cues": {
        "music.title": {"priority": 3, "volume": 0.5, "closing": true, "sources": [
            {"recording": "audio/Title.FLAC", "loop": true, "loop_start_ms": 1500, "length_ticks": 700},
            {"midi": "music/title.mid", "loop": true, "length_ticks": 600},
            {"driver": "mt32", "effect": 5, "argument": 1}, {"driver": "adlib", "effect": 6}]},
        "control.next": {"when_recorded": "fade_out", "sources": [{"driver": "any", "effect": 7}]},
        "effect.hum": {"sources": [{"recording": "audio/hum.mp3", "loop": true}]}}})",
                                           &warnings);
    ASSERT_TRUE(map) << map.error().message;
    EXPECT_EQ(map->soundfont(), "music/bank.sf2");
    const auto* title = map->find("music.title");
    ASSERT_TRUE(title);
    EXPECT_EQ(title->priority, 3);
    EXPECT_EQ(title->volume, 0.5);
    EXPECT_TRUE(title->closing);
    ASSERT_EQ(title->sources.size(), 4u);
    const auto& recorded = std::get<audio::recording_source>(title->sources[0]);
    EXPECT_EQ(recorded.file, "audio/Title.FLAC");
    EXPECT_TRUE(recorded.loop);
    EXPECT_EQ(recorded.loop_start_ms, 1500u);
    EXPECT_EQ(recorded.length_ticks, 700u);
    EXPECT_EQ(std::get<audio::midi_source>(title->sources[1]).length_ticks, 600u);
    EXPECT_EQ(std::get<audio::driver_source>(title->sources[2]).device, "mt32");
    EXPECT_EQ(title->effect, 5); // (the first driver source's)
    EXPECT_EQ(title->argument, 1);
    EXPECT_EQ(map->find("control.next")->when_recorded, audio::cue::follow::fade_out);
    EXPECT_EQ(map->find("effect.hum")->effect, 0);
    ASSERT_EQ(warnings.size(), 1u); // (a looping MP3 cannot loop without a gap)
    EXPECT_NE(warnings[0].find("audio/hum.mp3"), std::string::npos) << warnings[0];
}

TEST(cue_map, a_layer_goes_over_the_cues_of_their_names_and_tells_of_names_it_does_not_have) {
    auto map = audio::cue_map::parse(two).value();
    std::vector<std::string> warnings;
    const auto added = map.add_layer("mod x", R"({"cues": {
        "effect.a": {"sources": [{"recording": "a.wav"}]},
        "control.b": {"keep_lower": false, "sources": [{"recording": "b.wav"}]},
        "effect.aa": {"sources": [{"recording": "c.wav"}]},
        "effect.new_one": {"new": true, "sources": [{"recording": "d.wav"}]}},
        "numbers": {"9": "effect.new_one"}})",
                                     warnings);
    ASSERT_TRUE(added) << added.error().message;
    const auto* a = map.find("effect.a");
    ASSERT_EQ(a->sources.size(), 2u); // (its own, then the lower one's)
    EXPECT_EQ(std::get<audio::recording_source>(a->sources[0]).file, "a.wav");
    EXPECT_EQ(std::get<audio::driver_source>(a->sources[1]).effect, 3);
    EXPECT_EQ(a->effect, 3);
    EXPECT_EQ(map.by_number(3), a);
    EXPECT_EQ(map.find("control.b")->sources.size(), 1u);
    EXPECT_FALSE(map.find("effect.aa")); // (no lower layer has it, and it does not say it is new)
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].find("mod x"), std::string::npos) << warnings[0];
    EXPECT_NE(warnings[0].find("effect.aa"), std::string::npos) << warnings[0];
    EXPECT_NE(warnings[0].find("nearest: effect.a"), std::string::npos) << warnings[0];
    EXPECT_EQ(map.by_number(9), map.find("effect.new_one"));

    // A layer that cannot be read changes nothing, and says whose it is.
    const auto before = map.names();
    const auto refused = map.add_layer("mod y", R"({"cues": {
        "effect.new_two": {"new": true, "sources": [{"recording": "e.wav"}]},
        "effect.a": {"sources": [{"recording": "a.doc"}]}}})",
                                       warnings);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("mod y"), std::string::npos) << refused.error().message;
    EXPECT_EQ(map.names(), before);
    EXPECT_FALSE(
        map.add_layer("mod y", R"({"cues": {}, "numbers": {"4": "effect.none"}})", warnings));
}

TEST(cue_map, a_layer_keeps_what_it_does_not_name_of_the_cue_beneath) {
    auto map = audio::cue_map::parse(R"({"cues": {
        "music.ending.won": {"closing": true, "priority": 4, "volume": 0.5,
            "sources": [{"recording": "won.ogg", "length_ticks": 700}]},
        "control.next": {"when_recorded": "fade_out", "sources": [{"driver": "any", "effect": 3}]}}})")
                   .value();
    std::vector<std::string> warnings;
    const auto added = map.add_layer("mod x", R"({"cues": {
        "music.ending.won": {"sources": [{"recording": "louder.flac", "length_ticks": 800}]},
        "control.next": {"sources": [{"recording": "next.wav"}]}}})",
                                     warnings);
    ASSERT_TRUE(added) << added.error().message;
    const auto* won = map.find("music.ending.won");
    EXPECT_TRUE(won->closing);
    EXPECT_EQ(won->priority, 4);
    EXPECT_EQ(won->volume, 0.5);
    EXPECT_EQ(map.find("control.next")->when_recorded, audio::cue::follow::fade_out);
    // What it names replaces what is beneath.
    ASSERT_TRUE(map.add_layer("mod y",
                              R"({"cues": {"music.ending.won": {"closing": false, "volume": 1,
        "sources": [{"recording": "quiet.wav"}]}}})",
                              warnings));
    EXPECT_FALSE(map.find("music.ending.won")->closing);
    EXPECT_EQ(map.find("music.ending.won")->volume, 1.0);
    // A recording over a tune the game waits for must say how long the game waits.
    auto again = audio::cue_map::parse(R"({"cues": {"music.ending.won": {"closing": true,
        "sources": [{"driver": "any", "effect": 9}]}}})")
                     .value();
    EXPECT_FALSE(again.add_layer("mod z", R"({"cues": {"music.ending.won": {
        "sources": [{"recording": "won.ogg"}]}}})",
                                 warnings));
}

TEST(cue_player, plays_names_and_numbers_on_the_driver) {
    const auto map = audio::cue_map::parse(two);
    ASSERT_TRUE(map);
    noted driver;
    audio::cue_player player(*map, driver);
    std::vector<std::string> unknown;
    player.on_unknown([&](std::string_view name) { unknown.emplace_back(name); });
    player.play("effect.a");
    player.play_number(3);
    player.play_number(200); // (no cue means it: the driver is given the number)
    player.play("effect.c");
    player.play("effect.c");
    EXPECT_EQ(driver.played, (std::vector<std::pair<int, int>>{{3, 2}, {3, 2}, {200, 0}}));
    EXPECT_EQ(unknown, std::vector<std::string>{"effect.c"});
    player.stop();
    EXPECT_EQ(driver.stops, 1);
    driver.done = false;
    EXPECT_FALSE(player.closing_tune_done());
}

class shipped_cues : public ::testing::TestWithParam<const char*> {};

TEST_P(shipped_cues, name_every_effect_of_the_sound_driver) {
    const std::string game = GetParam();
    const auto data = shipped_game_data("starspeed." + game);
    ASSERT_TRUE(data) << data.error().message;
    const auto adlib = sound_data::parse(sound_data::embedded(game));
    const auto mt32 = sound_data::parse_mt32(sound_data::embedded(game + "_mt32"));
    ASSERT_TRUE(adlib);
    ASSERT_TRUE(mt32);
    const int count = static_cast<int>(adlib->scripts.effects.size());
    ASSERT_EQ(mt32->scripts.effects.size(), adlib->scripts.effects.size());
    for (int n = 0; n < count; ++n) {
        const auto* c = data->cues.by_number(n);
        ASSERT_TRUE(c) << "effect " << n;
        EXPECT_EQ(c->effect, n) << c->name;
    }
    EXPECT_FALSE(data->cues.by_number(count));
    // A name's class is what the effect is to the player's settings.
    for (const auto& name : data->cues.names()) {
        const auto* c = data->cues.find(name);
        ASSERT_LT(c->effect, count) << name;
        const auto kind = audio::kind_of_cue(adlib->scripts, adlib->layout, c->effect);
        EXPECT_EQ(static_cast<int>(c->kind), static_cast<int>(kind)) << name;
    }
}

TEST_P(shipped_cues, have_every_name_the_program_asks_for) {
    const std::string game = GetParam();
    const auto data = shipped_game_data("starspeed." + game);
    ASSERT_TRUE(data);
    std::vector<cues::name> wanted{cues::stop,
                                   cues::silence,
                                   cues::title,
                                   cues::menu_departure,
                                   cues::confirm,
                                   cues::refused,
                                   cues::launch,
                                   cues::hit,
                                   cues::system_damaged,
                                   cues::ship_engines_start,
                                   cues::craft_engines_start,
                                   cues::engines_quiet,
                                   cues::ship_hum,
                                   cues::craft_hum,
                                   cues::drive_slowing,
                                   cues::pass_by,
                                   cues::passage_gone_by,
                                   cues::gun_ready,
                                   cues::pod_rush,
                                   cues::engine_room,
                                   cues::mine,
                                   cues::bay_arrival,
                                   cues::bay_turn,
                                   cues::bay_doors,
                                   cues::bay_doors_open,
                                   cues::ending_start,
                                   cues::ending_page};
    wanted.insert(wanted.end(), cues::ending_scene.begin(), cues::ending_scene.end());
    wanted.insert(wanted.end(), cues::ending_outcome.begin(), cues::ending_outcome.end());
    for (const auto name : wanted)
        EXPECT_TRUE(data->cues.find(name)) << name;
    for (const auto& s : data->species_list)
        EXPECT_TRUE(data->cues.find(std::string(cues::talk_prefix) + s.name)) << s.name;
    EXPECT_EQ(data->cues.find(cues::opening_next) != nullptr, game == "hyperspeed");
}

INSTANTIATE_TEST_SUITE_P(games, shipped_cues, ::testing::Values("lightspeed", "hyperspeed"),
                         [](const auto& info) { return std::string(info.param); });

} // namespace

namespace places {

constexpr auto beds = R"({"cues": {
    "ambience.cabin": {"sources": [{"recording": "cabin.wav", "loop": true}]},
    "ambience.hall": {"volume": 0.5, "sources": [{"recording": "hall.wav", "loop": true}]}},
  "places": {"cockpit": "ambience.cabin", "room.hall": "ambience.hall", "main_menu": null,
             "scene3d.*": null}})";

/// A mono WAV file of `frames` frames at 22,050 Hz, all of one value.
starspeed::core::byte_vector wav(std::size_t frames, std::int16_t value) {
    starspeed::core::byte_vector out;
    const auto text = [&out](const char* t) {
        for (; *t; ++t)
            out.push_back(static_cast<std::uint8_t>(*t));
    };
    const auto word = [&out](std::uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i)
            out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
    };
    const auto size = static_cast<std::uint32_t>(2 * frames);
    text("RIFF"), word(36 + size, 4), text("WAVEfmt "), word(16, 4), word(1, 2), word(1, 2);
    word(22050, 4), word(44100, 4), word(2, 2), word(16, 2), text("data"), word(size, 4);
    for (std::size_t i = 0; i < frames; ++i)
        word(static_cast<std::uint16_t>(value), 2);
    return out;
}

TEST(cue_places, say_what_each_screen_sounds_like) {
    const auto map = audio::cue_map::parse(beds);
    ASSERT_TRUE(map) << map.error().message;
    EXPECT_TRUE(map->has_places());
    EXPECT_EQ(map->find("ambience.cabin")->kind, audio::cue_class::ambience);
    EXPECT_EQ(map->bed_of("cockpit"), "ambience.cabin");
    EXPECT_EQ(map->bed_of("room.hall"), "ambience.hall");
    EXPECT_EQ(map->bed_of("main_menu"), "");
    EXPECT_EQ(map->bed_of("scene3d.arrival"), "");
    EXPECT_FALSE(map->bed_of("chart"));
    EXPECT_FALSE(map->bed_of("room.other"));
    EXPECT_FALSE(map->bed_of("scene3d"));
    EXPECT_FALSE(audio::cue_map::parse(R"({"cues": {}})")->has_places());
}

TEST(cue_places, refuse_what_cannot_be_a_background_sound_in_full_sentences) {
    const std::string cue =
        R"({"cues": {"ambience.a": {"sources": [{"recording": "a.wav", "loop": true}]},
                     "effect.b": {"sources": [{"recording": "b.wav"}]}}, "places": )";
    for (const char* places : {R"([])", R"({"cockpit": 3})", R"({"cockpit": ""})", R"({"Cock pit": null})",
                               R"({".*": null})", R"({"cockpit": "ambience.missing"})",
                               R"({"cockpit": "effect.b"})"}) {
        const auto read = audio::cue_map::parse(cue + places + "}");
        ASSERT_FALSE(read) << places;
        EXPECT_NE(read.error().message.find("places"), std::string::npos) << read.error().message;
        EXPECT_EQ(read.error().message.back(), '.') << read.error().message;
    }
    for (const char* source : {R"({"recording": "a.wav"})", R"({"midi": "a.mid", "loop": true})",
                               R"({"driver": "any", "effect": 1})"}) {
        const auto read = audio::cue_map::parse(
            std::string(R"({"cues": {"ambience.a": {"sources": [)") + source + "]}}}");
        ASSERT_FALSE(read) << source;
        EXPECT_NE(read.error().message.find("ambience.a: this is a background sound"),
                  std::string::npos)
            << read.error().message;
    }
}

TEST(cue_places, a_layer_goes_over_them_screen_by_screen) {
    auto map = audio::cue_map::parse(beds);
    ASSERT_TRUE(map);
    std::vector<std::string> warnings;
    ASSERT_TRUE(map->add_layer("mod", R"({"cues": {"ambience.wind": {"new": true,
        "sources": [{"recording": "wind.wav", "loop": true}]}},
        "places": {"cockpit": "ambience.wind", "chart": "ambience.cabin", "room.hall": null}})",
                               warnings));
    EXPECT_EQ(map->bed_of("cockpit"), "ambience.wind");
    EXPECT_EQ(map->bed_of("chart"), "ambience.cabin");
    EXPECT_EQ(map->bed_of("room.hall"), "");
    EXPECT_EQ(map->bed_of("main_menu"), "");
    EXPECT_FALSE(
        map->add_layer("mod", R"({"cues": {}, "places": {"chart": "ambience.none"}})", warnings));
    EXPECT_EQ(map->bed_of("chart"), "ambience.cabin");
}

TEST(cue_places, the_sound_of_a_place_plays_on_until_another_is_asked_for_or_all_is_switched_off) {
    const auto map = audio::cue_map::parse(beds);
    ASSERT_TRUE(map);
    noted driver;
    audio::mixer mixed;
    audio::cue_player player(*map, driver);
    player.play_recordings(mixed, [](std::string_view file)
                                      -> starspeed::core::result<starspeed::core::byte_vector> {
        return wav(1000, file == "cabin.wav" ? 1000 : 2000);
    });
    player.set_stop("control.stop");
    const auto level = [&mixed](double seconds) {
        std::vector<std::int16_t> out(2 * static_cast<std::size_t>(seconds * 22050));
        mixed.render(out, 22050);
        return static_cast<int>(out.back());
    };
    player.set_ambience("ambience.cabin");
    EXPECT_NEAR(level(0.5), 500, 5) << "it rises over a second";
    player.set_ambience("ambience.cabin");
    EXPECT_NEAR(level(1.0), 1000, 1) << "asked for again it does not start again, and it loops";
    EXPECT_EQ(mixed.effects_playing(), 0) << "it takes no effect voice";
    player.play("control.stop");
    mixed.stop_music();
    EXPECT_NEAR(level(0.1), 1000, 1) << "control.stop leaves it";
    // Another one crosses over (the second's volume is a half).
    player.set_ambience("ambience.hall");
    EXPECT_NEAR(level(0.5), 500 + 500, 5);
    EXPECT_NEAR(level(1.0), 1000, 1);
    // The effects switched off silences it, and on again it comes back as it is next said.
    player.set_enabled(true, false);
    player.set_ambience("ambience.hall");
    EXPECT_EQ(level(0.1), 0);
    player.set_enabled(true, true);
    player.set_ambience("ambience.hall");
    EXPECT_NEAR(level(1.5), 1000, 1);
    // Places passed by quickly leave one sound at the end, however little of each was heard (and
    // with no device, which hears none of them).
    for (int i = 0; i < 6; ++i)
        for (const char* place : {"ambience.cabin", "", "ambience.hall"}) {
            player.set_ambience(place);
            if (i > 2)
                level(0.01);
        }
    EXPECT_NEAR(level(1.5), 1000, 1);
    EXPECT_TRUE(mixed.ambience_playing());
    player.stop();
    EXPECT_EQ(level(0.1), 0) << "the sound switched off stops it at once";
    player.set_ambience("ambience.hall");
    EXPECT_NEAR(level(1.5), 1000, 1);
    player.set_ambience("");
    EXPECT_NEAR(level(0.5), 500, 5) << "it falls over a second";
    EXPECT_EQ(level(0.6), 0);
    // It is not to be asked for by name.
    std::string told;
    player.on_trouble([&told](std::string_view what) { told = what; });
    player.play("ambience.cabin");
    EXPECT_EQ(level(0.1), 0);
    EXPECT_NE(told.find("only \"places\""), std::string::npos) << told;
}

TEST(cue_places, a_sound_that_cannot_be_read_is_tried_once_and_none_is_read_with_the_effects_off) {
    const auto map = audio::cue_map::parse(beds);
    ASSERT_TRUE(map);
    noted driver;
    audio::mixer mixed;
    int read = 0, told = 0;
    {
        audio::cue_player player(*map, driver);
        player.play_recordings(mixed, [&read](std::string_view file)
                                          -> starspeed::core::result<starspeed::core::byte_vector> {
            ++read;
            if (file == "hall.wav")
                return starspeed::core::fail(starspeed::core::errc::not_found, "it is not there");
            return wav(1000, 1000);
        });
        player.on_trouble([&told](std::string_view) { ++told; });
        player.set_enabled(true, false);
        for (int tick = 0; tick < 3; ++tick)
            player.set_ambience("ambience.cabin");
        EXPECT_EQ(read, 0);
        player.set_enabled(true, true);
        for (int tick = 0; tick < 3; ++tick)
            player.set_ambience("ambience.hall");
        EXPECT_EQ(read, 1);
        EXPECT_EQ(told, 1);
        EXPECT_FALSE(mixed.ambience_playing());
        player.set_ambience("ambience.cabin");
        EXPECT_TRUE(mixed.ambience_playing());
    }
    EXPECT_FALSE(mixed.ambience_playing()) << "it goes with the player that began it";
}

} // namespace places
