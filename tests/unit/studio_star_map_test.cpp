// starspeed-studio's commands for how the star map in three dimensions looks, for moving star
// systems, and for how far apart they are: only the value asked for changes, an undo gives every
// byte back, the ledgers stay true, and what a move does to the journeys is said.
#include "core/sha256.h"
#include "studio/core/agent.h"
#include "studio/core/commands.h"
#include "studio/core/pack_lists.h"
#include "studio/core/project.h"
#include "studio/core/star_map.h"
#include "studio/core/system_file.h"
#include "studio/core/system_journeys.h"
#include "temp_root.h"

#include <algorithm>
#include <array>
#include <cmath>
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

constexpr const char* look_file = "content/star_map.json";
constexpr const char* cluster_file = "clusters/1.json";

std::string slurp(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

studio::studio_session opened(const std::string& name,
                              const std::string& pack = "packs/examples/small-flight") {
    const fs::path work = starspeed::test_files::temp_root() / ("studio_star_map_" + name);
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
    EXPECT_TRUE(done) << command << ": " << done.error().message;
    return done ? *done : json();
}

std::string refused(studio::studio_session& on, const std::string& command, const json& args) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_FALSE(done) << command << " was not refused";
    EXPECT_FALSE(on.pack.unsaved()) << command << " was refused and left a change";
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

/// Every file of the pack, by its path.
std::map<std::string, std::string> all_of(const studio::project& pack) {
    std::map<std::string, std::string> out;
    for (const auto& file : pack.files())
        out[file] = slurp(pack.dir() / file);
    return out;
}

/// Runs a change, saves it, expects the ledgers to be true and only `files` and a ledger to be
/// another, undoes it and expects every byte of the pack back. Gives the change's answer.
json there_and_back(studio::studio_session& on, const std::string& command, const json& args,
                    const std::vector<std::string>& files) {
    const auto before = all_of(on.pack);
    const json answer = run(on, command, args);
    run(on, "save");
    const auto now = all_of(on.pack);
    for (const auto& [file, bytes] : now) {
        const auto was = before.find(file);
        const bool meant = std::ranges::find(files, file) != files.end();
        EXPECT_EQ(was == before.end() || was->second != bytes, meant || studio::is_ledger(file))
            << file << " after " << command;
        if (studio::is_ledger(file))
            for (const auto& changed : files)
                if (const auto listed = studio::checksum_in(bytes, changed)) {
                    const auto& text = now.at(changed);
                    EXPECT_EQ(*listed,
                              starspeed::core::sha256_hex(std::span(
                                  reinterpret_cast<const std::uint8_t*>(text.data()), text.size())))
                        << changed;
                }
    }
    run(on, "undo");
    EXPECT_EQ(all_of(on.pack), before) << command << " was not undone to the byte";
    return answer;
}

json system_in(const json& shown, const std::string& name) {
    for (const auto& one : shown["systems"])
        if (one["system"] == name)
            return one;
    ADD_FAILURE() << "no " << name;
    return {};
}

} // namespace

TEST(StudioStarMap, ItIsShownWithWhatEachValueIsSetBy) {
    auto on = opened("shown");
    const json shown = run(on, "starmap.show");
    EXPECT_EQ(shown["file"], look_file);
    EXPECT_EQ(shown["there"], true);
    EXPECT_EQ(shown["look"], json::parse(slurp(on.pack.dir() / look_file)));
    EXPECT_FALSE(shown.contains("says")) << shown["says"];
    const json haven = system_in(shown, "Haven"), ashgate = system_in(shown, "Ashgate"),
               skerry = system_in(shown, "Skerry"), gaunt = system_in(shown, "Gaunt");
    EXPECT_EQ(haven["colour"], (json{{"value", {255, 206, 120}}, {"set_by", "hand"}}));
    EXPECT_EQ(haven["size"], (json{{"value", 15}, {"set_by", "hand"}}));
    EXPECT_EQ(haven["shape"], (json{{"value", "ball"}, {"set_by", "all dots"}}));
    EXPECT_EQ(gaunt["shape"], (json{{"value", "star"}, {"set_by", "hand"}}));
    EXPECT_EQ(ashgate["picture"], (json{{"value", "suns/ashgate"}, {"set_by", "hand"}}));
    EXPECT_EQ(ashgate["shape"]["value"], "picture");
    EXPECT_EQ(ashgate["frame"]["value"], "round");
    // (Its sun has no colour in this pack, so its holder's is taken.)
    EXPECT_EQ(skerry["colour"]["set_by"], "holder");
    EXPECT_EQ(skerry["colour"]["value"], skerry["automatic_colour"]);
    EXPECT_EQ(skerry["size"], (json{{"value", 12}, {"set_by", "all dots"}}));
    ASSERT_EQ(shown["lines"].size(), 3u);
    EXPECT_EQ(shown["lines"][0]["colour"], (json{96, 122, 160}));
    EXPECT_EQ(shown["lines"][2]["dashed"], true);
}

TEST(StudioStarMap, EveryChangeIsUndoneToTheByteAndKeepsTheLedgerTrue) {
    auto on = opened("bytes");
    there_and_back(on, "starmap.set",
                   {{"values",
                     {{"dots", {{"size", 14}, {"shape", nullptr}}},
                      {"turn", {{"yaw", -40}, {"tilt", 50}}},
                      {"grid", {{"show", false}}},
                      {"course", nullptr}}}},
                   {look_file});
    there_and_back(on, "starmap.set_system",
                   {{"system", "Skerry"},
                    {"values", {{"colour", {90, 200, 160}}, {"shape", "ring"}, {"size", 9.5}}}},
                   {look_file});
    there_and_back(on, "starmap.set_line",
                   {{"from", "Haven"}, {"to", "Ashgate"}, {"values", {{"width", 2}}}}, {look_file});
    there_and_back(on, "starmap.remove_line", {{"from", "skerry"}, {"to", "gaunt"}}, {look_file});
    there_and_back(on, "starmap.keep_colours", {{"by", "holder"}}, {look_file});
    there_and_back(on, "system.move", {{"systems", {"Haven", "Skerry"}}, {"by", {5, -5, 2}}},
                   {cluster_file});
    there_and_back(on, "system.set_distance",
                   {{"system", "Skerry"}, {"from", "Haven"}, {"distance", 75}}, {cluster_file});
}

TEST(StudioStarMap, NullMakesAValueAutomaticAgain) {
    auto on = opened("automatic");
    run(on, "starmap.set_system",
        {{"system", "Haven"}, {"values", {{"colour", nullptr}, {"size", nullptr}}}});
    const json haven = system_in(run(on, "starmap.show"), "Haven");
    EXPECT_NE(haven["colour"]["set_by"], "hand");
    EXPECT_EQ(haven["size"]["set_by"], "all dots");
    // (Nothing is left of an entry that says nothing.)
    EXPECT_FALSE(run(on, "starmap.show")["look"]["systems"].contains("haven"));
    // With its picture goes what is a picture's.
    const json gone =
        run(on, "starmap.set_system", {{"system", "Ashgate"}, {"values", {{"picture", nullptr}}}});
    EXPECT_TRUE(says(gone, "The value frame of Ashgate went with the picture."));
    EXPECT_EQ(run(on, "starmap.show")["look"]["systems"]["ashgate"], (json{{"size", 17}}));
}

TEST(StudioStarMap, ALineIsFoundWhicheverWayItGoes) {
    auto on = opened("lines");
    run(on, "starmap.set_line",
        {{"from", "Gaunt"},
         {"to", "Haven"},
         {"values", {{"dashed", true}, {"colour", {1, 2, 3}}}}});
    json shown = run(on, "starmap.show");
    ASSERT_EQ(shown["lines"].size(), 3u);
    EXPECT_EQ(shown["lines"][0]["from"], "haven");
    EXPECT_EQ(shown["lines"][0]["colour"], (json{1, 2, 3}));
    run(on, "starmap.set_line",
        {{"from", "Haven"}, {"to", "Gaunt"}, {"values", {{"colour", nullptr}}}});
    EXPECT_EQ(run(on, "starmap.show")["lines"][0]["colour"], (json{96, 122, 160}));
    run(on, "starmap.set_line", {{"from", "Haven"}, {"to", "Skerry"}});
    EXPECT_EQ(run(on, "starmap.show")["lines"].size(), 4u);
    run(on, "starmap.set", {{"values", {{"lines", {{"which", "none"}}}}}});
    EXPECT_TRUE(says(run(on, "starmap.set_line", {{"from", "Haven"}, {"to", "Ashgate"}}),
                     "The map shows no lines now"));
}

TEST(StudioStarMap, WhatIsWrongIsRefusedInWholeSentences) {
    auto on = opened("refused");
    const auto expect = [&](const std::string& command, const json& args,
                            const std::string& words) {
        const auto said = refused(on, command, args);
        EXPECT_TRUE(has(said, words)) << command << " said: " << said;
        EXPECT_TRUE(said.ends_with(".")) << said;
    };
    expect("starmap.set", {{"values", json::object()}}, "Give at least one value");
    expect("starmap.set", {{"values", {{"dots", {{"size", 0}}}}}}, "a number from 1 to 128");
    expect("starmap.set", {{"values", {{"stars", json::object()}}}},
           "It has dots, lines, course, grid, dust, names and turn");
    expect("starmap.set", {{"values", {{"systems", json::object()}}}}, "starmap.set_system");
    expect("starmap.set", {{"values", {{"lines", {{"list", json::array()}}}}}}, "starmap.set_line");
    expect("starmap.set", {{"values", {{"grid", true}}}}, "must be an object");
    expect("starmap.set_system", {{"system", "Nowhere"}, {"values", {{"size", 3}}}},
           "Its systems are: Haven, Gaunt, Ashgate, Skerry");
    expect("starmap.set_system", {{"system", "Haven"}, {"values", {{"color", {1, 2, 3}}}}},
           "Its values are: colour, size, shape");
    expect("starmap.set_system", {{"system", "Haven"}, {"values", {{"colour", {1, 2, 300}}}}},
           "three whole numbers from 0 to 255");
    expect("starmap.set_line", {{"from", "Haven"}, {"to", "haven"}}, "Give two systems");
    expect("starmap.remove_line", {{"from", "Haven"}, {"to", "Ashgate"}},
           "Its lines are: haven to gaunt, gaunt to skerry, skerry to ashgate");
    expect("starmap.keep_colours", {{"by", "moon"}}, "must be sun or holder");
    expect("starmap.make_picture", {{"system", "Haven"}}, "Haven has no model of a sun");
    expect("starmap.picture", {{"out", "x.jpg"}}, "whose name ends in .png");
    expect("starmap.picture", {{"out", "x.png"}, {"tilt", 2}}, "from 4 to 90");
    expect("system.move", {{"systems", {"Haven"}}, {"by", {1, 2}}}, "three whole numbers");
    expect("system.move", {{"systems", {"Haven"}}, {"by", {40000, 0, 0}}}, "from -32768 to 32767");
    expect("system.move", {{"systems", json::array()}, {"by", {1, 2, 3}}}, "a list of the systems");
    expect("system.set_distance", {{"system", "Haven"}, {"from", "Gaunt"}}, "either distance or");
    expect("system.set_distance", {{"system", "Haven"}, {"from", "Haven"}, {"distance", 5}},
           "Give two systems");
    run(on, "system.set", {{"system", "Haven"}, {"values", {{"position", {150, 50, 10}}}}});
    run(on, "save");
    expect("system.set_distance", {{"system", "Haven"}, {"from", "Gaunt"}, {"distance", 75}},
           "are at the same place");
}

TEST(StudioStarMap, AMoveTellsTheLegsAndTheFuelAndAPreviewChangesNothing) {
    auto on = opened("move");
    const auto game = studio::read_game(on.pack);
    ASSERT_TRUE(game);
    const auto before = all_of(on.pack);
    const json args{{"systems", {"Haven", "haven"}}, {"by", {30, 0, 0}}, {"preview", true}};
    const json shown = run(on, "system.move", args);
    EXPECT_FALSE(on.pack.unsaved());
    EXPECT_EQ(all_of(on.pack), before);
    EXPECT_EQ(shown["preview"], true);
    // (190 units to Ashgate, now 160: four legs of up to sixty units, now three.)
    EXPECT_TRUE(says(shown, "Haven to Ashgate: 4 legs, now 3."));
    EXPECT_TRUE(says(shown, "The fuel of these journeys changes: Haven to Gaunt "));
    json real = args;
    real.erase("preview");
    json made = run(on, "system.move", real);
    json told = shown;
    told.erase("preview");
    EXPECT_EQ(made["says"], told["says"]);
    EXPECT_EQ(run(on, "system.show", {{"system", "Haven"}})["values"]["position"]["value"],
              (json{90, 120, 20}));
}

TEST(StudioStarMap, APlaceSetAsAValueTellsWhatAMoveTells) {
    auto on = opened("value");
    const json by_value =
        run(on, "data.set",
            {{"file", cluster_file}, {"at", "systems/0/position"}, {"value", {90, 120, 20}}});
    EXPECT_TRUE(says(by_value, "Haven to Ashgate: 4 legs, now 3."));
    EXPECT_TRUE(says(by_value, "The fuel of these journeys changes: Haven to Gaunt "));
    const json one = run(on, "data.set",
                         {{"file", cluster_file}, {"at", "systems/0/position/0"}, {"value", 60}});
    EXPECT_TRUE(says(one, "Haven to Ashgate: 3 legs, now 4."));
}

TEST(StudioStarMap, ATankTooSmallForAJourneyIsWarnedOf) {
    auto on = opened("tank", "games/long_ebb");
    const json small = run(on, "ship.set", {{"values", {{"tank", 30}}}});
    EXPECT_TRUE(says(small, "A full tank holds 30 now. Every journey between two star systems "
                            "takes more, 40 at the least"));
    EXPECT_TRUE(says(small, "A player can fly nowhere then."));
    EXPECT_TRUE(says(small, "in games already begun too"));
    run(on, "undo");
    const json value =
        run(on, "data.set", {{"file", "rules/numbers.json"}, {"at", "tank"}, {"value", 30}});
    EXPECT_TRUE(says(value, "A player can fly nowhere then."));
    run(on, "undo");
    EXPECT_FALSE(says(run(on, "ship.set", {{"values", {{"tank", 400}}}}), "A full tank holds"));
    EXPECT_TRUE(says(run(on, "system.distances"), "A ship with a damaged drive can burn more."));
}

TEST(StudioStarMap, AMoveAmongVeryManySystemsWithShortLegsIsQuick) {
    auto on = opened("many");
    auto cluster = json::parse(slurp(on.pack.dir() / cluster_file));
    const json like = cluster["systems"][0];
    for (int i = static_cast<int>(cluster["systems"].size()); i < 256; ++i) {
        json one = like;
        one["name"] = "Far " + std::to_string(i);
        one["position"] = {i * 100, (i * 7919) % 20000, 0};
        cluster["systems"].push_back(one);
    }
    std::ofstream(on.pack.dir() / cluster_file, std::ios::binary) << cluster.dump(1);
    const auto game = studio::read_game(on.pack);
    ASSERT_TRUE(game) << game.error().message;
    for (const int distance : {0, 1, 59, 60, 61, 190, 30000}) {
        int legs = 0, sum = 0;
        for (const auto& [length, count] : game->leg_lengths(1, distance))
            legs += count, sum += length * count;
        EXPECT_EQ(static_cast<std::size_t>(legs), game->legs(1, distance).size()) << distance;
        EXPECT_EQ(sum, distance);
    }
}

TEST(StudioStarMap, EveryPairIsToldWithItsDistanceLegsAndFuel) {
    auto on = opened("distances");
    const json all = run(on, "system.distances");
    EXPECT_EQ(all["journeys"].size(), 6u);
    EXPECT_EQ(all["journeys"][0]["from"], "Haven");
    EXPECT_EQ(all["journeys"][0]["to"], "Gaunt");
    EXPECT_EQ(all["journeys"][0]["distance"], 114);
    EXPECT_EQ(all["journeys"][0]["legs"], 2);
    EXPECT_GT(all["journeys"][0]["fuel"], 0);
    EXPECT_TRUE(all["journeys"][0]["days"].is_null());
    EXPECT_TRUE(says(all, "The days are not known"));
    const json one = run(on, "system.distances", {{"system", "Ashgate"}});
    ASSERT_EQ(one["journeys"].size(), 3u);
    for (const auto& journey : one["journeys"])
        EXPECT_EQ(journey["from"], "Ashgate");
}

/// A pack whose legs take days and whose fuel is its own rules' has both told.
TEST(StudioStarMap, DaysAndAGamesOwnFuelAreToldWhereItHasThem) {
    auto on = opened("days", "games/long_ebb");
    const json all = run(on, "system.distances");
    for (const auto& journey : all["journeys"]) {
        EXPECT_EQ(journey["days"], journey["legs"].get<int>() * 2);
        EXPECT_EQ(journey["fuel"], journey["legs"].get<int>() * 40);
    }
    const json moved =
        run(on, "system.set_distance", {{"system", "Margin"}, {"from", "Harbour"}, {"legs", 3}});
    EXPECT_TRUE(says(moved, "3 legs from Harbour."));
    EXPECT_TRUE(says(moved, "The days of these journeys change: "));
    const json one = run(on, "system.distances", {{"system", "Harbour"}});
    for (const auto& journey : one["journeys"])
        if (journey["to"] == "Margin") {
            EXPECT_EQ(journey["legs"], 3);
        }
}

TEST(StudioStarMap, AnUnknownNameIsRefusedWithNullToo) {
    auto on = opened("unknown");
    const auto said = refused(on, "starmap.set", {{"values", {{"dots", {{"sise", nullptr}}}}}});
    EXPECT_TRUE(has(said, "The star map has no value named sise in dots. It has ")) << said;
    EXPECT_TRUE(has(said, "size")) << said;
}

TEST(StudioStarMap, APictureOfASunIsCalledByLettersAFileMayHave) {
    EXPECT_EQ(studio::sun_picture_name("new haven"), "new_haven");
    EXPECT_EQ(studio::sun_picture_name("harbour"), "harbour");
}

TEST(StudioStarMap, ADistanceIsReachedAlongTheLine) {
    const std::array<int, 3> from{60, 120, 20}, at{150, 50, 10};
    const auto any = [](int) { return true; };
    for (const int wanted : {1, 7, 50, 75, 113, 200, 1000}) {
        const auto to = studio::moved_to_distance(at, from, wanted, any);
        ASSERT_TRUE(to) << wanted;
        const double dx = (*to)[0] - from[0], dy = (*to)[1] - from[1], dz = (*to)[2] - from[2];
        const double far = std::sqrt(dx * dx + dy * dy + dz * dz);
        EXPECT_EQ(static_cast<int>(far), wanted);
        // (No more than a step of the whole numbers beside the line.)
        const double along = (dx * 90 + dy * -70 + dz * -10) / std::sqrt(13100.0);
        EXPECT_LT(std::sqrt(std::max(far * far - along * along, 0.0)), 1.8);
        EXPECT_GT(along, 0);
    }
    EXPECT_EQ(studio::moved_to_distance(at, from, 114, any), at) << "it is there already";
    EXPECT_FALSE(studio::moved_to_distance(from, from, 5, any));
    EXPECT_FALSE(studio::moved_to_distance({32000, 0, 0}, {0, 0, 0}, 32767 * 2, any));
}

TEST(StudioStarMap, AutomaticColoursAreWrittenAndThoseSetByHandAreLeft) {
    auto on = opened("keep");
    const json before = system_in(run(on, "starmap.show"), "Skerry");
    const json kept = run(on, "starmap.keep_colours", {{"by", "holder"}});
    EXPECT_TRUE(says(kept, "left as it is: Haven, Gaunt."));
    EXPECT_TRUE(says(kept, "drawn as a picture, so they were given no colour: Ashgate."));
    const json skerry = system_in(run(on, "starmap.show"), "Skerry");
    EXPECT_EQ(skerry["colour"]["set_by"], "hand");
    EXPECT_EQ(skerry["colour"]["value"], before["automatic_colour"]);
}

TEST(StudioStarMap, APackWithNoFileOfItGetsOne) {
    auto on = opened("made");
    fs::remove(on.pack.dir() / look_file);
    EXPECT_EQ(run(on, "starmap.show")["there"], false);
    EXPECT_TRUE(says(run(on, "starmap.show"), "The pack has no content/star_map.json"));
    const json made = run(on, "starmap.set", {{"values", {{"dots", {{"shape", "ring"}}}}}});
    EXPECT_TRUE(says(made, "The studio makes the new file content/star_map.json."));
    run(on, "save");
    EXPECT_EQ(json::parse(slurp(on.pack.dir() / look_file)), (json{{"dots", {{"shape", "ring"}}}}));
    run(on, "undo");
    EXPECT_FALSE(fs::exists(on.pack.dir() / look_file));
}

/// The bytes of a picture, not text: what the studio stages and undoes for a sun.
TEST(StudioStarMap, ThePictureOfASunIsMadeShownAndUndone) {
    auto on = opened("sun", "games/long_ebb");
    const std::string first("\x89PNG\r\n\x1a\n\0\xff first", 17), second = first + "\xfe";
    std::string asked, gives = first;
    on.draw_sun = [&](const studio::project&,
                      const std::string& model) -> starspeed::core::result<std::string> {
        asked = model;
        return gives;
    };
    const auto before = all_of(on.pack);
    const json made = run(on, "starmap.make_picture", {{"system", "Harbour"}});
    EXPECT_EQ(asked, "bodies:harbour_sun");
    EXPECT_TRUE(says(made, "has no entry for pictures/suns/harbour.png yet"));
    run(on, "save");
    EXPECT_EQ(slurp(on.pack.dir() / "pictures/suns/harbour.png"), first);
    const json harbour = system_in(run(on, "starmap.show"), "Harbour");
    EXPECT_EQ(harbour["picture"]["value"], "suns/harbour");
    EXPECT_EQ(harbour["shape"]["value"], "picture");

    gives = second;
    EXPECT_TRUE(has(refused(on, "starmap.make_picture", {{"system", "Harbour"}}), "replace=true"));
    run(on, "starmap.make_picture", {{"system", "Harbour"}, {"replace", true}});
    run(on, "save");
    EXPECT_EQ(slurp(on.pack.dir() / "pictures/suns/harbour.png"), second);
    run(on, "undo");
    EXPECT_EQ(slurp(on.pack.dir() / "pictures/suns/harbour.png"), first);
    run(on, "undo");
    EXPECT_EQ(all_of(on.pack), before);

    gives = "no picture";
    EXPECT_TRUE(has(refused(on, "starmap.make_picture", {{"system", "Harbour"}}),
                    "it is not a PNG picture"));
}

TEST(StudioStarMap, AgentsHaveTheCommandsAsTools) {
    auto on = opened("agent");
    const auto listed =
        studio::agent_reply(on, R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
    ASSERT_TRUE(listed);
    for (const char* tool :
         {"starmap_show", "starmap_set", "starmap_set_system", "starmap_set_line",
          "starmap_remove_line", "starmap_keep_colours", "starmap_make_picture", "starmap_picture",
          "system_move", "system_distances", "system_set_distance"})
        EXPECT_TRUE(has(*listed, "\"" + std::string(tool) + "\"")) << tool;
    const auto moved = studio::agent_reply(
        on, R"({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"system_move",)"
            R"("arguments":{"systems":["Haven"],"by":[30,0,0]}}})");
    ASSERT_TRUE(moved);
    EXPECT_TRUE(has(*moved, "Haven to Ashgate: 4 legs, now 3."));
    EXPECT_TRUE(has(slurp(on.pack.dir() / cluster_file), "[90, 120, 20]"));
}
