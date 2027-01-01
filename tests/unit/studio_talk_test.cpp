// starspeed-studio's conversations: every shipped one opens, and saving what it holds changes
// nothing; a change is one the game's own readers take, and undone leaves the files to the byte.
#include "studio/core/commands.h"
#include "studio/core/pack_lists.h"
#include "studio/core/project.h"
#include "studio/core/talk.h"
#include "temp_root.h"
#ifdef STARSPEED_STUDIO_HAS_WINDOW
#include "studio/window/stage.h"
#include "studio/window/talk_stage.h"
#endif

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

const fs::path source = STARSPEED_SOURCE_DIR;
const std::vector<std::string> packs{"games/long_ebb", "packs/examples/small-trade",
                                     "packs/examples/small-rooms", "packs/examples/small-flight"};

std::map<std::string, std::string> talk_files(const fs::path& dir) {
    std::map<std::string, std::string> out;
    for (const char* folder : {"dialog", "words"})
        for (const auto& entry : fs::directory_iterator(dir / folder)) {
            std::ifstream in(entry.path(), std::ios::binary);
            out[entry.path().lexically_relative(dir).generic_string()] = {
                std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        }
    return out;
}

/// A session on a fresh copy of a pack.
studio::studio_session opened(const std::string& name, const std::string& pack) {
    const fs::path work = starspeed::test_files::temp_root() / ("studio-talk-" + name);
    fs::remove_all(work);
    fs::create_directories(work);
    fs::copy(source / pack, work / "pack", fs::copy_options::recursive);
    auto made = studio::project::open(work / "pack", work / "state");
    EXPECT_TRUE(made) << made.error().message;
    return {std::move(*made), {}, "test"};
}

json run(studio::studio_session& on, const std::string& command, const json& args) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_TRUE(done) << command << " " << args.dump() << ": " << done.error().message;
    return done ? *done : json();
}

std::string refused(studio::studio_session& on, const std::string& command, const json& args) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_FALSE(done) << command << " was not refused";
    return done ? std::string() : done.error().message;
}

TEST(StudioTalk, EveryShippedConversationOpensAndSavesUnchanged) {
    int count = 0;
    for (const auto& pack : packs) {
        auto on = opened("same", pack);
        const auto before = talk_files(on.pack.dir());
        const json talks = run(on, "talk.list", json::object())["talks"];
        EXPECT_FALSE(talks.empty()) << pack;
        for (const auto& listed : talks) {
            const std::string name = listed["talk"];
            const json shown = run(on, "talk.show", {{"talk", name}});
            ++count;
            const json nothing = json::array();
            EXPECT_EQ(run(on, "talk.set_start",
                          {{"talk", name}, {"rules", shown["start"]}})["changed"],
                      nothing);
            for (const auto& state : shown["states"]) {
                const std::string id = state["name"];
                if (state.contains("lines")) {
                    EXPECT_EQ(run(on, "talk.set_words", {{"talk", name},
                                                         {"state", id},
                                                         {"text", state["lines"]}})["changed"],
                              nothing)
                        << name << " " << id;
                }
                for (const auto& answer : state["answers"]) {
                    json values{{"text", answer["text"]}};
                    EXPECT_EQ(run(on, "talk.set_answer", {{"talk", name},
                                                          {"state", id},
                                                          {"answer", answer["answer"]},
                                                          {"values", values}})["changed"],
                              nothing)
                        << name << " " << id;
                }
                // (Every state can be played from.)
                run(on, "talk.play", {{"talk", name}, {"state", id}});
            }
            run(on, "talk.check", {{"talk", name}});
        }
        EXPECT_FALSE(on.pack.unsaved());
        run(on, "save", json::object());
        EXPECT_EQ(talk_files(on.pack.dir()), before) << pack;
    }
    EXPECT_GE(count, 4);
}

TEST(StudioTalk, ALineAndAChoiceAreAddedPlayedAndUndone) {
    auto on = opened("change", "games/long_ebb");
    const auto before = talk_files(on.pack.dir());
    const json checked = run(on, "check", json::object());
    const json talk{{"talk", "warden"}};
    const auto with = [&](json more) {
        more.update(talk);
        return more;
    };
    run(on, "talk.add_state", with({{"state", "garden"},
                                    {"text", "The seed case is nearly empty. Guard what is left."},
                                    {"then", "$previous"}}));
    // (Where the talk screen has no room for another line, one is not added.)
    EXPECT_NE(refused(on, "talk.add_answer",
                      with({{"state", "status"},
                            {"values", {{"text", "One more?"}, {"target", "days"}}}}))
                  .find("room for 5 lines"),
              std::string::npos);
    run(on, "talk.add_answer", with({{"state", "brief"},
                                     {"values", {{"text", "And the garden?"},
                                                 {"target", "garden"}}}}));
    run(on, "save", json::object());
    EXPECT_EQ(run(on, "check", json::object()), checked);

    // (The new answer is offered after the others that are, and leads to the new line.)
    const json first = run(on, "talk.play", with({{"state", "brief"}}))["steps"][0];
    int pick = -1;
    for (const auto& offer : first["offers"])
        if (offer["text"] == "And the garden?")
            pick = offer["pick"];
    ASSERT_GE(pick, 0) << first.dump();
    const json steps =
        run(on, "talk.play", with({{"state", "brief"}, {"picks", {pick}}}))["steps"];
    ASSERT_EQ(steps.size(), 2u);
    EXPECT_EQ(steps[1]["state"], "garden");

    // (An answer with a condition is left out, and says why.)
    const json status = run(on, "talk.play", with({{"state", "status"}}))["steps"][0];
    bool why = false;
    for (const auto& left : status.value("left_out", json::array()))
        why = why || left["why"].get<std::string>().find("treaty") != std::string::npos;
    EXPECT_TRUE(why) << status.dump();

    // (A state with its own buttons, one only read, and the rest of the changes.)
    run(on, "talk.add_answer", with({{"state", "days"},
                                     {"values", {{"text", "And if I am late?"},
                                                 {"target", "status"}}}}));
    run(on, "talk.set_words", with({{"state", "fuelled"}, {"text", "Full. Now go."}}));
    run(on, "talk.rename_state", with({{"state", "garden"}, {"to", "seed_case"}}));
    run(on, "talk.set_answer", with({{"state", "brief"},
                                     {"answer", 0},
                                     {"values", {{"text", "What is it you need?"}}}}));
    int late = -1;
    const json shown = run(on, "talk.show", talk);
    for (const auto& state : shown["states"])
        if (state["name"] == "days")
            for (const auto& answer : state["answers"])
                if (answer["text"] == "And if I am late?")
                    late = answer["answer"];
    ASSERT_GE(late, 0);
    run(on, "talk.remove_answer", with({{"state", "days"}, {"answer", late}}));
    run(on, "talk.place", with({{"boxes", {{"status", {10, 20}}}}}));
    run(on, "talk.show", talk);
    run(on, "save", json::object());
    EXPECT_EQ(run(on, "check", json::object()), checked);

    EXPECT_NE(refused(on, "talk.set_words", with({{"state", "fuelled"}, {"text", "“Go.”"}}))
                  .find("cannot show"),
              std::string::npos);
    EXPECT_NE(refused(on, "talk.remove_state", with({{"state", "seed_case"}})).find("lead to it"),
              std::string::npos);
    refused(on, "talk.add_answer",
            with({{"state", "status"}, {"values", {{"text", "No."}, {"target", "nowhere"}}}}));
    refused(on, "set.set", {{"file", "words/screens.json"}, {"at", "speaker"}, {"value", "x"}});

    while (on.pack.history() && !on.pack.history()->empty())
        run(on, "undo", json::object());
    EXPECT_EQ(talk_files(on.pack.dir()), before);
}

TEST(StudioTalk, SpeakersTimesInsertsAndAScriptsAnswersAreEditedCheckedAndPlayed) {
    auto on = opened("wishes", "packs/examples/small-rooms");
    const auto before = talk_files(on.pack.dir());
    const auto with = [](json more) {
        more.update(json{{"talk", "maren"}});
        return more;
    };
    const auto warned = [&](const std::string& kind) {
        const json told = run(on, "talk.check", with(json::object()));
        return told.dump().find("\"" + kind + "\"") != std::string::npos;
    };
    run(on, "talk.set_words", with({{"state", "workshop"}, {"text", "It cost {fee} marks."}}));
    EXPECT_TRUE(warned("no_insert"));
    run(on, "talk.set_names",
        with({{"values", {{"inserts", {{"fee", {{"var", "quay.fee"}, {"thousands", true}}}}}}}}));
    EXPECT_FALSE(warned("no_insert"));
    run(on, "talk.set_state",
        with({{"state", "workshop"}, {"values", {{"speaker", "clock"}, {"goes_on", 90}}}}));
    EXPECT_TRUE(warned("no_speaker_name"));
    run(on, "talk.set_names",
        with({{"values", {{"speakers", {{"captain", "Captain"}, {"clock", "The clock"}}}}}}));
    EXPECT_FALSE(warned("no_speaker_name"));
    const json step =
        run(on, "talk.play",
            with({{"state", "workshop"}, {"values", {{"quay.fee", 12500}}}}))["steps"][0];
    EXPECT_EQ(step["text"], "It cost 12,500 marks.");
    EXPECT_EQ(step["speaker"], "The clock");
    EXPECT_EQ(step["goes_on_after"], 90);

    // A script's answers: a line with no words, which a talk played here cannot take.
    run(on, "talk.add_answer",
        with({{"state", "hub"},
              {"values", {{"from", "mod.small-rooms.things"}, {"target", "$end"}}}}));
    refused(on, "talk.add_answer",
            with({{"state", "hub"}, {"kind", "button"}, {"values", {{"from", "mod.a.b"}}}}));
    const json shown = run(on, "talk.show", with(json::object()));
    int place = -1;
    for (const auto& state : shown["states"])
        if (state["name"] == "hub")
            for (const auto& answer : state["answers"])
                if (answer.value("from", "") == "mod.small-rooms.things")
                    place = answer["answer"];
    ASSERT_GE(place, 0) << shown.dump();
    const json hub = run(on, "talk.play", with({{"state", "hub"}}))["steps"][0];
    EXPECT_NE(hub["left_out"].dump().find("mod.small-rooms.things"), std::string::npos);
    // (Given words, it is an answer like another.)
    run(on, "talk.set_answer",
        with({{"state", "hub"}, {"answer", place}, {"values", {{"text", "Good day."}}}}));
    EXPECT_NE(run(on, "talk.play", with({{"state", "hub"}}))["steps"][0]["offers"].dump().find(
                  "Good day."),
              std::string::npos);
    run(on, "save", json::object());
    EXPECT_TRUE(studio::run_command(on, "check", json::object()));

    while (on.pack.history() && !on.pack.history()->empty())
        run(on, "undo", json::object());
    EXPECT_EQ(talk_files(on.pack.dir()), before);
}

TEST(StudioTalk, AConversationIsMadeAndItsEntryChangedAndUndone) {
    for (const char* const pack : {"games/long_ebb", "packs/examples/small-trade"}) {
        auto on = opened("create", pack);
        const auto before = talk_files(on.pack.dir());
        const json checked = run(on, "check", json::object());
        const json made =
            run(on, "talk.create", {{"talk", "hand"}, {"speaker", "{who}"}, {"text", "Good day."}});
        // (The ledger of the pack has both files, as it has the others made by hand.)
        for (const char* const file : {"dialog/hand.json", "words/hand.json"}) {
            bool listed = false;
            for (const auto& ledger : on.pack.files())
                if (studio::is_ledger(ledger))
                    listed = listed || studio::checksum_in(**on.pack.read(ledger), file);
            EXPECT_TRUE(listed) << pack << " " << file << " " << made.dump();
        }
        EXPECT_TRUE(run(on, "talk.check", {{"talk", "hand"}}).dump().find("no_speaker_insert") !=
                    std::string::npos);
        run(on, "talk.set_names",
            {{"talk", "hand"}, {"values", {{"inserts", {{"who", "talk.with.name"}}}}}});
        const json step =
            run(on, "talk.play", {{"talk", "hand"}, {"values", {{"talk.with.name", "Old Tam"}}}});
        EXPECT_EQ(step["steps"][0]["text"], "Good day.");
        run(on, "save", json::object());
        EXPECT_EQ(run(on, "check", json::object()), checked) << pack;

        run(on, "talk.set_entry", {{"talk", "hand"}, {"values", {{"name", "dock-hand"}}}});
        const json entry = run(on, "talk.show", {{"talk", "hand"}})["entries"];
        ASSERT_EQ(entry.size(), 1u);
        EXPECT_EQ(entry[0]["values"]["name"], "dock-hand");
        // (A species and a cluster have one conversation, and a picture must be there.)
        EXPECT_NE(refused(on, "talk.set_entry",
                          {{"talk", "hand"}, {"values", {{"species", 2}, {"name", nullptr}}}})
                      .find("already has a conversation"),
                  std::string::npos);
        refused(on, "talk.set_entry", {{"talk", "hand"}, {"values", {{"name", nullptr}}}});
        refused(on, "talk.set_entry", {{"talk", "hand"}, {"values", {{"pan", "nowhere"}}}});
        refused(on, "talk.set_entry", {{"talk", "hand"}, {"values", {{"name", "Dock Hand"}}}});
        refused(on, "talk.create", {{"talk", "hand"}, {"text", "Again."}});
        refused(on, "talk.create", {{"talk", "conversations"}, {"text", "Again."}});

        while (on.pack.history() && !on.pack.history()->empty())
            run(on, "undo", json::object());
        EXPECT_EQ(talk_files(on.pack.dir()), before) << pack;
        EXPECT_EQ(run(on, "check", json::object()), checked) << pack;
    }
}

TEST(StudioTalk, WhoATalkIsWithMayBeAModelOrASpriteAndAStateHasALook) {
    auto on = opened("look", "packs/examples/small-outpost");
    const auto texts = [&] {
        return std::pair{**on.pack.read("dialog/conversations.json"),
                         **on.pack.read("scenes/2d/officer.json")};
    };
    const auto before = texts();
    const json checked = run(on, "check", json::object());
    json look = run(on, "talk.show", {{"talk", "officer"}})["look"];
    EXPECT_EQ(look["keys"]["sprite"], "ships:officer");
    EXPECT_NE(look["expressions"].dump().find("worried"), std::string::npos);
    EXPECT_NE(look["models"].dump().find("ships:marine"), std::string::npos);
    EXPECT_NE(look["sprites"].dump().find("astronaut"), std::string::npos);

    const auto with = [&](const json& values) {
        return json{{"talk", "officer"}, {"values", values}};
    };
    run(on, "talk.set_look", with({{"expression", "happy"}, {"turn", nullptr}}));
    look = run(on, "talk.show", {{"talk", "officer"}})["look"];
    EXPECT_EQ(look["keys"]["expression"], "happy");
    EXPECT_FALSE(look["keys"].contains("turn"));
    // (What the game would refuse is refused, and so is a sprite that is not there.)
    EXPECT_NE(refused(on, "talk.set_look", with({{"expression", "furious"}})).find("surprised"),
              std::string::npos);
    refused(on, "talk.set_look", with({{"sprite", "ships:pilot"}}));
    refused(on, "talk.set_look", with({{"sprite", "pilot"}}));
    refused(on, "talk.set_look", with({{"height", 300}}));
    refused(on, "talk.set_look", with({{"loud", true}}));
    // A sprite in its place has none of a model's keys, and a place on the scene.
    run(on, "talk.set_look", with({{"sprite", "astronaut"}}));
    look = run(on, "talk.show", {{"talk", "officer"}})["look"];
    EXPECT_FALSE(look["keys"].contains("camera")) << look.dump();
    EXPECT_TRUE(look["keys"].contains("at"));
    EXPECT_FALSE(look.contains("expressions"));
    run(on, "undo", json::object());
    run(on, "undo", json::object());
    EXPECT_EQ(texts(), before);

    const json state{{"talk", "officer"}, {"state", "ask"}, {"values", {{"expression", "happy"}}}};
    run(on, "talk.set_state", state);
    const json shown = run(on, "talk.show", {{"talk", "officer"}});
    for (const auto& one : shown["states"])
        EXPECT_EQ(one.value("expression", "") == "happy" || one["name"] != "ask", true) << one;

    // One with nothing to show it is given a scene, and its entry names it.
    run(on, "talk.create", {{"talk", "mate"}, {"text", "Mind your thumb."}});
    refused(on, "talk.set_look", {{"talk", "mate"}, {"values", {{"turn", 10}}}});
    run(on, "talk.set_look", {{"talk", "mate"}, {"values", {{"sprite", "ships:marine"}}}});
    EXPECT_EQ(run(on, "talk.show", {{"talk", "mate"}})["entries"][0]["values"]["pan"], "mate");
    run(on, "save", json::object());
    EXPECT_EQ(run(on, "check", json::object()), checked);
}

TEST(StudioTalk, AConversationThatCannotBeMadeWritesNothing) {
    auto on = opened("not-made", "packs/examples/small-trade");
    const auto dir = on.pack.dir();
    const auto texts = [&] {
        auto out = talk_files(dir);
        for (const auto& file : on.pack.files())
            if (studio::is_ledger(file))
                out[file] = **on.pack.read(file);
        return out;
    };
    std::ofstream(dir / "words/Loud.json", std::ios::binary) << "{}";
    std::ofstream(dir / "words/spare.json", std::ios::binary) << "{}";
    const auto before = texts();
    // (A name that is none, one that only differs in its capitals, and one of which a file is
    // there.)
    for (const char* const name : {"", "../hand", "a/b", "a\\b", "Hand", "h nd", "hand.json", "..",
                                   "1st", "-x", "loud", "spare", "conversations"})
        refused(on, "talk.create", {{"talk", name}, {"text", "Good day."}});
    refused(on, "talk.create", {{"talk", std::string(300, 'a')}, {"text", "Good day."}});
    // (Names that only some systems could write files of are refused on all of them.)
    for (const auto& name : {std::string(65, 'a'), std::string("con"), std::string("nul"),
                             std::string("com1"), std::string("lpt9")})
        EXPECT_NE(refused(on, "talk.create", {{"talk", name}, {"text", "Good day."}})
                      .find("on every system"),
                  std::string::npos);
    refused(on, "talk.create", {{"talk", "hand"}, {"text", " "}});
    refused(on, "talk.create", {{"talk", "hand"}, {"text", "x"}, {"speaker", "Two\nlines"}});
    refused(on, "talk.create",
            {{"talk", "hand"}, {"text", "x"}, {"values", {{"graph", "../game"}}}});
    EXPECT_FALSE(on.pack.unsaved());
    EXPECT_EQ(texts(), before);

    // Where one of its files cannot be written none is, and it can be saved afterwards.
    run(on, "talk.create", {{"talk", "hand"}, {"text", "Good day."}});
    const auto shut = [&](bool closed) {
        fs::permissions(dir / "words", fs::perms::owner_write,
                        closed ? fs::perm_options::remove : fs::perm_options::add);
    };
    shut(true);
    const bool open_all_the_same = static_cast<bool>(std::ofstream(dir / "words/probe"));
    if (!open_all_the_same) {
        refused(on, "save", json::object());
        EXPECT_FALSE(fs::exists(dir / "dialog/hand.json"));
        EXPECT_EQ(talk_files(dir), [&] {
            auto files = before;
            std::erase_if(files, [](const auto& one) { return studio::is_ledger(one.first); });
            return files;
        }());
    }
    shut(false);
    fs::remove(dir / "words/probe");
    run(on, "save", json::object());
    EXPECT_TRUE(fs::exists(dir / "dialog/hand.json"));
    run(on, "undo", json::object());
    EXPECT_EQ(texts(), before) << "the ledger too";
    run(on, "redo", json::object());
    EXPECT_TRUE(fs::exists(dir / "words/hand.json"));
}

TEST(StudioTalk, AConversationOfTheLongestNameOrOneLikeADevicesIsMadeAndSaved) {
    auto on = opened("long-name", "packs/examples/small-trade");
    for (const auto& name : {std::string(64, 'a'), std::string("console"), std::string("com")}) {
        run(on, "talk.create", {{"talk", name}, {"text", "Good day."}});
        run(on, "save", json::object());
        EXPECT_TRUE(fs::exists(on.pack.dir() / ("words/" + name + ".json"))) << name;
    }
}

TEST(StudioTalk, AConversationWhoseFilesAToolWritesIsNotMade) {
    auto on = opened("by-a-tool", "packs/examples/small-trade");
    fs::create_directories(on.pack.dir() / "tools");
    std::ofstream(on.pack.dir() / "tools/made_files.json", std::ios::binary)
        << R"({"tools": [{"run": "python3 tools/talks.py", "writes": ["dialog/*.json"], "reads": []}]})";
    EXPECT_NE(refused(on, "talk.create", {{"talk", "hand"}, {"text", "Good day."}})
                  .find("python3 tools/talks.py"),
              std::string::npos);
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioTalk, TheListIsFoundWhereItsFirstEntryHasANameAndWhereItIsNotThereYet) {
    {
        auto on = opened("first-name", "packs/examples/small-trade");
        const auto count = run(on, "talk.list", json::object())["talks"].size();
        ASSERT_GT(count, 0u);
        const auto index = on.pack.dir() / "dialog/conversations.json";
        std::ifstream in(index);
        json all = json::parse(in);
        const json keeper{{"name", "keeper"}, {"graph", all[0]["graph"]}, {"bin", all[0]["bin"]}};
        all.insert(all.begin(), keeper);
        in.close();
        std::ofstream(index) << all.dump(1);
        auto again = studio::project::open(on.pack.dir(), on.pack.dir().parent_path() / "state2");
        ASSERT_TRUE(again);
        studio::studio_session with{std::move(*again), {}, "test"};
        const json talks = run(with, "talk.list", json::object())["talks"];
        EXPECT_EQ(talks.size(), count) << "the keeper has a graph another has too";
        EXPECT_EQ(talks[0]["of"], "keeper");
    }
    auto on = opened("no-list", "packs/examples/small-trade");
    const auto dir = on.pack.dir();
    for (const auto& [file, text] : talk_files(dir))
        if (file.starts_with("dialog/"))
            fs::remove(dir / file);
    auto again = studio::project::open(dir, dir.parent_path() / "state2");
    ASSERT_TRUE(again);
    studio::studio_session with{std::move(*again), {}, "test"};
    EXPECT_TRUE(run(with, "talk.list", json::object())["talks"].empty());
    run(with, "talk.create", {{"talk", "hand"}, {"text", "Good day."}});
    const json talks = run(with, "talk.list", json::object())["talks"];
    ASSERT_EQ(talks.size(), 1u);
    EXPECT_EQ(talks[0]["of"], "hand");
}

TEST(StudioTalk, AButtonThatDidNothingAndNowEndsTheTalkIsToldOf) {
    // (The words are given buttons no choice goes with, as a file a person wrote may.)
    const auto with_buttons = [](const std::string& name, const json& buttons) {
        const fs::path work = starspeed::test_files::temp_root() / ("studio-talk-" + name);
        fs::remove_all(work);
        fs::create_directories(work);
        fs::copy(source / "games/long_ebb", work / "pack", fs::copy_options::recursive);
        const fs::path words = work / "pack/words/orrow.json";
        json read = json::parse(std::ifstream(words));
        read["nodes"][1]["right"] = buttons;
        std::ofstream(words, std::ios::binary | std::ios::trunc) << read.dump(1);
        auto made = studio::project::open(work / "pack", work / "state");
        EXPECT_TRUE(made) << made.error().message;
        return studio::studio_session{std::move(*made), {}, "test"};
    };
    const json state{{"talk", "orrow"}, {"state", "bristle"}};
    const auto with = [&](json more) {
        more.update(state);
        return more;
    };
    // (Two lines of the list, then the buttons: the second button is answer 3.)
    auto set = with_buttons("ending_set", json::array({"Trade", "Leave"}));
    const json one = run(set, "talk.set_answer",
                         with({{"answer", 3}, {"values", {{"actions", json::array()}}}}));
    EXPECT_EQ(one["now_end_the_talk"], (json::array({"Trade", "Leave"}))) << one.dump();
    EXPECT_NE(one.value("warning", "").find("end the talk now"), std::string::npos) << one.dump();

    auto added = with_buttons("ending_add", json::array({"Trade"}));
    const json two = run(added, "talk.add_answer",
                         with({{"kind", "button"}, {"values", {{"text", "Leave"}}}}));
    EXPECT_EQ(two["now_end_the_talk"], (json::array({"Trade"}))) << two.dump();
}

TEST(StudioTalk, AStateThatEndsTheTalkIsPlayedWithWhatItDoes) {
    auto on = opened("end_state", "packs/examples/small-trade");
    const auto write = [&](const json& graph) {
        std::ofstream(on.pack.dir() / "dialog/quayfolk.json", std::ios::binary | std::ios::trunc)
            << graph.dump(1);
    };
    json graph = json::parse(std::ifstream(on.pack.dir() / "dialog/quayfolk.json"));
    graph["on_end"] = json::array({{{"actions", {"after"}}}});
    graph["states"]["first"]["continue"] = "sold";
    graph["states"]["sold"] = {{"end", true},
                               {"on_enter", json::array({{{"var", "quay.sold"}, {"add", 1}}})},
                               {"actions", {"trade"}}};
    write(graph);
    const json done{"trade", "after"};
    // By a pick, and from the state itself: the same, once.
    for (const json& how : {json{{"state", "first"}, {"picks", {0}}}, json{{"state", "sold"}}}) {
        json args = how;
        args["talk"] = "quayfolk";
        const json played = run(on, "talk.play", args);
        EXPECT_EQ(played["actions"], done) << played.dump();
        EXPECT_EQ(played["values"]["quay.sold"], 1) << played.dump();
        EXPECT_EQ(played["steps"].back()["ended"], true) << played.dump();
    }
    // As well where the talk's own opening ends in it.
    graph["start"] = json::array({{{"state", "sold"}}});
    write(graph);
    for (const json& args : {json{{"talk", "quayfolk"}, {"state", "sold"}},
                             json{{"talk", "quayfolk"}, {"state", "first"}, {"picks", {0}}}})
        EXPECT_EQ(run(on, "talk.play", args)["actions"], done);
}

#ifdef STARSPEED_STUDIO_HAS_WINDOW
TEST(StudioTalk, TheGameDrawsATalkAtAState) {
    auto on = opened("draw", "games/long_ebb");
    for (const auto& [name, state] : std::map<std::string, std::string>{
             {"warden", "status"}, {"vellid", ""}, {"orrow", ""}, {"sesh", ""}}) {
        const auto talk = studio::talk::load(on.pack, name);
        ASSERT_TRUE(talk) << talk.error().message;
        const fs::path out = on.pack.dir().parent_path() / (name + ".png");
        const auto drawn = studio::draw_talk(on.pack, {talk->at, state, json::object(), -1}, out);
        ASSERT_TRUE(drawn) << drawn.error().message;
        EXPECT_GT(fs::file_size(out), 10000u) << name;
    }
}

/// The state the game's own try of a talk opens at, or why it opens none.
std::string opens_at(studio::stage& on, const std::string& name, const std::string& given) {
    const auto state = studio::try_talk(on, name, given);
    return state ? *state : "refused: " + state.error().message;
}

TEST(StudioTalk, TheGameHoldsEveryShippedConversationByItself) {
    for (const auto& pack : packs) {
        SCOPED_TRACE(pack);
        auto on = opened("try", pack);
        const auto stage = studio::stage::open(on.pack, nullptr);
        ASSERT_TRUE(stage) << stage.error().message;
        const auto all = studio::talk::list(on.pack);
        ASSERT_TRUE(all);
        EXPECT_FALSE(all->empty());
        for (const auto& one : *all) {
            const auto state = opens_at(**stage, one.name, {});
            EXPECT_FALSE(state.empty() || state.starts_with("refused"))
                << one.name << ": " << state;
        }
    }
}

TEST(StudioTalk, AConversationIsTriedWithTheValuesGivenOverTheGamesOwn) {
    auto on = opened("try_values", "games/long_ebb");
    const auto stage = studio::stage::open(on.pack, nullptr);
    ASSERT_TRUE(stage) << stage.error().message;
    EXPECT_EQ(opens_at(**stage, "orrow", {}), "challenge");
    EXPECT_EQ(opens_at(**stage, "orrow", R"({"species.3.met": 1})"), "hall");
    // (The opening's own action works these out from the place, and what was given holds.)
    EXPECT_EQ(opens_at(**stage, "vellid", R"({"ebb.drowned": 1})"), "closed");
    // (Refused in sentences that say what would be taken.)
    EXPECT_NE(opens_at(**stage, "orrow", "[1]").find("for example"), std::string::npos);
    EXPECT_NE(opens_at(**stage, "nobody", {}).find("Its conversations are: "), std::string::npos);
}
#endif

} // namespace
