// starspeed-studio's rooms: what it may change and what it only reads, the script it writes for a
// room, and that the game plays what it wrote.

#include "studio/core/commands.h"
#include "studio/core/room_model.h"
#include "temp_root.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <string>

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

const fs::path source = STARSPEED_SOURCE_DIR;

std::string slurp(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::map<std::string, std::string> everything_in(const fs::path& dir) {
    std::map<std::string, std::string> out;
    for (const auto& entry : fs::recursive_directory_iterator(dir))
        if (entry.is_regular_file())
            out[entry.path().lexically_relative(dir).generic_string()] = slurp(entry.path());
    return out;
}

/// A session on a copy of the pack at `from`, in a folder of its own.
studio::studio_session copy_of(const std::string& name, const std::string& from) {
    const fs::path work = starspeed::test_files::temp_root() / ("studio_room_" + name);
    fs::remove_all(work);
    fs::create_directories(work);
    fs::copy(source / from, work / "pack", fs::copy_options::recursive);
    auto made = studio::project::open(work / "pack", work / "state");
    EXPECT_TRUE(made) << made.error().message;
    return {std::move(*made), STARSPEED_LAUNCHER, "test"};
}

json run(studio::studio_session& on, const std::string& command, const json& args) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_TRUE(done) << command << ": " << done.error().message;
    return done ? *done : json();
}

std::string refused(studio::studio_session& on, const std::string& command, const json& args) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_FALSE(done) << command << " was not refused";
    return done ? std::string() : done.error().message;
}

json words(const std::string& text) {
    return json::array({{{"do", "say"}, {"text", text}}});
}

/// Whether every screen of the pack can be made, each room played down its branches.
bool walks(const studio::studio_session& on) {
    const std::string line = std::string("\"") + STARSPEED_LAUNCHER + "\" --data \"" +
                             on.pack.dir().string() + "\" --walk";
    return std::system(line.c_str()) == 0;
}

TEST(StudioRooms, EveryShippedRoomIsReadAndLeftAsItWas) {
    int rooms = 0;
    for (const char* pack :
         {"packs/examples/small-rooms", "packs/examples/small-trade", "games/long_ebb"}) {
        auto on = copy_of("unchanged" + std::to_string(rooms), pack);
        const auto before = everything_in(on.pack.dir());
        const auto list = run(on, "pack.list", {{"kind", "rooms"}});
        for (const auto& one : list["rooms"]) {
            const auto info = run(on, "room.info", {{"room", one}});
            EXPECT_FALSE(info["things"].empty()) << one;
            ++rooms;
        }
        run(on, "save", json::object());
        EXPECT_EQ(everything_in(on.pack.dir()), before) << pack;
    }
    EXPECT_GE(rooms, 5);
}

TEST(StudioRooms, AGeneratedRoomIsLeftAloneAndTakesNewThingsInAScript) {
    auto on = copy_of("bridge", "games/long_ebb");
    const std::string set = slurp(on.pack.dir() / "rooms/bridge.json");
    EXPECT_EQ(run(on, "room.info", {{"room", "bridge"}})["made_by"], "tools/bridge_room.py");
    EXPECT_NE(refused(on, "room.set_thing",
                      {{"room", "bridge"}, {"id", "chart"}, {"values", {{"name", "x"}}}})
                  .find("tools/bridge_room.py"),
              std::string::npos);
    refused(on, "set.set", {{"file", "rooms/bridge.json"}, {"at", "outline"}, {"value", true}});
    run(on, "room.set_thing", json::parse(R"({"room": "bridge", "id": "brass_lamp",
        "values": {"name": "A brass lamp", "area": {"box": [1050, 800, 90, 90]},
                   "walk_to": [1010, 900]}})"));
    run(on, "room.click", {{"room", "bridge"}, {"id", "brass_lamp"}, {"steps", words("Lit.")}});
    run(on, "save", json::object());
    EXPECT_EQ(slurp(on.pack.dir() / "rooms/bridge.json"), set);
    const auto script = slurp(on.pack.dir() / "scripts/studio/room_bridge.lua");
    EXPECT_EQ(studio::owner_of(script), studio::script_owner::studio);
    EXPECT_NE(script.find("ss.room_add(\"bridge\""), std::string::npos) << script;

    // (The click says its words, so the picture after it is not the picture without it.)
    const fs::path out = on.pack.dir().parent_path();
    run(on, "room.try", {{"room", "bridge"}, {"out", (out / "still.png").string()}, {"tick", 420}});
    run(on, "room.try",
        {{"room", "bridge"}, {"id", "brass_lamp"}, {"out", (out / "clicked.png").string()}});
    EXPECT_NE(slurp(out / "still.png"), slurp(out / "clicked.png"));
}

TEST(StudioRooms, ARoomOfTiledIsCopiedAndTheCopyIsPlayed) {
    auto on = copy_of("chandlery", "packs/examples/small-rooms");
    const auto before = everything_in(on.pack.dir());
    refused(on, "room.set", {{"room", "chandlery"}, {"values", {{"outline", false}}}});
    run(on, "room.copy", {{"room", "chandlery"}, {"to", "back_shop"}});
    run(on, "room.set_thing", json::parse(R"({"room": "back_shop", "id": "crate",
        "values": {"name": "A crate", "area": {"box": [120, 260, 40, 30]}}})"));
    EXPECT_NE(refused(on, "room.click", json::parse(R"({"room": "back_shop", "id": "crate",
        "steps": [{"do": "dance"}]})"))
                  .find("say"),
              std::string::npos);
    run(on, "room.click", json::parse(R"({"room": "back_shop", "id": "crate", "steps": [
        {"do": "say", "text": "Rope."},
        {"do": "state", "of": "clock", "state": "running"},
        {"do": "set", "var": "used", "to": 1},
        {"do": "say", "text": "Day.", "if": {"var": "mod.small-rooms.key", "is": 1}}]})"));
    run(on, "room.triggers", json::parse(R"({"room": "back_shop", "triggers": [
        {"when": "enter", "first": true, "steps": [{"do": "say", "text": "In."}]},
        {"when": "every", "ticks": 100, "steps": [{"do": "say", "text": "Tick."}]}]})"));
    run(on, "room.set", {{"room", "back_shop"}, {"values", {{"outline", false}}}});
    run(on, "save", json::object());
    EXPECT_TRUE(walks(on));
    const auto info = run(on, "room.info", {{"room", "back_shop"}});
    EXPECT_EQ(info["clicks"]["crate"].size(), 4u);
    EXPECT_EQ(info["set"]["outline"], false);

    // (A script changed by hand is only read.)
    const fs::path script = on.pack.dir() / "scripts/studio/room_back_shop.lua";
    const std::string written = slurp(script);
    std::ofstream(script, std::ios::binary | std::ios::app) << "-- mine\n";
    EXPECT_NE(
        refused(on, "room.click", {{"room", "back_shop"}, {"id", "crate"}, {"steps", words("No.")}})
            .find("changed by hand"),
        std::string::npos);
    std::ofstream(script, std::ios::binary | std::ios::trunc) << written;
    for (int i = 0; i < 5; ++i)
        run(on, "undo", json::object());
    EXPECT_EQ(everything_in(on.pack.dir()), before);
}

} // namespace
