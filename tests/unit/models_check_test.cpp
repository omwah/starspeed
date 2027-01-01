// `starspeed-pack check` on the 3D models of a pack: what the game cannot use of them, and why.
#include "pack/pack_tool.h"
#include "temp_root.h"
#include "unit/moving_models.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace starspeed;
using namespace starspeed::tools::pack;

namespace {

/// A pack of nothing but the model set "props", whose one model "gate" is the file given.
class pack_of_models {
public:
    explicit pack_of_models(const std::string& name)
        : dir_(test_files::temp_root() / "models_check" / name) {
        fs::remove_all(dir_);
        write("game.toml", "id = \"p\"\nname = \"P\"\napi = 1\nformat = 12\n");
        write("models/props.json",
              R"({"meshes": [{"name": "gate", "file": "gate.glb", "radius": 9}]})");
    }
    void write(const std::string& file, std::string_view text) const {
        fs::create_directories((dir_ / file).parent_path());
        std::ofstream(dir_ / file, std::ios::binary) << text;
    }
    void model(const std::vector<std::uint8_t>& file) const {
        write("models/gate.glb", {reinterpret_cast<const char*>(file.data()), file.size()});
    }
    std::vector<problem> check() const { return check_pack(dir_); }

private:
    fs::path dir_;
};

std::string all(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

/// The first thing found of `file` that says `what`, or null.
const problem* find(const std::vector<problem>& found, std::string_view file,
                    std::string_view what) {
    const auto at = std::ranges::find_if(found, [&](const problem& p) {
        return p.file == file && p.what.find(what) != std::string::npos;
    });
    return at == found.end() ? nullptr : &*at;
}

} // namespace

TEST(models_check, a_picture_of_a_model_that_cannot_be_used_is_named) {
    const pack_of_models pack("picture");
    auto gate = test::gate_maker();
    gate.json["images"] = {{{"uri", "gate_colours.png"}}};
    gate.json["textures"] = {{{"source", 0}}};
    gate.json["materials"][1]["pbrMetallicRoughness"]["baseColorTexture"] = {{"index", 0}};
    pack.model(gate.file());
    const auto found = pack.check();
    const auto* const told = find(found, "models/gate.glb", "gate_colours.png");
    ASSERT_TRUE(told) << all(found);
    EXPECT_TRUE(told->warning);
}

TEST(models_check, a_set_or_a_model_that_cannot_be_read_is_told_first_with_the_reason) {
    const pack_of_models pack("unreadable");
    pack.model(test::gate_maker().file());
    pack.write("scenes/3d/yard.json",
               R"({"format": 1, "bodies": [{"id": "gate", "model": "props:gate"}]})");
    EXPECT_FALSE(find(pack.check(), "models/props.json", ""));
    pack.write("models/props.json",
               R"({"meshes": [{"name": "gate", "file": "gate.glb", "radius": 9, "sise": 2}]})");
    auto found = pack.check();
    ASSERT_FALSE(found.empty());
    EXPECT_EQ(found[0].file, "models/props.json") << all(found);
    EXPECT_NE(found[0].what.find("sise"), std::string::npos) << all(found);
    // (And what follows from it says so too.)
    const auto* const body = find(found, "scenes/3d/yard.json", "sise");
    EXPECT_TRUE(body) << all(found);
    EXPECT_FALSE(find(found, "scenes/3d/yard.json", "has no model set")) << all(found);

    pack.write("models/props.json",
               R"({"meshes": [{"name": "gate", "file": "gate.glb", "radius": 9}]})");
    pack.write("models/gate.glb", "no model at all");
    found = pack.check();
    EXPECT_EQ(found.at(0).file, "models/gate.glb") << all(found);
    pack.write("models/props.json",
               R"({"meshes": [{"name": "gate", "file": "gates.glb", "radius": 9}]})");
    found = pack.check();
    EXPECT_EQ(found.at(0).file, "models/props.json") << all(found);
    EXPECT_NE(found.at(0).what.find("gates.glb"), std::string::npos) << all(found);
}

TEST(models_check, what_a_model_holds_that_the_game_does_not_do_is_told) {
    const pack_of_models pack("ignored");
    auto gate = test::gate_maker();
    gate.json["materials"][0]["name"] = "pane";
    gate.json["materials"][0]["alphaMode"] = "BLEND";
    pack.model(gate.file());
    const auto found = pack.check();
    const auto* const told = find(found, "models/gate.glb", "'pane' is see-through");
    ASSERT_TRUE(told) << all(found);
    EXPECT_TRUE(told->warning);
}

TEST(models_check, the_clips_and_parts_named_are_the_models_and_need_their_format) {
    const pack_of_models pack("moves");
    pack.model(test::gate_maker().file());
    const auto set = [](const std::string& clip) {
        return R"({"format": 1, "bodies": [{"id": "gate", "model": "props:gate", "animate": {"clip": ")" +
               clip + "\"}}]}";
    };
    const auto script = [](const std::string& clip, const std::string& part) {
        return "-- { kind = \"animate\", body = \"gate\", clip = \"none\" }\n"
               "starspeed.scene3d(\"yard\", {}, function(s)\n"
               "  s.timeline({ clips = { { at = 0, kind = \"animate\", body = \"gate\", clip = \"" +
               clip + "\" } } })\n  s.body(\"gate\"):turn_part(\"" + part +
               "\", { to = { 90, 0, 0 } })\nend)\n";
    };
    const auto looks = [](const std::string& node) {
        return R"({"lamps": {"gate": {"lights": [{"id": "l", "at": [0, 0, 0], "colour": [9, 9, 9], "reach": 9, "node": ")" +
               node + "\"}]}}}";
    };
    pack.write("game.toml", "id = \"p\"\nname = \"P\"\napi = 1\nformat = 13\n");
    pack.write("scenes/3d/yard.json", set("open"));
    pack.write("main.lua", script("swing", "door"));
    pack.write("content/model_looks.json", looks("door"));
    auto found = pack.check();
    for (const char* file : {"scenes/3d/yard.json", "main.lua", "content/model_looks.json"})
        EXPECT_FALSE(find(found, file, "the model")) << all(found);
    EXPECT_FALSE(find(found, "game.toml", "needs pack format")) << all(found);

    pack.write("game.toml", "id = \"p\"\nname = \"P\"\napi = 1\nformat = 12\n");
    pack.write("scenes/3d/yard.json", set("opens"));
    pack.write("main.lua", script("swings", "doors"));
    pack.write("content/model_looks.json", looks("doorway"));
    found = pack.check();
    EXPECT_TRUE(find(found, "scenes/3d/yard.json", "no clip 'opens'")) << all(found);
    EXPECT_TRUE(find(found, "main.lua", "no clip 'swings'")) << all(found);
    EXPECT_TRUE(find(found, "main.lua", "no part 'doors'")) << all(found);
    EXPECT_TRUE(find(found, "content/model_looks.json", "no part 'doorway'")) << all(found);
    EXPECT_TRUE(find(found, "game.toml", "needs pack format 13")) << all(found);
}

TEST(models_check, a_scripts_own_method_called_animate_asks_for_no_format) {
    const pack_of_models pack("own_method");
    pack.model(test::gate_maker().file());
    const std::string calls = "local open = starspeed.scene3d\nlocal t = {" +
                              std::string(300000, '1') + "}\nlocal spark = {}\n";
    pack.write("scripts/a.lua",
               calls + "function spark:animate(n) end\nspark:animate(3)\n--[[\nb:animate(1)\n]]\n");
    EXPECT_FALSE(find(pack.check(), "game.toml", "needs pack format 13")) << all(pack.check());
    pack.write("scripts/a.lua", calls + "local b = s.body('x')\nb:animate('Walk')\n");
    EXPECT_TRUE(find(pack.check(), "game.toml", "needs pack format 13")) << all(pack.check());
}

TEST(models_check, what_only_a_comment_or_a_text_of_a_script_says_asks_for_no_format) {
    const pack_of_models pack("said_only");
    pack.model(test::gate_maker().file());
    const auto asks = [&](const std::string& script) {
        pack.write("scripts/a.lua", "local open = starspeed.scene3d\n" + script + "\n");
        return find(pack.check(), "game.toml", "needs pack format 13");
    };
    EXPECT_FALSE(asks("-- b:animate('Walk')\n--[==[ b:animate('Walk') ]] ]==] local a = 1"));
    EXPECT_FALSE(
        asks("local t = { text = \"say b:animate('Walk') \\\" or { kind = 'animate' }\" }"));
    EXPECT_FALSE(asks("local t = [=[ b:animate('Walk') ]] ]=]"));
    EXPECT_FALSE(asks("local t = { kind = 'move', animate = 1 }"));
    // (And after each of them the script is read on; a bracket in a text closes no table.)
    EXPECT_TRUE(asks("local t = [=[ ]] ]=] b:animate('Walk')"));
    EXPECT_TRUE(asks("--[[ it's ]] b : animate ( 'Walk' )"));
    EXPECT_TRUE(asks("local t = { text = \"}\", at = { 1.5, -2 }, kind = 'animate' }"));
    EXPECT_TRUE(asks("s.wait_clip(b)"));
    EXPECT_TRUE(asks("b:express(false)"));
}

TEST(models_check, clips_shared_with_another_skeleton_and_marks_of_nothing_are_told_in_sentences) {
    const pack_of_models pack("shared");
    auto still = test::gate_maker();
    still.json.erase("animations");
    pack.model(still.file());
    const auto moves = test::gate_maker().file();
    pack.write("models/moves.glb", {reinterpret_cast<const char*>(moves.data()), moves.size()});
    const auto arm = test::arm_maker().file();
    pack.write("models/arm.glb", {reinterpret_cast<const char*>(arm.data()), arm.size()});
    pack.write("game.toml", "id = \"p\"\nname = \"P\"\napi = 1\nformat = 13\n");
    const auto list = [](const std::string& clips, const std::string& marks) {
        return R"({"meshes": [{"name": "gate", "file": "gate.glb", "radius": 9, "clips": [)" +
               clips + "]}], \"marks\": " + marks + "}";
    };
    pack.write(
        "scenes/3d/yard.json",
        R"({"format": 1, "bodies": [{"id": "gate", "model": "props:gate", "animate": {"clip": "open"}},
                   {"id": "lamp", "model": "props:gate", "held": {"by": "gate", "part": "door"}}]})");
    pack.write("models/props.json",
               list(R"("moves.glb")", R"({"moves.glb": {"open": [{"at": 1, "name": "half"}]}})"));
    auto found = pack.check();
    EXPECT_FALSE(find(found, "models/props.json", "")) << all(found);
    EXPECT_FALSE(find(found, "scenes/3d/yard.json", "the model")) << all(found);

    pack.write(
        "models/props.json",
        list(
            R"("moves.glb", "arm.glb", "gone.glb")",
            R"({"moves.glb": {"open": [{"at": 9, "name": "late"}, {"at": 1, "name": "half", "sound": "effect.creak"}],
                                      "shut": [{"at": 1, "name": "x"}]},
                        "other.glb": {"open": []}})"));
    pack.write("scenes/3d/yard.json",
               R"({"format": 1, "bodies": [{"id": "gate", "model": "props:gate"},
                   {"id": "lamp", "model": "props:gate", "held": {"by": "gate", "part": "knob"}}]})");
    found = pack.check();
    for (const char* words :
         {"arm.glb", "gone.glb", "'late'", "'shut'", "other.glb", "effect.creak"}) {
        const auto* const told = find(found, "models/props.json", words);
        ASSERT_TRUE(told) << words << "\n" << all(found);
        EXPECT_TRUE(told->what.ends_with('.') || told->what.ends_with(')')) << told->what;
    }
    EXPECT_TRUE(find(found, "scenes/3d/yard.json", "no part 'knob'")) << all(found);

    // An older format has none of it.
    pack.write("game.toml", "id = \"p\"\nname = \"P\"\napi = 1\nformat = 12\n");
    found = pack.check();
    EXPECT_TRUE(find(found, "game.toml", "needs pack format 13")) << all(found);
}

TEST(models_check, expressions_and_mouths_name_what_the_model_has_and_need_their_format) {
    const pack_of_models pack("faces");
    pack.model(test::face_maker().file());
    const auto list = [&](const std::string& more) {
        pack.write("models/props.json",
                   R"({"meshes": [{"name": "gate", "file": "gate.glb", "radius": 9, )" + more +
                       "}]}");
    };
    const std::string good =
        R"("expressions": {"happy": {"smile": 80}}, "mouth": {"jaw": "jaw", "turn": [0, -20, 0]})";
    list(good);
    EXPECT_TRUE(find(pack.check(), "game.toml", "needs pack format 13"));
    pack.write("game.toml", "id = \"p\"\nname = \"P\"\napi = 1\nformat = 13\n");
    pack.write(
        "scenes/3d/yard.json",
        R"({"format": 1, "bodies": [{"id": "gate", "model": "props:gate", "expression": "happy"}]})");
    pack.write("main.lua", "starspeed.scene3d(\"yard\", {}, function(s)\n"
                           "  s.body(\"gate\"):express(\"happy\")\n"
                           "  s.body(\"gate\"):shape(\"smile\", 20)\nend)\n");
    auto found = pack.check();
    EXPECT_FALSE(find(found, "models/props.json", "")) << all(found);
    EXPECT_FALSE(find(found, "scenes/3d/yard.json", "expression")) << all(found);
    EXPECT_FALSE(find(found, "main.lua", "")) << all(found);

    list(
        R"("expressions": {"happy": {"smiel": 80}}, "mouth": {"open": "mouth_open", "jaw": "chin"})");
    pack.write("main.lua", "starspeed.scene3d(\"yard\", {}, function(s)\n"
                           "  s.body(\"gate\"):express(\"sad\")\nend)\n");
    found = pack.check();
    EXPECT_TRUE(find(found, "models/props.json", "'smiel'")) << all(found);
    EXPECT_TRUE(find(found, "models/props.json", "'chin'")) << all(found);
    EXPECT_TRUE(find(found, "main.lua", "no expression 'sad'")) << all(found);
    for (const char* wrong :
         {R"("expressions": {"happy": {"smile": 0.5}})", R"("expressions": [])", R"("mouth": {})",
          R"("mouth": {"open": "smile", "turn": [0, 1, 0]})", R"("mouth": {"jaw": 3})",
          R"("expressions": {"happy": {"smile": 1e300}})"}) {
        list(wrong);
        EXPECT_TRUE(find(pack.check(), "models/props.json", "must be an object")) << wrong;
    }
}

TEST(models_check, what_a_model_does_in_flight_is_held_to_the_model_and_needs_its_format) {
    const pack_of_models pack("in_flight");
    pack.model(test::gate_maker().file());
    const auto list = [](const std::string& moves) {
        return R"({"meshes": [{"name": "gate", "file": "gate.glb", "radius": 9, "moves": [)" +
               moves + "]}]}";
    };
    pack.write("game.toml", "id = \"p\"\nname = \"P\"\napi = 1\nformat = 13\n");
    pack.write(
        "models/props.json",
        list(R"({"clip": "open", "while": "near_port"}, {"part": "door", "spin": [9, 0, 0]})"));
    auto found = pack.check();
    EXPECT_FALSE(find(found, "models/props.json", "")) << all(found);

    pack.write("game.toml", "id = \"p\"\nname = \"P\"\napi = 1\nformat = 12\n");
    pack.write("models/props.json",
               list(R"({"clip": "shut"}, {"part": "knob", "spin": [9, 0, 0]})"));
    found = pack.check();
    EXPECT_TRUE(find(found, "models/props.json", "no clip 'shut'")) << all(found);
    EXPECT_TRUE(find(found, "models/props.json", "no part 'knob'")) << all(found);
    EXPECT_TRUE(find(found, "game.toml", "needs pack format 13")) << all(found);

    pack.write("models/props.json", list(R"({"clip": "open", "on": "tea"})"));
    found = pack.check();
    EXPECT_TRUE(find(found, "models/props.json", "'tea'")) << all(found);
}

TEST(models_check, a_script_with_a_very_long_text_is_read_and_not_gone_down_into) {
    const pack_of_models pack("long_text");
    pack.model(test::gate_maker().file());
    pack.write("scenes/3d/yard.json",
               R"({"format": 1, "bodies": [{"id": "gate", "model": "props:gate"}]})");
    const auto script = [&](const std::string& before, const std::string& more) {
        pack.write("main.lua", "starspeed.scene3d(\"yard\", {}, function(s)\n  " + before +
                                   "{ text = \"" + std::string(400000, 'a') + "\"" + more +
                                   " }\nend)\n");
        return pack.check();
    };
    EXPECT_FALSE(find(script("s.say", ""), "game.toml", "needs pack format 13"));
    EXPECT_TRUE(find(script("s.say", ", body = \"gate\""), "game.toml", "needs pack format 13"));
    EXPECT_TRUE(find(script("s.body(\"gate\"):follow", ", part = \"door\""), "game.toml",
                     "needs pack format 13"));
}
