// starspeed-studio's commands for lighting: the strengths of a pack and of one scene, the lamps
// and the shine of a pack's models, a lamp's clips in a timeline, and pictures with and without
// lighting.
#include "games/wide/scene3d/scene3d_set.h"
#include "studio/core/commands.h"
#include "studio/core/data_edit.h"
#include "studio/core/held_game.h"
#include "studio/core/looks.h"
#include "studio/core/pack_lists.h"
#include "studio/core/project.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

constexpr const char* looks = "content/model_looks.json";
constexpr const char* lighting = "content/lighting.json";
constexpr const char* hail = "scenes/3d/ashgate_hail.json";

std::string slurp(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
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

/// Expects the command refused with `words` in what it says, and nothing held by it.
void refused(studio::studio_session& on, const std::string& command, const json& args,
             const std::string& words) {
    const bool held = on.pack.unsaved();
    const auto done = studio::run_command(on, command, args);
    ASSERT_FALSE(done) << command << " was not refused: " << args.dump();
    EXPECT_NE(done.error().message.find(words), std::string::npos) << done.error().message;
    EXPECT_EQ(on.pack.unsaved(), held);
}

bool says(const json& answer, const std::string& words) {
    return answer.contains("says") && std::ranges::any_of(answer["says"], [&](const json& one) {
               return one.get<std::string>().find(words) != std::string::npos;
           });
}

/// Runs a change of one file, saves it, undoes it and expects every byte of the file back. The
/// answer is the file as it was saved.
std::string there_and_back(studio::studio_session& on, const std::string& command, const json& args,
                           const std::string& file) {
    const fs::path path = on.pack.dir() / file;
    const bool was_there = fs::exists(path);
    const auto before = slurp(path);
    const json answer = run(on, command, args);
    // (The pack's ledger has a checksum of the file, which goes with it.)
    json changed = answer["changed"];
    std::erase_if(changed.get_ref<json::array_t&>(),
                  [](const json& one) { return studio::is_ledger(one.get<std::string>()); });
    EXPECT_EQ(changed, json::array({file})) << answer.dump();
    run(on, "save");
    const auto now = slurp(path);
    EXPECT_NE(now, before);
    run(on, "undo");
    EXPECT_EQ(fs::exists(path), was_there);
    EXPECT_EQ(slurp(path), before);
    return now;
}

/// Writes a file of the pack before the studio looks at it.
void spill(studio::studio_session& on, const std::string& file, const std::string& text) {
    std::ofstream(on.pack.dir() / file, std::ios::binary) << text;
}

} // namespace

TEST(StudioLight, EachChangeSavedAndUndoneGivesEveryByteBack) {
    auto on = opened("starspeed_studio_light_bytes");
    const auto set = there_and_back(
        on, "light.set",
        {{"model", "courier"}, {"id", "deck"}, {"values", {{"reach", 600}, {"halo", nullptr}}}},
        looks);
    EXPECT_NE(set.find("\"reach\": 600"), std::string::npos) << set;
    EXPECT_NE(set.find("\"buoy\": {\"trim\": {\"shine\": 60}}"), std::string::npos)
        << "the rest stays as it was written";
    const auto added = json::parse(there_and_back(
        on, "light.add", {{"model", "ships:courier"}, {"light", {{"at", {0, 90, 10}}}}}, looks));
    // (An entry by the mesh's name serves ships:courier, so no second one hides its lamp.)
    ASSERT_EQ(added["lamps"].size(), 1U);
    ASSERT_EQ(added["lamps"]["courier"]["lights"].size(), 2U);
    EXPECT_EQ(added["lamps"]["courier"]["lights"][1]["id"], "lamp2");
    there_and_back(on, "light.add", {{"model", "buoy"}, {"light", {{"at", {0, 0, 40}}}}}, looks);
    const auto bare = json::parse(
        there_and_back(on, "light.remove", {{"model", "courier"}, {"id", "deck"}}, looks));
    EXPECT_FALSE(bare["lamps"].contains("courier"));
    there_and_back(on, "shine.set", {{"model", "courier"}, {"part", "hull"}, {"shine", 80}}, looks);
    const auto dull = json::parse(there_and_back(
        on, "shine.set", {{"model", "buoy"}, {"part", "trim"}, {"shine", 0}}, looks));
    EXPECT_FALSE(dull["parts"].contains("buoy"));
    there_and_back(on, "lighting.set",
                   {{"values", {{"shade", 140}, {"own_light", {"ships:buoy"}}}}}, lighting);
    there_and_back(on, "lighting.set", {{"scene", "ashgate_hail"}, {"values", {{"lamps", 150}}}},
                   hail);
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioLight, APartMadeDullKeepsItsTexture) {
    auto on = opened("starspeed_studio_light_worn");
    auto text = json::parse(slurp(on.pack.dir() / looks));
    text["parts"]["buoy"]["trim"]["texture"] = "plate";
    text["parts"]["courier"]["hull"]["texture"] = "plate";
    text["parts"]["courier"]["hull"].erase("shine");
    spill(on, looks, text.dump(2));
    const auto dull = json::parse(there_and_back(
        on, "shine.set", {{"model", "buoy"}, {"part", "trim"}, {"shine", 0}}, looks));
    EXPECT_EQ(dull["parts"]["buoy"]["trim"].dump(), "{\"texture\":\"plate\"}");
    // (One that has no shine is dull as it is.)
    const auto before = slurp(on.pack.dir() / looks);
    run(on, "shine.set", {{"model", "courier"}, {"part", "hull"}, {"shine", 0}});
    EXPECT_EQ(slurp(on.pack.dir() / looks), before);
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioLight, APartMadeDullStaysGlass) {
    auto on = opened("starspeed_studio_light_glass");
    auto text = json::parse(slurp(on.pack.dir() / looks));
    text["parts"]["buoy"]["trim"]["glass"] = 14;
    spill(on, looks, text.dump(2));
    const auto dull = json::parse(there_and_back(
        on, "shine.set", {{"model", "buoy"}, {"part", "trim"}, {"shine", 0}}, looks));
    EXPECT_EQ(dull["parts"]["buoy"]["trim"].dump(), "{\"glass\":14}");
}

TEST(StudioLight, TheLightsAndPartsOfAModelAreTold) {
    auto on = opened("starspeed_studio_light_told");
    const json told = run(on, "light.list", {{"model", "ships:courier"}});
    EXPECT_EQ(told["model"], "courier");
    ASSERT_EQ(told["lights"].size(), 1U);
    EXPECT_EQ(told["lights"][0]["facing"].dump(), "[0,-0.3,-1]") << told.dump();
    EXPECT_EQ(told["scenes"], json::array({"ashgate_hail"}));
    const json all = run(on, "light.list");
    EXPECT_EQ(all["with_lights"][0]["lights"], json::array({"deck"}));
    const json parts = run(on, "shine.list", {{"model", "courier"}})["parts"];
    const auto part = [&](const std::string& name) {
        for (const auto& one : parts)
            if (one["part"] == name)
                return one;
        return json();
    };
    EXPECT_EQ(part("hull")["shine"], 50) << parts.dump();
    const json done = run(
        on, "light.add", {{"model", "courier"}, {"light", {{"at", {0, 0, 9}}}}, {"preview", true}});
    EXPECT_TRUE(says(done, "ashgate_hail")) << done.dump();
    EXPECT_FALSE(on.pack.unsaved()) << "only told";
}

TEST(StudioLight, WhatCannotBeIsRefusedInWords) {
    auto on = opened("starspeed_studio_light_refused");
    const json at{{"at", {0, 0, 9}}};
    refused(on, "light.add", {{"model", "tug"}, {"light", at}},
            "The pack has no model named 'tug'");
    refused(on, "light.add", {{"model", "courier"}, {"light", json::object()}}, "needs 'at'");
    refused(on, "light.add", {{"model", "courier"}, {"light", {{"at", {0, 0, 9}}, {"id", "deck"}}}},
            "already has a light named 'deck'");
    refused(on, "light.add", {{"model", "courier"}, {"light", {{"at", {0, 0, 9}}, {"size", 2}}}},
            "nothing named 'size'");
    refused(on, "light.add",
            {{"model", "courier"}, {"light", {{"at", {0, 0, 9}}, {"strength", 900}}}}, "strength");
    refused(on, "light.set", {{"model", "courier"}, {"id", "bow"}, {"values", {{"reach", 9}}}},
            "Its lights are deck.");
    refused(on, "light.set", {{"model", "courier"}, {"id", "deck"}, {"values", {{"id", "bow"}}}},
            "cannot be changed");
    refused(on, "light.set", {{"model", "courier"}, {"id", "deck"}, {"values", {{"at", nullptr}}}},
            "must have 'at'");
    refused(on, "shine.set", {{"model", "courier"}, {"part", "wing"}, {"shine", 4}},
            "The parts that can shine are these:");
    refused(on, "shine.set", {{"model", "courier"}, {"part", "hull"}, {"shine", 101}}, "0 (dull)");
    refused(on, "lighting.set", {{"values", {{"shade", 201}}}}, "from 0 to 200");
    refused(on, "lighting.set", {{"values", {{"gloom", 20}}}}, "no value named 'gloom'");
    refused(on, "lighting.set", {{"scene", "ashgate_hail"}, {"values", {{"own_light", {"x"}}}}},
            "no value named 'own_light'");
    refused(on, "lighting.set",
            {{"scene", "ashgate_hail"}, {"values", {{"sun_from", {0, 0, 0}}}}, {"preview", true}},
            "sun_from");
    refused(on, "lighting.set", {{"values", {{"own_light", {"ships:ark"}}}}},
            "no model named ships:ark");
    refused(on, "lighting.set", {{"scene", "ashgate_hail"}, {"values", {{"flight_shade", 60}}}},
            "flight_shade");
    run(on, "lighting.set", {{"values", {{"flight_shade", 60}}}});
    EXPECT_EQ(run(on, "lighting.show", json::object())["strengths"]["flight_shade"]["value"], 60);
    refused(on, "render", {{"scene", "ashgate_hail"}, {"out", "x.png"}, {"lights", "low"}},
            "off, medium, high and no-card");
}

TEST(StudioLight, TheStrengthsOfASceneGoOverThoseOfThePack) {
    auto on = opened("starspeed_studio_light_scene");
    run(on, "lighting.set", {{"values", {{"shade", 140}, {"sun", 90}}}});
    run(on, "lighting.set",
        {{"scene", "ashgate_hail"}, {"values", {{"shade", 60}, {"sun_from", {1, 0, 0}}}}});
    const json told = run(on, "lighting.show", {{"scene", "ashgate_hail"}});
    EXPECT_EQ(told["strengths"]["shade"],
              (json{{"value", 60}, {"from", "scene"}, {"of_pack", 140}}));
    EXPECT_EQ(told["strengths"]["sun"], (json{{"value", 90}, {"from", "pack"}, {"of_pack", 90}}));
    EXPECT_EQ(told["strengths"]["shine"]["from"], "usual");
    EXPECT_EQ(told["bodies"].size(), 2U) << "both couriers have a lamp";
    const auto set = starspeed::games::scene3d::read_set(on.pack.read(hail).value().value(), hail);
    ASSERT_TRUE(set) << set.error().message;
    ASSERT_TRUE(set->light);
    starspeed::games::supply::pack_lighting of;
    of.sun = 90;
    of.shade = 140;
    set->light->over(of);
    EXPECT_EQ(of.sun, 90);
    EXPECT_EQ(of.shade, 60);
    EXPECT_EQ(of.sun_from, (std::array<int, 3>{1, 0, 0}));
    run(on, "lighting.set",
        {{"scene", "ashgate_hail"}, {"values", {{"shade", nullptr}, {"sun_from", nullptr}}}});
    EXPECT_FALSE(json::parse(on.pack.read(hail).value().value()).contains("light"))
        << "a scene with nothing of its own says nothing";
}

TEST(StudioLight, APackWithoutLightingAsksForItByItsFirstStrength) {
    {
        auto on = opened("starspeed_studio_light_new");
        fs::remove(on.pack.dir() / lighting);
        fs::remove(on.pack.dir() / looks);
        EXPECT_FALSE(run(on, "lighting.show")["asks"].get<bool>());
        const json lit = run(on, "light.add", {{"model", "buoy"}, {"light", {{"at", {0, 0, 40}}}}});
        EXPECT_TRUE(says(lit, "The studio makes the new file content/model_looks.json"));
        EXPECT_TRUE(says(lit, "does not ask for lighting")) << lit.dump();
        run(on, "undo");
        EXPECT_EQ(there_and_back(on, "lighting.set", {{"values", json::object()}}, lighting),
                  "{}\n");
        there_and_back(on, "shine.set", {{"model", "buoy"}, {"part", "trim"}, {"shine", 30}},
                       looks);
        EXPECT_TRUE(
            run(on, "shine.set", {{"model", "buoy"}, {"part", "trim"}, {"shine", 0}})["changed"]
                .empty());
    }
    auto on = opened("starspeed_studio_light_old");
    fs::remove(on.pack.dir() / lighting);
    fs::remove(on.pack.dir() / looks);
    auto manifest = slurp(on.pack.dir() / "game.toml");
    manifest.replace(manifest.find("\nformat = 11"), 12, "\nformat = 7");
    spill(on, "game.toml", manifest);
    refused(on, "lighting.set", {{"values", json::object()}}, "Write format = 8 in game.toml");
}

TEST(StudioLight, ALampsClipsGoFromWhatItWasAndBack) {
    auto on = opened("starspeed_studio_light_clips");
    run(on, "timeline.new", {{"scene", "lamps"}, {"from", "ashgate_hail"}, {"beats", 20}});
    const auto clip = [](const json& more) {
        json out{{"kind", "light"}, {"body", "courier"}, {"light", "deck"}};
        out.update(more);
        return json{{"scene", "lamps"}, {"clip", out}};
    };
    // (Down to 40 for good; then out for two beats, with a fade each way.)
    run(on, "clip.add", clip({{"at", 0}, {"level", 40}}));
    const json out =
        run(on, "clip.add",
            clip({{"at", 4}, {"beats", 2}, {"level", 0}, {"fade_in", 1}, {"fade_out", 0.5}}));
    std::vector<std::string> levels;
    for (auto whole = run(on, "scene.log", {{"scene", "lamps"}, {"args", {{"system", 2}}}});
         const auto& line : whole["lines"])
        if (const auto text = line.get<std::string>();
            text.find("body:light ") != std::string::npos)
            levels.push_back(text);
    ASSERT_EQ(levels.size(), 1U + 36U + 18U); // (35 ticks a beat, 17 from beat 5.5 to 6)
    const auto ends = [&](std::size_t at, const std::string& with) {
        EXPECT_TRUE(levels[at].ends_with("body:light courier deck " + with)) << levels[at];
    };
    ends(0, "40");
    ends(1, "40");
    ends(36, "0");
    ends(37, "0");
    ends(54, "40");

    refused(on, "clip.add", clip({{"at", 5}, {"level", 10}}), "would do two things");
    refused(on, "clip.add", clip({{"at", 9}}), "'level' must be a whole number from 0 to 100");
    refused(on, "clip.add", clip({{"at", 9}, {"level", 5}, {"fade_out", 1}}), "a fade out needs");
    refused(on, "clip.add", clip({{"at", 9}, {"level", 5}, {"beats", 1}, {"fade_in", 2}}),
            "must fit in 'beats'");
    refused(on, "clip.add", clip({{"at", 9}, {"level", 5}, {"light", "bow"}}),
            "Its lights are deck.");
    refused(on, "clip.add", clip({{"at", 9}, {"level", 5}, {"body", "buoy"}}), "light.add");
    // A lamp a scene names stays.
    refused(on, "light.remove", {{"model", "courier"}, {"id", "deck"}}, "scripts/studio/lamps.lua");
    for (const auto& id : {out["id"], json(out["id"].get<int>() - 1)})
        run(on, "clip.remove", {{"scene", "lamps"}, {"id", id}});
    run(on, "light.remove", {{"model", "courier"}, {"id", "deck"}});
    EXPECT_TRUE(run(on, "check")["problems"].empty());
}

TEST(StudioLight, StrengthsTheGameWouldRefuseAreAnError) {
    auto on = opened("starspeed_studio_light_wrong");
    for (const char* text : {R"({"shade": "80"})", R"({"sun": null})", R"({"lamps": 900})", "[]"}) {
        spill(on, lighting, text);
        refused(on, "lighting.show", json::object(), "content/lighting.json");
        refused(on, "lighting.show", {{"scene", "ashgate_hail"}}, "content/lighting.json");
    }
}

TEST(StudioLight, ABodyKeepsTheLightsItsSceneNames) {
    auto on = opened("starspeed_studio_light_body");
    run(on, "timeline.new", {{"scene", "lamps"}, {"from", "ashgate_hail"}, {"beats", 20}});
    run(on, "clip.add",
        {{"scene", "lamps"},
         {"clip",
          {{"at", 0}, {"kind", "light"}, {"body", "courier"}, {"light", "deck"}, {"level", 40}}}});
    const json to_buoy{
        {"scene", "lamps"}, {"id", "courier"}, {"values", {{"model", "ships:buoy"}}}};
    refused(on, "scene.set_body", to_buoy,
            "scripts/studio/lamps.lua has a clip of the light 'deck'");
    run(on, "light.add", {{"model", "buoy"}, {"light", {{"at", {0, 0, 40}}, {"id", "top"}}}});
    refused(on, "scene.set_body", to_buoy, "which that model has not");
    const auto set = json::parse(on.pack.read("scenes/3d/lamps.json").value().value());
    ASSERT_EQ(set["bodies"][0]["id"], "courier") << set["bodies"].dump();
    refused(on, "set.set",
            {{"file", "scenes/3d/lamps.json"}, {"at", "bodies/0/model"}, {"value", "ships:buoy"}},
            "The body 'courier' was not given the model ships:buoy");
    // Moved, or given a model with the light, it is as it was asked for.
    run(on, "scene.set_body",
        {{"scene", "lamps"}, {"id", "courier"}, {"values", {{"at", {0, 10, 0}}}}});
    run(on, "light.add", {{"model", "buoy"}, {"light", {{"at", {0, 0, 40}}, {"id", "deck"}}}});
    run(on, "scene.set_body", to_buoy);
}

TEST(StudioLight, ParticleClipsStandBesideThoseOfLights) {
    auto on = opened("starspeed_studio_light_particles");
    run(on, "timeline.new", {{"scene", "lamps"}, {"from", "ashgate_hail"}, {"beats", 20}});
    const auto add = [&](const json& clip) {
        return run(on, "clip.add", {{"scene", "lamps"}, {"clip", clip}})["id"];
    };
    const json light =
        add({{"at", 0}, {"kind", "light"}, {"body", "courier"}, {"light", "deck"}, {"level", 40}});
    const json valve = add({{"at", 0},
                            {"beats", 2},
                            {"kind", "particles"},
                            {"body", "courier"},
                            {"emitter", "valve"},
                            {"level", 80}});
    const json second{{"at", 1},           {"beats", 2},         {"kind", "particles"},
                      {"body", "courier"}, {"emitter", "valve"}, {"level", 10}};
    refused(on, "clip.add", {{"scene", "lamps"}, {"clip", second}}, "would have two levels");
    const json log = run(on, "scene.log", {{"scene", "lamps"}, {"args", {{"system", 2}}}});
    for (const char* call : {"light courier deck 40", "emit courier valve 80"})
        EXPECT_NE(log["lines"].dump(1).find(call), std::string::npos) << call << log["lines"];
    // A lamp and an emitter a scene names each keep the body's model.
    const json to_buoy{
        {"scene", "lamps"}, {"id", "courier"}, {"values", {{"model", "ships:buoy"}}}};
    refused(on, "scene.set_body", to_buoy, "a clip of the light 'deck'");
    run(on, "clip.remove", {{"scene", "lamps"}, {"id", light}});
    const auto emitters = json::parse(on.pack.read(looks).value().value())["emitters"];
    run(on, "light.remove", {{"model", "courier"}, {"id", "deck"}});
    run(on, "shine.set", {{"model", "courier"}, {"part", "hull"}, {"shine", 80}});
    EXPECT_EQ(json::parse(on.pack.read(looks).value().value())["emitters"], emitters);
    EXPECT_FALSE(emitters.empty());
    refused(on, "scene.set_body", to_buoy, "a clip of the emitter 'valve'");
    run(on, "clip.remove", {{"scene", "lamps"}, {"id", valve}});
    run(on, "scene.set_body", to_buoy);
    EXPECT_TRUE(run(on, "check")["problems"].empty());
}

TEST(StudioLight, ScriptsThatMayMeanAnotherModelsLightAreSaid) {
    auto on = opened("starspeed_studio_light_calls");
    fs::create_directories(on.pack.dir() / "scripts");
    spill(on, "scripts/by_hand.lua", "local function dim(b) b:light( 'deck', 20) end\n");
    // The first light of a model: until now it took any name.
    const json first =
        run(on, "light.add", {{"model", "buoy"}, {"light", {{"at", {0, 0, 40}}, {"id", "top"}}}});
    EXPECT_TRUE(says(first, "other lights than 'top' ('deck'): scripts/by_hand.lua"))
        << first.dump();
    const json second =
        run(on, "light.add", {{"model", "buoy"}, {"light", {{"at", {0, 0, 40}}, {"id", "deck"}}}});
    EXPECT_FALSE(says(second, "by_hand")) << second.dump();
    // Two models have the light now, so the call may be on either.
    const json gone = run(on, "light.remove", {{"model", "courier"}, {"id", "deck"}});
    EXPECT_TRUE(says(gone, "These scripts name a light 'deck': scripts/by_hand.lua"))
        << gone.dump();
    refused(on, "light.remove", {{"model", "buoy"}, {"id", "deck"}}, "scripts/by_hand.lua");
}

TEST(StudioLight, AFileSpelledInOtherLettersIsNotHiddenByASecond) {
    auto on = opened("starspeed_studio_light_spelled");
    fs::rename(on.pack.dir() / looks, on.pack.dir() / "content/Model_Looks.json");
    fs::rename(on.pack.dir() / lighting, on.pack.dir() / "content/Lighting.json");
    const std::string rename_looks =
        "The pack's file content/Model_Looks.json must be named content/model_looks.json";
    const std::string rename_lighting =
        "The pack's file content/Lighting.json must be named content/lighting.json";
    const json light{{"model", "buoy"}, {"light", {{"at", {0, 0, 40}}}}};
    refused(on, "light.add", light, rename_looks);
    refused(on, "light.list", json::object(), rename_looks);
    refused(on, "shine.set", {{"model", "buoy"}, {"part", "trim"}, {"shine", 30}}, rename_looks);
    refused(on, "lighting.show", json::object(), rename_lighting);
    refused(on, "lighting.set", {{"values", {{"shade", 140}}}}, rename_lighting);
    // Any other new file is judged so too.
    const auto held =
        on.pack.stage({"test", "test", {{"Scenes/3d/ashgate_hail.json", std::nullopt, "{}"}}});
    ASSERT_FALSE(held);
    EXPECT_NE(held.error().message.find("scenes/3d/ashgate_hail.json"), std::string::npos);
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioLight, AFileSomethingElseMakesMeanwhileIsNotWrittenOver) {
    auto on = opened("starspeed_studio_light_meanwhile");
    const auto theirs = slurp(on.pack.dir() / looks);
    fs::remove(on.pack.dir() / looks);
    const auto game = studio::read_game(on.pack);
    ASSERT_TRUE(game) << game.error().message;
    studio::data_edit edit(on);
    edit.make(looks, "{\"lamps\": {}}\n");
    ASSERT_TRUE(edit.set(
        looks, "lamps/buoy",
        {{"lights",
          {{{"id", "a"}, {"at", {0, 0, 40}}, {"colour", {255, 236, 200}}, {"reach", 100}}}}}));
    spill(on, looks, theirs);
    const auto done = edit.finish("light.add", json::object(), *game);
    ASSERT_FALSE(done);
    EXPECT_NE(done.error().message.find("it was made by something else while the command ran"),
              std::string::npos)
        << done.error().message;
    EXPECT_FALSE(on.pack.unsaved());
    EXPECT_EQ(slurp(on.pack.dir() / looks), theirs);
}

TEST(StudioLight, APictureSaysWhatDrewItAndHowTheLightingWasMissing) {
    auto on = opened("starspeed_studio_light_picture");
    const auto draw = [&](const char* lights) {
        return run(
            on, "render",
            {{"scene", "ashgate_hail"},
             {"args", {{"system", 2}}},
             {"tick", 20},
             {"size", "720p"},
             {"lights", lights},
             {"out", (on.pack.dir().parent_path() / (std::string(lights) + ".png")).string()}});
    };
    const json bare = draw("no-card"), high = draw("high");
    EXPECT_TRUE(bare["drawn_by"].get<std::string>().starts_with("the processor")) << bare.dump();
    EXPECT_FALSE(bare.contains("says"));
    const auto by = high["drawn_by"].get<std::string>();
    EXPECT_EQ(says(high, "without a graphics card"), !by.starts_with("the graphics card")) << by;
    refused(on, "render", {{"encounter", "x"}, {"out", "x.png"}, {"lights", "high"}},
            "for the pictures of a 3D scene only");
}
