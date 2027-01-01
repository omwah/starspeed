// starspeed-studio's rooms: what it may change and what it only reads, the script it writes for a
// room, and that the game plays what it wrote.

#include "content/content.h"
#include "core/sha256.h"
#include "formats/modern/png.h"
#include "studio/core/commands.h"
#include "studio/core/held_game.h"
#include "studio/core/ownership.h"
#include "studio/core/pack_lists.h"
#include "studio/core/room_model.h"
#include "temp_root.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <map>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

const fs::path source = STARSPEED_SOURCE_DIR;

std::string slurp(const fs::path& path) {
    return starspeed::test_files::read_whole(path);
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
#ifdef _WIN32
    // The command interpreter takes off a line's first and last quotes, so give it a pair to take.
    return std::system(("\"" + line + "\"").c_str()) == 0;
#else
    return std::system(line.c_str()) == 0;
#endif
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

TEST(StudioRooms, ARoomIsMadeOnAPictureInFullColourAndShownInItsColours) {
    auto on = copy_of("full_colour", "packs/examples/small-rooms");
    namespace content = starspeed::content;
    content::image painted{640, 360, content::pixel_format::rgba8, {}, {}};
    for (int y = 0; y < 360; ++y)
        for (int x = 0; x < 640; ++x)
            painted.pixels.insert(painted.pixels.end(),
                                  {static_cast<std::uint8_t>(x * 255 / 639),
                                   static_cast<std::uint8_t>(y * 255 / 359),
                                   static_cast<std::uint8_t>((x + y) & 0xFF), 255});
    const auto file = starspeed::formats::encode_png(painted);
    ASSERT_TRUE(file);
    std::ofstream(on.pack.dir() / "pictures/painted.png", std::ios::binary)
        .write(reinterpret_cast<const char*>(file->data()),
               static_cast<std::streamsize>(file->size()));
    run(on, "room.new", {{"room", "studio_room"}, {"backdrop", "painted"}});
    const fs::path out = on.pack.dir().parent_path() / "full.png";
    run(on, "room.try", {{"room", "studio_room"}, {"out", out.string()}});
    const auto bytes = slurp(out);
    const auto seen = starspeed::formats::decode_png(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()));
    ASSERT_TRUE(seen) << seen.error().message;
    ASSERT_EQ(seen->format, content::pixel_format::rgba8);
    const int k = seen->width / painted.width;
    ASSERT_GE(k, 1);
    std::size_t same = 0;
    for (std::size_t y = 0; y < 360; ++y)
        for (std::size_t x = 0; x < 640; ++x) {
            const auto* a = &painted.pixels[(y * 640 + x) * 4];
            const auto* b = &seen->pixels[(y * static_cast<std::size_t>(seen->width) + x) *
                                          static_cast<std::size_t>(k) * 4];
            same += std::equal(a, a + 3, b);
        }
    EXPECT_GT(same, 640u * 360 * 95 / 100);
}

/// A copy of small-trade whose script registers its rooms through a function that is given the
/// name.
studio::studio_session registered_by_a_function(const std::string& name) {
    auto on = copy_of(name, "packs/examples/small-trade");
    const auto path = on.pack.dir() / "scripts/wheel.lua";
    auto script = slurp(path);
    const std::string call = "ss.room(\"lamp_wheel\", ";
    const auto at = script.find(call);
    EXPECT_NE(at, std::string::npos);
    script.replace(at, call.size(),
                   "local function open_up(name, ...)\n  ss.room(name, ...)\nend\n"
                   "open_up(\"annex\", { set = false }, function(r) end)\n"
                   "open_up(\"lamp_wheel\", ");
    std::ofstream(path, std::ios::binary) << script;
    return on;
}

TEST(StudioRooms, ARoomThatAFunctionRegistersIsAddedToAndNotRegisteredAgain) {
    auto on = registered_by_a_function("by_function");
    const auto info = run(on, "room.info", {{"room", "lamp_wheel"}});
    EXPECT_EQ(info["script"]["hand"], "scripts/wheel.lua");
    EXPECT_NE(refused(on, "room.new", {{"room", "annex"}, {"backdrop", "none"}})
                  .find("already registers"),
              std::string::npos);
    // (Also where a script of the studio's is there that registers it a second time, which keeps
    // the game's own script from loading.)
    const auto own = on.pack.dir() / studio::room_script_path("lamp_wheel");
    fs::create_directories(own.parent_path());
    std::ofstream(own, std::ios::binary)
        << studio::room_script("lamp_wheel", json::object(), false, {}, false);
    EXPECT_FALSE(studio::read_game(on.pack));
    run(on, "room.click", {{"room", "lamp_wheel"}, {"id", "wheel"}, {"steps", words("It turns.")}});
    run(on, "save", json::object());
    EXPECT_NE(slurp(own).find("ss.room_add(\"lamp_wheel\""), std::string::npos) << slurp(own);
    const auto game = studio::read_game(on.pack);
    EXPECT_TRUE(game) << game.error().message;
}

TEST(StudioRooms, NoScriptIsWrittenWhereItCannotBeToldWhoRegistersTheRoom) {
    auto on = registered_by_a_function("unsure");
    std::ofstream(on.pack.dir() / "scripts/wheel.lua", std::ios::binary | std::ios::app)
        << "\nerror(\"the lamp is out\")\n";
    const auto why = refused(
        on, "room.click", {{"room", "lamp_wheel"}, {"id", "wheel"}, {"steps", words("It turns.")}});
    EXPECT_NE(why.find("the lamp is out"), std::string::npos) << why;
    EXPECT_FALSE(on.pack.unsaved());
}

std::string sum_of(const std::string& text) {
    return starspeed::core::sha256_hex(starspeed::core::byte_view(
        reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}

TEST(StudioRooms, AChangeOfARoomOrATalkBringsTheLedgersChecksumsUpToDate) {
    auto on = copy_of("ledger", "packs/examples/small-trade");
    const auto dir = on.pack.dir();
    const auto list = [&](const std::vector<std::pair<std::string, std::string>>& files) {
        std::ofstream out(dir / "ASSETS.toml", std::ios::binary);
        for (const auto& [path, sum] : files)
            out << "[[file]]\npath = \"" << path << "\"\nsha256 = \"" << sum << "\"\n\n";
    };
    const std::string room = "rooms/lamp_wheel.json", talk = "words/quayfolk.json";
    list({{room, sum_of(slurp(dir / room))}, {talk, sum_of(slurp(dir / talk))}});
    const auto before = everything_in(dir);
    const json outline{{"room", "lamp_wheel"}, {"values", {{"outline", false}}}};
    const json line{{"talk", "quayfolk"}, {"state", "first"}, {"text", "Mind the step."}};

    auto done = run(on, "room.set", outline);
    EXPECT_NE(done["says"].dump().find("The checksum of " + room), std::string::npos) << done;
    done = run(on, "talk.set_words", line);
    EXPECT_NE(done["says"].dump().find("The checksum of " + talk), std::string::npos) << done;
    run(on, "save", json::object());
    const auto ledger = slurp(dir / "ASSETS.toml");
    for (const auto& file : {room, talk}) {
        EXPECT_NE(slurp(dir / file), before.at(file)) << file;
        EXPECT_EQ(studio::checksum_in(ledger, file), sum_of(slurp(dir / file))) << file;
    }
    run(on, "undo", json::object());
    run(on, "undo", json::object());
    EXPECT_EQ(everything_in(dir), before);

    // One that was wrong before is left and told of, and a ledger that a tool writes is the tool's.
    list({{room, std::string(64, '0')}});
    done = run(on, "room.set", outline);
    EXPECT_NE(done["says"].dump().find("wrong before this change"), std::string::npos) << done;
    EXPECT_EQ(done["changed"], json::array({room}));
    run(on, "discard", json::object());
    list({{room, sum_of(slurp(dir / room))}});
    fs::create_directories(dir / "tools");
    std::ofstream(dir / "tools/made_files.json", std::ios::binary)
        << R"({"tools": [{"run": "python3 tools/list.py", "writes": ["ASSETS.toml"], "reads": []}]})";
    done = run(on, "room.set", outline);
    EXPECT_NE(done["says"].dump().find("python3 tools/list.py"), std::string::npos) << done;
    EXPECT_EQ(done["changed"], json::array({room}));
}

TEST(StudioRooms, AStudioScriptThatIsNoRoomsIsNotWrittenOver) {
    auto on = copy_of("no_data", "packs/examples/small-rooms");
    const fs::path script = on.pack.dir() / "scripts/studio/room_chandlery.lua";
    fs::create_directories(script.parent_path());
    // (The studio's own first line, and no line of data: as a scene named room_chandlery.)
    const std::string other = studio::owned_script("local a = \"-- data: {}\"\n");
    std::ofstream(script, std::ios::binary) << other;
    for (const char* command : {"room.info", "room.triggers"}) {
        const auto why = refused(on, command, {{"room", "chandlery"}});
        EXPECT_NE(why.find("-- data:"), std::string::npos) << why;
    }
    EXPECT_EQ(slurp(script), other);
}

TEST(StudioRooms, TwoFirstTriggersBothHappenAndWhatStepsNameIsNotRemoved) {
    auto on = copy_of("triggers", "packs/examples/small-rooms");
    run(on, "room.copy", {{"room", "chandlery"}, {"to", "back_shop"}});
    run(on, "room.set_thing", json::parse(R"({"room": "back_shop", "id": "crate",
        "values": {"name": "A crate", "area": {"box": [120, 260, 40, 30]}}})"));
    run(on, "room.set_thing", json::parse(R"({"room": "back_shop", "id": "keg",
        "values": {"name": "A keg", "area": {"box": [200, 260, 40, 30]}}})"));
    run(on, "room.triggers", json::parse(R"({"room": "back_shop", "triggers": [
        {"when": "enter", "first": true, "steps": [{"do": "say", "text": "One."}]},
        {"when": "enter", "first": true, "steps": [{"do": "hide", "of": "crate"}]}]})"));
    run(on, "save", json::object());
    const std::string script = slurp(on.pack.dir() / "scripts/studio/room_back_shop.lua");
    // (Whether the entry is new is asked once, before either marks it.)
    const auto asked = script.find("local unseen_any = ");
    ASSERT_NE(asked, std::string::npos) << script;
    EXPECT_EQ(script.find("local unseen_any = ", asked + 1), std::string::npos) << script;
    EXPECT_NE(script.find("and unseen_any then"), script.rfind("and unseen_any then")) << script;

    EXPECT_TRUE(walks(on));

    auto why = refused(on, "room.remove_thing", {{"room", "back_shop"}, {"id", "crate"}});
    EXPECT_NE(why.find("trigger 2"), std::string::npos) << why;
    run(on, "room.click", json::parse(R"({"room": "back_shop", "id": "keg",
        "steps": [{"do": "show", "of": "crate"}]})"));
    run(on, "room.triggers", {{"room", "back_shop"}, {"triggers", json::array()}});
    why = refused(on, "room.remove_thing", {{"room", "back_shop"}, {"id", "crate"}});
    EXPECT_NE(why.find("click on 'keg'"), std::string::npos) << why;
    // (What only the removed thing's own click named goes with it.)
    run(on, "room.remove_thing", {{"room", "back_shop"}, {"id", "keg"}});
    run(on, "room.remove_thing", {{"room", "back_shop"}, {"id", "crate"}});
    run(on, "save", json::object());
    EXPECT_TRUE(walks(on));
}

TEST(StudioRooms, TwoTalksWithTheSameThingAreBothKept) {
    auto on = copy_of("two_talks", "packs/examples/small-rooms");
    run(on, "room.copy", {{"room", "chandlery"}, {"to", "back_shop"}});
    run(on, "room.set_thing", json::parse(R"({"room": "back_shop", "id": "crate",
        "values": {"name": "A crate", "area": {"box": [120, 260, 40, 30]}}})"));
    run(on, "room.click", json::parse(R"({"room": "back_shop", "id": "crate", "steps": [
        {"do": "talk", "with": "crate", "talk": "first"},
        {"do": "talk", "with": "crate", "talk": "second"},
        {"do": "talk", "with": "crate", "talk": "first"}]})"));
    run(on, "save", json::object());
    const std::string script = slurp(on.pack.dir() / "scripts/studio/room_back_shop.lua");
    EXPECT_NE(script.find(R"(["crate"] = { by = "crate", talk = "first" })"), std::string::npos)
        << script;
    EXPECT_NE(script.find(R"(["talk_2"] = { by = "crate", talk = "second" })"), std::string::npos)
        << script;
    const auto first = script.find("r.talk(\"crate\")");
    const auto second = script.find("r.talk(\"talk_2\")");
    ASSERT_NE(first, std::string::npos) << script;
    ASSERT_NE(second, std::string::npos) << script;
    EXPECT_LT(first, second);
    EXPECT_NE(script.find("r.talk(\"crate\")", second), std::string::npos) << script;
    for (const char* steps :
         {R"([{"do": "talk", "with": "crate"}])",
          R"([{"do": "talk", "with": "crate", "talk": "first", "species": 2}])"})
        refused(on, "room.click",
                {{"room", "back_shop"}, {"id", "crate"}, {"steps", json::parse(steps)}});
}

/// A copy of small-rooms that asks for the format `format`, with the room back_shop of the
/// studio's, and a crate to click in it.
studio::studio_session with_back_shop(const std::string& name, const std::string& format = "13") {
    auto on = copy_of(name, "packs/examples/small-rooms");
    auto manifest = slurp(on.pack.dir() / "game.toml");
    const std::string asked = "\nformat = 11\n";
    EXPECT_NE(manifest.find(asked), std::string::npos);
    manifest.replace(manifest.find(asked), asked.size(), "\nformat = " + format + "\n");
    std::ofstream(on.pack.dir() / "game.toml", std::ios::binary | std::ios::trunc) << manifest;
    std::ofstream(on.pack.dir() / "scripts/rooms.lua", std::ios::binary | std::ios::app) << R"(
starspeed.action("mod.small-rooms.ring", function(call)
  starspeed.vars.set("mod.small-rooms.rung", tonumber(call.arg) or 1)
  return { handled = true, follow_up = "" }
end)
)";
    run(on, "room.copy", {{"room", "chandlery"}, {"to", "back_shop"}});
    run(on, "room.set_thing", json::parse(R"({"room": "back_shop", "id": "crate",
        "values": {"name": "A crate", "area": {"box": [120, 260, 40, 30]}}})"));
    return on;
}

TEST(StudioRooms, AQuestionsAnswerIsAskedAfterAndRoomsCaptionsAndActionsPlay) {
    auto on = with_back_shop("question");
    EXPECT_EQ(run(on, "room.offers", {{"room", "back_shop"}})["actions"],
              json::array({"mod.small-rooms.ring"}));
    const json steps = json::parse(R"([
        {"do": "choice", "text": "Open it?", "answers": ["Yes", "No \"never\""], "var": "answer",
         "default": 2},
        {"do": "visit", "room": "workshop", "if": {"var": "answer", "is": 1}},
        {"do": "choice", "text": "Sure?", "answers": ["Yes"], "var": "sure", "at": [300, 90]},
        {"do": "say", "text": "It rains.", "at": [300, 90], "box": {"w": 200}},
        {"do": "caption", "text": "Later", "at": [320, 20], "align": "centre", "ticks": 50},
        {"do": "caption", "text": "ab c", "at": [320, 40]},
        {"do": "action", "action": "mod.small-rooms.ring:3"},
        {"do": "say", "text": "Rung.", "if": {"var": "mod.small-rooms.rung", "is": 3}}])");
    const auto before = run(on, "room.info", {{"room", "back_shop"}});
    run(on, "room.click", {{"room", "back_shop"}, {"id", "crate"}, {"steps", steps}});
    run(on, "save", json::object());
    EXPECT_EQ(run(on, "room.click", {{"room", "back_shop"}, {"id", "crate"}})["steps"], steps);
    const std::string script = slurp(on.pack.dir() / "scripts/studio/room_back_shop.lua");
    for (const char* line :
         {R"(r.set_var("answer", r.choice({ by = r.player(), words = "Open it?", )"
          R"(answers = { "Yes", "No \"never\"" }, default = 2 })))",
          R"(r.say({ at = { 300, 90 }, text = "It rains.", box = { ["w"] = 200 } }))",
          R"(r.caption({ text = "Later", x = 320, y = 20, align = "centre", ticks = 50 }))",
          "ticks = 82 })"}) // (as long as the same words are said)
        EXPECT_NE(script.find(line), std::string::npos) << line << "\n" << script;
    // (The walk clicks the crate and gives each of the answers.)
    EXPECT_TRUE(walks(on));
    run(on, "undo", json::object());
    EXPECT_EQ(run(on, "room.info", {{"room", "back_shop"}})["clicks"], before["clicks"]);

    // What the steps lean on and is gone is told of.
    run(on, "room.click", json::parse(R"({"room": "back_shop", "id": "crate", "steps": [
        {"do": "action", "action": "mod.small-rooms.ring"}, {"do": "visit", "room": "attic"}]})"));
    const fs::path hand = on.pack.dir() / "scripts/rooms.lua";
    auto text = slurp(hand);
    text.replace(text.find("mod.small-rooms.ring"), 20, "mod.small-rooms.toll");
    std::ofstream(hand, std::ios::binary | std::ios::trunc) << text;
    const auto problems = run(on, "room.info", {{"room", "back_shop"}})["problems"].dump();
    EXPECT_NE(problems.find("no action 'mod.small-rooms.ring'"), std::string::npos) << problems;
    EXPECT_NE(problems.find("no script registers a room named 'attic'"), std::string::npos)
        << problems;
}

TEST(StudioRooms, StepsThatWouldEndTheRoomAreRefused) {
    auto on = with_back_shop("bad_steps");
    for (const auto& [step, words] : std::map<std::string, std::string>{
             {R"({"do": "choice", "text": "Well?", "answers": [], "var": "a"})", "'answers' must"},
             {R"({"do": "choice", "text": "Well?", "answers": ["a", ""], "var": "a"})",
              "'answers' must"},
             {R"({"do": "choice", "text": "Well?", "answers": ["a"], "var": "a", "default": 2})",
              "from 1 to 1"},
             {R"({"do": "choice", "text": "Well?", "answers": ["a"], "var": "entered"})",
              "'entered' cannot"},
             {R"({"do": "set", "var": "mod.small-rooms.key", "to": 1})", "cannot be the name"},
             {R"({"do": "say", "text": "Well?", "if": {"var": "Big", "is": 1}})", "no variable"},
             {R"({"do": "say", "text": "Well?", "by": "crate", "at": [1, 2]})", "either 'by'"},
             {R"({"do": "say", "text": "Well?", "at": [1.5, 2]})", "'at' must be a place"},
             {R"({"do": "say", "text": "Well?", "box": "corner"})", "no box for words"},
             {R"({"do": "say", "text": "Well?", "box": {"rows": 3}})", "does not read it"},
             {R"({"do": "say", "text": "Well?", "box": {"font": "gone"}})", "fonts/gone.json"},
             {R"({"do": "caption", "text": "", "at": [1, 2]})", "the words must"},
             {R"({"do": "caption", "text": "Well", "at": [1, 2], "align": "up"})", "'align' must"},
             {R"({"do": "visit", "room": "Back Room"})", "'room' must be a name"},
             {R"({"do": "action", "action": "mod.small-rooms.gone"})", "mod.small-rooms.ring"},
             {R"({"do": "talk", "with": "pilot", "species": 3})", "nothing named 'pilot'"}}) {
        const auto why = refused(
            on, "room.click",
            {{"room", "back_shop"}, {"id", "crate"}, {"steps", json::array({json::parse(step)})}});
        EXPECT_NE(why.find(words), std::string::npos) << step << ": " << why;
    }
    for (const char* step : {R"({"do": "choice", "text": "Well?", "answers": ["a"], "var": "a"})",
                             R"({"do": "visit", "room": "workshop"})"})
        EXPECT_NE(
            refused(on, "room.triggers",
                    {{"room", "back_shop"},
                     {"triggers", json::array({{{"when", "every"},
                                                {"ticks", 70},
                                                {"steps", json::array({json::parse(step)})}}})}})
                .find("again and again"),
            std::string::npos)
            << step;
}

TEST(StudioRooms, ATalkTheRoomsOwnScriptLetsItShowIsHadWithAThingOfTheStudios) {
    for (const bool by_function : {false, true}) {
        SCOPED_TRACE(by_function);
        auto on = copy_of("lent_talk", "packs/examples/small-rooms");
        if (by_function) {
            const auto path = on.pack.dir() / "scripts/rooms.lua";
            auto script = slurp(path);
            const std::string call = "ss.room(\"chandlery\", ";
            const auto at = script.find(call);
            ASSERT_NE(at, std::string::npos);
            script.replace(at, call.size(),
                           "local function open_up(name, ...)\n  ss.room(name, ...)\nend\n"
                           "open_up(\"chandlery\", ");
            std::ofstream(path, std::ios::binary | std::ios::trunc) << script;
        }
        run(on, "room.set_thing", json::parse(R"({"room": "chandlery", "id": "crate",
            "values": {"name": "A crate", "area": {"box": [120, 260, 40, 30]}}})"));
        const auto told = run(on, "room.offers", {{"room", "chandlery"}});
        EXPECT_EQ(told["talks"],
                  json::parse(R"([{"name": "maren", "by": "maren", "species": 3}])"));
        run(on, "room.click", json::parse(R"({"room": "chandlery", "id": "crate", "steps": [
            {"do": "talk", "with": "thing", "species": 3},
            {"do": "talk", "with": "maren", "species": 3}]})"));
        const auto why = refused(on, "room.click", json::parse(R"({"room": "chandlery",
            "id": "crate", "steps": [{"do": "talk", "with": "crate", "talk": "stranger"}]})"));
        EXPECT_NE(why.find("species 3"), std::string::npos) << why;
        EXPECT_NE(why.find(R"(crate = { by = "crate", talk = "stranger" })"), std::string::npos)
            << why;
        run(on, "save", json::object());
        const std::string script = slurp(on.pack.dir() / "scripts/studio/room_chandlery.lua");
        EXPECT_NE(script.find(R"(r.talk("maren", { by = "crate" }))"), std::string::npos) << script;
        EXPECT_NE(script.find(R"(r.talk("maren")
)"),
                  std::string::npos)
            << script;
        if (!by_function)
            continue;
        // (Played with the one talk: the walk tries each way through both, one after the other.)
        run(on, "room.click", json::parse(R"({"room": "chandlery", "id": "crate", "steps": [
            {"do": "talk", "with": "crate", "species": 3}]})"));
        run(on, "save", json::object());
        EXPECT_TRUE(walks(on));
    }
}

TEST(StudioRooms, AnActionIsNoStepInAPackOfAnEarlierFormat) {
    auto on = with_back_shop("early_action", "12");
    const auto why = refused(on, "room.click", json::parse(R"({"room": "back_shop", "id": "crate",
        "steps": [{"do": "action", "action": "mod.small-rooms.ring"}]})"));
    EXPECT_NE(why.find("format = 13"), std::string::npos) << why;
}

TEST(StudioRooms, TalksTheRoomsOwnScriptNoLongerHasAreTakenOutOneByOne) {
    auto on = copy_of("stale_talks", "packs/examples/small-rooms");
    for (const char* id : {"crate", "chest"}) {
        run(on, "room.set_thing",
            {{"room", "chandlery"},
             {"id", id},
             {"values", {{"name", id}, {"area", {{"box", {120, 260, 40, 30}}}}}}});
        run(on, "room.click",
            {{"room", "chandlery"},
             {"id", id},
             {"steps", json::parse(R"([{"do": "talk", "with": "thing", "species": 3}])")}});
    }
    run(on, "save", json::object());
    const fs::path hand = on.pack.dir() / "scripts/rooms.lua";
    auto text = slurp(hand);
    const auto at = text.find("species = 3");
    ASSERT_NE(at, std::string::npos);
    text.replace(at, 11, "species = 2");
    std::ofstream(hand, std::ios::binary | std::ios::trunc) << text;
    const auto stale = [&] {
        const auto told = run(on, "room.info", {{"room", "chandlery"}})["problems"].dump();
        return std::pair{told.find("click on 'crate'") != std::string::npos,
                         told.find("click on 'chest'") != std::string::npos};
    };
    EXPECT_EQ(stale(), (std::pair{true, true}));
    run(on, "room.click", {{"room", "chandlery"}, {"id", "crate"}, {"steps", words("Empty.")}});
    EXPECT_EQ(stale(), (std::pair{false, true}));
    run(on, "room.click", {{"room", "chandlery"}, {"id", "chest"}, {"steps", json::array()}});
    EXPECT_EQ(stale(), (std::pair{false, false}));
}

TEST(StudioRooms, AnAnswerTakenOutLeavesTheLaterStepsWithTheAnswersTheyAskedFor) {
    auto steps = json::parse(R"([
        {"do": "say", "text": "Before", "if": {"var": "a", "is": 3}},
        {"do": "choice", "text": "Which?", "answers": ["x", "y", "z"], "var": "a", "default": 3},
        {"do": "say", "text": "x", "if": {"var": "a", "is": 1}},
        {"do": "say", "text": "y", "if": {"var": "a", "is": 2}},
        {"do": "say", "text": "z", "if": {"var": "a", "is": 3}},
        {"do": "say", "text": "y on", "if": {"var": "a", "at_least": 2}},
        {"do": "say", "text": "another", "if": {"var": "b", "is": 3}},
        {"do": "choice", "text": "Again?", "answers": ["p", "q", "r"], "var": "a"},
        {"do": "say", "text": "r", "if": {"var": "a", "is": 3}}])");
    auto after = steps;
    after[1]["answers"] = {"x", "z"};
    after[1]["default"] = 2;
    after[3]["if"]["is"] = 0;
    after[4]["if"]["is"] = 2;
    studio::take_answer_out(steps, 1, 1);
    EXPECT_EQ(steps, after) << steps.dump(1);
}

TEST(StudioRooms, ARoomOfTiledIsCopiedAndTheCopyIsPlayed) {
    auto on = copy_of("chandlery", "packs/examples/small-rooms");
    const auto before = everything_in(on.pack.dir());
    refused(on, "room.set", {{"room", "lamp_wheel"}, {"values", {{"outline", false}}}});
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

namespace {

/// Runs the bridge's generator on the pack at `dir`; what it said.
std::string generate(const fs::path& dir, const std::string& option = "") {
    const fs::path said = dir.parent_path() / "generator.txt";
    const std::string line = "python3 -I \"" +
                             (source / "games/long_ebb/tools/bridge_room.py").string() + "\" " +
                             option + " \"" + dir.string() + "\" > \"" + said.string() + "\"";
    EXPECT_EQ(std::system(line.c_str()), 0) << slurp(said);
    return slurp(said);
}

void write(const fs::path& path, const std::string& text) {
    std::ofstream(path, std::ios::binary | std::ios::trunc) << text;
}

std::string replaced(std::string text, const std::string& what, const std::string& with) {
    const auto at = text.find(what);
    EXPECT_NE(at, std::string::npos) << what;
    if (at != std::string::npos)
        text.replace(at, what.size(), with);
    return text;
}

TEST(StudioRooms, AGeneratedRoomTakenOverIsNotWrittenOverAndSaysWhatChangedSince) {
#ifdef _WIN32
    GTEST_SKIP() << "the generator is run with python3";
#endif
    auto on = copy_of("improve", "games/long_ebb");
    const fs::path set = on.pack.dir() / "rooms/bridge.json";
    const std::string made = slurp(set);
    // (The generator writes over its own untouched output, and says nothing.)
    EXPECT_EQ(generate(on.pack.dir()), "");
    EXPECT_EQ(slurp(set), made);

    run(on, "room.take_over", {{"room", "bridge"}});
    run(on, "room.set", json::parse(R"({"room": "bridge", "values": {"outline": true}})"));
    run(on, "save", json::object());
    const std::string mine = slurp(set);
    EXPECT_EQ(mine.find("\"made_by\""), std::string::npos);
    EXPECT_NE(mine.find("\"improved_from\": \"tools/bridge_room.py\""), std::string::npos);
    EXPECT_EQ(slurp(on.pack.dir() / "rooms/bridge.json.base"), made);
    refused(on, "room.take_over", {{"room", "bridge"}});

    EXPECT_NE(generate(on.pack.dir()).find("was left as it is"), std::string::npos);
    EXPECT_EQ(slurp(set), mine);
    EXPECT_EQ(run(on, "room.info", {{"room", "bridge"}})["generated_changed"], false);

    // (As though the generator had since changed a thing and added one.)
    const fs::path fresh = on.pack.dir() / "rooms/bridge.json.new";
    std::string changed = replaced(slurp(fresh), "\"made_print\": \"", "\"made_print\": \"0");
    changed = replaced(changed, "\"seed\": 5", "\"seed\": 6");
    changed =
        replaced(changed, "\"entries\": [{\"id\": \"hatch\"", "\"entries\": [{\"id\": \"stern\"");
    write(fresh, changed);
    const auto info = run(on, "room.info", {{"room", "bridge"}});
    EXPECT_EQ(info["generated_changed"], true);
    const std::string problems = info["problems"].dump();
    EXPECT_NE(problems.find("Added: the entry stern."), std::string::npos) << problems;
    EXPECT_NE(problems.find("Taken away: the entry hatch."), std::string::npos) << problems;
    EXPECT_NE(problems.find("seed"), std::string::npos) << problems;
    EXPECT_NE(run(on, "check", json::object()).dump().find("Added: the entry stern."),
              std::string::npos);

    run(on, "room.seen_new", {{"room", "bridge"}});
    EXPECT_EQ(run(on, "room.info", {{"room", "bridge"}})["generated_changed"], false);
    refused(on, "room.merge", {{"room", "bridge"}});
}

TEST(StudioRooms, MergingTakesWhatWasNotTouchedAndKeepsWhatWas) {
#ifdef _WIN32
    GTEST_SKIP() << "the generator is run with python3";
#endif
    auto on = copy_of("merge", "games/long_ebb");
    const fs::path set = on.pack.dir() / "rooms/bridge.json";
    run(on, "room.take_over", {{"room", "bridge"}});
    run(on, "room.set_thing",
        json::parse(R"({"room": "bridge", "id": "chart", "values": {"name": "My desk"}})"));
    run(on, "room.set", json::parse(R"({"room": "bridge", "values": {"seed": 8}})"));
    run(on, "save", json::object());
    generate(on.pack.dir());

    // (What the generator makes now: the desk and the hatch renamed, another seed.)
    const fs::path fresh = on.pack.dir() / "rooms/bridge.json.new";
    auto now = json::parse(slurp(fresh));
    now["made_print"] = std::string(64, 'a');
    now["seed"] = 6;
    for (auto& one : now["objects"])
        if (one["id"] == "chart" || one["id"] == "hatch")
            one["name"] = "The generator's " + one["id"].get<std::string>();
    write(fresh, now.dump(2) + "\n");

    const auto before = everything_in(on.pack.dir());
    const auto plan = run(on, "room.info", {{"room", "bridge"}})["merge"];
    EXPECT_EQ(plan["takes"], json::parse(R"(["hatch"])"));
    EXPECT_EQ(plan["conflicts"], json::parse(R"(["chart", "the room's seed"])"));
    EXPECT_EQ(everything_in(on.pack.dir()), before); // (told, and nothing changed)

    EXPECT_EQ(run(on, "room.merge", {{"room", "bridge"}})["takes"], json::parse(R"(["hatch"])"));
    run(on, "save", json::object());
    const auto merged = json::parse(slurp(set));
    EXPECT_EQ(merged["seed"], 8);
    for (const auto& one : merged["objects"]) {
        if (one["id"] == "chart") {
            EXPECT_EQ(one["name"], "My desk");
        }
        if (one["id"] == "hatch") {
            EXPECT_EQ(one["name"], "The generator's hatch");
        }
    }
    EXPECT_EQ(run(on, "room.info", {{"room", "bridge"}})["generated_changed"], false);
    EXPECT_TRUE(walks(on));
    run(on, "undo", json::object());
    EXPECT_EQ(everything_in(on.pack.dir())["rooms/bridge.json"], before.at("rooms/bridge.json"));
    EXPECT_EQ(everything_in(on.pack.dir())["rooms/bridge.json.base"],
              before.at("rooms/bridge.json.base"));
}

TEST(StudioRooms, EmittersTheGeneratorAddsAreMergedAndRaiseTheFormat) {
#ifdef _WIN32
    GTEST_SKIP() << "the generator is run with python3";
#endif
    auto on = copy_of("merge_emitters", "games/long_ebb");
    const fs::path set = on.pack.dir() / "rooms/bridge.json";
    if (!json::parse(slurp(set)).contains("emitters"))
        GTEST_SKIP() << "the bridge has no emitters to merge";
    run(on, "room.take_over", {{"room", "bridge"}});
    run(on, "save", json::object());
    // (As though it had been taken over before its generator gave it emitters.)
    auto before = json::parse(slurp(set));
    ASSERT_EQ(before["format"], 5);
    const auto emitters = before["emitters"];
    for (const char* const name : {"rooms/bridge.json", "rooms/bridge.json.base"}) {
        auto one = json::parse(slurp(on.pack.dir() / name));
        one["format"] = 4;
        one.erase("emitters");
        write(on.pack.dir() / name, one.dump(2) + "\n");
    }
    generate(on.pack.dir());
    const fs::path fresh = on.pack.dir() / "rooms/bridge.json.new";
    auto now = json::parse(slurp(fresh));
    now["made_print"] = std::string(64, 'a');
    write(fresh, now.dump(2) + "\n");
    run(on, "room.merge", {{"room", "bridge"}});
    run(on, "save", json::object());
    auto merged = json::parse(slurp(set));
    EXPECT_EQ(merged["format"], 5);
    EXPECT_EQ(merged["emitters"], emitters);
    // And given by hand to a room that has none.
    run(on, "room.take_over", {{"room", "tug_lock"}});
    run(on, "room.set",
        {{"room", "tug_lock"}, {"values", {{"emitters", json::parse(R"([{"id": "valve",
                             "effect": "valve_steam", "at": [441, 572]}])")}}}});
}

TEST(StudioRooms, LampsAndTheLooksOfPeopleRaiseTheFormat) {
    const std::vector<std::pair<std::string, json>> changes{
        {"room.set", {{"values", {{"people", {{"shadow", 60}}}}}}},
        {"room.set",
         {{"values", {{"lamps", json::parse(R"([{"id": "red", "at": [3, 4], "colour": [255, 0, 0],
                                       "reach": 9}])")}}}}},
        {"room.set_thing", {{"id", "keeper"}, {"values", {{"light", 40}}}}}};
    for (const auto& [command, given] : changes) {
        auto on = copy_of("people_format", "packs/examples/small-trade");
        const fs::path set = on.pack.dir() / "rooms/store_room.json";
        ASSERT_LT(json::parse(slurp(set))["format"], 6);
        run(on, "room.take_over", {{"room", "store_room"}});
        json args = given;
        args["room"] = "store_room";
        run(on, command, args);
        run(on, "save", json::object());
        EXPECT_EQ(json::parse(slurp(set))["format"], 6) << given;
    }
}

TEST(StudioRooms, AThingIsMadeA3DModelAndTheCameraOfItsRoomIsSet) {
    auto on = copy_of("models", "packs/examples/small-outpost");
    const auto models = run(on, "room.info", {{"room", "hangar"}})["models"];
    EXPECT_TRUE(std::ranges::any_of(models, [](const json& m) { return m == "ships:marine"; }));
    run(on, "room.set_thing",
        {{"room", "hangar"}, {"id", "crew"}, {"values", {{"costume", "ships:marine"}}}});
    run(on, "room.set_thing",
        {{"room", "hangar"},
         {"id", "crate"},
         {"values",
          {{"sprite", "ships:crate"},
           {"height", 90},
           {"turn", 25},
           {"states", json()},
           {"state", json()}}}});
    EXPECT_NE(refused(on, "room.set_thing",
                      {{"room", "hangar"}, {"id", "bot"}, {"values", {{"height", 90}}}})
                  .find("'height'"),
              std::string::npos);
    run(on, "room.set",
        {{"room", "hangar"}, {"values", {{"camera", {{"down", 12}, {"scale", 417}}}}}});
    const auto set = run(on, "room.info", {{"room", "hangar"}})["set"];
    EXPECT_EQ(set["format"], 7);
    EXPECT_EQ(set["camera"]["scale"], 417);
    // (And the game enters it so.)
    const auto out = on.pack.dir().parent_path() / "models.png";
    run(on, "room.try", {{"room", "hangar"}, {"out", out.string()}});
    EXPECT_TRUE(fs::is_regular_file(out));
}

TEST(StudioRooms, AGeneratedRoomChangedByHandIsKeptToo) {
#ifdef _WIN32
    GTEST_SKIP() << "the generator is run with python3";
#endif
    auto on = copy_of("hand", "games/long_ebb");
    const fs::path set = on.pack.dir() / "rooms/bridge.json";
    const std::string mine = replaced(slurp(set), "\"seed\": 5", "\"seed\": 9");
    write(set, mine);
    EXPECT_EQ(run(on, "room.info", {{"room", "bridge"}})["changed_by_hand"], true);
    EXPECT_NE(generate(on.pack.dir()).find("changed by hand"), std::string::npos);
    EXPECT_EQ(slurp(set), mine);
    EXPECT_NE(generate(on.pack.dir(), "--check").find("was not compared"), std::string::npos);
    run(on, "room.set", json::parse(R"({"room": "bridge", "values": {"outline": true}})"));
    run(on, "room.take_over", {{"room", "bridge"}});
    run(on, "save", json::object());
    EXPECT_NE(slurp(set).find("\"improved_from\""), std::string::npos);
    EXPECT_TRUE(fs::exists(on.pack.dir() / "rooms/bridge.json.base"));
}

} // namespace
