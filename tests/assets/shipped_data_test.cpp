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
