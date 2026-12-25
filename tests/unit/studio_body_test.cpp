// starspeed-studio's commands for where a system's bodies stand: what they write is what the game
// reads, only files the studio wrote are changed, and the checker's word comes with each change.
#include "games/wide/supply/body_layout_json.h"
#include "games/wide/supply/place_encounter_json.h"
#include "studio/core/commands.h"
#include "studio/core/ownership.h"
#include "studio/core/project.h"
#include "temp_root.h"

#include <array>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <string>

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

std::string slurp(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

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

json body_of(const json& listed, const std::string& id) {
    for (const auto& one : listed.at("bodies"))
        if (one.at("id") == id)
            return one;
    ADD_FAILURE() << "no body " << id << " in " << listed.dump();
    return {};
}

TEST(StudioBodies, ASystemsBodiesAreListedMovedAndPutBack) {
    auto on = opened("starspeed_studio_bodies_system");
    const json systems = run(on, "body.list");
    EXPECT_FALSE(systems["systems"].empty());
    const json before = run(on, "body.list", {{"system", "harbour"}});
    EXPECT_EQ(before["system"], "Harbour");
    ASSERT_EQ(before["bodies"].size(), 3u);
    EXPECT_EQ(body_of(before, "sys.world")["from"], "scenery");
    EXPECT_FALSE(before["layout"]["there"].get<bool>());

    run(on, "body.move",
        {{"system", "Harbour"}, {"body", "sys.world"}, {"place", {-9000, 30000, -2000}}});
    const json moved = run(on, "body.list", {{"system", "Harbour"}});
    EXPECT_EQ(body_of(moved, "sys.world")["place"], json({-9000, 30000, -2000}));
    EXPECT_EQ(body_of(moved, "sys.world")["usual"], body_of(before, "sys.world")["place"]);
    EXPECT_EQ(body_of(moved, "sys.world")["from"], "layout");
    EXPECT_EQ(body_of(moved, "sys.second")["place"], body_of(before, "sys.second")["place"]);
    run(on, "save");
    const std::string text = slurp(on.pack.dir() / "bodies/harbour.json");
    const auto read = starspeed::games::supply::read_body_layout(text, "bodies/harbour.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->places.at("sys.world"), (std::array<int, 3>{-9000, 30000, -2000}));
    EXPECT_EQ(studio::owner_of_encounter(text), studio::script_owner::studio);

    run(on, "body.reset", {{"system", "Harbour"}});
    EXPECT_EQ(body_of(run(on, "body.list", {{"system", "Harbour"}}), "sys.world")["from"],
              "scenery");
    refused(on, "body.reset", {{"system", "Harbour"}});
    const auto far =
        refused(on, "body.move",
                {{"system", "Harbour"}, {"body", "sys.sun"}, {"place", {4000000, 4000000, 0}}});
    EXPECT_NE(far.find("4000000"), std::string::npos) << far;
    const auto none = refused(on, "body.move",
                              {{"system", "Margin"}, {"body", "sys.second"}, {"place", {1, 2, 3}}});
    EXPECT_NE(none.find("sys.world"), std::string::npos) << none;
}

TEST(StudioBodies, AHandWrittenLayoutIsOnlyReadAndAnEncounterHasItsOwnPlaces) {
    auto on = opened("starspeed_studio_bodies_hand");
    fs::create_directories(on.pack.dir() / "bodies");
    const std::string written =
        "{\"system\": \"Margin\",\n \"bodies\": {\"sys.sun\": {\"place\": [0, 900000, 0]}}}\n";
    std::ofstream(on.pack.dir() / "bodies/mine.json", std::ios::binary) << written;
    const json shown = run(on, "body.list", {{"system", "Margin"}});
    EXPECT_FALSE(shown["layout"]["editable"].get<bool>());
    EXPECT_EQ(body_of(shown, "sys.sun")["from"], "layout");
    const auto why = refused(
        on, "body.move", {{"system", "Margin"}, {"body", "sys.world"}, {"place", {0, 9000, 0}}});
    EXPECT_NE(why.find("bodies/mine.json"), std::string::npos) << why;

    run(on, "encounter.new", {{"name", "made"}, {"at", "Margin"}});
    run(on, "body.move", {{"encounter", "made"}, {"body", "sys.world"}, {"place", {0, 14000, 0}}});
    const json there = run(on, "body.list", {{"encounter", "made"}});
    EXPECT_EQ(body_of(there, "sys.world")["from"], "encounter");
    EXPECT_EQ(body_of(there, "sys.sun")["from"], "layout");
    run(on, "save");
    const std::string text = slurp(on.pack.dir() / "encounters/made.json");
    const auto read =
        starspeed::games::supply::read_place_encounter(text, "made", "encounters/made.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->numbers.body_place.at("sys.world"), (std::array<int, 3>{0, 14000, 0}));
    EXPECT_EQ(slurp(on.pack.dir() / "bodies/mine.json"), written);
    run(on, "body.reset", {{"encounter", "made"}});
    EXPECT_FALSE(run(on, "encounter.show", {{"name", "made"}})["encounter"].contains("bodies"));
    refused(on, "body.move",
            {{"encounter", "last_copies"}, {"body", "sys.world"}, {"place", {0, 9000, 0}}});
}

} // namespace
