// Reading the models of a pack.
#include "games/wide/supply/mesh_content.h"
#include "wide/formats/gltf_read.h"

#include <cstring>
#include <gtest/gtest.h>
#include <limits>
#include <string>
#include <vector>

namespace {

using namespace starspeed;

/// A binary glTF file of one triangle (points 0,0,0 / 1,0,0 / 0,1,0), put at `x` along x by its
/// node, with a base colour, and with the index of its third point `third`. `extras` is the
/// material's own extras, as JSON.
std::vector<std::uint8_t>
triangle_file(float x, int third = 2,
              const std::string& extras = R"({"ramp":[7,9],"colours":[[10,20,30],[200,100,0]]})") {
    std::vector<std::uint8_t> bin;
    const auto put = [&bin](const auto& value) {
        const auto* p = reinterpret_cast<const std::uint8_t*>(&value);
        bin.insert(bin.end(), p, p + sizeof(value));
    };
    for (const float v : {0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f, 0.f})
        put(v);
    for (const std::uint16_t i :
         {std::uint16_t{0}, std::uint16_t{1}, static_cast<std::uint16_t>(third), std::uint16_t{0}})
        put(i); // (a fourth, to keep the buffer's end on a multiple of four)
    std::string json =
        R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0,"translation":[)" +
        std::to_string(x) +
        R"(,0,0]}],"meshes":[{"name":"hull","primitives":[{"attributes":{"POSITION":0},"indices":1,"material":0}]}],)"
        R"("materials":[{"name":"paint","pbrMetallicRoughness":{"baseColorFactor":[0.5,0.25,1,1]},"emissiveFactor":[0.5,0.25,0],"extras":)" +
        extras +
        R"(}],)"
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
    word(0x46546C67); // "glTF"
    word(2);
    word(static_cast<std::uint32_t>(12 + 8 + json.size() + 8 + bin.size()));
    word(static_cast<std::uint32_t>(json.size()));
    word(0x4E4F534A); // JSON
    file.insert(file.end(), json.begin(), json.end());
    word(static_cast<std::uint32_t>(bin.size()));
    word(0x004E4942); // BIN
    file.insert(file.end(), bin.begin(), bin.end());
    return file;
}

} // namespace

TEST(gltf_read, reads_a_triangle_in_the_place_its_node_puts_it_with_its_colour) {
    const auto model = formats::decode_gltf(triangle_file(5.f));
    ASSERT_TRUE(model) << model.error().message;
    ASSERT_EQ(model->meshes.size(), 1u);
    const auto& mesh = model->meshes[0];
    EXPECT_EQ(mesh.name, "hull");
    EXPECT_EQ(mesh.material, "paint");
    ASSERT_EQ(mesh.positions.size(), 3u);
    EXPECT_FLOAT_EQ(mesh.positions[0][0], 5.f);
    EXPECT_FLOAT_EQ(mesh.positions[1][0], 6.f);
    EXPECT_FLOAT_EQ(mesh.positions[2][1], 1.f);
    EXPECT_EQ(mesh.indices, (std::vector<std::uint32_t>{0, 1, 2}));
    EXPECT_FLOAT_EQ(mesh.colour[1], 0.25f);
    EXPECT_EQ(mesh.texture, -1);
    EXPECT_TRUE(mesh.normals.empty());
    // (An emissive material is read: the part gives light of its own.)
    EXPECT_FLOAT_EQ(mesh.emissive[0], 0.5f);
    EXPECT_FLOAT_EQ(mesh.emissive[1], 0.25f);
    EXPECT_FLOAT_EQ(mesh.emissive[2], 0.f);
}

TEST(gltf_read, reads_a_materials_colour_run) {
    using run = std::vector<std::array<std::uint8_t, 3>>;
    const auto model = formats::decode_gltf(triangle_file(0.f));
    ASSERT_TRUE(model) << model.error().message;
    EXPECT_EQ(model->meshes[0].run, (run{{10, 20, 30}, {200, 100, 0}}));
    // One to eight rows of three numbers from 0 to 255; anything else is no run, and the model
    // is read all the same.
    const auto read = [](const std::string& extras) {
        const auto m = formats::decode_gltf(triangle_file(0.f, 2, extras));
        EXPECT_TRUE(m) << extras;
        return m ? m->meshes[0].run : run{{9, 9, 9}};
    };
    EXPECT_EQ(read(R"({"colours": [ [ 1 , 2 , 3 ] ]})"), (run{{1, 2, 3}}));
    EXPECT_EQ(
        read(R"({"colours":[[1,1,1],[2,2,2],[3,3,3],[4,4,4],[5,5,5],[6,6,6],[7,7,7],[8,8,8]]})")
            .size(),
        8u);
    for (
        const char* const bad :
        {R"({})", R"({"colours":[]})", R"({"colours":[[1,2]]})", R"({"colours":[[1,2,3,4]]})",
         R"({"colours":[[1,2,256]]})", R"({"colours":[[1,2,-3]]})", R"({"colours":[[1,2,3.5]]})",
         R"({"colours":"red"})", R"({"colours":[[1,2,3],]})",
         R"({"colours":[[1,1,1],[2,2,2],[3,3,3],[4,4,4],[5,5,5],[6,6,6],[7,7,7],[8,8,8],[9,9,9]]})"})
        EXPECT_TRUE(read(bad).empty()) << bad;
}

TEST(gltf_read, refuses_an_index_beyond_the_points_a_cut_file_and_what_is_no_gltf) {
    EXPECT_FALSE(formats::decode_gltf(triangle_file(0.f, 3)));
    auto cut = triangle_file(0.f);
    cut.resize(cut.size() - 20);
    EXPECT_FALSE(formats::decode_gltf(cut));
    EXPECT_FALSE(formats::decode_gltf(std::vector<std::uint8_t>{}));
    EXPECT_FALSE(formats::decode_gltf(
        std::vector<std::uint8_t>{'h', 'i', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}));
}

TEST(gltf_read, refuses_a_point_that_is_no_finite_number) {
    for (const float bad :
         {std::numeric_limits<float>::quiet_NaN(), -std::numeric_limits<float>::infinity()}) {
        auto file = triangle_file(0);
        // (The second point's height: the points are the first of the 44 bytes at the end.)
        std::memcpy(file.data() + file.size() - 44 + 16, &bad, sizeof bad);
        const auto read = formats::decode_gltf(file);
        ASSERT_FALSE(read);
        EXPECT_NE(read.error().message.find("infinite or not a number"), std::string::npos)
            << read.error().message;
    }
}

TEST(gltf_read, a_point_too_far_out_once_scaled_is_refused) {
    namespace supply = games::supply;
    EXPECT_TRUE(supply::read_mesh_file(triangle_file(3), 1000));
    EXPECT_TRUE(formats::decode_gltf(triangle_file(2e38f)));
    const auto read = supply::read_mesh_file(triangle_file(2e38f), 2);
    ASSERT_FALSE(read);
    EXPECT_NE(read.error().message.find("too far from the model's middle"), std::string::npos);
}

TEST(gltf_read, refuses_a_file_that_names_another_file) {
    const std::string json =
        R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":4,"uri":"other.bin"}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":4}],"accessors":[{"bufferView":0,"componentType":5123,"count":2,"type":"SCALAR"}]})";
    const auto result = formats::decode_gltf(std::vector<std::uint8_t>(json.begin(), json.end()));
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().message.find("another file"), std::string::npos);
}

TEST(gltf_read, refuses_an_accessor_with_nothing_behind_it_or_too_many_points) {
    // A position accessor with no buffer view reads as zeros: a file must not make the game fill in
    // billions.
    const std::string json =
        R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],)"
        R"("accessors":[{"componentType":5126,"count":4000000000,"type":"VEC3"}]})";
    EXPECT_FALSE(formats::decode_gltf(std::vector<std::uint8_t>(json.begin(), json.end())));
}
