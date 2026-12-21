// The game's variables that hold text, played through a game's real screens: small-trade copied,
// its talk with Pell setting and testing text and its script setting more, its recording played;
// the saved game holding the texts (in the saved game's version 3), read back the same, and the
// same state in every replay.
#include "games/common/campaign/campaign.h"
#include "games/common/world/components.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "input/recording.h"
#include "temp_root.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

namespace {

using namespace starspeed;
using namespace starspeed::games;
namespace fs = std::filesystem;

const fs::path source = STARSPEED_SOURCE_DIR;

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// small-trade copied to `name`, with text in its talk with Pell and in its script: Pell's first
/// state sets `story.speaker` to "Pell"; the first line of the hub ("What does the quay want?") is
/// shown only while it is "Pell", and taking it sets `story.asked` to "wares" and copies the
/// speaker to `story.echo`; the script sets `story.opened` to the name of each screen opened.
fs::path pack_with_text(const std::string& name) {
    const auto dir = test_files::temp_root() / ("text_variables_" + name);
    fs::remove_all(dir);
    fs::copy(source / "packs/examples/small-trade", dir, fs::copy_options::recursive);
    auto graph = nlohmann::json::parse(text_of(dir / "dialog/quayfolk.json"));
    graph["states"]["first"]["on_enter"] = {{{"var", "story.speaker"}, {"set", "Pell"}}};
    auto& line = graph["states"]["hub"]["list"][0];
    line["when"] = {{{"var", "story.speaker"}, {"op", "=="}, {"value", "Pell"}}};
    line["effects"] = {{{"var", "story.asked"}, {"set", "wares"}},
                       {{"var", "story.echo"}, {"copy", "story.speaker"}}};
    std::ofstream(dir / "dialog/quayfolk.json") << graph.dump(2);
    std::ofstream(dir / "scripts/wheel.lua", std::ios::app)
        << "\nss.on('screen_opened', function(e)\n"
           "  if ss.game.playing() then ss.vars.set_any('story.opened', e.name) end\n"
           "end)\n";
    return dir;
}

/// The copy played by small-trade's talk.input as the launcher plays it.
struct text_run {
    long_ebb_tests::long_ebb_run run;
    std::optional<headless_run> walk;
    text_run(const fs::path& pack, const std::string& name, bool play = true)
        : run(test_files::temp_root() / ("text_variables_saves_" + name), pack.string()) {
        const auto file = source / "packs/examples/small-trade/recordings/talk.input";
        const auto played = input::parse_recording(text_of(file), file.string());
        EXPECT_TRUE(played) << played.error().message;
        if (!played)
            return;
        run.request.intro = played->intro;
        EXPECT_TRUE(run.start());
        if (!run.session)
            return;
        run.host->random().seed(played->seed);
        walk.emplace(*run.session, [this] { return run.game->state_hash(); });
        if (play) {
            EXPECT_TRUE(walk->play(*played));
        }
    }
    const text_map& texts() const { return *run.game->mod_texts(); }
};

} // namespace

TEST(text_variables, a_talk_and_a_script_set_text_that_the_talk_then_tests) {
    const auto pack = pack_with_text("talk");
    text_run w(pack, "talk");
    ASSERT_TRUE(w.walk);
    EXPECT_EQ(w.walk->screen_name(), "talk");
    // (The first line was shown, for the speaker was "Pell", and taken: the talk is at "wares".)
    const auto* talk =
        dynamic_cast<const screens::conversation_screen*>(w.run.session->screens().top());
    ASSERT_NE(talk, nullptr);
    ASSERT_NE(talk->runner().current(), nullptr);
    EXPECT_EQ(talk->runner().current()->id, "wares");
    EXPECT_EQ(w.texts().at("story.speaker"), "Pell");
    EXPECT_EQ(w.texts().at("story.asked"), "wares");
    EXPECT_EQ(w.texts().at("story.echo"), "Pell");
    EXPECT_EQ(w.texts().at("story.opened"), "talk");
    EXPECT_FALSE(w.run.game->mod_variables()->contains("story.speaker"));
}

TEST(text_variables, a_saved_game_keeps_the_texts_in_version_3_and_reads_them_back_the_same) {
    const auto pack = pack_with_text("save");
    text_run w(pack, "save");
    ASSERT_TRUE(w.walk);
    const auto file = test_files::temp_root() / "text_variables_saved.json";
    ASSERT_TRUE(w.run.game->save_to(file));
    const auto saved = nlohmann::json::parse(text_of(file));
    EXPECT_EQ(saved.at("version"), 3);
    bool found = false;
    for (const auto& entity : saved.at("entities"))
        if (entity.contains("player_tag")) {
            EXPECT_EQ(entity.at("variables").at("story.speaker"), "Pell");
            found = true;
        }
    EXPECT_TRUE(found);
    const auto state = w.run.game->state_hash();

    // Loaded in another run, the same texts, and the same game saved again.
    text_run other(pack, "save_loaded", false);
    ASSERT_TRUE(other.walk);
    const auto loaded = other.run.game->load_from(file);
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(other.texts(), w.texts());
    EXPECT_EQ(other.run.game->state_hash(), state);
    const auto again = test_files::temp_root() / "text_variables_saved_again.json";
    ASSERT_TRUE(other.run.game->save_to(again));
    EXPECT_EQ(text_of(again), text_of(file));

    // A saved game of version 2 (what every game wrote before) is read as before.
    auto older = saved;
    older["version"] = 2;
    for (auto& entity : older.at("entities"))
        if (entity.contains("player_tag"))
            for (const char* name : {"story.speaker", "story.asked", "story.echo", "story.opened"})
                entity.at("variables").erase(name);
    const auto old_file = test_files::temp_root() / "text_variables_older.json";
    std::ofstream(old_file) << older.dump(2);
    text_run old(pack, "save_old", false);
    ASSERT_TRUE(old.walk);
    const auto read_old = old.run.game->load_from(old_file);
    ASSERT_TRUE(read_old) << read_old.error().message;
    EXPECT_TRUE(old.texts().empty());

    // A version past this build's is refused, naming it.
    auto newer = saved;
    newer["version"] = 4;
    const auto new_file = test_files::temp_root() / "text_variables_newer.json";
    std::ofstream(new_file) << newer.dump(2);
    const auto refused = old.run.game->load_from(new_file);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("format 4, this build reads up to 3"), std::string::npos)
        << refused.error().message;
}

TEST(text_variables, a_game_without_text_is_saved_in_version_2_as_before) {
    text_run w(source / "packs/examples/small-trade", "plain");
    ASSERT_TRUE(w.walk);
    EXPECT_TRUE(w.texts().empty());
    const auto file = test_files::temp_root() / "text_variables_plain.json";
    ASSERT_TRUE(w.run.game->save_to(file));
    EXPECT_EQ(nlohmann::json::parse(text_of(file)).at("version"), 2);
}

TEST(text_variables, every_replay_ends_in_the_same_state_and_the_texts_are_in_it) {
    const auto pack = pack_with_text("replay");
    std::vector<std::uint64_t> states;
    for (int i = 0; i < 2; ++i) {
        text_run w(pack, "replay_" + std::to_string(i));
        ASSERT_TRUE(w.walk);
        states.push_back(w.walk->state_hash());
        // (A text changed changes the state's hash: the texts are in it.)
        if (i == 1) {
            const auto before = w.run.game->state_hash();
            (*w.run.game->mod_texts())["story.asked"] = "other";
            EXPECT_NE(w.run.game->state_hash(), before);
        }
    }
    EXPECT_EQ(states[0], states[1]);
}
