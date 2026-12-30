// What a pack gives of the tables a fight is made from: the boxes shots are tested against, as
// lists.
#include "games/common/combat/ship_stats.h"
#include "games/common/trade/item_table.h"
#include "games/dos16/combat/combat.h"
#include "games/wide/pack/pack_content.h"
#include "games/wide/pack/withheld_screens.h"
#include "games/wide/present/mesh_painter.h"
#include "games/wide/supply/cockpit_content_json.h"
#include "games/wide/supply/hit_boxes_json.h"
#include "games/wide/supply/mesh_content.h"
#include "games/wide/supply/stand_ins_json.h"
#include "games/wide/supply/starting_goods_json.h"
#include "games/wide/supply/viewer_json.h"
#include "unit/mesh_scenes.h"
#include "vfs/vfs.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
namespace combat = games::combat;
namespace supply = games::supply;

/// The original's block of boxes holding one 100-unit box about the middle for each of the player's
/// models and for enemy species 2's.
constexpr std::uint16_t box_base = 0x100, box_pointers = box_base + 0x888;
std::vector<std::uint8_t> block_of_one_box() {
    std::vector<std::uint8_t> d(0x8B2, 0);
    const auto put = [&](std::uint16_t addr, int v) {
        const std::size_t at = addr - box_base;
        d[at] = static_cast<std::uint8_t>(v);
        d[at + 1] = static_cast<std::uint8_t>(v >> 8);
    };
    const std::uint16_t box = box_base, pointers = box_base + 0x98,
                        species_pointers = box_base + 0x144;
    const int values[6] = {-50, -50, -50, 100, 100, 100};
    for (int i = 0; i < 6; ++i)
        put(static_cast<std::uint16_t>(box + 2 * i), values[i]);
    put(box + 12, -0x8000);
    for (int m = 0; m < 16; ++m)
        put(static_cast<std::uint16_t>(pointers + 2 * m), box);
    for (int m = 0; m < 16; ++m)
        put(static_cast<std::uint16_t>(species_pointers + 2 * m), box);
    put(box_pointers, pointers);
    put(box_pointers + 4 + 2 * 2, species_pointers);
    return d;
}

constexpr const char* one_box_everywhere = R"({
  "player": [[{"from": [-50, -50, -50], "size": [100, 100, 100]}], []],
  "species": [[], [], [[{"from": [-50, -50, -50], "size": [100, 100, 100]}]]]
})";

bool same(const std::vector<combat::hit_box>& a, const std::vector<combat::hit_box>& b) {
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (a[i].x != b[i].x || a[i].y != b[i].y || a[i].z != b[i].z || a[i].dx != b[i].dx ||
            a[i].dy != b[i].dy || a[i].dz != b[i].dz)
            return false;
    return true;
}

} // namespace

TEST(hit_boxes_lists, give_what_the_originals_block_gives_for_the_same_boxes) {
    const auto lists = supply::read_hit_boxes_json(one_box_everywhere, "content/hit_boxes.json");
    ASSERT_TRUE(lists) << lists.error().message;
    const combat::hit_boxes listed(*lists);
    const combat::hit_boxes block(block_of_one_box(), box_base, box_pointers);
    // The player's file (0) and enemy species 2's (file 1): the same for a model they both have.
    EXPECT_TRUE(same(listed.boxes_for(0x0000, 0), block.boxes_for(0x0000, 0)));
    EXPECT_TRUE(same(listed.boxes_for(0x0100, 2), block.boxes_for(0x0100, 2)));
    ASSERT_EQ(listed.boxes_for(0x0100, 2).size(), 1u);
    EXPECT_EQ(listed.boxes_for(0x0100, 2)[0].dx, 100);
    // What the lists do not reach has no boxes: a model with an empty list, one past the list,
    // and a species past the species given or none of the file's.
    EXPECT_TRUE(listed.boxes_for(0x0001, 0).empty());
    EXPECT_TRUE(listed.boxes_for(0x0005, 0).empty());
    EXPECT_TRUE(listed.boxes_for(0x0100, 0).empty());
    EXPECT_TRUE(listed.boxes_for(0x0100, 3).empty());
    EXPECT_TRUE(listed.boxes_for(0x0100, -1).empty());
}

TEST(hit_boxes_lists, the_reader_refuses_what_is_not_the_form_and_names_the_place) {
    const auto fails = [](const std::string& text, const std::string& expect) {
        const auto read = supply::read_hit_boxes_json(text, "content/hit_boxes.json");
        ASSERT_FALSE(read) << text;
        EXPECT_NE(read.error().message.find("content/hit_boxes.json: "), std::string::npos);
        EXPECT_NE(read.error().message.find(expect), std::string::npos) << read.error().message;
    };
    fails("{", "is not JSON");
    fails("[]", "must be an object");
    fails(R"({"enemies": []})", "'enemies' is not a key");
    fails(R"({"player": {}})", "'player' must be a list of models");
    fails(R"({"player": [{}]})", "'player' model 0 must be a list of boxes");
    fails(R"({"player": [[3]]})", "'player' model 0 box 0 must be an object");
    fails(R"({"player": [[{"from": [0, 0, 0]}]]})", "'from' and 'size' are needed");
    fails(R"({"player": [[{"from": [0, 0], "size": [1, 1, 1]}]]})",
          "'from' must be a list of three");
    fails(R"({"player": [[{"from": [0, 0, 0], "size": [1, -1, 1]}]]})",
          "'size' must be whole numbers from 0 to 32767");
    fails(R"({"player": [[{"from": [0, 0, 40000], "size": [1, 1, 1]}]]})", "'from' must be whole");
    fails(R"({"player": [[{"from": [0, 0, 0.5], "size": [1, 1, 1]}]]})", "'from' must be whole");
    fails(R"({"player": [[{"from": [0, 0, 0], "size": [1, 1, 1], "name": "x"}]]})",
          "'name' is not a key of a box");
    fails(R"({"species": {}})", "'species' must be a list");
    fails(R"({"species": [3]})", "'species' 0 must be a list of models");
}

TEST(hit_boxes_lists, the_reader_bounds_the_counts) {
    const std::string box = R"({"from": [0, 0, 0], "size": [1, 1, 1]})";
    std::string many = "[";
    for (int i = 0; i < 65; ++i)
        many += (i ? "," : "") + box;
    many += "]";
    auto read = supply::read_hit_boxes_json(R"({"player": [)" + many + "]}", "w");
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find("has more than 64 boxes"), std::string::npos);
    std::string models = "[";
    for (int i = 0; i < 129; ++i)
        models += i ? ",[]" : "[]";
    models += "]";
    read = supply::read_hit_boxes_json(R"({"player": )" + models + "}", "w");
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find("has more than 128 models"), std::string::npos);
    std::string species = "[";
    for (int i = 0; i < 65; ++i)
        species += i ? ",[]" : "[]";
    species += "]";
    read = supply::read_hit_boxes_json(R"({"species": )" + species + "}", "w");
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find("has more than 64 species"), std::string::npos);
}

TEST(hit_boxes_lists, a_pack_gives_them_in_its_content_folder) {
    vfs::vfs files;
    auto source = std::make_unique<vfs::memory_source>();
    source->add("clusters/1.json", R"({"systems": [{"name": "A", "position": [0, 0, 0]}]})");
    {
        auto none = games::pack::read_pack_content(files);
        ASSERT_TRUE(none);
        EXPECT_FALSE((*none)->ships().hit_boxes);
    }
    source->add("content/hit_boxes.json", std::string_view(one_box_everywhere));
    files.mount("pack", std::move(source));
    auto content = games::pack::read_pack_content(files);
    ASSERT_TRUE(content) << content.error().message;
    const auto& boxes = (*content)->ships().hit_boxes;
    ASSERT_TRUE(boxes);
    ASSERT_TRUE(boxes->listed);
    EXPECT_EQ(boxes->listed->player.size(), 2u);
    EXPECT_EQ(boxes->listed->species.size(), 3u);
}

TEST(hit_boxes_lists, a_bad_file_stops_the_pack_naming_it) {
    vfs::vfs files;
    auto source = std::make_unique<vfs::memory_source>();
    source->add("clusters/1.json", R"({"systems": [{"name": "A", "position": [0, 0, 0]}]})");
    source->add("content/hit_boxes.json", std::string_view(R"({"player": 3})"));
    files.mount("pack", std::move(source));
    const auto content = games::pack::read_pack_content(files);
    ASSERT_FALSE(content);
    EXPECT_NE(content.error().message.find("content/hit_boxes.json: 'player' must be a list"),
              std::string::npos)
        << content.error().message;
}

// ---------------------------------------------------------------------------------- meshes

namespace {

/// A binary glTF file of one triangle (points 0,0,0 / 1,0,0 / 0,1,0) with a base colour.
std::vector<std::uint8_t> triangle_file() {
    std::vector<std::uint8_t> bin;
    const auto put = [&bin](const auto& value) {
        const auto* p = reinterpret_cast<const std::uint8_t*>(&value);
        bin.insert(bin.end(), p, p + sizeof(value));
    };
    for (const float v : {0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f, 0.f})
        put(v);
    for (const std::uint16_t i :
         {std::uint16_t{0}, std::uint16_t{1}, std::uint16_t{2}, std::uint16_t{0}})
        put(i);
    std::string json =
        R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],)"
        R"("meshes":[{"name":"hull","primitives":[{"attributes":{"POSITION":0},"indices":1,"material":0}]}],)"
        R"("materials":[{"pbrMetallicRoughness":{"baseColorFactor":[1,0,0,1]}}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},)"
        R"({"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],)"
        R"("bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":8}],)"
        R"("buffers":[{"byteLength":44}]})";
    while (json.size() % 4)
        json += ' ';
    std::vector<std::uint8_t> file;
    const auto word = [&file](std::uint32_t v) {
        for (int i = 0; i < 4; ++i)
            file.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
    };
    word(0x46546C67);
    word(2);
    word(static_cast<std::uint32_t>(12 + 8 + json.size() + 8 + bin.size()));
    word(static_cast<std::uint32_t>(json.size()));
    word(0x4E4F534A);
    file.insert(file.end(), json.begin(), json.end());
    word(static_cast<std::uint32_t>(bin.size()));
    word(0x004E4942);
    file.insert(file.end(), bin.begin(), bin.end());
    return file;
}

constexpr const char* two_meshes = R"({"meshes": [
  {"name": "hammer", "file": "hammer.glb", "scale": 40, "radius": 50},
  {"name": "spark", "file": "spark.glb", "radius": 12}]})";

/// A pack with a cluster, the two lists' files and what else is given.
std::unique_ptr<vfs::memory_source>
pack_source(std::vector<std::pair<std::string, std::string>> more = {}) {
    auto source = std::make_unique<vfs::memory_source>();
    source->add("clusters/1.json", R"({"systems": [{"name": "A", "position": [0, 0, 0]}]})");
    for (const auto& [path, text] : more)
        source->add(path, std::string_view(text));
    return source;
}

} // namespace

TEST(mesh_list, reads_the_meshes_in_order_with_their_scales_and_radii) {
    const auto list = supply::read_mesh_list_json(two_meshes, "models/ships.json");
    ASSERT_TRUE(list) << list.error().message;
    ASSERT_EQ(list->entries.size(), 2u);
    EXPECT_EQ(list->entries[0].name, "hammer");
    EXPECT_EQ(list->entries[0].file, "hammer.glb");
    EXPECT_FLOAT_EQ(list->entries[0].scale, 40.f);
    EXPECT_EQ(list->entries[0].radius, 50);
    EXPECT_FLOAT_EQ(list->entries[1].scale, 1.f); // (left out)
}

TEST(mesh_list, refuses_what_is_not_the_form_and_names_the_place) {
    const auto fails = [](const std::string& text, const std::string& expect) {
        const auto list = supply::read_mesh_list_json(text, "models/ships.json");
        ASSERT_FALSE(list) << text;
        EXPECT_NE(list.error().message.find("models/ships.json: "), std::string::npos);
        EXPECT_NE(list.error().message.find(expect), std::string::npos) << list.error().message;
    };
    const auto one = [](const std::string& body) { return R"({"meshes": [{)" + body + "}]}"; };
    fails("{", "is not JSON");
    fails("[]", "must be {\"meshes\"");
    fails(R"({"meshes": [], "more": 1})", "must be {\"meshes\"");
    fails(one(R"("name": "a", "file": "a.glb", "radius": 5, "colour": 1)"),
          "mesh 0: 'colour' is not a key of a mesh");
    fails(one(R"("file": "a.glb", "radius": 5)"), "'name' must be a text");
    fails(one(R"("name": "a", "radius": 5)"), "'file' must be the plain name of a .glb file");
    fails(one(R"("name": "a", "file": "../a.glb", "radius": 5)"), "'file' must be the plain name");
    fails(one(R"("name": "a", "file": "a.png", "radius": 5)"), "'file' must be the plain name");
    fails(one(R"("name": "a", "file": "a.glb")"),
          "'radius' must be a whole number from 1 to 32767");
    fails(one(R"("name": "a", "file": "a.glb", "radius": 0)"), "'radius' must be");
    fails(one(R"("name": "a", "file": "a.glb", "radius": 40000)"), "'radius' must be");
    fails(one(R"("name": "a", "file": "a.glb", "radius": 5, "scale": 0)"), "'scale' must be");
    fails(one(R"("name": "a", "file": "a.glb", "radius": 5, "scale": 1001)"), "'scale' must be");
    fails(R"({"meshes": [{"name": "a", "file": "a.glb", "radius": 5},
                         {"name": "a", "file": "b.glb", "radius": 5}]})",
          "the name 'a' is used twice");
    fails(one(R"("name": "a", "file": "a.glb", "radius": 5, "ball_night": 8)"), "'ball_night'");
    fails(one(R"("name": "a", "file": "a.glb", "radius": 5, "ball": "a.png", "ball_night": -1)"),
          "'ball_night' cannot be used");
    std::string many = R"({"meshes": [)";
    for (int i = 0; i < 129; ++i)
        many += std::string(i ? "," : "") + R"({"name": "m)" + std::to_string(i) +
                R"(", "file": "a.glb", "radius": 1})";
    fails(many + "]}", "more than 128 meshes");
}

TEST(mesh_list, reads_a_meshs_decal_gap_and_how_the_lamps_glow) {
    // (Left out, both are as a list was before them: nothing raised, the glows as they were.)
    const auto plain = supply::read_mesh_list_json(two_meshes, "models/ships.json");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_EQ(plain->entries[0].decal_gap, 0.0);
    EXPECT_EQ(plain->lamp_glow, supply::mesh_lamp_glow{});
    EXPECT_EQ(plain->lamp_glow.look, (render::glow_look{100, 100, 0}));
    const auto list = supply::read_mesh_list_json(
        R"({"meshes": [{"name": "ark", "file": "ark.glb", "radius": 9, "decal_gap": 0.004}],
            "lamp_glow": {"strength": 60, "reach": 70, "most": 12, "each": "lamp"}})",
        "models/ships.json");
    ASSERT_TRUE(list) << list.error().message;
    EXPECT_DOUBLE_EQ(list->entries[0].decal_gap, 0.004);
    EXPECT_EQ(list->lamp_glow.look, (render::glow_look{60, 70, 12}));
    EXPECT_TRUE(list->lamp_glow.each_lamp);
    const auto triangles =
        supply::read_mesh_list_json(R"({"meshes": [], "lamp_glow": {"each": "triangle"}})", "x");
    ASSERT_TRUE(triangles) << triangles.error().message;
    EXPECT_FALSE(triangles->lamp_glow.each_lamp);

    const auto fails = [](const std::string& text, const std::string& expect) {
        const auto read = supply::read_mesh_list_json(text, "models/ships.json");
        ASSERT_FALSE(read) << text;
        EXPECT_NE(read.error().message.find("models/ships.json: " + expect), std::string::npos)
            << read.error().message;
    };
    const auto gap = [](const std::string& value) {
        return R"({"meshes": [{"name": "a", "file": "a.glb", "radius": 5, "decal_gap": )" + value +
               "}]}";
    };
    fails(gap("-0.001"), "mesh 0: 'decal_gap' must be a number from 0 to 1");
    fails(gap("1.5"), "mesh 0: 'decal_gap' must be a number from 0 to 1");
    fails(gap("\"near\""), "mesh 0: 'decal_gap' must be");
    const auto glow = [](const std::string& body) {
        return R"({"meshes": [], "lamp_glow": {)" + body + "}}";
    };
    fails(R"({"meshes": [], "lamp_glow": 5})", "'lamp_glow' must be an object");
    fails(glow(R"("strength": 101)"), "lamp_glow: 'strength' must be a whole number from 0 to 100");
    fails(glow(R"("strength": -1)"), "lamp_glow: 'strength' must be");
    fails(glow(R"("reach": 9)"), "lamp_glow: 'reach' must be a whole number from 10 to 400");
    fails(glow(R"("reach": 401)"), "lamp_glow: 'reach' must be");
    fails(glow(R"("most": 1001)"), "lamp_glow: 'most' must be a whole number from 0 to 1000");
    fails(glow(R"("most": 1.5)"), "lamp_glow: 'most' must be");
    fails(glow(R"("each": "part")"), "lamp_glow: 'each' must be \"triangle\" or \"lamp\"");
    fails(glow(R"("colour": 3)"), "lamp_glow: 'colour' is not a key of it");
    for (int bound : {0, 100})
        EXPECT_TRUE(
            supply::read_mesh_list_json(glow(R"("strength": )" + std::to_string(bound)), "x"));
    for (int bound : {10, 400})
        EXPECT_TRUE(supply::read_mesh_list_json(glow(R"("reach": )" + std::to_string(bound)), "x"));
    for (int bound : {0, 1000})
        EXPECT_TRUE(supply::read_mesh_list_json(glow(R"("most": )" + std::to_string(bound)), "x"));
}

TEST(mesh_list, reads_whether_the_light_moves_evenly_over_a_mesh) {
    const auto read = [](const std::string& value) {
        return supply::read_mesh_list_json(
            R"({"meshes": [{"name": "a", "file": "a.glb", "radius": 5, "smooth": )" + value + "}]}",
            "x");
    };
    EXPECT_FALSE(supply::read_mesh_list_json(two_meshes, "x")->entries[0].smooth);
    ASSERT_TRUE(read("true"));
    EXPECT_TRUE(read("true")->entries[0].smooth);
    const auto bad = read("1");
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("mesh 0: 'smooth' must be true or false"), std::string::npos)
        << bad.error().message;
}

TEST(mesh_list, reads_whether_a_mesh_is_closed) {
    const auto plain = supply::read_mesh_list_json(two_meshes, "models/ships.json");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_FALSE(plain->entries[0].closed);
    const auto closed = supply::read_mesh_list_json(
        R"({"meshes": [{"name": "a", "file": "a.glb", "radius": 5, "closed": true}]})", "x");
    ASSERT_TRUE(closed) << closed.error().message;
    EXPECT_TRUE(closed->entries[0].closed);
    const auto bad = supply::read_mesh_list_json(
        R"({"meshes": [{"name": "a", "file": "a.glb", "radius": 5, "closed": 1}]})", "x");
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("mesh 0: 'closed' must be true or false"), std::string::npos)
        << bad.error().message;
}

TEST(mesh_list, reads_the_picture_a_ball_is_painted_from) {
    const auto list = [](const std::string& ball) {
        return supply::read_mesh_list_json(
            R"({"meshes": [{"name": "a", "file": "a.glb", "radius": 5, "ball": )" + ball + "}]}",
            "x");
    };
    const auto read = list(R"("world.png")");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->entries[0].ball, "world.png");
    for (const auto* wrong : {"1", R"("world.jpg")", R"("../world.png")"}) {
        const auto refused = list(wrong);
        ASSERT_FALSE(refused) << wrong;
        EXPECT_NE(refused.error().message.find("mesh 0: 'ball' must be the plain name"),
                  std::string::npos)
            << refused.error().message;
    }
}

TEST(mesh_list, reads_the_coarser_forms_of_a_mesh_and_their_order) {
    const auto list = [](const std::string& levels) {
        return supply::read_mesh_list_json(
            R"({"meshes": [{"name": "a", "file": "a.glb", "radius": 5, "levels": )" + levels +
                "}]}",
            "x");
    };
    const auto read =
        list(R"([{"file": "a_mid.glb", "under": 120}, {"file": "a_far.glb", "under": 40}])");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->entries[0].levels,
              (std::vector<supply::mesh_level_entry>{{"a_mid.glb", 120}, {"a_far.glb", 40}}));
    for (const auto* wrong :
         {"1", R"([{"file": "b.glb"}])", R"([{"file": "b.png", "under": 4}])",
          R"([{"file": "b.glb", "under": 0}])",
          R"([{"file": "b.glb", "under": 40}, {"file": "c.glb", "under": 40}])"}) {
        const auto refused = list(wrong);
        ASSERT_FALSE(refused) << wrong;
        EXPECT_NE(refused.error().message.find("mesh 0: 'levels' must be a list"),
                  std::string::npos)
            << refused.error().message;
    }
}

TEST(mesh_list, the_schema_names_the_keys_and_bounds_the_reader_takes) {
    std::ifstream file(std::string(STARSPEED_SOURCE_DIR) +
                       "/docs/modding/schemas/meshes.schema.json");
    const auto schema = nlohmann::json::parse(file);
    const auto& mesh = schema.at("properties").at("meshes").at("items").at("properties");
    EXPECT_EQ(mesh.at("decal_gap").at("minimum"), 0);
    EXPECT_EQ(mesh.at("decal_gap").at("maximum"), 1);
    const auto& glow = schema.at("$defs").at("lamp_glow");
    EXPECT_EQ(glow.at("additionalProperties"), false);
    EXPECT_EQ(glow.at("properties").size(), 4u);
    EXPECT_EQ(glow.at("properties").at("strength").at("minimum"), 0);
    EXPECT_EQ(glow.at("properties").at("strength").at("maximum"), 100);
    EXPECT_EQ(glow.at("properties").at("reach").at("minimum"), 10);
    EXPECT_EQ(glow.at("properties").at("reach").at("maximum"), 400);
    EXPECT_EQ(glow.at("properties").at("most").at("minimum"), 0);
    EXPECT_EQ(glow.at("properties").at("most").at("maximum"), 1000);
    EXPECT_EQ(glow.at("properties").at("each").at("enum"), (nlohmann::json{"triangle", "lamp"}));
}

TEST(mesh_list, a_packs_set_is_a_stand_in_catalogue_and_its_decoded_meshes) {
    vfs::vfs files;
    auto source = pack_source({{"models/ships.json", two_meshes}});
    const auto glb = triangle_file();
    source->add("models/hammer.glb", glb);
    source->add("models/spark.glb", glb);
    files.mount("pack", std::move(source));
    const auto content = games::pack::read_pack_content(files);
    ASSERT_TRUE(content) << content.error().message;
    const auto& c = **content;
    EXPECT_TRUE(c.has_models("ships"));
    EXPECT_FALSE(c.has_models("title"));
    EXPECT_EQ(c.model_set("title"), nullptr);
    // The stand-in: an object for each mesh with the mesh's radius, found by the set's name.
    const auto catalog = c.model_set("ships");
    ASSERT_TRUE(catalog);
    EXPECT_EQ(catalog->name, "ships");
    ASSERT_EQ(catalog->objects.size(), 2u);
    ASSERT_EQ(catalog->objects[0].detail.size(), 1u);
    EXPECT_EQ(catalog->objects[0].detail[0].body.radius, 50);
    EXPECT_EQ(catalog->objects[1].detail[0].body.radius, 12);
    // The meshes, decoded.
    const auto set = c.meshes("ships");
    ASSERT_TRUE(set) << set.error().message;
    ASSERT_TRUE(*set);
    ASSERT_EQ((*set)->models.size(), 2u);
    EXPECT_EQ((*set)->models[0].name, "hammer");
    EXPECT_FLOAT_EQ((*set)->models[0].scale, 40.f);
    ASSERT_EQ((*set)->models[1].model.meshes.size(), 1u);
    EXPECT_EQ((*set)->models[1].model.meshes[0].indices.size(), 3u);
    // A set the pack has not gives none, without an error.
    const auto none = c.meshes("title");
    ASSERT_TRUE(none);
    EXPECT_FALSE(*none);
}

TEST(mesh_list, a_missing_or_bad_model_file_is_an_error_naming_it) {
    {
        vfs::vfs files;
        auto source = pack_source({{"models/ships.json", two_meshes}});
        source->add("models/hammer.glb", triangle_file());
        files.mount("pack", std::move(source));
        const auto content = games::pack::read_pack_content(files);
        ASSERT_TRUE(content);
        const auto set = (*content)->meshes("ships"); // (spark.glb is not there)
        ASSERT_FALSE(set);
        EXPECT_NE(set.error().message.find("models/spark.glb"), std::string::npos)
            << set.error().message;
    }
    {
        vfs::vfs files;
        auto source = pack_source({{"models/ships.json", two_meshes}, {"models/hammer.glb", "no"}});
        source->add("models/spark.glb", triangle_file());
        files.mount("pack", std::move(source));
        const auto content = games::pack::read_pack_content(files);
        ASSERT_TRUE(content);
        const auto set = (*content)->meshes("ships");
        ASSERT_FALSE(set);
        EXPECT_NE(set.error().message.find("models/hammer.glb: "), std::string::npos)
            << set.error().message;
    }
    {
        // A bad list of the first sets stops the pack as it loads.
        vfs::vfs files;
        files.mount("pack", pack_source({{"models/title.json", R"({"meshes": 3})"}}));
        const auto content = games::pack::read_pack_content(files);
        ASSERT_FALSE(content);
        EXPECT_NE(content.error().message.find("models/title.json: must be"), std::string::npos)
            << content.error().message;
    }
}

TEST(mesh_list, the_painter_draws_the_mesh_the_stand_in_names_and_nothing_where_there_is_none) {
    vfs::vfs files;
    auto source = pack_source({{"models/ships.json", two_meshes}});
    source->add("models/hammer.glb", triangle_file());
    source->add("models/spark.glb", triangle_file());
    files.mount("pack", std::move(source));
    const auto content = games::pack::read_pack_content(files);
    ASSERT_TRUE(content);
    const auto catalog = (*content)->model_set("ships");
    const auto set = (*content)->meshes("ships");
    ASSERT_TRUE(catalog && set && *set);
    // The presentation's lookup: the mesh of the set whose name and number the object gives.
    std::vector<games::present::mesh_model> made;
    for (const auto& entry : (*set)->models)
        made.push_back(games::present::make_mesh_model(entry.model, entry.scale));
    const games::present::mesh_source find = [&](const games::present::model_ref& ref) {
        return ref.catalog == "ships" && ref.object >= 0 &&
                       static_cast<std::size_t>(ref.object) < made.size()
                   ? &made[static_cast<std::size_t>(ref.object)]
                   : nullptr;
    };
    const auto view = test::straight_view(64, 40);
    const auto drawn_pixels = [&](std::size_t object) {
        test::rgba_canvas canvas(64, 40, 1);
        auto painter = games::present::make_software_painter(find);
        auto model = games::present::object_of(*catalog, object);
        model.x = 0, model.y = 0, model.z = -300;
        model.orientation = test::identity_q15();
        painter->begin(view, canvas.target());
        painter->draw(model);
        painter->end();
        int drawn = 0;
        for (int y = 0; y < canvas.height; ++y)
            for (int x = 0; x < canvas.width; ++x)
                drawn += canvas.drawn(x, y);
        return drawn;
    };
    EXPECT_GT(drawn_pixels(0), 0);
    EXPECT_GT(drawn_pixels(0),
              drawn_pixels(1) - 1); // (the same mesh at another scale: 40 against 1)
    // A mesh the lookup does not have is left out, and the stand-in itself draws nothing.
    made.clear();
    EXPECT_EQ(drawn_pixels(0), 0);
}

TEST(ship_tables, a_pack_has_the_angle_arithmetic_worked_out_in_code) {
    vfs::vfs files;
    files.mount("pack", pack_source());
    const auto content = games::pack::read_pack_content(files);
    ASSERT_TRUE(content);
    const auto& ships = (*content)->ships();
    ASSERT_TRUE(ships.angles);
    ASSERT_TRUE(ships.angles->trig);
    ASSERT_TRUE(ships.flight_math);
    EXPECT_EQ(ships.angles->trig->sin(0x4000), 32767);
    EXPECT_LT(std::abs(ships.angles->trig->sin(0)), 64); // (the original's own table is not exact)
    EXPECT_EQ(ships.flight_math->sin(0x4000), ships.angles->trig->sin(0x4000));
}

// ------------------------------------------------------------------------------- ship stats

TEST(ship_stats_file, a_pack_gives_the_book_of_its_species_ships_and_a_bad_one_stops_it) {
    constexpr const char* book =
        R"({"kite": {"fighter": {"hull": 120, "top_speed": 30, "radius": 9, "starts_at_top_speed": true}}})";
    vfs::vfs files;
    files.mount("pack", pack_source({{"content/ship_stats.json", book}}));
    const auto content = games::pack::read_pack_content(files);
    ASSERT_TRUE(content) << content.error().message;
    const auto& text = (*content)->ships().ship_stats;
    ASSERT_FALSE(text.empty());
    const auto read = games::combat::stats_book::from_text(text);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->at("kite", "fighter").hull, 120);
    EXPECT_TRUE(read->at("kite", "fighter").starts_at_top_speed);
    // No file: no book.
    vfs::vfs none;
    none.mount("pack", pack_source());
    const auto empty = games::pack::read_pack_content(none);
    ASSERT_TRUE(empty);
    EXPECT_TRUE((*empty)->ships().ship_stats.empty());
    // A field the book does not know stops the pack, naming the file.
    vfs::vfs bad;
    bad.mount("pack", pack_source({{"content/ship_stats.json",
                                    R"({"kite": {"fighter": {"colour": 1}}})"}}));
    const auto refused = games::pack::read_pack_content(bad);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("content/ship_stats.json: "), std::string::npos)
        << refused.error().message;
}

// ---------------------------------------------------------------------------- starting goods

namespace {

/// A game's own list of three items: a fitted weld, a tank and a carried ice.
std::shared_ptr<const games::trade::item_table> small_items() {
    using games::trade::item_kind;
    auto table =
        games::trade::item_table::make({{"weld", "parts", "Weld", item_kind::fitted, false},
                                        {"fuel", "parts", "Fuel", item_kind::tank, false},
                                        {"ice", "goods", "Ice", item_kind::carried, false}});
    return std::make_shared<const games::trade::item_table>(std::move(*table));
}

} // namespace

TEST(starting_goods, are_counts_by_the_ids_of_the_games_items) {
    const auto goods =
        supply::read_starting_goods_json(R"({"weld": 2, "ice": 5})", "g.json", small_items());
    ASSERT_TRUE(goods) << goods.error().message;
    EXPECT_EQ(goods->count(0), 2);
    EXPECT_EQ(goods->count(2), 5);
    EXPECT_EQ(goods->items().size(), 3u);
    // (An item left out is none.)
    const auto some = supply::read_starting_goods_json(R"({"ice": 1})", "g.json", small_items());
    ASSERT_TRUE(some);
    EXPECT_EQ(some->count(0), 0);
}

TEST(starting_goods, refuse_what_is_not_the_form_and_name_the_place) {
    const auto fails = [](const std::string& text, const std::string& expect) {
        const auto goods =
            supply::read_starting_goods_json(text, "content/starting_goods.json", small_items());
        ASSERT_FALSE(goods) << text;
        EXPECT_NE(goods.error().message.find("content/starting_goods.json: "), std::string::npos);
        EXPECT_NE(goods.error().message.find(expect), std::string::npos) << goods.error().message;
    };
    fails("{", "is not JSON");
    fails("[]", "must be an object of item ids and counts");
    fails(R"({"gold": 1})", "'gold' is not an item of the game's list");
    fails(R"({"fuel": 1})", "'fuel' is the tank's contents");
    fails(R"({"weld": -1})", "'weld' must be a whole number from 0 to 100000");
    fails(R"({"weld": 100001})", "'weld' must be a whole number from 0 to 100000");
    fails(R"({"weld": 1.5})", "'weld' must be a whole number");
    fails(R"({"weld": "2"})", "'weld' must be a whole number");
}

TEST(starting_goods, a_pack_gives_them_when_its_list_of_items_is_known) {
    vfs::vfs files;
    files.mount("pack", pack_source({{"content/starting_goods.json", R"({"weld": 3})"}}));
    const auto content = games::pack::read_pack_content(files, small_items());
    ASSERT_TRUE(content) << content.error().message;
    const auto& goods = (*content)->trading().starting_goods;
    EXPECT_EQ(goods.count(0), 3);
    EXPECT_EQ(goods.items(), *small_items());
    // Given only a count of items that is not the original games', the list is not known.
    const auto unknown = games::pack::read_pack_content(files, std::size_t{3});
    ASSERT_FALSE(unknown);
    EXPECT_NE(unknown.error().message.find("the game's list of items is not known here"),
              std::string::npos);
    // The original games' count has the original games' list: ids `component_0`...
    vfs::vfs originals;
    originals.mount("pack",
                    pack_source({{"content/starting_goods.json", R"({"component_2": 4})"}}));
    const auto of_originals = games::pack::read_pack_content(originals);
    ASSERT_TRUE(of_originals) << of_originals.error().message;
    EXPECT_EQ((*of_originals)->trading().starting_goods.count(2), 4);
    // No file, no goods of its own: the holdings are the original games' empty ones.
    vfs::vfs none;
    none.mount("pack", pack_source());
    const auto empty = games::pack::read_pack_content(none, small_items());
    ASSERT_TRUE(empty);
    EXPECT_EQ((*empty)->trading().starting_goods.count(0), 0);
}

// ------------------------------------------------------------------------ the cockpit's content

namespace {

/// A cockpit's content with every key given.
std::string full_cockpit() {
    nlohmann::json j;
    j["picture"] = "cockpit";
    j["bracket_picture"] = "bracket";
    j["stars"] = {
        {"colours", {1, 2, 3, 4, 5}}, {"speeds", std::vector<int>(25, 7)}, {"vga_ramp", true}};
    j["radar"] = {{"range", {100, 200, 300}},
                  {"box_width", {0, 0, 0, 0, 1, 1, 2}},
                  {"box_height", {0, 0, 0, 0, 0, 1, 2}}};
    nlohmann::json colour = {63, 32, 0};
    j["blink"] = {{"pulse", nlohmann::json::array({colour, colour, colour, colour})},
                  {"amber", nlohmann::json(std::vector<nlohmann::json>(16, colour))},
                  {"blue", nlohmann::json(std::vector<nlohmann::json>(16, colour))}};
    j["lights"] = {{{"x", 10}, {"y", 20}, {"width", 3}, {"height", 2}},
                   {{"x", 14}, {"y", 20}, {"width", 3}, {"height", 2}}};
    j["gauge_bars"] = {30, 20, 10};
    j["system_names"] = {"Lance", "Hull"};
    j["glow_shades"] = {163, 164};
    return j.dump();
}

} // namespace

TEST(cockpit_content, reads_the_names_and_every_table) {
    const auto read = supply::read_cockpit_content_json(full_cockpit(), "content/cockpit.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->picture, "cockpit");
    EXPECT_EQ(read->bracket_picture, "bracket");
    ASSERT_TRUE(read->stars);
    EXPECT_EQ(read->stars->colours[4], 5);
    EXPECT_EQ(read->stars->speeds[24], 7);
    EXPECT_TRUE(read->stars->vga_ramp);
    ASSERT_TRUE(read->radar);
    EXPECT_EQ(read->radar->range[2], 300);
    EXPECT_EQ(read->radar->box_width[6], 2);
    ASSERT_TRUE(read->blink);
    EXPECT_EQ(read->blink->pulse[3], (std::array<std::uint8_t, 3>{63, 32, 0}));
    EXPECT_EQ(read->blink->blue[15][1], 32);
    ASSERT_EQ(read->lights.size(), 2u);
    EXPECT_EQ(read->lights[1].x, 14);
    EXPECT_EQ(read->lights[1].h, 2);
    EXPECT_EQ(read->gauge_bars, (std::vector<int>{30, 20, 10}));
    EXPECT_EQ(read->system_names, (std::vector<std::string>{"Lance", "Hull"}));
    EXPECT_EQ(read->glow_shades, (std::vector<int>{163, 164}));
    // Every key may be left out: then the content is empty.
    const auto empty = supply::read_cockpit_content_json("{}", "c.json");
    ASSERT_TRUE(empty);
    EXPECT_TRUE(empty->picture.empty());
    EXPECT_FALSE(empty->stars);
    EXPECT_TRUE(empty->lights.empty());
}

TEST(cockpit_content, refuses_what_is_not_the_form_and_names_the_place) {
    const auto fails = [](const std::string& text, const std::string& expect) {
        const auto read = supply::read_cockpit_content_json(text, "content/cockpit.json");
        ASSERT_FALSE(read) << text;
        EXPECT_NE(read.error().message.find("content/cockpit.json: "), std::string::npos);
        EXPECT_NE(read.error().message.find(expect), std::string::npos) << read.error().message;
    };
    fails("{", "is not JSON");
    fails("[]", "must be an object");
    fails(R"({"colour": 1})", "'colour' is not a key here");
    fails(R"({"picture": "../x"})", "'picture': must be a plain name");
    fails(R"({"picture": 4})", "'picture': must be a plain name");
    fails(R"({"stars": {"colours": [1, 2]}})", "'stars' 'colours': must be a list of 5");
    fails(R"({"stars": {"colours": [1, 2, 3, 4, 300]}})",
          "'stars' 'colours' 4: must be a whole number from 0 to 255");
    fails(R"({"stars": {"vga_ramp": 1}})", "'stars' 'vga_ramp': must be true or false");
    fails(R"({"stars": {"more": 1}})", "'stars': 'more' is not a key here");
    fails(R"({"radar": {"range": [300, 200, 100]}})", "'radar' 'range': must each be further");
    fails(R"({"radar": {"range": [1, 2]}})", "'radar' 'range': must be a list of 3");
    fails(R"({"blink": {"pulse": [[1, 2, 3]]}})", "'blink' 'pulse': must be a list of 4 colours");
    fails(R"({"blink": {"pulse": [[1, 2, 64], [0, 0, 0], [0, 0, 0], [0, 0, 0]]}})",
          "'blink' 'pulse' 0 2: must be a whole number from 0 to 63");
    fails(R"({"lights": [{"x": 1, "y": 1, "width": 1}]})", "'lights' 0: 'height' is needed");
    fails(R"({"lights": [{"x": 1, "y": 1, "width": 0, "height": 1}]})",
          "'lights' 0 'width': must be a whole number from 1 to 4096");
    fails(R"({"lights": 3})", "'lights': must be a list");
    fails(R"({"gauge_bars": [256]})", "'gauge_bars' 0: must be a whole number from 0 to 255");
    fails(R"({"system_names": ["café"]})", "'system_names' 0: must be a text");
    fails(R"({"system_names": [")" + std::string(33, 'a') + R"("]})", "'system_names' 0");
    fails(R"({"glow_shades": [1, 2, 3, 4, 5, 6, 7]})",
          "'glow_shades': must be a list of at most 6");
    std::string many = R"({"lights": [)";
    for (int i = 0; i < 129; ++i)
        many += std::string(i ? "," : "") + R"({"x": 0, "y": 0, "width": 1, "height": 1})";
    fails(many + "]}", "'lights': must be a list of at most 128");
}

TEST(cockpit_content, a_pack_gives_it_and_a_cockpit_needs_it_with_its_models_and_layout) {
    // The cockpit is made where the pack gives its picture's name, the models of `ships` and the
    // layout record.
    const auto content_of = [](std::vector<std::pair<std::string, std::string>> files_given) {
        auto files = std::make_unique<vfs::vfs>();
        auto source = pack_source(std::move(files_given));
        source->add("models/hammer.glb", triangle_file());
        source->add("models/spark.glb", triangle_file());
        files->mount("pack", std::move(source));
        auto content = games::pack::read_pack_content(*files);
        return std::pair{std::move(files), std::move(content)};
    };
    {
        auto [files, content] = content_of({{"models/ships.json", two_meshes},
                                            {"content/cockpit.json", full_cockpit()},
                                            {"layouts/cockpit.json", "{}"}});
        ASSERT_TRUE(content) << content.error().message;
        EXPECT_EQ((*content)->cockpit().picture, "cockpit");
        EXPECT_TRUE(games::pack::content_makes(**content, "cockpit"));
    }
    {
        auto [files, content] = content_of(
            {{"models/ships.json", two_meshes}, {"layouts/cockpit.json", "{}"}}); // (no picture)
        ASSERT_TRUE(content);
        EXPECT_FALSE(games::pack::content_makes(**content, "cockpit"));
    }
    {
        auto [files, content] = content_of({{"content/cockpit.json", R"({"lights": 1})"}});
        ASSERT_FALSE(content);
        EXPECT_NE(content.error().message.find("content/cockpit.json: 'lights'"), std::string::npos)
            << content.error().message;
    }
}

TEST(cockpit_bars, a_pack_refuses_a_bar_that_reads_an_item_the_game_does_not_have) {
    const auto layout = [](const std::string& item) {
        return R"({"bars": [{"area": {"x": 0, "y": 0, "w": 10, "h": 5}, "source": "item",
                             "item": ")" +
               item + R"(", "full": 4, "colour": 1, "back": 2}]})";
    };
    const auto read = [&](const std::string& item) {
        vfs::vfs files;
        files.mount("pack", pack_source({{"layouts/cockpit.json", layout(item)}}));
        return games::pack::read_pack_content(files, small_items());
    };
    EXPECT_TRUE(read("weld")) << "an item of the game's list is read";
    const auto unknown = read("gold");
    ASSERT_FALSE(unknown);
    EXPECT_EQ(unknown.error().message,
              "layouts/cockpit.json: bars[0]: \"gold\" is not an item of the game");
}

TEST(cockpit_crafts, a_pack_refuses_a_place_for_a_kind_of_craft_the_game_does_not_launch) {
    const std::string layout = R"({"crafts": [{"craft": 2}]})";
    const auto read = [&](std::size_t kinds) {
        vfs::vfs files;
        files.mount("pack", pack_source({{"layouts/cockpit.json", layout}}));
        return games::pack::read_pack_content(files, small_items(), nullptr, kinds);
    };
    EXPECT_TRUE(read(3)) << "the third kind of three";
    EXPECT_TRUE(read(0)) << "a game whose kinds are not known has at most the most there are";
    const auto unknown = read(2);
    ASSERT_FALSE(unknown);
    EXPECT_EQ(unknown.error().message,
              "layouts/cockpit.json: crafts[0]: \"craft\" 2 is not one of the game's 2 kinds of "
              "craft");
}

TEST(viewer_list, gives_each_place_its_ships_with_their_words) {
    const auto read = supply::read_viewer_json(
        R"({"pitch": 2400, "ships": [
            [{"model": 1, "name": "Tug", "about": "A tug.", "distance": 600},
             {"model": 0, "name": "Hornet", "about": "A craft."}],
            [], [{"model": 3, "name": "Kite", "about": "A courier."}]]})",
        "content/viewer.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->pitch, 2400);
    ASSERT_EQ(read->species.size(), 3u);
    ASSERT_EQ(read->species[0].size(), 2u);
    EXPECT_EQ(read->species[0][0].model, 1);
    EXPECT_EQ(read->species[0][0].distance, 600);
    EXPECT_EQ(read->species[0][0].name, "Tug");
    EXPECT_EQ(read->species[0][0].about, "A tug.");
    EXPECT_EQ(read->species[0][1].distance, 0) << "left out: the model's own radius";
    EXPECT_TRUE(read->species[1].empty());
    EXPECT_EQ(read->species[2][0].model, 3);
}

TEST(viewer_list, the_hand_is_off_unless_the_list_asks_for_it) {
    const auto plain = supply::read_viewer_json(R"({"ships": []})", "content/viewer.json");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_FALSE(plain->hand);
    const auto on = supply::read_viewer_json(R"({"hand": true})", "content/viewer.json");
    ASSERT_TRUE(on) << on.error().message;
    EXPECT_TRUE(on->hand);
    const auto bad = supply::read_viewer_json(R"({"hand": 1})", "content/viewer.json");
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("'hand' must be true or false"), std::string::npos)
        << bad.error().message;
}

TEST(viewer_list, loop_is_off_unless_the_list_asks_for_it) {
    const auto plain = supply::read_viewer_json(R"({"ships": []})", "content/viewer.json");
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_FALSE(plain->loop);
    const auto looped = supply::read_viewer_json(R"({"loop": true})", "content/viewer.json");
    ASSERT_TRUE(looped) << looped.error().message;
    EXPECT_TRUE(looped->loop);
    const auto off = supply::read_viewer_json(R"({"loop": false})", "content/viewer.json");
    ASSERT_TRUE(off);
    EXPECT_FALSE(off->loop);
    const auto bad = supply::read_viewer_json(R"({"loop": 1})", "content/viewer.json");
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("'loop' must be true or false"), std::string::npos)
        << bad.error().message;
}

TEST(viewer_list, a_bad_list_stops_naming_the_file_and_the_place) {
    const auto ship = [](const std::string& body) { return R"({"ships": [[{)" + body + "}]]}"; };
    const std::string good = R"("model": 1, "name": "A", "about": "B")";
    struct bad_case {
        std::string text, said;
    };
    for (const auto& [text, said] : std::vector<bad_case>{
             {"[]", "must be an object"},
             {R"({"speed": 1})", "'speed' is not a key of the viewer's list"},
             {R"({"pitch": 70000})", "'pitch' must be a whole number from 0 to 65535"},
             {ship(R"("name": "A", "about": "B")"), "ship 0: 'model' is needed"},
             {ship(R"("model": 128, "name": "A", "about": "B")"),
              "'model' must be a whole number from 0 to 127"},
             {ship(good + R"(, "distance": 0)"), "'distance' must be a whole number from 1 to"},
             {ship(R"("model": 1, "about": "B")"), "'name' is needed"},
             {ship(R"("model": 1, "name": "", "about": "B")"),
              "'name' must be 1 to 40 printable letters"},
             {ship(R"("model": 1, "name": "A", "about": "café")"),
              "'about' must be 1 to 200 printable letters"},
             {ship(good + R"(, "size": 1)"), "'size' is not a key of a ship"},
             {R"({"ships": [5]})", "list 0 must be a list of at most 64 ships"}}) {
        const auto read = supply::read_viewer_json(text, "content/viewer.json");
        ASSERT_FALSE(read) << text;
        EXPECT_EQ(read.error().message.rfind("content/viewer.json: ", 0), 0u)
            << read.error().message;
        EXPECT_NE(read.error().message.find(said), std::string::npos) << read.error().message;
    }
    std::string many = R"({"ships": [)";
    for (int i = 0; i < 65; ++i)
        many += std::string(i ? "," : "") + "[]";
    EXPECT_FALSE(supply::read_viewer_json(many + "]}", "content/viewer.json")) << "65 places";
}

TEST(viewer_list, a_pack_that_gives_one_gives_the_viewer_its_ships) {
    vfs::vfs files;
    files.mount(
        "pack",
        pack_source(
            {{"content/viewer.json",
              R"({"pitch": 9, "ships": [[{"model": 0, "name": "Tug", "about": "A tug."}]]})"}}));
    const auto content = games::pack::read_pack_content(files);
    ASSERT_TRUE(content) << content.error().message;
    ASSERT_EQ((*content)->ships().viewer.species.size(), 1u);
    EXPECT_EQ((*content)->ships().viewer.pitch, 9);
    EXPECT_EQ((*content)->ships().viewer.species[0][0].name, "Tug");
}

TEST(stand_ins, show_the_name_at_the_place_the_variable_holds) {
    const auto read = supply::read_stand_ins_json(
        R"({"models": {"ark": {"var": "mod.game.look", "of": ["ark", "ark_mended"]}},
            "terrains": {"bridge": {"var": "mod.game.look", "of": ["bridge", "bridge_lit"]}}})",
        "content/stand_ins.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(read->pictures.empty());
    std::map<std::string, std::int64_t> vars;
    EXPECT_EQ(supply::stand_in_for(read->models, "ark", &vars), "ark") << "never set: 0";
    vars["mod.game.look"] = 1;
    EXPECT_EQ(supply::stand_in_for(read->models, "ark", &vars), "ark_mended");
    EXPECT_EQ(supply::stand_in_for(read->terrains, "bridge", &vars), "bridge_lit");
    EXPECT_EQ(supply::stand_in_for(read->models, "tug", &vars), "tug") << "no stand-ins";
    EXPECT_EQ(supply::stand_in_for(read->models, "ark", nullptr), "ark") << "no game is played";
    for (const std::int64_t past : {-1, 2, 1000000}) {
        vars["mod.game.look"] = past;
        EXPECT_EQ(supply::stand_in_for(read->models, "ark", &vars), "ark") << past;
    }
}

TEST(stand_ins, a_bad_file_stops_naming_the_file_and_the_place) {
    struct bad_case {
        std::string text, said;
    };
    for (const auto& [text, said] : std::vector<bad_case>{
             {"{", "is not JSON"},
             {"[]", "must be an object"},
             {R"({"sounds": {}})", "'sounds' is not one of"},
             {R"({"models": []})", "'models' must be an object of names"},
             {R"({"models": {"ark": ["ark"]}})", "'models' 'ark' must be an object of"},
             {R"({"models": {"ark": {"var": "a"}}})", "must be an object of 'var' and 'of'"},
             {R"({"models": {"ark": {"var": "", "of": ["b"]}}})", "'var' must be the name"},
             {R"({"models": {"ark": {"var": "a", "of": []}}})", "'of' must be a list of 1 to 256"},
             {R"({"models": {"ark": {"var": "a", "of": [1]}}})", "'of' must be a list of names"}}) {
        const auto read = supply::read_stand_ins_json(text, "content/stand_ins.json");
        ASSERT_FALSE(read) << text;
        EXPECT_EQ(read.error().message.rfind("content/stand_ins.json: ", 0), 0u)
            << read.error().message;
        EXPECT_NE(read.error().message.find(said), std::string::npos) << read.error().message;
    }
}

TEST(stand_ins, a_pack_that_gives_some_has_them) {
    vfs::vfs files;
    files.mount(
        "pack",
        pack_source({{"content/stand_ins.json",
                      R"({"pictures": {"systems/a": {"var": "v", "of": ["systems/b"]}}})"}}));
    const auto content = games::pack::read_pack_content(files);
    ASSERT_TRUE(content) << content.error().message;
    ASSERT_TRUE((*content)->stood_in().pictures.contains("systems/a"));
    EXPECT_EQ((*content)->stood_in().pictures.at("systems/a").var, "v");
}
