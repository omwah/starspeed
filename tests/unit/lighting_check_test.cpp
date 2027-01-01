// `starspeed-pack check` on a pack that gives `content/lighting.json`.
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

bool has(const std::vector<problem>& found, std::string_view what) {
    return std::ranges::any_of(found, [&](const problem& p) {
        return !p.warning && format(p).find(what) != std::string::npos;
    });
}

} // namespace

TEST(lighting_check, a_pack_with_lighting_says_the_format_that_brought_it) {
    const fs::path pack = starspeed::test_files::temp_root() / "lighting_check" / "pack";
    fs::remove_all(pack);
    fs::create_directories(pack / "content");
    const auto write = [&](const char* file, const std::string& text) {
        std::ofstream(pack / file, std::ios::binary) << text;
    };
    const std::string manifest = "id = \"p\"\nname = \"P\"\napi = 1\n";
    write("content/lighting.json", "{}");
    write("game.toml", manifest + "format = 7\n");
    EXPECT_TRUE(has(check_pack(pack), "needs pack format 8"));
    write("game.toml", manifest + "format = 8\n");
    EXPECT_FALSE(has(check_pack(pack), "needs pack format 8"));
}

TEST(lighting_check, an_emitter_is_on_a_model_and_gives_off_a_kind_the_pack_has) {
    const fs::path pack = starspeed::test_files::temp_root() / "lighting_check" / "emitters";
    fs::remove_all(pack);
    fs::create_directories(pack.parent_path());
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", pack,
             fs::copy_options::recursive);
    const auto told = [&](const std::string& model, const std::string& effect) {
        std::ofstream(pack / "content/model_looks.json", std::ios::binary)
            << R"({"emitters": {")" + model + R"(": [{"id": "valve", "effect": ")" + effect +
                   R"(", "at": [0, 0, 0], "facing": [1, 0, 0]}]}})";
        return check_pack(pack);
    };
    EXPECT_FALSE(has(told("courier", "vapour"), "model_looks.json"));
    EXPECT_TRUE(has(told("frigate", "vapour"), "'frigate' is not the name of a model"));
    EXPECT_TRUE(has(
        told("courier", "fog"),
        "'courier': the emitter 'valve': content/particles.json has no kind of "
        "particles 'fog'. The kinds an emitter can give off are: drip, leak_sparks, vapour, wake, "
        "wisp."));
    EXPECT_TRUE(has(told("courier", "sparks"), "the kind of particles 'sparks' has no 'rate' in "
                                               "content/particles.json"));
    // (One made for the air of a room does as any other in space, and is warned of.)
    const auto found = told("courier", "wisp");
    EXPECT_FALSE(has(found, "model_looks.json"));
    EXPECT_TRUE(std::ranges::any_of(found, [](const problem& p) {
        return p.warning && format(p).find("Space has no air") != std::string::npos;
    }));
}

TEST(lighting_check, a_part_that_shines_is_a_part_of_a_model_and_no_lamp) {
    const fs::path pack = starspeed::test_files::temp_root() / "lighting_check" / "shine";
    fs::remove_all(pack);
    fs::create_directories(pack.parent_path());
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", pack,
             fs::copy_options::recursive);
    const auto told = [&](const std::string& looks) {
        std::ofstream(pack / "content/model_looks.json", std::ios::binary) << looks;
        return check_pack(pack);
    };
    auto found = told(R"({"parts": {"courier": {"hull": {"shine": 50}}}})");
    EXPECT_FALSE(has(found, "model_looks.json"));
    found = told(R"({"parts": {"frigate": {"hull": {"shine": 50}}}})");
    EXPECT_TRUE(has(found, "'frigate' is not the name of a model the game has."));
    found = told(R"({"parts": {"ships:courier": {"chrome": {"shine": 50}}}})");
    EXPECT_TRUE(has(found, "the model has no part 'chrome'. The parts of ships:courier that can "
                           "shine are: dark, glass, hull, steel, trim."));
    found = told(R"({"parts": {"courier": {"burn": {"shine": 50}}}})");
    EXPECT_TRUE(
        has(found, "the part 'burn' is a lamp, which gives light itself and cannot shine."));
    // A mesh of the name in two sets: a part need be in one of them only.
    fs::copy_file(pack / "models/buoy.glb", pack / "models/other.glb");
    std::ofstream(pack / "models/others.json", std::ios::binary)
        << R"({"meshes": [{"name": "courier", "file": "other.glb", "scale": 24, "radius": 18}]})";
    found = told(R"({"parts": {"courier": {"hull": {"shine": 50}, "trim": {"shine": 50}}}})");
    EXPECT_FALSE(has(found, "model_looks.json"));
    found = told(R"({"parts": {"courier": {"chrome": {"shine": 50}}}})");
    EXPECT_TRUE(
        has(found,
            "'courier': the model has no part 'chrome'. The parts of others:courier "
            "that can shine are: dark, steel, trim. The parts of ships:courier that can shine "
            "are: dark, glass, hull, steel, trim.") ||
        has(found,
            "'courier': the model has no part 'chrome'. The parts of ships:courier "
            "that can shine are: dark, glass, hull, steel, trim. The parts of others:courier that "
            "can shine are: dark, steel, trim."));
    // A set with an entry of its own takes nothing from the mesh's name alone.
    found = told(R"({"parts": {"ships:courier": {"hull": {"shine": 50}},
                               "courier": {"hull": {"shine": 50}}}})");
    EXPECT_TRUE(has(found, "'courier': the model has no part 'hull'. The parts of others:courier "
                           "that can shine are: dark, steel, trim."));
    EXPECT_FALSE(has(found, "The parts of ships:courier"));
}

TEST(lighting_check, a_part_of_glass_is_a_part_of_a_model_and_no_lamp_and_needs_its_format) {
    const fs::path pack = starspeed::test_files::temp_root() / "lighting_check" / "glass";
    fs::remove_all(pack);
    fs::create_directories(pack.parent_path());
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", pack,
             fs::copy_options::recursive);
    const auto told = [&](const std::string& looks) {
        std::ofstream(pack / "content/model_looks.json", std::ios::binary) << looks;
        return check_pack(pack);
    };
    std::string manifest;
    {
        std::ifstream in(pack / "game.toml", std::ios::binary);
        manifest.assign(std::istreambuf_iterator<char>(in), {});
    }
    const auto at = manifest.find("\nformat = 13");
    ASSERT_NE(at, std::string::npos);
    const auto say = [&](const char* format) {
        std::ofstream(pack / "game.toml", std::ios::binary) << manifest.replace(at, 12, format);
    };
    say("\nformat = 10");
    auto found = told(R"({"parts": {"courier": {"trim": {"glass": 20}}}})");
    EXPECT_FALSE(has(found, "model_looks.json: "));
    EXPECT_TRUE(has(found, "content/model_looks.json with 'glass' on 'courier', which needs pack "
                           "format 11"));
    say("\nformat = 11");
    EXPECT_FALSE(has(told(R"({"parts": {"courier": {"trim": {"glass": 20}}}})"), "format 11"));
    found = told(R"({"parts": {"courier": {"chrome": {"glass": 20}}}})");
    EXPECT_TRUE(has(found, "the model has no part 'chrome'"));
    found = told(R"({"parts": {"courier": {"burn": {"glass": 20}}}})");
    EXPECT_TRUE(has(found, "the part 'burn' is a lamp, which gives light itself and cannot be "
                           "glass."));
}

TEST(lighting_check, a_scenes_own_strengths_need_the_packs_lighting) {
    const fs::path pack = starspeed::test_files::temp_root() / "lighting_check" / "scene";
    fs::remove_all(pack);
    fs::create_directories(pack.parent_path());
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", pack,
             fs::copy_options::recursive);
    const fs::path set = pack / "scenes/3d/ashgate_hail.json";
    std::ifstream in(set, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    in.close();
    const auto told = [&](const std::string& light) {
        std::string now = text;
        now.insert(now.find('{') + 1, "\"light\": " + light + ",");
        std::ofstream(set, std::ios::binary) << now;
        return check_pack(pack);
    };
    // (Not a warning either.)
    for (const auto& one : told(R"({"shade": 140, "sun_from": [0, -5, 9]})"))
        EXPECT_EQ(format(one).find("ashgate_hail.json"), std::string::npos) << format(one);
    EXPECT_TRUE(has(told(R"({"shade": 201})"), "ashgate_hail.json"));
    EXPECT_TRUE(has(told(R"({"gloom": 1})"), "gloom"));
    EXPECT_TRUE(has(told(R"({"sun_from": [0, 0, 0]})"), "not all zero"));
    fs::remove(pack / "content/lighting.json");
    EXPECT_TRUE(has(told(R"({"shade": 140})"), "the pack does not ask for lighting"));
}

TEST(lighting_check, a_nozzle_larger_than_its_model_is_warned_of) {
    const fs::path pack = starspeed::test_files::temp_root() / "lighting_check" / "nozzles";
    fs::remove_all(pack);
    fs::create_directories(pack.parent_path());
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", pack,
             fs::copy_options::recursive);
    const auto warned = [&](const std::string& size) {
        std::ofstream(pack / "content/model_looks.json", std::ios::binary)
            << R"({"emitters": {"courier": [{"id": "wake", "effect": "wake", "at": [0, -138, 0],
                "facing": [0, -1, 0], "nozzle": )" +
                   size + "}]}}";
        const auto found = check_pack(pack);
        return std::ranges::any_of(found, [](const auto& one) {
            return format(one).find("the 'nozzle' is larger than the whole model") !=
                   std::string::npos;
        });
    };
    EXPECT_FALSE(warned("20"));
    EXPECT_TRUE(warned("2000"));
    EXPECT_TRUE(warned("[4, 2000]"));
}

TEST(lighting_check, a_blow_lets_off_kinds_of_particles_the_pack_has_in_a_burst) {
    const fs::path pack = starspeed::test_files::temp_root() / "lighting_check" / "blows";
    fs::remove_all(pack);
    fs::create_directories(pack.parent_path());
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", pack,
             fs::copy_options::recursive);
    const auto told = [&](const std::string& kind) {
        std::ofstream(pack / "rules/fight_effects.json", std::ios::binary)
            << R"({"dealt": {"bolt": {"hull": {"colours": [95], "life": 5, "particles": [")" +
                   kind + R"("]}}}})";
        return check_pack(pack);
    };
    EXPECT_FALSE(has(told("sparks"), "fight_effects.json"));
    EXPECT_TRUE(has(told("fog"), "content/particles.json has no kind of particles 'fog'. The kinds "
                                 "that come in a burst are: pieces, sparks."));
    EXPECT_TRUE(has(told("wake"), "the kind of particles 'wake' has no 'burst' in "
                                  "content/particles.json, so a blow or a blast lets none of it "
                                  "off."));
    // Kinds that would not fly in a fight as they say.
    const auto warned = [](const std::vector<problem>& found, std::string_view what) {
        return std::ranges::any_of(found, [&](const problem& p) {
            return p.warning && format(p).find(what) != std::string::npos;
        });
    };
    std::ofstream(pack / "content/particles.json", std::ios::binary)
        << R"({"sparks": {"shape": "dot", "colours": [[9, 9, 9]], "size": [1, 1], "life": 1,
                          "speed": [9, 9], "spread": 70, "burst": 9},
               "sinking": {"shape": "dot", "colours": [[9, 9, 9]], "size": [1, 1], "life": 1,
                           "speed": [9, 9], "spread": 180, "burst": 9, "fall": 20}})";
    EXPECT_TRUE(warned(told("sinking"), "'sinking' has a 'fall', 'drag' or 'sway'"));
    EXPECT_FALSE(warned(told("sinking"), "'spread' under 180"));
    EXPECT_FALSE(warned(told("sparks"), "'spread' under 180")) << "a blow's go to one side";
    std::ofstream(pack / "rules/fight_effects.json", std::ios::binary)
        << R"({"destroyed": [{"life": 9, "particles": ["sparks"]}]})";
    EXPECT_TRUE(warned(check_pack(pack), "'sparks' has a 'spread' under 180"));
}
