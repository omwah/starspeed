// `starspeed-pack check` on a pack whose models wear textures.
#include "formats/modern/png.h"
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace starspeed;
using namespace starspeed::tools::pack;

namespace {

bool told(const std::vector<problem>& found, std::string_view what, bool warning = false) {
    return std::ranges::any_of(found, [&](const problem& p) {
        return p.warning == warning && format(p).find(what) != std::string::npos;
    });
}

/// Small-flight copied, with files put in.
struct pack_copy {
    fs::path dir;
    explicit pack_copy(const std::string& name)
        : dir(test_files::temp_root() / "textures_check" / name) {
        fs::remove_all(dir);
        fs::create_directories(dir.parent_path());
        fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-flight", dir,
                 fs::copy_options::recursive);
        fs::remove_all(dir / "textures");
        fs::create_directories(dir / "textures");
    }
    void write(const std::string& file, const std::string& text) const {
        std::ofstream(dir / file, std::ios::binary) << text;
    }
    /// The picture of a texture, its pixels as `at` has them.
    void draw(const std::string& name, int w, int h,
              const std::function<std::array<std::uint8_t, 4>(int, int)>& at) const {
        content::image rgba;
        rgba.width = w, rgba.height = h;
        rgba.format = content::pixel_format::rgba8;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                for (const auto byte : at(x, y))
                    rgba.pixels.push_back(byte);
        const auto bytes = formats::encode_png(rgba);
        ASSERT_TRUE(bytes);
        std::ofstream(dir / "textures" / (name + ".png"), std::ios::binary)
            .write(reinterpret_cast<const char*>(bytes->data()),
                   static_cast<std::streamsize>(bytes->size()));
    }
    std::vector<problem> looks(const std::string& text) const {
        write("content/model_looks.json", text);
        return check_pack(dir);
    }
};

std::array<std::uint8_t, 4> grey(int v) {
    const auto b = static_cast<std::uint8_t>(v);
    return {b, b, b, 255};
}

} // namespace

TEST(textures_check, what_models_wear_is_judged_by_name_and_kind) {
    const pack_copy pack("wear");
    pack.draw("plate", 32, 32, [](int x, int y) { return grey((x / 4 + y / 4) % 2 ? 118 : 138); });
    pack.draw("seven", 32, 32, [](int, int) { return grey(255); });
    pack.draw("round", 16, 96, [](int, int) { return grey(128); });
    pack.write("textures/textures.json",
               R"({"textures": {"plate": {"kind": "detail", "size": 20},
                                "seven": {"kind": "mark"}, "round": {"kind": "detail"}}})");
    auto found = pack.looks(
        R"({"parts": {"courier": {"all": {"texture": "plate"}, "trim": {"texture": null}}}})");
    EXPECT_FALSE(told(found, "model_looks.json")) << (found.empty() ? "" : format(found.front()));
    EXPECT_FALSE(told(found, "textures"));
    EXPECT_TRUE(told(found, "No model wears this texture", true)) << "the two others";
    const auto one = [&](const std::string& part, const std::string& look) {
        return pack.looks(R"({"parts": {"courier": {")" + part + R"(": )" + look + "}}}");
    };
    EXPECT_TRUE(told(one("hull", R"({"texture": "plaid"})"),
                     "there is no texture 'plaid' in textures/textures.json. It has: plate, "
                     "round, seven."));
    EXPECT_TRUE(told(one("chrome", R"({"texture": "plate"})"), "the model has no part 'chrome'"));
    EXPECT_TRUE(told(one("burn", R"({"texture": "plate"})"),
                     "the part 'burn' is a lamp, which wears no texture"));
    EXPECT_TRUE(told(one("hull", R"({"texture": "seven"})"), "Put it in 'marks'"));
    EXPECT_TRUE(told(one("hull", R"({"texture": "plate", "lay": "round"})"), "needs six squares"));
    EXPECT_TRUE(told(one("hull", R"({"texture": "round", "lay": "faces"})"),
                     "is six squares one under another"));
    EXPECT_TRUE(
        told(one("hull", R"({"texture": "plate", "size": 0.01})"), "look like noise", true));
    EXPECT_TRUE(told(pack.looks(R"({"parts": {"frigate": {"all": {"texture": "plate"}}}})"),
                     "'frigate' is not the name of a model"));
}

TEST(textures_check, a_marking_that_falls_on_nothing_is_told_with_where_the_model_is) {
    const pack_copy pack("mark");
    pack.draw("seven", 32, 32, [](int, int) { return grey(255); });
    pack.write("textures/textures.json", R"({"textures": {"seven": {"kind": "mark"}}})");
    const auto mark = [&](const std::string& at, const std::string& facing) {
        return pack.looks(R"({"marks": {"courier": [{"texture": "seven", "at": )" + at +
                          R"(, "facing": ")" + facing + R"(", "size": [4, 4]}]}})");
    };
    const auto found = mark("[90000, 0, 0]", "right");
    EXPECT_TRUE(told(found, "the marking 'seven' falls on no face of ships:courier"));
    EXPECT_TRUE(told(found, "The model reaches from ["));
    // (Two in one place: the second is under the first wherever it falls.)
    const std::string there =
        R"({"texture": "seven", "at": [1.4, 3.3, -0.4], "facing": "right", "size": [1.6, 1.6]})";
    const auto twice = pack.looks(R"({"marks": {"courier": [)" + there + "," + there + "]}}");
    EXPECT_TRUE(told(twice, "entry 2: the marking 'seven' is not seen", true));
    EXPECT_FALSE(told(twice, "entry 1: the marking", true));
    EXPECT_TRUE(told(pack.looks(R"({"areas": {"courier": [{"part": "hull", "min": [9000, 0, 0],
                                    "max": [9001, 1, 1], "texture": null}]}})"),
                     "no face of the part has its middle in this box", true));
}

TEST(textures_check, a_picture_that_will_not_do_is_told_of) {
    const pack_copy pack("picture");
    pack.write("content/model_looks.json",
               R"({"parts": {"courier": {"all": {"texture": "plate"}}}})");
    pack.write("textures/textures.json", R"({"textures": {"plate": {"kind": "detail"}}})");
    EXPECT_TRUE(told(check_pack(pack.dir), "textures/plate.png is not in the pack"));
    pack.draw("plate", 40, 40, [](int, int) { return grey(128); });
    EXPECT_TRUE(told(check_pack(pack.dir), "Each side must be 16, 32"));
    pack.draw("plate", 32, 32, [](int x, int) {
        return std::array<std::uint8_t, 4>{128, static_cast<std::uint8_t>(110 + x), 128, 255};
    });
    EXPECT_TRUE(told(check_pack(pack.dir), "the picture has colours"));
    pack.draw("plate", 32, 32, [](int, int) { return grey(200); });
    EXPECT_TRUE(told(check_pack(pack.dir), "are 200 on the whole"));
    pack.draw("plate", 32, 32, [](int x, int) { return grey(66 + 4 * x); });
    EXPECT_TRUE(told(check_pack(pack.dir), "opposite edges do not join", true));
    pack.draw("plate", 32, 32, [](int x, int) { return grey(x % 8 < 4 ? 118 : 138); });
    EXPECT_FALSE(told(check_pack(pack.dir), "textures"));
    // A grey file with no palette is as good.
    content::image plain;
    plain.width = plain.height = 32;
    plain.format = content::pixel_format::indexed8;
    plain.pixels.assign(32 * 32, 128);
    const auto bytes = formats::encode_png(plain);
    ASSERT_TRUE(bytes);
    pack.write("textures/plate.png", std::string(bytes->begin(), bytes->end()));
    EXPECT_FALSE(told(check_pack(pack.dir), "textures"));
    pack.draw("other", 32, 32, [](int, int) { return grey(128); });
    EXPECT_TRUE(told(check_pack(pack.dir), "The picture is not in textures/textures.json", true));
}

TEST(textures_check, a_pack_with_textures_says_the_format_that_brought_them) {
    const pack_copy pack("format");
    pack.write("textures/textures.json", R"({"textures": {}})");
    pack.write("game.toml", "id = \"p\"\nname = \"P\"\napi = 1\nformat = 8\n");
    EXPECT_TRUE(told(check_pack(pack.dir), "needs pack format 9"));
    pack.write("game.toml", "id = \"p\"\nname = \"P\"\napi = 1\nformat = 9\n");
    EXPECT_FALSE(told(check_pack(pack.dir), "needs pack format 9"));
}

TEST(textures_check,
     a_pack_with_even_light_or_a_strength_past_100_says_the_format_that_brought_them) {
    const pack_copy pack("even_format");
    const auto format = [&](int n) {
        pack.write("game.toml",
                   "id = \"p\"\nname = \"P\"\napi = 1\nformat = " + std::to_string(n) + "\n");
        return check_pack(pack.dir);
    };
    pack.draw("plate", 32, 32, [](int x, int) { return grey(x % 8 < 4 ? 118 : 138); });
    pack.write("textures/textures.json", R"({"textures": {"plate": {"kind": "detail"}}})");
    const auto looks = [&](const std::string& strength, bool area) {
        const std::string look = R"("texture": "plate", "strength": )" + strength;
        pack.write("content/model_looks.json",
                   area ? R"({"areas": {"courier": [{"part": "hull", "min": [-900, -900, -900],
                              "max": [900, 900, 900], )" +
                              look + "}]}}"
                        : R"({"parts": {"courier": {"all": {)" + look + "}}}}");
    };
    for (const bool area : {false, true}) {
        looks("100", area);
        EXPECT_FALSE(told(format(9), "'strength' above 100"));
        looks("101", area);
        EXPECT_TRUE(
            told(format(9), "'strength' above 100 on 'courier', which needs pack format 10"));
        EXPECT_FALSE(told(format(10), "needs pack format 10"));
    }
    looks("100", false);
    pack.write("models/globes.json", R"({"meshes": [{"name": "moon", "file": "moon.glb",
                                         "radius": 100, "smooth": true}]})");
    EXPECT_TRUE(told(format(9), "models/globes.json with 'smooth' on the mesh 'moon', which needs "
                                "pack format 10"));
    EXPECT_FALSE(told(format(10), "needs pack format 10"));
}

TEST(balls_check, a_ball_in_full_colour_needs_a_cubes_six_sides_and_the_format_that_brought_it) {
    const pack_copy pack("balls");
    const auto told_by = [&](int side, int rows, int format, const std::string& more,
                             std::string_view what, bool warning = false) {
        pack.write("game.toml",
                   "id = \"p\"\nname = \"P\"\napi = 1\nformat = " + std::to_string(format) + "\n");
        pack.draw("world", side, rows, [](int x, int) { return grey(x); });
        fs::rename(pack.dir / "textures/world.png", pack.dir / "models/world.png");
        pack.write("models/globes.json", R"({"meshes": [{"name": "moon", "file": "moon.glb",
                                             "radius": 100, "ball": "world.png")" +
                                             more + "}]}");
        return told(check_pack(pack.dir), what, warning);
    };
    const std::string_view late = "in full colour for the ball of the mesh 'moon', which needs";
    EXPECT_TRUE(told_by(32, 192, 10, "", late));
    EXPECT_FALSE(told_by(32, 192, 11, "", late));
    EXPECT_FALSE(told_by(32, 192, 11, "", "models/world.png cannot be used"));
    EXPECT_TRUE(told_by(32, 190, 11, "", "models/world.png cannot be used"));
    EXPECT_FALSE(told_by(32, 192, 11, R"(, "ball_night": 8)", "'ball_night'"));
    EXPECT_TRUE(told_by(32, 192, 11, R"(, "ball_night": 101)", "'ball_night' cannot be used"));
    EXPECT_TRUE(told_by(32, 192, 10, R"(, "ball_night": 8)", "'ball_night' on the mesh 'moon'"));
    EXPECT_FALSE(told_by(32, 192, 11, "", "models/world.png"));
    // (Damaged among its pixels, its head and its end being whole.)
    const auto picture = pack.dir / "models/world.png";
    std::fstream file(picture, std::ios::in | std::ios::out | std::ios::binary);
    file.seekp(static_cast<std::streamoff>(fs::file_size(picture) / 2));
    file.write("\xff\xff\xff\xff\xff\xff\xff\xff", 8);
    file.close();
    EXPECT_TRUE(told(check_pack(pack.dir), "models/world.png cannot be used"));
    fs::remove(pack.dir / "models/world.png");
    EXPECT_TRUE(told(check_pack(pack.dir), "models/world.png cannot be used"));
}
