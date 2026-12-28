// starspeed-studio's encounters: what the commands write is what the game reads, a file a person
// wrote is only read, the checker's word comes with every change, and the game tries one.
#include "games/wide/supply/encounter_base.h"
#include "games/wide/supply/place_encounter_json.h"
#include "pack/pack_tool.h"
#include "studio/core/commands.h"
#include "studio/core/encounter_look.h"
#include "studio/core/ownership.h"
#include "studio/core/project.h"
#include "temp_root.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

std::string slurp(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// A session on a copy of The Long Ebb.
studio::studio_session opened(const std::string& name) {
    const fs::path work = starspeed::test_files::temp_root() / name;
    fs::remove_all(work);
    fs::create_directories(work);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "games/long_ebb", work / "pack",
             fs::copy_options::recursive);
    auto made = studio::project::open(work / "pack", work / "state");
    EXPECT_TRUE(made) << made.error().message;
    return {std::move(*made), STARSPEED_LAUNCHER, "test"};
}

json run(studio::studio_session& on, const std::string& command,
         const json& args = json::object()) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_TRUE(done) << command << ": " << done.error().message;
    return done ? *done : json();
}

std::string refused(studio::studio_session& on, const std::string& command, const json& args) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_FALSE(done) << command << " was not refused";
    return done ? std::string() : done.error().message;
}

std::string problems_in(const json& answer) {
    std::string out;
    for (const auto& one : answer.value("problems", json::array()))
        out += one.dump() + "\n";
    return out;
}

TEST(StudioEncounter, AHandWrittenOneIsOnlyReadAndCanBeCopied) {
    auto on = opened("starspeed_studio_encounter_hand");
    const fs::path file = on.pack.dir() / "encounters/last_copies.json";
    const std::string written = slurp(file);
    const json shown = run(on, "encounter.show", {{"name", "last_copies"}});
    EXPECT_FALSE(shown["editable"].get<bool>());
    EXPECT_EQ(shown["owner"], "hand-written");
    EXPECT_EQ(shown["encounter"]["ships"].size(), 2u);
    const auto why = refused(on, "encounter.set",
                             {{"name", "last_copies"}, {"values", {{"chance", 40}}}});
    EXPECT_NE(why.find("encounter.copy"), std::string::npos) << why;

    run(on, "encounter.copy", {{"name", "last_copies"}, {"to", "copies_again"}});
    run(on, "encounter.set", {{"name", "copies_again"}, {"values", {{"chance", 40}}}});
    run(on, "save");
    EXPECT_EQ(slurp(file), written);
    const json copy = run(on, "encounter.show", {{"name", "copies_again"}});
    EXPECT_TRUE(copy["editable"].get<bool>());
    EXPECT_EQ(copy["encounter"]["chance"], 40);
    EXPECT_EQ(copy["encounter"]["notice"], shown["encounter"]["notice"]);
}

TEST(StudioEncounter, AnImprovedVersionStandsInForTheOriginal) {
    auto on = opened("starspeed_studio_encounter_improved");
    const fs::path file = on.pack.dir() / "encounters/last_copies.json";
    const std::string written = slurp(file);
    const json made = run(on, "encounter.improve", {{"name", "last_copies"}});
    EXPECT_EQ(made["name"], "last_copies_improved");
    run(on, "encounter.set",
        {{"name", "last_copies_improved"}, {"values", {{"chance", 40}, {"notice", "Mine."}}}});
    const auto second = refused(on, "encounter.improve", {{"name", "last_copies"}});
    EXPECT_NE(second.find("last_copies_improved"), std::string::npos) << second;
    run(on, "save");
    EXPECT_EQ(slurp(file), written);

    // (The original is out of the game, and the version goes by its name.)
    std::vector<starspeed::games::supply::place_encounter> all;
    for (const char* name : {"last_copies", "last_copies_improved"}) {
        auto read = starspeed::games::supply::read_place_encounter(
            slurp(on.pack.dir() / "encounters" / (std::string(name) + ".json")), name, name);
        ASSERT_TRUE(read) << read.error().message;
        all.push_back(std::move(*read));
    }
    auto two = all;
    two.push_back(all.back());
    two.back().name = "a_third";
    const auto both = starspeed::games::supply::replace_improved(two);
    ASSERT_FALSE(both);
    EXPECT_NE(both.error().message.find("only one in its place"), std::string::npos)
        << both.error().message;
    ASSERT_TRUE(starspeed::games::supply::replace_improved(all));
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].name, "last_copies");
    EXPECT_EQ(all[0].file, "last_copies_improved");
    EXPECT_EQ(all[0].chance, 40);
    const json why = run(on, "encounter.why", {{"name", "last_copies"}});
    EXPECT_EQ(why["replaced_by"], "last_copies_improved");
    // (A copy of the version is another encounter.)
    run(on, "encounter.copy", {{"name", "last_copies_improved"}, {"to", "another"}});
    EXPECT_FALSE(run(on, "encounter.show", {{"name", "another"}})["encounter"].contains("improves"));
    const fs::path out = on.pack.dir().parent_path() / "tried.png";
    run(on, "save");
    for (const char* name : {"last_copies", "last_copies_improved"})
        run(on, "render", {{"encounter", name}, {"out", out.string()}});

    // (The original changes: that is told, and merged part by part.)
    std::string changed = written;
    changed.replace(changed.find("\"chance\": 100"), 13, "\"chance\": 70");
    changed.replace(changed.find("\"once\""), 6, "3");
    std::ofstream(file, std::ios::binary | std::ios::trunc) << changed;
    const json shown = run(on, "encounter.show", {{"name", "last_copies_improved"}});
    EXPECT_TRUE(shown["original_changed"].get<bool>());
    EXPECT_NE(problems_in(shown).find("Changed there: chance and repeat."), std::string::npos)
        << problems_in(shown);
    EXPECT_EQ(shown["merge"]["takes"], json::array({"repeat"}));
    EXPECT_EQ(shown["merge"]["conflicts"], json::array({"chance"}));
    bool warned = false;
    for (const auto& one : starspeed::tools::pack::check_pack(on.pack.dir()))
        warned = warned || (one.warning && one.file == "encounters/last_copies_improved.json" &&
                            one.what.find("has changed since") != std::string::npos);
    EXPECT_TRUE(warned);
    run(on, "encounter.merge", {{"name", "last_copies_improved"}});
    const json merged = run(on, "encounter.show", {{"name", "last_copies_improved"}});
    EXPECT_EQ(merged["encounter"]["repeat"], 3);
    EXPECT_EQ(merged["encounter"]["chance"], 40);
    EXPECT_EQ(merged["encounter"]["notice"], "Mine.");
    EXPECT_FALSE(merged["original_changed"].get<bool>());
    refused(on, "encounter.seen_new", {{"name", "last_copies_improved"}});
}

TEST(StudioEncounter, TheCommandsWriteWhatTheGameReads) {
    auto on = opened("starspeed_studio_encounter_made");
    run(on, "encounter.new", {{"name", "made"}, {"at", "Margin"}});
    run(on, "encounter.add_ship", {{"name", "made"},
                                   {"species", "vellid"},
                                   {"kind", "kite"},
                                   {"place", {0, 6000, 0}},
                                   {"heading", 32768}});
    const json two = run(on, "encounter.add_ship", {{"name", "made"},
                                                    {"species", "sesh"},
                                                    {"kind", "skiff"},
                                                    {"place", {0, 6100, 0}}});
    EXPECT_NE(problems_in(two).find("this ship overlaps ship 1"), std::string::npos)
        << problems_in(two);
    const json moved = run(on, "encounter.set_ship",
                           {{"name", "made"}, {"ship", 2}, {"values", {{"place", {5000, 9000, 0}}}}});
    EXPECT_EQ(problems_in(moved).find("overlaps"), std::string::npos) << problems_in(moved);
    run(on, "encounter.set",
        {{"name", "made"},
         {"values",
          {{"speaks", "sesh"},
           {"player", {{"place", {0, -2000, 0}}, {"thrust_percent", 150}}},
           {"keeps", {{"losses", false}}},
           {"when", json::array({{{"var", "ebb.showed_chart"}, {"op", "=="}, {"value", 0}}})}}}});
    const auto bad = refused(on, "encounter.set", {{"name", "made"}, {"values", {{"chance", 0}}}});
    EXPECT_NE(bad.find("chance"), std::string::npos) << bad;
    run(on, "save");

    const std::string text = slurp(on.pack.dir() / "encounters/made.json");
    const auto read = starspeed::games::supply::read_place_encounter(text, "made", "made.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->ships.size(), 2u);
    EXPECT_EQ(read->ships[1].ship.at[0], 5000);
    EXPECT_EQ(read->speaks, "sesh");
    ASSERT_TRUE(read->player);
    EXPECT_EQ(read->player->at[1], -2000);
    EXPECT_EQ(read->numbers.thrust_percent, 150);
    EXPECT_FALSE(read->keeps.losses);
    EXPECT_EQ(studio::owner_of_encounter(text), studio::script_owner::studio);

    // (The ship that answers a hail is taken out: so is what named it.)
    run(on, "encounter.remove_ship", {{"name", "made"}, {"ship", 2}});
    EXPECT_FALSE(run(on, "encounter.show", {{"name", "made"}})["encounter"].contains("speaks"));
    run(on, "undo");
    EXPECT_EQ(slurp(on.pack.dir() / "encounters/made.json"), text);

    // (Changed by hand, it is only read.)
    std::string other = text;
    other.replace(other.find("5000"), 4, "5500");
    std::ofstream(on.pack.dir() / "encounters/made.json", std::ios::binary | std::ios::trunc)
        << other;
    EXPECT_EQ(run(on, "encounter.show", {{"name", "made"}})["owner"], "changed by hand");
    refused(on, "encounter.remove_ship", {{"name", "made"}, {"ship", 1}});
}

// (A pack with no data files of the game's own still has its ship and fight numbers read.)
TEST(StudioEncounter, TheShipAndItsNumbersAreListed) {
    auto on = opened("starspeed_studio_encounter_options");
    const json there = run(on, "encounter.options");
    EXPECT_FALSE(there["bays"].empty());
    EXPECT_TRUE(there["hull"].get<bool>());
    EXPECT_TRUE(there["thrust"].get<bool>());
    EXPECT_TRUE(there["gravity"].get<bool>());
}

TEST(StudioEncounter, WhyAnswersEachQuestion) {
    auto on = opened("starspeed_studio_encounter_why");
    const json none = run(on, "encounter.why", {{"name", "last_copies"}});
    EXPECT_FALSE(none["could_happen"].get<bool>());
    EXPECT_EQ(none["conditions"].size(), 4u);
    const json day = run(on, "encounter.why",
                         {{"name", "last_copies"}, {"values", {{"mod.long-ebb.day", 12}}}});
    EXPECT_TRUE(day["could_happen"].get<bool>()) << day.dump();
    const json again = run(on, "encounter.why", {{"name", "last_copies"},
                                                 {"values", {{"mod.long-ebb.day", 12}}},
                                                 {"seen", 1}});
    EXPECT_FALSE(again["could_happen"].get<bool>());
}

TEST(StudioEncounter, TheGameTriesOne) {
    auto on = opened("starspeed_studio_encounter_try");
    const fs::path out = on.pack.dir().parent_path() / "tried.png";
    run(on, "render", {{"encounter", "last_copies"}, {"out", out.string()}});
    EXPECT_GT(fs::file_size(out), 1000u);
    const auto why = refused(on, "render", {{"encounter", "nothing"}, {"out", out.string()}});
    EXPECT_NE(why.find("Its encounters are: last_copies."), std::string::npos) << why;
}

TEST(StudioEncounter, SeveralShipsAreTakenOutAsOneStep) {
    auto on = opened("studio_encounter_out");
    run(on, "encounter.new", {{"name", "made"}, {"at", "Margin"}});
    for (const int ahead : {3000, 4000, 5000})
        run(on, "encounter.add_ship",
            {{"name", "made"}, {"species", "vellid"}, {"kind", "kite"}, {"place", {0, ahead, 0}}});
    const auto was = run(on, "encounter.show", {{"name", "made"}})["encounter"];
    run(on, "encounter.remove_ship", {{"name", "made"}, {"ships", {1, 3}}});
    const auto left = run(on, "encounter.show", {{"name", "made"}})["encounter"]["ships"];
    ASSERT_EQ(left.size(), 1u);
    EXPECT_EQ(left[0], was["ships"][1]);
    run(on, "undo", json::object());
    EXPECT_EQ(run(on, "encounter.show", {{"name", "made"}})["encounter"], was);
    refused(on, "encounter.remove_ship", {{"name", "made"}});
    refused(on, "encounter.remove_ship", {{"name", "made"}, {"ships", json::array()}});
    refused(on, "encounter.remove_ship", {{"name", "made"}, {"ships", {0}}});
    refused(on, "encounter.remove_ship", {{"name", "made"}, {"ships", {1, 4}}});
    refused(on, "encounter.remove_ship", {{"name", "made"}, {"ship", 1}, {"ships", {2}}});
    EXPECT_EQ(run(on, "encounter.show", {{"name", "made"}})["encounter"], was);
}

TEST(StudioEncounter, AViewIsAskedOfTheWindowAndRefusedInWholeSentences) {
    auto on = opened("studio_encounter_view");
    run(on, "encounter.new", {{"name", "made"}, {"at", "Margin"}});
    const json view{{"name", "made"}, {"view", "behind"}};
    const auto none = studio::run_command(on, "encounter.in_view", view);
    ASSERT_FALSE(none);
    EXPECT_NE(none.error().message.find("without its window"), std::string::npos)
        << none.error().message;

    studio::encounter_look asked;
    fs::path into;
    on.look_at_encounter = [&](const studio::project&, const studio::encounter_look& look,
                               const fs::path& out) -> starspeed::core::result<json> {
        asked = look;
        into = out;
        return json::object();
    };
    run(on, "encounter.in_view", view);
    EXPECT_EQ(asked.from, "behind");
    EXPECT_TRUE(into.empty());
    const std::string out = "encounter_view.png";
    run(on, "render",
        {{"encounter", "made"},
         {"view", "free"},
         {"eye", {-4000, -2000, 3000}},
         {"aim", {0, 4000, 0}},
         {"out", out}});
    EXPECT_EQ(asked.from, "free");
    ASSERT_TRUE(asked.eye && asked.aim);
    EXPECT_EQ((*asked.eye)[0], -4000);
    EXPECT_EQ(into, fs::path(out));
    run(on, "render",
        {{"encounter", "made"},
         {"view", "composed_edit"},
         {"of", "cockpit"},
         {"select", "player"},
         {"out", out}});
    EXPECT_EQ(asked.view, "composed_edit");
    EXPECT_EQ(asked.from, "cockpit");
    EXPECT_EQ(asked.chosen, 0);

    for (const json& wrong :
         {json{{"view", "sideways"}}, json{{"view", "behind"}, {"eye", {0, 0, 0}}},
          json{{"view", "free"}, {"eye", {0, 0}}}, json{{"view", "free"}, {"aim", {0, 0, 0}}},
          json{{"view", "free"}, {"eye", {1, 2, 3}}, {"aim", {1, 2, 3}}},
          json{{"view", "behind"}, {"select", "ship:1"}},
          json{{"view", "grid"}, {"select", "ship:1"}}, json{{"view", "cockpit"}, {"of", "behind"}},
          json{{"view", "grid"}, {"tick", 3}}, json{{"of", "behind"}}}) {
        json args{{"encounter", "made"}, {"out", out}};
        args.update(wrong);
        refused(on, "render", args);
    }
    refused(on, "render", {{"room", "bridge"}, {"view", "grid"}, {"out", out}});
    // A place is as far off as a scene holds one, and no farther.
    run(on, "encounter.in_view", {{"name", "made"}, {"view", "free"}, {"eye", {4000000, 0, 0}}});
    for (const char* key : {"eye", "aim"})
        for (const double far : {4000001.0, -4200000.0, 2200000000.0}) {
            json args{{"name", "made"}, {"view", "free"}, {"eye", {0, -5000, 0}}};
            args[key] = {0, far, 0};
            const auto why = refused(on, "encounter.in_view", args);
            EXPECT_NE(why.find("from -4000000 to 4000000"), std::string::npos) << why;
        }
}

TEST(StudioEncounter, ShipsAreMovedTogetherAsOneStep) {
    auto on = opened("starspeed_studio_encounter_move");
    run(on, "encounter.copy", {{"name", "last_copies"}, {"to", "moved"}});
    run(on, "encounter.move", {{"name", "moved"}, {"ships", {0, 2}}, {"by", {100, -20, 5}}});
    json shown = run(on, "encounter.show", {{"name", "moved"}})["encounter"];
    EXPECT_EQ(shown["player"]["place"], json({100, -20, 5}));
    EXPECT_EQ(shown["ships"][0]["place"], json({-2250, 5400, 600}));
    EXPECT_EQ(shown["ships"][1]["place"], json({2350, 6280, -495}));

    const auto why = refused(on, "encounter.move",
                             {{"name", "moved"}, {"ships", {3}}, {"by", {1, 1, 1}}});
    EXPECT_NE(why.find("no ship number 3"), std::string::npos) << why;
    refused(on, "encounter.move", {{"name", "moved"}, {"ships", {1}}, {"by", {1, 1}}});
    refused(on, "encounter.move", {{"name", "last_copies"}, {"ships", {1}}, {"by", {1, 1, 1}}});

    run(on, "undo");
    shown = run(on, "encounter.show", {{"name", "moved"}})["encounter"];
    EXPECT_EQ(shown["ships"][1]["place"], json({2250, 6300, -500}));
}

} // namespace
