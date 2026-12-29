// starspeed-studio's commands for sounds and music: every sound the game asks for is listed with
// when it is heard, a missing one can be given a file, a swap keeps what belongs to the sound and
// drops what belonged to the old file, and an undo gives every byte back.
#include "audio/cue_map.h"
#include "core/sha256.h"
#include "studio/core/commands.h"
#include "studio/core/data_edit.h"
#include "studio/core/held_game.h"
#include "studio/core/pack_lists.h"
#include "studio/core/project.h"
#include "studio/core/sounds.h"
#include "temp_root.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

std::string slurp(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

studio::studio_session opened(const std::string& name, const std::string& pack = "games/long_ebb") {
    const fs::path work = starspeed::test_files::temp_root() / ("studio_sound_" + name);
    fs::remove_all(work);
    fs::create_directories(work);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / pack, work / "pack", fs::copy_options::recursive);
    auto made = studio::project::open(work / "pack", work / "state");
    EXPECT_TRUE(made) << made.error().message;
    return {std::move(*made), STARSPEED_LAUNCHER, "test"};
}

constexpr const char* small_flight = "packs/examples/small-flight";
constexpr const char* small_trade = "packs/examples/small-trade";

/// Writes a recording of silence: 16 bits, `rate` frames a second.
void record(const fs::path& path, double seconds, int channels = 1, int rate = 8000) {
    fs::create_directories(path.parent_path());
    const auto frames = static_cast<std::uint32_t>(seconds * rate);
    const std::uint32_t size = frames * static_cast<std::uint32_t>(channels) * 2;
    std::ofstream out(path, std::ios::binary);
    const auto put = [&](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i)
            out.put(static_cast<char>((value >> (8 * i)) & 0xFF));
    };
    const auto wide = static_cast<std::uint32_t>(channels);
    out << "RIFF";
    put(36 + size, 4);
    out << "WAVEfmt ";
    put(16, 4), put(1, 2), put(wide, 2), put(static_cast<std::uint32_t>(rate), 4);
    put(static_cast<std::uint32_t>(rate) * wide * 2, 4), put(wide * 2, 2), put(16, 2);
    out << "data";
    put(size, 4);
    out << std::string(size, '\0');
}

json run(studio::studio_session& on, const std::string& command,
         const json& args = json::object()) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_TRUE(done) << command << ": " << done.error().message;
    return done ? *done : json::object();
}

json set(studio::studio_session& on, const std::string& name, const json& values) {
    return run(on, "sound.set", {{"name", name}, {"values", values}});
}

/// Expects the change to be refused with these words, in a full sentence.
void refused(studio::studio_session& on, const std::string& name, const json& values,
             const std::string& words) {
    const auto done = studio::run_command(on, "sound.set", {{"name", name}, {"values", values}});
    ASSERT_FALSE(done) << name << " was not refused";
    EXPECT_NE(done.error().message.find(words), std::string::npos) << done.error().message;
    EXPECT_TRUE(done.error().message.ends_with(".")) << done.error().message;
}

bool says(const json& answer, const std::string& words) {
    return answer.contains("says") && std::ranges::any_of(answer["says"], [&](const json& one) {
               return one.get<std::string>().find(words) != std::string::npos;
           });
}

json sound(studio::studio_session& on, const std::string& name) {
    const json all = run(on, "sound.show")["sounds"];
    for (const auto& one : all)
        if (one["name"] == name)
            return one;
    return json::object();
}

json cues(const studio::studio_session& on) {
    return json::parse(**on.pack.read("cues.json"));
}

} // namespace

TEST(StudioSounds, EveryNameTheProgramAsksForIsKnown) {
    // (The names are read from the header, so that a new one is not forgotten here.)
    const auto header = slurp(fs::path(STARSPEED_SOURCE_DIR) / "games/common/audio/cue_names.h");
    std::set<std::string> known;
    for (const auto& one : studio::program_sounds()) {
        known.emplace(one.name);
        EXPECT_FALSE(studio::kind_of_sound(one.name).empty()) << one.name;
        EXPECT_TRUE(one.when.ends_with(".")) << one.name;
    }
    for (const auto one : studio::sounds_of_the_originals())
        known.emplace(one);
    const std::regex name("\"((music|effect|control|ambience)\\.[a-z0-9_.]*)\"");
    int found = 0;
    for (std::sregex_iterator it(header.begin(), header.end(), name), end; it != end; ++it) {
        const auto one = (*it)[1].str();
        if (one.ends_with(".")) // (what names begin with)
            continue;
        ++found;
        EXPECT_TRUE(known.contains(one)) << one;
    }
    EXPECT_GT(found, 30);
}

TEST(StudioSounds, EachSoundIsListedWithWhenItIsHeardAndWhatIsMissing) {
    auto on = opened("list");
    const json all = run(on, "sound.show");
    std::set<std::string> names;
    for (const auto& one : all["sounds"]) {
        EXPECT_TRUE(names.insert(one["name"].get<std::string>()).second);
        EXPECT_NE(one["state"], "broken") << one.dump();
    }
    const json gun = sound(on, "effect.cockpit.main_gun");
    EXPECT_EQ(gun["state"], "plays");
    EXPECT_EQ(gun["files"]["recording"], "audio/lance.wav");
    EXPECT_EQ(gun["priority"], 3);
    EXPECT_FALSE(gun["heard"].empty());
    EXPECT_EQ(sound(on, "music.talk.sesh")["state"], "plays");
    EXPECT_EQ(sound(on, "ambience.bay")["heard"].size(), 1u);
    // (A number the game's fights ask for, which cues.json gives to nothing.)
    const json struck = sound(on, "effect.fight.struck");
    EXPECT_EQ(struck["state"], "missing");
    EXPECT_EQ(struck["numbers_wanted"], json::array({4}));
    EXPECT_EQ(sound(on, "effect.ui.move")["state"], "unasked");
    // (A script's: the hatch's elevator.)
    EXPECT_FALSE(sound(on, "effect.bay.turn")["named_by"].empty());

    const json missing = run(on, "sound.show", {{"state", "missing"}});
    EXPECT_EQ(missing["sounds"].size(), missing["count"]["missing"].get<std::size_t>());
    EXPECT_FALSE(studio::run_command(on, "sound.show", {{"state", "lost"}}));
}

TEST(StudioSounds, APackIsAskedOnlyForTheSoundsOfItsOwnScreens) {
    auto rooms = opened("rooms", "packs/examples/small-rooms");
    EXPECT_TRUE(sound(rooms, "effect.cockpit.hit").empty());
    EXPECT_TRUE(sound(rooms, "effect.ending.start").empty());
    EXPECT_EQ(sound(rooms, "effect.room.wind")["state"], "plays");
    auto flight = opened("flight", small_flight); // (it has no cues.json at all)
    EXPECT_EQ(sound(flight, "effect.cockpit.hit")["state"], "missing");
    EXPECT_TRUE(sound(flight, "effect.call.placed").empty());
}

TEST(StudioSounds, ASoundIsShownWithItsLengthAndItsValues) {
    auto on = opened("show");
    const json run_of = run(on, "sound.show", {{"name", "effect.drive.run"}});
    EXPECT_GT(run_of["seconds"]["recording"].get<double>(), 3.0);
    std::set<std::string> values;
    for (const auto& one : run_of["values"]) {
        values.insert(one["name"].get<std::string>());
        if (one["name"] == "loop_start_ms") {
            EXPECT_EQ(one["value"], 3000);
        }
    }
    EXPECT_EQ(values, (std::set<std::string>{"recording", "midi", "volume", "priority", "loop",
                                             "loop_start_ms"}));
    const auto none = studio::run_command(on, "sound.show", {{"name", "effect.drive.rnu"}});
    ASSERT_FALSE(none);
    EXPECT_NE(none.error().message.find("effect.drive.run"), std::string::npos);
}

TEST(StudioSounds, AChangeIsOneLineOfTheFileAndAnUndoGivesEveryByteBack) {
    auto on = opened("bytes", small_trade);
    const auto file = on.pack.dir() / "cues.json", ledger = on.pack.dir() / "ASSETS.toml";
    const auto was = slurp(file), listed = slurp(ledger);
    const json answer = set(on, "effect.trade.deal", {{"volume", 0.5}, {"priority", 7}});
    EXPECT_TRUE(says(answer, "checksum of cues.json"));
    run(on, "save");
    const auto now = slurp(file);
    EXPECT_NE(now.find("\"effect.trade.deal\": {\"priority\": 7, \"volume\": 0.5, \"sources\": "),
              std::string::npos)
        << now;
    EXPECT_EQ(std::ranges::count(now, '\n'), std::ranges::count(was, '\n'));
    EXPECT_EQ(studio::checksum_in(slurp(ledger), "cues.json"),
              starspeed::core::sha256_hex(
                  std::span(reinterpret_cast<const std::uint8_t*>(now.data()), now.size())));
    run(on, "undo");
    EXPECT_EQ(slurp(file), was);
    EXPECT_EQ(slurp(ledger), listed);

    const json preview =
        run(on, "sound.set",
            {{"name", "effect.trade.deal"}, {"values", {{"volume", 0.1}}}, {"preview", true}});
    EXPECT_EQ(preview["changes"][0]["now"], 0.1);
    EXPECT_EQ(cues(on)["cues"]["effect.trade.deal"]["volume"], 0.8);
}

TEST(StudioSounds, AMissingSoundIsGivenAFileAndTheNumberItIsAskedForBy) {
    auto on = opened("missing");
    record(on.pack.dir() / "audio/struck.wav", 0.5);
    const json answer = set(on, "effect.fight.struck", {{"recording", "audio/struck.wav"}});
    EXPECT_TRUE(says(answer, "by the number 4"));
    EXPECT_EQ(cues(on)["numbers"]["4"], "effect.fight.struck");
    EXPECT_EQ(sound(on, "effect.fight.struck")["state"], "plays");
}

TEST(StudioSounds, APackWithoutSoundsGetsItsFirst) {
    auto on = opened("first", small_flight);
    refused(on, "effect.ui.confirm", {{"volume", 0.5}}, "is not there yet");
    record(on.pack.dir() / "audio/confirm.wav", 0.2);
    set(on, "effect.ui.confirm", {{"recording", "audio/confirm.wav"}, {"volume", 0.6}});
    run(on, "save");
    ASSERT_TRUE(starspeed::audio::cue_map::parse(slurp(on.pack.dir() / "cues.json")));
    EXPECT_EQ(sound(on, "effect.ui.confirm")["volume"], 0.6);
    set(on, "effect.ui.refused", {{"recording", "audio/confirm.wav"}});
    // (Each on a line of its own.)
    EXPECT_NE((*on.pack.read("cues.json"))->find("\n    \"effect.ui.refused\": "),
              std::string::npos);
    run(on, "undo");
    run(on, "undo");
    EXPECT_FALSE(fs::exists(on.pack.dir() / "cues.json"));
}

TEST(StudioSounds, ATalksTuneIsGivenANumberThePeopleHave) {
    auto on = opened("tune", small_trade);
    const json missing = run(on, "sound.show", {{"state", "missing"}})["sounds"];
    const auto tune = std::ranges::find_if(missing, [](const json& one) {
        return one["name"].get<std::string>().starts_with("music.talk.");
    });
    ASSERT_NE(tune, missing.end()) << missing.dump(1);
    const auto name = (*tune)["name"].get<std::string>();
    set(on, name, {{"recording", "audio/lamp_song.wav"}});
    const auto game = studio::read_game(on.pack);
    ASSERT_TRUE(game);
    const auto& data = game->data();
    const auto people = std::ranges::find_if(
        data.species_list, [&](const auto& one) { return "music.talk." + one.name == name; });
    ASSERT_NE(people, data.species_list.end());
    ASSERT_TRUE(people->presentation.talk_tune);
    ASSERT_TRUE(data.cues.by_number(*people->presentation.talk_tune));
    EXPECT_EQ(data.cues.by_number(*people->presentation.talk_tune)->name, name);
    const auto* const silence = data.cues.find("control.silence");
    ASSERT_TRUE(silence);
    EXPECT_EQ(data.cues.by_number(silence->effect), silence);
    const json now = sound(on, name);
    EXPECT_EQ(now["state"], "plays");
    EXPECT_EQ(now["loop"], true);
}

TEST(StudioSounds, ASwapKeepsWhatIsTheSoundsAndDropsWhatWasTheOldFiles) {
    auto on = opened("swap");
    record(on.pack.dir() / "audio/hum.wav", 2.0);
    const json drive = set(on, "effect.drive.run", {{"recording", "audio/hum.wav"}});
    EXPECT_TRUE(says(drive, "starts again from its beginning"));
    const json run_of = cues(on)["cues"]["effect.drive.run"];
    EXPECT_EQ(run_of["sources"][0], json({{"recording", "audio/hum.wav"}, {"loop", true}}));
    EXPECT_EQ(run_of["volume"], 0.5);
    refused(on, "effect.drive.run", {{"loop_start_ms", 2500}}, "2 seconds long");

    // (A tune the game waits for is counted anew; the MT-32's file before it is still played
    // there.)
    const json end = set(on, "music.ending.outcome_1", {{"recording", "audio/hum.wav"}});
    EXPECT_EQ(cues(on)["cues"]["music.ending.outcome_1"]["sources"][1]["length_ticks"], 140);
    EXPECT_TRUE(says(end, "on an MT-32 hear music/ending_wintering_mt32.mid"));
    // (So is a MIDI file that stands before the recording, by everyone.)
    auto before = opened("swap_midi_first");
    record(before.pack.dir() / "audio/hum.wav", 2.0);
    auto changed = cues(before);
    auto& sources = changed["cues"]["music.ending.outcome_1"]["sources"];
    sources = json::array({sources[2], sources[1]});
    std::ofstream(before.pack.dir() / "cues.json") << changed.dump(2);
    EXPECT_TRUE(says(set(before, "music.ending.outcome_1", {{"recording", "audio/hum.wav"}}),
                     "music/ending_wintering_gm.mid first"));
    const json title = set(on, "music.title", {{"recording", "audio/hum.wav"}, {"mt32", nullptr}});
    EXPECT_FALSE(says(title, "MT-32"));
    EXPECT_EQ(cues(on)["cues"]["music.title"]["sources"].size(), 2u);
}

TEST(StudioSounds, WhatAPacksOwnChecksStillAskForIsSaid) {
    auto on = opened("own_checks");
    const auto file = on.pack.dir() / "audio/hum.wav";
    record(file, 2.0);
    const json given = set(on, "effect.cockpit.klaxon", {{"recording", "audio/hum.wav"}});
    const auto bytes = slurp(file);
    EXPECT_TRUE(says(given, "in ASSETS.toml and ledger/audio.toml, and audio/hum.wav is not "
                            "listed."));
    EXPECT_TRUE(
        says(given, "Its sha256 is " +
                        starspeed::core::sha256_hex(std::span(
                            reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()))));
    EXPECT_TRUE(says(given, "tools/check_ledger_audio.py, tools/check_levels.py"));
    // (One that is listed, and a sound made softer, leave less to do or nothing.)
    const json known = set(on, "effect.cockpit.klaxon", {{"recording", "audio/klaxon.wav"}});
    EXPECT_FALSE(says(known, "is not listed"));
    EXPECT_TRUE(says(known, "checks of its own"));
    EXPECT_FALSE(says(set(on, "effect.cockpit.klaxon", {{"volume", 0.1}}), "checks of its own"));
    EXPECT_TRUE(says(set(on, "effect.cockpit.klaxon", {{"volume", 0.9}}), "too loud together"));
    // A pack without such lists and checks is told of none.
    auto small = opened("own_checks_none", small_trade);
    fs::remove(small.pack.dir() / "ASSETS.toml");
    record(small.pack.dir() / "audio/hum.wav", 2.0);
    const json there = set(small, "effect.trade.deal", {{"recording", "audio/hum.wav"}});
    EXPECT_FALSE(says(there, "is not listed"));
    EXPECT_FALSE(says(there, "checks of its own"));
}

TEST(StudioSounds, MusicForTheMt32AloneIsWarnedOf) {
    auto on = opened("mt32_alone");
    const json only = set(on, "music.title", {{"recording", nullptr}, {"midi", nullptr}});
    EXPECT_TRUE(says(only, "Most players do not hear the game on an MT-32, and they hear nothing"));
    run(on, "undo");
    EXPECT_FALSE(says(set(on, "music.title", {{"mt32", nullptr}}), "MT-32"));
}

TEST(StudioSounds, WhatTheGameCannotPlayIsRefusedInASentence) {
    auto on = opened("refusals");
    record(on.pack.dir() / "audio/six.wav", 0.1, 6);
    std::ofstream(on.pack.dir() / "audio/broken.wav") << "no sound";
    const std::string gun = "effect.cockpit.main_gun";
    refused(on, gun, {{"recording", "audio/none.wav"}}, "There is no file audio/none.wav");
    refused(on, gun, {{"recording", "audio/six.wav"}}, "one or two");
    refused(on, gun, {{"recording", "audio/broken.wav"}}, "WAV, OGG, FLAC and MP3");
    refused(on, gun, {{"recording", "music/title_gm.mid"}}, "audio/door.wav");
    refused(on, gun, {{"mt32", "music/title_gm.mid"}}, "Only music");
    refused(on, gun, {{"recording", nullptr}}, "nothing left to play");
    refused(on, gun, {{"volume", 70}}, "for example 0.7");
    refused(on, gun, {{"priority", 101}}, "from 0 to 100");
    refused(on, gun, {{"loop", "yes"}}, "must be true");
    refused(on, gun, {{"loop_start_ms", 5}}, "Give loop=true");
    refused(on, gun, {{"pitch", 2}}, "Its values are");
    refused(on, gun, json::object(), "at least one value");
    refused(on, "music.title", {{"priority", 2}}, "Only an effect");
    refused(on, "music.ending.outcome_1", {{"loop", true}}, "waits for the end");
    refused(on, "ambience.bay", {{"loop", false}}, "always starts again");
    refused(on, "ambience.bay", {{"midi", "music/title_gm.mid"}}, "must be a recording");
    refused(on, "control.silence", {{"volume", 1}}, "not one to hear");
    refused(on, "music.opening.next", {{"recording", "audio/lance.wav"}}, "never asks");
    refused(on, "effect.cockpit.man_gun", {{"recording", "audio/lance.wav"}},
            "effect.cockpit.main_gun");
    refused(on, "Bang!", {{"recording", "audio/lance.wav"}}, "effect.room.door");
    const auto by_place = studio::run_command(
        on, "set.set", {{"file", "cues.json"}, {"at", "soundfont"}, {"value", "a.sf2"}});
    ASSERT_FALSE(by_place);
    EXPECT_NE(by_place.error().message.find("Use sound.set"), std::string::npos);
    const auto by_data = studio::run_command(
        on, "data.set", {{"file", "cues.json"}, {"at", "soundfont"}, {"value", "a.sf2"}});
    ASSERT_FALSE(by_data);
    EXPECT_NE(by_data.error().message.find("sound.set"), std::string::npos);
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioSounds, ASoundForAScriptIsMadeWhenItIsSaidToBeNew) {
    auto on = opened("new");
    const json made = run(on, "sound.set",
                          {{"name", "effect.room.creak"},
                           {"values", {{"recording", "audio/lance.wav"}, {"loop", true}}},
                           {"new", true}});
    EXPECT_TRUE(says(made, "Nothing asks for effect.room.creak yet"));
    EXPECT_TRUE(says(made, "until a script ends it"));
    EXPECT_EQ(sound(on, "effect.room.creak")["state"], "unasked");
}
