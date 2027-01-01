// The example packs, packs/examples/small-trade, small-flight, small-rooms and small-outpost: small
// games that a new author copies, the first of files and one short script that runs its lamp wheel
// (a room), the second of files and one script that flies and fights, the third the sprite and room
// layer in one place (its rooms played through their screens in room_example_test.cpp). Each passes
// the pack tool's check and its provenance check, every screen the game can be asked for is made,
// and each recording in its recordings/ ends on the screen its first line names. (small-trade's
// ending is made too; small-flight's fight and the way the check judges what a flying pack must
// give are tried at the end.)
#include "pack/pack_tool.h"
#include "run_program.h"
#include "temp_root.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <vector>

#ifdef STARSPEED_LAUNCHER

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;

const fs::path source = STARSPEED_SOURCE_DIR;
const fs::path example = source / "packs/examples/small-trade";
const fs::path flight = source / "packs/examples/small-flight";
const fs::path rooms = source / "packs/examples/small-rooms";
const fs::path outpost = source / "packs/examples/small-outpost";

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::string quoted(const fs::path& p) {
    return "\"" + p.string() + "\"";
}

std::string all_of(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

/// Runs the program on the pack at `pack` with `options`; what it printed goes to `out`.
int launch(const fs::path& pack, const std::string& options, std::string& out) {
    const fs::path work = starspeed::test_files::temp_root() / "example_pack";
    fs::create_directories(work);
    const std::string command = quoted(STARSPEED_LAUNCHER) + " --data " + quoted(pack) +
                                " --save-dir " + quoted(work / "saves") + " --settings " +
                                quoted(work / "no_settings.toml") + " --no-sound --seed 3 " +
                                options;
    const int status = starspeed::test_files::run_program(command, work / "out.txt");
    out = starspeed::test_files::printed_text(work / "out.txt");
    return status;
}

/// The recordings of `pack`, sorted by name.
std::vector<fs::path> recordings_of(const fs::path& pack) {
    std::vector<fs::path> found;
    if (fs::is_directory(pack / "recordings"))
        for (const auto& e : fs::directory_iterator(pack / "recordings"))
            if (e.path().extension() == ".input")
                found.push_back(e.path());
    std::ranges::sort(found);
    return found;
}

/// The screen a recording's line `# expect-screen: <name>` names (empty if it has none).
std::string expected_screen(const fs::path& recording) {
    std::ifstream in(recording);
    const std::string key = "# expect-screen:";
    for (std::string line; std::getline(in, line);)
        if (line.rfind(key, 0) == 0) {
            auto name = line.substr(key.size());
            name.erase(0, name.find_first_not_of(" \t"));
            name.erase(name.find_last_not_of(" \t\r") + 1);
            return name;
        }
    return {};
}

/// A copy of the example `from` in a folder of this test's, to break.
fs::path copy_of(const fs::path& from, const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / "example_pack" / name;
    fs::remove_all(to);
    fs::create_directories(to.parent_path());
    fs::copy(from, to, fs::copy_options::recursive);
    return to;
}

fs::path copy_of_example(const std::string& name) {
    return copy_of(example, name);
}

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

/// Whether some problem names `file` and a place with `place` in it, and says `what`.
bool has_problem(const std::vector<problem>& found, std::string_view file, std::string_view place,
                 std::string_view what) {
    return std::ranges::any_of(found, [&](const problem& p) {
        return p.file == file && p.place.find(place) != std::string::npos &&
               p.what.find(what) != std::string::npos;
    });
}

/// Gives the copy's one ending outcome the text `outcome` (after its name and passes).
void set_outcome(const fs::path& pack, const std::string& outcome) {
    auto text = text_of(pack / "layouts/ending.json");
    const auto at = text.find("\"outcomes\"");
    ASSERT_NE(at, std::string::npos);
    text.erase(at);
    text += "\"outcomes\": [{\"name\": \"dawn_berth\", \"passes\": [[0], []]" + outcome + "}]}\n";
    write(pack / "layouts/ending.json", text);
}

} // namespace

TEST(example_pack, the_pack_passes_the_check) {
    ASSERT_TRUE(fs::is_regular_file(example / "game.toml")) << example;
    const auto found = check_pack(example);
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(example_pack, every_file_is_in_the_ledger_with_its_hash_and_licence) {
    ASSERT_TRUE(fs::is_regular_file(example / "ASSETS.toml")) << example;
    const auto found = check_provenance(example, example / "ASSETS.toml");
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(example_pack, the_walk_makes_every_screen_the_game_has) {
    std::string said;
    EXPECT_EQ(launch(example, "--walk", said), 0) << said;
    EXPECT_NE(said.find(" made, 0 not made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: ending: made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: chart: made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: trade (species 2"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: talk (species 2"), std::string::npos) << said;
}

TEST(example_pack, one_page_is_pictured_by_a_mod_that_opens_it_as_the_chart_comes_up) {
    // The recipe of testing.md ("A picture of one page"), as it is written there.
    const fs::path work = starspeed::test_files::temp_root() / "example_pack" / "one_page";
    fs::remove_all(work);
    write(work / "pages/one-page/mod.toml", "id = \"one-page\"\nname = \"One page\"\n"
                                            "version = \"1.0.0\"\nkind = \"lua\"\napi = 1\n"
                                            "experimental = true\n");
    const auto main_with = [&](const std::string& open) {
        write(work / "pages/one-page/main.lua",
              "local ss = starspeed\nlocal asked = false\nss.on(\"chart_opened\", function(e)\n"
              "    if asked then return end\n    asked = true\n    ss.screen.open(" +
                  open + ")\nend)\n");
    };
    write(work / "new-game.input",
          "starspeed-input 1\nseed 3\nintro 0\n10 down key:return\n11 up key:return\n40 end\n");
    const struct {
        const char* open;
        const char* screen;
    } pages[] = {{R"("system_view", {system = 2})", "screen system_view"},
                 {R"("trade", {species = 3})", "screen trade"},
                 {R"("ending", {outcome = "dawn_berth"})", "screen ending"}};
    for (const auto& page : pages) {
        main_with(page.open);
        const fs::path shot = work / "page.png";
        fs::remove(shot);
        std::string said;
        EXPECT_EQ(launch(example,
                         "--mods " + quoted(work / "pages") + " --replay " +
                             quoted(work / "new-game.input") + " --shot " + quoted(shot),
                         said),
                  0)
            << said;
        EXPECT_NE(said.find(page.screen), std::string::npos) << page.open << "\n" << said;
        EXPECT_EQ(said.find("is not done"), std::string::npos) << said;
        EXPECT_TRUE(fs::is_regular_file(shot)) << said;
    }
}

TEST(example_pack,
     the_music_recipe_asks_for_each_screens_tune_through_the_chart_a_page_a_trade_and_a_talk) {
    // The recipe of sound.md ("Music for a screen") as a mod over small-trade, its music requests
    // printed as well as made, played through the game: New game, the chart; Quay reached, its
    // page; the trading page and back (Escape); a talk with Pell (Go on, then Leave) and back; the
    // page left (its Leave), the chart again.
    const fs::path work = starspeed::test_files::temp_root() / "example_pack" / "screen_music";
    fs::remove_all(work);
    const auto page = text_of(source / "docs/modding/experimental/sound.md");
    const auto from = page.find("```lua\n", page.find("## Music for a screen"));
    const auto to = page.find("```", from + 7);
    ASSERT_NE(from, std::string::npos);
    ASSERT_NE(to, std::string::npos);
    auto recipe = page.substr(from + 7, to - from - 7);
    const std::string asked = "ss.music(tune)";
    const auto at = recipe.find(asked);
    ASSERT_NE(at, std::string::npos);
    recipe.replace(at, asked.size(), "print(\"music \" .. tune) ss.music(tune)");
    write(work / "mods/music/mod.toml", "id = \"music\"\nname = \"Music\"\nversion = \"1.0.0\"\n"
                                        "kind = \"lua\"\napi = 1\nexperimental = true\n");
    write(work / "mods/music/main.lua", recipe);
    auto keys = text_of(example / "recordings/system.input");
    keys.erase(keys.find("200 end"));
    keys += "150 down key:down\n151 up key:down\n160 down key:return\n161 up key:return\n"
            "250 down key:escape\n251 up key:escape\n300 down key:up\n301 up key:up\n"
            "310 down key:return\n311 up key:return\n360 pointer 356 626\n361 pointer 358 628\n"
            "370 down mouse:left\n371 up mouse:left\n420 pointer 928 626\n421 pointer 930 628\n"
            "430 down mouse:left\n431 up mouse:left\n480 down key:down\n481 up key:down\n"
            "490 down key:down\n491 up key:down\n500 down key:return\n501 up key:return\n600 end\n";
    write(work / "screens.input", keys);
    std::string said;
    EXPECT_EQ(
        launch(example,
               "--mods " + quoted(work / "mods") + " --replay " + quoted(work / "screens.input"),
               said),
        0)
        << said;
    EXPECT_NE(said.find("screen chart"), std::string::npos) << said;
    std::vector<std::string> tunes;
    std::istringstream lines(said);
    for (std::string line; std::getline(lines, line);)
        if (const auto m = line.find("mod music: music "); m != std::string::npos)
            tunes.push_back(line.substr(m + 17));
    EXPECT_EQ(tunes, (std::vector<std::string>{"music.travel", "music.business", "music.business",
                                               "music.travel"}))
        << said;
}

TEST(example_pack, the_ending_is_made_and_written_as_a_picture) {
    const fs::path shot = starspeed::test_files::temp_root() / "example_pack" / "ending.png";
    fs::create_directories(shot.parent_path());
    fs::remove(shot);
    std::string said;
    EXPECT_EQ(launch(example, "--ending --shot " + quoted(shot), said), 0) << said;
    EXPECT_TRUE(fs::is_regular_file(shot)) << said;
}

TEST(example_pack, the_check_reports_each_system_picture_the_page_looks_for_and_does_not_find) {
    const auto pack = copy_of_example("no_system_pictures");
    for (const char* name : {"lantern", "quay", "wick"})
        fs::remove(pack / "pictures/systems" / (std::string(name) + ".png"));
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "clusters/1.json", "'Lantern'", "pictures/systems/lantern.png"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "clusters/1.json", "'Quay'", "pictures/systems/quay.png"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "clusters/1.json", "'Wick'", "pictures/systems/wick.png"))
        << all_of(found);
    EXPECT_EQ(found.size(), 3u) << all_of(found); // (once for each; Tallow and Ember have theirs)
}

TEST(example_pack, the_check_finds_a_system_picture_where_the_page_does_and_only_there) {
    // Wick named "Wick's Rest": a picture by the name as it is ("wick's rest.png") is not read, as
    // the page reads none at a path that is not plain, so the check says so.
    const auto pack = copy_of_example("system_picture_plain_name");
    auto text = text_of(pack / "clusters/1.json");
    const auto at = text.find("\"Wick\"");
    ASSERT_NE(at, std::string::npos);
    text.replace(at, 6, "\"Wick's Rest\"");
    write(pack / "clusters/1.json", text);
    fs::rename(pack / "pictures/systems/wick.png", pack / "pictures/systems/wick's rest.png");
    const auto pictures = [](const std::vector<problem>& found) {
        std::vector<problem> about;
        for (const auto& p : found)
            if (p.what.find("pictures/systems") != std::string::npos)
                about.push_back(p);
        return about;
    };
    auto found = pictures(check_pack(pack));
    EXPECT_TRUE(has_problem(found, "clusters/1.json", "'Wick's Rest'",
                            "looks for the picture pictures/systems/wicks-rest.png"))
        << all_of(found);
    EXPECT_TRUE(has_problem(found, "clusters/1.json", "'Wick's Rest'",
                            "pictures/systems/wick's rest.png is not read"))
        << all_of(found);
    EXPECT_EQ(found.size(), 1u) << all_of(found);
    // At its plain name the check finds it, as the page does.
    fs::rename(pack / "pictures/systems/wick's rest.png", pack / "pictures/systems/wicks-rest.png");
    found = pictures(check_pack(pack));
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(example_pack,
     the_check_tells_a_system_name_with_no_readable_file_name_and_two_names_of_one_file) {
    // Tallow renamed with letters beyond ASCII alone: no file name can be read for it, and the
    // check says that, not to add a file the page would never read. Ember renamed "Wick!" and Wick
    // both come to wick.png, which is a warning.
    const auto pack = copy_of_example("system_picture_names");
    auto text = text_of(pack / "clusters/1.json");
    for (const auto& [from, to] : std::vector<std::pair<std::string, std::string>>{
             {"\"Tallow\"", "\"\xC3\x89\xC3\x89\""}, {"\"Ember\"", "\"Wick!\""}}) {
        const auto at = text.find(from);
        ASSERT_NE(at, std::string::npos);
        text.replace(at, from.size(), to);
    }
    write(pack / "clusters/1.json", text);
    std::vector<problem> about;
    for (const auto& p : check_pack(pack))
        if (p.file == "clusters/1.json")
            about.push_back(p);
    EXPECT_TRUE(has_problem(about, "clusters/1.json", "system 3",
                            "its name has no file name the game can read"))
        << all_of(about);
    EXPECT_FALSE(has_problem(about, "clusters/1.json", "system 3", "add that picture"))
        << all_of(about);
    const auto twice = std::ranges::find_if(about, [](const problem& p) {
        return p.place.find("system 4") != std::string::npos &&
               p.what.find("pictures/systems/wick.png") != std::string::npos;
    });
    ASSERT_NE(twice, about.end()) << all_of(about);
    EXPECT_TRUE(twice->warning);
    EXPECT_NE(twice->what.find("as system 2 ('Wick')"), std::string::npos) << twice->what;
    EXPECT_EQ(about.size(), 2u) << all_of(about);
}

TEST(example_pack, a_game_with_no_system_page_picture_is_told_nothing_of_system_pictures) {
    const auto pack = copy_of_example("no_system_picture_area");
    fs::remove_all(pack / "pictures/systems");
    fs::remove(pack / "layouts/system_view.json");
    const auto found = check_pack(pack);
    EXPECT_FALSE(std::ranges::any_of(found, [](const problem& p) {
        return p.what.find("pictures/systems") != std::string::npos;
    })) << all_of(found);
}

TEST(example_pack, an_ending_outcome_that_gives_a_picture_and_no_words_is_accepted_and_shown) {
    const auto pack = copy_of_example("picture_only_ending");
    set_outcome(pack, ", \"cut\": [0, 0, 220, 220]");
    const auto found = check_pack(pack);
    EXPECT_TRUE(found.empty()) << all_of(found);
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 0) << said;
    EXPECT_NE(said.find("walk: ending: made"), std::string::npos) << said;
    const fs::path shot = starspeed::test_files::temp_root() / "example_pack" / "picture_only.png";
    fs::remove(shot);
    EXPECT_EQ(launch(pack, "--ending --shot " + quoted(shot), said), 0) << said;
    EXPECT_TRUE(fs::is_regular_file(shot)) << said;
}

TEST(example_pack, an_ending_outcome_with_neither_words_nor_a_picture_is_refused_saying_what_to_give) {
    const auto pack = copy_of_example("no_words_no_picture_ending");
    set_outcome(pack, "");
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 1) << said;
    EXPECT_NE(said.find("walk: ending: not made: the outcome 'dawn_berth' of layouts/ending.json has "
                        "no 'paragraphs' and no picture, and the game has no other words for its "
                        "ending: give it 'paragraphs', or its picture ('scene' or 'cut')"),
              std::string::npos)
        << said;
    EXPECT_EQ(launch(pack, "--ending --shot " + quoted(pack / "x.png"), said), 1) << said;
}

TEST(example_pack, each_recording_ends_on_the_screen_its_first_line_names) {
    const auto recordings = recordings_of(example);
    ASSERT_FALSE(recordings.empty()) << (example / "recordings");
    for (const auto& recording : recordings) {
        const auto want = expected_screen(recording);
        ASSERT_FALSE(want.empty()) << recording << " has no '# expect-screen: <name>' line";
        std::string said;
        EXPECT_EQ(launch(example, "--replay " + quoted(recording), said), 0)
            << recording << "\n" << said;
        EXPECT_NE(said.find(", screen " + want + ","), std::string::npos)
            << recording << " should end on " << want << "\n" << said;
    }
}

namespace {

/// Replays `keys` (recording lines) on `pack` after New game on the title; returns what the replay
/// printed (its last line says the screen it ended on and the game's state hash).
std::string replay_chart(const fs::path& pack, const std::string& keys, const std::string& name) {
    const auto file = starspeed::test_files::temp_root() / "example_pack" / (name + ".input");
    write(file, "starspeed-input 1\nseed 3\nintro 0\n10 down key:return\n11 up key:return\n" + keys +
                    "300 end\n");
    std::string said;
    EXPECT_EQ(launch(pack, "--replay " + quoted(file), said), 0) << said;
    return said;
}

/// The ", screen <name>," and ", state <hash>" a replay ended with, together.
std::string ending_of(const std::string& said) {
    const auto at = said.rfind(", screen ");
    return at == std::string::npos ? said : said.substr(at);
}

/// A key tapped at `tick`.
std::string tap(int tick, const std::string& key) {
    return std::to_string(tick) + " down " + key + "\n" + std::to_string(tick + 1) + " up " + key +
           "\n";
}

} // namespace

TEST(example_pack, the_chart_map_is_drawn_from_its_picture_and_marks_the_chosen_system) {
    const auto work = starspeed::test_files::temp_root() / "example_pack";
    const auto shot = work / "map_chosen.png";
    fs::remove(shot);
    const auto file = work / "map_chosen.input";
    write(file, "starspeed-input 1\nseed 3\nintro 0\n10 down key:return\n11 up key:return\n" +
                    tap(40, "key:down") + "200 end\n");
    std::string said;
    EXPECT_EQ(launch(example, "--replay " + quoted(file) + " --shot " + quoted(shot), said), 0)
        << said;
    EXPECT_EQ(said.find("chart_table"), std::string::npos)
        << "the map's picture is found (a missing one is told on the error output)\n"
        << said;
    EXPECT_TRUE(fs::is_regular_file(shot)) << said;
    // (A pack whose picture is gone is shown the plain chart, and says so.)
    const auto bare = copy_of_example("chart_without_its_picture");
    fs::remove(bare / "pictures" / "chart_table.png");
    EXPECT_EQ(launch(bare, "--replay " + quoted(file), said), 0) << said;
    EXPECT_NE(said.find("chart_table"), std::string::npos) << said;
}

TEST(example_pack, the_arrow_keys_choose_a_system_on_the_map_and_return_travels) {
    // Two steps out from home is Quay (the recording of the system page); one step is Tallow.
    const auto quay = ending_of(replay_chart(example, tap(40, "key:down") + tap(60, "key:down") +
                                                          tap(80, "key:return"),
                                             "arrows_down"));
    EXPECT_NE(quay.find(", screen system_view,"), std::string::npos) << quay;
    const auto tallow = ending_of(
        replay_chart(example, tap(40, "key:down") + tap(80, "key:return"), "arrows_one"));
    EXPECT_NE(tallow.find(", screen system_view,"), std::string::npos) << tallow;
    EXPECT_NE(quay, tallow) << "one step and two steps travel to different systems";
    // Right steps like Down, and Left and Up step back.
    EXPECT_EQ(ending_of(replay_chart(example, tap(40, "key:right") + tap(60, "key:right") +
                                                  tap(80, "key:return"),
                                     "arrows_right")),
              quay);
    EXPECT_EQ(ending_of(replay_chart(example,
                                     tap(40, "key:down") + tap(60, "key:down") +
                                         tap(70, "key:down") + tap(80, "key:up") +
                                         tap(90, "key:left") + tap(100, "key:return"),
                                     "arrows_back")),
              tallow);
    // Escape leaves the chart.
    const auto left = replay_chart(example, tap(40, "key:down") + tap(60, "key:escape"), "arrows_escape");
    EXPECT_EQ(left.find(", screen chart,"), std::string::npos) << left;
}

TEST(example_pack, the_mouse_chooses_a_system_by_pointing_and_a_click_on_it_travels) {
    // (Pixels of the 1280 by 720 picture; Quay lies at 612, 214 on the map.) Pointing at a system
    // chooses it, a click elsewhere does nothing, a click on the chosen system travels.
    const auto quay = ending_of(replay_chart(example, tap(40, "key:down") + tap(60, "key:down") +
                                                          tap(80, "key:return"),
                                             "mouse_keys"));
    const std::string point = "100 pointer 600 200\n101 pointer 612 214\n";
    const auto by_mouse = ending_of(replay_chart(example, point + tap(120, "mouse:left"), "mouse_click"));
    EXPECT_EQ(by_mouse, quay) << "pointing at Quay chose it and the click travelled";
    const auto elsewhere = replay_chart(
        example, "100 pointer 1200 600\n101 pointer 1210 610\n" + tap(120, "mouse:left"), "mouse_empty");
    EXPECT_NE(elsewhere.find(", screen chart,"), std::string::npos)
        << "a click away from every system does nothing\n"
        << elsewhere;
    const auto pointed = replay_chart(example, point, "mouse_point");
    EXPECT_NE(pointed.find(", screen chart,"), std::string::npos) << pointed;
}

TEST(example_pack, a_game_with_no_fights_that_meets_a_fleet_on_every_leg_meets_no_one_and_arrives) {
    // The pack has travel and species and no fights: a fleet that attacks has no cockpit to meet it in and nothing
    // to ambush the ship with, so the flow of a journey meets no one, and the journey goes on to the arrival.
    const auto pack = copy_of_example("no_fights_meets_all");
    write(pack / "encounters.json",
          R"({"clusters": {"1": {"meet_one_in": 1, "pick_modulus": 8, "near_from": 8, "near_radius": 60,
  "leg_length": 20, "ranges": [{"low": 0, "high": 4, "species": 2}, {"low": 4, "high": 8, "species": 3}]}}})");
    write(pack / "species.json",
          R"({"species": [
  {"number": 2, "name": "quayfolk", "hailable": true, "refuses_combat": "forbids", "attacks": {"1": {"what": "always"}}},
  {"number": 3, "name": "wickers", "hailable": true, "refuses_combat": "forbids", "attacks": {"1": {"what": "always"}}}
]})");
    const auto flight = starspeed::test_files::temp_root() / "example_pack" / "no_fights_flight.input";
    write(flight, "starspeed-input 1\n# expect-screen: system_view\nseed 3\nintro 0\n"
                  "10 down key:return\n11 up key:return\n40 down key:down\n41 up key:down\n"
                  "60 down key:down\n61 up key:down\n80 down key:return\n81 up key:return\n1500 end\n");
    std::string said;
    EXPECT_EQ(launch(pack, "--replay " + quoted(flight), said), 0) << said;
    EXPECT_NE(said.find(", screen system_view,"), std::string::npos)
        << "the journey did not arrive at the system\n"
        << said;
}

TEST(example_pack,
     a_scene_left_in_the_old_scenes_folder_is_refused_at_launch_and_by_the_check_until_moved) {
    const auto pack = copy_of_example("old_scenes_folder");
    for (const char* file : {"quay.json", "quay.png"})
        fs::rename(pack / "scenes/2d" / file, pack / "scenes" / file);
    const std::string told = "picture scenes are in scenes/2d/ now: move it (and quay.png) to "
                             "scenes/2d/quay.json; 'starspeed-pack folders --fix <pack>' does it";
    auto found = check_pack(pack);
    EXPECT_TRUE(std::ranges::find(found, problem{"scenes/quay.json", "(file)", told}) !=
                found.end())
        << all_of(found);
    EXPECT_TRUE(has_errors(found));
    std::string said;
    EXPECT_EQ(launch(pack, "--walk", said), 1) << said;
    EXPECT_NE(said.find("scenes/quay.json: " + told + "\n"), std::string::npos) << said;
    EXPECT_EQ(said.find("walk:"), std::string::npos) << said;
    // (The tool moves it back, with its picture, and the pack is whole again.)
    std::ostringstream out, err;
    EXPECT_EQ(run({"folders", pack.string(), "--fix"}, out, err), 0) << out.str() << err.str();
    EXPECT_TRUE(fs::is_regular_file(pack / "scenes/2d/quay.png"));
    found = check_pack(pack);
    EXPECT_TRUE(found.empty()) << all_of(found);
    const auto provenance = check_provenance(pack, pack / "ASSETS.toml");
    EXPECT_TRUE(provenance.empty()) << all_of(provenance);
}

TEST(example_pack, a_key_opens_a_room_from_the_chart_and_another_is_heard_in_the_room) {
    const auto pack = copy_of_example("room_keys");
    write(pack / "scripts/wheel.lua", text_of(pack / "scripts/wheel.lua") + R"(
ss.register_action("mod.small-trade.bag", { "key:v" }, "chart", "bag")
ss.register_action("mod.small-trade.look", { "key:v" }, "room")
ss.page("bag", function() ss.room_open("bag") return "close" end)
ss.room("bag", { set = false }, function(r)
  print("bag open")
  r.on_key("look", function(r) print("looking") r.wait(20) r.go_to("inside") end)
  r.wait(60)
end)
ss.room("inside", { set = false }, function(r) print("inside") end)
)");
    EXPECT_TRUE(check_pack(pack).empty()) << all_of(check_pack(pack));
    const auto file = starspeed::test_files::temp_root() / "example_pack" / "room_keys.input";
    const auto played = [&](const std::string& keys) {
        write(file, "starspeed-input 1\nseed 3\nintro 0\n" + tap(10, "key:return") + keys);
        std::string said;
        EXPECT_EQ(launch(pack, "--replay " + quoted(file), said), 0) << said;
        return said;
    };
    // The key opens the room, and does nothing there while the room's own function runs.
    const auto open = played(tap(40, "key:v") + tap(80, "key:v") + "160 end\n");
    EXPECT_NE(open.find("bag open"), std::string::npos) << open;
    EXPECT_EQ(open.find("looking"), std::string::npos) << open;
    EXPECT_NE(open.find(", screen room.bag,"), std::string::npos) << open;
    const auto on = played(tap(40, "key:v") + tap(120, "key:v") + "160 end\n");
    EXPECT_NE(on.find("looking"), std::string::npos) << on;
    EXPECT_NE(on.find(", screen room.inside,"), std::string::npos) << on;
    // A key the rooms use already is told of by the check.
    auto script = text_of(pack / "scripts/wheel.lua");
    const std::string look = "look\", { \"key:v\" }";
    script.replace(script.find(look), look.size(), "look\", { \"key:tab\" }");
    write(pack / "scripts/wheel.lua", script);
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "scripts/wheel.lua", "register_action", "room.next"))
        << all_of(found);
    EXPECT_EQ(found.size(), 1u) << all_of(found);
    // Said to be meant, it is not; and what is said to be shared must be.
    const auto toml = text_of(pack / "game.toml");
    const std::string meant =
        "\n[shared_keys]\n\"key:tab\" = [\"mod.small-trade.look\", \"room.next\"]\n";
    write(pack / "game.toml", toml + meant);
    EXPECT_TRUE(check_pack(pack).empty()) << all_of(check_pack(pack));
    write(pack / "game.toml", toml + meant + "\"key:f9\" = [\"room.act\", \"room.next\"]\n");
    EXPECT_EQ(check_pack(pack).size(), 2u) << all_of(check_pack(pack));
}

// ---------------------------------------------------------------------------------------------------------------
// small-flight: a pack that flies and fights with files and one script, and no module of its own.

TEST(example_flight_pack, the_pack_passes_the_check_and_every_file_is_in_the_ledger) {
    ASSERT_TRUE(fs::is_regular_file(flight / "game.toml")) << flight;
    const auto found = check_pack(flight);
    EXPECT_TRUE(found.empty()) << all_of(found);
    const auto provenance = check_provenance(flight, flight / "ASSETS.toml");
    EXPECT_TRUE(provenance.empty()) << all_of(provenance);
}

TEST(example_flight_pack, the_walk_makes_every_screen_the_game_has) {
    std::string said;
    EXPECT_EQ(launch(flight, "--walk", said), 0) << said;
    EXPECT_NE(said.find(" made, 0 not made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: chart: made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: system_view (Skerry): made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: trade (species 3"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: talk (species 3"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: scene3d (ashgate_hail): made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: room (berth): made"), std::string::npos) << said;
}

TEST(example_flight_pack, each_recording_ends_on_the_screen_its_first_line_names) {
    const auto recordings = recordings_of(flight);
    ASSERT_FALSE(recordings.empty()) << (flight / "recordings");
    for (const auto& recording : recordings) {
        const auto want = expected_screen(recording);
        ASSERT_FALSE(want.empty()) << recording << " has no '# expect-screen: <name>' line";
        std::string said;
        EXPECT_EQ(launch(flight, "--replay " + quoted(recording), said), 0) << recording << "\n" << said;
        EXPECT_NE(said.find(", screen " + want + ","), std::string::npos)
            << recording << " should end on " << want << "\n" << said;
    }
}

namespace {

/// The recording `name` of the flight pack, less the lines that tap the fire key (Return) after tick 100: the
/// same journey flown by a pilot who never fires.
std::string recording_without_shots(const std::string& name) {
    std::ifstream in(flight / "recordings" / name);
    std::string out;
    for (std::string line; std::getline(in, line);) {
        const bool shot = !line.empty() && line[0] != '#' && line.find("key:return") != std::string::npos &&
                          std::atoi(line.c_str()) > 100;
        if (!shot)
            out += line + "\n";
    }
    return out;
}

/// What a replay of `text` on the flight pack ended with (the screen and the state).
std::string replayed(const std::string& text, const std::string& name) {
    const auto file = starspeed::test_files::temp_root() / "example_pack" / (name + ".input");
    write(file, text);
    std::string said;
    EXPECT_EQ(launch(flight, "--replay " + quoted(file), said), 0) << said;
    return ending_of(said);
}

} // namespace

TEST(example_flight_pack, the_lance_shots_change_the_fight_the_raiders_are_in) {
    // The raiders are the script's ships: they close on the courier, and the lance's bolts break them or leave them.
    // A pilot who fires and one who does not end the same journey in different states.
    const auto fired = replayed(text_of(flight / "recordings/fight.input"), "fight_fired");
    const auto idle = replayed(recording_without_shots("fight.input"), "fight_idle");
    EXPECT_NE(fired.find(", screen cockpit,"), std::string::npos) << fired;
    EXPECT_NE(idle.find(", screen cockpit,"), std::string::npos) << idle;
    EXPECT_NE(fired, idle) << "the shots made no difference to the fight";
}

TEST(example_flight_pack, a_script_opens_the_engine_room_of_the_ship_in_the_cockpit) {
    const auto pack = copy_of(flight, "engine_room_asked");
    write(pack / "scripts/raiders.lua", text_of(pack / "scripts/raiders.lua") + R"(
starspeed.on("fight_ended", function() starspeed.screen.open("engine_room") end)
starspeed.on("screen_opened", function(e) print("opened " .. e.name) end)
starspeed.on("screen_closed", function(e) print("closed " .. e.name) end)
starspeed.on("part_fitted", function(e) print("fitted " .. e.bay .. " " .. e.socket) end)
starspeed.on("hold_changed", function(e)
  print("spares " .. e.item .. " " .. e.delta .. ", left " .. starspeed.hold.count(e.item))
end)
)");
    // (Without trade the spares are the ship's own, and are counted all the same.)
    auto toml = text_of(pack / "game.toml");
    const std::string trade = "\"trade\", ";
    ASSERT_NE(toml.find(trade), std::string::npos);
    write(pack / "game.toml", toml.erase(toml.find(trade), trade.size()));
    auto keys = text_of(flight / "recordings/fight.input");
    keys.erase(keys.find("2100 end"));
    const auto file = pack.parent_path() / "engine_room_asked.input";
    const auto played = [&](const std::string& more) {
        write(file, keys + more);
        std::string said;
        EXPECT_EQ(launch(pack, "--replay " + quoted(file), said), 0) << said;
        return said;
    };
    // It opens over the cockpit, and goes back to it.
    const auto open = played("2100 end\n");
    EXPECT_NE(open.find(", screen engine_room,"), std::string::npos) << open;
    EXPECT_EQ(open.find("closed cockpit", open.find("fight won")), std::string::npos) << open;
    // The spare cell is put in the empty socket there (pixels of the 1280 by 720 picture), and is
    // in the ship as the room is left.
    const auto back =
        played("2110 pointer 172 60\n" + tap(2112, "mouse:left") + "2120 pointer 348 60\n" +
               tap(2122, "mouse:left") + tap(2140, "key:escape") + "2200 end\n");
    EXPECT_NE(back.find("fitted cells 4"), std::string::npos) << back;
    EXPECT_NE(back.find("spares cell -1, left 0"), std::string::npos) << back;
    EXPECT_NE(back.find("closed engine_room"), std::string::npos) << back;
    EXPECT_EQ(back.find("closed cockpit", back.find("fight won")), std::string::npos) << back;
    EXPECT_NE(back.find(", screen cockpit,"), std::string::npos) << back;
}

TEST(example_flight_pack,
     the_scene_at_ashgate_takes_the_answer_chosen_and_escape_takes_its_default) {
    // The recording takes the second answer at the warden's choice, which asks for the wardens'
    // talk: it ends there. Escape at the choice takes the first answer, the default, which asks for
    // nothing: the courier is left in the cockpit at Ashgate. The lines from the choice on are the
    // recording's last three keys.
    const auto recorded = text_of(flight / "recordings/ashgate.input");
    const auto talked = replayed(recorded, "ashgate_second");
    EXPECT_NE(talked.find(", screen talk,"), std::string::npos) << talked;
    const auto at = recorded.find("5600 down key:down");
    ASSERT_NE(at, std::string::npos);
    const auto escaped =
        replayed(recorded.substr(0, at) + "5600 down key:escape\n5601 up key:escape\n6000 end\n",
                 "ashgate_escape");
    EXPECT_NE(escaped.find(", screen cockpit,"), std::string::npos) << escaped;
}

TEST(example_flight_pack,
     a_cell_bought_in_the_talk_over_the_cockpit_at_ashgate_is_in_the_ship_flown) {
    // The wardens' talk that the scene's second answer asks for is over the cockpit. A power cell
    // is bought there for scrap, and the engine room is opened from the cockpit and left, which
    // makes the ship flown the game's.
    const auto pack = copy_of(flight, "cell_bought");
    write(pack / "scripts/raiders.lua", text_of(pack / "scripts/raiders.lua") + R"(
starspeed.on("trade_completed", function() print("dealt") end)
starspeed.on("screen_closed", function(e)
  print("closed " .. e.name .. " with " .. starspeed.hold.count("cell") .. " cells")
end)
)");
    auto keys = text_of(flight / "recordings/ashgate.input");
    const auto end = keys.find("6000 end");
    ASSERT_NE(end, std::string::npos);
    keys.erase(end);
    // (The places are pixels of the 1280 by 720 picture.)
    const auto click = [](int tick, const std::string& at) {
        return std::to_string(tick) + " pointer " + at + "\n" + tap(tick + 3, "mouse:left");
    };
    keys += tap(5850, "key:return") + tap(5900, "key:down") + tap(5930, "key:return"); // (Trade)
    keys += click(6010, "250 181") + click(6020, "250 181") + click(6030, "1000 181");
    keys += click(6040, "154 659") + click(6060, "1122 659"); // (Deal and Leave)
    keys += tap(6090, "key:down") + tap(6095, "key:down") + tap(6100, "key:return");
    keys += tap(6200, "key:e") + tap(6260, "key:escape") + "6300 end\n";
    const auto file = pack.parent_path() / "cell_bought.input";
    write(file, keys);
    std::string said;
    EXPECT_EQ(launch(pack, "--replay " + quoted(file), said), 0) << said;
    EXPECT_NE(said.find("dealt"), std::string::npos) << said;
    EXPECT_NE(said.find("closed trade with 2 cells"), std::string::npos) << said;
    EXPECT_NE(said.find("closed talk with 2 cells"), std::string::npos) << said;
    EXPECT_NE(said.find("closed engine_room with 2 cells"), std::string::npos) << said;
    EXPECT_NE(said.find(", screen cockpit,"), std::string::npos) << said;
}

TEST(example_flight_pack, the_courier_is_berthed_goes_aboard_undocks_and_docks_again_at_havens_depot) {
    // dock.input: berthed on coming to Haven, aboard and back, undocked, one tap of throttle, docked by the
    // pilot's own flying, and aboard again. The script prints what the port's events tell it.
    const auto replay_said = [&](const std::string& text, const std::string& name) {
        const auto file = starspeed::test_files::temp_root() / "example_pack" / (name + ".input");
        write(file, text);
        std::string said;
        EXPECT_EQ(launch(flight, "--replay " + quoted(file), said), 0) << said;
        return said;
    };
    const auto recorded = text_of(flight / "recordings/dock.input");
    const auto flown = replay_said(recorded, "dock_flown");
    const auto left = flown.find("left the port arm");
    ASSERT_NE(left, std::string::npos) << flown;
    EXPECT_NE(flown.find("docked at the depot", left), std::string::npos) << flown;
    EXPECT_EQ(flown.find("was not berthed"), std::string::npos) << flown;
    EXPECT_NE(flown.find(", screen room.berth,"), std::string::npos) << flown;
    // Without the tap the courier stays where the port pushed it: not docked again, and with no port
    // holding it the board key opens nothing.
    auto drifting = recorded;
    const std::string tap_lines = "1500 down key:=\n1501 up key:=\n";
    const auto at = drifting.find(tap_lines);
    ASSERT_NE(at, std::string::npos);
    drifting.erase(at, tap_lines.size());
    const auto adrift = replay_said(drifting, "dock_adrift");
    EXPECT_NE(adrift.find("left the port arm"), std::string::npos) << adrift;
    EXPECT_EQ(adrift.find("docked at the depot"), std::string::npos) << adrift;
    EXPECT_NE(adrift.find(", screen cockpit,"), std::string::npos) << adrift;
}

TEST(example_flight_pack, what_its_models_do_in_flight_changes_nothing_of_a_game) {
    // The same recordings with the movements and without: the same flights, docked and fought
    // alike.
    const auto still = copy_of(flight, "models_still");
    for (const char* const list : {"models/bodies.json", "models/fleet.raiders.json"}) {
        auto doc = nlohmann::ordered_json::parse(text_of(still / list));
        bool moved = false;
        for (auto& mesh : doc["meshes"])
            moved = mesh.erase("moves") > 0 || moved;
        ASSERT_TRUE(moved) << list;
        write(still / list, doc.dump(1));
    }
    for (const char* const name : {"dock.input", "fight.input"}) {
        std::string moving, resting;
        const auto keys = "--replay " + quoted(flight / "recordings" / name);
        EXPECT_EQ(launch(flight, keys, moving), 0) << moving;
        EXPECT_EQ(launch(still, keys, resting), 0) << resting;
        EXPECT_EQ(ending_of(moving), ending_of(resting)) << name;
    }
}

TEST(example_flight_pack, a_script_hears_the_depots_clasps_and_orders_its_models) {
    const auto pack = copy_of(flight, "models_told");
    write(pack / "scripts/depot.lua", text_of(pack / "scripts/depot.lua") + R"(
ss.on("flight_mark", function(e)
  print("mark " .. e.index .. " " .. e.body .. " " .. e.clip .. " " .. e.move .. " " .. e.mark)
end)
ss.on("undocked", function()
  print("turned", ss.flight.turn_part("sys.second", "dish", { to = { 0, 20, 0 }, ticks = 70 }))
  print("played", ss.flight.animate("sys.second", "Clasp", { speed = 200 }))
  print("nobody", ss.flight.animate("sys.third", "Clasp"))
  print("no part", pcall(ss.flight.slide_part, "sys.second", "dosh", { to = { 1, 2, 3 } }))
  print("no id", pcall(ss.flight.move, "sys.second", "nid"))
end)
)");
    std::string said;
    EXPECT_EQ(launch(pack, "--replay " + quoted(flight / "recordings/dock.input"), said), 0)
        << said;
    EXPECT_NE(said.find("sys.second Clasp  held"), std::string::npos) << said;
    EXPECT_NE(said.find("turned\ttrue"), std::string::npos) << said;
    EXPECT_NE(said.find("played\ttrue\t91"), std::string::npos) << said;
    EXPECT_NE(said.find("nobody\tfalse\t"), std::string::npos) << said;
    EXPECT_NE(said.find("no part\tfalse\t"), std::string::npos) << said;
    EXPECT_NE(said.find("shutter_left"), std::string::npos)
        << "the parts it has are named: " << said;
    EXPECT_NE(said.find("'nod'"), std::string::npos) << said;
}

TEST(example_flight_pack, a_berth_asked_for_as_a_new_game_opens_on_the_chart_waits_at_that_system) {
    // The script asks at `game_started`, before the journey the chart begins; what holds the ship is
    // said at `arrived` and as the room opens (B opens it only while the port holds the ship).
    const auto pack = starspeed::test_files::temp_root() / "example_pack" / "berth_ahead";
    fs::remove_all(pack);
    fs::create_directories(pack.parent_path());
    fs::copy(flight, pack, fs::copy_options::recursive);
    write(pack / "scripts/depot.lua", R"(local ss = starspeed
ss.on("game_started", function() print("asked: " .. tostring(ss.dock_ship("haven.arm"))) end)
ss.on("arrived", function(e) print("arrived at " .. e.system) end)
ss.on("undocked", function(e) print("left the port " .. e.port) end)
ss.room("berth", {}, function(r) print("aboard at " .. tostring(ss.docked_port())) end)
)");
    const auto file = starspeed::test_files::temp_root() / "example_pack" / "berth_ahead.input";
    const auto recorded = text_of(flight / "recordings/dock.input");
    const auto undocks = recorded.find("1100 down key:escape");
    ASSERT_NE(undocks, std::string::npos);
    write(file, recorded.substr(0, undocks) + "1100 end\n");
    std::string said;
    EXPECT_EQ(launch(pack, "--replay " + quoted(file), said), 0) << said;
    EXPECT_NE(said.find("asked: true"), std::string::npos) << said;
    EXPECT_NE(said.find("arrived at 0"), std::string::npos) << said;
    EXPECT_NE(said.find("aboard at haven.arm"), std::string::npos) << said;
    EXPECT_NE(said.find(", screen room.berth,"), std::string::npos) << said;
}

TEST(example_flight_pack, a_script_docks_the_ship_at_once_in_the_cockpit_shown) {
    // The cockpit is the one a journey ends in, which is made before the drive's own. Asked there
    // as a page over it closes, with no other cockpit opened after it: the ship is held there and
    // then, the port that holds it is told, and B goes aboard from that cockpit.
    const auto pack = copy_of(flight, "docked_at_once");
    // (With no people of its own Haven has no page, and the journey ends in the cockpit.)
    auto cluster = nlohmann::json::parse(text_of(pack / "clusters/1.json"));
    cluster["systems"][0].erase("species");
    cluster["systems"][0]["kind"] = "empty";
    write(pack / "clusters/1.json", cluster.dump(1));
    write(pack / "scripts/depot.lua", R"(local ss = starspeed
local asked = false
ss.on("cockpit_opened", function() print("cockpit, held by " .. tostring(ss.docked_port())) end)
ss.page("tow", function()
  return { kind = "list", title = "TOW",
           lines = { { text = "Tow me in", choose = function() asked = true return "close" end } } }
end)
ss.register_action("mod.small-flight.tow", { "key:x" }, "fight", "tow")
ss.on("screen_closed", function(e)
  if not asked then return end
  asked = false
  print("asked: " .. tostring(ss.dock_ship("haven.arm")) .. ", held by " .. tostring(ss.docked_port()))
end)
ss.room("berth", {}, function(r) print("aboard at " .. tostring(ss.docked_port())) end)
)");
    const auto file = starspeed::test_files::temp_root() / "example_pack" / "docked_at_once.input";
    write(file, "starspeed-input 1\nseed 3\nintro 0\n" + tap(10, "key:return") +
                    tap(40, "key:return") + tap(1000, "key:x") + tap(1050, "key:return") +
                    tap(1120, "key:b") + "1250 end\n");
    std::string said;
    EXPECT_EQ(launch(pack, "--replay " + quoted(file), said), 0) << said;
    const auto opened = said.find("cockpit, held by nil");
    ASSERT_NE(opened, std::string::npos) << said;
    EXPECT_NE(said.find("asked: true, held by haven.arm"), std::string::npos) << said;
    EXPECT_NE(said.find("aboard at haven.arm"), std::string::npos) << said;
    EXPECT_EQ(said.find("cockpit, held by", opened + 1), std::string::npos) << said;
    EXPECT_NE(said.find(", screen room.berth,"), std::string::npos) << said;
}

TEST(example_flight_pack, the_packs_own_keys_work_in_the_game_and_the_check_judges_them) {
    // The key that goes aboard is moved to 1: the recording that goes aboard does so with 1.
    const auto pack = copy_of(flight, "own_keys");
    const auto toml = text_of(pack / "game.toml");
    write(pack / "game.toml", toml + "\n[bindings]\n\"flight.board\" = [\"key:1\"]\n");
    EXPECT_TRUE(check_pack(pack).empty()) << all_of(check_pack(pack));
    auto recorded = text_of(flight / "recordings/dock.input");
    const auto undocks = recorded.find("1100 down key:escape");
    ASSERT_NE(undocks, std::string::npos);
    recorded = recorded.substr(0, undocks) + "1100 end\n";
    const auto file = starspeed::test_files::temp_root() / "example_pack" / "own_keys.input";
    const auto ends = [&] {
        write(file, recorded);
        std::string said;
        EXPECT_EQ(launch(pack, "--replay " + quoted(file), said), 0) << said;
        return ending_of(said);
    };
    EXPECT_NE(ends().find(", screen cockpit,"), std::string::npos);
    for (std::size_t at = 0; (at = recorded.find("key:b\n", at)) != std::string::npos;)
        recorded.replace(at, 5, "key:1");
    EXPECT_NE(ends().find(", screen room.berth,"), std::string::npos);
    // A key that is another action's too, an action there is none of, and a code no key gives, are
    // warnings.
    write(pack / "game.toml", toml + "\n[bindings]\n\"flight.heave_down\" = [\"key:s\"]\n"
                                     "\"flight.heave_upp\" = [\"key:w\"]\n"
                                     "\"flight.heave_up\" = [\"key:W\"]\n");
    const auto found = check_pack(pack);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
    EXPECT_TRUE(has_problem(found, "game.toml", "[bindings]", "flight.spindrive")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "game.toml", "[bindings]", "flight.heave_upp")) << all_of(found);
    EXPECT_TRUE(has_problem(found, "game.toml", "[bindings]", "key:W")) << all_of(found);
    EXPECT_EQ(found.size(), 3u) << all_of(found);
}

TEST(example_flight_pack,
     a_system_renamed_with_an_id_and_one_retired_leave_the_others_as_they_were) {
    // Haven is shown as Anchorage and Gaunt is taken out: the depot, its script and the scene at
    // Ashgate still find their systems, and the numbers of the others are what they were.
    const auto pack = copy_of(flight, "renamed_and_retired");
    auto cluster = nlohmann::json::parse(text_of(pack / "clusters/1.json"));
    auto& systems = cluster["systems"];
    systems[0]["name"] = "Anchorage";
    systems[0]["id"] = "Haven";
    systems[1]["retired"] = true;
    write(pack / "clusters/1.json", cluster.dump(1));
    write(pack / "scripts/depot.lua", text_of(pack / "scripts/depot.lua") + R"(
local function numbers(when)
  local out = {}
  for _, name in ipairs({ "haven", "HAVEN", "gaunt", "ashgate", "skerry" }) do
    out[#out + 1] = tostring(ss.system(name))
  end
  for i = 0, 4 do out[#out + 1] = tostring(ss.system_name(i)) end
  print(when .. ": " .. table.concat(out, " "))
end
numbers("before")
print(select(2, pcall(ss.system, "anchorage")))
print(select(2, pcall(ss.system, 2)))
ss.on("arrived", function(e) numbers("at " .. e.system) end)
)");
    const auto replayed_there = [&](const std::string& text, const std::string& name) {
        const auto file = starspeed::test_files::temp_root() / "example_pack" / (name + ".input");
        write(file, text);
        std::string said;
        EXPECT_EQ(launch(pack, "--replay " + quoted(file), said), 0) << said;
        return said;
    };
    const auto docked = replayed_there(text_of(flight / "recordings/dock.input"), "renamed_dock");
    // (The numbers are known as the scripts are read, the names shown once a game can be begun.)
    EXPECT_NE(docked.find("before: 0 0 1 2 3 nil nil nil nil nil"), std::string::npos) << docked;
    EXPECT_NE(docked.find("at 0: 0 0 1 2 3 Anchorage nil Ashgate Skerry nil"), std::string::npos)
        << docked;
    EXPECT_NE(docked.find("The game has no system called 'anchorage'"), std::string::npos)
        << docked;
    EXPECT_NE(docked.find("The systems are: Haven, Gaunt, Ashgate, Skerry."), std::string::npos)
        << docked;
    EXPECT_NE(docked.find("ss.system takes a system's name"), std::string::npos) << docked;
    EXPECT_NE(docked.find("docked at the depot"), std::string::npos) << docked;
    // (The chart has one system fewer: two steps down are Ashgate, where three were.)
    auto to_ashgate = text_of(flight / "recordings/ashgate.input");
    const std::string step = "60 down key:down\n61 up key:down\n";
    ASSERT_NE(to_ashgate.find(step), std::string::npos);
    to_ashgate.erase(to_ashgate.find(step), step.size());
    const auto there = replayed_there(to_ashgate, "renamed_ashgate");
    EXPECT_NE(there.find("at 2: "), std::string::npos) << there;
    EXPECT_NE(there.find(", screen talk,"), std::string::npos) << there;
}

TEST(example_flight_pack, a_practice_fight_is_made_against_the_raiders) {
    const auto file = starspeed::test_files::temp_root() / "example_pack" / "practice.input";
    write(file, "starspeed-input 1\nseed 3\nintro 0\n300 end\n");
    std::string said;
    EXPECT_EQ(launch(flight, "--fight 2:1 --replay " + quoted(file), said), 0) << said;
    EXPECT_NE(said.find(", screen cockpit,"), std::string::npos) << said;
}

TEST(example_flight_pack, the_check_knows_the_makers_the_packs_own_script_registers_and_those_it_does_not) {
    // The species names the maker `raider_wing`; the script registers it. Without the script the name is nobody's.
    const auto bare = copy_of(flight, "flight_without_script");
    fs::remove(bare / "scripts/raiders.lua");
    auto manifest = text_of(bare / "game.toml");
    const auto at = manifest.find("script = ");
    ASSERT_NE(at, std::string::npos);
    manifest.erase(at, manifest.find('\n', at) - at);
    write(bare / "game.toml", manifest);
    const auto found = check_pack(bare);
    EXPECT_TRUE(std::ranges::any_of(found, [](const problem& p) {
        return p.what.find("no species maker 'raider_wing'") != std::string::npos;
    })) << all_of(found);
}

TEST(example_flight_pack, the_check_says_what_a_game_with_a_ship_lacks_to_fly_and_fight) {
    // No weapon table: every fight would be refused with no word of why.
    const auto no_shape = copy_of(flight, "flight_without_shape");
    fs::remove(no_shape / "rules/fight_shape.json");
    auto found = check_pack(no_shape);
    EXPECT_TRUE(has_problem(found, "rules/fight_shape.json", "launch_types", "no fight can be made"))
        << all_of(found);
    // No engine room: a ship has one, and nothing makes a default.
    const auto no_room = copy_of(flight, "flight_without_room");
    fs::remove(no_room / "layouts/engine_room.json");
    found = check_pack(no_room);
    EXPECT_TRUE(has_problem(found, "game.toml", "engine_room", "no layouts/engine_room.json"))
        << all_of(found);
}

TEST(example_flight_pack, a_game_that_lists_no_subsystems_has_a_ship_and_fights_and_needs_a_weapon_table) {
    // With no `subsystems` key a pack on the pack module has all of them: one that gives a ship's rules (as this
    // one does) flies and fights too, and needs its weapon table.
    const auto pack = copy_of(flight, "flight_without_subsystems");
    auto manifest = text_of(pack / "game.toml");
    const auto at = manifest.find("subsystems = ");
    ASSERT_NE(at, std::string::npos);
    manifest.erase(at, manifest.find('\n', at) - at);
    write(pack / "game.toml", manifest);
    write(pack / "rules/fight_shape.json", "{\"objects\": 24}\n");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "rules/fight_shape.json", "launch_types", "no fight can be made"))
        << all_of(found);
}

TEST(example_pack,
     the_first_chart_of_a_new_game_opens_the_save_dialog_where_the_game_says_it_may_be_saved) {
    // (New game opens the chart; Alt+G there opens the save dialog in a game whose
    // rules/saving.json names the chart, as every other chart of such a game does, and does nothing
    // in a game without the file.)
    const std::string save_key =
        "100 down key:left_alt\n101 down key:g\n102 up key:g\n103 up key:left_alt\n";
    EXPECT_NE(ending_of(replay_chart(example, save_key, "first_chart_saved"))
                  .find(", screen file_dialog,"),
              std::string::npos);
    const auto unsaved = copy_of(example, "chart_unsaved");
    fs::remove(unsaved / "rules/saving.json");
    EXPECT_NE(
        ending_of(replay_chart(unsaved, save_key, "first_chart_unsaved")).find(", screen chart,"),
        std::string::npos);
}

// ---------------------------------------------------------------------------------------------------------------
// small-outpost: models that move, in a 3D scene.

TEST(example_outpost_pack, the_pack_passes_the_check_and_every_file_is_in_the_ledger) {
    ASSERT_TRUE(fs::is_regular_file(outpost / "game.toml")) << outpost;
    const auto found = check_pack(outpost);
    EXPECT_TRUE(found.empty()) << all_of(found);
    const auto provenance = check_provenance(outpost, outpost / "ASSETS.toml");
    EXPECT_TRUE(provenance.empty()) << all_of(provenance);
}

TEST(example_outpost_pack, the_walk_plays_its_scene_to_its_end) {
    std::string said;
    EXPECT_EQ(launch(outpost, "--walk", said), 0) << said;
    EXPECT_NE(said.find("walk: scene3d (outpost): made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: scene3d (watch): made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: room (hangar): made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: room (bay): made"), std::string::npos) << said;
    EXPECT_NE(said.find(" made, 0 not made"), std::string::npos) << said;
}

TEST(example_outpost_pack, the_officer_talks_on_a_page_and_a_look_the_model_has_not_is_told_of) {
    std::string said;
    const auto shot = starspeed::test_files::temp_root() / "outpost_talk.png";
    const std::string talk = "--talk officer --shot-tick 60 --shot " + quoted(shot);
    EXPECT_EQ(launch(outpost, talk, said), 0) << said;
    EXPECT_EQ(said.find("expression"), std::string::npos) << said;
    const fs::path pack = starspeed::test_files::temp_root() / "outpost_talk";
    fs::remove_all(pack);
    fs::copy(outpost, pack, fs::copy_options::recursive);
    const auto change = [&](const char* file, const std::string& from, const std::string& to) {
        std::ifstream in(pack / file, std::ios::binary);
        std::string text{std::istreambuf_iterator<char>(in), {}};
        in.close();
        const auto at = text.find(from);
        ASSERT_NE(at, std::string::npos) << file << ": " << from;
        text.replace(at, from.size(), to);
        std::ofstream(pack / file, std::ios::binary | std::ios::trunc) << text;
    };
    change("dialog/officer.json", "\"happy\"", "\"furious\"");
    auto found = check_pack(pack);
    EXPECT_NE(all_of(found).find("furious"), std::string::npos) << all_of(found);
    EXPECT_EQ(launch(pack, talk, said), 0) << said;
    EXPECT_NE(said.find("furious"), std::string::npos) << said;
    // (In the room the officer says the same words, and is told of the same way.)
    const auto file = starspeed::test_files::temp_root() / "outpost_talk.input";
    write(file, "starspeed-input 1\nseed 3\nintro 0\n" + tap(20, "key:down") + tap(30, "key:down") +
                    tap(40, "key:down") + tap(50, "key:return") +
                    "110 pointer 688 338\n111 pointer 690 340\n120 down mouse:left\n"
                    "121 up mouse:left\n400 end\n");
    EXPECT_EQ(launch(pack, "--replay " + quoted(file), said), 0) << said;
    EXPECT_NE(said.find("furious"), std::string::npos) << said;
    EXPECT_EQ(launch(outpost, "--replay " + quoted(file), said), 0) << said;
    EXPECT_EQ(said.find("error"), std::string::npos) << said;
    // What only a model has is an error beside a sprite, and so is a model that is not there.
    change("scenes/2d/officer.json", "ships:officer", "astronaut");
    found = check_pack(pack);
    EXPECT_NE(all_of(found).find("'turn' is for an object that is a 3D model"), std::string::npos)
        << all_of(found);
    change("scenes/2d/officer.json", "astronaut", "ships:pilot");
    found = check_pack(pack);
    EXPECT_NE(all_of(found).find("ships:pilot"), std::string::npos) << all_of(found);
    change("game.toml", "format = 13", "format = 12");
    found = check_pack(pack);
    EXPECT_NE(all_of(found).find("format"), std::string::npos) << all_of(found);
}

TEST(example_outpost_pack, a_room_script_gives_models_looks_and_hands_and_is_told_what_cannot_be) {
    const fs::path pack = starspeed::test_files::temp_root() / "outpost_room";
    fs::remove_all(pack);
    fs::copy(outpost, pack, fs::copy_options::recursive);
    std::ofstream(pack / "scripts/outpost.lua", std::ios::binary | std::ios::trunc) << R"lua(
local ss = starspeed
ss.room("bay", function(r)
  local crew, mate, hammer = r.object("crew"), r.object("mate"), r.object("hammer")
  local officer, door = r.object("officer"), r.object("door")
  local function told(what, call)
    local fine, why = pcall(call)
    assert(not fine, what .. " was not refused")
    ss.log(what .. ": " .. tostring(why))
  end
  told("no look", function() officer:express("furious") end)
  told("no shape", function() officer:shape("beard", 50) end)
  told("no model", function() door:express("happy") end)
  told("no ease", function() officer:express("happy", { ease = "bounce" }) end)
  told("no turn", function() officer:turn("left") end)
  told("no part", function() hammer:held({ by = crew, part = "tail" }) end)
  told("no holder", function() hammer:held({ by = door, part = "item_r" }) end)
  told("no costume", function() crew:dress("ships:pirate") end)
  officer:express("happy", { level = 50, ticks = 10, ease = "in_out" })
  officer:express("smile")
  officer:express(false)
  officer:shape("look_left", 100)
  officer:turn(-60)
  ss.log("held by " .. tostring(hammer:held()))
  hammer:held({ by = crew, part = "item_r" })
  ss.log("now by " .. tostring(hammer:held()))
  hammer:held(false)
  ss.log("then by " .. tostring(hammer:held()))
  crew:dress("ships:marine")
  crew:dress("astronaut")
  told("a sprite", function() crew:turn(30) end)
  crew:dress("ships:astronaut")
  function mate:on_frame(name) ss.log("frame " .. name) end
  mate:play("hammer")
  ss.log("arrived " .. tostring(crew:walk_to(500, 600)))
  r.object{ id = "late", name = "A late one", sprite = "ships:crate", height = 60, at = { 600, 600 } }
  r.actor{ id = "later", costume = "ships:marine", at = { 640, 640 } }
  ss.log("all done")
end)
ss.room("hangar", function(r) end)
ss.scene3d("outpost", {}, function(s) end)
ss.scene3d("watch", {}, function(s) end)
)lua";
    std::string said;
    EXPECT_EQ(launch(pack, "--room bay --ticks 400", said), 0) << said;
    for (const char* words :
         {"no look: ", "'furious'", "no shape: ", "'beard'", "no model: ", "no ease: ", "no turn: ",
          "no part: ", "'tail'", "no holder: ", "no costume: ", "'pirate'", "held by mate",
          "now by crew", "then by nil", "a sprite: ", "frame hit", "arrived true", "all done"})
        EXPECT_NE(said.find(words), std::string::npos) << words << "\n" << said;
}

TEST(example_outpost_pack, the_same_marks_come_at_the_same_ticks_in_every_playing) {
    std::string first, second;
    EXPECT_EQ(launch(outpost, "--scene3d outpost --log --ticks 400", first), 0) << first;
    EXPECT_EQ(launch(outpost, "--scene3d outpost --log --ticks 400", second), 0) << second;
    EXPECT_EQ(first, second);
    EXPECT_NE(first.find("mark crew Walk step"), std::string::npos) << first;
    EXPECT_NE(first.find("mark airlock Open open"), std::string::npos) << first;
}

TEST(example_outpost_pack, a_script_waits_for_marks_is_called_at_them_and_has_a_part_hold_a_body) {
    const fs::path pack = starspeed::test_files::temp_root() / "outpost_marks";
    fs::remove_all(pack);
    fs::copy(outpost, pack, fs::copy_options::recursive);
    std::ofstream(pack / "scripts/outpost.lua", std::ios::binary | std::ios::trunc) << R"lua(
local ss = starspeed
ss.scene3d("outpost", {}, function(s)
  local crew, airlock, hammer = s.body("crew"), s.body("airlock"), s.body("hammer")
  local function told(what, call)
    local fine, why = pcall(call)
    assert(not fine, what .. " was not refused")
    ss.log(what .. ": " .. tostring(why))
  end
  assert(crew == s.body("crew") and crew ~= airlock)
  told("no mark", function() s.wait_mark(airlock, "ajar") end)
  told("no marks", function() s.wait_mark(s.body("crate")) end)
  told("no part", function() hammer:follow{ of = crew, part = "tail" } end)
  told("turn alone", function() hammer:follow{ of = crew, turn = { 0, 90, 0 } } end)
  told("blend", function() crew:animate("Walk", { blend = -1 }) end)
  hammer:follow{ of = crew, part = "item_r", turn = { 0, 75, 0 }, offset = { 0, 0.5, 0 } }
  s.spawn{ id = "spare", model = "ships:hammer", held = { by = "crew", part = "head" } }
  s.spawn{ id = "glad", model = "ships:officer", expression = "happy" }
  told("no look", function()
    s.spawn{ id = "cross", model = "ships:officer", expression = "furious" }
  end)
  local heard = 0
  s.on_mark(function(body, mark, clip)
    if body == airlock then
      heard = heard + 1
      ss.log("heard " .. clip .. " " .. mark .. " " .. s.tick())
      assert(not pcall(s.wait, 1))
    end
  end)
  airlock:animate("Open")
  ss.log("first " .. s.wait_mark(airlock))
  ss.log("open " .. s.wait_mark(airlock, "open") .. " " .. s.tick() .. " heard " .. heard)
  s.on_mark(nil)
  ss.log("none " .. tostring(s.wait_mark(airlock, "open")))
  hammer:place{ at = { 0, 0, 30 } }
  s.wait(1)
  ss.log("let go " .. hammer:where()[3])
  s.on_mark(function() error("a fault of the handler") end)
  airlock:animate("Open", { blend = 5 })
  s.wait(200)
end)
)lua";
    std::string said;
    launch(pack, "--scene3d outpost --log --ticks 400", said);
    for (const char* words :
         {"no mark: ", "'ajar'", "no marks: ", "no part: ", "'tail'", "no look: ", "'furious'",
          "turn alone: ", "blend: ", "heard Open shut 1", "first shut", "heard Open slide",
          "open open 70 heard 3", "none nil", "let go 30", "a fault of the handler"})
        EXPECT_NE(said.find(words), std::string::npos) << words << "\n" << said;
}

TEST(example_outpost_pack, a_scene_plays_clips_by_their_length_and_is_told_what_a_model_has_not) {
    const fs::path pack = starspeed::test_files::temp_root() / "outpost_calls";
    fs::remove_all(pack);
    fs::copy(outpost, pack, fs::copy_options::recursive);
    std::ofstream(pack / "scripts/outpost.lua", std::ios::binary | std::ios::trunc) << R"lua(
local ss = starspeed
ss.scene3d("outpost", {}, function(s)
  local crew, crate, airlock = s.body("crew"), s.body("crate"), s.body("airlock")
  local function told(what, call)
    local fine, why = pcall(call)
    assert(not fine, what .. " was not refused")
    ss.log(what .. ": " .. tostring(why))
  end
  told("clip", function() crew:animate("Swim") end)
  told("no clips", function() crate:animate("Open") end)
  told("part", function() crew:turn_part("tail", { to = { 1, 0, 0 } }) end)
  told("speed", function() crew:animate("Walk", { speed = 0 }) end)
  told("neither", function() crew:animate(true) end)
  told("no turn", function() crew:turn_part("head", { ticks = 3 }) end)
  told("no place", function() crew:slide_part("head", { ticks = 3 }) end)
  crew:animate("Walk", { loop = true })
  told("loop", function() s.wait_clip(crew) end)
  local before = s.tick()
  local long = airlock:animate("Open", { speed = 200 })
  s.wait_clip(airlock)
  ss.log("open " .. long .. " " .. (s.tick() - before))
  s.wait_clip(airlock)
  ss.log("again " .. (s.tick() - before))
  crew:turn_part("head", { to = { 30, 0, 0 }, ticks = 12 })
  s.wait_part(crew, "head")
  ss.log("turned " .. (s.tick() - before))
  crew:animate(false)
  s.wait_clip(crew)
end)
)lua";
    std::string said;
    EXPECT_EQ(launch(pack, "--scene3d outpost --log --ticks 200", said), 0) << said;
    for (const char* words : {"clip: ", "'Swim'", "no clips: ", "part: ", "'tail'", "speed: ",
                              "loop: ", "open 35 35", "again 36", "turned 48", "ended at tick"})
        EXPECT_NE(said.find(words), std::string::npos) << words << "\n" << said;
    EXPECT_EQ(said.find("%s"), std::string::npos) << said;
}

// small-rooms: the sprite and room layer in one place, files and one script.

TEST(example_rooms_pack, the_pack_passes_the_check_and_every_file_is_in_the_ledger) {
    ASSERT_TRUE(fs::is_regular_file(rooms / "game.toml")) << rooms;
    const auto found = check_pack(rooms);
    EXPECT_TRUE(found.empty()) << all_of(found);
    const auto provenance = check_provenance(rooms, rooms / "ASSETS.toml");
    EXPECT_TRUE(provenance.empty()) << all_of(provenance);
}

TEST(example_rooms_pack, the_walk_makes_the_start_of_a_new_game_and_every_room) {
    std::string said;
    EXPECT_EQ(launch(rooms, "--walk", said), 0) << said;
    EXPECT_NE(said.find(" made, 0 not made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: new game (room quay, entry boat): made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: room (quay): made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: room (chandlery): made"), std::string::npos) << said;
    EXPECT_NE(said.find("walk: room (workshop): made"), std::string::npos) << said;
}

TEST(example_rooms_pack, the_pack_has_a_recording_for_each_room_and_each_ends_on_the_screen_its_first_line_names) {
    const auto recordings = recordings_of(rooms);
    std::vector<std::string> screens;
    for (const auto& recording : recordings) {
        const auto want = expected_screen(recording);
        ASSERT_FALSE(want.empty()) << recording << " has no '# expect-screen: <name>' line";
        screens.push_back(want);
        std::string said;
        EXPECT_EQ(launch(rooms, "--replay " + quoted(recording), said), 0) << recording << "\n" << said;
        EXPECT_NE(said.find(", screen " + want + ","), std::string::npos)
            << recording << " should end on " << want << "\n" << said;
    }
    for (const std::string want : {"room.quay", "room.chandlery", "room.workshop"})
        EXPECT_NE(std::ranges::find(screens, want), screens.end()) << "no recording ends on " << want;
    EXPECT_TRUE(fs::is_regular_file(rooms / "recordings/save.input"));
}

TEST(example_rooms_pack, a_pack_that_gives_the_save_dialog_no_words_still_opens_it_and_is_told_so) {
    const auto pack = copy_of(rooms, "rooms_no_dialog_words");
    auto words = nlohmann::json::parse(text_of(pack / "content/screen_words.json"));
    words.erase("file_dialog");
    write(pack / "content/screen_words.json", words.dump(1));
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "content/screen_words.json", "file_dialog", ""))
        << all_of(found);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
    // (The recording, as far as Alt and G.)
    const auto recorded = text_of(rooms / "recordings/save.input");
    const std::string asked = "802 up key:g\n";
    const auto at = recorded.find(asked);
    ASSERT_NE(at, std::string::npos);
    const auto file = starspeed::test_files::temp_root() / "example_pack" / "no_dialog_words.input";
    write(file, recorded.substr(0, at + asked.size()) + "803 up key:left_alt\n820 end\n");
    std::string said;
    EXPECT_EQ(launch(pack, "--replay " + quoted(file), said), 0) << said;
    EXPECT_NE(said.find(", screen file_dialog,"), std::string::npos) << said;
}

TEST(example_rooms_pack, a_game_that_says_where_it_may_be_saved_and_cannot_show_the_dialog_is_told_so) {
    // (Without layouts/window_pages.json and with no cockpit the save and load dialog cannot be drawn: the keys
    // would do nothing, and the game would say nothing of it. The Settings line goes too, which the menus refuse
    // first.)
    const auto pack = copy_of(rooms, "rooms_no_window_pages");
    fs::remove(pack / "layouts/window_pages.json");
    auto menus = text_of(pack / "menus.json");
    const std::string settings = "        {\"label\": \"Settings\", \"action\": \"settings\"},\n";
    ASSERT_NE(menus.find(settings), std::string::npos);
    menus.erase(menus.find(settings), settings.size());
    write(pack / "menus.json", menus);
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, "rules/saving.json", "(file)", "cannot show the save and load dialog"))
        << all_of(found);
    EXPECT_EQ(found.size(), 1u) << all_of(found);
    // Given back, the game is good again.
    fs::copy_file(rooms / "layouts/window_pages.json", pack / "layouts/window_pages.json");
    EXPECT_TRUE(check_pack(pack).empty());
}

TEST(example_rooms_pack, the_walk_acts_on_every_object_from_every_entry_however_the_talks_branch) {
    // (Maren's talk branches without end; the walk gives each entry its own playings, and acts on each object from
    // each entry first, so that a handler that fails only from a later entry is found.)
    for (const auto& [object, entry] : std::vector<std::pair<std::string, std::string>>{{"bottle", "street"},
                                                                                       {"window", "workshop"}}) {
        const auto pack = copy_of(rooms, "rooms_walk_" + entry);
        auto script = text_of(pack / "scripts/rooms.lua");
        const std::string handler = "  function " + object + ":on_click()\n";
        const auto at = script.find(handler);
        ASSERT_NE(at, std::string::npos) << handler;
        script.insert(at + handler.size(),
                      "    if r.entry() == \"" + entry + "\" then error(\"only from " + entry + "\") end\n");
        write(pack / "scripts/rooms.lua", script);
        std::string said;
        EXPECT_EQ(launch(pack, "--walk", said), 1) << said;
        EXPECT_NE(said.find("walk: room (chandlery): not made: from the entry '" + entry + "', acting on '" +
                            object + "'"),
                  std::string::npos)
            << said;
        EXPECT_NE(said.find("only from " + entry), std::string::npos) << said;
    }
}

TEST(example_rooms_pack, each_room_is_entered_alone_by_its_entries_and_drawn) {
    for (const auto& [room, entry] :
         std::vector<std::pair<std::string, std::string>>{{"quay", "boat"},
                                                          {"quay", "shop"},
                                                          {"chandlery", "street"},
                                                          {"chandlery", "workshop"},
                                                          {"workshop", "shop"}}) {
        const fs::path shot = starspeed::test_files::temp_root() / "example_pack" / (room + "_" + entry + ".png");
        fs::create_directories(shot.parent_path());
        fs::remove(shot);
        std::string said;
        EXPECT_EQ(launch(rooms, "--room " + room + " --entry " + entry + " --shot " + quoted(shot), said), 0)
            << said;
        EXPECT_TRUE(fs::is_regular_file(shot)) << said;
        EXPECT_NE(said.find("room " + room + ": in the room"), std::string::npos) << said;
    }
}

#endif
