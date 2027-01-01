// The pictures a glTF model is painted with: a PNG or a JPEG in the file, and the words about each
// that cannot be used.
#include "games/wide/present/mesh_painter.h"
#include "unit/mesh_scenes.h"
#include "unit/moving_models.h"
#include "wide/formats/gltf_read.h"
#include "wide/formats/picture_read.h"

#include <cmath>
#include <gtest/gtest.h>
#include <string>

using namespace starspeed;
using namespace starspeed::games;

namespace {

/// A JPEG file of 16 by 8 pixels, its left half red (200, 40, 20) and its right blue (20, 60, 220).
const std::string red_and_blue =
    "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAYEBQYFBAYGBQYHBwYIChAKCgkJChQODwwQFxQYGBcUFhYaHSUfGhsjHB"
    "YWICwgIyYnKSopGR8tMC0oMCUoKSj/2wBDAQcHBwoIChMKChMoGhYaKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgoKCgo"
    "KCgoKCgoKCgoKCgoKCgoKCgoKCgoKCj/wAARCAAIABADASIAAhEBAxEB/8QAFgABAQEAAAAAAAAAAAAAAAAAAAUG/8"
    "QAFBABAAAAAAAAAAAAAAAAAAAAAP/EABQBAQAAAAAAAAAAAAAAAAAAAAX/xAAZEQACAwEAAAAAAAAAAAAAAAAARAaC"
    "wgf/2gAMAwEAAhEDEQA/AMOiAd5+xTQ5PF7ZP//Z";

/// A triangle painted with the picture `image` says.
formats::gltf_model painted(const nlohmann::json& image) {
    test::glb_maker maker;
    const int at = maker.floats({0, 0, 0, 1, 0, 0, 0, 1, 0}, 3);
    maker.json["meshes"] = {
        {{"primitives", {{{"attributes", {{"POSITION", at}}}, {"material", 0}}}}}};
    maker.json["nodes"] = {{{"mesh", 0}}};
    maker.json["materials"] = nlohmann::json::parse(
        R"([{"name":"skin","pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}])");
    maker.json["textures"] = {{{"source", 0}}};
    maker.json["images"] = nlohmann::json::array({image});
    const auto read = formats::decode_gltf(maker.file());
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return read ? *read : formats::gltf_model{};
}

} // namespace

TEST(model_pictures, a_jpeg_in_a_model_paints_it) {
    const auto read = painted({{"uri", "data:image/jpeg;base64," + red_and_blue}});
    std::vector<std::string> refused;
    const auto model = present::make_mesh_model(read, 1, &refused);
    EXPECT_TRUE(refused.empty()) << refused.front();
    ASSERT_EQ(model.textures.size(), 1u);
    EXPECT_EQ(model.parts[0].texture, 0);
    const auto& picture = model.textures[0];
    ASSERT_EQ(picture.width, 16);
    ASSERT_EQ(picture.height, 8);
    const auto near = [&](std::size_t x, std::array<int, 3> colour) {
        for (std::size_t k = 0; k < 3; ++k)
            EXPECT_LE(std::abs(picture.pixels[x * 4 + k] - colour[k]), 12) << x << " " << k;
        EXPECT_EQ(picture.pixels[x * 4 + 3], 255);
    };
    near(1, {200, 40, 20});
    near(14, {20, 60, 220});
}

TEST(model_pictures, a_damaged_jpeg_is_refused_and_does_no_harm) {
    const auto read = painted({{"uri", "data:image/jpeg;base64," + red_and_blue}});
    const auto& whole = read.images.at(0);
    for (std::size_t length = 0; length < whole.size(); length += 3) {
        const core::byte_vector cut(whole.begin(),
                                    whole.begin() + static_cast<std::ptrdiff_t>(length));
        (void)formats::decode_picture(cut);
    }
    for (std::size_t at = 3; at < whole.size(); ++at) {
        auto bent = whole;
        bent[at] ^= 0x55;
        (void)formats::decode_picture(bent);
    }
    const core::byte_vector start(whole.begin(), whole.begin() + 40);
    EXPECT_FALSE(formats::decode_picture(start));
}

TEST(model_pictures, a_picture_that_cannot_be_used_is_named_with_the_reason) {
    const auto refused = [](const nlohmann::json& image) {
        std::vector<std::string> out;
        const auto model = present::make_mesh_model(painted(image), 1, &out);
        EXPECT_EQ(model.parts.at(0).texture, -1);
        EXPECT_EQ(out.size(), 1u);
        return out.empty() ? std::string() : out.front();
    };
    const auto apart = refused({{"name", "skin_map"}, {"uri", "textures/skin.png"}});
    EXPECT_NE(apart.find("skin_map"), std::string::npos) << apart;
    EXPECT_NE(apart.find("textures/skin.png"), std::string::npos) << apart;
    EXPECT_NE(apart.find("with its pictures in it"), std::string::npos) << apart;
    // ("RIFF....WEBP")
    const auto other = refused({{"uri", "data:image/webp;base64,UklGRgAAAABXRUJQVlA4"}});
    EXPECT_NE(other.find("WebP"), std::string::npos) << other;
}

TEST(model_pictures, without_a_gpu_each_face_has_the_colour_of_its_picture) {
    // Two triangles side by side: the left on the picture's red half, the right on its blue.
    test::glb_maker maker;
    const int at =
        maker.floats({-20, -10, 0, 0, -10, 0, 0, 10, 0, 0, -10, 0, 20, -10, 0, 0, 10, 0}, 3);
    const int on = maker.floats({0, 0, 0.45f, 0, 0.45f, 1, 0.55f, 0, 1, 0, 0.55f, 1}, 2);
    maker.json["meshes"] = {
        {{"primitives",
          {{{"attributes", {{"POSITION", at}, {"TEXCOORD_0", on}}}, {"material", 0}}}}}};
    maker.json["nodes"] = {{{"mesh", 0}}};
    maker.json["materials"] = nlohmann::json::parse(
        R"([{"pbrMetallicRoughness":{"baseColorTexture":{"index":0},"baseColorFactor":[0.5,1,1,1]}}])");
    maker.json["textures"] = {{{"source", 0}}};
    maker.json["images"] = {{{"uri", "data:image/jpeg;base64," + red_and_blue}}};
    const auto read = formats::decode_gltf(maker.file());
    ASSERT_TRUE(read) << (read ? "" : read.error().message);
    const auto model = present::make_mesh_model(*read);
    ASSERT_EQ(model.parts.at(0).faces.size(), 2u);
    const auto near = [&](std::size_t face, std::array<float, 3> colour) {
        for (std::size_t ch = 0; ch < 3; ++ch)
            EXPECT_NEAR(model.parts[0].faces[face][ch], colour[ch] / 255, 0.05f) << face << ch;
    };
    near(0, {200, 40, 20});
    near(1, {20, 60, 220});
    // (Seen from behind or before, the two are painted in those colours times the base colour.)
    const auto view = test::straight_view(64, 40);
    test::rgba_canvas canvas(64, 40, 1);
    auto painter =
        present::make_software_painter([&](const present::model_ref&) { return &model; });
    painter->begin(view, canvas.target());
    painter->draw(test::object_at(0, 300, 0, test::identity_q15()));
    painter->end();
    bool red = false, blue = false;
    for (int x = 0; x < 64; ++x) {
        const auto p = canvas.at(x, 20);
        red = red || (std::abs(p[0] - 100) < 9 && std::abs(p[1] - 40) < 9 && p[2] < 35);
        blue = blue || (p[0] < 20 && std::abs(p[1] - 60) < 9 && std::abs(p[2] - 220) < 9);
    }
    EXPECT_TRUE(red);
    EXPECT_TRUE(blue);
}

TEST(model_pictures, a_picture_that_cuts_holes_leaves_out_the_faces_it_cuts_away) {
    // (A PNG of four pixels with a palette: red, and green with no alpha, two of each side by
    // side.)
    const std::string cut =
        "iVBORw0KGgoAAAANSUhEUgAAAAQAAAABAQMAAADD8p2OAAAABlBMVEX/AAAA/wDSh+9xAAAAAnRSTlP/"
        "AOW3MEoAAAAKSURBVHicYzAAAAAyADFpyJj6AAAAAElFTkSuQmCC";
    const auto read = [&](const char* mode) {
        test::glb_maker maker;
        const int at = maker.floats({0, 0, 0, 1, 0, 0, 0, 1, 0, 2, 0, 0, 3, 0, 0, 2, 1, 0}, 3);
        const int on = maker.floats({0, 0, 0.45f, 0, 0.45f, 1, 0.55f, 0, 1, 0, 0.55f, 1}, 2);
        maker.json["meshes"] = {
            {{"primitives",
              {{{"attributes", {{"POSITION", at}, {"TEXCOORD_0", on}}}, {"material", 0}}}}}};
        maker.json["nodes"] = {{{"mesh", 0}}};
        maker.json["materials"] = nlohmann::json::parse(
            R"([{"name":"net","pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}])");
        maker.json["materials"][0]["alphaMode"] = mode;
        maker.json["textures"] = {{{"source", 0}}};
        maker.json["images"] = {{{"uri", "data:image/png;base64," + cut}}};
        const auto made = formats::decode_gltf(maker.file());
        EXPECT_TRUE(made) << (made ? "" : made.error().message);
        return made ? *made : formats::gltf_model{};
    };
    const auto cutting = present::make_mesh_model(read("MASK"));
    ASSERT_EQ(cutting.parts.at(0).faces.size(), 2u);
    EXPECT_EQ(cutting.parts[0].cutoff, 0.5f);
    EXPECT_EQ(cutting.parts[0].faces[0][3], 1);
    EXPECT_EQ(cutting.parts[0].faces[1][3], 0);
    EXPECT_EQ(cutting.textures.at(0).pixels[3], 255);
    EXPECT_EQ(cutting.textures[0].pixels[15], 0);
    // In any other material the alpha does nothing, and one that is see-through is told of.
    for (const auto* mode : {"OPAQUE", "BLEND"}) {
        const auto file = read(mode);
        const auto whole = present::make_mesh_model(file);
        EXPECT_EQ(whole.parts.at(0).cutoff, 0);
        EXPECT_EQ(whole.parts[0].faces.at(1)[3], 1);
        EXPECT_EQ(whole.textures.at(0).pixels[15], 255);
        EXPECT_EQ(std::ranges::count_if(file.ignored,
                                        [](const auto& what) {
                                            return what.find("'net' is see-through") !=
                                                   std::string::npos;
                                        }),
                  std::string(mode) == "BLEND" ? 1 : 0);
    }
}
