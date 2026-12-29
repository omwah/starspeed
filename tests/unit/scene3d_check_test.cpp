// `starspeed-pack check` on a pack's 3D scenes: each set file read as the game reads it and judged
// against the pack, and, with the game's scripts loaded, the scenes they register against the set
// files there and the names a menu line, a sequence step or a conversation's action gives. One test
// for each thing it tells, on a copy of the example flying pack.
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;

namespace {

const fs::path example = fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight";

/// A copy of the example flying pack in a folder of this test's, without its own 3D scene (its set
/// file, its script and the line of the pack's script that takes it), its fights in the wide world
/// as the example's are, or in the original games' flat world.
fs::path copy_of_example(const std::string& name, bool wide = true) {
    const fs::path to = starspeed::test_files::temp_root() / "scene3d_check" / name;
    fs::remove_all(to);
    fs::create_directories(to.parent_path());
    fs::copy(example, to, fs::copy_options::recursive);
    fs::remove_all(to / "scenes/3d");
    fs::remove(to / "scripts/ashgate.lua");
    const auto script = to / "scripts/raiders.lua";
    std::string text;
    {
        std::ifstream in(script, std::ios::binary);
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const std::string line = "require(\"scripts.ashgate\")\n";
    const auto at = text.find(line);
    EXPECT_NE(at, std::string::npos) << script;
    if (at != std::string::npos)
        text.erase(at, line.size());
    std::ofstream(script, std::ios::binary) << text;
    // (A pack names no world but the wide one: one not flown there gives no file. The effects of
    // its fights need more of that file than is written here.)
    fs::remove(to / "rules/fight_effects.json");
    if (wide)
        std::ofstream(to / "rules/fight_world.json", std::ios::binary) << R"({"world": "wide"})";
    else
        fs::remove(to / "rules/fight_world.json");
    return to;
}

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// Adds `lua` to the end of the pack's script.
void add_to_script(const fs::path& pack, const std::string& lua) {
    const auto script = pack / "scripts/raiders.lua";
    write(script, text_of(script) + "\n" + lua + "\n");
}

/// Registers the scene `name` in the pack's script (`opts` its options, as Lua).
void register_scene(const fs::path& pack, const std::string& name, const std::string& opts = "{}") {
    add_to_script(pack, "starspeed.scene3d(\"" + name + "\", " + opts +
                            ", function(s, args) s.wait(10) end)");
}

bool has(const std::vector<problem>& found, bool warning, std::string_view file,
         std::string_view place, std::string_view what) {
    return std::ranges::any_of(found, [&](const problem& p) {
        return p.warning == warning && p.file == file && p.place.find(place) != std::string::npos &&
               p.what.find(what) != std::string::npos;
    });
}

std::string all_of(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += (p.warning ? "warning: " : "") + p.file + ": " + p.place + ": " + p.what + "\n";
    return out;
}

/// The problems about 3D scenes: of a file of scenes/3d/, or naming one.
std::vector<problem> about_scenes(const std::vector<problem>& found) {
    std::vector<problem> out;
    for (const auto& p : found)
        if (p.file.starts_with("scenes/3d/") || p.what.find("3D scene") != std::string::npos ||
            p.file == "layouts/boxes.json")
            out.push_back(p);
    return out;
}

/// A set file with one body of the example's own ship.
const char* const good_set = R"({"format": 1,
  "bodies": [{"id": "ship", "model": "ships:courier", "owner": "player"}],
  "cameras": {"wide": {"at": [0, -3000, 400], "look": "ship"}}})";

/// A good set file with `bodies`, `cameras`, `cockpits` and the rest of its keys put in place of
/// its own where given (each the JSON of the key and its value, after a comma).
std::string set_with(const std::string& more) {
    return std::string(
               R"({"format": 1, "bodies": [{"id": "ship", "model": "ships:courier", "owner": "player"}])") +
           more + "}";
}

} // namespace

TEST(scene3d_check, a_pack_without_scenes_is_told_nothing_of_them) {
    const auto pack = copy_of_example("none", false);
    const auto found = check_pack(pack);
    EXPECT_TRUE(about_scenes(found).empty()) << all_of(found);
}

TEST(scene3d_check, a_scene_a_script_registers_with_its_set_is_told_nothing) {
    const auto pack = copy_of_example("good");
    write(pack / "scenes/3d/arrival.json", good_set);
    register_scene(pack, "arrival");
    register_scene(pack, "alone", "{ set = false }");
    const auto found = check_pack(pack);
    EXPECT_TRUE(about_scenes(found).empty()) << all_of(found);
}

TEST(scene3d_check, a_set_file_its_reader_refuses_is_told_with_its_place) {
    const auto pack = copy_of_example("refused");
    write(pack / "scenes/3d/arrival.json", R"({"format": 1, "bodies": [{"id": "ship"}]})");
    register_scene(pack, "arrival");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has(found, false, "scenes/3d/arrival.json", "bodies[0]", "'model' is needed"))
        << all_of(found);
}

TEST(scene3d_check, a_scene_in_a_game_whose_fights_are_not_wide_is_refused_once) {
    const auto pack = copy_of_example("narrow", false);
    write(pack / "scenes/3d/arrival.json", good_set);
    write(pack / "scenes/3d/departure.json", good_set);
    register_scene(pack, "arrival");
    register_scene(pack, "departure");
    const auto found = check_pack(pack);
    const auto told = std::ranges::count_if(found, [](const problem& p) {
        return p.what.find("3D scenes are played in the wide world") != std::string::npos;
    });
    EXPECT_EQ(told, 1) << all_of(found);
}

TEST(scene3d_check, a_model_whose_set_or_mesh_the_game_has_not_is_refused) {
    const auto pack = copy_of_example("models");
    write(pack / "scenes/3d/arrival.json",
          R"({"format": 1, "bodies": [{"id": "a", "model": "ships:nothing"},
                                       {"id": "b", "model": "boats:1"}]})");
    register_scene(pack, "arrival");
    const auto found = check_pack(pack);
    EXPECT_TRUE(
        has(found, false, "scenes/3d/arrival.json", "bodies[0] ('a')", "has no mesh \"nothing\""))
        << all_of(found);
    EXPECT_TRUE(has(found, false, "scenes/3d/arrival.json", "bodies[1] ('b')",
                    "names the set 'boats', which the game has not"))
        << all_of(found);
}

TEST(scene3d_check, an_owner_that_is_no_species_is_a_warning_and_a_palette_one_refused) {
    const auto pack = copy_of_example("owners");
    write(pack / "scenes/3d/arrival.json",
          R"({"format": 1, "palette_species": "pirates",
              "bodies": [{"id": "a", "model": "ships:dart", "owner": "raiders"},
                         {"id": "b", "model": "ships:dart", "owner": "ghosts"}]})");
    register_scene(pack, "arrival");
    const auto found = check_pack(pack);
    EXPECT_TRUE(
        has(found, true, "scenes/3d/arrival.json", "bodies[1] ('b')", "'owner' is \"ghosts\""))
        << all_of(found);
    EXPECT_FALSE(has(found, false, "scenes/3d/arrival.json", "bodies[0]", "owner"))
        << all_of(found);
    EXPECT_TRUE(has(found, false, "scenes/3d/arrival.json", "palette_species", "\"pirates\""))
        << all_of(found);
}

TEST(scene3d_check, a_camera_of_a_view_the_game_has_not_is_refused) {
    const auto pack = copy_of_example("cinematic");
    write(pack / "scenes/3d/arrival.json",
          set_with(R"(, "cameras": {"behind": {"cinematic": "chase", "of": "ship"}})"));
    register_scene(pack, "arrival");
    const auto found = check_pack(pack);
    EXPECT_TRUE(
        has(found, false, "scenes/3d/arrival.json", "cameras.behind", "names the view 'chase'"))
        << all_of(found);
}

TEST(scene3d_check, a_cockpit_the_game_cannot_show_is_refused) {
    const auto pack = copy_of_example("cockpits");
    write(
        pack / "scenes/3d/arrival.json",
        set_with(R"(, "cockpits": {"seat": {"of": "ship", "layout": "bridge", "picture": "bridge"},
                                     "craft": {"of": "ship", "layout": "craft", "craft": 5},
                                     "own": {"of": "ship", "layout": "ship"}})"));
    register_scene(pack, "arrival");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has(found, false, "scenes/3d/arrival.json", "cockpits.seat",
                    "layouts/cockpits/bridge.json, which is not there"))
        << all_of(found);
    EXPECT_TRUE(has(found, false, "scenes/3d/arrival.json", "cockpits.seat 'picture'",
                    "pictures/bridge.png"))
        << all_of(found);
    // (The example has no missile's panel and no craft's own: the game refuses a craft's cockpit.)
    EXPECT_TRUE(has(found, false, "scenes/3d/arrival.json", "cockpits.craft",
                    "the game has no missile's panel the size of its cockpit's space"))
        << all_of(found);
    // (The example has a cockpit of its own.)
    EXPECT_FALSE(has(found, false, "scenes/3d/arrival.json", "cockpits.own", "")) << all_of(found);
}

TEST(scene3d_check, a_system_no_cluster_has_is_refused) {
    const auto pack = copy_of_example("systems");
    write(pack / "scenes/3d/named.json", set_with(R"(, "system": {"at": "Nowhere"})"));
    write(pack / "scenes/3d/placed.json",
          set_with(R"(, "system": {"at": {"cluster": 1, "index": 400}})"));
    write(pack / "scenes/3d/cluster.json",
          set_with(R"(, "system": {"at": {"cluster": 9, "index": 0}})"));
    for (const char* name : {"named", "placed", "cluster"})
        register_scene(pack, name);
    const auto found = check_pack(pack);
    EXPECT_TRUE(has(found, false, "scenes/3d/named.json", "system", "\"Nowhere\""))
        << all_of(found);
    EXPECT_TRUE(has(found, false, "scenes/3d/placed.json", "system", "the place 400"))
        << all_of(found);
    EXPECT_TRUE(has(found, false, "scenes/3d/cluster.json", "system", "no clusters/9.json"))
        << all_of(found);
}

TEST(scene3d_check, a_box_off_the_space_or_of_a_font_the_pack_has_not_is_refused) {
    const auto pack = copy_of_example("boxes");
    write(pack / "scenes/3d/arrival.json", set_with(R"(, "space": [320, 200],
                      "boxes": {"words": {"x": 300, "y": 10, "w": 100, "h": 20},
                                "corner": {"kind": "words", "x": 4, "y": 4, "font": "nofont"}})"));
    register_scene(pack, "arrival");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has(found, false, "scenes/3d/arrival.json", "boxes.words",
                    "off the scene's space of 320 by 200"))
        << all_of(found);
    EXPECT_TRUE(
        has(found, false, "scenes/3d/arrival.json", "boxes.corner", "there is no font 'nofont'"))
        << all_of(found);
}

TEST(scene3d_check, a_box_of_the_pack_off_a_scene_s_space_is_refused) {
    const auto pack = copy_of_example("pack_boxes");
    write(pack / "layouts/boxes.json", R"({"words": {"x": 400, "y": 10, "w": 100, "h": 20}})");
    write(pack / "scenes/3d/arrival.json", set_with(R"(, "space": [320, 200])"));
    register_scene(pack, "arrival");
    const auto found = check_pack(pack);
    EXPECT_TRUE(
        has(found, true, "layouts/boxes.json", "'words'", "off the scene's space of 320 by 200"))
        << all_of(found);
}

TEST(scene3d_check, a_scene_registered_with_no_set_file_is_refused) {
    const auto pack = copy_of_example("no_set");
    register_scene(pack, "arrival");
    register_scene(pack, "other", "{ set = \"elsewhere\" }");
    register_scene(pack, "alone", "{ set = false }");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has(found, false, "scenes/3d/arrival.json", "(file)",
                    "is not there, and the 3D scene 'arrival'"))
        << all_of(found);
    EXPECT_TRUE(has(found, false, "scenes/3d/elsewhere.json", "(file)", "the 3D scene 'other'"))
        << all_of(found);
    EXPECT_FALSE(has(found, false, "scenes/3d/alone.json", "", "")) << all_of(found);
}

TEST(scene3d_check, a_set_file_no_scene_is_played_with_is_a_warning) {
    const auto pack = copy_of_example("stray");
    write(pack / "scenes/3d/stray.json", good_set);
    const auto found = check_pack(pack);
    EXPECT_TRUE(has(found, true, "scenes/3d/stray.json", "(file)",
                    "no script registers a 3D scene played with this set file"))
        << all_of(found);
}

TEST(scene3d_check, a_name_no_script_registers_is_refused_where_it_is_given) {
    const auto pack = copy_of_example("names");
    write(pack / "scenes/3d/arrival.json", good_set);
    register_scene(pack, "arrival");
    // A menu line, a sequence step and a conversation's actions, each naming one that is
    // registered and one that is not.
    auto menus = text_of(pack / "menus.json");
    const std::string quit = R"({"label": "Quit", "action": "quit"})";
    menus.replace(menus.find(quit), quit.size(),
                  R"({"label": "Film", "action": "scene3d", "scene3d": "arrival"},
                     {"label": "Other film", "action": "scene3d", "scene3d": "missing"}, )" +
                      quit);
    write(pack / "menus.json", menus);
    auto title = text_of(pack / "sequences/title.json");
    const std::string steps = R"("steps": [)";
    title.replace(title.find(steps), steps.size(),
                  steps + R"({"scene3d": "arrival"}, {"scene3d": "absent"}, )");
    write(pack / "sequences/title.json", title);
    write(
        pack / "words/extra.json",
        R"({"speaker": "X", "labels": {}, "nodes": {"a": {"actions": ["scene3d:arrival", "scene3d_after:gone"]}}})");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has(found, false, "menus.json", "choice 5", "names the 3D scene 'missing'"))
        << all_of(found);
    EXPECT_FALSE(has(found, false, "menus.json", "choice 4", "")) << all_of(found);
    EXPECT_TRUE(has(found, false, "sequences/title.json", "step 2", "'absent'")) << all_of(found);
    EXPECT_FALSE(has(found, false, "sequences/title.json", "step 1", "3D scene")) << all_of(found);
    EXPECT_TRUE(has(found, false, "words/extra.json", "nodes.a.actions[1]",
                    "names the 3D scene 'gone', which no script of the game registers"))
        << all_of(found);
    EXPECT_FALSE(has(found, false, "words/extra.json", "nodes.a.actions[0]", "")) << all_of(found);
}

TEST(scene3d_check, a_craft_past_the_game_s_kinds_is_a_warning_where_the_missile_s_panel_is_shown) {
    const auto pack = copy_of_example("craft_kinds");
    // (A missile's panel the size of the cockpit's space.)
    auto cockpit = text_of(pack / "content/cockpit.json");
    cockpit.replace(cockpit.find('{'), 1, R"({"bracket_picture": "cockpit",)");
    write(pack / "content/cockpit.json", cockpit);
    write(pack / "scenes/3d/arrival.json",
          set_with(R"(, "cockpits": {"craft": {"of": "ship", "layout": "craft", "craft": 5}})"));
    register_scene(pack, "arrival");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has(found, true, "scenes/3d/arrival.json", "cockpits.craft",
                    "'craft' is 5, and the game's kinds of craft are numbered 0 to 0"))
        << all_of(found);
    EXPECT_FALSE(has(found, false, "scenes/3d/arrival.json", "cockpits.craft", ""))
        << all_of(found);
}

TEST(scene3d_check, a_set_is_judged_against_the_game_with_its_bundled_mods_over_it) {
    const auto pack = copy_of_example("bundled");
    // (A mod of the pack's that gives the view the set's camera is made from.)
    write(pack / "mods/views/mod.toml",
          "id = \"views\"\nname = \"Views\"\nversion = \"1.0.0\"\nkind = \"data\"\napi = 1\n");
    write(pack / "mods/views/layouts/cinematic.json",
          R"({"views": [{"id": "chase", "at": [0, -2000, 400]}]})");
    auto toml = text_of(pack / "game.toml");
    toml.replace(toml.find("[program]"), 9, "mods = [\"mods/views\"]\n\n[program]");
    write(pack / "game.toml", toml);
    write(pack / "scenes/3d/arrival.json",
          set_with(R"(, "cameras": {"behind": {"cinematic": "chase", "of": "ship"}})"));
    register_scene(pack, "arrival");
    const auto found = check_pack(pack);
    EXPECT_FALSE(has(found, false, "scenes/3d/arrival.json", "cameras.behind", ""))
        << all_of(found);
}

TEST(scene3d_check, the_pack_s_boxes_are_judged_as_a_scene_lays_them) {
    const auto pack = copy_of_example("laid_boxes");
    write(pack / "layouts/boxes.json",
          R"({"words": {"x": 400, "y": 10, "w": 100, "h": 20},
              "answers": {"x": 400, "y": 10, "w": 100},
              "far": {"kind": "words", "x": 600, "y": 10, "w": 100, "h": 20}})");
    // (The set lays its own words box over the pack's, inside its space; the pack's answers box
    // is off it; the pack's box "far" is laid only where a script names it.)
    write(pack / "scenes/3d/arrival.json",
          set_with(R"(, "space": [320, 200], "boxes": {"words": {"x": 10, "w": 100}})"));
    register_scene(pack, "arrival");
    const auto found = check_pack(pack);
    EXPECT_FALSE(has(found, false, "layouts/boxes.json", "", "")) << all_of(found);
    EXPECT_FALSE(has(found, true, "layouts/boxes.json", "'words'", "")) << all_of(found);
    EXPECT_FALSE(has(found, false, "scenes/3d/arrival.json", "boxes.words", "")) << all_of(found);
    EXPECT_TRUE(has(found, true, "layouts/boxes.json", "'answers'",
                    "off the scene's space of 320 by 200 (scenes/3d/arrival.json)"))
        << all_of(found);
    EXPECT_FALSE(has(found, true, "layouts/boxes.json", "'far'", "")) << all_of(found);
}

TEST(scene3d_check, a_conversation_nested_deep_is_gone_through_without_running_out) {
    const auto pack = copy_of_example("deep");
    write(pack / "scenes/3d/arrival.json", good_set);
    register_scene(pack, "arrival");
    constexpr int deep = 100000;
    write(pack / "words/deep.json",
          "{\"a\": " + std::string(deep, '[') + "\"scene3d:gone\"" + std::string(deep, ']') + "}");
    const auto found = check_pack(pack);
    EXPECT_TRUE(std::ranges::any_of(found, [](const problem& p) {
        return p.file == "words/deep.json" && p.place.starts_with("a[0][0]") &&
               p.what.find("names the 3D scene 'gone'") != std::string::npos;
    })) << all_of(found).substr(0, 2000);
}
