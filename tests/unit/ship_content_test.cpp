// What a pack gives of the tables a fight is made from: the boxes shots are tested against, as
// lists.
#include "games/common/combat/combat.h"
#include "games/common/pack/pack_content.h"
#include "games/common/supply/hit_boxes_json.h"
#include "vfs/vfs.h"

#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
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
