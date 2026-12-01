// The data the build ships: the sound scripts read back as written, and the conversations name the world's bytes as it does.
#include "audio/mt32_synth.h"
#include "game_data.h"
#include "games/common/audio/embedded_sound.h"
#include "games/common/audio/sound_data.h"
#include "games/common/world/world_fields.h"
#include "games/hyperspeed/hyperspeed_sound.h"
#include "games/lightspeed/lightspeed_sound.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <tuple>

using namespace starspeed;
namespace fs = std::filesystem;

namespace {
/// A game's shipped descriptions, by its folder's name.
const auto& shipped(std::string_view game) {
    using namespace starspeed::games;
    return game == "lightspeed" ? lightspeed::shipped_sound() : hyperspeed::shipped_sound();
}
const auto& shipped_mt32(std::string_view game) {
    using namespace starspeed::games;
    return game == "lightspeed" ? lightspeed::shipped_mt32_sound()
                                : hyperspeed::shipped_mt32_sound();
}
} // namespace

TEST(sound_data, the_shipped_files_read_back_as_written) {
    for (const char* game : {"lightspeed", "hyperspeed"}) {
        const auto text = std::string(games::sound_data::embedded(game));
        const auto d = games::sound_data::parse(text);
        ASSERT_TRUE(d) << game << ": " << d.error().message;
        EXPECT_EQ(games::sound_data::write(*d), text) << game;
    }
}

TEST(sound_data, the_shipped_descriptions_have_every_effect_and_callback) {
    EXPECT_EQ(games::lightspeed::sound_layout().effects, 62);
    EXPECT_EQ(games::lightspeed::sound_scripts().effects.size(), 62u);
    EXPECT_EQ(games::lightspeed::sound_scripts().callbacks.size(), 42u);
    EXPECT_EQ(games::hyperspeed::sound_layout().effects, 75);
    EXPECT_EQ(games::hyperspeed::sound_scripts().effects.size(), 75u);
}

// What the settings' music and effects switches silence.
TEST(sound_data, each_cue_is_music_an_effect_or_a_control) {
    using audio::cue_kind;
    for (const char* game : {"lightspeed", "hyperspeed"}) {
        const auto& d = shipped(game);
        auto kind = [&](int cue) { return audio::kind_of_cue(d.scripts, d.layout, cue); };
        EXPECT_EQ(kind(2), cue_kind::music) << game << ": the opening tune";
        for (int talk = 30; talk <= 47; ++talk)
            EXPECT_EQ(kind(talk), cue_kind::music) << game << " " << talk;
        for (const int stop : {0, 1, 28})
            EXPECT_EQ(kind(stop), cue_kind::control) << game << " " << stop;
        for (const int fight : {3, 4, 5, 9, 10, 12, 22})
            EXPECT_EQ(kind(fight), cue_kind::effect) << game << " " << fight;
        EXPECT_EQ(kind(7), cue_kind::effect) << game << ": a sweep";
        EXPECT_EQ(kind(1000), cue_kind::control);
    }
    const auto& hs = shipped("hyperspeed");
    EXPECT_EQ(audio::kind_of_cue(hs.scripts, hs.layout, 0x4A), cue_kind::music) << "carries the opening's tune on";
}

// The MT-32 drivers take the same effect numbers as the AdLib ones, so each means the same to the settings.
TEST(sound_data, the_mt32_descriptions_have_the_same_cues) {
    for (const char* game : {"lightspeed", "hyperspeed"}) {
        const auto& adlib = shipped(game);
        const auto& mt32 = shipped_mt32(game);
        ASSERT_EQ(mt32.scripts.effects.size(), adlib.scripts.effects.size()) << game;
        EXPECT_EQ(mt32.scripts.callbacks.size(), adlib.scripts.callbacks.size()) << game;
        for (int cue = 0; cue < adlib.layout.effects; ++cue)
            EXPECT_EQ(static_cast<int>(audio::mt32_driver::kind(mt32.scripts, mt32.layout, cue)),
                      static_cast<int>(audio::kind_of_cue(adlib.scripts, adlib.layout, cue)))
                << game << " " << cue;
    }
    EXPECT_FALSE(games::sound_data::parse_mt32("not json"));
    EXPECT_FALSE(games::sound_data::parse_mt32("{\"layout\": {}}"));
}

namespace {

struct byte_sink : audio::midi_sink {
    std::vector<std::uint8_t> bytes;
    void write(std::uint8_t byte) override { bytes.push_back(byte); }
};


/// The driver of whichever game `files` hold (the file says itself which game's it is).
std::unique_ptr<audio::mt32_driver> make_driver(const vfs::vfs& files, audio::midi_sink& synth, std::string& error) {
    const auto period = std::chrono::microseconds(14286);
    auto driver = games::lightspeed::make_mt32_driver(files, synth, period, error);
    if (!driver)
        driver = games::hyperspeed::make_mt32_driver(files, synth, period, error);
    return driver;
}

/// The system-exclusive messages in a MIDI stream: of each, the address and data (the header, checksum and end left off).
std::vector<std::vector<std::uint8_t>> system_messages(const std::vector<std::uint8_t>& bytes) {
    std::vector<std::vector<std::uint8_t>> out;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (bytes[i] != 0xF0)
            continue;
        std::size_t end = i + 1;
        while (end < bytes.size() && bytes[end] < 0x80)
            ++end;
        if (end < bytes.size() && bytes[end] == 0xF7 && end - i > 8)
            out.emplace_back(bytes.begin() + static_cast<std::ptrdiff_t>(i + 5),
                             bytes.begin() + static_cast<std::ptrdiff_t>(end - 1));
        i = end;
    }
    return out;
}

} // namespace

// The player's own MT-32 driver: what it uploads is a well-formed list of system-exclusive messages.
TEST(mt32_data, the_games_driver_uploads_checked_messages) {
    int tried = 0;
    for (const auto& dir : starspeed::test::data_dirs()) {
        vfs::vfs files;
        auto source = vfs::directory_source::open(dir);
        if (!source)
            continue;
        files.mount("game", std::move(*source));
        if (!files.exists("rsound.lt"))
            continue;
        byte_sink synth;
        std::string error;
        auto driver = make_driver(files, synth, error);
        const bool hyper = driver && driver->effects() == games::hyperspeed::mt32_sound_layout().effects;
        ASSERT_TRUE(driver) << dir << ": " << error;
        ++tried;
        int messages = 0;
        for (std::size_t i = 0; i < synth.bytes.size(); ++i) {
            if (synth.bytes[i] != 0xF0)
                continue;
            std::size_t end = i + 1;
            while (end < synth.bytes.size() && synth.bytes[end] < 0x80)
                ++end;
            ASSERT_LT(end, synth.bytes.size()) << dir;
            ASSERT_EQ(synth.bytes[end], 0xF7) << dir << " message " << messages;
            ASSERT_GT(end - i, 8u);
            EXPECT_EQ(synth.bytes[i + 1], 0x41) << "Roland's";
            EXPECT_EQ(synth.bytes[i + 3], 0x16) << "the MT-32's";
            int sum = 0;
            for (std::size_t k = i + 5; k < end; ++k)
                sum += synth.bytes[k];
            EXPECT_EQ(sum % 128, 0) << dir << " message " << messages;
            ++messages;
            i = end;
        }
        // The list, between the display's message of the silencing before it and (one game) after it.
        EXPECT_EQ(messages, hyper ? 1 + 56 : 1 + 52 + 1) << dir;

        // A tune is heard, and the closing tune is never waited for.
        synth.bytes.clear();
        driver->play(2);
        for (int i = 0; i < 140; ++i)
            driver->tick();
        int notes = 0;
        for (const auto byte : synth.bytes)
            notes += (byte & 0xF0) == 0x90;
        EXPECT_GT(notes, 0) << dir;
        EXPECT_TRUE(driver->closing_tune_done());
        driver->set_enabled(false, true);
        synth.bytes.clear();
        driver->play(2);
        EXPECT_TRUE(synth.bytes.empty()) << "music off";
    }
    if (tried == 0) {
        starspeed::test::missing_data("no game with an MT-32 driver");
        GTEST_SKIP() << "STARSPEED_DATA has no game with an MT-32 driver";
    }
}

// The player's driver, played on the synthesiser with the player's ROMs: the sounds arrive in its memory, the first
// message on its display, and a tune and an effect are heard.
TEST(mt32_data, the_synthesiser_takes_the_games_sounds_and_plays_them) {
    const char* roms_dir = std::getenv("STARSPEED_MT32_ROMS");
    if (!audio::mt32_available() || !roms_dir)
        GTEST_SKIP() << "no synthesiser in this build, or STARSPEED_MT32_ROMS is not set";
    const auto roms = audio::choose_mt32_roms(audio::scan_mt32_roms(roms_dir));
    ASSERT_TRUE(roms) << "no complete set of ROMs in " << roms_dir;
    const auto searched = audio::find_mt32_roms(std::vector<fs::path>{"", "/no/such/folder", roms_dir});
    ASSERT_TRUE(searched);
    EXPECT_EQ(searched->name, roms->name);
    int tried = 0;
    for (const auto& dir : starspeed::test::data_dirs()) {
        vfs::vfs files;
        auto source = vfs::directory_source::open(dir);
        if (!source)
            continue;
        files.mount("game", std::move(*source));
        if (!files.exists("rsound.lt"))
            continue;
        ++tried;
        std::string error;
        auto synth = audio::mt32_synth::create(*roms, 44100, error);
        ASSERT_TRUE(synth) << error;

        // What the driver sends, kept as it goes through to the synthesiser.
        struct tap : audio::midi_sink {
            audio::mt32_synth& synth;
            std::vector<std::uint8_t> bytes;
            explicit tap(audio::mt32_synth& s) : synth(s) {}
            void write(std::uint8_t b) override { bytes.push_back(b), synth.write(b); }
            void advance(std::chrono::nanoseconds t) override { synth.advance(t); }
        } line(*synth);
        auto driver = make_driver(files, line, error);
        ASSERT_TRUE(driver) << error;
        std::vector<std::int16_t> out(2 * 4410);
        auto play = [&](int ticks) { // returns how many samples were loud
            int loud = 0;
            for (int t = 0; t < ticks; ++t) {
                driver->tick();
                out.assign(2 * 630, 0); // (a tick's worth at 44100 Hz)
                synth->render(out, 44100);
                for (const auto v : out)
                    loud += std::abs(v) > 300;
            }
            return loud;
        };
        play(35);

        const auto messages = system_messages(line.bytes);
        ASSERT_GT(messages.size(), 50u);
        const auto& first = messages.front(); // (address, then data)
        const std::string text(first.begin() + 3, first.end());
        EXPECT_EQ(synth->display().substr(0, text.size()), text) << dir;
        int timbres = 0;
        for (const auto& m : messages) {
            if (m[0] != 0x08) // the memory of the player's own sounds, kept as sent
                continue;
            const std::uint32_t address = static_cast<std::uint32_t>(m[0] << 16 | m[1] << 8 | m[2]);
            std::vector<std::uint8_t> held(14); // the name and the first settings of the sound
            synth->read_memory(address, held);
            EXPECT_EQ(held, std::vector<std::uint8_t>(m.begin() + 3, m.begin() + 17)) << dir << " sound " << timbres;
            ++timbres;
        }
        EXPECT_GT(timbres, 40) << dir;

        driver->play(2);
        EXPECT_GT(play(210), 5000) << dir << ": the opening tune is heard";
        driver->stop();
        play(140);
        EXPECT_LT(play(35), 500) << dir << ": and stops";
        driver->play(0xD);
        EXPECT_GT(play(70), 500) << dir << ": an effect is heard";
    }
    if (tried == 0) {
        starspeed::test::missing_data("no game with an MT-32 driver");
        GTEST_SKIP() << "STARSPEED_DATA has no game with an MT-32 driver";
    }
}

TEST(sound_data, a_bad_file_is_refused) {
    EXPECT_FALSE(games::sound_data::parse("not json"));
    EXPECT_FALSE(games::sound_data::parse("{\"layout\": {}}"));
}

#include <filesystem>

#include "ext/mod_discovery.h"

TEST(data_mods, the_example_mod_changes_one_sound_effect_of_either_game_and_device) {
    using namespace starspeed;
    for (const bool later : {false, true}) {
        vfs::vfs files;
        files.mount("game", std::make_unique<vfs::memory_source>());
        const auto adlib =
            later ? games::hyperspeed::shipped_sound() : games::lightspeed::shipped_sound();
        const auto mt32 = later ? games::hyperspeed::shipped_mt32_sound()
                                : games::lightspeed::shipped_mt32_sound();
        const std::string module = later ? "starspeed.hyperspeed" : "starspeed.lightspeed";
        const auto found = ext::find_player_mods(
            std::filesystem::path(STARSPEED_SOURCE_DIR) / "mods" / "examples",
            std::vector<std::string>{"engine-start-sound"}, {}, {{module}, {module}});
        ASSERT_TRUE(found) << found.error().message;
        ASSERT_EQ(found->mods.size(), 1u) << module;
        ASSERT_TRUE(ext::mount_player_mods(files, *found));
        const auto changed = games::sound_data::for_game(files, adlib);
        const auto changed_mt32 = games::sound_data::mt32_for_game(files, mt32);
        ASSERT_TRUE(changed) << changed.error().message;
        ASSERT_TRUE(changed_mt32) << changed_mt32.error().message;
        for (const auto& [now, shipped, was, is] :
             {std::tuple{&changed->scripts, &adlib.scripts, 46, 47},
              std::tuple{&changed_mt32->scripts, &mt32.scripts, 18, 45}}) {
            ASSERT_EQ(shipped->effects[7].size(), 1u);
            EXPECT_EQ(shipped->effects[7][0].a, was);
            ASSERT_EQ(now->effects[7].size(), 1u);
            EXPECT_EQ(now->effects[7][0].a, is);
            // Everything else is the game's.
            auto expected = games::sound_data::description{adlib.layout, *shipped};
            expected.scripts.effects[7][0].a = is;
            EXPECT_EQ(games::sound_data::write({adlib.layout, *now}),
                      games::sound_data::write(expected));
        }
    }
}

TEST(sound_data, a_mods_changes_are_read_over_the_game_and_over_one_another) {
    using namespace starspeed;
    const auto shipped = games::lightspeed::shipped_sound();
    vfs::vfs files;
    files.mount("game", std::make_unique<vfs::memory_source>());
    const auto mod = [&](const char* name, std::string_view text) {
        auto source = std::make_unique<vfs::memory_source>();
        source->add("sound.json", text);
        files.mount(name, std::move(source));
    };
    mod("first", R"({"effects": {"7": [{"op": "laser", "a": 1}], "8": []}})");
    mod("second", R"({"effects": {"7": [{"op": "laser", "a": 2}]}, "callbacks": {"0": []}})");
    const auto both = games::sound_data::for_game(files, shipped);
    ASSERT_TRUE(both) << both.error().message;
    EXPECT_EQ(both->scripts.effects[7].at(0).a, 2);
    EXPECT_TRUE(both->scripts.effects[8].empty());
    EXPECT_TRUE(both->scripts.callbacks.at(0).empty());
    EXPECT_EQ(both->scripts.effects.size(), shipped.scripts.effects.size());
    // A whole description takes the place of what is beneath it, and changes go on top of it.
    auto whole = shipped;
    whole.scripts.effects[9].clear();
    mod("whole", games::sound_data::write(whole));
    mod("last", R"({"effects": {"10": []}})");
    const auto after = games::sound_data::for_game(files, shipped);
    ASSERT_TRUE(after) << after.error().message;
    EXPECT_EQ(after->scripts.effects[7].at(0).a, shipped.scripts.effects[7].at(0).a);
    EXPECT_TRUE(after->scripts.effects[9].empty());
    EXPECT_TRUE(after->scripts.effects[10].empty());
}

TEST(sound_data, bad_changes_are_refused_and_name_the_mod) {
    using namespace starspeed;
    const auto shipped = games::lightspeed::shipped_sound();
    for (const char* bad :
         {"{}", "[]", "x", R"({"effects": []})", R"({"effects": {}})", R"({"effect": {"7": []}})",
          R"({"effects": {"07": []}})", R"({"effects": {"-1": []}})",
          R"({"effects": {"62000": []}})", R"({"effects": {"7": {}}})",
          R"({"effects": {"7": [{"op": "nothing"}]}})",
          R"({"effects": {"7": [{"op": "laser", "a": "x"}]}})",
          R"({"effects": {"7": [{"op": "laser", "require_playing": 3}]}})", R"({"layout": 1})",
          R"({"layout": {"data_paragraph": "x"}, "effects": [], "callbacks": []})"}) {
        vfs::vfs files;
        auto source = std::make_unique<vfs::memory_source>();
        source->add("sound.json", bad);
        source->add("mt32.json", bad);
        files.mount("my-mod", std::move(source));
        const auto read = games::sound_data::for_game(files, shipped);
        ASSERT_FALSE(read) << bad;
        EXPECT_NE(read.error().message.find("my-mod"), std::string::npos) << read.error().message;
        EXPECT_FALSE(
            games::sound_data::mt32_for_game(files, games::lightspeed::shipped_mt32_sound()))
            << bad;
    }
}

TEST(data_mods, no_mods_directory_is_no_mods) {
    const auto none = starspeed::ext::find_player_mods("/nonexistent/mods");
    ASSERT_TRUE(none);
    EXPECT_TRUE(none->mods.empty());
}

// A byte of the world has one name: a conversation that wrote it under another would not be read.
TEST(world_names, every_conversation_variable_is_named_as_the_world_names_it) {
    std::vector<fs::directory_entry> graphs;
    for (const char* game : {"lightspeed", "hyperspeed"})
        for (const auto& entry : fs::directory_iterator(fs::path(STARSPEED_SOURCE_DIR) / "games" / game / "dialog"))
            graphs.push_back(entry);
    std::set<std::string> records;
    for (unsigned at = 0; at < games::common::rows_start + 31 * games::common::row_size; ++at)
        records.insert(games::common::state_field(at));
    for (int species = 2; species <= 18; ++species)
        for (unsigned i = 0; i < games::common::row_size; ++i)
            records.insert(games::common::tally_field(species, i));
    int checked = 0;
    for (const auto& entry : graphs) {
        if (entry.path().extension() != ".json")
            continue;
        std::ifstream in(entry.path());
        std::vector<nlohmann::json> open{nlohmann::json::parse(in)};
        while (!open.empty()) {
            const auto node = std::move(open.back());
            open.pop_back();
            if (node.is_string()) {
                const auto name = node.get<std::string>();
                // A variable that holds part of the species' records is one the program names so.
                if ((name.starts_with("species.") || name.starts_with("row.") || name.starts_with("tally.")) &&
                    std::count(name.begin(), name.end(), '.') == 2) { // (a longer name is derived from one)
                    EXPECT_TRUE(records.contains(name)) << entry.path().filename() << ' ' << name;
                    ++checked;
                }
                continue;
            }
            for (const auto& child : node)
                if (child.is_structured() || child.is_string())
                    open.push_back(child);
        }
    }
    EXPECT_GT(checked, 1000);
}
