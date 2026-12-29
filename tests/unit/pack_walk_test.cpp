// `starspeed --walk` makes every screen a game can be asked for, and says which it cannot and why;
// `--ending` says why the ending cannot be made.
#include "run_program.h"
#include "temp_root.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#ifdef STARSPEED_LAUNCHER

namespace {

namespace fs = std::filesystem;

const fs::path source = STARSPEED_SOURCE_DIR;

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

std::string quoted(const fs::path& p) {
    return "\"" + p.string() + "\"";
}

/// A copy of the fixture pack of files alone, in a folder of this test's, to change.
fs::path copy_of_pack(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / "walk" / name;
    fs::remove_all(to);
    fs::create_directories(to.parent_path());
    fs::copy(source / "tests/fixtures/own_data_pack", to, fs::copy_options::recursive);
    return to;
}

/// A copy of the example pack `name` (of packs/examples), in a folder of this test's, to change.
fs::path copy_of_example(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / "walk" / ("example_" + name);
    fs::remove_all(to);
    fs::create_directories(to.parent_path());
    fs::copy(source / "packs/examples" / name, to, fs::copy_options::recursive);
    return to;
}

/// A copy of small-trade under the name `name`, in a folder of this test's, to change.
fs::path copy_of_small_trade(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / "walk" / name;
    fs::remove_all(to);
    fs::create_directories(to.parent_path());
    fs::copy(source / "packs/examples/small-trade", to, fs::copy_options::recursive);
    return to;
}

/// Runs the program on `pack` with `options`; what it printed goes to `out`.
int launch(const fs::path& pack, const std::string& options, std::string& out) {
    const fs::path work = starspeed::test_files::temp_root() / "walk" / "run";
    fs::create_directories(work);
    const std::string command = quoted(STARSPEED_LAUNCHER) + " --data " + quoted(pack) +
                                " --save-dir " + quoted(work / "saves") + " --settings " +
                                quoted(work / "no_settings.toml") + " --no-sound --seed 3 " +
                                options;
    const int status = starspeed::test_files::run_program(command, work / "out.txt");
    out = starspeed::test_files::printed_text(work / "out.txt");
    return status;
}

/// The line of `said` that starts with `start` (empty if none).
std::string line_with(const std::string& said, const std::string& start) {
    const auto at = said.find(start);
    return at == std::string::npos ? std::string() : said.substr(at, said.find('\n', at) - at);
}

/// Gives the copy of the pack an ending: its layout, its picture and its fonts, and, if `scene`,
/// its scene. The outcome has `paragraphs` if `words`.
void give_ending(const fs::path& pack, bool words, bool scene) {
    auto toml = text_of(pack / "game.toml");
    const std::string from = "\"talks\"]";
    const auto at = toml.find(from);
    ASSERT_NE(at, std::string::npos);
    toml.replace(at, from.size(), "\"talks\", \"ending\"]");
    write(pack / "game.toml", toml);
    const std::string page =
        words ? ", \"paragraphs\": [\"The ship is home.\"], \"prompt\": \"Press a key\"" : "";
    write(pack / "layouts/ending.json",
          "{\"space\": [320, 200], \"shape\": \"tall\", \"text_colour\": 10,"
          " \"text_shade\": [0, 63, 0], \"fonts\": \"body\", \"text_font\": 0, \"title_font\": 1,"
          " \"stars\": {\"centre\": [159, 99], \"field\": [320, 200], \"spread\": 1},"
          " \"scene\": [0, 0], \"page\": {\"at\": [0, 0], \"width\": 320},"
          " \"narration\": {\"at\": [0, 20], \"width\": 320},"
          " \"closing_title\": [95, 1], \"closing_line\": [0, 190],"
          " \"planet\": {\"cut\": [0, 0, 32, 16], \"x\": 40, \"start\": 125, \"stop\": 1,"
          " \"gone\": -200}, \"glow\": [64, 95],"
          " \"fades\": [{\"from\": [0, 0, 0], \"to\": [63, 40, 0], \"colours\": [64, 79]}],"
          " \"outcomes\": [{\"name\": \"foothold\", \"passes\": [[0], [0]]" +
              page + "}]}");
    fs::copy_file(pack / "pictures/title.png", pack / "pictures/ending.png");
    if (scene) {
        fs::create_directories(pack / "scenes/2d");
        fs::copy_file(pack / "pictures/title.png", pack / "scenes/2d/ending_picture.png",
                      fs::copy_options::overwrite_existing);
        write(pack / "scenes/2d/ending.json",
              "{\"picture\": \"ending_picture.png\", \"space\": [32, 16], \"at\": [0, 0],"
              " \"frames\": [[0, 0, 32, 16]], \"loop\": [0], \"ticks_a_frame\": 255}");
    }
}

} // namespace

TEST(pack_walk, the_walk_reaches_the_chart_and_the_trade_page_of_each_species) {
    const auto pack = copy_of_pack("plain");
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 0) << said;
    EXPECT_NE(said.find("walk: chart"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: trade (species 2"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: trade (species 3"), std::string::npos) << said;
    EXPECT_NE(said.find(" made, 0 not made"), std::string::npos) << said;
}

TEST(pack_walk, the_walk_opens_each_place_a_new_game_starts_at) {
    const auto pack = copy_of_example("small-trade");
    write(pack / "rules/new_game.json", "{\"starts\": [{\"sequence\": \"credits\"}, "
                                        "{\"room\": \"store_room\", \"entry\": \"hall\"}]}");
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 0) << said;
    EXPECT_NE(said.find("walk: new game (sequence credits): made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: new game (room store_room, entry hall): made"), std::string::npos)
        << said;
}

TEST(pack_walk, an_ending_whose_outcomes_have_no_words_is_reported_with_the_words_it_lacks) {
    const auto pack = copy_of_pack("ending_no_words");
    give_ending(pack, false, true);
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 1) << said;
    EXPECT_NE(line_with(said, "walk: ending").find("paragraphs"), std::string::npos) << said;
    EXPECT_EQ(launch(pack, "--ending --shot " + quoted(pack / "x.png"), said), 1) << said;
    EXPECT_NE(said.find("paragraphs"), std::string::npos) << said;
}

TEST(pack_walk, an_ending_without_its_scene_is_reported_naming_the_scene) {
    const auto pack = copy_of_pack("ending_no_scene");
    give_ending(pack, true, false);
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 1) << said;
    EXPECT_NE(line_with(said, "walk: ending").find("scene"), std::string::npos) << said;
}

TEST(pack_walk, a_complete_ending_is_made) {
    const auto pack = copy_of_pack("ending_whole");
    give_ending(pack, true, true);
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 0) << said;
    EXPECT_NE(said.find("walk: ending: made"), std::string::npos) << said;
}

TEST(pack_walk, the_walk_of_a_flying_pack_makes_the_cockpit_the_page_of_flying_and_the_engine_room) {
    const auto pack = copy_of_example("small-flight");
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 0) << said;
    for (const char* line :
         {"walk: cockpit: made", "walk: flat_flight: made", "walk: engine_room: made"})
        EXPECT_NE(said.find(line), std::string::npos) << line << "\n" << said;
}

TEST(pack_walk, a_game_that_has_no_flying_parts_has_them_left_out_and_that_is_not_a_failure) {
    const auto pack = copy_of_example("small-trade");
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 0) << said;
    for (const char* line : {"walk: cockpit: left out", "walk: flat_flight: left out",
                             "walk: engine_room: left out"})
        EXPECT_NE(said.find(line), std::string::npos) << line << "\n" << said;
}

TEST(pack_walk, a_game_with_fights_and_no_cockpit_species_fails_the_walk_naming_what_to_give) {
    const auto pack = copy_of_example("small-flight");
    write(pack / "game.json", "{\"rules\": {\"journeys_must_be_paid\": true}}");
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 1) << said;
    EXPECT_NE(said.find("walk: cockpit: not made"), std::string::npos) << said;
    EXPECT_NE(line_with(said, "walk: flat_flight").find("fights.cockpit"), std::string::npos)
        << said;
}

TEST(pack_walk, a_screen_made_that_is_all_one_colour_fails_the_walk_naming_it_and_its_size) {
    const auto pack = copy_of_example("small-trade");
    // (A page whose ground, words and frame are the one colour draws nothing a player could read.)
    write(pack / "layouts/system_view.json",
          "{\"space\": [640, 360], \"shape\": \"square\","
          " \"title\": {\"x\": 0, \"width\": 640, \"y\": 8},"
          " \"frame\": {\"x\": 16, \"y\": 34, \"width\": 608, \"height\": 214},"
          " \"owner\": {\"x\": 28, \"y\": 46}, \"status\": {\"x\": 28, \"y\": 62},"
          " \"position\": {\"x\": 28, \"y\": 78},"
          " \"deposits_heading\": {\"x\": 28, \"y\": 164},"
          " \"deposits\": {\"x\": 36, \"y\": 182, \"columns\": 1, \"across\": 140,"
          " \"down\": 14},"
          " \"nothing\": {\"x\": 36, \"y\": 182}, \"message\": {\"x\": 28, \"y\": 214},"
          " \"menu\": {\"x\": 30, \"y\": 272, \"width\": 240, \"step\": 16},"
          " \"colours\": {\"background\": 5, \"text\": 5, \"dim\": 5, \"highlight\": 5,"
          " \"highlight_text\": 5, \"frame\": 5}}");
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 1) << said;
    const auto line = line_with(said, "walk: system_view (Lantern)");
    EXPECT_NE(line.find("not made: the picture is a single colour over its whole "),
              std::string::npos)
        << said;
    EXPECT_NE(line.find(" by "), std::string::npos) << line;
    // (The screens that draw something are made all the same.)
    EXPECT_NE(said.find("walk: chart: made"), std::string::npos) << said;
}

/// small-trade with a script that never ends once a game is begun.
fs::path pack_that_hangs(const std::string& name) {
    const auto pack = copy_of_small_trade(name);
    const auto script = pack / "scripts/wheel.lua";
    write(script, text_of(script) + "\nstarspeed.on(\"game_started\", function()"
                                    " print(\"hangs\") while true do end end)\n");
    return pack;
}

TEST(pack_walk, a_script_that_never_ends_fails_a_run_with_no_window_by_the_runs_own_limit) {
    const auto pack = pack_that_hangs("hangs");
    std::string said;
    EXPECT_EQ(launch(pack, "--walk --walk-ticks 20 --script-limit 5000000", said), 1) << said;
    EXPECT_NE(said.find("past the 5000000 instructions this run lets one call run"),
              std::string::npos)
        << said;
    // It is for a run with no window alone: a game played has no limit of the program's.
    EXPECT_EQ(launch(pack, "--script-limit 5000000", said), 2) << said;
    EXPECT_NE(said.find("--script-limit is for a run with no window"), std::string::npos) << said;
    EXPECT_EQ(launch(pack, "--walk --script-limit lots", said), 2) << said;
    EXPECT_NE(said.find("takes a whole number"), std::string::npos) << said;
}

TEST(pack_walk, the_walk_does_not_mix_with_the_other_ways_of_running) {
    const auto pack = copy_of_pack("clash");
    std::string said;
    EXPECT_EQ(launch(pack, "--walk-ticks 10", said), 2);
    EXPECT_EQ(launch(pack, "--walk-shots x", said), 2);
    EXPECT_EQ(launch(pack, "--walk --walk-ticks 0", said), 2);
    EXPECT_EQ(launch(pack, "--walk --keys key:a", said), 2);
    EXPECT_EQ(launch(pack, "--walk --replay x.txt", said), 2);
    EXPECT_EQ(launch(pack, "--walk --record x.txt", said), 2);
    EXPECT_EQ(launch(pack, "--walk --shot x.png", said), 2);
}

/// A mod of 3D scenes over the Long Ebb (the game of the repository whose fights are wide), in a
/// folder of mods of this test's: `lua` its script, `sets` its set files by name.
fs::path scene_mods(const std::string& name, const std::string& lua,
                    const std::vector<std::pair<std::string, std::string>>& sets) {
    const fs::path mods = starspeed::test_files::temp_root() / "walk" / ("scenes_" + name);
    fs::remove_all(mods);
    const fs::path mod = mods / "scenes";
    write(mod / "mod.toml", "id = \"walk-scenes\"\nname = \"Scenes the walk plays\"\n"
                            "version = \"1.0.0\"\nkind = \"lua\"\napi = 1\nexperimental = true\n");
    write(mod / "main.lua", lua);
    for (const auto& [set, text] : sets)
        write(mod / "scenes/3d" / (set + ".json"), text);
    return mods;
}

TEST(pack_walk, the_walk_plays_each_3d_scene_down_each_branch_and_says_which_fails) {
    // (A ship in sight from a camera off it, and the stars: a picture of more than one colour.)
    const std::string seen = R"({"format": 1,
      "bodies": [{"id": "tug", "model": "ships:tug", "owner": "player", "at": [0, -9000, 0]}],
      "cameras": {"wide": {"at": [-3000, -16000, 2200], "look": "tug", "fov": 50},
                  "close": {"of": "tug", "at": [0, 0, 0], "look_at": [0, 100, 0],
                            "avoid_hulls": false}}})";
    const std::string dark = R"({"format": 1, "sky": {"stars": false},
      "bodies": [{"id": "tug", "model": "ships:tug", "shown": false}],
      "cameras": {"wide": {"at": [0, -3000, 0], "look": "tug"}}})";
    const std::string lua = R"(
local ss = starspeed
ss.scene3d("branches", { set = "seen" }, function(s, args)
  s.view(s.camera("wide"))
  local first = s.choice({ answers = { "one", "two", "three" }, default = 1 })
  if first == 2 then
    s.choice({ answers = { "again", "not again" }, default = 1 })
  end
  s.wait(5)
end)
ss.scene3d("twice", { set = "seen", walk_args = { { n = 1 }, { n = 2 } } }, function(s, args)
  s.wait(5)
end)
ss.scene3d("black", { set = "dark" }, function(s, args) s.wait(40) end)
ss.scene3d("inside", { set = "seen" }, function(s, args)
  s.wait(3)
  s.view(s.camera("close"))
  s.wait(3)
end)
ss.scene3d("broken", { set = "seen" }, function(s, args)
  s.wait(2)
  s.body("nobody")
end)
ss.scene3d("bound", { set = "journey" }, function(s, args) s.wait(5) end)
ss.scene3d("here", { set = "at_ship" }, function(s, args) s.wait(5) end)
ss.scene3d("endless", { set = "seen", skip = "none" }, function(s, args)
  while true do s.wait(1000) end
end)
)";
    // (Sets in the system the journey is bound for and the one the ship is at: the walk's game has
    // no journey, and it plays them at each system of its cluster.)
    const std::string journey = R"({"format": 1, "system": {"at": "bound"},
      "bodies": [{"id": "tug", "model": "ships:tug", "owner": "player", "at": "sys.arrival"}],
      "cameras": {"wide": {"at": [-3000, -16000, 2200], "look": "tug", "fov": 50}}})";
    std::string at_ship = journey;
    at_ship.replace(at_ship.find("\"bound\""), 7, "\"here\"");
    const auto mods = scene_mods(
        "all", lua, {{"seen", seen}, {"dark", dark}, {"journey", journey}, {"at_ship", at_ship}});
    std::string said;
    // (A scene that never ends is played for 3000 ticks, not the 360000 of the walk's own ceiling.)
    EXPECT_EQ(launch(source / "games/long_ebb",
                     "--mods " + quoted(mods) + " --walk --walk-ticks 3000", said),
              1)
        << said;
    // (The default answers, then the second and the third at the first choice, then the second at
    // the choice the second leads to.)
    EXPECT_NE(said.find("walk: scene3d (branches): made (4 playings)"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: scene3d (twice): made (2 playings)"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: scene3d (bound): made (7 playings)"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: scene3d (here): made (7 playings)"), std::string::npos) << said;
    EXPECT_NE(line_with(said, "walk: scene3d (black): not made: with the arguments {}: ")
                  .find("its picture is all one colour at every tick looked at"),
              std::string::npos)
        << said;
    EXPECT_NE(line_with(said, "walk: scene3d (inside): not made: ")
                  .find("the camera 'close' is inside the hull of 'tug' at the tick 3"),
              std::string::npos)
        << said;
    const auto broken = line_with(said, "walk: scene3d (broken): not made: ");
    EXPECT_NE(broken.find("its script failed: "), std::string::npos) << said;
    EXPECT_NE(broken.find("nobody"), std::string::npos) << said;
    EXPECT_NE(line_with(said, "walk: scene3d (endless): not made: ")
                  .find("still playing after 3000 ticks, waits for nothing the player does, "
                        "and cannot be skipped"),
              std::string::npos)
        << said;
}

TEST(pack_walk, a_scene_s_failing_branch_is_named_by_its_answers) {
    const std::string seen = R"({"format": 1,
      "bodies": [{"id": "tug", "model": "ships:tug", "owner": "player", "at": [0, -9000, 0]}],
      "cameras": {"wide": {"at": [-3000, -16000, 2200], "look": "tug", "fov": 50}}})";
    const std::string lua = R"(
starspeed.scene3d("fork", { set = "seen" }, function(s, args)
  local i = s.choice({ answers = { "stay", "go" }, default = 1 })
  if i == 2 then s.body("gone") end
  s.wait(5)
end)
)";
    const auto mods = scene_mods("fork", lua, {{"seen", seen}});
    std::string said;
    EXPECT_EQ(launch(source / "games/long_ebb", "--mods " + quoted(mods) + " --walk", said), 1)
        << said;
    EXPECT_NE(said.find("walk: scene3d (fork): not made: with the arguments {}, answered 2: its "
                        "script failed: "),
              std::string::npos)
        << said;
}

TEST(pack_walk, once_a_scene_is_seen_not_to_end_its_other_playings_are_played_for_a_while) {
    const std::string seen = R"({"format": 1,
      "bodies": [{"id": "tug", "model": "ships:tug", "owner": "player", "at": [0, -9000, 0]}],
      "cameras": {"wide": {"at": [-3000, -16000, 2200], "look": "tug", "fov": 50}}})";
    const std::string lua = R"(
starspeed.scene3d("loop", { set = "seen" }, function(s, args)
  s.choice({ answers = { "stay", "go" }, default = 1 })
  while true do s.wait(500) end
end)
)";
    const auto mods = scene_mods("loop", lua, {{"seen", seen}});
    std::string said;
    EXPECT_EQ(launch(source / "games/long_ebb",
                     "--mods " + quoted(mods) + " --walk --walk-ticks 20000", said),
              0)
        << said;
    EXPECT_NE(said.find("walk: scene3d (loop): made (2 playings; one is still playing after 20000 "
                        "ticks: it plays until the player skips it or answers otherwise (the "
                        "playings after it were played for 4200 ticks at the most))"),
              std::string::npos)
        << said;
}

TEST(pack_walk, a_scene_in_a_system_of_a_cluster_with_none_is_reported) {
    const auto pack = copy_of_pack("no_systems");
    // (The game's first menu starts it in a cluster it has not: the walk's game has no systems.)
    write(pack / "menus.json",
          R"({"first": "main", "pages": {"main": {"choices": [
              {"label": "New game", "action": "new_game", "cluster": 7}]}}})");
    const std::string lua = R"(
starspeed.scene3d("there", {}, function(s, args) s.wait(5) end)
)";
    const auto mods =
        scene_mods("no_systems", lua, {{"there", R"({"format": 1, "system": {"at": "trigger"},
                                    "bodies": [{"id": "a", "model": "ships:1"}]})"}});
    std::string said;
    EXPECT_EQ(launch(pack, "--mods " + quoted(mods) + " --walk", said), 1) << said;
    EXPECT_NE(said.find("walk: scene3d (there): not played: its set is in a system of the cluster "
                        "(\"trigger\"), and the walk's cluster has none"),
              std::string::npos)
        << said;
}


TEST(pack_walk, the_walk_enters_each_room_from_each_entry_and_acts_on_each_object) {
    std::string said;
    EXPECT_EQ(launch(source / "packs/examples/small-trade", "--walk", said), 0) << said;
    EXPECT_NE(said.find("walk: room (lamp_wheel): made ("), std::string::npos) << said;
    EXPECT_NE(said.find("walk: room (store_room): made ("), std::string::npos) << said;
    EXPECT_NE(line_with(said, "walk: room (store_room)").find(" clicks)"), std::string::npos);
}

TEST(pack_walk, a_room_whose_handler_never_returns_or_whose_walk_to_is_not_reached_fails_the_walk) {
    // A handler that waits for ever: the walk plays it for --walk-ticks, and names it.
    auto pack = copy_of_small_trade("room_endless");
    auto script = text_of(pack / "scripts/wheel.lua");
    const std::string ledger = "  function ledger:on_click()\n";
    auto at = script.find(ledger);
    ASSERT_NE(at, std::string::npos);
    script.insert(at + ledger.size(), "    while true do r.wait(1) end\n");
    write(pack / "scripts/wheel.lua", script);
    std::string said;
    EXPECT_EQ(launch(pack, "--walk --walk-ticks 600", said), 1) << said;
    const auto line = line_with(said, "walk: room (store_room)");
    EXPECT_NE(line.find("not made: acting on 'ledger': the handler of 'ledger' has not returned "
                        "after 600 ticks"),
              std::string::npos)
        << said;
    // A walk_to the captain cannot reach (in the area behind the counter): named.
    pack = copy_of_small_trade("room_short");
    auto set = text_of(pack / "rooms/store_room.json");
    const std::string walk_to = "\"walk_to\": [442, 314]";
    at = set.find(walk_to);
    ASSERT_NE(at, std::string::npos);
    set.replace(at, walk_to.size(), "\"walk_to\": [500, 290]");
    write(pack / "rooms/store_room.json", set);
    EXPECT_EQ(launch(pack, "--walk", said), 1) << said;
    EXPECT_NE(line_with(said, "walk: room (store_room)")
                  .find("acting on 'ledger': the player's actor ends short of the walk_to of "
                        "'ledger'"),
              std::string::npos)
        << said;
    // A script that fails as the room is entered: named, from its entry.
    pack = copy_of_small_trade("room_fails");
    script = text_of(pack / "scripts/wheel.lua");
    const std::string opening = "ss.room(\"store_room\", function(r, args)\n";
    at = script.find(opening);
    ASSERT_NE(at, std::string::npos);
    script.insert(at + opening.size(), "  r.object(\"nothing_here\")\n");
    write(pack / "scripts/wheel.lua", script);
    EXPECT_EQ(launch(pack, "--walk", said), 1) << said;
    EXPECT_NE(line_with(said, "walk: room (store_room)").find("not made: entered: its script failed"),
              std::string::npos)
        << said;
}

TEST(pack_walk, a_room_is_tried_alone_with_its_entry_clicks_and_answers) {
    const auto shot = starspeed::test_files::temp_root() / "walk" / "room.png";
    fs::remove(shot);
    std::string said;
    EXPECT_EQ(launch(source / "packs/examples/small-trade",
                     "--room store_room --entry hall --clicks \"520,250\" --answers 1 --ticks 900 "
                     "--shot " +
                         quoted(shot) + " --shot-tick 400",
                     said),
              0)
        << said;
    EXPECT_NE(said.find("wrote "), std::string::npos) << said;
    EXPECT_NE(said.find("room store_room: in the room after"), std::string::npos) << said;
    EXPECT_TRUE(fs::is_regular_file(shot));
    // The ticks told are the ticks played: five for --ticks 5, none for --ticks 0 (whose picture's tick never
    // comes, which is said as such, not as the room left).
    EXPECT_EQ(launch(source / "packs/examples/small-trade", "--room store_room --ticks 5", said), 0) << said;
    EXPECT_NE(said.find("room store_room: in the room after 5 ticks"), std::string::npos) << said;
    fs::remove(shot);
    EXPECT_EQ(launch(source / "packs/examples/small-trade",
                     "--room store_room --ticks 0 --shot " + quoted(shot), said),
              1)
        << said;
    EXPECT_NE(said.find("room store_room: in the room after 0 ticks"), std::string::npos) << said;
    EXPECT_NE(said.find("its tick 0 did not come in the 0 ticks run: no picture"), std::string::npos) << said;
    EXPECT_FALSE(fs::exists(shot));
    // With --answers, a page opened over the room is closed at once: a picture asked for at the tick it is closed
    // is the room's (small-rooms' trade page, opened by Maren's talk at tick 277 as this run plays it), not lost.
    EXPECT_EQ(launch(source / "packs/examples/small-rooms",
                     "--room chandlery --entry street --clicks 1088,340 --answers 1 --ticks 900 --shot " +
                         quoted(shot) + " --shot-tick 277",
                     said),
              0)
        << said;
    EXPECT_NE(said.find("(tick 277)"), std::string::npos) << said;
    EXPECT_TRUE(fs::exists(shot));
    // A room that is not, an entry it has not, and options that need --room or do not mix.
    EXPECT_EQ(launch(source / "packs/examples/small-trade", "--room nowhere --ticks 5", said), 1);
    EXPECT_NE(said.find("room nowhere: no script registered a room called 'nowhere'"),
              std::string::npos)
        << said;
    EXPECT_EQ(launch(source / "packs/examples/small-trade",
                     "--room store_room --entry attic --ticks 5", said),
              1);
    EXPECT_NE(said.find("no entry 'attic'"), std::string::npos) << said;
    for (const char* wrong : {"--entry hall", "--clicks \"1,2\"", "--room a --walk",
                              "--room a --scene3d b", "--room a --log", "--room a --clicks x",
                              "--room a --clicks \"1,2;3\""})
        EXPECT_EQ(launch(source / "packs/examples/small-trade", wrong, said), 2) << wrong;
}

TEST(pack_walk, the_walk_writes_a_picture_of_each_screen_it_makes_and_of_no_other) {
    // (Two scenes: one that fails after it has shown something, whose picture must not pass for the
    // next one's.)
    const auto pack = copy_of_example("small-flight");
    const auto dir = starspeed::test_files::temp_root() / "walk" / "shots";
    fs::remove_all(dir);
    const auto main = pack / "scripts/raiders.lua";
    write(main, text_of(main) +
                    "\nstarspeed.scene3d('aaa_fails', {set = 'ashgate_hail'}, function(s)\n"
                    "  s.wait(20)\n  error('stops here')\nend)\n");
    std::string said;
    EXPECT_EQ(launch(pack, "--walk --walk-shots " + quoted(dir), said), 1) << said;
    EXPECT_NE(said.find("walk: scene3d (aaa_fails): not made"), std::string::npos) << said;
    int made = 0, files = 0;
    for (auto at = said.find(": made"); at != std::string::npos; at = said.find(": made", at + 1))
        ++made;
    for (const auto& file : fs::directory_iterator(dir)) {
        ++files;
        EXPECT_GT(fs::file_size(file.path()), 100u) << file.path();
    }
    EXPECT_EQ(files, made) << said;
    EXPECT_NE(said.find("walk: wrote " + std::to_string(files) + " pictures"), std::string::npos)
        << said;
    EXPECT_FALSE(fs::exists(dir / "scene3d-aaa_fails.png"));
    EXPECT_TRUE(fs::exists(dir / "chart.png"));
    EXPECT_TRUE(fs::exists(dir / "scene3d-ashgate_hail.png"));
}

TEST(pack_walk, a_stations_approach_is_tried_alone_and_says_how_far_off_it_is) {
    const auto pack = source / "packs/examples/small-flight";
    const auto shot = starspeed::test_files::temp_root() / "walk" / "station.png";
    fs::remove(shot);
    std::string said;
    EXPECT_EQ(launch(pack, "--station haven --shot " + quoted(shot), said), 0) << said;
    EXPECT_NE(line_with(said, "station haven.arm: ").find(" metres) from where the ship starts"),
              std::string::npos)
        << said;
    EXPECT_TRUE(fs::exists(shot));
    EXPECT_EQ(launch(pack, "--station haven.attic --shot " + quoted(shot), said), 1);
    EXPECT_NE(said.find("are: haven.arm"), std::string::npos) << said;
    EXPECT_EQ(launch(source / "packs/examples/small-trade", "--station quay --shot " + quoted(shot),
                     said),
              1);
    EXPECT_NE(said.find("It has no stations"), std::string::npos) << said;
    EXPECT_EQ(launch(pack, "--station haven --encounter x", said), 2);
}

TEST(pack_walk, a_script_tests_a_packs_rules_with_no_screen) {
    const auto pack = copy_of_small_trade("script");
    write(pack / "scripts/wheel.lua",
          "local ss = starspeed\nlocal rules = require('scripts.rules')\n"
          "ss.on('named:debt_called', function(e)\n  print('heard ' .. e.by .. ' ' .. rules.owed)\n"
          "  if e.by == 'nobody' then error('no one calls') end\nend)\n");
    write(pack / "scripts/rules.lua", "return {owed = 1}\n");
    const auto tried = starspeed::test_files::temp_root() / "walk" / "tried.lua";
    const auto run = [&](const std::string& text, std::string& said) {
        write(tried, text);
        return launch(pack, "--script " + quoted(tried), said);
    };
    std::string said;
    // (The module is the one the pack's own handler has, the game is being played, and what the
    // script raises is told as it ends.)
    EXPECT_EQ(
        run("local rules = require('scripts.rules')\nrules.owed = "
            "7\nassert(starspeed.game.playing())\n"
            "starspeed.vars.set_any('owed', 3)\nassert(starspeed.vars.get('owed') == 3)\n"
            "assert(starspeed.random(5) < 5)\nstarspeed.emit('debt_called', {by = 'Morrow'})\n",
            said),
        0)
        << said;
    EXPECT_NE(said.find("heard Morrow 7"), std::string::npos) << said;
    EXPECT_NE(said.find("tried.lua: done"), std::string::npos) << said;
    EXPECT_EQ(run("local x = 1\nassert(x == 2, 'x is not two')\n", said), 1);
    EXPECT_NE(said.find("x is not two"), std::string::npos) << said;
    EXPECT_NE(said.find("tried.lua:2:"), std::string::npos) << said;
    EXPECT_EQ(run("this is no script\n", said), 1) << said;
    // (One that never ends is ended by the run's own limit.)
    write(tried, "while true do end\n");
    EXPECT_EQ(launch(pack, "--script-limit 5000000 --script " + quoted(tried), said), 1) << said;
    EXPECT_NE(said.find("past the 5000000 instructions this run"), std::string::npos) << said;
    EXPECT_EQ(run("starspeed.emit('debt_called', {by = 'nobody'})\n", said), 1)
        << "a handler that fails fails the run: " << said;
    EXPECT_EQ(launch(pack, "--script nowhere.lua", said), 1) << said;
    EXPECT_EQ(launch(pack, "--script a.lua --walk", said), 2) << said;
}

TEST(pack_walk, a_room_of_a_thousand_choices_one_after_another_keeps_its_branches_to_the_ceiling) {
    // (Each playing meets a thousand choices of two answers: a branch for each other answer of
    // each would be a list of hundreds of thousands, each up to a thousand answers long. The walk
    // keeps no more branches than it can play under its ceiling of playings.)
    const auto pack = copy_of_small_trade("room_choices");
    auto script = text_of(pack / "scripts/wheel.lua");
    const std::string ledger = "  function ledger:on_click()\n";
    const auto at = script.find(ledger);
    ASSERT_NE(at, std::string::npos);
    script.insert(at + ledger.size(),
                  "    for i = 1, 1000 do r.choice({ by = captain, words = \"Q\", default = 1, "
                  "answers = { \"a\", \"b\" } }) end\n");
    write(pack / "scripts/wheel.lua", script);
    std::string said;
    const auto began = std::chrono::steady_clock::now();
    EXPECT_EQ(launch(pack, "--walk", said), 0) << said;
    const auto took = std::chrono::steady_clock::now() - began;
    EXPECT_NE(line_with(said, "walk: room (store_room)")
                  .find("stopped at the walk's technical ceiling of 1024 playings"),
              std::string::npos)
        << said;
    EXPECT_LT(std::chrono::duration_cast<std::chrono::seconds>(took).count(), 600);
}

#endif
