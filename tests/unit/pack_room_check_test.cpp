// What `starspeed-pack check` says of a pack's rooms (rooms/, the scripts' `ss.room` and a
// conversation's action `room:<name>`). Each is made by changing one file of the example pack
// small-trade, whose lamp wheel is a room.
#include "formats/modern/png.h"
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;
using namespace starspeed::test_files;

const fs::path source = STARSPEED_SOURCE_DIR;

fs::path copy_of(const std::string& name) {
    const fs::path to = temp_root() / ("room_check_" + name);
    fs::remove_all(to);
    fs::copy(source / "packs/examples/small-trade", to, fs::copy_options::recursive);
    return to;
}

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// `file`'s text with `from` (which must be in it) put as `to`.
void change(const fs::path& file, const std::string& from, const std::string& to) {
    auto text = text_of(file);
    const auto at = text.find(from);
    ASSERT_NE(at, std::string::npos) << from;
    text.replace(at, from.size(), to);
    std::ofstream(file, std::ios::binary) << text;
}

std::string all_of(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

/// The problem of `file` at a place with `place` in it that says `what`, or null.
const problem* told(const std::vector<problem>& found, std::string_view file,
                    std::string_view place, std::string_view what) {
    const auto p = std::ranges::find_if(found, [&](const problem& p) {
        return p.file == file && p.place.find(place) != std::string::npos &&
               p.what.find(what) != std::string::npos;
    });
    return p == found.end() ? nullptr : &*p;
}

} // namespace

TEST(pack_room_check, the_example_room_passes) {
    const auto found = check_pack(source / "packs/examples/small-trade");
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(pack_room_check, a_room_file_that_cannot_be_read_is_an_error_naming_the_place) {
    const auto pack = copy_of("unread");
    change(pack / "rooms/lamp_wheel.json", R"("tag": "win", "next": "idle")",
           R"("tag": "win", "next": "gone")");
    const auto found = check_pack(pack);
    const auto* p = told(found, "rooms/lamp_wheel.json", "objects[2] (wheel).states.win",
                         "'next' names the state 'gone', which the object has not");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    // (Not JSON at all.)
    std::ofstream(pack / "rooms/lamp_wheel.json", std::ios::binary) << "{\"format\": 1,";
    EXPECT_NE(told(check_pack(pack), "rooms/lamp_wheel.json", "(file)", "is not JSON"), nullptr);
}

TEST(pack_room_check, a_backdrop_a_sprite_or_a_tag_the_pack_has_not_is_an_error) {
    const auto pack = copy_of("missing");
    change(pack / "rooms/lamp_wheel.json", R"("backdrop": "lamp_hall")",
           R"("backdrop": "lamp_hal")");
    change(pack / "rooms/lamp_wheel.json", R"("spin": {"tag": "spin"})",
           R"("spin": {"tag": "whirl"})");
    auto found = check_pack(pack);
    EXPECT_NE(told(found, "rooms/lamp_wheel.json", "backdrop",
                   "names the picture pictures/lamp_hal.png, which the pack has not"),
              nullptr)
        << all_of(found);
    const auto* tag = told(found, "rooms/lamp_wheel.json", "objects[2] (wheel).states.spin",
                           "plays the tag 'whirl', which the sprite 'lamp_wheel' has not (it has: "
                           "idle, lose, spin, win)");
    ASSERT_NE(tag, nullptr) << all_of(found);
    EXPECT_FALSE(tag->warning);
    change(pack / "rooms/lamp_wheel.json", R"("sprite": "lamp_wheel")",
           R"("sprite": "lamp_wheels")");
    found = check_pack(pack);
    EXPECT_NE(told(found, "rooms/lamp_wheel.json", "objects[2] (wheel).sprite",
                   "names the sprite 'lamp_wheels', which cannot be had"),
              nullptr)
        << all_of(found);
}

TEST(pack_room_check, an_object_off_the_rooms_space_and_a_backdrop_of_another_size_are_warnings) {
    const auto pack = copy_of("off");
    change(pack / "rooms/lamp_wheel.json", R"("at": [320, 296])", R"("at": [900, 296])");
    change(pack / "rooms/lamp_wheel.json", R"("space": [640, 360])", R"("space": [640, 400])");
    const auto found = check_pack(pack);
    const auto* off = told(found, "rooms/lamp_wheel.json", "objects[2] (wheel)",
                           "is wholly off the room's space (640 by 400)");
    ASSERT_NE(off, nullptr) << all_of(found);
    EXPECT_TRUE(off->warning);
    const auto* size =
        told(found, "rooms/lamp_wheel.json", "backdrop",
             "pictures/lamp_hall.png is 640 by 360, and the room's space 640 by 400");
    ASSERT_NE(size, nullptr) << all_of(found);
    EXPECT_TRUE(size->warning);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
}

TEST(pack_room_check, the_scripts_rooms_their_set_files_and_the_talks_that_name_them_agree) {
    const auto pack = copy_of("names");
    // A talk that names a room no script registers.
    change(pack / "dialog/quayfolk.json", "room:lamp_wheel", "room:dice_table");
    auto found = check_pack(pack);
    const auto* talk = told(found, "dialog/quayfolk.json", "states.hub.list[2].actions[0]",
                            "names the room 'dice_table', which no script of the game registers "
                            "(starspeed.room); the rooms registered are: lamp_wheel");
    ASSERT_NE(talk, nullptr) << all_of(found);
    EXPECT_FALSE(talk->warning);
    // A set file no room is entered with, and a room registered with a set file not there.
    change(pack / "dialog/quayfolk.json", "room:dice_table", "room:lamp_wheel");
    fs::rename(pack / "rooms/lamp_wheel.json", pack / "rooms/wheel_room.json");
    found = check_pack(pack);
    const auto* missing = told(found, "rooms/lamp_wheel.json", "(file)",
                               "is not there, and the room 'lamp_wheel' (registered by mod "
                               "small-trade) is entered with it");
    ASSERT_NE(missing, nullptr) << all_of(found);
    EXPECT_FALSE(missing->warning);
    const auto* unused = told(found, "rooms/wheel_room.json", "(file)",
                              "no script registers a room entered with this set file");
    ASSERT_NE(unused, nullptr) << all_of(found);
    EXPECT_TRUE(unused->warning);
}

TEST(pack_room_check, a_conversation_of_a_name_its_speakers_and_its_inserts_are_judged) {
    const auto pack = copy_of("named_talk");
    const auto write = [&](const char* file, const std::string& text) {
        std::ofstream(pack / file, std::ios::binary) << text;
    };
    change(pack / "dialog/conversations.json", "[",
           R"([{"name": "ferrykeeper", "graph": "ferrykeeper", "bin": "words/ferrykeeper.json"},)");
    write("words/ferrykeeper.json",
          R"({"speaker": "The ferry keeper", "labels": ["Leave"], "nodes": [
              {"prose": "The crossing is {fee} marks, {pilot}.", "right": ["Leave"]}]})");
    const auto graph = [&](const std::string& inserts, const std::string& speaker) {
        write("dialog/ferrykeeper.json",
              R"({"bin": "words/ferrykeeper.json", "start": [{"state": "fee"}], )" + inserts +
                  R"("speakers": {"wheel": "The wheel"}, "states": {"fee": {"node": 0,
                     "speaker": ")" +
                  speaker + R"(", "choices": [{"target": "$end"}]}}})");
    };
    change(pack / "scripts/wheel.lua", "ss.room(\"lamp_wheel\", function(r, args)",
           "ss.room(\"lamp_wheel\", { talks = { f = { by = \"wheel\", talk = \"ferrykeeper\" } } "
           "}, function(r, args)");
    graph(R"("inserts": {"fee": "quay.fee"}, )", "wheel");
    auto found = check_pack(pack);
    EXPECT_TRUE(found.empty()) << all_of(found);

    graph("", "lamplighter");
    found = check_pack(pack);
    EXPECT_TRUE(std::ranges::all_of(found, &problem::warning)) << all_of(found);
    EXPECT_NE(all_of(found).find("{fee}"), std::string::npos) << all_of(found);
    EXPECT_EQ(all_of(found).find("have \"{pilot}\""), std::string::npos) << all_of(found);
    // (It has no name, and the room that shows the talk has no such object.)
    EXPECT_EQ(std::ranges::count_if(
                  found,
                  [](const problem& p) { return p.what.find("lamplighter") != std::string::npos; }),
              2)
        << all_of(found);

    // (One conversation for several: whom a name in braces stands for is known as the game runs.)
    write("words/ferrykeeper.json",
          R"({"speaker": "{who}", "labels": ["Leave"], "nodes": [
              {"prose": "Good day.", "right": ["Leave"]}]})");
    change(pack / "scripts/wheel.lua", "by = \"wheel\", talk", "talk");
    graph(R"("inserts": {"who": "talk.with.name", "fee": "talk.with"}, )", "{fee}");
    found = check_pack(pack);
    EXPECT_TRUE(found.empty()) << all_of(found);
    graph("", "{fee}");
    found = check_pack(pack);
    EXPECT_NE(all_of(found).find("{who}"), std::string::npos) << all_of(found);
    EXPECT_NE(all_of(found).find("{fee}"), std::string::npos) << all_of(found);

    // (A text that only a line of a list shows, by its number.)
    write("words/ferrykeeper.json",
          R"({"speaker": "The ferry keeper", "labels": ["Leave", "Pay {toll}"], "nodes": [
              {"prose": "The crossing is {fee} marks, {pilot}.", "right": ["Leave"]}]})");
    write("dialog/ferrykeeper.json",
          R"({"bin": "words/ferrykeeper.json", "start": [{"state": "fee"}],
              "inserts": {"fee": "quay.fee"}, "states": {"fee": {"node": 0,
              "list": [{"text": 1, "target": "$end"}], "choices": [{"target": "$end"}]}}})");
    found = check_pack(pack);
    EXPECT_NE(all_of(found).find("{toll}"), std::string::npos) << all_of(found);

    change(pack / "scripts/wheel.lua", "talk = \"ferrykeeper\"", "talk = \"pierkeeper\"");
    found = check_pack(pack);
    EXPECT_NE(all_of(found).find("pierkeeper"), std::string::npos) << all_of(found);
}

TEST(pack_room_check, a_pack_with_rooms_that_does_not_say_their_format_is_an_error) {
    // (A starspeed from before rooms switches the game's script off at starspeed.room and plays the
    // game without the wheel, saying so only in its log: format 4 makes it refuse the pack.)
    const auto pack = copy_of("format");
    for (const std::string given : {"format = 3\n", "format = 2\n", ""}) {
        change(pack / "game.toml", "format = 11\n", given);
        const auto found = check_pack(pack);
        const auto* p = told(found, "game.toml", "format",
                             "the game has rooms (rooms/lamp_wheel.json), which pack format 4 "
                             "brought: say format = 4");
        ASSERT_NE(p, nullptr) << given << all_of(found);
        EXPECT_FALSE(p->warning);
        change(pack / "game.toml", "api = 1\n" + given, "api = 1\nformat = 11\n");
    }
}

TEST(pack_room_check, a_pack_whose_room_walks_that_does_not_say_format_5_is_an_error) {
    // (A starspeed from before walking would refuse the set file of format 2 only as the room is
    // entered, in the middle of the game: format 5 makes it refuse the pack at the start.)
    const auto pack = copy_of("walking_format");
    change(pack / "game.toml", "format = 11\n", "format = 4\n");
    auto found = check_pack(pack);
    const auto* p = told(found, "game.toml", "format",
                         "the room's set file rooms/lamp_wheel.json has walking (its format 2: "
                         "walkable areas, walk-behinds, a scale line or actors), which pack format "
                         "5 brought: say format = 5");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    // A set file of format 1 (no walking) needs no more than format 4.
    std::ofstream(pack / "rooms/lamp_wheel.json", std::ios::binary)
        << R"({"format": 1, "space": [640, 360], "backdrop": "lamp_hall", "objects": [
            {"id": "door", "name": "The door", "area": {"box": [36, 92, 104, 190]}},
            {"id": "rules", "name": "The rules", "area": {"box": [186, 106, 98, 58]}},
            {"id": "wheel", "name": "The lamp wheel", "sprite": "lamp_wheel", "at": [320, 296]},
            {"id": "window", "name": "The window", "area": {"box": [470, 80, 134, 104]}}]})";
    std::ofstream(pack / "rooms/store_room.json", std::ios::binary)
        << R"({"format": 1, "space": [640, 360], "backdrop": "store_room", "objects": [
            {"id": "ledger", "name": "The ledger", "area": {"box": [418, 244, 48, 12]}}]})";
    found = check_pack(pack);
    EXPECT_EQ(told(found, "game.toml", "format", "walking"), nullptr) << all_of(found);
}

TEST(pack_room_check, a_rooms_walking_is_judged_its_costumes_its_actors_and_its_walk_tos) {
    const auto pack = copy_of("walking");
    const fs::path set = pack / "rooms/lamp_wheel.json";
    // A costume the pack has not, and one without the tags an actor walks by.
    change(set, R"("costume": "captain")", R"("costume": "captains")");
    auto found = check_pack(pack);
    EXPECT_NE(told(found, "rooms/lamp_wheel.json", "actors[0] (captain).costume",
                   "names the sprite 'captains', which cannot be had"),
              nullptr)
        << all_of(found);
    change(set, R"("costume": "captains")", R"("costume": "lamp_wheel")");
    found = check_pack(pack);
    const auto* tags = told(found, "rooms/lamp_wheel.json", "actors[0] (captain).costume",
                            "the sprite 'lamp_wheel' has not the tags stand_s, stand_n, stand_e, "
                            "stand_w, walk_s, walk_n, walk_e, walk_w");
    ASSERT_NE(tags, nullptr) << all_of(found);
    EXPECT_FALSE(tags->warning);
    change(set, R"("costume": "lamp_wheel")", R"("costume": "captain")");
    // An actor off the floor, and a walk_to off it.
    change(set, R"("at": [404, 312], "facing": "w")", R"("at": [404, 200], "facing": "w")");
    change(set, R"("walk_to": [537, 294])", R"("walk_to": [537, 200])");
    found = check_pack(pack);
    const auto* off = told(found, "rooms/lamp_wheel.json", "actors[0] (captain)",
                           "stands outside every walkable area");
    ASSERT_NE(off, nullptr) << all_of(found);
    EXPECT_TRUE(off->warning);
    const auto* to = told(found, "rooms/lamp_wheel.json", "objects[3] (window).walk_to",
                          "is outside every walkable area");
    ASSERT_NE(to, nullptr) << all_of(found);
    EXPECT_TRUE(to->warning);
    // A walk_to the player's actor cannot reach: a second area, apart from the first.
    change(set, R"("walk_to": [537, 200])", R"("walk_to": [700, 330])");
    change(
        set, R"([636, 354], [4, 354]]})",
        R"([636, 354], [4, 354]]}, {"outline": [[680, 300], [720, 300], [720, 350], [680, 350]]})");
    change(set, R"("space": [640, 360])", R"("space": [800, 360])");
    change(set, R"("at": [404, 200], "facing": "w")", R"("at": [404, 312], "facing": "w")");
    found = check_pack(pack);
    const auto* apart = told(found, "rooms/lamp_wheel.json", "objects[3] (window).walk_to",
                             "cannot be reached from where the player's actor 'captain' stands");
    ASSERT_NE(apart, nullptr) << all_of(found);
    EXPECT_TRUE(apart->warning);
    // From outside every area, the player's actor is walked from the nearest one, as the game
    // walks it: the window's walk_to, in the other area, is still out of its reach.
    change(set, R"("at": [404, 312], "facing": "w")", R"("at": [404, 200], "facing": "w")");
    found = check_pack(pack);
    const auto* from_out = told(found, "rooms/lamp_wheel.json", "objects[3] (window).walk_to",
                                "cannot be reached from where the player's actor 'captain' stands");
    ASSERT_NE(from_out, nullptr) << all_of(found);
    // (And one it can reach is not reported.)
    change(set, R"("walk_to": [700, 330])", R"("walk_to": [537, 294])");
    found = check_pack(pack);
    EXPECT_EQ(told(found, "rooms/lamp_wheel.json", "objects[3] (window).walk_to", "reached"),
              nullptr)
        << all_of(found);
    change(set, R"("at": [404, 200], "facing": "w")", R"("at": [404, 312], "facing": "w")");
    // A walk_to in a room with no player's actor: acted on where it is.
    change(set, R"("player": true)", R"("player": false)");
    found = check_pack(pack);
    EXPECT_NE(told(found, "rooms/lamp_wheel.json", "objects[2] (wheel).walk_to",
                   "the room has no player's actor"),
              nullptr)
        << all_of(found);
    // A walkable area that crosses itself is refused as the file is read, naming the place.
    change(set, R"({"outline": [[680, 300], [720, 300], [720, 350], [680, 350]]})",
           R"({"outline": [[680, 300], [720, 350], [720, 300], [680, 360]]})");
    found = check_pack(pack);
    EXPECT_NE(told(found, "rooms/lamp_wheel.json", "walkable[1].outline",
                   "has edges that cross or touch"),
              nullptr)
        << all_of(found);
}

TEST(pack_room_check, a_walk_behind_past_the_backdrops_edges_is_a_warning) {
    // (The backdrop is 640 by 360. A corner on its far edge is still on it.)
    const auto pack = copy_of("behinds");
    change(pack / "rooms/lamp_wheel.json", R"("format": 3,)", R"("format": 3, "walk_behinds": [
        {"poly": [[600, 300], [640, 300], [640, 360], [600, 360]], "baseline": 300},
        {"poly": [[-900, 0], [-800, 0], [200, 300], [-900, 300]], "baseline": 300},
        {"poly": [[-90, 0], [-80, 0], [-80, 30], [-90, 30]], "baseline": 300}],)");
    const auto found = check_pack(pack);
    const std::string file = "rooms/lamp_wheel.json";
    EXPECT_EQ(told(found, file, "walk_behinds[0]", ""), nullptr) << all_of(found);
    const auto* past = told(found, file, "walk_behinds[1]", "[-900, 0] to [200, 300]");
    ASSERT_NE(past, nullptr) << all_of(found);
    EXPECT_TRUE(past->warning);
    EXPECT_NE(told(found, file, "walk_behinds[2]", "wholly off"), nullptr) << all_of(found);
}

TEST(pack_room_check, an_object_is_off_the_space_by_the_frame_its_starting_state_shows) {
    // (A sprite whose first frame lies far to the right of its origin and whose second, the tag
    // `near`, lies on the room: an object starting in `near` is on the room, one in `idle` off it.)
    const auto pack = copy_of("start_frame");
    std::ofstream(pack / "sprites/edge.json", std::ios::binary) << R"({"format": 1,
      "sheet": "lamp_wheel.png", "hit": "box",
      "frames": [{"cut": [0, 0, 112, 144], "origin": [0, 0], "ticks": 10},
                 {"cut": [112, 0, 112, 144], "origin": [300, 0], "ticks": 10}],
      "tags": {"idle": {"from": 0, "to": 0}, "near": {"from": 1, "to": 1}}})";
    const auto with_start = [&](const std::string& state) {
        auto text = text_of(source / "packs/examples/small-trade/rooms/lamp_wheel.json");
        const std::string door = R"({"id": "door")";
        text.insert(text.find(door), R"({"id": "edge", "sprite": "edge", "at": [700, 10],
          "states": {"idle": {"tag": "idle"}, "near": {"tag": "near"}}, "state": ")" +
                                         state +
                                         R"("},
    )");
        std::ofstream(pack / "rooms/lamp_wheel.json", std::ios::binary) << text;
        return check_pack(pack);
    };
    auto found = with_start("near");
    EXPECT_EQ(told(found, "rooms/lamp_wheel.json", "objects[0] (edge)", "wholly off"), nullptr)
        << all_of(found);
    found = with_start("idle");
    EXPECT_NE(told(found, "rooms/lamp_wheel.json", "objects[0] (edge)",
                   "is wholly off the room's space (640 by 360)"),
              nullptr)
        << all_of(found);
}

TEST(pack_room_check, a_sprite_a_bundled_mods_room_names_is_not_one_no_one_shows) {
    const auto pack = copy_of("bundled");
    fs::copy_file(pack / "sprites/lamp_wheel.json", pack / "sprites/stall.json");
    change(pack / "game.toml", "api = 1\n", "api = 1\nmods = [\"mods/extra\"]\n");
    fs::create_directories(pack / "mods/extra/rooms");
    std::ofstream(pack / "mods/extra/mod.toml", std::ios::binary)
        << "id = \"extra\"\nname = \"Extra\"\nversion = \"1.0.0\"\nkind = \"data\"\napi = 1\n"
           "experimental = true\n";
    std::ofstream(pack / "mods/extra/rooms/stall.json", std::ios::binary)
        << R"({"format": 1, "objects": [{"id": "stall", "sprite": "stall", "at": [40, 140]}]})";
    const auto found = check_pack(pack);
    EXPECT_EQ(told(found, "sprites/stall.json", "(file)", "the game never shows it"), nullptr)
        << all_of(found);
    EXPECT_NE(told(found, "mods/extra/rooms/stall.json", "(file)",
                   "no script registers a room entered with this set file"),
              nullptr)
        << all_of(found);
}

TEST(pack_room_check, a_rooms_talks_name_a_species_the_game_talks_with_and_an_object_of_its_set) {
    const auto pack = copy_of("talks");
    change(pack / "scripts/wheel.lua", R"(ss.room("lamp_wheel", function(r, args))",
           R"(ss.room("lamp_wheel", { talks = { pell = { by = "wheel", species = 2 },
                                         far = { by = "keeper", species = 9 } } }, function(r, args))");
    const auto found = check_pack(pack);
    // (Pell's species talks; the keeper is no object of the set, and species 9 has no talk.)
    EXPECT_EQ(told(found, "rooms/lamp_wheel.json", "talks.pell", ""), nullptr) << all_of(found);
    const auto* species = told(found, "rooms/lamp_wheel.json", "talks.far",
                               "shows the talk of the species 9, and the game has no "
                               "conversation with it");
    ASSERT_NE(species, nullptr) << all_of(found);
    EXPECT_FALSE(species->warning);
    const auto* by = told(found, "rooms/lamp_wheel.json", "talks.far",
                          "the talk is said by 'keeper', which the set file has not");
    ASSERT_NE(by, nullptr) << all_of(found);
    EXPECT_TRUE(by->warning);
    // (An actor of the set says a talk as an object does.)
    change(pack / "scripts/wheel.lua", R"(by = "keeper")", R"(by = "captain")");
    EXPECT_EQ(told(check_pack(pack), "rooms/lamp_wheel.json", "talks.far", "the talk is said by"),
              nullptr);
}

TEST(pack_room_check, a_rooms_talk_in_a_game_that_leaves_talks_out_is_a_fault) {
    const auto pack = copy_of("talks_left_out");
    change(
        pack / "scripts/wheel.lua", R"(ss.room("lamp_wheel", function(r, args))",
        R"(ss.room("lamp_wheel", { talks = { pell = { by = "wheel", species = 2 } } }, function(r, args))");
    const std::string said = "the room 'lamp_wheel' shows a talk, and 'subsystems' leaves out";
    EXPECT_EQ(told(check_pack(pack), "game.toml", "subsystems", said), nullptr);
    change(pack / "game.toml", "\"talks\", ", "");
    const auto found = check_pack(pack);
    const auto* left_out = told(found, "game.toml", "subsystems", said);
    ASSERT_NE(left_out, nullptr) << all_of(found);
    EXPECT_FALSE(left_out->warning);
}

TEST(pack_room_check, the_boxes_a_room_lays_its_words_and_choices_in_must_be_of_their_kinds) {
    const auto pack = copy_of("boxes");
    std::ofstream(pack / "layouts/boxes.json", std::ios::binary)
        << R"({"speech": {"kind": "answers", "rows": 2}, "strip": {"kind": "words", "panel": -1}})";
    const auto found = check_pack(pack);
    const auto* speech =
        told(found, "layouts/boxes.json", "'speech'",
             "a room lays its words over this box, which must be of the kind \"words\"");
    ASSERT_NE(speech, nullptr) << all_of(found);
    EXPECT_FALSE(speech->warning);
    EXPECT_NE(told(found, "layouts/boxes.json", "'strip'",
                   "a room lays its choices over this box, which must be of the kind "
                   "\"answers\""),
              nullptr)
        << all_of(found);
    // (Of their kinds, they pass.)
    std::ofstream(pack / "layouts/boxes.json", std::ios::binary)
        << R"({"speech": {"kind": "words", "panel": -1}, "strip": {"kind": "answers", "rows": 2}})";
    const auto again = check_pack(pack);
    EXPECT_EQ(told(again, "layouts/boxes.json", "", "a room lays"), nullptr) << all_of(again);
}

TEST(pack_room_check, a_rooms_talk_of_a_species_a_bundled_mod_talks_with_is_not_refused) {
    const auto pack = copy_of("talks_bundled");
    change(
        pack / "scripts/wheel.lua", R"(ss.room("lamp_wheel", function(r, args))",
        R"(ss.room("lamp_wheel", { talks = { far = { by = "wheel", species = 9 } } }, function(r, args))");
    change(pack / "game.toml", "api = 1\n", "api = 1\nmods = [\"mods/extra\"]\n");
    fs::create_directories(pack / "mods/extra/dialog");
    std::ofstream(pack / "mods/extra/mod.toml", std::ios::binary)
        << "id = \"extra\"\nname = \"Extra\"\nversion = \"1.0.0\"\nkind = \"data\"\napi = 1\n"
           "experimental = true\n";
    // (The mod's list of conversations, over the pack's: the pack's two and a third.)
    auto list = text_of(pack / "dialog/conversations.json");
    const auto end = list.rfind(']');
    ASSERT_NE(end, std::string::npos);
    list.insert(
        end,
        R"(, {"cluster": 1, "species": 9, "graph": "quayfolk", "bin": "words/quayfolk.json"})");
    std::ofstream(pack / "mods/extra/dialog/conversations.json", std::ios::binary) << list;
    const auto found = check_pack(pack);
    EXPECT_EQ(told(found, "rooms/lamp_wheel.json", "talks.far", "no conversation"), nullptr)
        << all_of(found);
}

TEST(pack_room_check, entries_and_exits_and_what_names_a_room_by_an_entry_are_judged) {
    const auto pack = copy_of("exits");
    // An exit to a room no script registers, and one by an entry its room has not.
    change(pack / "rooms/lamp_wheel.json", R"("exit": {"room": "store_room", "entry": "hall"})",
           R"("exit": {"room": "cellar"})");
    change(pack / "rooms/store_room.json", R"("exit": {"room": "lamp_wheel", "entry": "store"})",
           R"("exit": {"room": "lamp_wheel", "entry": "attic"})");
    // A talk that enters a room by an entry it has not, and a room_state: that cannot be read.
    change(pack / "dialog/quayfolk.json", R"("actions": ["room:lamp_wheel"])",
           R"("actions": ["room:store_room:back", "room_state:walk:keeper"])");
    // A menu line that enters a room no script registers.
    change(pack / "menus.json", R"({"label": "Quit", "action": "quit"})",
           R"({"label": "Cellar", "action": "room", "room": "cellar"},
        {"label": "Quit", "action": "quit"})");
    const auto found = check_pack(pack);
    const std::vector<std::tuple<std::string, std::string, std::string>> wanted{
        {"rooms/lamp_wheel.json", "objects[4] (back).exit",
         "goes to the room 'cellar', which no script of the game registers"},
        {"rooms/store_room.json", "objects[0] (doorway).exit",
         "goes to the room 'lamp_wheel' by the entry 'attic', which rooms/lamp_wheel.json has "
         "not"},
        {"dialog/quayfolk.json", "states.hub.list[2].actions[0]",
         "names the room 'store_room' by the entry 'back', which rooms/store_room.json has not"},
        {"dialog/quayfolk.json", "states.hub.list[2].actions[1]", "room_state:walk:keeper: it"},
        {"menus.json", "page 'main_menu', choice 5",
         "names the room 'cellar', which no script of the game registers"},
    };
    for (const auto& [file, place, what] : wanted) {
        const auto* p = told(found, file, place, what);
        ASSERT_NE(p, nullptr) << file << " " << place << " " << what << "\n" << all_of(found);
        EXPECT_FALSE(p->warning);
    }
}

TEST(pack_room_check, a_pack_whose_rooms_have_entries_exits_or_saves_that_does_not_say_format_6) {
    // (A starspeed from before refuses a set file of format 3 only as its room is entered, and a
    // room inside a checkpoint of rules/saving.json as the game starts.)
    const auto pack = copy_of("exits_format");
    change(pack / "game.toml", "format = 11\n", "format = 5\n");
    const auto found = check_pack(pack);
    for (const std::string what :
         {"rooms/lamp_wheel.json has entries or exits (its format 3), which pack format 6 "
          "brought: say format = 6",
          "rooms/store_room.json has entries or exits",
          "rules/saving.json has a room inside a checkpoint (saving in rooms), which pack format "
          "6 brought"}) {
        const auto* p = told(found, "game.toml", "format", what);
        ASSERT_NE(p, nullptr) << what << "\n" << all_of(found);
        EXPECT_FALSE(p->warning);
    }
}

namespace {

/// The example's lamp hall with a window with `more` keys in a set file of format 4, its glass's
/// mask `width` by `height` (0: none), in a pack of the format given.
std::vector<problem>
with_window(const std::string& name, const std::string& more, int width = 0, int height = 0,
            const std::string& pack_format = "11",
            const std::string& corners = "[[10, 10], [50, 10], [50, 30], [10, 30]]") {
    const auto pack = copy_of("window_" + name);
    change(pack / "game.toml", "format = 11\n", "format = " + pack_format + "\n");
    change(pack / "rooms/lamp_wheel.json", R"("format": 3,)",
           R"("format": 4, "windows": [{"id": "ahead", "wide": 60, "corners": )" + corners + more +
               "}],");
    if (width > 0) {
        starspeed::content::image mask;
        mask.width = width, mask.height = height;
        mask.pixels.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 255);
        const auto png = starspeed::formats::encode_png(mask);
        EXPECT_TRUE(png);
        if (png)
            std::ofstream(pack / "pictures/glass.png", std::ios::binary)
                .write(reinterpret_cast<const char*>(png->data()),
                       static_cast<std::streamsize>(png->size()));
    }
    return check_pack(pack);
}

} // namespace

TEST(pack_room_check, a_rooms_windows_are_judged_by_their_mask_their_system_and_the_packs_format) {
    const std::string set = "rooms/lamp_wheel.json", glass = R"(, "glass": "glass")";
    auto found = with_window("missing", glass);
    const auto* p = told(found, set, "windows[0] (ahead).glass",
                         "names the picture pictures/glass.png, which the pack has not");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    found = with_window("size", glass, 41, 20);
    EXPECT_NE(told(found, set, "windows[0] (ahead).glass",
                   "is 41 by 20 pixels, and it must be the size of the box about the window's "
                   "corners, 40 by 20"),
              nullptr)
        << all_of(found);
    found = with_window("right", glass, 40, 20);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
    found = with_window("system", R"(, "on": "sys.second", "system": "Nowhere")");
    EXPECT_NE(told(found, set, "windows[0] (ahead).system", "Nowhere"), nullptr) << all_of(found);
    found = with_window("off", {}, 0, 0, "11", "[[1000, 10], [1050, 10], [1050, 30], [1000, 30]]");
    p = told(found, set, "windows[0] (ahead)", "off the room's space");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    // (With no system named, a body that no system of the pack has is warned of.)
    found = with_window("nobody", R"(, "on": "sys.nothing")");
    p = told(found, set, "windows[0] (ahead).on",
             "no system of the pack has a body called 'sys.nothing'");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    found = with_window("format", {}, 0, 0, "6");
    EXPECT_NE(told(found, "game.toml", "format",
                   "has windows (its format 4), which pack format 7 brought"),
              nullptr)
        << all_of(found);
}

TEST(pack_room_check, a_rooms_emitters_give_off_kinds_the_pack_has_inside_the_room) {
    const std::string set = "rooms/lamp_wheel.json";
    const auto with = [&](const std::string& name, const std::string& emitter, bool lighting,
                          const std::string& pack_format = "11") {
        const auto pack = copy_of("emitter_" + name);
        change(pack / "game.toml", "format = 11\n", "format = " + pack_format + "\n");
        change(pack / "rooms/lamp_wheel.json", R"("format": 3,)",
               R"("format": 5, "emitters": [{"id": "valve", )" + emitter + "}],");
        fs::create_directories(pack / "content");
        std::ofstream(pack / "content/particles.json", std::ios::binary)
            << R"({"steam": {"shape": "puff", "colours": [[200, 200, 200]], "size": [2, 9],
                             "life": 1, "rate": 8},
                   "bang": {"shape": "dot", "colours": [[200, 200, 200]], "size": [2, 2],
                            "life": 1, "burst": 8}})";
        if (lighting)
            std::ofstream(pack / "content/lighting.json", std::ios::binary) << "{}";
        return check_pack(pack);
    };
    const std::string steam = R"("effect": "steam", "at": [40, 40])";
    auto found = with("right", steam, true);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
    EXPECT_EQ(told(found, set, "emitters", ""), nullptr) << all_of(found);
    found = with("unlit", steam, false);
    const auto* p = told(found, set, "emitters", "The pack has no content/lighting.json");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    found = with("unknown", R"("effect": "smoke", "at": [40, 40])", true);
    p = told(found, set, "emitters[0] (valve).effect",
             "content/particles.json has no kind of particles 'smoke'. The kinds an emitter can "
             "give off are: steam.");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    found = with("burst", R"("effect": "bang", "at": [40, 40])", true);
    EXPECT_NE(told(found, set, "emitters[0] (valve).effect", "has no 'rate'"), nullptr)
        << all_of(found);
    found = with("off", R"("effect": "steam", "at": [4000, 40])", true);
    p = told(found, set, "emitters[0] (valve)", "None of its particles come into the room");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    found = with("format", steam, true, "7");
    EXPECT_NE(told(found, "game.toml", "format",
                   "has emitters (its format 5), which pack format 8 brought"),
              nullptr)
        << all_of(found);
}

TEST(pack_room_check, a_pack_of_the_flat_world_with_a_hoist_is_told_it_has_no_cockpit) {
    // (A pack's cockpit flies the wide world only, so no pilot of a flat one reaches a hoist.)
    const auto pack = temp_root() / "pack_room_check_flat_hoist" / "small-flight";
    fs::remove_all(pack);
    fs::create_directories(pack.parent_path());
    fs::copy(source / "packs/examples/small-flight", pack, fs::copy_options::recursive);
    fs::remove(pack / "rules/fight_world.json");
    fs::remove(pack / "rules/fight_effects.json"); // (which is of that world)
    change(pack / "layouts/cockpit.json", "\"glow_first\":",
           "\"hoist\": {\"area\": {\"x\": 12, \"y\": 220, \"w\": 26, \"h\": 40}, "
           "\"room\": \"hold\"},\n  \"glow_first\":");
    const auto found = check_pack(pack);
    const auto* p =
        told(found, "rules/fight_world.json", "world", "or no fight and no cockpit can be made");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
}

TEST(pack_room_check, where_a_new_game_starts_is_judged_against_what_the_pack_has) {
    const auto starts = [](const std::string& name, const std::string& text,
                           const std::string& pack_format = "11") {
        const auto pack = copy_of("start_" + name);
        change(pack / "game.toml", "format = 11\n", "format = " + pack_format + "\n");
        std::ofstream(pack / "rules/new_game.json", std::ios::binary) << text;
        return check_pack(pack);
    };
    for (const std::string good :
         {R"({"starts": {"room": "store_room", "entry": "hall"}})",
          R"({"starts": {"screen": "chart"}, "system": "Quay"})",
          R"({"starts": [{"sequence": "credits"}, {"page": "main_menu"}]})"}) {
        const auto found = starts("good", good);
        EXPECT_TRUE(found.empty()) << good << "\n" << all_of(found);
    }
    const std::vector<std::tuple<std::string, std::string, std::string>> wrong{
        {R"({"starts": {"room": "cellar"}})", "starts, place 1",
         "A new game starts in the room 'cellar', and no script of the game registers a room of "
         "that name"},
        {R"({"starts": {"room": "store_room", "entry": "attic"}})", "starts, place 1",
         "by the entry 'attic', and the room's set file has no entry of that name. It has hall: "
         "name one"},
        {R"({"starts": {"scene3d": "sail"}})", "starts, place 1",
         "no script of the game registers a scene of that name"},
        {R"({"starts": {"sequence": "arrival"}})", "",
         "a new game starts with the sequence 'arrival', and there is no sequences/arrival.json"},
        {R"({"starts": {"page": "attic"}})", "", "a new game starts at the page 'attic'"},
        {R"({"starts": {"screen": "attic"}})", "", "the game has no screen of that name"},
        {R"({"starts": {"screen": "cockpit"}})", "", "cockpit"},
        {R"({"starts": {"screen": "chart"}, "system": "Nowhere"})", "system",
         "no cluster of the pack has a system of that name"},
        {R"({"starts": {}})", "", "must name one place"},
    };
    for (const auto& [text, place, what] : wrong) {
        const auto found = starts("wrong", text);
        const auto* p = told(found, "rules/new_game.json", place, what);
        ASSERT_NE(p, nullptr) << text << "\n" << all_of(found);
        EXPECT_FALSE(p->warning);
        EXPECT_NE(p->what.find("example"), std::string::npos) << p->what;
    }
    const auto old = starts("old", R"({"starts": {"screen": "chart"}})", "7");
    EXPECT_NE(told(old, "game.toml", "format", "Say format = 11"), nullptr) << all_of(old);
    // A room that is a checkpoint itself came with the same format.
    const auto pack = copy_of("start_kept");
    change(pack / "game.toml", "format = 11\n", "format = 10\n");
    std::ofstream(pack / "rules/saving.json", std::ios::binary) << R"({"checkpoints": ["room"]})";
    const auto kept = check_pack(pack);
    EXPECT_NE(told(kept, "game.toml", "format", "The game is saved in a room by itself"), nullptr)
        << all_of(kept);
}

TEST(pack_room_check, a_rooms_3d_models_their_clips_their_holders_and_the_packs_format_are_judged) {
    const fs::path pack = temp_root() / "room_check_models";
    fs::remove_all(pack);
    fs::copy(source / "packs/examples/small-outpost", pack, fs::copy_options::recursive);
    EXPECT_TRUE(check_pack(pack).empty()) << all_of(check_pack(pack));
    change(pack / "rooms/bay.json", R"("costume": "ships:astronaut")",
           R"("costume": "ships:cosmonaut")");
    change(pack / "rooms/bay.json", R"("part": "item_r")", R"("part": "tail")");
    change(pack / "rooms/bay.json", R"("tag": "stand",)", R"("tag": "dance",)");
    change(pack / "models/ships.json", R"({"clip": "Work", "loop": true})", R"("Toil")");
    change(pack / "game.toml", "format = 13", "format = 12");
    const auto found = check_pack(pack);
    for (const auto& [file, place, what] :
         {std::tuple{"rooms/bay.json", "actors[0] (crew).costume", "'cosmonaut'"},
          std::tuple{"rooms/bay.json", "objects[4] (hammer).held", "'tail'"},
          std::tuple{"rooms/bay.json", "objects[3] (officer)", "'dance'"},
          std::tuple{"models/ships.json", "'marine'", "'Toil'"},
          std::tuple{"game.toml", "format", "13"}}) {
        const auto* const p = told(found, file, place, what);
        ASSERT_NE(p, nullptr) << what << "\n" << all_of(found);
        EXPECT_FALSE(p->warning) << what;
    }
    // (One who walks on the floor needs a camera that sees it.)
    const fs::path level = temp_root() / "room_check_level";
    fs::remove_all(level);
    fs::copy(source / "packs/examples/small-outpost", level, fs::copy_options::recursive);
    change(level / "rooms/bay.json", R"("down": 20)", R"("down": 0)");
    const auto edge_on = check_pack(level);
    const auto* const floor =
        told(edge_on, "rooms/bay.json", "camera.walk", "sees no floor at y 410");
    ASSERT_NE(floor, nullptr) << all_of(edge_on);
    EXPECT_TRUE(floor->warning);
    // (One that cannot walk may be an actor, and its author is told.)
    const fs::path still = temp_root() / "room_check_still";
    fs::remove_all(still);
    fs::copy(source / "packs/examples/small-outpost", still, fs::copy_options::recursive);
    change(still / "rooms/bay.json", R"("costume": "ships:marine")",
           R"("costume": "ships:airlock")");
    change(still / "rooms/bay.json", R"("part": "item_r")", R"("part": "base_airlock_door_l")");
    const auto slides = check_pack(still);
    const auto* const p = told(slides, "rooms/bay.json", "actors[1] (mate)", "no clip to walk in");
    ASSERT_NE(p, nullptr) << all_of(slides);
    EXPECT_TRUE(p->warning);
}

TEST(pack_room_check, an_action_a_room_runs_needs_the_format_that_brought_it) {
    const auto pack = copy_of("action");
    const auto needs = [&](const std::string& more) {
        const auto script = text_of(pack / "scripts/wheel.lua");
        std::ofstream(pack / "scripts/wheel.lua", std::ios::binary | std::ios::app) << more;
        const auto found = check_pack(pack);
        std::ofstream(pack / "scripts/wheel.lua", std::ios::binary | std::ios::trunc) << script;
        return told(found, "game.toml", "format", "an action that a room runs") != nullptr;
    };
    const std::string offers = "\nstarspeed.action(\"mod.small-trade.ring\", function()\n"
                               "  return { handled = true, follow_up = \"\" }\nend)\n";
    const std::string runs = "starspeed.room_add(\"lamp_wheel\", function(r)\n"
                             "  r.action(\"mod.small-trade.ring\")\nend)\n";
    // (One that conversations alone use came long before.)
    EXPECT_FALSE(needs(offers));
    EXPECT_TRUE(needs(offers + runs));
    change(pack / "game.toml", "format = 11\n", "format = 13\n");
    EXPECT_FALSE(needs(offers + runs));
}
