// The data the build ships: the sound scripts read back as written, and the conversations name the world's bytes as it does.
#include <gtest/gtest.h>

#include "games/common/audio/embedded_sound.h"
#include "games/common/audio/sound_data.h"
#include "games/hyperspeed/hyperspeed_sound.h"
#include "games/lightspeed/lightspeed_sound.h"
#include "games/common/world/world_fields.h"

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

using namespace starspeed;
namespace fs = std::filesystem;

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
        const auto& d = games::sound_data::shipped(game);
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
    const auto& hs = games::sound_data::shipped("hyperspeed");
    EXPECT_EQ(audio::kind_of_cue(hs.scripts, hs.layout, 0x4A), cue_kind::music) << "carries the opening's tune on";
}

// The MT-32 drivers take the same effect numbers as the AdLib ones, so each means the same to the settings.
TEST(sound_data, the_mt32_descriptions_have_the_same_cues) {
    for (const char* game : {"lightspeed", "hyperspeed"}) {
        const auto& adlib = games::sound_data::shipped(game);
        const auto& mt32 = games::sound_data::shipped_mt32(game);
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

std::vector<fs::path> data_directories() {
    std::vector<fs::path> out;
    if (const char* env = std::getenv("STARSPEED_DATA")) {
        const std::string s(env);
        for (std::size_t p = 0; p <= s.size();) {
            const auto q = std::min(s.find(':', p), s.size());
            if (q > p)
                out.emplace_back(s.substr(p, q - p));
            p = q + 1;
        }
    }
    return out;
}

} // namespace

// The player's own MT-32 driver: what it uploads is a well-formed list of system-exclusive messages.
TEST(mt32_data, the_games_driver_uploads_checked_messages) {
    int tried = 0;
    for (const auto& dir : data_directories()) {
        vfs::vfs files;
        auto source = vfs::directory_source::open(dir);
        if (!source)
            continue;
        files.mount("game", std::move(*source));
        if (!files.exists("rsound.lt"))
            continue;
        // (the driver says itself which game's it is)
        byte_sink synth;
        std::string error;
        bool hyper = false;
        auto driver = games::lightspeed::make_mt32_driver(files, synth, std::chrono::microseconds(14286), error);
        if (!driver) {
            hyper = true;
            driver = games::hyperspeed::make_mt32_driver(files, synth, std::chrono::microseconds(14286), error);
        }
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
    if (tried == 0)
        GTEST_SKIP() << "STARSPEED_DATA has no game with an MT-32 driver";
}

TEST(sound_data, a_bad_file_is_refused) {
    EXPECT_FALSE(games::sound_data::parse("not json"));
    EXPECT_FALSE(games::sound_data::parse("{\"layout\": {}}"));
}

#include <filesystem>

#include "ext/data_mods.h"

TEST(data_mods, the_example_mod_changes_a_sound_effect) {
    using namespace starspeed;
    vfs::vfs files;
    files.mount("game", std::make_unique<vfs::memory_source>());
    const auto shipped = games::sound_data::for_game(files, "lightspeed");
    ASSERT_TRUE(shipped);
    ASSERT_EQ(shipped->scripts.effects[7].size(), 1u);
    EXPECT_EQ(shipped->scripts.effects[7][0].a, 0x2E);

    const auto layered = ext::mount_data_mods(files, std::filesystem::path(STARSPEED_SOURCE_DIR) / "mods" / "examples");
    ASSERT_TRUE(layered) << layered.error().message;
    ASSERT_EQ(layered->mounted.size(), 1u);
    EXPECT_EQ(layered->mounted[0], "short-laser");
    const auto changed = games::sound_data::for_game(files, "lightspeed");
    ASSERT_TRUE(changed) << changed.error().message;
    EXPECT_EQ(changed->scripts.effects[7][0].a, 0x2F);
    EXPECT_EQ(changed->scripts.effects[8].size(), shipped->scripts.effects[8].size());   // (everything else is the game's)
}

TEST(data_mods, no_mods_directory_is_no_mods) {
    starspeed::vfs::vfs files;
    const auto none = starspeed::ext::mount_data_mods(files, "/nonexistent/mods");
    ASSERT_TRUE(none);
    EXPECT_TRUE(none->mounted.empty());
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
    for (int race = 2; race <= 18; ++race)
        for (unsigned i = 0; i < games::common::row_size; ++i)
            records.insert(games::common::tally_field(race, i));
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
                // A variable that holds part of the races' records is one the program names so.
                if ((name.starts_with("race.") || name.starts_with("row.") || name.starts_with("tally.")) &&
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
