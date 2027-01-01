// starspeed-studio's list of everything a pack has: what is on it, what names what, the stars kept
// outside the pack, and what is let go on a timeline.
#include "studio/core/commands.h"
#include "studio/core/looks.h"
#include "studio/core/project.h"
#include "studio/core/resources.h"
#include "studio/core/sprite_make.h"
#include "studio/core/timeline_script.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

std::string slurp(const fs::path& path) {
    return starspeed::test_files::read_whole(path);
}

studio::studio_session opened(const std::string& name,
                              const std::string& pack = "packs/examples/small-flight") {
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
    EXPECT_TRUE(done) << command << ": " << done.error().message;
    return done ? *done : json();
}

void refused(studio::studio_session& on, const std::string& command, const json& args,
             const std::string& words) {
    const bool held = on.pack.unsaved();
    const auto done = studio::run_command(on, command, args);
    ASSERT_FALSE(done) << command << " was not refused: " << args.dump();
    EXPECT_NE(done.error().message.find(words), std::string::npos) << done.error().message;
    EXPECT_EQ(done.error().message.back(), '.');
    EXPECT_EQ(on.pack.unsaved(), held);
}

std::set<std::string> names(const json& answer) {
    std::set<std::string> out;
    for (const auto& one : answer["resources"])
        out.insert(one["name"].get<std::string>());
    return out;
}

bool has(const json& list, const std::string& one) {
    return std::ranges::find(list, json(one)) != list.end();
}

/// A recording of another pack's.
constexpr const char* door = "audio/bay_doors.wav";

/// The pack with a timeline scene `fly_by`, made and saved, with the ships of `ashgate_hail`, and a
/// sound.
studio::studio_session flying(const std::string& name) {
    auto on = opened(name);
    const auto dir = on.pack.dir();
    fs::create_directories(dir / "audio");
    fs::copy_file(fs::path(STARSPEED_SOURCE_DIR) / "games/long_ebb" / door, dir / door);
    std::ofstream(dir / "cues.json")
        << json{{"cues", {{"effect.door", {{"sources", {{{"recording", door}}}}}}}}}.dump();
    run(on, "timeline.new", {{"scene", "fly_by"}, {"from", "ashgate_hail"}});
    run(on, "save");
    return on;
}

json clip_of(studio::studio_session& on, std::int64_t id) {
    const json timeline = run(on, "timeline.show", {{"scene", "fly_by"}})["timeline"];
    for (const auto& clip : timeline["clips"])
        if (clip["id"] == id)
            return clip;
    ADD_FAILURE() << "no clip " << id;
    return json::object();
}

} // namespace

TEST(StudioResources, EveryKindOfThingAPackHasIsListed) {
    auto on = opened("resources_long_ebb", "games/long_ebb");
    const json all = run(on, "resource.list");
    EXPECT_FALSE(all.contains("says")) << all["says"];
    std::set<std::string> kinds;
    for (const auto& one : all["resources"])
        kinds.insert(one["kind"].get<std::string>());
    for (const auto kind : studio::resource_kinds)
        EXPECT_TRUE(kinds.contains(std::string(kind))) << kind;
    const auto known = names(all);
    EXPECT_EQ(known.size(), all["resources"].size()) << "two resources have one name";
    for (const char* one : {"scene:first_sight", "model:ships:tug", "room:bridge", "system:Harbour",
                            "conversation:warden", "music:music.title", "sprite:automaton_porter",
                            "encounter:last_copies", "script:scripts/main.lua"})
        EXPECT_TRUE(known.contains(one)) << one;
}

TEST(StudioResources, TheListIsNarrowedByKindAndByName) {
    auto on = opened("resources_narrow");
    const auto scenes = names(run(on, "resource.list", {{"kind", "scene"}}));
    EXPECT_TRUE(scenes.contains("scene:ashgate_hail"));
    EXPECT_TRUE(std::ranges::all_of(scenes, [](auto& n) { return n.starts_with("scene:"); }));
    EXPECT_TRUE(
        names(run(on, "resource.list", {{"find", "ASHGATE"}})).contains("scene:ashgate_hail"));
    EXPECT_TRUE(names(run(on, "resource.list", {{"find", "no such thing"}})).empty());
    refused(on, "resource.list", {{"kind", "cloud"}}, "The kinds are scene, model");
    refused(on, "resource.show", {{"name", "nothing_here"}}, "resource.list lists them");
}

TEST(StudioResources, AResourceTellsWhatNamesIt) {
    auto on = opened("resources_uses", "games/long_ebb");
    const auto used_by = [&](const std::string& name) {
        return run(on, "resource.show", {{"name", name}})["used_by"];
    };
    EXPECT_TRUE(has(used_by("model:ships:tug"), "scene:first_sight"));
    EXPECT_TRUE(has(used_by("room:bridge"), "script:scripts/bridge.lua"));
    EXPECT_TRUE(has(used_by("sprite:automaton_porter"), "room:ark_lock"));
    EXPECT_TRUE(has(used_by("system:Margin"), "encounter:last_copies"));
    const auto in_scene = names(run(on, "resource.list", {{"used_by", "scene:first_sight"}}));
    EXPECT_TRUE(in_scene.contains("model:ships:tug"));
    EXPECT_FALSE(in_scene.contains("scene:first_sight"));
}

TEST(StudioResources, APackWithABrokenFileIsStillListed) {
    auto on = opened("resources_broken");
    std::ofstream(on.pack.dir() / "cues.json", std::ios::trunc) << "{ not json";
    const json all = run(on, "resource.list");
    EXPECT_TRUE(names(all).contains("scene:ashgate_hail"));
    ASSERT_TRUE(all.contains("says"));
    EXPECT_NE(all["says"].dump().find("cues.json"), std::string::npos);
}

TEST(StudioResources, AStarIsKeptOutsideThePack) {
    auto on = opened("resources_star");
    run(on, "resource.star", {{"name", "scene:ashgate_hail"}});
    EXPECT_FALSE(on.pack.unsaved());
    EXPECT_FALSE(fs::exists(on.pack.dir() / "resources.json"));
    auto again = studio::project::open(on.pack.dir(), on.pack.dir().parent_path() / "state");
    ASSERT_TRUE(again);
    studio::studio_session later{std::move(*again), STARSPEED_LAUNCHER, "test"};
    EXPECT_EQ(names(run(later, "resource.list", {{"starred", true}})),
              std::set<std::string>{"scene:ashgate_hail"});
    run(later, "resource.star", {{"name", "ashgate_hail"}, {"on", false}});
    EXPECT_TRUE(names(run(later, "resource.list", {{"starred", true}})).empty());
}

TEST(StudioResources, LookingAtOneKeepsAStarGivenMeanwhile) {
    auto on = opened("resources_two_windows");
    ASSERT_TRUE(studio::looked_at(on.pack, "scene:ashgate_hail"));
    auto other = studio::project::open(on.pack.dir(), on.pack.dir().parent_path() / "state");
    ASSERT_TRUE(other);
    studio::studio_session agent{std::move(*other), STARSPEED_LAUNCHER, "agent"};
    run(agent, "resource.star", {{"name", "scene:ashgate_hail"}});
    const auto marks = studio::looked_at(on.pack, "model:ships:courier");
    ASSERT_TRUE(marks);
    EXPECT_EQ(marks->starred, std::vector<std::string>{"scene:ashgate_hail"});
    EXPECT_EQ(marks->recent,
              (std::vector<std::string>{"model:ships:courier", "scene:ashgate_hail"}));
    const auto again = studio::read_marks(on.pack);
    ASSERT_TRUE(again);
    EXPECT_EQ(again->starred, marks->starred);
    for (const auto& file : fs::directory_iterator(on.pack.state_dir()))
        EXPECT_NE(file.path().extension(), ".new") << file.path();
}

TEST(StudioResources, AFileNameThatIsNoTextIsListedAndNotMarked) {
#ifdef _WIN32
    GTEST_SKIP() << "A file name here is always text: a stray byte is read as a letter of it.";
#endif
    auto on = opened("resources_not_utf8");
    std::error_code error;
    fs::copy_file(on.pack.dir() / "pictures" / "title.png",
                  on.pack.dir() / "pictures" / "caf\xe9.png", error);
    if (error)
        GTEST_SKIP() << "This system takes no such file name: " << error.message();
    const std::string id = "picture:pictures/caf\xe9.png";
    EXPECT_TRUE(names(run(on, "resource.list")).contains(id));
    refused(on, "resource.star", {{"name", id}}, "not UTF-8 text");
    const auto marks = studio::looked_at(on.pack, id);
    ASSERT_TRUE(marks);
    EXPECT_TRUE(marks->recent.empty());
}

TEST(StudioDrop, ASoundIsPutAtTheTimeAndUndoneToTheByte) {
    auto on = flying("drop_sound");
    const auto script = on.pack.dir() / "scripts/studio/fly_by.lua";
    const std::string before = slurp(script);
    const auto sounds = run(on, "sound.list")["sounds"];
    ASSERT_FALSE(sounds.empty());
    const std::string cue = sounds[0];
    const json first = run(on, "timeline.drop",
                           {{"scene", "fly_by"}, {"name", "sound:" + cue}, {"at", 4}, {"row", 2}});
    const json clip = clip_of(on, first["id"]);
    EXPECT_EQ(clip["kind"], "sound");
    EXPECT_EQ(clip["cue"], cue);
    EXPECT_EQ(clip["at"], 4);
    EXPECT_EQ(clip["row"], 2);
    // (On a busy row it goes to the first that is free.)
    const json second = run(on, "timeline.drop",
                            {{"scene", "fly_by"}, {"name", "sound:" + cue}, {"at", 4}, {"row", 2}});
    EXPECT_EQ(clip_of(on, second["id"])["row"], 1);
    run(on, "undo");
    run(on, "undo");
    EXPECT_EQ(slurp(script), before);
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioDrop, ATuneEndsTheOneThatPlaysThenInTheSameStep) {
    auto on = flying("drop_tunes");
    std::ofstream(on.pack.dir() / "cues.json") << R"({"cues": {
        "music.one": {"class": "music", "sources": [{"recording": "audio/bay_doors.wav"}]},
        "music.two": {"class": "music", "sources": [{"recording": "audio/bay_doors.wav"}]}}})";
    const auto drop = [&](const char* name, int at) {
        return run(on, "timeline.drop", {{"scene", "fly_by"}, {"name", name}, {"at", at}});
    };
    const auto first = drop("music:music.one", 0)["id"].get<std::int64_t>();
    const json whole = clip_of(on, first);
    run(on, "clip.set",
        {{"scene", "fly_by"}, {"id", first}, {"values", {{"fade_in", 1}, {"fade_out", 6}}}});
    const json done = drop("music:music.two", 4);
    ASSERT_TRUE(done.contains("says")) << done;
    EXPECT_EQ(done["shortened"], json::array({first}));
    EXPECT_EQ(done["says"][0], "The tune music.one (clip " + std::to_string(first) +
                                   ") now ends at beat 4, where music.two begins, and its fades "
                                   "are shorter.");
    EXPECT_EQ(clip_of(on, first)["beats"], 4);
    EXPECT_EQ(clip_of(on, first)["fade_out"], 3);
    EXPECT_EQ(clip_of(on, done["id"])["beats"], whole["beats"].get<double>() - 4);
    run(on, "undo");
    EXPECT_EQ(clip_of(on, first)["beats"], whole["beats"]);
    EXPECT_EQ(clip_of(on, first)["fade_out"], 6);
    // (What is said of a ledger that lists the script is said beside it.)
    std::ofstream(on.pack.dir() / "ASSETS.toml")
        << "[[file]]\npath = \"scripts/studio/fly_by.lua\"\nsha256 = \"" << std::string(64, '0')
        << "\"\n";
    const auto both = drop("music:music.two", 4)["says"].dump();
    EXPECT_NE(both.find("now ends at beat 4"), std::string::npos) << both;
    EXPECT_NE(both.find("ASSETS.toml"), std::string::npos) << both;
}

TEST(StudioDrop, AMovementNeedsABodyAndFitsBeforeTheNext) {
    auto on = flying("drop_move");
    refused(on, "timeline.drop",
            {{"scene", "fly_by"}, {"name", "movement:starspeed.fly_to"}, {"at", 0}}, "body=");
    const json later = run(on, "timeline.drop",
                           {{"scene", "fly_by"},
                            {"name", "movement:starspeed.fly_to"},
                            {"at", 2},
                            {"body", "courier"}});
    EXPECT_EQ(clip_of(on, later["id"])["beats"], 4);
    const json early = run(on, "timeline.drop",
                           {{"scene", "fly_by"},
                            {"name", "movement:starspeed.fly_to"},
                            {"at", 0},
                            {"body", "courier"}});
    EXPECT_EQ(clip_of(on, early["id"])["beats"], 2);
}

TEST(StudioDrop, AModelBecomesABodyFirstSeenThenInOneStep) {
    auto on = flying("drop_model");
    const auto set = on.pack.dir() / "scenes/3d/fly_by.json";
    const std::string before = slurp(set);
    const auto models = run(on, "resource.list", {{"kind", "model"}})["resources"];
    ASSERT_FALSE(models.empty());
    const std::string model = models[0]["name"];
    const json done = run(on, "timeline.drop", {{"scene", "fly_by"}, {"name", model}, {"at", 6}});
    const std::string body = done["body"];
    const json made =
        run(on, "set.get", {{"file", "scenes/3d/fly_by.json"}, {"at", "bodies/" + body}});
    EXPECT_NE(made.dump().find("\"shown\":false"), std::string::npos) << made;
    const json clip = clip_of(on, done["id"]);
    EXPECT_EQ(clip["body"], body);
    EXPECT_EQ(clip["at"], 6);
    EXPECT_EQ(clip["values"]["shown"], true);
    // (At the start it is simply there.)
    const json start = run(on, "timeline.drop", {{"scene", "fly_by"}, {"name", model}, {"at", 0}});
    EXPECT_NE(start["body"], body);
    EXPECT_FALSE(start.contains("id"));
    run(on, "save");
    EXPECT_TRUE(run(on, "check")["problems"].empty());
    run(on, "undo");
    run(on, "undo");
    run(on, "save");
    EXPECT_EQ(slurp(set), before);
}

TEST(StudioDrop, WhatATimelineCannotPlayIsRefusedInWords) {
    auto on = flying("drop_refused");
    refused(on, "timeline.drop", {{"scene", "fly_by"}, {"name", "scene:ashgate_hail"}, {"at", 0}},
            "cannot play a scene");
    const std::string cue = run(on, "sound.list")["sounds"][0];
    refused(on, "timeline.drop", {{"scene", "fly_by"}, {"name", "sound:" + cue}, {"at", 900}},
            "Give an earlier time");
    refused(on, "timeline.drop", {{"scene", "ashgate_hail"}, {"name", "sound:" + cue}, {"at", 0}},
            "no timeline");
}

TEST(StudioResources, AFaceTellsItsShapesAndItsExpressionsAreWritten) {
    auto on = opened("resources_face", "packs/examples/small-outpost");
    const json name{{"name", "model:ships:officer"}};
    json shown = run(on, "resource.show", name);
    EXPECT_NE(shown["shapes"].dump().find("\"smile\""), std::string::npos) << shown.dump(1);
    EXPECT_TRUE(shown["expressions"].contains("happy")) << shown.dump(1);
    EXPECT_EQ(shown["mouth"]["open"], "mouth_open") << shown.dump(1);
    // (Where a preview of it looks: in front of the middle of the head, 24 units a metre.)
    const auto face = studio::face_of_model(on.pack, "ships:officer");
    ASSERT_TRUE(face);
    EXPECT_NEAR(face->middle[0], 0, 1);
    EXPECT_GT(face->middle[1], 0) << "the nose is ahead";
    EXPECT_NEAR(face->middle[2], 35, 5);
    EXPECT_LT(face->radius, 6);
    EXPECT_FALSE(studio::face_of_model(on.pack, "ships:crate"));
    const auto with = [&](json more) {
        more.update(name);
        return more;
    };
    run(on, "resource.expression", with({{"expression", "sly"}, {"shapes", {{"smile", 40}}}}));
    run(on, "resource.expression", with({{"expression", "happy"}, {"shapes", nullptr}}));
    run(on, "resource.mouth", with({{"mouth", {{"open", "grin"}}}}));
    shown = run(on, "resource.show", name);
    EXPECT_EQ(shown["expressions"]["sly"]["smile"], 40) << shown.dump(1);
    EXPECT_FALSE(shown["expressions"].contains("happy")) << shown.dump(1);
    EXPECT_EQ(shown["mouth"], json({{"open", "grin"}})) << shown.dump(1);
    const auto says = [&](const std::string& command, json args, const std::string& words) {
        refused(on, command, with(std::move(args)), words);
    };
    says("resource.expression", {{"expression", "sly"}, {"shapes", {{"smirk", 4}}}},
         "no shape 'smirk'");
    says("resource.expression", {{"expression", "sad"}, {"shapes", nullptr}},
         "no expression 'sad'");
    says("resource.mouth", {{"mouth", {{"jaw", "chin"}}}}, "no part 'chin'");
    says("resource.mouth", {{"mouth", {{"mouth", "grin"}}}}, "'mouth' must be an object");
}

TEST(StudioResources, AModelTellsItsClipsAndParts) {
    auto on = opened("resources_moving", "packs/examples/small-outpost");
    const json shown = run(on, "resource.show", {{"name", "model:ships:astronaut"}});
    std::set<std::string> clips, parts;
    for (const auto& clip : shown["clips"])
        clips.insert(clip["clip"].get<std::string>());
    for (const auto& part : shown["parts"])
        parts.insert(part.get<std::string>());
    EXPECT_TRUE(clips.contains("Walk") && clips.contains("Wave")) << shown.dump(1);
    // (Shared with the others of the crew, and its steps are marked.)
    for (const auto& clip : shown["clips"])
        if (clip["clip"] == "Walk") {
            EXPECT_EQ(clip.value("from", ""), "models/crew_moves.glb") << clip.dump();
            EXPECT_EQ(clip["marks"][0]["name"], "step") << clip.dump();
        }
    EXPECT_FALSE(shown.contains("says")) << shown.dump(1);
    EXPECT_TRUE(parts.contains("head") && parts.contains("arm_r")) << shown.dump(1);
}

TEST(StudioSprites, ASpriteOfAModelIsOneStepAndIsListedAndSaved) {
    auto on = opened("sprites_made", "packs/examples/small-outpost");
    const auto dir = on.pack.dir();
    json asked{{"name", "model:ships:repair_bot"},
               {"sprite", "mender"},
               {"clips", {{{"clip", "Walk"}, {"tag", "go"}}}},
               {"ways", {"s", "e"}},
               {"height", 40}};
    const auto made = run(on, "sprite.make", asked);
    EXPECT_EQ(made["sprite"], "mender");
    EXPECT_EQ(made["changed"].size(), 3u) << made.dump(1);
    EXPECT_TRUE(names(run(on, "resource.list", {{"kind", "sprite"}})).contains("sprite:mender"));
    EXPECT_FALSE(fs::exists(dir / "sprites/mender.png"));
    run(on, "undo");
    EXPECT_FALSE(on.pack.unsaved());

    run(on, "sprite.make", asked);
    run(on, "save");
    EXPECT_NE(slurp(dir / "ASSETS.toml").find("\"sprites/mender.png\""), std::string::npos);
    EXPECT_EQ(slurp(dir / "sprites/mender.png").substr(1, 3), "PNG");
    // (Drawn again, its entries are changed and not added once more.)
    asked["height"] = 50;
    run(on, "sprite.make", asked);
    run(on, "save");
    EXPECT_EQ(slurp(dir / "ASSETS.toml").find("--height 40"), std::string::npos);
    const json check = run(on, "check");
    for (const auto& problem : check["problems"]) // (that no room shows it yet)
        EXPECT_TRUE(problem.get<std::string>().starts_with("warning: sprites/mender.json"));
}

TEST(StudioSprites, TheMarksOfASharedClipAreEventsUnlessTheyAreLeftOut) {
    auto on = opened("sprites_marked", "packs/examples/small-outpost");
    json asked{{"name", "model:ships:astronaut"},
               {"sprite", "walker"},
               {"clips", {{{"clip", "Walk"}, {"tag", "walk"}}}},
               {"height", 40}};
    const auto events = [&](const char* sprite) {
        run(on, "sprite.make", asked);
        const auto text = on.pack.read(std::string("sprites/") + sprite + ".json");
        EXPECT_TRUE(text && *text);
        return json::parse(**text).value("events", json::object());
    };
    EXPECT_EQ(events("walker")["walk"].size(), 2u);
    asked["sprite"] = "quiet";
    asked["marks"] = false;
    EXPECT_TRUE(events("quiet").empty());
}

TEST(StudioSprites, WhatCannotBeMadeIsRefusedAndNothingHeld) {
    auto on = opened("sprites_refused", "packs/examples/small-outpost");
    std::ofstream(on.pack.dir() / "sprites/mine.json") << "{}";
    const json clips{"Walk"};
    refused(on, "sprite.make",
            {{"name", "model:ships:astronaut"}, {"sprite", "mine"}, {"clips", clips}},
            "replace=true");
    refused(on, "sprite.make", {{"name", "picture:pictures/title.png"}, {"clips", clips}}, "model");
    refused(on, "sprite.make", {{"name", "model:ships:astronaut"}, {"clips", {3}}}, "not a clip");
    refused(on, "sprite.make",
            {{"name", "model:ships:astronaut"}, {"clips", clips}, {"ways", {"up"}}}, "'up'");
    refused(on, "sprite.make",
            {{"name", "model:ships:astronaut"}, {"clips", clips}, {"fps", "fast"}},
            "must be a number");
    refused(on, "sprite.make",
            {{"name", "model:ships:astronaut"}, {"clips", clips}, {"sprite", "../x"}}, "'../x'");
}

TEST(StudioSprites, OnlyTheEntriesOfSpritesDrawnFromModelsMayChangeInALedger) {
    const std::string sprite = "[[file]]\npath = \"sprites/a.png\"\n"
                               "generator = \"starspeed-pack sprite render\"\nsha256 = \"1\"\n"
                               "licence = \"CC0-1.0\"\n",
                      other = "[[file]]\npath = \"models/a.glb\"\ngenerator = \"Jo\"\n"
                              "sha256 = \"2\"\nlicence = \"CC0-1.0\"\n";
    const auto with = [](std::string text, const std::string& from, const std::string& to) {
        return text.replace(text.find(from), from.size(), to);
    };
    const std::string head = "[ledger]\nversion = 1\n\n";
    EXPECT_TRUE(studio::only_sprites_listed(head + other, head + other + "\n" + sprite));
    EXPECT_TRUE(studio::only_sprites_listed(
        head + other + "\n" + sprite, head + other + "\n" + with(sprite, "CC0-1.0", "CC-BY-4.0")));
    EXPECT_FALSE(studio::only_sprites_listed(head + other + "\n" + sprite,
                                             head + with(other, "CC0-1.0", "MIT") + "\n" + sprite));
    EXPECT_FALSE(studio::only_sprites_listed(head + other + "\n" + sprite, head + sprite));
}

TEST(StudioResources, WhatAModelDoesInFlightIsAddedChangedAndTakenAway) {
    auto on = opened("resources_in_flight", "packs/examples/small-flight");
    const json depot = {{"name", "model:bodies:depot"}};
    const auto moves = [&] { return run(on, "resource.show", depot)["moves"]; };
    const json first = moves();
    ASSERT_GE(first.size(), 2u);
    const auto before = on.pack.read("models/bodies.json");

    const json nod = {{"part", "dish"}, {"turn", {0, 10, 0}}, {"on", "fire"}};
    json asked = depot;
    asked["move"] = nod;
    run(on, "model.set_move", asked);
    ASSERT_EQ(moves().size(), first.size() + 1);
    EXPECT_EQ(moves().back(), nod);
    asked["index"] = 0;
    run(on, "model.set_move", asked);
    EXPECT_EQ(moves()[0], nod);
    EXPECT_EQ(moves()[1], first[1]);
    asked["move"] = {{"part", "dosh"}, {"spin", {1, 0, 0}}};
    refused(on, "model.set_move", asked, "no part 'dosh'");
    asked["move"] = {{"part", "dish"}, {"on", "tea"}, {"spin", {1, 0, 0}}};
    refused(on, "model.set_move", asked, "'tea'");
    asked["move"] = nod, asked["index"] = 99;
    refused(on, "model.set_move", asked, "no movement 99");
    run(on, "undo", json::object());
    run(on, "undo", json::object());
    EXPECT_EQ(*on.pack.read("models/bodies.json"), *before);

    // One with none is given the first, and is as it was with the last taken away.
    const json moon = {{"name", "model:bodies:moon"}, {"index", 0}};
    refused(on, "model.remove_move", moon, "no movements");
    for (std::size_t left = first.size(); left > 0; --left)
        run(on, "model.remove_move", {{"name", "model:bodies:depot"}, {"index", left - 1}});
    EXPECT_TRUE(moves().empty());
    EXPECT_EQ(on.pack.read("models/bodies.json")->value().find("\"moves\""), std::string::npos);
    asked.erase("index");
    run(on, "model.set_move", asked);
    EXPECT_EQ(moves(), json::array({nod}));
}
