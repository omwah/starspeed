// starspeed-studio's commands for the words the player reads: all are found with where they are
// shown, a change is made at every copy and in what the pack's tools write, the ledgers stay true,
// an undo gives every byte back, and days that the star systems do not have are told of.
#include "core/sha256.h"
#include "studio/core/commands.h"
#include "studio/core/game_words.h"
#include "studio/core/pack_lists.h"
#include "studio/core/project.h"
#include "studio/core/script_syntax.h"
#include "studio/core/word_links.h"
#include "studio/core/word_places.h"
#include "temp_root.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

std::string slurp(const fs::path& path) {
    return starspeed::test_files::read_whole(path);
}

void spill(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

studio::studio_session opened(const std::string& name, const std::string& pack = "games/long_ebb") {
    const fs::path work = starspeed::test_files::temp_root() / name;
    fs::remove_all(work);
    fs::create_directories(work);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / pack, work / "pack", fs::copy_options::recursive);
    auto made = studio::project::open(work / "pack", work / "state");
    EXPECT_TRUE(made) << made.error().message;
    return {std::move(*made), STARSPEED_LAUNCHER, "test"};
}

json run(studio::studio_session& on, const std::string& command,
         const json& args = json::object()) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_TRUE(done) << command << " " << args.dump() << ": " << done.error().message;
    return done ? *done : json();
}

std::string refused(studio::studio_session& on, const std::string& command, const json& args) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_FALSE(done) << command << " was not refused";
    return done ? std::string() : done.error().message;
}

bool has(const std::string& text, const std::string& words) {
    return text.find(words) != std::string::npos;
}

testing::AssertionResult says(const json& answer, const std::string& words) {
    if (answer.contains("says"))
        for (const auto& one : answer["says"])
            if (has(one.get<std::string>(), words))
                return testing::AssertionSuccess();
    return testing::AssertionFailure() << "not said: " << words << "\n" << answer.dump(1);
}

std::map<std::string, std::string> files_of(const studio::project& pack) {
    std::map<std::string, std::string> out;
    for (const auto& file : pack.files())
        out[file] = slurp(pack.dir() / file);
    return out;
}

void expect_true_ledgers(const studio::project& pack) {
    const auto files = files_of(pack);
    for (const auto& [ledger, text] : files)
        if (studio::is_ledger(ledger))
            for (const auto& [file, held] : files)
                if (const auto listed = studio::checksum_in(text, file)) {
                    EXPECT_EQ(*listed,
                              starspeed::core::sha256_hex(std::span(
                                  reinterpret_cast<const std::uint8_t*>(held.data()), held.size())))
                        << ledger << ": " << file;
                }
}

/// The words at a place, as `words.find` tells them.
json words_at(studio::studio_session& on, const std::string& place) {
    const auto found = run(on, "words.find", {{"place", place}, {"most", 5000}});
    for (const auto& one : found["words"]) {
        if (one["place"] == place)
            return one;
        for (const auto& copy : one.value("copies", json::array()))
            if (copy["place"] == place)
                return one;
    }
    ADD_FAILURE() << "no words at " << place;
    return {};
}

/// `words` with another first letter, where that is none of what the game fills in.
std::string with_another_letter(std::string words) {
    for (std::size_t i = 0; i < words.size(); ++i) {
        if (words[i] == '%')
            ++i;
        else if (words[i] == '{')
            i = std::min(words.find('}', i), words.size());
        else if (std::isalpha(static_cast<unsigned char>(words[i]))) {
            words[i] = words[i] == 'Q' ? 'J' : 'Q';
            return words;
        }
    }
    return words + " Q";
}

std::string text_in(const studio::project& pack, const std::string& file, const std::string& at) {
    const auto text = pack.read(file);
    return text && *text ? studio::text_at(file, **text, at).value_or("(none)") : "(no file)";
}

#ifndef _WIN32
/// Whether a tool of the pack's finds that what it wrote is still what it would write.
bool tool_agrees(const studio::project& pack, const std::string& tool) {
    const auto script = (pack.dir() / "tools" / tool).string();
    return std::system(("python3 -I \"" + script + "\" --check").c_str()) == 0;
}
#endif

constexpr const char* examples[] = {"packs/examples/small-flight", "packs/examples/small-rooms",
                                    "packs/examples/small-trade"};

TEST(StudioWords, ThoseOfThePacksOwnDataAreListedAndChanged) {
    auto on = opened("words_own_data", "packs/examples/small-outpost");
    spill(on.pack.dir() / "data/errands.json",
          "{\"sound\": \"effect.door\", \"mood\": \"Glad\", \"words\": \"Take this, please.\"}\n");
    spill(
        on.pack.dir() / "data/errands.schema.json",
        R"({"properties": {"mood": {"enum": ["Glad", "Sad"]}, "words": {"type": "string", "description": "Said at the door."}}})");
    const auto found = run(on, "words.find", {{"place", "data/errands.json"}});
    ASSERT_EQ(found["words"].size(), 1u) << found.dump(1);
    EXPECT_EQ(found["words"][0]["place"], "data/errands.json#words");
    EXPECT_TRUE(has(found["words"][0]["shows"], "Said at the door."));
    const auto before = slurp(on.pack.dir() / "data/watch.json");
    const std::string place = "data/watch.json#lines/quiet";
    EXPECT_EQ(words_at(on, place)["can_change"], true);
    run(on, "words.set", {{"place", place}, {"text", "Oh. It is quiet now."}});
    run(on, "save");
    EXPECT_TRUE(has(slurp(on.pack.dir() / "data/watch.json"), "Oh. It is quiet now."));
    expect_true_ledgers(on.pack);
    run(on, "undo");
    run(on, "save");
    EXPECT_EQ(slurp(on.pack.dir() / "data/watch.json"), before);
}

} // namespace

TEST(StudioWordsCommands, EveryWordIsFoundWithWhereItIsShown) {
    auto on = opened("studio_words_find");
    const auto all = run(on, "words.find", {{"most", 5000}});
    EXPECT_GT(all["found"].get<int>(), 600);
    EXPECT_EQ(all["found"], all["of"]);
    EXPECT_EQ(all["words"].size(), all["found"].get<std::size_t>());
    for (const auto& one : all["words"]) {
        EXPECT_FALSE(one["shows"].get<std::string>().empty()) << one.dump();
        EXPECT_EQ(one["shows"].get<std::string>().back(), '.') << one.dump();
        EXPECT_TRUE(one["can_change"].get<bool>() || one.contains("why")) << one.dump();
    }
    const auto gone = run(on, "words.find", {{"text", "FLEET HAS GONE"}});
    ASSERT_EQ(gone["found"], 1) << gone.dump(1);
    const auto& row = gone["words"][0];
    EXPECT_EQ(row["place"], "content/fight_words.json#fleet_gone");
    EXPECT_EQ(row["words"], "The fleet has gone.");
    EXPECT_EQ(row["shows"], "Said in the cockpit when a fleet has gone.");
    EXPECT_EQ(row["fits"], true);
    EXPECT_EQ(row["copies"][0]["place"], "words/screens.json#fight/fleet_gone");
    // What the player reads in the menus, rooms, talks, pages and names is there.
    for (const char* const place :
         {"menus.json#pages/main_menu/choices/0/label", "rooms/bridge.json#objects/0/name",
          "words/sesh.json#nodes/0/prose", "words/sesh.json#labels/0", "pilot.json#words/title",
          "sequences/title.json#steps/3/text", "clusters/1.json#systems/1/name",
          "rules/items.json#items/0/name", "encounters/last_copies.json#notice",
          "content/viewer.json#ships/0/0/name", "words/screens.json#trade/about/spin_coil"})
        words_at(on, place);
    EXPECT_TRUE(says(run(on, "words.find", {{"text", "no such words as these"}}), "Nothing was"));
    EXPECT_TRUE(says(run(on, "words.find"), "Only the first 100 of"));
    EXPECT_TRUE(has(refused(on, "words.find", {{"most", 0}}), "from 1 to 5000"));
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioWordsCommands, ThePackAgreesWithItselfAndEverythingFits) {
    auto on = opened("studio_words_agree");
    for (const char* const flag : {"too_long", "wrong_days", "copies_differ"}) {
        const auto found = run(on, "words.find", {{flag, true}});
        EXPECT_EQ(found["found"], 0) << flag << ": " << found.dump(1);
    }
    for (const char* const pack : examples) {
        SCOPED_TRACE(pack);
        auto example = opened("studio_words_agree_2", pack);
        EXPECT_GT(run(example, "words.find")["found"].get<int>(), 60);
        const auto found = run(example, "words.find", {{"too_long", true}});
        EXPECT_EQ(found["found"], 0) << found.dump(1);
    }
}

TEST(StudioWordsCommands, BothCopiesChangeAndAnUndoGivesEveryByteBack) {
    auto on = opened("studio_words_copies");
    const auto was = files_of(on.pack);
    const std::string line = "The fleet turns for home.";
    // (By either of its places.)
    for (const char* const place :
         {"words/screens.json#fight/fleet_gone", "content/fight_words.json#fleet_gone"}) {
        const auto told =
            run(on, "words.set", {{"place", place}, {"text", line}, {"preview", true}});
        EXPECT_EQ(told["changes"].size(), 2u) << told.dump(1);
        EXPECT_FALSE(on.pack.unsaved());
        const auto done = run(on, "words.set", {{"place", place}, {"text", line}});
        EXPECT_FALSE(done.contains("run_again")) << done.dump(1);
        EXPECT_EQ(done["now"]["words"], line);
        EXPECT_EQ(text_in(on.pack, "content/fight_words.json", "fleet_gone"), line);
        EXPECT_EQ(text_in(on.pack, "words/screens.json", "fight/fleet_gone"), line);
        run(on, "save");
        expect_true_ledgers(on.pack);
        run(on, "undo");
        EXPECT_EQ(files_of(on.pack), was);
    }
}

TEST(StudioWordsCommands, CopiesThatDifferAreToldOfAndMadeAlike) {
    auto on = opened("studio_words_differ");
    auto text = slurp(on.pack.dir() / "words/screens.json");
    const std::string from = "\"The fleet has gone.\"", to = "\"The fleet is away.\"";
    ASSERT_NE(text.find(from), std::string::npos);
    text.replace(text.find(from), from.size(), to);
    spill(on.pack.dir() / "words/screens.json", text);
    const auto found = run(on, "words.find", {{"copies_differ", true}});
    ASSERT_EQ(found["found"], 1) << found.dump(1);
    EXPECT_EQ(found["words"][0]["copies"][0]["words"], "The fleet is away.");
    const auto done = run(
        on, "words.set",
        {{"place", "content/fight_words.json#fleet_gone"}, {"text", "The fleet turns for home."}});
    EXPECT_TRUE(says(done, "said \"The fleet is away.\" until now"));
    EXPECT_EQ(run(on, "words.find", {{"copies_differ", true}})["found"], 0);
}

// What the pack's tools write from its words is written along, to the byte as the tools do.
TEST(StudioWordsCommands, EveryWordChangedLeavesWhatThePacksToolsWouldWrite) {
    auto on = opened("studio_words_all");
    const auto was = files_of(on.pack);
    const auto all = run(on, "words.find", {{"most", 5000}});
    std::vector<std::string> run_again;
    // (Each takes a second or so: one in eight, but all of them where that is asked for.)
    const int step = std::getenv("STARSPEED_STUDIO_EVERY_WORD") ? 1 : 8;
    int seen = 0, changed = 0;
    for (const auto& one : all["words"]) {
        const auto place = one["place"].get<std::string>();
        // (What the tools read words from. Names are changed by other commands.)
        if (!one["can_change"] || !place.starts_with("words/screens.json#"))
            continue;
        if (seen++ % step != 0)
            continue;
        const auto words = with_another_letter(one["words"].get<std::string>());
        const auto done = run(on, "words.set", {{"place", place}, {"text", words}});
        // (The layouts' tool reads the word for several of a thing only for the parts of the ship.)
        const bool several =
            place.starts_with("words/screens.json#names/items/") && place.ends_with("/1");
        for (const auto& tool : done.value("run_again", json::array()))
            if (!several || tool != "python3 tools/layouts.py")
                run_again.push_back(place + ": " + tool.get<std::string>());
        ++changed;
        if (testing::Test::HasFailure())
            break;
    }
    EXPECT_GT(seen, 100);
    EXPECT_EQ(run_again, std::vector<std::string>());
    run(on, "save");
    expect_true_ledgers(on.pack);
#ifndef _WIN32
    for (const char* const tool : {"layouts.py", "log_words.py", "ending_words.py"})
        EXPECT_TRUE(tool_agrees(on.pack, tool)) << tool;
#endif
    for (int i = 0; i < changed; ++i)
        run(on, "undo");
    EXPECT_EQ(files_of(on.pack), was);
}

TEST(StudioWordsCommands, ANameIsChangedByTheCommandThatRenames) {
    auto on = opened("studio_words_names");
    const auto part =
        run(on, "words.set",
            {{"place", "words/screens.json#names/items/range_eye/0"}, {"text", "Far eye"}});
    EXPECT_EQ(part["done_by"], "part.rename");
    EXPECT_EQ(text_in(on.pack, "rules/items.json", "items/range_eye/name"), "Far eye");
    EXPECT_EQ(text_in(on.pack, "words/screens.json", "names/items/range_eye/0"), "Far eye");
    const auto system =
        run(on, "words.set", {{"place", "clusters/1.json#systems/1/name"}, {"text", "Brink"}});
    EXPECT_EQ(system["done_by"], "system.rename");
    EXPECT_EQ(text_in(on.pack, "clusters/1.json", "systems/1/name"), "Brink");
    EXPECT_EQ(text_in(on.pack, "words/screens.json", "names/systems/1"), "Brink");
    // An item that is no part has its name at every place too.
    run(on, "words.set",
        {{"place", "rules/items.json#items/ballast_ice/name"}, {"text", "Blue ice"}});
    EXPECT_EQ(text_in(on.pack, "rules/items.json", "items/ballast_ice/name"), "Blue ice");
    EXPECT_EQ(text_in(on.pack, "words/screens.json", "names/items/ballast_ice/0"), "Blue ice");
    run(on, "save");
    expect_true_ledgers(on.pack);
#ifndef _WIN32
    EXPECT_TRUE(tool_agrees(on.pack, "log_words.py"));
#endif
}

TEST(StudioWordsCommands, WhatIsSaidInATalkKeepsItsLinesAndItsAnswers) {
    auto on = opened("studio_words_talk");
    const auto was = files_of(on.pack);
    const auto said = run(on, "words.set",
                          {{"place", "words/sesh.json#nodes/1/prose"},
                           {"text", "Paid and passed! Fly on, tug, and tell them "
                                    "all that the Sesh are fair to those who pay."}});
    EXPECT_EQ(said["now"]["words"], "Paid and passed! Fly on, tug, and tell them all that the Sesh "
                                    "are fair to those who pay.");
    const json words = json::parse(*on.pack.read("words/sesh.json").value());
    EXPECT_GT(words["nodes"][1]["prose"].size(), 1u);
    // An answer is a text of the list and of every node that offers it.
    run(on, "words.set", {{"place", "words/sesh.json#labels/16"}, {"text", "Fly on"}});
    const auto after = *on.pack.read("words/sesh.json").value();
    EXPECT_FALSE(has(after, "\"Go on\""));
    EXPECT_TRUE(has(after, "\"right\": [\"Fly on\"]"));
    run(on, "save");
    expect_true_ledgers(on.pack);
    run(on, "undo"), run(on, "undo");
    EXPECT_EQ(files_of(on.pack), was);
}

TEST(StudioWordsCommands, WordsThatTheGameCouldNotShowAreRefusedInWords) {
    auto on = opened("studio_words_refused");
    const auto why = [&](const std::string& place, const std::string& text) {
        const auto told = refused(on, "words.set", {{"place", place}, {"text", text}});
        EXPECT_TRUE(told.ends_with("Nothing was written.") || has(told, "words.find")) << told;
        return told;
    };
    const std::string gone = "content/fight_words.json#fleet_gone";
    EXPECT_TRUE(has(why(gone, ""), "must not be empty"));
    EXPECT_TRUE(has(why(gone, "Two\nlines"), "must be one line"));
    EXPECT_TRUE(has(why(gone, "Gone \xE2\x80\x94 at last"), "a character the game cannot show"));
    EXPECT_TRUE(has(why(gone, "Half of it, 50%"), "write \"15 percent\""));
    EXPECT_TRUE(has(why("words/screens.json#log/day", "Day of 40"), "must keep %d"));
    EXPECT_TRUE(has(why("words/warden.json#nodes/0/prose", "Good morning."), "must keep {pilot}"));
    EXPECT_TRUE(has(why("content/fight_words.json#no_such", "Gone."), "has no words at"));
    EXPECT_TRUE(has(why("layouts/chart.json#plain/title/words", "THE SHOALS"), "layouts.py"));
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioWordsCommands, WordsAreWrittenIntoAScriptAsAScriptHasThem) {
    const std::string script = "return {\n  a = \"One.\", -- \"no text\"\n  b = 'Two.',\n}\n";
    for (const std::string words :
         {"Tide", "a \"quoted\" one", "back\\slash", "caf\xc3\xa9 \xe2\x80\x9cso\xe2\x80\x9d",
          "two\nlines", "bell\a7"})
        for (const char* const at : {"text 1", "text 2"}) {
            const auto made = studio::with_text_at("log.lua", script, at, words);
            ASSERT_TRUE(made) << words;
            EXPECT_EQ(studio::script_fault("log.lua", *made), std::nullopt) << *made;
            EXPECT_EQ(studio::text_at("log.lua", *made, at), words) << *made;
        }
    EXPECT_EQ(studio::text_at("log.lua", "x = \"caf\\195\\169\"", "text 1"), "caf\xc3\xa9");
    const auto fault = studio::script_fault("log.lua", "return \"\\u00e9\"\n");
    ASSERT_TRUE(fault);
    EXPECT_TRUE(has(*fault, "log.lua:1:")) << *fault;
}

TEST(StudioWordsCommands, ANameHasOnlyLettersThatTheGameShows) {
    auto on = opened("studio_words_name_letters");
    for (const auto& [letter, said] : std::vector<std::pair<std::string, std::string>>{
             {"\xc3\xa9", "a character the game cannot show: '\xc3\xa9'"},
             {"\xe2\x80\x99", "a character the game cannot show: '\xe2\x80\x99'"},
             {"%", "must not have the sign %"},
             {"{", "must not have the sign {"},
             {"[", "must not have the sign ["}}) {
        const auto name = "Tid" + letter + " chart";
        for (const auto& [command, args] : std::vector<std::pair<std::string, json>>{
                 {"item.set", {{"item", "tide_chart"}, {"values", {{"name", name}}}}},
                 {"item.add", {{"name", name}, {"like", "tide_chart"}, {"words", "It is new."}}},
                 {"part.rename", {{"part", "range_eye"}, {"name", name}}},
                 {"part.add", {{"name", name}, {"like", "range_eye"}, {"words", "It is new."}}},
                 {"system.rename", {{"system", "Lectern"}, {"name", name}}}})
            EXPECT_TRUE(has(refused(on, command, args), said)) << command;
    }
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioWordsCommands, WordsTooLongForTheirPlaceAreToldOf) {
    auto on = opened("studio_words_long");
    const std::string line(90, 'w');
    const auto done =
        run(on, "words.set", {{"place", "content/fight_words.json#fleet_gone"}, {"text", line}});
    EXPECT_TRUE(says(done, "They do not fit"));
    EXPECT_EQ(done["now"]["fits"], false);
    const auto found = run(on, "words.find", {{"too_long", true}});
    ASSERT_EQ(found["found"], 1);
    EXPECT_EQ(found["words"][0]["words"], line);
}

// What starspeed-pack check fails on is refused, with the room there is.
TEST(StudioWordsCommands, WordsPastTheEdgeOfAMenuOrAnOpeningAreRefused) {
    auto on = opened("studio_words_no_room");
    const std::string line(200, 'w');
    for (const char* const place :
         {"menus.json#pages/main_menu/choices/0/label", "words/screens.json#title/menu/0",
          "sequences/title.json#steps/3/text", "words/screens.json#title/opening/0"}) {
        const auto why = refused(on, "words.set", {{"place", place}, {"text", line}});
        EXPECT_TRUE(has(why, "are too long for their line in ")) << why;
        EXPECT_TRUE(has(why, "there is room for about ")) << why;
        EXPECT_TRUE(has(why, " letters, and they have 200. Give shorter words. Nothing was"))
            << why;
    }
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioWordsCommands, WordsOfAFileTheGameDoesNotReadCannotBeChanged) {
    auto on = opened("studio_words_unread");
    spill(on.pack.dir() / "clusters/notes.json", R"({"systems": [{"name": "Old Harbour"}]})");
    spill(on.pack.dir() / "clusters/99999999999.json", R"({"systems": [{"name": "Far one"}]})");
    int seen = 0;
    for (const char* const file :
         {"content/stations.json", "clusters/notes.json", "clusters/99999999999.json"}) {
        const auto found = run(on, "words.find", {{"place", file}, {"most", 5000}});
        for (const auto& one : found["words"]) {
            ++seen;
            EXPECT_EQ(one["can_change"], false) << one.dump();
            EXPECT_EQ(one["why"], "The game does not read " + std::string(file) +
                                      ", so a change of its words would do nothing.");
            EXPECT_TRUE(
                has(refused(on, "words.set", {{"place", one["place"]}, {"text", "New words"}}),
                    "The game does not read"));
        }
    }
    EXPECT_GT(seen, 3);
}

TEST(StudioWordsCommands, ADayInWordsIsComparedWithTheSystemItIsSaidOf) {
    auto on = opened("studio_words_days");
    const auto days = run(on, "words.find", {{"days", true}});
    EXPECT_GE(days["found"].get<int>(), 5) << days.dump(1);
    const auto margin = words_at(on, "content/screen_words.json#system_page/descriptions/1");
    EXPECT_EQ(margin["days"][0]["day"], 30);
    EXPECT_EQ(margin["days"][0]["system"], "Margin");
    EXPECT_EQ(margin["days"][0]["agrees"], true);
    const auto lore = words_at(on, "words/vellid.json#nodes/3/prose");
    std::map<std::string, int> said;
    for (const auto& day : lore["days"])
        if (day.contains("agrees"))
            said[day["system"].get<std::string>()] = day["day"].get<int>();
    EXPECT_EQ(said, (std::map<std::string, int>{{"Lowwater", 16}, {"Margin", 30}})) << lore.dump(1);
    // The day changes, and every place that says the old one is told of.
    const auto changed =
        run(on, "system.set", {{"system", "Margin"}, {"values", {{"drowns_on", 28}}}});
    EXPECT_TRUE(says(changed, "still has the number 30"));
    EXPECT_TRUE(says(changed, "words.set place=words/vellid.json#nodes/3/prose"));
    const auto wrong = run(on, "words.find", {{"wrong_days", true}});
    EXPECT_GE(wrong["found"].get<int>(), 3) << wrong.dump(1);
    EXPECT_TRUE(says(wrong, "say day 30 of Margin, and its drowns_on is 28"));
    // A line that says the right day again is wrong no more.
    const auto put = run(on, "words.set",
                         {{"place", "words/screens.json#systems/1"},
                          {"text", "A Vellid copy house. It drowns on day twenty-eight."}});
    EXPECT_FALSE(says(put, "say day"));
    EXPECT_EQ(run(on, "words.find", {{"wrong_days", true}})["found"].get<int>(),
              wrong["found"].get<int>() - 1);
}

TEST(StudioWordsCommands, TheMenusAndPagesOfAnExampleAreChangedInPlace) {
    auto on = opened("studio_words_example", "packs/examples/small-trade");
    const auto was = files_of(on.pack);
    const std::map<std::string, std::string> places{
        {"menus.json", "pages/main_menu/choices/0/label"},
        {"sequences/title.json", "steps/3/text"},
        {"layouts/ending.json", "outcomes/0/paragraphs/2"},
        {"layouts/trade.json", "words/buttons/0"},
        {"words/wickers.json", "labels/0"},
        {"content/screen_words.json", "system_page/nothing"}};
    for (const auto& [file, at] : places) {
        const auto text = text_in(on.pack, file, at) + " too";
        run(on, "words.set", {{"place", file + "#" + at}, {"text", text}});
        EXPECT_EQ(text_in(on.pack, file, at), text) << file;
        run(on, "save");
        expect_true_ledgers(on.pack);
        run(on, "undo");
        EXPECT_EQ(files_of(on.pack), was) << file;
    }
}

TEST(StudioWordsCommands, OnlyWordsOfAFileAreEverChanged) {
    auto on = opened("studio_words_only");
    const auto menus = *on.pack.read("menus.json").value();
    const auto with = [&](const std::string& from, const std::string& to) {
        auto text = menus;
        text.replace(text.find(from), from.size(), to);
        return on.pack.stage({"test", "test", {{"menus.json", {}, text}}});
    };
    EXPECT_TRUE(with("New game", "Set out"));
    EXPECT_FALSE(with("\"action\": \"quit\"", "\"action\": \"back\""));
    EXPECT_FALSE(with("\"width\": 220", "\"width\": 221"));
    // What a tool writes is changed only with what the tool reads.
    EXPECT_TRUE(
        has(refused(on, "data.set",
                    {{"file", "content/cockpit.json"}, {"at", "lights/0/name"}, {"value", "x"}}),
            "."));
}

TEST(StudioWordsCommands, AListOfSameWordsWrittenWrongIsRefusedWithAnExample) {
    auto on = opened("studio_words_list");
    const auto path = on.pack.dir() / "tools/made_files.json";
    for (const char* const text :
         {R"({"tools": [], "same_words": [["a.json", "b.json#x"]]})",
          R"({"tools": [], "same_words": ["a.json#x"]})",
          R"({"tools": [], "word_rooms": [{"words": "a.json#x", "font": "body"}]})",
          R"({"tools": [{"run": "x", "writes": [], "words": [["a.json#x"]]}]})"}) {
        spill(path, text);
        const auto why = refused(on, "words.find", json::object());
        EXPECT_TRUE(has(why, "tools/made_files.json")) << why;
        EXPECT_TRUE(has(why, ", as [")) << why;
    }
    // Without a list nothing is said to be a copy.
    fs::remove(path);
    const auto row = words_at(on, "content/fight_words.json#fleet_gone");
    EXPECT_FALSE(row.contains("copies"));
    EXPECT_EQ(row["also_at"], json::array({"words/screens.json#fight/fleet_gone"}));
}

TEST(StudioWordsCommands, AFileOfListsWithoutEndIsNoWordsAndNoCrash) {
    auto on = opened("studio_words_deep");
    spill(on.pack.dir() / "words/deep.json", std::string(300000, '[') + std::string(300000, ']'));
    EXPECT_GT(run(on, "words.find")["found"].get<int>(), 600);
    run(on, "item.add", {{"name", "Salt"}, {"like", "tide_chart"}, {"words", "Salt: it keeps."}});
    run(on, "part.add", {{"name", "Far eye"}, {"like", "range_eye"}, {"words", "Far eye: new."}});
    run(on, "part.mentions", {{"part", "far_eye"}});
    EXPECT_TRUE(on.pack.unsaved());
}
