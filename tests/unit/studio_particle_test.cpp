// starspeed-studio's commands for particles: a pack's kinds of them, the emitters on its models and
// in its rooms, their clips in a timeline, and what is refused because a script, a model or a room
// would be left without what it names.
#include "games/wide/room/room_set.h"
#include "studio/core/commands.h"
#include "studio/core/pack_lists.h"
#include "studio/core/particles.h"
#include "studio/core/project.h"
#include "temp_root.h"

#include <algorithm>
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

constexpr const char* looks = "content/model_looks.json";
constexpr const char* kinds = "content/particles.json";
constexpr const char* blows = "rules/fight_effects.json"; // (its bursts are of sparks too)
constexpr const char* berth = "rooms/berth.json";

std::string slurp(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

studio::studio_session opened(const std::string& name) {
    const fs::path work = starspeed::test_files::temp_root() / name;
    fs::remove_all(work);
    fs::create_directories(work);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", work / "pack",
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
json there_and_back(studio::studio_session& on, const std::string& command, const json& args,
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
    return json::parse(now);
}

void spill(studio::studio_session& on, const std::string& file, const std::string& text) {
    fs::create_directories((on.pack.dir() / file).parent_path());
    std::ofstream(on.pack.dir() / file, std::ios::binary) << text;
}

json now_in(studio::studio_session& on, const std::string& file) {
    return json::parse(on.pack.read(file).value().value());
}

} // namespace

TEST(StudioParticles, EachChangeSavedAndUndoneGivesEveryByteBack) {
    auto on = opened("starspeed_studio_particle_bytes");
    fs::remove(on.pack.dir() / blows);
    const auto set = there_and_back(
        on, "particle.set", {{"name", "vapour"}, {"values", {{"rate", 30}, {"strength", nullptr}}}},
        kinds);
    EXPECT_EQ(set["vapour"]["rate"], 30);
    EXPECT_FALSE(set["vapour"].contains("strength"));
    const auto made =
        there_and_back(on, "particle.set", {{"name", "steam"}, {"values", json::object()}}, kinds);
    EXPECT_EQ(made["steam"]["shape"], "puff");
    const auto copy = there_and_back(
        on, "particle.set", {{"name", "glint"}, {"like", "sparks"}, {"values", {{"shape", "dot"}}}},
        kinds);
    EXPECT_EQ(copy["glint"]["burst"], 18);
    EXPECT_FALSE(copy["glint"].contains("length")) << "only a streak has one";
    there_and_back(on, "particle.remove", {{"name", "sparks"}}, kinds);

    // (An entry by the mesh's name serves ships:courier, so no second one hides its emitters.)
    const auto more = there_and_back(
        on, "emitter.add",
        {{"model", "ships:courier"}, {"emitter", {{"at", {0, -90, 0}}, {"effect", "wake"}}}},
        looks);
    ASSERT_EQ(more["emitters"].size(), 2U);
    ASSERT_EQ(more["emitters"]["courier"].size(), 4U);
    EXPECT_EQ(more["emitters"]["courier"][3]["id"], "emitter4");
    EXPECT_EQ(more["emitters"]["courier"][3]["facing"].dump(), "[0,-1,0]") << "away from the hull";
    EXPECT_EQ(more["lamps"], now_in(on, looks)["lamps"]);
    there_and_back(on, "emitter.set",
                   {{"model", "courier"},
                    {"id", "valve"},
                    {"values", {{"from_damage", nullptr}, {"drive", true}}}},
                   looks);
    const auto wide =
        there_and_back(on, "emitter.set",
                       {{"model", "courier"}, {"id", "wake"}, {"values", {{"nozzle", 12}}}}, looks);
    EXPECT_EQ(wide["emitters"]["courier"][0]["nozzle"], 12);
    const auto first = there_and_back(on, "emitter.add",
                                      {{"model", "buoy"}, {"emitter", {{"at", {0, 0, 0}}}}}, looks);
    EXPECT_EQ(first["emitters"]["buoy"][0]["facing"].dump(), "[0,0,1]");
    EXPECT_NE(first["emitters"]["buoy"][0]["effect"], "wisp") << "space has no air";

    const auto in = there_and_back(
        on, "emitter.add",
        {{"room", "berth"},
         {"emitter", {{"at", {300, 200}}, {"area", {{"box", {0, 0, 40, 8}}}}, {"baseline", 210}}}},
        berth);
    ASSERT_EQ(in["emitters"].size(), 3U);
    EXPECT_EQ(in["emitters"][2]["id"], "emitter3");
    there_and_back(on, "emitter.set",
                   {{"room", "berth"}, {"id", "pipe"}, {"values", {{"at", {400, 60}}}}}, berth);
    there_and_back(on, "emitter.remove", {{"room", "berth"}, {"id", "seal"}}, berth);
    run(on, "emitter.remove", {{"room", "berth"}, {"id", "seal"}});
    run(on, "emitter.remove", {{"room", "berth"}, {"id", "pipe"}});
    EXPECT_FALSE(now_in(on, berth).contains("emitters")) << "with the last one the list goes";
}

TEST(StudioParticles, WhatThereIsIsTold) {
    auto on = opened("starspeed_studio_particle_told");
    const json list = run(on, "particle.list")["particles"];
    const auto kind = [&](const std::string& name) {
        for (const auto& one : list)
            if (one["name"] == name)
                return one;
        return json();
    };
    EXPECT_EQ(kind("vapour")["used_by"]["models"], json::array({"courier", "raider"}));
    EXPECT_EQ(kind("drip")["used_by"]["rooms"], json::array({"berth"}));
    EXPECT_FALSE(kind("sparks")["steady"].get<bool>());
    EXPECT_TRUE(kind("wisp")["for_rooms"].get<bool>());
    EXPECT_EQ(run(on, "particle.show", {{"name", "drip"}})["values"]["fall"], 740);
    const json ship = run(on, "emitter.list", {{"model", "ships:courier"}});
    EXPECT_EQ(ship["model"], "courier");
    EXPECT_EQ(ship["emitters"].size(), 3U);
    EXPECT_EQ(ship["scenes"], json::array({"ashgate_hail"}));
    EXPECT_EQ(run(on, "emitter.list", {{"room", "berth"}})["emitters"].size(), 2U);
    const json all = run(on, "emitter.list");
    EXPECT_EQ(all["models"][0]["emitters"], json::array({"wake", "wake_right", "valve"}));
    EXPECT_EQ(all["rooms"][0]["emitters"], json::array({"seal", "pipe"}));
    const json lit = run(on, "lighting.show", {{"scene", "ashgate_hail"}});
    EXPECT_EQ(lit["bodies"][0]["emitters"], json::array({"wake", "wake_right", "valve"}))
        << lit.dump();
    const json done =
        run(on, "emitter.add",
            {{"model", "courier"}, {"emitter", {{"at", {0, 0, 9}}}}, {"preview", true}});
    EXPECT_TRUE(says(done, "ashgate_hail")) << done.dump();
    EXPECT_FALSE(on.pack.unsaved()) << "only told";
}

TEST(StudioParticles, WhatCannotBeIsRefusedInWords) {
    auto on = opened("starspeed_studio_particle_refused");
    const auto add = [](const json& emitter) {
        return json{{"model", "courier"}, {"emitter", emitter}};
    };
    refused(on, "emitter.add", {{"emitter", {{"at", {0, 0, 9}}}}}, "Say whose emitters are meant");
    refused(on, "emitter.list", {{"model", "courier"}, {"room", "berth"}}, "but not both");
    refused(on, "emitter.add", {{"model", "tug"}, {"emitter", {{"at", {0, 0, 9}}}}},
            "The pack has no model named 'tug'");
    refused(on, "emitter.add", {{"room", "attic"}, {"emitter", {{"at", {0, 9}}}}},
            "The pack has no room named 'attic'");
    refused(on, "emitter.add", add(json::object()), "needs 'at'");
    refused(on, "emitter.add", add({{"at", {0, 0, 9}}, {"id", "valve"}}),
            "already has an emitter named 'valve'");
    refused(on, "emitter.add", add({{"at", {0, 0, 9}}, {"effect", "smoke"}}),
            "no kind of particles named 'smoke'");
    refused(on, "emitter.add", add({{"at", {0, 0, 9}}, {"effect", "sparks"}}),
            "leave in a burst only");
    refused(on, "emitter.add", add({{"at", {0, 0, 9}}, {"baseline", 3}}),
            "nothing named 'baseline'");
    refused(on, "emitter.add", {{"room", "berth"}, {"emitter", {{"at", {9, 9}}, {"drive", true}}}},
            "nothing named 'drive'");
    refused(on, "emitter.add", add({{"at", {0, 0}}}), "three numbers");
    refused(on, "emitter.add", {{"room", "berth"}, {"emitter", {{"at", {9, 9, 9}}}}},
            "the game would not read the room");
    refused(on, "emitter.set",
            {{"model", "courier"}, {"id", "valve"}, {"values", {{"drive", true}}}},
            "cannot both be given");
    refused(on, "emitter.set", {{"model", "courier"}, {"id", "bow"}, {"values", json::object()}},
            "Its emitters are wake, wake_right, valve.");
    refused(on, "emitter.set", {{"model", "courier"}, {"id", "valve"}, {"values", {{"id", "bow"}}}},
            "cannot be changed");
    refused(on, "emitter.set",
            {{"model", "courier"}, {"id", "valve"}, {"values", {{"facing", nullptr}}}},
            "must have 'facing'");
    refused(on, "particle.set", {{"name", "wake"}, {"values", {{"weight", 2}}}},
            "nothing named 'weight'");
    refused(on, "particle.set", {{"name", "Big Smoke"}, {"values", json::object()}},
            "cannot be the name of new particles");
    refused(on, "particle.set", {{"name", "wake"}, {"values", {{"life", 9}}}}, "from 0.05 to 8");
    refused(on, "particle.set", {{"name", "wake"}, {"values", {{"rate", nullptr}, {"burst", 9}}}},
            "must keep a 'rate', because the model courier");
    refused(on, "particle.set", {{"name", "wake"}, {"like", "drip"}, {"values", json::object()}},
            "has particles named 'wake' already");
    refused(on, "particle.show", {{"name", "smoke"}}, "It has these: drip, ");
    refused(on, "particle.remove", {{"name", "wisp"}}, "because the room berth");
    refused(on, "particle.remove", {{"name", "pieces"}}, "rules/fight_effects.json");
}

TEST(StudioParticles, ABurstInAScriptKeepsItsKind) {
    auto on = opened("starspeed_studio_particle_burst");
    fs::remove(on.pack.dir() / blows);
    spill(
        on, "scripts/by_hand.lua",
        "-- effect = \"wisp\"\nlocal function hit(s) s.burst{ effect = 'sparks', body = \"tug\" } "
        "end\n");
    refused(on, "particle.remove", {{"name", "sparks"}}, "because scripts/by_hand.lua");
    EXPECT_TRUE(says(run(on, "particle.set",
                         {{"name", "sparks"}, {"values", {{"burst", nullptr}, {"rate", 5}}}}),
                     "scripts/by_hand.lua lets off a burst"));
    const auto users = studio::users_of_particles(on.pack);
    ASSERT_TRUE(users);
    EXPECT_TRUE(users->at("wisp").scripts.empty()) << "a comment lets nothing off";
    // (A file nested deeper than any stack goes is read as far as the game reads it.)
    constexpr std::size_t deep = 100000;
    spill(on, blows,
          R"({"dealt": {"bolt": {"hull": {"particles": ["sparks"]}}}, "taken": 3,
              "destroyed": [{"particles": ["pieces"]}, )" +
              std::string(deep, '[') + std::string(deep, ']') + R"(], "sheet": )" +
              std::string(deep, '[') + std::string(deep, ']') + "}");
    const auto nested = studio::users_of_particles(on.pack);
    ASSERT_TRUE(nested);
    EXPECT_EQ(nested->at("pieces").scripts, std::vector<std::string>{blows});
    EXPECT_EQ(nested->at("sparks").scripts,
              (std::vector<std::string>{blows, "scripts/by_hand.lua"}));
}

TEST(StudioParticles, TheEffectOfAShotIsNoKindOfParticles) {
    auto on = opened("starspeed_studio_particle_shot");
    run(on, "particle.set", {{"name", "blast"}, {"like", "sparks"}, {"values", json::object()}});
    run(on, "save");
    const std::string shot = "local function fire(s) s.shoot{ from = 'a', to = 'b', effect = "
                             "'blast' }\n s.burst{ body = 'a', offset = {0, 0, 1} } end\n";
    spill(on, "scripts/by_hand.lua", shot);
    EXPECT_TRUE(run(on, "resource.show", {{"name", "particle:blast"}})["used_by"].empty());
    run(on, "particle.remove", {{"name", "blast"}});
    run(on, "undo");
    for (const char* call : {"s.burst{ effect = 'blast', body = 'a' }",
                             "s.burst({ offset = {0, 0, 1}, effect = 'blast' })"}) {
        spill(on, "scripts/by_hand.lua", "local function fire(s) " + std::string(call) + " end\n");
        refused(on, "particle.remove", {{"name", "blast"}}, "because scripts/by_hand.lua");
    }
}

TEST(StudioParticles, TheMostTheRateSliderOffersIsTaken) {
    for (int hundredths = 5; hundredths <= 800; ++hundredths) {
        const float life = static_cast<float>(hundredths) / 100;
        const double rate = studio::most_rate(life);
        EXPECT_LE(static_cast<float>(rate) * life, 400.f) << life;
        EXPECT_GT(rate, std::min(200.0, 400.0 / static_cast<double>(life)) - 1.01) << life;
    }
    EXPECT_EQ(studio::most_rate(6), 66.6);
}

TEST(StudioParticles, ACopyHasAPlainName) {
    EXPECT_EQ(studio::plain_particles("wake"), "wake");
    EXPECT_EQ(studio::plain_particles("Engine-Room steam 2"), "engine_room_steam_2");
    EXPECT_EQ(studio::plain_particles("2 \xc3\xa9tincelles"), "tincelles");
    EXPECT_EQ(studio::plain_particles("\xe7\x81\xab"), "particles");
    EXPECT_EQ(studio::plain_particles(std::string(30, 'a')).size(), 24u);
}

TEST(StudioParticles, AGeneratedRoomIsDrawnWithoutThemToo) {
    auto on = opened("starspeed_studio_particle_still");
    const fs::path out = on.pack.dir().parent_path();
    const auto drawn = [&](const char* name, const json& more) {
        json args{{"room", "berth"}, {"out", (out / name).string()}};
        args.update(more);
        run(on, "room.try", args);
        return slurp(out / name);
    };
    auto room = json::parse(slurp(on.pack.dir() / berth));
    room["made_by"] = "tools/rooms.py";
    spill(on, berth, room.dump(2));
    const auto with = drawn("with.png", json::object());
    const auto without = drawn("without.png", {{"particles", false}});
    EXPECT_EQ(slurp(on.pack.dir() / berth), room.dump(2));
    EXPECT_FALSE(on.pack.unsaved());
    EXPECT_NE(with, without);
    room.erase("emitters");
    spill(on, berth, room.dump(2));
    EXPECT_EQ(drawn("none.png", json::object()), without);
}

TEST(StudioParticles, TheFirstOfAPackMakesItsFiles) {
    {
        auto on = opened("starspeed_studio_particle_new");
        fs::remove(on.pack.dir() / kinds);
        fs::remove(on.pack.dir() / blows);
        fs::remove(on.pack.dir() / looks);
        fs::remove_all(on.pack.dir() / "textures"); // (no model is left to wear them)
        auto room = json::parse(slurp(on.pack.dir() / berth));
        room.erase("emitters");
        room["format"] = 1;
        spill(on, berth, room.dump(2));
        refused(on, "emitter.add", {{"model", "buoy"}, {"emitter", {{"at", {0, 0, 40}}}}},
                "Make some first");
        const json made = run(on, "particle.set", {{"name", "steam"}, {"values", json::object()}});
        EXPECT_TRUE(says(made, "The studio makes the new file content/particles.json"));
        run(on, "emitter.add", {{"model", "buoy"}, {"emitter", {{"at", {0, 0, 40}}}}});
        EXPECT_EQ(now_in(on, looks)["emitters"]["buoy"][0]["effect"], "steam");
        run(on, "emitter.add", {{"room", "berth"}, {"emitter", {{"at", {90, 90}}}}});
        EXPECT_EQ(now_in(on, berth)["format"], 5);
        EXPECT_TRUE(run(on, "check")["problems"].empty()) << run(on, "check").dump(1);
    }
    auto on = opened("starspeed_studio_particle_old");
    for (const char* file :
         {"content/lighting.json", "textures/textures.json", kinds, looks, blows})
        fs::remove(on.pack.dir() / file);
    auto manifest = slurp(on.pack.dir() / "game.toml");
    manifest.replace(manifest.find("\nformat = 10"), 12, "\nformat = 7");
    spill(on, "game.toml", manifest);
    refused(on, "particle.set", {{"name", "steam"}, {"values", json::object()}},
            "Write format = 8 in game.toml");
    refused(on, "emitter.remove", {{"room", "berth"}, {"id", "seal"}},
            "Write format = 8 in game.toml");
}

TEST(StudioParticles, ARoomMadeByAToolIsLeftAsItIs) {
    auto on = opened("starspeed_studio_particle_generated");
    auto room = json::parse(slurp(on.pack.dir() / berth));
    room["made_by"] = "tools/rooms.py";
    spill(on, berth, room.dump(2));
    refused(on, "emitter.add", {{"room", "berth"}, {"emitter", {{"at", {90, 90}}}}},
            "because it is made by tools/rooms.py");
    EXPECT_TRUE(run(on, "emitter.list", {{"room", "berth"}}).contains("why_not"));
}

TEST(StudioParticles, AClipNamesAnEmitterTheBodyHas) {
    auto on = opened("starspeed_studio_particle_clips");
    run(on, "timeline.new", {{"scene", "leak"}, {"from", "ashgate_hail"}, {"beats", 20}});
    const auto clip = [](const json& more) {
        json out{{"at", 2},           {"beats", 2},         {"kind", "particles"},
                 {"body", "courier"}, {"emitter", "valve"}, {"level", 80}};
        out.update(more);
        return json{{"scene", "leak"}, {"clip", out}};
    };
    refused(on, "clip.add", clip({{"emitter", "vlave"}}),
            "the body 'courier' has no emitter named 'vlave'. Its emitters are wake, wake_right, "
            "valve.");
    refused(on, "clip.add", clip({{"emitter", nullptr}}), "for example \"wake\"");
    refused(on, "clip.add", clip({{"emitter", 4}}), "must name an emitter");
    refused(on, "clip.add", clip({{"body", "buoy"}}), "The command emitter.add puts one");
    refused(on, "clip.add", clip({{"body", "tug"}}), "no body named 'tug'");
    refused(on, "clip.add", clip({{"level", 101}}), "'level' must be a whole number from 0 to 100");
    const json id = run(on, "clip.add", clip(json::object()))["id"];
    refused(on, "clip.set", {{"scene", "leak"}, {"id", id}, {"values", {{"emitter", "bow"}}}},
            "no emitter named 'bow'");
    // What the scene names stays: the emitter, and the model that has it.
    refused(on, "emitter.remove", {{"model", "courier"}, {"id", "valve"}},
            "because scripts/ashgate.lua, scripts/studio/leak.lua name it and would");
    const json to_buoy{{"scene", "leak"}, {"id", "courier"}, {"values", {{"model", "ships:buoy"}}}};
    refused(on, "scene.set_body", to_buoy, "with emitter.add");
    run(on, "emitter.add", {{"model", "buoy"}, {"emitter", {{"at", {0, 0, 9}}, {"id", "valve"}}}});
    run(on, "scene.set_body", to_buoy);
    EXPECT_TRUE(run(on, "check")["problems"].empty());
}

TEST(StudioParticles, AClipThatWasWrongBeforeDoesNotStopItsRepair) {
    auto on = opened("starspeed_studio_particle_repair");
    run(on, "timeline.new", {{"scene", "leak"}, {"from", "ashgate_hail"}, {"beats", 20}});
    std::vector<json> ids;
    for (const int at : {1, 5})
        ids.push_back(run(on, "clip.add",
                          {{"scene", "leak"},
                           {"clip",
                            {{"at", at},
                             {"beats", 2},
                             {"kind", "particles"},
                             {"body", "courier"},
                             {"emitter", "valve"},
                             {"level", 80}}}})["id"]);
    run(on, "save");
    // The emitter gets another name by hand, so that neither clip is right any more.
    auto text = slurp(on.pack.dir() / looks);
    text.replace(text.find("\"valve\""), 7, "\"vent\"");
    spill(on, looks, text);
    run(on, "clip.set", {{"scene", "leak"}, {"id", ids[0]}, {"values", {{"emitter", "vent"}}}});
    refused(on, "clip.set", {{"scene", "leak"}, {"id", ids[1]}, {"values", {{"level", 9}}}},
            "no emitter named 'valve'");
    run(on, "clip.remove", {{"scene", "leak"}, {"id", ids[1]}});
}

TEST(StudioParticles, TheFirstEmitterOfAModelTellsOfScriptsThatNameOthers) {
    auto on = opened("starspeed_studio_particle_calls");
    // (scripts/ashgate.lua turns the courier's valve on and off by hand.)
    const json first = run(on, "emitter.add",
                           {{"model", "buoy"}, {"emitter", {{"at", {0, 0, 40}}, {"id", "top"}}}});
    EXPECT_TRUE(says(first, "other emitters than 'top' ('valve'): scripts/ashgate.lua"))
        << first.dump();
    refused(on, "emitter.remove", {{"model", "courier"}, {"id", "valve"}}, "scripts/ashgate.lua");
    run(on, "emitter.remove", {{"model", "courier"}, {"id", "wake"}});
}

TEST(StudioParticles, TheyAreAmongWhatThePackHas) {
    auto on = opened("starspeed_studio_particle_resources");
    const json list = run(on, "resource.list", {{"kind", "particle"}})["resources"];
    ASSERT_EQ(list.size(), 7U);
    EXPECT_EQ(list[0]["name"], "particle:drip");
    EXPECT_EQ(run(on, "resource.show", {{"name", "particle:drip"}})["used_by"],
              json::array({"room:berth"}));
    EXPECT_EQ(run(on, "resource.show", {{"name", "wake"}})["used_by"],
              json::array({"model:fleet.raiders:raider", "model:ships:courier"}));
    // Put on a timeline, they leave the emitter of the body that gives them off.
    run(on, "timeline.new", {{"scene", "leak"}, {"from", "ashgate_hail"}, {"beats", 20}});
    const auto drop = [](const char* name, const char* body) {
        return json{{"scene", "leak"}, {"name", name}, {"at", 3}, {"body", body}};
    };
    run(on, "timeline.drop", drop("particle:vapour", "courier"));
    const json clips = run(on, "timeline.show", {{"scene", "leak"}})["timeline"]["clips"];
    ASSERT_FALSE(clips.empty());
    EXPECT_EQ(clips.back()["emitter"], "valve") << clips.dump();
    EXPECT_FALSE(clips.back().contains("beats")) << "they go on from there";
    refused(on, "timeline.drop", drop("particle:drip", "courier"),
            "cannot give the particles drip");
    refused(on, "timeline.drop", {{"scene", "leak"}, {"name", "particle:vapour"}, {"at", 3}},
            "Say which body");
}
