// `starspeed-pack picture` brings a picture onto a pack's palette; `starspeed-pack palette` tells
// which pictures of a pack are not on it.
#include "pack/pack_tool.h"
#include "pack/palettes.h"
#include "pack_picture_files.h"
#include "temp_root.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;
using namespace starspeed::test_files;
namespace content = starspeed::content;

/// What the tool did, run as the command line runs it.
struct ran {
    int status;
    std::string out, err;
};
ran run_tool(const std::vector<std::string>& args) {
    std::ostringstream out, err;
    const int status = run(args, out, err);
    return {status, out.str(), err.str()};
}

content::image read_back(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                          std::istreambuf_iterator<char>());
    const auto image = starspeed::formats::decode_png(bytes);
    EXPECT_TRUE(image) << path;
    return image ? *image : content::image{};
}

fs::path fresh(const std::string& name) {
    const fs::path dir = starspeed::test_files::temp_root() / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

/// The reference picture of a test: 4 by 4, on the spread palette.
fs::path reference_in(const fs::path& dir) {
    write_palette_picture(dir / "reference.png", 4, 4, spread_palette(),
                          [](int x, int y) { return 1 + x + 4 * y; });
    return dir / "reference.png";
}

TEST(pack_picture, with_no_palette_a_picture_is_scaled_in_full_colour_with_its_alpha) {
    const auto dir = fresh("pic_full");
    // (its clear left half is of another colour, which must not run into the rest)
    write_rgba_picture(dir / "in.png", 6, 4, [](int x, int) {
        return x < 3 ? std::array<int, 4>{255, 0, 0, 0} : std::array<int, 4>{10, 200, 30, 255};
    });
    const auto make = [&](const char* pad) {
        const auto r = run_tool({"picture", (dir / "in.png").string(), (dir / "out.png").string(),
                                 "--size", "2x4", "--pad", pad});
        EXPECT_EQ(r.status, 0) << r.err;
        return read_back(dir / "out.png");
    };
    const auto out = make("clear");
    ASSERT_EQ(out.format, content::pixel_format::rgba8);
    ASSERT_EQ(out.width, 2);
    ASSERT_EQ(out.height, 4);
    const auto pixel = [](const content::image& p, int x, int y) {
        const auto at = p.pixels.begin() + (y * p.width + x) * 4;
        return std::array<int, 4>{at[0], at[1], at[2], at[3]};
    };
    EXPECT_EQ(pixel(out, 1, 1), (std::array<int, 4>{10, 200, 30, 255}));
    EXPECT_EQ(pixel(out, 0, 1)[3], 0);
    EXPECT_EQ(pixel(out, 0, 0)[3], 0) << "the padding";
    EXPECT_EQ(pixel(make("black"), 0, 0), (std::array<int, 4>{0, 0, 0, 255}));
    // (What chooses among a palette's entries needs one.)
    for (const std::vector<std::string>& more :
         {std::vector<std::string>{"--dither"}, std::vector<std::string>{"--entries", "1-9"}}) {
        std::vector<std::string> args{"picture", (dir / "in.png").string(),
                                      (dir / "none.png").string()};
        args.insert(args.end(), more.begin(), more.end());
        const auto r = run_tool(args);
        EXPECT_EQ(r.status, 2);
        EXPECT_NE(r.err.find("--palette"), std::string::npos) << r.err;
        EXPECT_FALSE(fs::exists(dir / "none.png"));
    }
}

TEST(pack_picture, a_full_colour_picture_is_written_on_the_palette_of_the_reference) {
    const auto dir = fresh("pic_palette");
    const auto reference = reference_in(dir);
    write_rgba_picture(dir / "in.png", 8, 6, [](int x, int y) {
        return std::array<int, 4>{x * 30, 255 - y * 40, (x + y) * 15, 255};
    });
    const auto r = run_tool({"picture", (dir / "in.png").string(), (dir / "out.png").string(),
                             "--palette", reference.string()});
    ASSERT_EQ(r.status, 0) << r.err;
    EXPECT_NE(r.out.find("palette picture on"), std::string::npos) << r.out;
    EXPECT_NE(r.out.find("8 by 6"), std::string::npos) << r.out;
    const auto out = read_back(dir / "out.png");
    ASSERT_TRUE(out.pal);
    // (all 256 entries of the reference's palette, not only those the picture uses)
    EXPECT_TRUE(differing_entries(*out.pal, spread_palette()).empty());
}

TEST(pack_picture, entries_stay_in_the_range_asked_for) {
    const auto dir = fresh("pic_range");
    const auto reference = reference_in(dir);
    write_rgba_picture(dir / "in.png", 16, 16, [](int x, int y) {
        return std::array<int, 4>{x * 16, y * 16, (x + y) * 8, 255};
    });
    const auto r = run_tool({"picture", (dir / "in.png").string(), (dir / "out.png").string(),
                             "--palette", reference.string(), "--entries", "5-100"});
    ASSERT_EQ(r.status, 0) << r.err;
    const auto out = read_back(dir / "out.png");
    ASSERT_EQ(out.pixels.size(), 16u * 16u);
    EXPECT_TRUE(std::ranges::all_of(out.pixels, [](std::uint8_t p) { return p >= 5 && p <= 100; }));
}

TEST(pack_picture, a_clear_pixel_is_entry_0_and_an_opaque_one_never_is) {
    const auto dir = fresh("pic_alpha");
    // (a palette whose entry 0 is the colour of the opaque pixels, so that only the rule keeps it)
    content::palette pal{};
    pal.colors[0] = {10, 20, 30};
    pal.colors[1] = {200, 200, 200};
    write_palette_picture(dir / "reference.png", 2, 2, pal, [](int, int) { return 1; });
    write_rgba_picture(dir / "in.png", 4, 2, [](int x, int) {
        return x < 2 ? std::array<int, 4>{10, 20, 30, 0} : std::array<int, 4>{10, 20, 30, 255};
    });
    ASSERT_EQ(run_tool({"picture", (dir / "in.png").string(), (dir / "out.png").string(),
                        "--palette", (dir / "reference.png").string(), "--entries", "1-1"})
                  .status,
              0);
    const auto out = read_back(dir / "out.png");
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 4; ++x) {
            const auto p = out.pixels[static_cast<std::size_t>(y * 4 + x)];
            if (x < 2)
                EXPECT_EQ(p, 0) << x;
            else
                EXPECT_EQ(p, 1) << x;
        }
}

TEST(pack_picture, contain_keeps_the_proportions_and_pads_with_clear) {
    const auto dir = fresh("pic_contain");
    const auto reference = reference_in(dir);
    // 40 by 20 into 20 by 20 is 20 by 10 in the middle, with 5 rows of padding above and below
    write_rgba_picture(dir / "in.png", 40, 20,
                       [](int, int) { return std::array<int, 4>{200, 100, 50, 255}; });
    const auto r = run_tool({"picture", (dir / "in.png").string(), (dir / "out.png").string(),
                             "--palette", reference.string(), "--size", "20x20"});
    ASSERT_EQ(r.status, 0) << r.err;
    EXPECT_NE(r.out.find("20 by 20"), std::string::npos) << r.out;
    const auto out = read_back(dir / "out.png");
    ASSERT_EQ(out.width, 20);
    ASSERT_EQ(out.height, 20);
    for (int y = 0; y < 20; ++y)
        for (int x = 0; x < 20; ++x) {
            const bool inside = y >= 5 && y < 15;
            EXPECT_EQ(out.pixels[static_cast<std::size_t>(y * 20 + x)] != 0, inside)
                << x << "," << y;
        }
}

TEST(pack_picture, black_padding_is_drawn_and_stretch_fills_the_size) {
    const auto dir = fresh("pic_black");
    const auto reference = reference_in(dir);
    write_rgba_picture(dir / "in.png", 40, 20,
                       [](int, int) { return std::array<int, 4>{200, 100, 50, 255}; });
    ASSERT_EQ(run_tool({"picture", (dir / "in.png").string(), (dir / "out.png").string(),
                        "--palette", reference.string(), "--size", "20x20", "--pad", "black"})
                  .status,
              0);
    const auto padded = read_back(dir / "out.png");
    EXPECT_NE(padded.pixels[0], 0); // (the corner is padding, and black is an entry that is drawn)
    ASSERT_EQ(run_tool({"picture", (dir / "in.png").string(), (dir / "out.png").string(),
                        "--palette", reference.string(), "--size", "20x20", "--fit", "stretch"})
                  .status,
              0);
    const auto stretched = read_back(dir / "out.png");
    EXPECT_TRUE(std::ranges::all_of(stretched.pixels, [](std::uint8_t p) { return p != 0; }));
}

TEST(pack_picture, each_pixel_goes_to_the_nearest_entry) {
    const auto dir = fresh("pic_nearest");
    content::palette pal{};
    pal.colors[1] = {250, 0, 0};
    pal.colors[2] = {0, 250, 0};
    pal.colors[3] = {0, 0, 250};
    pal.colors[4] = {250, 250, 250};
    write_palette_picture(dir / "reference.png", 2, 2, pal, [](int, int) { return 1; });
    write_rgba_picture(dir / "in.png", 4, 1, [](int x, int) {
        const std::array<std::array<int, 4>, 4> colours{
            {{200, 30, 20, 255}, {20, 190, 40, 255}, {10, 20, 230, 255}, {240, 235, 220, 255}}};
        return colours[static_cast<std::size_t>(x)];
    });
    ASSERT_EQ(run_tool({"picture", (dir / "in.png").string(), (dir / "out.png").string(),
                        "--palette", (dir / "reference.png").string()})
                  .status,
              0);
    const auto out = read_back(dir / "out.png");
    EXPECT_EQ(out.pixels, (std::vector<std::uint8_t>{1, 2, 3, 4}));
}

TEST(pack_picture, a_picture_is_scaled_by_averaging_and_not_cropped) {
    const auto dir = fresh("pic_average");
    content::palette pal{};
    pal.colors[1] = {0, 0, 0};
    pal.colors[2] = {128, 128, 128};
    pal.colors[3] = {255, 255, 255};
    write_palette_picture(dir / "reference.png", 2, 2, pal, [](int, int) { return 1; });
    // a black and a white pixel, scaled to one pixel, average to the grey
    write_rgba_picture(dir / "in.png", 2, 1, [](int x, int) {
        return x == 0 ? std::array<int, 4>{0, 0, 0, 255} : std::array<int, 4>{255, 255, 255, 255};
    });
    ASSERT_EQ(
        run_tool({"picture", (dir / "in.png").string(), (dir / "out.png").string(), "--palette",
                  (dir / "reference.png").string(), "--size", "1x1", "--fit", "stretch"})
            .status,
        0);
    EXPECT_EQ(read_back(dir / "out.png").pixels, (std::vector<std::uint8_t>{2}));
}

TEST(pack_picture, a_palette_picture_and_a_colour_list_both_give_the_palette) {
    const auto dir = fresh("pic_json");
    write_palette_picture(dir / "in.png", 2, 2, spread_palette(),
                          [](int x, int y) { return 10 + x + 2 * y; });
    std::ofstream(dir / "palette.json") << "[[0,0,0],[255,0,0],[0,255,0],[0,0,255],[255,255,255]]";
    const auto r = run_tool({"picture", (dir / "in.png").string(), (dir / "out.png").string(),
                             "--palette", (dir / "palette.json").string(), "--entries", "1-4"});
    ASSERT_EQ(r.status, 0) << r.err;
    const auto out = read_back(dir / "out.png");
    ASSERT_TRUE(out.pal);
    EXPECT_EQ(out.pal->colors[1].r, 255);
    EXPECT_EQ(out.pal->colors[4].b, 255);
    EXPECT_EQ(out.pal->colors[200].r, 0); // (entries the list does not give are black)
    EXPECT_TRUE(std::ranges::all_of(out.pixels, [](std::uint8_t p) { return p >= 1 && p <= 4; }));
}

TEST(pack_picture, dithering_is_off_unless_asked_for) {
    const auto dir = fresh("pic_dither");
    content::palette pal{};
    pal.colors[1] = {0, 0, 0};
    pal.colors[2] = {255, 255, 255};
    write_palette_picture(dir / "reference.png", 2, 2, pal, [](int, int) { return 1; });
    write_rgba_picture(dir / "in.png", 8, 8,
                       [](int, int) { return std::array<int, 4>{128, 128, 128, 255}; });
    const std::vector<std::string> base{"picture", (dir / "in.png").string(),
                                        (dir / "out.png").string(), "--palette",
                                        (dir / "reference.png").string()};
    ASSERT_EQ(run_tool(base).status, 0);
    const auto flat = read_back(dir / "out.png");
    EXPECT_TRUE(
        std::ranges::all_of(flat.pixels, [&](std::uint8_t p) { return p == flat.pixels[0]; }));
    auto dithered = base;
    dithered.push_back("--dither");
    ASSERT_EQ(run_tool(dithered).status, 0);
    const auto mixed = read_back(dir / "out.png");
    EXPECT_FALSE(
        std::ranges::all_of(mixed.pixels, [&](std::uint8_t p) { return p == mixed.pixels[0]; }));
}

TEST(pack_picture, a_bad_command_line_or_input_is_told) {
    const auto dir = fresh("pic_errors");
    const auto reference = reference_in(dir).string();
    write_rgba_picture(dir / "in.png", 4, 4,
                       [](int, int) { return std::array<int, 4>{1, 2, 3, 255}; });
    const auto in = (dir / "in.png").string(), out = (dir / "out.png").string();
    EXPECT_EQ(run_tool({"picture", in, out, "--palette", reference, "--size", "640"}).status, 2);
    EXPECT_EQ(run_tool({"picture", in, out, "--palette", reference, "--entries", "0-5"}).status, 2);
    EXPECT_EQ(run_tool({"picture", in, out, "--palette", reference, "--fit", "crop"}).status, 2);
    const auto missing =
        run_tool({"picture", (dir / "nothing.png").string(), out, "--palette", reference});
    EXPECT_EQ(missing.status, 1);
    EXPECT_NE(missing.err.find("nothing.png"), std::string::npos) << missing.err;
    // a palette that is itself a full-colour picture gives no palette
    const auto bad = run_tool({"picture", in, out, "--palette", in});
    EXPECT_EQ(bad.status, 1);
    EXPECT_NE(bad.err.find("full-colour"), std::string::npos) << bad.err;
    EXPECT_EQ(run_tool({"picture", "--help"}).status, 2);
    EXPECT_FALSE(fs::exists(dir / "out.png"));
}

TEST(pack_picture, a_size_past_what_the_game_reads_of_a_picture_is_refused_before_any_work) {
    const auto dir = fresh("pic_size_cap");
    const auto reference = reference_in(dir).string();
    write_rgba_picture(dir / "in.png", 4, 4,
                       [](int, int) { return std::array<int, 4>{1, 2, 3, 255}; });
    const auto in = (dir / "in.png").string(), out = (dir / "out.png").string();
    for (const char* size : {"16384x16384", "8193x8192", "8192x8193", "16384x4097"}) {
        const auto r = run_tool({"picture", in, out, "--palette", reference, "--size", size});
        EXPECT_EQ(r.status, 2) << size;
        EXPECT_NE(r.err.find("more than the game reads of a picture (67108864 pixels in all"),
                  std::string::npos)
            << r.err;
        EXPECT_FALSE(fs::exists(dir / "out.png")) << size;
    }
    // (A size the reader takes goes on: this one is small.)
    EXPECT_EQ(run_tool({"picture", in, out, "--palette", reference, "--size", "8x8"}).status, 0);
}

TEST(pack_picture, a_picture_made_in_place_is_moved_over_the_old_one_and_a_failure_keeps_it) {
    const auto dir = fresh("pic_atomic");
    const auto reference = reference_in(dir).string();
    write_rgba_picture(dir / "pic.png", 4, 4,
                       [](int, int) { return std::array<int, 4>{200, 10, 10, 255}; });
    const auto pic = (dir / "pic.png").string();
    ASSERT_EQ(run_tool({"picture", pic, pic, "--palette", reference}).status, 0);
    EXPECT_TRUE(read_back(pic).pal.has_value());
    std::vector<std::string> left;
    for (const auto& entry : fs::directory_iterator(dir))
        left.push_back(entry.path().filename().string());
    std::ranges::sort(left);
    EXPECT_EQ(left, (std::vector<std::string>{"pic.png", "reference.png"})) << "no part file is left";
    // The output is a folder: it cannot be written, and nothing is left beside it.
    fs::create_directories(dir / "folder.png");
    write_rgba_picture(dir / "in.png", 4, 4, [](int, int) { return std::array<int, 4>{1, 2, 3, 255}; });
    const auto r = run_tool({"picture", (dir / "in.png").string(), (dir / "folder.png").string(),
                             "--palette", reference});
    EXPECT_EQ(r.status, 1);
    EXPECT_NE(r.err.find("cannot be written"), std::string::npos) << r.err;
    EXPECT_TRUE(fs::is_directory(dir / "folder.png"));
    EXPECT_FALSE(fs::exists(dir / "folder.png.part"));
    // A folder that cannot be written to, with a picture in it that can: the picture is written
    // directly, and nothing is left beside it. (Where the folder does not bind the user, the part file
    // is made and moved over the picture as usual, which is no less right.)
    const auto before = read_back(pic);
    fs::permissions(dir, fs::perms::owner_write, fs::perm_options::remove);
    const auto direct = run_tool({"picture", (dir / "in.png").string(), pic, "--palette", reference});
    fs::permissions(dir, fs::perms::owner_write, fs::perm_options::add);
    EXPECT_EQ(direct.status, 0) << direct.err;
    EXPECT_NE(read_back(pic).pixels, before.pixels);
    EXPECT_FALSE(fs::exists(dir / "pic.png.part"));
}

TEST(pack_picture, a_picture_that_cannot_be_written_is_left_as_it_was) {
    const auto dir = fresh("pic_unwritable");
    const auto reference = reference_in(dir).string();
    write_rgba_picture(dir / "pic.png", 4, 4,
                       [](int, int) { return std::array<int, 4>{200, 10, 10, 255}; });
    write_rgba_picture(dir / "in.png", 4, 4, [](int, int) { return std::array<int, 4>{1, 2, 3, 255}; });
    const auto pic = (dir / "pic.png").string();
    ASSERT_EQ(run_tool({"picture", pic, pic, "--palette", reference}).status, 0);
    const auto before = read_back(pic);
    // Neither the folder nor the picture can be written to.
    fs::permissions(dir, fs::perms::owner_write, fs::perm_options::remove);
    fs::permissions(pic, fs::perms::owner_write, fs::perm_options::remove);
    const auto refused = run_tool({"picture", (dir / "in.png").string(), pic, "--palette", reference});
    fs::permissions(dir, fs::perms::owner_write, fs::perm_options::add);
    fs::permissions(pic, fs::perms::owner_write, fs::perm_options::add);
    if (refused.status == 0)
        GTEST_SKIP() << "the files could be written to anyway (running as a user they do not bind)";
    EXPECT_EQ(refused.status, 1);
    EXPECT_NE(refused.err.find("cannot be written"), std::string::npos) << refused.err;
    EXPECT_EQ(read_back(pic).pixels, before.pixels);
    EXPECT_FALSE(fs::exists(dir / "pic.png.part"));
}

TEST(pack_picture, a_picture_written_over_another_keeps_its_permissions) {
    const auto dir = fresh("pic_mode");
    const auto reference = reference_in(dir).string();
    write_rgba_picture(dir / "in.png", 4, 4, [](int, int) { return std::array<int, 4>{1, 2, 3, 255}; });
    const auto pic = dir / "pic.png";
    write_rgba_picture(pic, 4, 4, [](int, int) { return std::array<int, 4>{200, 10, 10, 255}; });
    std::error_code ec;
    fs::permissions(pic, fs::perms::owner_all | fs::perms::group_read | fs::perms::group_write,
                    fs::perm_options::replace, ec);
    ASSERT_FALSE(ec);
    const auto mode = fs::status(pic).permissions();
    ASSERT_EQ(run_tool({"picture", (dir / "in.png").string(), pic.string(), "--palette", reference})
                  .status,
              0);
    EXPECT_TRUE(read_back(pic.string()).pal.has_value());
    EXPECT_EQ(fs::status(pic).permissions(), mode);
}

TEST(pack_picture, a_picture_made_over_a_link_changes_what_the_link_leads_to) {
    const auto dir = fresh("pic_link");
    const auto reference = reference_in(dir).string();
    write_rgba_picture(dir / "in.png", 4, 4, [](int, int) { return std::array<int, 4>{1, 2, 3, 255}; });
    fs::create_directories(dir / "shared");
    fs::create_directories(dir / "pictures");
    write_rgba_picture(dir / "shared/title.png", 4, 4,
                       [](int, int) { return std::array<int, 4>{200, 10, 10, 255}; });
    std::error_code ec;
    fs::create_symlink("../shared/title.png", dir / "pictures/title.png", ec);
    if (ec)
        GTEST_SKIP() << "no symbolic links here: " << ec.message();
    ASSERT_EQ(run_tool({"picture", (dir / "in.png").string(), (dir / "pictures/title.png").string(),
                        "--palette", reference})
                  .status,
              0);
    EXPECT_TRUE(fs::is_symlink(dir / "pictures/title.png"));
    EXPECT_TRUE(read_back((dir / "shared/title.png").string()).pal.has_value());
    EXPECT_TRUE(read_back((dir / "pictures/title.png").string()).pal.has_value());
    EXPECT_FALSE(fs::exists(dir / "shared/title.png.part"));
    EXPECT_FALSE(fs::exists(dir / "pictures/title.png.part"));
}

/// A pack with a menu background, a system picture on the same palette, one on another palette,
/// and a full-colour one.
fs::path pack_with_pictures(const std::string& name) {
    const auto dir = fresh(name);
    std::ofstream(dir / "menus.json")
        << R"({"first": "main_menu", "pages": {"main_menu": {"background": "title"}}})";
    const auto pal = spread_palette();
    write_palette_picture(dir / "pictures/title.png", 4, 4, pal,
                          [](int x, int y) { return 1 + x + y; });
    write_palette_picture(dir / "pictures/systems/home.png", 4, 4, pal, [](int, int) { return 3; });
    auto other = pal;
    for (std::size_t i = 216; i < 240; ++i)
        other.colors[i] = {1, 2, 3};
    write_palette_picture(dir / "pictures/systems/far.png", 4, 4, other,
                          [](int, int) { return 3; });
    write_rgba_picture(dir / "scenes/2d/ending_picture.png", 4, 4,
                       [](int, int) { return std::array<int, 4>{9, 8, 7, 255}; });
    return dir;
}

TEST(pack_palette, a_picture_with_another_palette_and_a_full_colour_one_are_listed) {
    const auto dir = pack_with_pictures("pal_report");
    const auto r = run_tool({"palette", dir.string()});
    ASSERT_EQ(r.status, 0) << r.err;
    EXPECT_NE(r.out.find("reference palette: pictures/title.png (menus.json: page 'main_menu' "
                         "background)"),
              std::string::npos)
        << r.out;
    EXPECT_NE(r.out.find("pictures/systems/far.png: a palette picture whose palette differs from "
                         "pictures/title.png in entries 216-239"),
              std::string::npos)
        << r.out;
    EXPECT_NE(
        r.out.find("scenes/2d/ending_picture.png: a full-colour picture, not on the reference "
                   "palette"),
        std::string::npos)
        << r.out;
    EXPECT_EQ(r.out.find("pictures/systems/home.png"), std::string::npos) << r.out;
    EXPECT_NE(r.out.find("4 pictures: 2 on the reference palette, 1 with another palette, 1 not "
                         "palette pictures"),
              std::string::npos)
        << r.out;
}

TEST(pack_palette, a_pack_named_with_a_slash_at_its_end_is_shown_as_the_same_paths) {
    const auto dir = pack_with_pictures("pal_slash");
    const auto plain = run_tool({"palette", dir.string()});
    const auto slashed = run_tool({"palette", dir.string() + "/"});
    ASSERT_EQ(slashed.status, 0) << slashed.err;
    EXPECT_EQ(slashed.out, plain.out);
    EXPECT_NE(slashed.out.find("reference palette: pictures/title.png (menus.json"), std::string::npos)
        << slashed.out;
    EXPECT_NE(slashed.out.find("differs from pictures/title.png in"), std::string::npos) << slashed.out;
    EXPECT_NE(slashed.out.find("--palette " + dir.generic_string() + "/pictures/title.png"),
              std::string::npos)
        << slashed.out;
    EXPECT_EQ(slashed.out.find("//"), std::string::npos) << slashed.out;
}

TEST(pack_palette, a_picture_with_alpha_is_told_as_such_and_a_reference_can_be_named) {
    const auto dir = pack_with_pictures("pal_reference");
    write_rgba_picture(dir / "pictures/sheet.png", 4, 4,
                       [](int x, int) { return std::array<int, 4>{9, 8, 7, x * 80}; });
    const auto r = run_tool({"palette", dir.string(), "--reference", "pictures/systems/far.png"});
    ASSERT_EQ(r.status, 0) << r.err;
    EXPECT_NE(r.out.find("reference palette: pictures/systems/far.png (--reference)"),
              std::string::npos)
        << r.out;
    EXPECT_NE(r.out.find("pictures/sheet.png: a full-colour picture with alpha"), std::string::npos)
        << r.out;
    EXPECT_NE(r.out.find("pictures/title.png: a palette picture whose palette differs from "
                         "pictures/systems/far.png in entries 216-239"),
              std::string::npos)
        << r.out;
}

TEST(pack_palette, a_converted_picture_is_on_the_palette_afterwards) {
    const auto dir = pack_with_pictures("pal_converted");
    ASSERT_EQ(run_tool({"picture", (dir / "scenes/2d/ending_picture.png").string(),
                        (dir / "scenes/2d/ending_picture.png").string(), "--palette",
                        (dir / "pictures/title.png").string()})
                  .status,
              0);
    const auto r = run_tool({"palette", dir.string()});
    ASSERT_EQ(r.status, 0) << r.err;
    EXPECT_EQ(r.out.find("ending_picture"), std::string::npos) << r.out;
}

TEST(pack_palette, a_missing_pack_or_a_reference_without_a_palette_is_told) {
    EXPECT_EQ(run_tool({"palette", (fresh("pal_none") / "nothing").string()}).status, 1);
    const auto dir = pack_with_pictures("pal_badref");
    const auto r =
        run_tool({"palette", dir.string(), "--reference", "scenes/2d/ending_picture.png"});
    EXPECT_EQ(r.status, 1);
    EXPECT_NE(r.err.find("full-colour"), std::string::npos) << r.err;
}

} // namespace
