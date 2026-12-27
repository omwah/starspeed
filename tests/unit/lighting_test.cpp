// A surface's colour, and a pack's `content/lighting.json`: reading and refusals.
#include "games/wide/supply/lighting_json.h"
#include "render/surface.h"

#include <array>
#include <cstdint>
#include <gtest/gtest.h>
#include <optional>
#include <string>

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
                               usual->particles, usual->shadow_edge})
        EXPECT_EQ(strength, 100);
    const auto read = supply::read_lighting_json(
        R"({"sun": 0, "shade": 200, "lamps": 1, "shine": 2, "particles": 3, "shadow_edge": 4})",
        "content/lighting.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ((std::array<int, 6>{read->sun, read->shade, read->lamps, read->shine, read->particles,
                                  read->shadow_edge}),
              (std::array<int, 6>{0, 200, 1, 2, 3, 4}));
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
