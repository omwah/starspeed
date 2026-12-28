// A surface's colour, and a pack's `content/lighting.json`: reading and refusals.
#include "games/wide/supply/lighting_json.h"
#include "render/surface.h"

#include <array>
#include <cstdint>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace render = starspeed::render;
namespace supply = starspeed::games::supply;
using rgb = std::array<std::uint8_t, 3>;

} // namespace

TEST(surface, the_light_amount_shades_the_base_colour_or_picks_the_runs_step) {
    render::surface plain;
    plain.colour = {1.0f, 0.5f, 0.0f, 1.0f};
    EXPECT_EQ(render::face_colour(plain, true, 1.0), (rgb{255, 128, 0}));
    EXPECT_EQ(render::face_colour(plain, true, -1.0), (rgb{89, 45, 0})); // (the ambient part)
    EXPECT_EQ(render::face_colour(plain, true, std::nullopt), (rgb{255, 128, 0}));
    EXPECT_EQ(render::face_colour(plain, false, -1.0), (rgb{255, 128, 0}));
    render::surface run = plain;
    run.run = {{1, 1, 1}, {2, 2, 2}, {3, 3, 3}};
    EXPECT_EQ(render::face_colour(run, true, -0.5), (rgb{1, 1, 1}));
    EXPECT_EQ(render::face_colour(run, true, 0.25), (rgb{2, 2, 2}));
    EXPECT_EQ(render::face_colour(run, true, 1.0), (rgb{3, 3, 3}));
    EXPECT_EQ(render::face_colour(run, true, std::nullopt), (rgb{1, 1, 1}));
    EXPECT_EQ(render::face_colour(run, false, 1.0), (rgb{255, 128, 0}));
    run.lamp = true;
    EXPECT_EQ(render::face_colour(run, true, -1.0), (rgb{255, 128, 0}));
}

TEST(lighting, an_empty_file_is_the_usual_look_and_each_strength_is_read) {
    const auto usual = supply::read_lighting_json("{}", "content/lighting.json");
    ASSERT_TRUE(usual) << usual.error().message;
    for (const int strength : {usual->sun, usual->shade, usual->lamps, usual->shine,
                               usual->particles, usual->shadow_edge, usual->flight_shade})
        EXPECT_EQ(strength, 100);
    const auto read = supply::read_lighting_json(
        R"({"sun": 0, "shade": 200, "lamps": 1, "shine": 2, "particles": 3, "shadow_edge": 4,
            "flight_shade": 5})",
        "content/lighting.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ((std::array<int, 7>{read->sun, read->shade, read->lamps, read->shine, read->particles,
                                  read->shadow_edge, read->flight_shade}),
              (std::array<int, 7>{0, 200, 1, 2, 3, 4, 5}));
}

TEST(lighting, what_is_wrong_with_the_file_is_refused_saying_what_is_accepted) {
    const auto failure = [](const std::string& text) {
        const auto read = supply::read_lighting_json(text, "content/lighting.json");
        return read ? std::string() : read.error().message;
    };
    EXPECT_NE(failure("{").find("not JSON"), std::string::npos);
    EXPECT_NE(failure("[]").find("must hold an object"), std::string::npos);
    EXPECT_NE(failure(R"({"moon": 1})").find("'moon' is not known"), std::string::npos);
    for (const char* refused : {"201", "-1", "50.5", "\"100\"", "true"})
        EXPECT_NE(failure(std::string(R"({"sun": )") + refused + "}")
                      .find("a whole number from 0 to 200"),
                  std::string::npos)
            << refused;
}

TEST(lighting, own_light_and_sun_from_are_read_and_what_is_wrong_with_them_is_refused) {
    const auto read = supply::read_lighting_json(
        R"({"own_light": ["ships:far_world"], "sun_from": [-600, 0, 650]})",
        "content/lighting.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->own_light, std::vector<std::string>{"ships:far_world"});
    EXPECT_EQ(read->sun_from, (std::array<int, 3>{-600, 0, 650}));
    const auto failure = [](const std::string& text) {
        const auto result = supply::read_lighting_json(text, "content/lighting.json");
        return result ? std::string() : result.error().message;
    };
    for (const char* refused : {"[0, 0, 0]", "[1, 2]", "[1, 2, 1000001]", "[1.5, 0, 0]", "\"up\""})
        EXPECT_NE(failure(std::string(R"({"sun_from": )") + refused + "}").find("sun_from"),
                  std::string::npos)
            << refused;
    for (const char* refused : {"\"ships:far_world\"", "[1]", "[\"far_world\"]"})
        EXPECT_NE(failure(std::string(R"({"own_light": )") + refused + "}").find("own_light"),
                  std::string::npos)
            << refused;
}

TEST(lighting, a_models_lamps_are_read_and_what_is_wrong_is_refused) {
    const auto read = supply::read_model_looks_json(
        R"({"lamps": {"tug": {"lights": [{"id": "work", "at": [0, 548, 60],
            "colour": [255, 236, 200], "reach": 2400, "cone": 40, "facing": [0, 1, -0.25],
            "halo": 9}]}}})",
        "content/model_looks.json");
    ASSERT_TRUE(read) << read.error().message;
    ASSERT_EQ(read->lamps.at("tug").size(), 1u);
    const auto& work = read->lamps.at("tug").front();
    EXPECT_EQ(work.id, "work");
    EXPECT_EQ(work.at, (std::array<float, 3>{0, 548, 60}));
    EXPECT_EQ(work.strength, 100);
    EXPECT_EQ(work.cone, 40);
    const auto failure = [](const std::string& light) {
        const auto result = supply::read_model_looks_json(
            R"({"lamps": {"tug": {"lights": [)" + light + "]}}}", "content/model_looks.json");
        return result ? std::string() : result.error().message;
    };
    const std::string whole = R"("id": "a", "at": [0, 0, 0], "colour": [1, 2, 3], "reach": 5)";
    EXPECT_EQ(failure("{" + whole + "}"), "");
    EXPECT_NE(failure(R"({"id": "a"})").find("must give 'at'"), std::string::npos);
    EXPECT_NE(failure("{" + whole + R"(, "cone": 40})").find("go together"), std::string::npos);
    EXPECT_NE(failure("{" + whole + R"(, "size": 4})").find("'size' is not known"),
              std::string::npos);
    EXPECT_NE(failure("{" + whole + R"(, "strength": 300})").find("from 0 to 200"),
              std::string::npos);
    EXPECT_NE(failure("{" + whole + "}, {" + whole + "}").find("this 'id'"), std::string::npos);
}

TEST(lighting, the_shine_of_a_models_parts_is_read_and_what_is_wrong_is_refused) {
    const auto read = supply::read_model_looks_json(
        R"({"parts": {"ships:tug": {"glass": {"shine": 70}}, "tug": {"tank": {"shine": 0}}}})",
        "content/model_looks.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_TRUE(read->lamps.empty());
    // (`<set>:<mesh>` before the mesh's name alone.)
    ASSERT_NE(supply::look_of(read->parts, "ships:tug"), nullptr);
    EXPECT_EQ(supply::look_of(read->parts, "ships:tug")->at("glass").shine, 70);
    ASSERT_NE(supply::look_of(read->parts, "bodies:tug"), nullptr);
    EXPECT_EQ(supply::look_of(read->parts, "bodies:tug")->count("tank"), 1u);
    EXPECT_EQ(supply::look_of(read->parts, "ships:ark"), nullptr);
    const auto failure = [](const std::string& text) {
        const auto result = supply::read_model_looks_json(text, "content/model_looks.json");
        return result ? std::string() : result.error().message;
    };
    for (const char* refused : {"101", "-1", "40.5", "\"much\""}) {
        const auto told =
            failure(std::string(R"({"parts": {"tug": {"glass": {"shine": )") + refused + "}}}}");
        EXPECT_NE(told.find("from 0 (dull) to 100"), std::string::npos) << refused << ": " << told;
        EXPECT_NE(told.find(refused), std::string::npos) << told;
    }
    EXPECT_NE(failure(R"({"parts": {"tug": {"glass": {}}}})").find("'shine', 'texture' or both"),
              std::string::npos);
    EXPECT_NE(failure(R"({"parts": {"tug": {}}})").find("a key for each part"), std::string::npos);
    EXPECT_NE(failure(R"({"parts": []})").find("'parts' must hold"), std::string::npos);
    EXPECT_NE(failure(R"({"looks": {}})").find("'looks' is not known"), std::string::npos);
    EXPECT_NE(failure("{}").find("'lamps', 'parts', 'emitters', 'marks' or "), std::string::npos);
}
