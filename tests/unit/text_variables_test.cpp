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

/// The copy of `pack_with_text` whose talk with Pell has an opening that changes texts (sets
/// `story.mood` to "angry", adds to `story.tag` and clamps `story.word`, both texts in what the
/// test saves) and that may be saved in a talk and resumed there.
fs::path pack_with_an_opening(const std::string& name) {
    const auto dir = pack_with_text(name);
    auto graph = nlohmann::json::parse(text_of(dir / "dialog/quayfolk.json"));
    graph["init"] = {{{"effects",
                       {{{"var", "story.mood"}, {"set", "angry"}},
                        {{"var", "story.tag"}, {"add", 1}},
                        {{"var", "story.word"}, {"clamp", {0, 5}}}}}}};
    std::ofstream(dir / "dialog/quayfolk.json") << graph.dump(2);
    std::ofstream(dir / "rules/saving.json")
        << R"({"checkpoints": ["chart", "system_view", "talk"], "inside": {"room": "system_view"}})";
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

TEST(text_variables, a_talk_resumed_from_a_saved_game_keeps_the_saved_texts_not_its_openings) {
    // The opening sets story.mood to "angry", adds to story.tag and clamps story.word: run again
    // as the talk is made for the resumed game, it must leave the texts the game was saved with.
    const auto pack = pack_with_an_opening("resume");
    text_run w(pack, "resume");
    ASSERT_TRUE(w.walk);
    ASSERT_EQ(w.walk->screen_name(), "talk");
    EXPECT_EQ(w.texts().at("story.mood"), "angry");
    EXPECT_GE(w.run.game->mod_variables()->at("story.tag"), 1);
    auto& numbers = *w.run.game->mod_variables();
    auto& texts = *w.run.game->mod_texts();
    ASSERT_EQ(set_text(numbers, texts, "story.mood", "calm"), "");
    ASSERT_EQ(set_text(numbers, texts, "story.tag", "tagged"), "");
    ASSERT_EQ(set_text(numbers, texts, "story.word", "w"), "");
    hooks::screen_args at;
    at.numbers["species"] = 2;
    at.numbers["kind"] = 1;
    at.texts["state"] = "wares";
    at.texts["previous"] = "hub";
    const auto file = test_files::temp_root() / "text_variables_resume.json";
    const auto saved = w.run.game->save_from("talk", at, file);
    ASSERT_TRUE(saved) << saved.error().message;
    const auto state = w.run.game->state_hash();

    text_run other(pack, "resume_loaded", false);
    ASSERT_TRUE(other.walk);
    auto loaded = other.run.game->load_from(file);
    ASSERT_TRUE(loaded) << loaded.error().message;
    ASSERT_NE(*loaded, nullptr);
    EXPECT_EQ((*loaded)->name(), "talk");
    EXPECT_EQ(other.texts().at("story.mood"), "calm");
    EXPECT_EQ(other.texts().at("story.tag"), "tagged");
    EXPECT_EQ(other.texts().at("story.word"), "w");
    EXPECT_FALSE(other.run.game->mod_variables()->contains("story.tag"));
    EXPECT_FALSE(other.run.game->mod_variables()->contains("story.word"));
    // (The whole state is the saved game's: the same hash as the game that went on unsaved.)
    EXPECT_EQ(other.run.game->state_hash(), state);
    const auto again = test_files::temp_root() / "text_variables_resume_again.json";
    ASSERT_TRUE(other.run.game->save_from("talk", at, again));
    EXPECT_EQ(text_of(again), text_of(file));
}

TEST(text_variables, a_talk_loaded_at_a_state_does_not_do_again_what_its_opening_and_its_end_do) {
    // Once Pell has been asked the talk opens at a state that ends it. A game saved in the talk
    // after that, and loaded, makes the talk anew: that state's action, which the script counts in
    // its store (no variable of the talk's), is not done, and is done once as the talk ends.
    const auto pack = pack_with_an_opening("ending");
    auto graph = nlohmann::json::parse(text_of(pack / "dialog/quayfolk.json"));
    graph["on_start"] = {"mod.small-trade.count:opened"};
    graph["on_end"] = {{{"actions", {"mod.small-trade.count:closed"}}}};
    const nlohmann::json asked{{"var", "story.asked"}, {"op", "=="}, {"value", "wares"}};
    nlohmann::json start = {{{"when", {asked}}, {"state", "over"}}};
    for (const auto& rule : graph["start"])
        start.push_back(rule);
    graph["start"] = start;
    graph["states"]["over"] = {{"end", true},
                               {"on_enter", {{{"var", "story.over"}, {"add", 1}}}},
                               {"actions", {"mod.small-trade.count:over"}}};
    graph["states"]["wares"]["continue"] = "over";
    std::ofstream(pack / "dialog/quayfolk.json") << graph.dump(2);
    std::ofstream(pack / "scripts/wheel.lua", std::ios::app)
        << "\nss.action('mod.small-trade.count', function(call)\n"
           "  ss.store.counted = (ss.store.counted or '') .. call.arg .. ' '\n"
           "  return { handled = true, follow_up = '' }\n"
           "end)\n";
    const auto counted = [](const fs::path& saved) {
        const auto mods = nlohmann::json::parse(text_of(saved)).at("mod_state");
        for (const auto& mod : mods)
            if (mod.contains("store") && mod["store"].contains("counted"))
                return mod["store"]["counted"].get<std::string>();
        return std::string();
    };
    text_run w(pack, "ending");
    ASSERT_TRUE(w.walk);
    w.run.game->set_mod_states(w.run.host->mod_states()); // (the scripts' stores are saved)
    ASSERT_EQ(w.walk->screen_name(), "talk");
    hooks::screen_args at;
    at.numbers["species"] = 2;
    at.numbers["kind"] = 1;
    at.texts["state"] = "wares";
    at.texts["previous"] = "hub";
    const auto file = test_files::temp_root() / "text_variables_ending.json";
    ASSERT_TRUE(w.run.game->save_from("talk", at, file));
    const auto before = counted(file);
    EXPECT_TRUE(before.ends_with("opened ")) << before;

    text_run other(pack, "ending_loaded", false);
    ASSERT_TRUE(other.walk);
    other.run.game->set_mod_states(other.run.host->mod_states());
    auto loaded = other.run.game->load_from(file);
    ASSERT_TRUE(loaded) << loaded.error().message;
    ASSERT_NE(*loaded, nullptr);
    const auto again = test_files::temp_root() / "text_variables_ending_again.json";
    ASSERT_TRUE(other.run.game->save_from("talk", at, again));
    EXPECT_EQ(counted(again), before);
    EXPECT_EQ(text_of(again), text_of(file));
    // And both games end the talk the same.
    other.run.session->screens().push(std::move(*loaded));
    for (auto* const run : {&w, &other}) {
        for (int i = 0; i < 20 && run->walk->screen_name() == "talk"; ++i) {
            auto* const talk = dynamic_cast<screens::conversation_screen*>(
                run->run.session->screens().top()->shown_screen());
            ASSERT_NE(talk, nullptr);
            talk->pick(0);
            ASSERT_TRUE(run->walk->run_ticks(8));
        }
        EXPECT_NE(run->walk->screen_name(), "talk");
        EXPECT_EQ(run->run.game->mod_variables()->at("story.over"), 1);
        const auto ended = test_files::temp_root() / "text_variables_ended.json";
        ASSERT_TRUE(run->run.game->save_to(ended));
        EXPECT_EQ(counted(ended), before + "over closed ");
    }
}

TEST(text_variables, a_number_written_beside_a_text_takes_its_place_for_good) {
    const auto pack = pack_with_text("beside");
    text_run w(pack, "beside");
    ASSERT_TRUE(w.walk);
    // (Code that writes numbers alone puts one on a name that holds text: the number is what the
    // name holds from then on. The text is dropped as the texts are next looked at, so it is not
    // counted, nor saved, nor seen again once the number goes.)
    auto& numbers = *w.run.game->mod_variables();
    numbers["story.asked"] = 4;
    EXPECT_FALSE(w.texts().contains("story.asked"));
    numbers.erase("story.asked");
    EXPECT_FALSE(w.texts().contains("story.asked"));
    const auto file = test_files::temp_root() / "text_variables_beside.json";
    ASSERT_TRUE(w.run.game->save_to(file));
    EXPECT_EQ(text_of(file).find("\"story.asked\""), std::string::npos);
}

TEST(text_variables, a_saved_game_of_many_entities_is_held_to_the_ceilings_of_the_whole_game) {
    // Texts spread over the variables of many entities: each entity within the ceilings, the
    // game's texts together past them. The load is refused, naming the ceiling.
    const auto pack = pack_with_text("entities");
    text_run w(pack, "entities");
    ASSERT_TRUE(w.walk);
    const auto file = test_files::temp_root() / "text_variables_entities.json";
    ASSERT_TRUE(w.run.game->save_to(file));
    auto doc = nlohmann::json::parse(text_of(file));
    auto many = doc;
    for (auto& entity : many.at("entities"))
        for (int i = 0; i < 1000; ++i)
            entity["variables"]["story.t" + std::to_string(i)] = "x";
    ASSERT_GT(many.at("entities").size() * 1000, text_ceilings::count);
    const auto many_file = test_files::temp_root() / "text_variables_entities_many.json";
    std::ofstream(many_file) << many.dump();
    text_run other(pack, "entities_loaded", false);
    ASSERT_TRUE(other.walk);
    const auto refused = other.run.game->load_from(many_file);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("4096 at the most"), std::string::npos)
        << refused.error().message;
    // (And the bytes: 60 texts of 4000 letters on each of five entities, 300 texts of 1.2 MB.)
    auto big = doc;
    ASSERT_GE(big.at("entities").size(), 5u);
    for (std::size_t e = 0; e < 5; ++e)
        for (int i = 0; i < 60; ++i)
            big.at("entities")[e]["variables"]["story.big" + std::to_string(i)] =
                std::string(4000, 'b');
    const auto big_file = test_files::temp_root() / "text_variables_entities_big.json";
    std::ofstream(big_file) << big.dump();
    const auto too_big = other.run.game->load_from(big_file);
    ASSERT_FALSE(too_big);
    EXPECT_NE(too_big.error().message.find("1 MiB at the most"), std::string::npos)
        << too_big.error().message;
    // (The saved game as it was is read.)
    EXPECT_TRUE(other.run.game->load_from(file));
}
