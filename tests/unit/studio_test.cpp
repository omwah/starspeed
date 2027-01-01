// starspeed-studio's core: a change leaves the rest of a file as it was; a change undone leaves
// the file as it was; nothing that cannot be read, and nothing a person wrote, is written over;
// and the game draws what was changed.
#include "core/script_watch.h"
#include "games/wide/scene3d/scene3d_set.h"
#include "run_program.h"
#include "studio/core/agent.h"
#include "studio/core/camera_plan.h"
#include "studio/core/commands.h"
#include "studio/core/json_edit.h"
#include "studio/core/movements.h"
#include "studio/core/ownership.h"
#include "studio/core/project.h"
#include "studio/core/ship_plan.h"
#include "studio/core/timeline_script.h"
#include "temp_root.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

const fs::path source = STARSPEED_SOURCE_DIR;

std::string slurp(const fs::path& path) {
    return starspeed::test_files::read_whole(path);
}

void put(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary | std::ios::trunc) << text;
}

/// Every file of a folder and what it holds.
std::map<std::string, std::string> everything_in(const fs::path& dir) {
    std::map<std::string, std::string> out;
    for (const auto& entry : fs::recursive_directory_iterator(dir))
        if (entry.is_regular_file())
            out[entry.path().lexically_relative(dir).generic_string()] = slurp(entry.path());
    return out;
}

/// A new folder for one test.
fs::path fresh(const std::string& name) {
    const fs::path dir = starspeed::test_files::temp_root() / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

/// A session on a copy of the example pack with 3D scenes.
studio::studio_session opened(const fs::path& work) {
    const fs::path pack = work / "pack";
    if (!fs::exists(pack))
        fs::copy(source / "packs/examples/small-flight", pack, fs::copy_options::recursive);
    auto made = studio::project::open(pack, work / "state");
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

const std::string laid_out = "{\n  \"format\": 1,\n  \"sky\": {\"stars\": true, \"dust\": false},\n"
                             "  \"bodies\": [\n    {\"id\": \"a\", \"at\": [0, -3, 0]},\n"
                             "    {\"id\": \"b\",\n     \"at\": [1, 2, 3]}\n  ]\n}\n";

TEST(StudioJson, AChangeLeavesTheRestAsItWas) {
    const auto moved = studio::json_set(laid_out, "bodies/b/at", json::array({4, 5, 6}));
    ASSERT_TRUE(moved);
    std::string wanted = laid_out;
    wanted.replace(wanted.find("[1, 2, 3]"), 9, "[4, 5, 6]");
    EXPECT_EQ(*moved, wanted);
    EXPECT_EQ(studio::json_set(laid_out, "bodies/0/at", json::array({0, -3, 0})), laid_out);

    const auto added = studio::json_set(laid_out, "bodies/a/shown", false);
    ASSERT_TRUE(added);
    EXPECT_NE(added->find("\"at\": [0, -3, 0], \"shown\": false}"), std::string::npos) << *added;
    const auto element = studio::json_set(laid_out, "bodies/-", json{{"id", "c"}});
    ASSERT_TRUE(element);
    EXPECT_NE(element->find("[1, 2, 3]},\n    {\"id\": \"c\"}\n"), std::string::npos) << *element;
    const auto key = studio::json_set(laid_out, "seed", 7);
    ASSERT_TRUE(key);
    EXPECT_NE(key->find("  ],\n  \"seed\": 7\n}"), std::string::npos) << *key;

    for (const char* at :
         {"format", "sky", "bodies", "bodies/a", "bodies/b", "bodies/b/at/1", "sky/dust"}) {
        const auto less = studio::json_remove(laid_out, at);
        ASSERT_TRUE(less) << at;
        EXPECT_TRUE(studio::parse_json(*less)) << at << ": " << *less;
        EXPECT_FALSE(studio::json_at(*less, std::string(at)) &&
                     std::string(at).find('/') == std::string::npos)
            << at;
    }
    EXPECT_EQ(studio::json_set("{}", "a", 1), "{\"a\": 1}");
}

TEST(StudioJson, AKeyWithASlashHasAPlace) {
    const std::string text = "{\"a/b\": {\"c~1\": 1, \"~\": 2}}";
    EXPECT_EQ(studio::place_part("a/b"), "a~1b");
    EXPECT_EQ(studio::place_part("c~1"), "c~01");
    EXPECT_EQ(studio::place_part("~"), "~");
    EXPECT_EQ(studio::json_at(text, "a~1b/c~01"), json(1));
    EXPECT_EQ(studio::json_at(text, "a~1b/~"), json(2));
    EXPECT_EQ(studio::json_set(text, "a~1b/c~01", 3), "{\"a/b\": {\"c~1\": 3, \"~\": 2}}");
    EXPECT_FALSE(studio::json_at(text, "a/b"));
}

TEST(StudioJson, AnAddedKeyEndsItsLineAsTheFileDoes) {
    EXPECT_EQ(studio::json_set("{\r\n  \"a\": 1\r\n}\r\n", "b", 2),
              "{\r\n  \"a\": 1,\r\n  \"b\": 2\r\n}\r\n");
    EXPECT_EQ(studio::json_set("{\n  \"a\": 1\n}\n", "b", 2), "{\n  \"a\": 1,\n  \"b\": 2\n}\n");
}

TEST(StudioJson, WhatCannotBeReadIsRefused) {
    EXPECT_FALSE(studio::parse_json("{\"a\": 1, \"a\": 2}"));
    EXPECT_FALSE(studio::parse_json("{\"a\": 1,}"));
    EXPECT_FALSE(studio::parse_json("// a\n{}"));
    EXPECT_FALSE(studio::parse_json(std::string(100000, '[')));
    EXPECT_FALSE(studio::json_set(laid_out, "bodies/z/at", 1));
    EXPECT_FALSE(studio::json_set(laid_out, "", 1));
    EXPECT_FALSE(studio::json_remove(laid_out, "nothing"));
}

TEST(StudioOwnership, TheFirstLineTells) {
    const std::string made = studio::owned_script("local a = 1\n");
    EXPECT_EQ(studio::owner_of(made), studio::script_owner::studio);
    std::string windows = made;
    for (auto at = windows.find('\n'); at != std::string::npos; at = windows.find('\n', at + 2))
        windows.replace(at, 1, "\r\n");
    EXPECT_EQ(studio::owner_of(windows), studio::script_owner::studio);
    EXPECT_EQ(studio::owner_of(made + "x = 2\n"), studio::script_owner::changed);
    EXPECT_EQ(studio::owner_of("local a = 1\n"), studio::script_owner::hand);
}

/// Every set file in the repository's packs and games is opened and saved: not a byte changes
/// where nothing is changed, and a change taken back leaves the file as it was.
TEST(StudioFiles, EveryShippedSetFileComesBackAsItWas) {
    std::vector<fs::path> packs;
    for (const auto* folder : {"games", "packs/examples"})
        for (const auto& entry : fs::directory_iterator(source / folder))
            if (fs::is_regular_file(entry.path() / "game.toml"))
                packs.push_back(entry.path());
    ASSERT_GE(packs.size(), 3u);
    int files = 0;
    for (const auto& real : packs) {
        for (const std::string folder : {"scenes/3d", "rooms"}) {
            if (!fs::is_directory(real / folder))
                continue;
            for (const auto& entry : fs::directory_iterator(real / folder)) {
                if (entry.path().extension() != ".json")
                    continue;
                // (A small pack of its own, holding the one file.)
                const fs::path work = fresh("shipped_" + std::to_string(files++));
                const std::string name = folder + "/" + entry.path().filename().string();
                const std::string before = slurp(entry.path());
                put(work / "pack/game.toml", "id = \"copy\"\nname = \"Copy\"\napi = 1\n");
                put(work / "pack" / name, before);
                auto on = opened(work);
                const auto parsed = studio::parse_json(before);
                ASSERT_TRUE(parsed) << name;
                for (const auto& [key, value] : parsed->items())
                    run(on, "set.set", {{"file", name}, {"at", key}, {"value", value}});
                EXPECT_FALSE(on.pack.unsaved()) << name;
                run(on, "save");
                EXPECT_EQ(slurp(work / "pack" / name), before) << name;
                run(on, "set.set",
                    {{"file", name}, {"at", "format"}, {"value", parsed->at("format")}});
                const std::string at = folder == "rooms" ? "format" : "seed";
                if (folder != "rooms") {
                    run(on, "set.set", {{"file", name}, {"at", at}, {"value", 77}});
                    run(on, "save");
                    EXPECT_NE(slurp(work / "pack" / name), before) << name;
                    run(on, "undo");
                    EXPECT_EQ(slurp(work / "pack" / name), before) << name;
                }
            }
        }
    }
    EXPECT_GE(files, 8);
}

TEST(StudioFiles, UndoAndRedoAreKeptAfterTheStudioIsClosed) {
    const fs::path work = fresh("history");
    const fs::path set = work / "pack/scenes/3d/ashgate_hail.json";
    std::string first, second;
    {
        auto on = opened(work);
        first = slurp(set);
        run(on, "scene.set_camera",
            {{"scene", "ashgate_hail"}, {"id", "behind"}, {"values", {{"fov", 30}}}});
        run(on, "save");
        second = slurp(set);
        EXPECT_NE(first, second);
    }
    auto on = opened(work);
    const auto done = run(on, "history");
    ASSERT_EQ(done["steps"].size(), 1u);
    EXPECT_EQ(done["steps"][0]["author"], "test");
    run(on, "undo");
    EXPECT_EQ(slurp(set), first);
    run(on, "redo");
    EXPECT_EQ(slurp(set), second);
    run(on, "undo");
    refused(on, "undo", json::object());
    // (Nothing of the history is in the pack.)
    EXPECT_EQ(everything_in(work / "pack"), everything_in(source / "packs/examples/small-flight"));
}

TEST(StudioFiles, WhatTheGameCannotReadIsLeftAlone) {
    const fs::path work = fresh("unreadable");
    auto on = opened(work);
    const fs::path set = work / "pack/scenes/3d/ashgate_hail.json";
    // (A key of a later version: the studio does not know what it would lose.)
    std::string later = slurp(set);
    later.insert(later.find('{') + 1, "\"from_later\": 1,");
    put(set, later);
    for (const auto& [command, args] : std::vector<std::pair<std::string, json>>{
             {"set.set", {{"file", "scenes/3d/ashgate_hail.json"}, {"at", "seed"}, {"value", 5}}},
             {"set.remove", {{"file", "scenes/3d/ashgate_hail.json"}, {"at", "from_later"}}},
             {"scene.copy", {{"scene", "ashgate_hail"}, {"to", "other"}}}})
        refused(on, command, args);
    put(set, "not JSON at all");
    refused(on, "scene.set_camera",
            {{"scene", "ashgate_hail"}, {"id", "behind"}, {"values", {{"fov", 30}}}});
    EXPECT_FALSE(on.pack.unsaved());
    EXPECT_EQ(slurp(set), "not JSON at all");
}

TEST(StudioFiles, OnlySetFilesAndItsOwnScriptsAreWritten) {
    const fs::path work = fresh("refused");
    auto on = opened(work);
    const auto before = everything_in(work / "pack");
    for (const auto* file : {"game.toml", "menus.json", "dialog/wardens.json", "../outside.json",
                             "scenes/3d/../../menus.json", "/etc/passwd", "scripts/ashgate.lua"})
        refused(on, "set.set", {{"file", file}, {"at", "format"}, {"value", 1}});
    // (A value the game would not read.)
    refused(
        on, "set.set",
        {{"file", "scenes/3d/ashgate_hail.json"}, {"at", "bodies/courier/at"}, {"value", "here"}});
    refused(on, "scene.shots", {{"scene", "ashgate_hail"}});
    // (A camera the hand-written script cuts to is not taken away.)
    refused(on, "scene.remove_camera", {{"scene", "ashgate_hail"}, {"id", "behind"}});
    refused(on, "set.remove", {{"file", "scenes/3d/ashgate_hail.json"}, {"at", "cameras/behind"}});
    refused(
        on, "set.set",
        {{"file", "scenes/3d/ashgate_hail.json"}, {"at", "bodies/courier/id"}, {"value", "boat"}});
    refused(on, "set.set", {{"file", "scenes/3d/ashgate_hail.json"}, {"at", "seed"}});
    refused(on, "no.such", json::object());
    EXPECT_FALSE(on.pack.unsaved());
    EXPECT_EQ(everything_in(work / "pack"), before);
}

TEST(StudioFiles, AFileChangedByAnotherHandIsNotWrittenOver) {
    const fs::path work = fresh("outside");
    auto on = opened(work);
    const fs::path set = work / "pack/scenes/3d/ashgate_hail.json";
    const std::string first = slurp(set);
    const json change{{"file", "scenes/3d/ashgate_hail.json"}, {"at", "seed"}, {"value", 9}};
    run(on, "set.set", change);
    put(set, first + "\n");
    refused(on, "save", json::object());
    EXPECT_EQ(slurp(set), first + "\n");
    run(on, "discard");
    run(on, "set.set", change);
    run(on, "save");
    const std::string saved = slurp(set);
    put(set, saved + "\n");
    refused(on, "undo", json::object());
    EXPECT_EQ(slurp(set), saved + "\n");
}

TEST(StudioFiles, ASceneCopiedIsTheStudiosAndTheCheckerTakesIt) {
    const fs::path work = fresh("copy");
    auto on = opened(work);
    const auto before = everything_in(work / "pack");
    const auto made = run(on, "scene.copy", {{"scene", "ashgate_hail"}, {"to", "quiet_hail"}});
    refused(on, "scene.copy", {{"scene", "ashgate_hail"}, {"to", "quiet_hail"}});
    refused(on, "scene.copy", {{"scene", "ashgate_hail"}, {"to", "ashgate_hail"}});
    run(on, "scene.shots",
        {{"scene", "quiet_hail"}, {"shots", json::array({{{"camera", "both"}, {"ticks", 30}}})}});
    refused(on, "scene.shots",
            {{"scene", "quiet_hail"}, {"shots", json::array({{{"camera", "none"}}})}});
    const auto saved = run(on, "save");
    for (const auto& problem : saved["problems"])
        EXPECT_TRUE(problem.get<std::string>().starts_with("warning:")) << problem;
    EXPECT_EQ(run(on, "scene.shots", {{"scene", "quiet_hail"}})["shots"].size(), 1u);
    // (The game takes the scene with no line of the hand-written script changed.)
    EXPECT_EQ(slurp(work / "pack/scripts/raiders.lua"), before.at("scripts/raiders.lua"));
    const auto log = run(on, "scene.log", {{"scene", "quiet_hail"}, {"args", {{"system", 2}}}});
    EXPECT_FALSE(log["lines"].empty());
    // (A script changed by hand is only read from then on.)
    put(work / "pack/scripts/studio/quiet_hail.lua",
        slurp(work / "pack/scripts/studio/quiet_hail.lua") + "-- mine\n");
    refused(on, "scene.shots", {{"scene", "quiet_hail"}});
    put(work / "pack/scripts/studio/quiet_hail.lua",
        slurp(work / "pack/scripts/studio/quiet_hail.lua")
            .substr(0, slurp(work / "pack/scripts/studio/quiet_hail.lua").size() - 8));
    // (Every change taken back, the pack is as it was.)
    while (!run(on, "history")["steps"].empty())
        run(on, "undo");
    EXPECT_EQ(everything_in(work / "pack"), before);
}

TEST(StudioFiles, ALinkIsNeitherReadNorWrittenNorCopied) {
    const fs::path work = fresh("links");
    auto on = opened(work);
    const fs::path pack = work / "pack";
    put(work / "outside/away.lua", "starspeed.scene3d(\"away\", {}, function() end)\n");
    put(work / "outside/kept.txt", "a person's file");
    std::error_code error;
    fs::create_symlink(work / "outside/away.lua", pack / "scripts/linked.lua", error);
    if (error)
        GTEST_SKIP() << "no links can be made here";
    // (The pack's own rooms make way for the link.)
    fs::remove_all(pack / "rooms");
    fs::create_directory_symlink(work / "outside", pack / "rooms", error);
    ASSERT_FALSE(error);
    // (Where the studio once wrote before it put a file in its place.)
    fs::create_symlink(work / "outside/kept.txt",
                       pack / "scenes/3d/ashgate_hail.json.studio-writing", error);
    ASSERT_FALSE(error);
    const auto files = on.pack.files();
    EXPECT_EQ(std::ranges::count(files, "scripts/linked.lua"), 0);
    EXPECT_EQ(std::ranges::count(files, "rooms/kept.txt"), 0);
    refused(on, "set.set", {{"file", "rooms/away.json"}, {"at", "format"}, {"value", 1}});
    run(on, "set.set", {{"file", "scenes/3d/ashgate_hail.json"}, {"at", "seed"}, {"value", 9}});
    ASSERT_TRUE(on.pack.copy_to(work / "copy"));
    EXPECT_FALSE(fs::exists(fs::symlink_status(work / "copy/scripts/linked.lua")));
    EXPECT_FALSE(fs::exists(fs::symlink_status(work / "copy/rooms")));
    EXPECT_TRUE(fs::is_regular_file(work / "copy/scripts/raiders.lua"));
    run(on, "save");
    EXPECT_EQ(slurp(work / "outside/kept.txt"), "a person's file");
}

TEST(StudioFiles, ACheckOfAChangeHeldLeavesThePacksOwnFilesAsTheyWere) {
    // (The copy that is checked has its files linked to the pack's own, but for those changed.)
    const fs::path work = fresh("checked_held");
    auto on = opened(work);
    const auto before = everything_in(work / "pack");
    run(on, "set.set", {{"file", "scenes/3d/ashgate_hail.json"}, {"at", "seed"}, {"value", 9}});
    const auto read = studio::project::copied::to_be_read;
    ASSERT_TRUE(on.pack.copy_to(work / "copy", read));
    EXPECT_NE(slurp(work / "copy/scenes/3d/ashgate_hail.json"),
              before.at("scenes/3d/ashgate_hail.json"));
    run(on, "check");
    EXPECT_EQ(everything_in(work / "pack"), before);
    fs::remove_all(work / "copy");
    EXPECT_EQ(everything_in(work / "pack"), before);
}

TEST(StudioFiles, AnUndoOrARedoThatCannotWriteEveryFileWritesNone) {
    const fs::path work = fresh("half");
    auto on = opened(work);
    run(on, "scene.copy", {{"scene", "ashgate_hail"}, {"to", "quiet_hail"}});
    run(on, "save");
    const fs::path scripts = work / "pack/scripts/studio";
    const auto shut = [&](bool closed) {
        fs::permissions(scripts, fs::perms::owner_write,
                        closed ? fs::perm_options::remove : fs::perm_options::add);
    };
    const auto writable_all_the_same = [&] {
        const bool made = static_cast<bool>(std::ofstream(scripts / "probe"));
        fs::remove(scripts / "probe");
        return made;
    };
    for (const auto* command : {"undo", "redo"}) {
        const auto before = everything_in(work / "pack");
        shut(true);
        if (writable_all_the_same()) {
            shut(false);
            GTEST_SKIP() << "a folder cannot be shut against writing here";
        }
        refused(on, command, json::object());
        shut(false);
        EXPECT_EQ(everything_in(work / "pack"), before) << command;
        run(on, command);
    }
}

TEST(StudioFiles, RedoMakesTheLastTakenBackFirst) {
    const fs::path work = fresh("redo_order");
    auto on = opened(work);
    const fs::path set = work / "pack/scenes/3d/ashgate_hail.json";
    const auto seed = [&](int value) {
        run(on, "set.set",
            {{"file", "scenes/3d/ashgate_hail.json"}, {"at", "seed"}, {"value", value}});
    };
    seed(11);
    run(on, "save");
    const std::string saved = slurp(set);
    seed(12);
    run(on, "undo"); // the held one
    run(on, "undo"); // the saved one
    EXPECT_NE(slurp(set), saved);
    run(on, "redo");
    EXPECT_EQ(slurp(set), saved);
    EXPECT_FALSE(on.pack.unsaved());
    run(on, "redo");
    EXPECT_TRUE(on.pack.unsaved());
    run(on, "save");
    EXPECT_NE(slurp(set).find("\"seed\": 12"), std::string::npos);
}

TEST(StudioFiles, TheGameLoadsTheStudiosScriptsItselfInTheOrderOfTheirNames) {
    const fs::path work = fresh("loading");
    auto on = opened(work);
    const fs::path pack = work / "pack";
    for (const std::string name : {"b_second", "a_first"})
        run(on, "scene.copy", {{"scene", "ashgate_hail"}, {"to", name}});
    run(on, "save");
    // (With the script of game.toml, and in a pack that names none.)
    for (const bool with_script : {true, false}) {
        if (!with_script) {
            std::string toml = slurp(pack / "game.toml");
            const auto at = toml.find("\nscript");
            ASSERT_NE(at, std::string::npos);
            toml.insert(at + 1, "# ");
            put(pack / "game.toml", toml);
            // (The pack's data needs what its script registers.)
            fs::rename(pack / "scripts/raiders.lua", pack / "scripts/studio/raiders.lua");
        }
        const auto log = run(on, "scene.log", {{"scene", "a_first"}, {"args", {{"system", 2}}}});
        EXPECT_FALSE(log["lines"].empty()) << with_script;
    }
    // (One name is registered first by the earlier file: the later one is the one refused.)
    const std::string same = "starspeed.scene3d(\"twice\", {}, function() end)\n";
    put(pack / "scripts/studio/b_twice.lua", same);
    put(pack / "scripts/studio/a_twice.lua", same);
    const auto refused_load =
        studio::run_command(on, "scene.log", {{"scene", "a_first"}, {"args", {{"system", 2}}}});
    ASSERT_FALSE(refused_load);
    EXPECT_NE(refused_load.error().message.find("b_twice"), std::string::npos)
        << refused_load.error().message;
}

TEST(StudioFiles, TheStateFolderMayHaveAnyName) {
    const std::u8string name = u8"state-\u00e9\u4e16";
    const fs::path wanted = fresh("state_name") / fs::path(name);
#ifdef _WIN32
    ASSERT_EQ(_wputenv_s(L"STARSPEED_STUDIO_STATE", wanted.c_str()), 0);
    EXPECT_EQ(studio::default_state_dir(), wanted);
    _wputenv_s(L"STARSPEED_STUDIO_STATE", L"");
#else
    ASSERT_EQ(setenv("STARSPEED_STUDIO_STATE", wanted.c_str(), 1), 0);
    EXPECT_EQ(studio::default_state_dir(), wanted);
    unsetenv("STARSPEED_STUDIO_STATE");
#endif
}

TEST(StudioPreview, TheGameDrawsWhatIsHeldAndTheChangeShows) {
    const fs::path work = fresh("preview");
    auto on = opened(work);
    const auto draw = [&](const std::string& name) {
        const fs::path out = work / name;
        run(on, "render",
            {{"scene", "ashgate_hail"},
             {"args", {{"system", 2}}},
             {"tick", 60},
             {"out", out.string()}});
        return slurp(out);
    };
    const std::string before = draw("before.png");
    ASSERT_FALSE(before.empty());
    EXPECT_EQ(draw("again.png"), before);
    run(on, "scene.set_camera",
        {{"scene", "ashgate_hail"}, {"id", "behind"}, {"values", {{"at", {600, -1100, 500}}}}});
    EXPECT_NE(draw("after.png"), before);
    // (A name no code page holds.)
    const fs::path named = work / fs::path(u8"\u00e9\u4e16.png");
    run(on, "render",
        {{"scene", "ashgate_hail"},
         {"args", {{"system", 2}}},
         {"tick", {1, 2}},
         {"out", std::string(reinterpret_cast<const char*>(named.u8string().c_str()))}});
    EXPECT_TRUE(on.pack.unsaved());
    refused(on, "render",
            {{"scene", "ashgate_hail"}, {"out", (work / "pack/pictures/title.png").string()}});
    put(work / "kept.png", "a person's file");
    refused(on, "render", {{"scene", "ashgate_hail"}, {"out", (work / "kept.png").string()}});
    EXPECT_EQ(slurp(work / "kept.png"), "a person's file");
}

TEST(StudioPreview, APictureOfASceneCanBeOfAGivenSizeAndWhatAVideoCannotBeIsRefused) {
    const fs::path work = fresh("preview_sizes");
    auto on = opened(work);
    const fs::path out = work / "large.png";
    run(on, "render",
        {{"scene", "ashgate_hail"},
         {"args", {{"system", 2}}},
         {"tick", 30},
         {"size", "720p"},
         {"out", out.string()}});
    const std::string png = slurp(out);
    ASSERT_GT(png.size(), 24U);
    // (A PNG's width and height, each four bytes with the greatest first.)
    const auto number = [&](std::size_t at) {
        std::uint32_t n = 0;
        for (std::size_t i = at; i < at + 4; ++i)
            n = n * 256 + static_cast<unsigned char>(png[i]);
        return n;
    };
    EXPECT_EQ(number(16), 1280U);
    EXPECT_EQ(number(20), 720U);
    const std::string mp4 = (work / "a.mp4").string();
    refused(on, "render", {{"scene", "ashgate_hail"}, {"size", "900p"}, {"out", out.string()}});
    refused(on, "scene.video", {{"scene", "ashgate_hail"}, {"size", "900p"}, {"out", mp4}});
    refused(on, "scene.video", {{"scene", "ashgate_hail"}, {"fps", 25}, {"out", mp4}});
    refused(on, "scene.video", {{"scene", "ashgate_hail"}, {"out", (work / "a.avi").string()}});
    EXPECT_FALSE(fs::exists(mp4));
    // Nothing is filmed into the pack, or over a file that is no video.
    refused(on, "scene.video",
            {{"scene", "ashgate_hail"}, {"out", (work / "pack/a.mp4").string()}});
    put(work / "kept.mp4", "a person's file");
    refused(on, "scene.video", {{"scene", "ashgate_hail"}, {"out", (work / "kept.mp4").string()}});
    EXPECT_EQ(slurp(work / "kept.mp4"), "a person's file");
    // A video is started and left only in a studio that stays open.
    refused(on, "scene.video_start", {{"scene", "ashgate_hail"}, {"out", mp4}});
    on.stays = true;
    refused(on, "scene.video_status", {{"job", 1}});
    refused(on, "scene.video_stop", {{"job", 1}});
}

TEST(StudioCommandLine, AChangeIsSavedAndAnsweredAsOneLine) {
    const fs::path work = fresh("command_line");
    fs::copy(source / "packs/examples/small-flight", work / "pack", fs::copy_options::recursive);
    const std::string studio = "\"" STARSPEED_STUDIO "\" --history \"" + (work / "state").string() +
                               "\" \"" + (work / "pack").string() + "\" ";
    EXPECT_EQ(
        starspeed::test_files::run_program(
            studio + "scene.set_camera scene=ashgate_hail id=behind \"values={\\\"fov\\\": 33}\"",
            work / "out.txt"),
        0)
        << slurp(work / "out.txt");
    const std::string said = starspeed::test_files::printed_text(work / "out.txt");
    const json answer = json::parse(said.substr(0, said.find('\n')), nullptr, false);
    ASSERT_TRUE(answer.is_object()) << said;
    EXPECT_EQ(answer["ok"], true);
    EXPECT_NE(slurp(work / "pack/scenes/3d/ashgate_hail.json").find("\"fov\": 33"),
              std::string::npos);
    EXPECT_EQ(starspeed::test_files::run_program(studio + "undo", work / "out.txt"), 0);
    EXPECT_EQ(slurp(work / "pack/scenes/3d/ashgate_hail.json"),
              slurp(source / "packs/examples/small-flight/scenes/3d/ashgate_hail.json"));
    EXPECT_EQ(starspeed::test_files::run_program(studio + "undo", work / "out.txt"), 1);
    put(work / "in.txt", "{\"command\": \"pack.list\"}\nnot a command\n");
    EXPECT_EQ(starspeed::test_files::run_program(
                  studio + "session < \"" + (work / "in.txt").string() + "\"", work / "out.txt"),
              1);
    EXPECT_NE(starspeed::test_files::printed_text(work / "out.txt").find("ashgate_hail"),
              std::string::npos);
}

/// A timeline scene with a tug and a marker, every clip the program's movements can make of them.
void lay_out_timeline(studio::studio_session& on) {
    run(on, "timeline.new", {{"scene", "fly_by"}, {"beats", 32}});
    for (const auto& [id, at] :
         {std::pair{"tug", json{0, -4800, 0}}, std::pair{"mark", json{900, 0, 0}},
          std::pair{"eye", json{0, 9000, 0}}})
        run(on, "scene.set_body",
            {{"scene", "fly_by"},
             {"id", id},
             {"values", {{"model", "ships:courier"}, {"at", at}}}});
}

json move_clip(double at, double beats, const std::string& movement, json params) {
    return {{"at", at},      {"beats", beats},       {"kind", "move"},
            {"body", "tug"}, {"movement", movement}, {"params", std::move(params)}};
}

void add_clip(studio::studio_session& on, const json& clip, const std::string& pattern = {}) {
    json args{{"scene", "fly_by"}, {"clip", clip}};
    if (!pattern.empty())
        args["pattern"] = pattern;
    run(on, "clip.add", args);
}

TEST(StudioTimeline, ClipsAndPatternsAreKeptAndWhatCannotPlayIsRefused) {
    const fs::path work = fresh("timeline_commands");
    auto on = opened(work);
    lay_out_timeline(on);
    add_clip(on, move_clip(0, 8, "starspeed.fly_to", {{"to", {0, -900, 0}}, {"speed", 500}}));
    run(on, "pattern.add", {{"scene", "fly_by"}, {"name", "leave"}, {"beats", 8}});
    add_clip(on, move_clip(0, 8, "starspeed.stop", json::object()), "leave");
    add_clip(on, {{"at", 8}, {"kind", "pattern"}, {"pattern", "leave"}});
    run(on, "pattern.copy", {{"scene", "fly_by"}, {"name", "leave"}, {"to", "leave_2"}});

    const json shown = run(on, "timeline.show", {{"scene", "fly_by"}})["timeline"];
    EXPECT_EQ(shown["beats"], 32);
    EXPECT_EQ(shown["clips"].size(), 3u); // the camera, the movement, the pattern's use
    EXPECT_EQ(shown["patterns"].size(), 2u);
    EXPECT_EQ(shown["clips"][1]["version"], 1);
    EXPECT_EQ(shown["clips"][1]["params"]["to"], (json{0, -900, 0}));

    const auto says = [&](const json& clip, const std::string& words) {
        const std::string why = refused(on, "clip.add", {{"scene", "fly_by"}, {"clip", clip}});
        EXPECT_NE(why.find(words), std::string::npos) << why;
        EXPECT_EQ(why.back(), '.') << why;
    };
    says(move_clip(4, 2, "starspeed.stop", json::object()), "two movements at once");
    says(move_clip(10, 2, "starspeed.stop", json::object()), "two movements at once");
    says(move_clip(20, 2, "starspeed.hop", json::object()), "no movement named");
    says(move_clip(20, 2, "starspeed.fly_to", json::object()), "needs a value for 'to'");
    says(move_clip(20, 2, "starspeed.fly_to", {{"to", {0, 0, 0}}, {"speed", -1}}), "out of range");
    says({{"at", 30}, {"beats", 4}, {"kind", "fade"}, {"fade", "out"}}, "scene ends at beat 32");
    says(move_clip(20.1, 2, "starspeed.stop", json::object()), "quarter of a beat");
    says({{"at", 20}, {"kind", "camera"}, {"camera", "close"}}, "no camera named");
    says({{"at", 20}, {"kind", "sound"}, {"cue", "effect.none"}}, "no sound effects");
    const std::string used =
        refused(on, "pattern.remove", {{"scene", "fly_by"}, {"name", "leave"}});
    EXPECT_NE(used.find("still used"), std::string::npos) << used;

    run(on, "save");
    EXPECT_EQ(run(on, "check")["problems"], run(on, "check")["problems"]);
    auto again = studio::project::open(work / "pack", work / "state");
    ASSERT_TRUE(again) << again.error().message;
    studio::studio_session later{std::move(*again), STARSPEED_LAUNCHER, "test"};
    EXPECT_EQ(run(later, "timeline.show", {{"scene", "fly_by"}})["timeline"], shown);
}

json camera_clip(double at, double beats, const std::string& movement, json params) {
    return {{"at", at},
            {"beats", beats},
            {"kind", "camera_move"},
            {"movement", movement},
            {"params", std::move(params)}};
}

TEST(StudioTimeline, CameraMovementsAreClipsAndWhatCannotPlayIsRefused) {
    const fs::path work = fresh("timeline_camera");
    auto on = opened(work);
    lay_out_timeline(on);
    // (The new scene's cut at beat 0 gives way to a movement that starts with it.)
    add_clip(on, camera_clip(0, 8, "starspeed.camera_push_in", {{"target", "tug"}}));
    add_clip(on, camera_clip(8, 8, "starspeed.camera_orbit",
                             {{"target", "tug"}, {"degrees", -200}, {"ease", "in_out"}}));
    add_clip(on, camera_clip(16, 4, "starspeed.camera_pan",
                             {{"target", "tug"}, {"with_target", false}}));
    add_clip(on, camera_clip(20, 4, "starspeed.camera_follow", {{"target", "tug"}}));
    add_clip(on, camera_clip(24, 4, "starspeed.camera_hold", {{"target", "mark"}}));
    add_clip(on, camera_clip(28, 8, "starspeed.camera_pull_back", {{"target", "tug"}}));
    add_clip(on, move_clip(0, 24, "starspeed.fly_to", {{"to", {0, 900, 0}}, {"speed", 500}}));

    const auto says = [&](const json& clip, const std::string& words) {
        const std::string why = refused(on, "clip.add", {{"scene", "fly_by"}, {"clip", clip}});
        EXPECT_NE(why.find(words), std::string::npos) << why;
        EXPECT_EQ(why.back(), '.') << why;
    };
    says(camera_clip(4, 2, "starspeed.camera_hold", {{"target", "tug"}}), "two movements");
    says({{"at", 4}, {"kind", "camera"}, {"camera", "wide"}}, "middle of a camera movement");
    says(camera_clip(30, 1, "starspeed.fly_to", {{"to", {0, 0, 0}}}), "goes in a move clip");
    says(move_clip(28, 2, "starspeed.camera_hold", {{"target", "tug"}}), "camera_move clip");
    says(camera_clip(30, 1, "starspeed.camera_hold", json::object()), "needs a value for 'target'");
    says(camera_clip(30, 1, "starspeed.camera_hold", {{"target", "tug"}, {"at", {5000000, 0, 0}}}),
         "from -4194304 to 4194304");

    const json movements = run(on, "movement.list", json::object())["movements"];
    int cameras = 0;
    for (const auto& m : movements)
        if (m["moves"] == "camera") {
            ++cameras;
            EXPECT_EQ(m["version"], 1) << m.dump();
        }
    EXPECT_EQ(cameras, 6);

    run(on, "save");
    const json lines = run(on, "scene.log", {{"scene", "fly_by"}})["lines"];
    const std::string log = lines.dump(1);
    EXPECT_EQ(log.find("a thread ended"), std::string::npos) << log;
    EXPECT_NE(log.find("new_camera tl_camera_1"), std::string::npos) << log;
    EXPECT_NE(log.find("ended at tick 1120"), std::string::npos) << log;
}

TEST(StudioTimeline, ASceneCanPlayDifferentlyForWhatItIsGiven) {
    const fs::path work = fresh("timeline_when");
    auto on = opened(work);
    lay_out_timeline(on);
    const json alone{{"arg", "alone"}, {"is", true}};
    const json both{{"arg", "alone"}, {"is_not", true}};
    const auto with = [](json clip, const char* key, const json& value) {
        clip[key] = value;
        return clip;
    };
    // (Two movements of one body at once, never both played; one cut off before it is over, at a
    // time to a tick, where the next takes the body.)
    add_clip(on, with(move_clip(0, 4, "starspeed.follow", {{"of", "mark"}, {"offset", {0, 9, 0}}}),
                      "when", both));
    add_clip(on, with(move_clip(0, 4, "starspeed.face_place", {{"toward", {0, 900, 0}}}), "when",
                      alone));
    add_clip(on, with(move_clip(4, 2, "starspeed.move_to", {{"to", {0, 900, 0}}}), "over", 3));
    add_clip(on, move_clip(6, 1.0 / 35, "starspeed.place", {{"to", {0, 0, 0}}, {"heading", 90}}));
    add_clip(on, {{"at", 0}, {"kind", "drive"}, {"level", 100}});
    add_clip(on, {{"at", 0}, {"beats", 2}, {"kind", "drive"}, {"level", 0}});
    add_clip(on, {{"at", 1}, {"kind", "values"}, {"body", "tug"}, {"values", {{"shown", false}}}});
    add_clip(on, {{"at", 8}, {"kind", "end"}, {"when", alone}});
    run(on, "timeline.set", {{"scene", "fly_by"}, {"walk_args", {{{"alone", true}}}}});

    const auto says = [&](const json& clip, const std::string& words) {
        const std::string why = refused(on, "clip.add", {{"scene", "fly_by"}, {"clip", clip}});
        EXPECT_NE(why.find(words), std::string::npos) << why;
        EXPECT_EQ(why.back(), '.') << why;
    };
    says(with(move_clip(1, 1, "starspeed.stop", json::object()), "when", alone), "two movements");
    says(with(move_clip(10, 2, "starspeed.stop", json::object()), "over", 2),
         "take longer than the clip");
    says({{"at", 8}, {"kind", "end"}, {"when", {{"arg", "alone"}}}}, "'when' must name");
    says({{"at", 8}, {"kind", "end"}, {"when", {{"arg", ""}, {"is", true}}}}, "'when' must name");
    // (The drive set and the ramp from it share a beat; another during the ramp does not.)
    says({{"at", 1}, {"kind", "drive"}, {"level", 50}, {"beats", 1}}, "the drive would do two");

    run(on, "save");
    const auto played = [&](bool is_alone) {
        return run(on, "scene.log", {{"scene", "fly_by"}, {"args", {{"alone", is_alone}}}})["lines"]
            .dump(1);
    };
    const std::string together = played(false), by_itself = played(true);
    EXPECT_EQ(together.find("a thread ended"), std::string::npos) << together;
    EXPECT_NE(together.find("body:follow tug of mark"), std::string::npos) << together;
    EXPECT_EQ(by_itself.find("body:follow"), std::string::npos) << by_itself;
    EXPECT_NE(by_itself.find("body:move tug in 105 ticks"), std::string::npos) << by_itself;
    EXPECT_NE(by_itself.find("body:hide tug"), std::string::npos) << by_itself;
    EXPECT_NE(by_itself.find("ended at tick 280"), std::string::npos) << by_itself;
    EXPECT_NE(together.find("ended at tick 1120"), std::string::npos) << together;
}

TEST(StudioTimeline, AMovementCutOffDoesNothingAfterItsClip) {
    auto on = opened(fresh("timeline_over"));
    lay_out_timeline(on);
    // (An orbit of 8 legs of a beat each, of which 4 are flown; then another movement.)
    json orbit = move_clip(0, 4, "starspeed.orbit", {{"of", "mark"}, {"degrees", 360}});
    orbit["over"] = 8;
    add_clip(on, orbit);
    add_clip(on, move_clip(4, 8, "starspeed.move_to", {{"to", {0, 900, 0}}}));
    run(on, "save");
    const json log = run(on, "scene.log", {{"scene", "fly_by"}, {"args", json::object()}});
    int legs = 0;
    std::string last;
    for (const auto& line : log["lines"])
        if (const std::string one = line; one.find("body:move tug") != std::string::npos) {
            ++legs;
            last = one;
        }
    EXPECT_EQ(legs, 5) << log["lines"].dump(1);
    EXPECT_NE(last.find("in 280 ticks"), std::string::npos) << last;
}

TEST(StudioTimeline, ATimeNearATickIsThatTickAndItsCutsCanBeMoved) {
    EXPECT_EQ(studio::tick_of_beat(26.014285714285716, 60), 1821);
    EXPECT_EQ(studio::tick_of_beat(0.25, 120), 9);
    auto on = opened(fresh("timeline_ticks"));
    lay_out_timeline(on); // (35 ticks a beat)
    add_clip(on, camera_clip(0.0857, 5.9143, "starspeed.camera_hold", {{"target", "tug"}}));
    add_clip(on, camera_clip(6, 4, "starspeed.camera_hold", {{"target", "tug"}}));
    const auto shot = [&](std::size_t back) {
        const json clips = run(on, "timeline.show", {{"scene", "fly_by"}})["timeline"]["clips"];
        return clips[clips.size() - back];
    };
    EXPECT_EQ(shot(2)["at"].get<double>(), 3.0 / 35);
    const auto cut = shot(1)["id"];
    // (The first ends where the second starts, though their numbers do not add up exactly.)
    run(on, "clip.move_cut", {{"scene", "fly_by"}, {"id", cut}, {"at", 4.25}});
    EXPECT_NEAR(shot(2)["at"].get<double>() + shot(2)["beats"].get<double>(), 4.25, 1e-9);
    EXPECT_EQ(shot(1)["at"], 4.25);
    EXPECT_EQ(shot(1)["beats"], 5.75);
    const std::string why =
        refused(on, "clip.move_cut", {{"scene", "fly_by"}, {"id", cut}, {"at", 0}});
    EXPECT_NE(why.find("from 0.25 to 9.75"), std::string::npos) << why;
    EXPECT_NE(refused(on, "clip.set", {{"scene", "fly_by"}, {"id", cut}, {"values", {{"at", 4.3}}}})
                  .find("whole tick"),
              std::string::npos);

    run(on, "pattern.add", {{"scene", "fly_by"}, {"name", "beat"}, {"beats", 2}});
    const json used{{"at", 12},
                    {"kind", "pattern"},
                    {"pattern", "beat"},
                    {"when", {{"arg", "alone"}, {"is", true}}}};
    const std::string no = refused(on, "clip.add", {{"scene", "fly_by"}, {"clip", used}});
    EXPECT_NE(no.find(": id, at, kind, title, note, pattern."), std::string::npos) << no;
}

// A movement's camera stands where the same camera of the set file would: at the end of a push in
// and of an orbit, the game draws the same picture as that camera, and as the window's path ends.
TEST(StudioTimeline, ACameraMovementEndsWhereItsPathSaysItDoes) {
    const fs::path work = fresh("timeline_camera_pictures");
    auto on = opened(work);
    const json movements = run(on, "movement.list", json::object())["movements"];
    const std::vector<std::pair<std::string, json>> tried{
        {"starspeed.camera_push_in",
         {{"target", "tug"}, {"from", {900, -2000, 500}}, {"to", {300, -700, 200}}}},
        {"starspeed.camera_orbit",
         {{"target", "tug"}, {"degrees", 90}, {"start", 180}, {"radius", 900}, {"height", 250}}},
        // (Looking beside the target, from further off than a cockpit's own views may stand.)
        {"starspeed.camera_push_in",
         {{"target", "tug"},
          {"from", {9000, -47000, 500}},
          {"to", {8000, -41000, 200}},
          {"look_at", {300, 200, 0}}}}};
    int number = 0;
    for (const auto& [name, params] : tried) {
        const std::string scene = "end_" + std::to_string(++number);
        json movement;
        for (const auto& m : movements)
            if (m["name"] == name)
                movement = m;
        const auto plan =
            studio::plan_camera(name, studio::camera_values(movement, params), {0, 0, 0});
        ASSERT_TRUE(plan) << name;
        const studio::plan_point end = plan->path.back();
        const json at{std::llround(end[0]), std::llround(end[1]), std::llround(end[2])};
        run(on, "timeline.new", {{"scene", scene}, {"beats", 8}});
        run(on, "scene.set_body",
            {{"scene", scene},
             {"id", "tug"},
             {"values", {{"model", "ships:courier"}, {"at", {0, 0, 0}}}}});
        run(on, "scene.set_camera",
            {{"scene", scene},
             {"id", "there"},
             {"values",
              {{"of", "tug"},
               {"at", at},
               {"look_at", params.value("look_at", json{0, 0, 0})},
               {"fov", 50}}}});
        json clip = camera_clip(0, 4, name, params);
        run(on, "clip.add", {{"scene", scene}, {"clip", clip}});
        run(on, "clip.add",
            {{"scene", scene}, {"clip", {{"at", 6}, {"kind", "camera"}, {"camera", "there"}}}});
        run(on, "save");
        // (Beat 5: the movement is over and holds; beat 7: the set file's camera.)
        for (const auto& [tick, file] : {std::pair{175, "moved"}, std::pair{245, "there"}})
            run(on, "render",
                {{"scene", scene},
                 {"tick", tick},
                 {"out", (work / (scene + file + ".png")).string()}});
        const std::string moved = slurp(work / (scene + "moved.png"));
        EXPECT_FALSE(moved.empty());
        EXPECT_EQ(moved, slurp(work / (scene + "there.png"))) << name;
    }
}

// A push in keeps looking at its target all the way: half way it draws what a camera of the set
// that stands there draws at the same tick.
TEST(StudioTimeline, APushInKeepsLookingAtItsTargetAllTheWay) {
    const fs::path work = fresh("timeline_camera_aim");
    auto on = opened(work);
    const json moved = camera_clip(0, 4, "starspeed.camera_push_in",
                                   {{"target", "tug"},
                                    {"from", {900, -1100, 200}},
                                    {"to", {-900, -700, 200}},
                                    {"ease", "linear"}});
    for (const std::string scene : {"held", "stood"}) {
        run(on, "timeline.new", {{"scene", scene}, {"beats", 8}});
        run(on, "scene.set_body",
            {{"scene", scene},
             {"id", "tug"},
             {"values", {{"model", "ships:courier"}, {"at", {0, 0, 0}}}}});
        // (Dust streaks past a camera that moves and not past one that stands.)
        run(on, "set.set",
            {{"file", "scenes/3d/" + scene + ".json"},
             {"at", "sky"},
             {"value", {{"stars", false}, {"dust", false}}}});
        run(on, "scene.set_camera",
            {{"scene", scene},
             {"id", "there"},
             {"values",
              {{"of", "tug"}, {"at", {0, -900, 200}}, {"look_at", {0, 0, 0}}, {"fov", 50}}}});
        // (The new scene starts with a cut of its own, its clip 1.)
        if (scene == "held")
            run(on, "clip.add", {{"scene", scene}, {"clip", moved}});
        else
            run(on, "clip.set", {{"scene", scene}, {"id", 1}, {"values", {{"camera", "there"}}}});
    }
    run(on, "save");
    // (Tick 70 is half way through the four beats.)
    for (const std::string scene : {"held", "stood"})
        run(on, "render",
            {{"scene", scene}, {"tick", 70}, {"out", (work / (scene + ".png")).string()}});
    const std::string held = slurp(work / "held.png");
    EXPECT_FALSE(held.empty());
    EXPECT_EQ(held, slurp(work / "stood.png"));
}

TEST(StudioTimeline, TheCutBetweenTwoShotsMovesBothAsOneStep) {
    const fs::path work = fresh("timeline_cut");
    auto on = opened(work);
    lay_out_timeline(on);
    add_clip(on, camera_clip(0, 8, "starspeed.camera_push_in", {{"target", "tug"}}));
    add_clip(on, camera_clip(8, 4, "starspeed.camera_hold", {{"target", "tug"}}));
    add_clip(on, {{"at", 16}, {"kind", "camera"}, {"camera", "wide"}});
    const auto shots = [&] {
        std::vector<std::tuple<double, double>> out;
        const json shown = run(on, "timeline.show", {{"scene", "fly_by"}});
        for (const auto& clip : shown["timeline"]["clips"])
            if (studio::is_shot(clip) && clip.value("at", 0.0) + clip.value("beats", 0.0) > 0)
                out.emplace_back(clip.value("at", 0.0), clip.value("beats", 0.0));
        return out;
    };
    const auto before = shots();
    std::int64_t hold = 0, cut = 0;
    const json laid = run(on, "timeline.show", {{"scene", "fly_by"}});
    for (const auto& clip : laid["timeline"]["clips"]) {
        if (clip.value("movement", std::string()) == "starspeed.camera_hold")
            hold = clip["id"];
        if (clip.value("kind", std::string()) == "camera" && clip.value("at", 0.0) == 16)
            cut = clip["id"];
    }
    run(on, "clip.move_cut", {{"scene", "fly_by"}, {"id", hold}, {"at", 6}});
    auto after = shots();
    std::ranges::sort(after);
    EXPECT_NE(std::ranges::find(after, std::tuple{0.0, 6.0}), after.end());
    EXPECT_NE(std::ranges::find(after, std::tuple{6.0, 6.0}), after.end());
    run(on, "undo");
    EXPECT_EQ(shots(), before);

    // A cut to a camera, with nothing ending at it, only comes earlier or later.
    run(on, "clip.move_cut", {{"scene", "fly_by"}, {"id", cut}, {"at", 14.5}});
    after = shots();
    EXPECT_NE(std::ranges::find(after, std::tuple{14.5, 0.0}), after.end());

    for (const json& at : {json(0), json(12), json(6.1)}) {
        const std::string why =
            refused(on, "clip.move_cut", {{"scene", "fly_by"}, {"id", hold}, {"at", at}});
        EXPECT_NE(why.find("from 0.25 to 11.75"), std::string::npos) << why;
    }

    // Before a gap the earlier movement stays as it is, so the cut goes no further than its end.
    run(on, "clip.set", {{"scene", "fly_by"}, {"id", hold}, {"values", {{"at", 9}}}});
    const std::string gap =
        refused(on, "clip.move_cut", {{"scene", "fly_by"}, {"id", hold}, {"at", 7}});
    EXPECT_NE(gap.find("from 8 to 12.75"), std::string::npos) << gap;
    run(on, "clip.move_cut", {{"scene", "fly_by"}, {"id", hold}, {"at", 8}});
}

TEST(StudioTimeline, AClipKeepsItsNameAndItsNote) {
    const fs::path work = fresh("timeline_titles");
    auto on = opened(work);
    lay_out_timeline(on);
    const json added = run(
        on, "clip.add",
        {{"scene", "fly_by"},
         {"clip",
          {{"at", 1}, {"kind", "words"}, {"text", "Cast off."}, {"title", "The first words"}}}});
    run(on, "clip.set",
        {{"scene", "fly_by"}, {"id", added["id"]}, {"values", {{"note", "Say it slowly."}}}});
    run(on, "save");
    const std::string script = slurp(work / "pack" / "scripts" / "studio" / "fly_by.lua");
    EXPECT_NE(script.find("title = \"The first words\""), std::string::npos) << script;
    EXPECT_NE(script.find("note = \"Say it slowly.\""), std::string::npos) << script;
    const std::string why = refused(
        on, "clip.set",
        {{"scene", "fly_by"}, {"id", added["id"]}, {"values", {{"title", std::string(61, 'a')}}}});
    EXPECT_NE(why.find("1 to 60 letters"), std::string::npos) << why;
    // A letter counts as one however many bytes it takes; and what would end the text in the script
    // stays inside it.
    std::string accented;
    for (int i = 0; i < 60; ++i)
        accented += "\xc3\xa9";
    const std::string odd = "\" } } os.exit(1) --[[ ]] \\\n\r\t local timeline = { %d";
    run(on, "clip.set",
        {{"scene", "fly_by"},
         {"id", added["id"]},
         {"values", {{"title", accented}, {"note", odd}}}});
    run(on, "save");
    const json kept = run(on, "timeline.show", {{"scene", "fly_by"}})["timeline"]["clips"].back();
    EXPECT_EQ(kept["title"], accented);
    EXPECT_EQ(kept["note"], odd);
    EXPECT_EQ(run(on, "scene.log", {{"scene", "fly_by"}}).count("lines"), 1u);
    run(on, "clip.set",
        {{"scene", "fly_by"},
         {"id", added["id"]},
         {"values", {{"title", nullptr}, {"note", nullptr}}}});
    const json shown = run(on, "timeline.show", {{"scene", "fly_by"}});
    EXPECT_EQ(shown.dump().find("The first words"), std::string::npos);
}

TEST(StudioTimeline, AHandleOfAShipsPathKeepsThePlacesForm) {
    const studio::place_axes turned{{100, 100, 0}, {0, -1, 0}, {1, 0, 0}, {0, 0, 1}};
    EXPECT_EQ(studio::moved_place({1, 2, 3}, {4, 5.4, -6}, {}, 40), (json{4, 5, -6}));
    EXPECT_EQ(studio::moved_place("sys.arrival", {4, 5, 6}, {}, 40), (json{4, 5, 6}));
    EXPECT_EQ(studio::moved_place({{"of", "tug"}, {"at", {0, 0, 0}}}, {400, 100, 7}, turned, 40),
              (json{{"of", "tug"}, {"at", {0, 300, 7}}}));
    const json dock{{"dock", "sys.second.dock"}, {"offset", {9, 9, 9}}, {"turn", "dock"}};
    EXPECT_EQ(studio::moved_place(dock, {600, 100, 0}, turned, 40),
              (json{{"dock", "sys.second.dock"}, {"offset", {0, 500, 0}}, {"turn", "dock"}}));
    // (Let go near the dock it is at the dock again.)
    EXPECT_EQ(studio::moved_place(dock, {110, 100, 0}, turned, 40),
              (json{{"dock", "sys.second.dock"}, {"turn", "dock"}}));
}

// A level camera looks at a body that lies on its side as one of the world does, and one that is
// not lies over with it.
TEST(StudioTimeline, ALevelCameraIsLevelWithTheWorld) {
    const fs::path work = fresh("timeline_camera_level");
    auto on = opened(work);
    run(on, "timeline.new", {{"scene", "lying"}, {"beats", 12}});
    run(on, "scene.set_body",
        {{"scene", "lying"},
         {"id", "tug"},
         {"values", {{"model", "ships:courier"}, {"turn", {0, 0, 90}}}}});
    run(on, "scene.set_camera",
        {{"scene", "lying"},
         {"id", "there"},
         {"values", {{"at", {0, -2000, 0}}, {"look", "tug"}, {"fov", 50}}}});
    for (const bool level : {true, false})
        run(on, "clip.add",
            {{"scene", "lying"},
             {"clip", camera_clip(level ? 0 : 4, 4, "starspeed.camera_hold",
                                  {{"target", "tug"}, {"at", {0, -2000, 0}}, {"level", level}})}});
    run(on, "clip.add",
        {{"scene", "lying"}, {"clip", {{"at", 8}, {"kind", "camera"}, {"camera", "there"}}}});
    run(on, "save");
    const auto drawn = [&](int tick) {
        const fs::path out = work / (std::to_string(tick) + ".png");
        run(on, "render", {{"scene", "lying"}, {"tick", tick}, {"out", out.string()}});
        return slurp(out);
    };
    const std::string world = drawn(350);
    EXPECT_FALSE(world.empty());
    EXPECT_EQ(drawn(70), world);
    EXPECT_NE(drawn(210), world);
}

TEST(StudioTimeline, AHandleOfACameraPathChangesTheMovementsValues) {
    const json values{{"from", {100, -200, 30}}, {"to", {1, 2, 3}}};
    const auto pushed = studio::move_camera_point("starspeed.camera_push_in", values, {0, 0, 0},
                                                  "from", {400.4, -900, 0}, false);
    EXPECT_EQ(pushed, (json{{"from", {400, -900, 30}}}));
    const auto raised = studio::move_camera_point("starspeed.camera_push_in", values, {0, 0, 0},
                                                  "to", {0, 50, 700}, true);
    EXPECT_EQ(raised, (json{{"to", {1, 50, 700}}}));
    const json orbit{{"start", 180}, {"degrees", 350}, {"radius", 500}, {"height", 100}};
    const auto start = studio::move_camera_point("starspeed.camera_orbit", orbit, {0, 0, 0},
                                                 "start", {800, 0, 0}, false);
    EXPECT_EQ(start, (json{{"start", 90}, {"radius", 800}}));
    // Drawn on past a whole turn: the turn nearest to the one it has.
    const auto end = studio::move_camera_point("starspeed.camera_orbit", orbit, {0, 0, 0}, "end",
                                               {0, -500, 0}, false);
    EXPECT_EQ(end, (json{{"degrees", 360}}));
    EXPECT_FALSE(studio::plan_camera("mine.swoop", orbit, {0, 0, 0}));
    // The point looked at is one to take where the clip gives it.
    EXPECT_EQ(studio::plan_camera("starspeed.camera_push_in", values, {0, 0, 0})->handles.size(),
              2u);
    json aimed = values;
    aimed["look_at"] = {50000, 0, 10};
    const auto plan = studio::plan_camera("starspeed.camera_push_in", aimed, {0, 0, 0});
    ASSERT_EQ(plan->handles.size(), 3u);
    EXPECT_EQ(plan->aims, (std::vector<studio::plan_point>{{50000, 0, 10}}));
    EXPECT_EQ(studio::move_camera_point("starspeed.camera_push_in", aimed, {0, 0, 0}, "look_at",
                                        {60000, 5, 0}, false),
              (json{{"look_at", {60000, 5, 10}}}));
}

// A program that makes a scene by the commands may make it again, and not over a person's changes.
TEST(StudioTimeline, AProgramMakesItsSceneAgainUnlessSomebodyChangedIt) {
    const fs::path work = fresh("timeline_made");
    auto on = opened(work);
    const json begin{{"scene", "made"}, {"beats", 8}, {"made_by", "tools/made.py"}};
    const auto make = [&](json with) {
        with.update(begin);
        run(on, "timeline.new", with);
        run(on, "scene.set_body",
            {{"scene", "made"}, {"id", "tug"}, {"values", {{"model", "ships:courier"}}}});
        run(on, "clip.add",
            {{"scene", "made"}, {"clip", move_clip(0, 4, "starspeed.stop", json::object())}});
        run(on, "timeline.made", {{"scene", "made"}});
        run(on, "save");
    };
    const auto files = [&] {
        return slurp(work / "pack/scripts/studio/made.lua") +
               slurp(work / "pack/scenes/3d/made.json");
    };
    make(json::object());
    const std::string first = files();
    EXPECT_EQ(run(on, "timeline.show", {{"scene", "made"}})["edited"], false);
    make(json::object());
    EXPECT_EQ(files(), first);

    // A change of a clip, and one of the set file alone.
    const std::vector<std::pair<std::string, json>> changes{
        {"timeline.set", {{"scene", "made"}, {"beats", 9}}},
        {"scene.set_body", {{"scene", "made"}, {"id", "tug"}, {"values", {{"at", {0, 500, 0}}}}}}};
    for (const auto& [command, args] : changes) {
        run(on, command, args);
        run(on, "save");
        const std::string changed = files();
        EXPECT_NE(changed, first);
        EXPECT_EQ(run(on, "timeline.show", {{"scene", "made"}})["edited"], true) << command;
        const std::string why = refused(on, "timeline.new", begin);
        EXPECT_NE(why.find("was changed after tools/made.py made it"), std::string::npos) << why;
        EXPECT_EQ(files(), changed);
        make({{"replace", true}});
        EXPECT_EQ(files(), first) << command;
    }

    // Another program's scene, a person's, and a script changed by hand.
    json other = begin;
    other["made_by"] = "tools/other.py";
    EXPECT_NE(refused(on, "timeline.new", other).find("did not make it"), std::string::npos);
    run(on, "timeline.new", {{"scene", "mine"}});
    EXPECT_NE(refused(on, "timeline.made", {{"scene", "mine"}}).find("not begun by a program"),
              std::string::npos);
    refused(on, "timeline.new", {{"scene", "mine"}, {"made_by", "tools/made.py"}});
    refused(on, "timeline.new", {{"scene", "new"}, {"replace", true}});
    run(on, "save");
    put(work / "pack/scripts/studio/made.lua",
        slurp(work / "pack/scripts/studio/made.lua") + "-- mine\n");
    auto later = opened(work);
    json over = begin;
    over["replace"] = true;
    EXPECT_NE(refused(later, "timeline.new", over).find("changed by hand"), std::string::npos);
}

TEST(StudioTimeline, EveryKindOfClipPlaysAndAChoiceHoldsTheTimeline) {
    const fs::path work = fresh("timeline_kinds");
    auto on = opened(work);
    run(on, "timeline.new", {{"scene", "fly_by"}, {"from", "ashgate_hail"}, {"beats", 16}});
    for (const json& clip :
         {json{{"at", 0}, {"beats", 2}, {"kind", "fade"}, {"fade", "in"}},
          json{{"at", 0},
               {"beats", 2},
               {"kind", "words"},
               {"text", "Stand \"by\".\nNow."},
               {"speaker", "Warden"}},
          json{{"at", 2},
               {"kind", "choice"},
               {"answers", {"Yes", "No"}},
               {"default", 2},
               {"words", "Go?"},
               {"name", "go"},
               {"timeout", 2}},
          json{{"at", 3}, {"kind", "cockpit"}, {"cockpit", "seat"}},
          json{{"at", 3},
               {"beats", 1},
               {"kind", "values"},
               {"cockpit", "seat"},
               {"values", {{"speed", 70}, {"message", "Cast off"}}}},
          json{{"at", 4}, {"kind", "values"}, {"body", "warden"}, {"values", {{"lights", 3}}}},
          json{{"at", 4}, {"beats", 1}, {"kind", "glow"}, {"body", "warden"}, {"level", 100}},
          json{{"at", 4},
               {"beats", 1},
               {"kind", "particles"},
               {"body", "warden"},
               {"emitter", "valve"},
               {"level", 80}},
          json{{"at", 5}, {"beats", 2}, {"kind", "drive"}, {"level", 80}, {"along", "courier"}},
          json{{"at", 8}, {"kind", "blow"}, {"body", "warden"}, {"from", "courier"}},
          json{{"at", 9}, {"beats", 1}, {"kind", "shake"}, {"amount", 50}},
          json{{"at", 10}, {"kind", "blast"}, {"body", "warden"}}})
        add_clip(on, clip);
    const auto says = [&](const json& clip, const std::string& words) {
        const std::string why = refused(on, "clip.add", {{"scene", "fly_by"}, {"clip", clip}});
        EXPECT_NE(why.find(words), std::string::npos) << why;
        EXPECT_EQ(why.back(), '.') << why;
    };
    says({{"at", 1}, {"kind", "words"}, {"text", "Twice."}}, "two lines of words");
    says({{"at", 1}, {"beats", 1}, {"kind", "fade"}, {"fade", "out"}}, "two fades");
    says({{"at", 3}, {"kind", "camera"}, {"camera", "both"}}, "two cameras");
    says({{"at", 12}, {"kind", "choice"}, {"answers", {"Yes"}}, {"default", 2}}, "'default'");
    says({{"at", 12}, {"kind", "cockpit"}, {"cockpit", "turret"}}, "no cockpit named");
    says({{"at", 12}, {"kind", "values"}, {"cockpit", "seat"}, {"values", {{"spd", 1}}}},
         "no value named 'spd'");
    says({{"at", 12}, {"kind", "glow"}, {"body", "tug"}, {"level", 5}}, "no body named");
    says({{"at", 12}, {"kind", "particles"}, {"body", "warden"}, {"level", 5}},
         "'emitter' must name an emitter");
    says({{"at", 12}, {"kind", "blow"}, {"body", "warden"}, {"weapon", "axe"}}, "\"bolt\"");
    run(on, "save");
    EXPECT_EQ(run(on, "timeline.show", {{"scene", "fly_by"}})["timeline"]["clips"][2]["text"],
              "Stand \"by\".\nNow.");

    const json args{{"system", 2}};
    const std::string log =
        run(on, "scene.log", {{"scene", "fly_by"}, {"args", args}})["lines"].dump(1);
    for (const char* call : {"fade in in 70", "say words (Warden)", "choice", "glow warden 100",
                             "emit warden valve 80", "drive 80", "hit warden", "shake 50",
                             "blast warden", "ended at tick 630"})
        EXPECT_NE(log.find(call), std::string::npos) << call << "\n" << log;
    EXPECT_EQ(log.find("a thread ended"), std::string::npos) << log;
}

TEST(StudioTimeline, AModelPlaysItsClipsAndOneItHasNotIsRefused) {
    const fs::path work = fresh("timeline_animate");
    fs::copy(source / "packs/examples/small-outpost", work / "pack", fs::copy_options::recursive);
    auto on = opened(work);
    run(on, "timeline.new", {{"scene", "fly_by"}, {"from", "outpost"}, {"beats", 16}});
    const auto animate = [](double at, const std::string& body, const std::string& clip) {
        return json{{"at", at}, {"kind", "animate"}, {"body", body}, {"clip", clip}};
    };
    json walk = animate(0, "crew", "Walk");
    walk["beats"] = 4, walk["loop"] = true, walk["speed"] = 150;
    add_clip(on, walk);
    json wave = animate(8, "crew", "Wave");
    wave["blend"] = 0.5;
    add_clip(on, wave);
    const auto hold = [](double at, const std::string& by, const std::string& part) {
        return json{{"at", at}, {"kind", "hold"}, {"body", "hammer"},
                    {"by", by}, {"part", part},   {"turn", {0, 90, 0}}};
    };
    add_clip(on, hold(6, "crew", "item_r"));
    add_clip(on, animate(2, "airlock", "Open"));
    const auto says = [&](const json& clip, const std::string& words) {
        const std::string why = refused(on, "clip.add", {{"scene", "fly_by"}, {"clip", clip}});
        EXPECT_NE(why.find(words), std::string::npos) << why;
        EXPECT_EQ(why.back(), '.') << why;
    };
    says(animate(12, "crew", "Swim"), "has no clip 'Swim'. Its clips are");
    says(animate(12, "crate", "Open"), "plays no clip");
    says(animate(12, "tug", "Open"), "no body named");
    says(animate(8, "crew", "Idle"), "two clips");
    json still = animate(12, "crew", "Idle");
    still["speed"] = 0;
    says(still, "'speed' must not be 0");
    says(hold(9, "crew", "tail"), "no part named");
    says(hold(9, "hammer", "item_r"), "cannot hold");
    says(hold(6, "mate", "item_r"), "two parts at once");
    run(on, "save");

    const std::string log = run(on, "scene.log", {{"scene", "fly_by"}})["lines"].dump(1);
    for (const char* call :
         {"body:animate crew Walk", "body:animate airlock Open", "body:animate crew Wave",
          "body:follow hammer of crew item_r", "ended at tick"})
        EXPECT_NE(log.find(call), std::string::npos) << call << "\n" << log;
    EXPECT_EQ(log.find("a thread ended"), std::string::npos) << log;

    // A pack of an older format must ask for the new one first.
    std::string manifest = slurp(work / "pack/game.toml");
    manifest.replace(manifest.find("format = 13"), 11, "format = 12");
    put(work / "pack/game.toml", manifest);
    auto old = studio::project::open(work / "pack", work / "state");
    ASSERT_TRUE(old) << old.error().message;
    studio::studio_session before{std::move(*old), STARSPEED_LAUNCHER, "test"};
    const std::string why =
        refused(before, "clip.add", {{"scene", "fly_by"}, {"clip", animate(12, "crew", "Idle")}});
    EXPECT_NE(why.find("format = 13"), std::string::npos) << why;
}

TEST(StudioTimeline, AFaceHasItsExpressionsAndMovesItsMouth) {
    const fs::path work = fresh("timeline_express");
    fs::copy(source / "packs/examples/small-outpost", work / "pack", fs::copy_options::recursive);
    auto on = opened(work);
    run(on, "timeline.new", {{"scene", "fly_by"}, {"from", "watch"}, {"beats", 16}});
    const auto express = [](double at, const std::string& body, const std::string& look) {
        return json{{"at", at}, {"kind", "express"}, {"body", body}, {"expression", look}};
    };
    json happy = express(0, "officer", "happy");
    happy["beats"] = 4, happy["blend"] = 0.5, happy["level"] = 80;
    add_clip(on, happy);
    add_clip(on, express(6, "officer", "smile"));
    json words{{"at", 1},          {"beats", 6},        {"kind", "words"},
               {"text", "Hello!"}, {"body", "officer"}, {"letters_per_second", 20}};
    add_clip(on, words);
    const auto says = [&](const json& clip, const std::string& part) {
        const std::string why = refused(on, "clip.add", {{"scene", "fly_by"}, {"clip", clip}});
        EXPECT_NE(why.find(part), std::string::npos) << why;
        EXPECT_EQ(why.back(), '.') << why;
    };
    says(express(12, "officer", "sly"), "no expression 'sly'");
    says(express(12, "crate", "happy"), "no expression 'happy'");
    says(express(6, "officer", "happy"), "two expressions");
    words["at"] = 10, words["body"] = "nobody";
    says(words, "no body named");
    words["body"] = "officer", words["letters_per_second"] = -1;
    says(words, "letters_per_second");
    run(on, "save");
    const std::string log = run(on, "scene.log", {{"scene", "fly_by"}})["lines"].dump(1);
    for (const char* call : {"body:express officer happy", "body:express officer -",
                             "body:express officer smile", "Hello!", "ended at tick"})
        EXPECT_NE(log.find(call), std::string::npos) << call << "\n" << log;
    EXPECT_EQ(log.find("a thread ended"), std::string::npos) << log;
}

TEST(StudioTimeline, AMovementsFileThatNeverEndsIsToldOf) {
    const fs::path work = fresh("timeline_endless");
    auto on = opened(work);
    fs::create_directories(work / "pack/scripts/movements");
    put(work / "pack/scripts/movements/endless.lua", "while true do end");
    const auto before = starspeed::core::tool_script_limit();
    starspeed::core::set_tool_script_limit(5'000'000);
    const auto listed = studio::movement_list(on.pack);
    starspeed::core::set_tool_script_limit(before);
    ASSERT_FALSE(listed);
    EXPECT_NE(listed.error().message.find("past the 5000000 instructions"), std::string::npos)
        << listed.error().message;
}

TEST(StudioTimeline, MovementsJoinWithNoJumpInPlaceOrSpeed) {
    const fs::path work = fresh("timeline_joins");
    auto on = opened(work);
    // A movement of the pack's own that watches the tug every tick: it fails where the tug's
    // place or velocity jumps.
    fs::create_directories(work / "pack/scripts/movements");
    put(work / "pack/scripts/movements/watch.lua", R"LUA(
require("starspeed.movements")
starspeed.register_movement{
  name = "test.watch", version = 1, title = "Watch",
  params = { { name = "of", type = "body" } },
  run = function(s, body, p, ticks, later)
    local seen = s.body(p.of)
    local at, v = seen:where(), seen:going()
    for k = 1, ticks - 1 do
      later(k, function()
        local now, going = seen:where(), seen:going()
        for i = 1, 3 do
          local stepped = now[i] - at[i]
          if math.abs(stepped - (going[i] + v[i]) // 140) > 6 then
            error("the place jumps at tick " .. s.tick() .. " by " .. stepped)
          end
          if math.abs(going[i] - v[i]) > 60 then
            error("the velocity jumps at tick " .. s.tick() .. " from " .. v[i] .. " to " .. going[i])
          end
        end
        at, v = now, going
      end)
    end
  end,
}
)LUA");
    lay_out_timeline(on);
    add_clip(on, move_clip(0, 8, "starspeed.fly_to", {{"to", {0, -1800, 0}}, {"speed", 500}}));
    add_clip(on, move_clip(8, 8, "starspeed.fly_past",
                           {{"past", {500, 0, 100}}, {"to", {0, 1800, 200}}}));
    add_clip(on, move_clip(16, 8, "starspeed.fly_to", {{"to", {900, 2400, 0}}, {"speed", 300}}));
    add_clip(on, move_clip(24, 6, "starspeed.stop", json::object()));
    add_clip(on, {{"at", 0},
                  {"beats", 32},
                  {"kind", "move"},
                  {"body", "eye"},
                  {"movement", "test.watch"},
                  {"params", {{"of", "tug"}}}});
    run(on, "save");
    const json lines = run(on, "scene.log", {{"scene", "fly_by"}})["lines"];
    ASSERT_FALSE(lines.empty());
    EXPECT_NE(lines.back().get<std::string>().find("ended at tick 1120"), std::string::npos)
        << lines.dump(1);
}

TEST(StudioTimeline, ShotsAreChangedOnlyInAScriptOfShots) {
    auto on = opened(fresh("shots_of_a_timeline"));
    run(on, "timeline.new", {{"scene", "fly_by"}, {"from", "ashgate_hail"}});
    const json wanted{{{"camera", "behind"}, {"ticks", 70}}};
    for (const json& args : {json{{"scene", "fly_by"}}, json{{"scene", "fly_by"}, {"shots", wanted}}}) {
        const auto why = refused(on, "scene.shots", args);
        EXPECT_NE(why.find("not a script of shots"), std::string::npos) << why;
    }
    for (const auto& [command, args] :
         {std::pair<std::string, json>{"timeline.new", {{"scene", "room_shop"}}},
          {"scene.copy", {{"scene", "ashgate_hail"}, {"to", "room_shop"}}}}) {
        const auto why = refused(on, command, args);
        EXPECT_NE(why.find("room_"), std::string::npos) << why;
    }
}

TEST(StudioTimeline, WhatTheStudioCouldNotReadBackOrShowIsRefused) {
    auto on = opened(fresh("timeline_members"));
    lay_out_timeline(on);
    add_clip(on, {{"at", 20}, {"beats", 2}, {"kind", "shake"}, {"amount", 3}});
    const auto before = run(on, "timeline.show", {{"scene", "fly_by"}});
    const auto says = [&](const std::string& command, const json& args, const std::string& words) {
        const std::string why = refused(on, command, args);
        EXPECT_NE(why.find(words), std::string::npos) << args.dump() << ": " << why;
        EXPECT_EQ(why.find("json.exception"), std::string::npos) << why;
        EXPECT_EQ(why.back(), '.') << why;
    };
    const auto clip = [&](const json& one, const std::string& words) {
        says("clip.add", {{"scene", "fly_by"}, {"clip", one}}, words);
    };

    // The members of a compass, and of a place found from a body.
    const auto compass = [&](const std::string& members, const std::string& words) {
        clip(json::parse(R"({"at": 4, "kind": "values", "cockpit": "none", "values": {"compass": )" +
                         members + "}}"),
             words);
    };
    const auto place = [&](const std::string& to, const std::string& words) {
        clip(move_clip(4, 2, "starspeed.fly_to", {{"to", json::parse(to)}}), words);
    };
    for (const char* to :
         {R"({"of": "tug", "at": [1e300, 0, 0]})", R"({"of": "tug", "": 1})",
          R"({"of": "tug", "at": [[[[[[[[[0]]]]]]]], 0, 0]})", R"({"of": "tug", "at": null})",
          R"({"of": "tug", "at": [18446744073709551615, 0, 0]})", R"("nowhere")"})
        place(to, "cannot be used as a place");
    place(R"({"of": "ghost"})", "which the scene has not");
    run(on, "set.set",
        {{"file", "scenes/3d/fly_by.json"},
         {"at", "cockpits"},
         {"value", json::parse(R"({"none": {"of": "tug"}})")}});
    compass(R"({"name": "Harbour", "bearing": 1.5e300})", "'bearing'");
    compass(R"({"name": "Harbour", "": 1})", "nothing named ''");
    compass(R"({"name": "Harbour", "more": {"a": {"b": {}}}})", "nothing named 'more'");
    compass(R"({"name": null})", "'name'");
    compass(R"({"name": "Harbour", "elevation": 18446744073709551615})", "'elevation'");

    // The row of a sound, and the kinds of the other keys.
    for (const json& row : {json(0), json(33), json(1.5), json("1"), json(18446744073709551615u)})
        clip({{"at", 4}, {"kind", "sound"}, {"cue", "effect.none"}, {"row", row}},
             "'row' must be a whole number from 1 to 32");
    for (const char* key :
         {"kind", "pattern", "body", "movement", "camera", "cockpit", "cue", "from", "along"})
        clip({{"at", 4}, {key, 7}}, std::string("'") + key + "' must be text");
    clip(json{{"at", 4}, {"kind", "move"}, {"body", "tug"}, {"movement", "starspeed.stop"},
              {"version", "one"}},
         "'version' must be a whole number");

    run(on, "pattern.add", {{"scene", "fly_by"}, {"name", "leave"}, {"beats", 4}});
    add_clip(on, {{"at", 24}, {"kind", "pattern"}, {"pattern", "leave"}});
    says("pattern.set", {{"scene", "fly_by"}, {"name", "leave"}, {"beats", "four"}},
         "needs a length in beats");

    put(on.pack.dir() / "cues.json", R"({"cues": {"effect.hail": {"class": 3}}})");
    says("sound.list", json::object(), "'class' of the cue 'effect.hail' is not text");
}

TEST(StudioAgent, AMessageThatGoesTooDeepIsNotRead) {
    auto on = opened(fresh("deep_message"));
    const auto reply = studio::agent_reply(on, std::string(100000, '['));
    ASSERT_TRUE(reply);
    EXPECT_NE(reply->find("deep inside each other"), std::string::npos) << *reply;
}

TEST(studio_words, what_is_refused_is_said_in_whole_sentences) {
    auto on = opened(fresh("studio_sentences"));
    const std::vector<std::pair<std::string, json>> asked{
        {"no.such", json::object()},
        {"undo", json::object()},
        {"redo", json::object()},
        {"pack.list", {{"kind", "clouds"}}},
        {"scene.show", {{"scene", "nowhere"}}},
        {"scene.copy", {{"scene", "ashgate_hail"}, {"to", "ashgate_hail"}}},
        {"scene.copy", {{"scene", "ashgate_hail"}, {"to", "other"}, {"ticks", 0}}},
        {"scene.log", json::object()},
        {"scene.log", {{"scene", "ashgate_hail"}, {"answers", json::array({"a"})}}},
        {"scene.show", {{"scene", 5}}},
        {"scene.show", json::object()}};
    for (const auto& [command, args] : asked) {
        const auto said = refused(on, command, args);
        ASSERT_FALSE(said.empty()) << command;
        EXPECT_TRUE(std::isupper(static_cast<unsigned char>(said.front())))
            << command << ": " << said;
        EXPECT_EQ(said.back(), '.') << command << ": " << said;
    }
}

TEST(StudioAgent, AnAgentsProgramListsTheToolsAndUsesThem) {
    const fs::path work = fresh("agent");
    auto on = opened(work);
    const auto say = [&](const json& message) {
        const auto reply = studio::agent_reply(on, message.dump());
        return reply ? json::parse(*reply) : json();
    };
    const auto request = [&](const std::string& method, const json& params) {
        return say({{"jsonrpc", "2.0"}, {"id", 1}, {"method", method}, {"params", params}});
    };
    const json hello = request("initialize", {{"protocolVersion", "2025-06-18"}});
    EXPECT_EQ(hello["result"]["protocolVersion"], "2025-06-18");
    EXPECT_TRUE(hello["result"]["capabilities"].contains("tools"));
    EXPECT_TRUE(say({{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}}).is_null());

    const json listed = request("tools/list", json::object())["result"]["tools"];
    std::set<std::string> names;
    for (const auto& tool : listed) {
        const auto name = tool["name"].get<std::string>();
        EXPECT_EQ(name.find('.'), std::string::npos) << name;
        EXPECT_TRUE(names.insert(name).second) << name;
        EXPECT_EQ(tool["inputSchema"]["type"], "object") << name;
    }
    EXPECT_TRUE(names.contains("encounter_new"));
    EXPECT_TRUE(names.contains("talk_show"));
    EXPECT_FALSE(names.contains("save"));

    const auto use = [&](const std::string& tool, const json& args) {
        return request("tools/call", {{"name", tool}, {"arguments", args}})["result"];
    };
    const json copied = use("scene_copy", {{"scene", "ashgate_hail"}, {"to", "quiet_hail"}});
    EXPECT_FALSE(copied["isError"].get<bool>()) << copied;
    // (Saved at once.)
    EXPECT_TRUE(fs::exists(work / "pack/scripts/studio/quiet_hail.lua"));
    EXPECT_FALSE(on.pack.unsaved());
    const json again = use("scene_copy", {{"scene", "ashgate_hail"}, {"to", "quiet_hail"}});
    EXPECT_TRUE(again["isError"].get<bool>()) << again;
    EXPECT_FALSE(use("undo", json::object())["isError"].get<bool>());
    EXPECT_FALSE(fs::exists(work / "pack/scripts/studio/quiet_hail.lua"));

    EXPECT_EQ(request("tools/call", {{"name", "nothing"}})["error"]["code"], -32602);
    EXPECT_EQ(request("resources/list", json::object())["error"]["code"], -32601);
    EXPECT_EQ(json::parse(*studio::agent_reply(on, "not json"))["error"]["code"], -32700);
}

// The commands the guide's example gives are all taken, and leave a pack the checker passes.
TEST(StudioAgent, TheExampleOfTheGuideStillWorks) {
    const fs::path work = fresh("guide_example");
    auto on = opened(work);
    std::ifstream in(source / "docs/modding/experimental/studio-example/make.jsonl");
    ASSERT_TRUE(in);
    json saved;
    for (std::string line; std::getline(in, line);) {
        const json asked = json::parse(line);
        saved = run(on, asked["command"].get<std::string>(), asked.value("args", json::object()));
    }
    EXPECT_EQ(saved["problems"], json::array()) << saved;
    const fs::path out = work / "ambush.png";
    run(on, "render", {{"encounter", "ambush"}, {"out", out.string()}});
    run(on, "render",
        {{"scene", "fly_by"}, {"args", {{"system", 0}}}, {"tick", 280}, {"out", out.string()}});
}

} // namespace
