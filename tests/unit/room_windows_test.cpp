// The windows of rooms (a set file's `windows`, format 4): the set file's record and its refusals,
// a view laid on a pane (as it is on one that lies flat, slanted on one that does not) and cut to
// the mask of its glass. (What the pack checker says of them: pack_room_check_test.cpp.)
#include "games/wide/room/room_set.h"
#include "games/wide/room/window_glass.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <string>
#include <utility>

namespace {

using namespace starspeed;
using namespace starspeed::games;

std::string set_with(const std::string& windows, int format = 4) {
    return R"({"format": )" + std::to_string(format) + R"(, "space": [320, 200], "windows": )" +
           windows + "}";
}

std::string refusal_of(const std::string& text) {
    const auto read = room::read_set(text, "rooms/test.json");
    return read ? std::string() : read.error().message;
}

/// One window with `more` after its needed keys.
std::string one(const std::string& more = {},
                const std::string& corners = "[[10, 10], [50, 10], [50, 30], [10, 30]]") {
    return R"([{"id": "ahead", "corners": )" + corners + R"(, "wide": 60)" + more + "}]";
}

/// A view whose red tells how far to the right a pixel is, and its green how far down.
content::image chart(int width, int height) {
    content::image out;
    out.width = width, out.height = height;
    out.format = content::pixel_format::rgba8;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            for (const int v :
                 {x * 255 / std::max(1, width - 1), y * 255 / std::max(1, height - 1), 0, 255})
                out.pixels.push_back(static_cast<std::uint8_t>(v));
    return out;
}

content::image grey(int width, int height, std::uint8_t value) {
    content::image out;
    out.width = width, out.height = height;
    out.pixels.assign(static_cast<std::size_t>(width) * height, value);
    return out;
}

const std::uint8_t* at(const content::image& p, int x, int y) {
    return p.pixels.data() + (static_cast<std::size_t>(y) * p.width + x) * 4;
}

} // namespace

TEST(room_windows, a_set_of_format_4_gives_windows) {
    const auto read = room::read_set(
        set_with(R"([{"id": "ahead", "corners": [[10, 10], [50, 12], [50, 30], [10, 34]],
                      "glass": "glass_ahead", "on": "sys.second", "system": "Harbour",
                      "eye": [-3, 400, 20], "faces": [-90, 5], "wide": 98, "high": 22},
                     {"id": "aft", "corners": [[60, 10], [90, 10], [90, 30], [60, 30]],
                      "wide": 40}])"),
        "rooms/test.json");
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(read->format, 4);
    ASSERT_EQ(read->windows.size(), 2u);
    const auto& w = read->windows[0];
    EXPECT_EQ(w.id, "ahead");
    EXPECT_EQ(w.glass, "glass_ahead");
    EXPECT_EQ(w.on, "sys.second");
    EXPECT_EQ(w.system, "Harbour");
    EXPECT_EQ(w.eye, (std::array<int, 3>{-3, 400, 20}));
    EXPECT_EQ(w.right, -90);
    EXPECT_EQ(w.up, 5);
    EXPECT_EQ(w.wide, 98);
    EXPECT_EQ(w.high, 22);
    EXPECT_EQ(w.corners[2], std::pair(50, 30));
    const auto& plain = read->windows[1];
    EXPECT_EQ(plain.on, "ship");
    EXPECT_TRUE(plain.glass.empty());
    EXPECT_FALSE(plain.high);
}

TEST(room_windows, what_is_wrong_with_windows_is_refused_naming_the_place) {
    const auto says = [](const std::string& text, const std::string& words) {
        const auto got = refusal_of(text);
        EXPECT_NE(got.find(words), std::string::npos) << text << "\n" << got;
    };
    says(set_with(one(), 3), "'windows' came with the set file's format 4: say \"format\": 4");
    says(set_with("{}"), "'windows' must be a list of at most 64 windows");
    says(set_with(R"([{"corners": [[1, 1], [5, 1], [5, 5], [1, 5]], "wide": 60}])"),
         "'id' is needed");
    says(set_with(R"([{"id": "a", "corners": [[1, 1], [5, 1], [5, 5]], "wide": 60}])"),
         "'corners' is needed: the pane's four corners");
    // (Round the other way, dented, and all in one line.)
    for (const char* const corners :
         {"[[10, 10], [10, 30], [50, 30], [50, 10]]", "[[10, 10], [50, 10], [20, 15], [10, 30]]",
          "[[10, 10], [20, 10], [30, 10], [40, 10]]"})
        says(set_with(one({}, corners)), "'corners' must go round the pane");
    says(set_with(one(R"(, "on": "moon")")), "'on' must be \"ship\"");
    says(set_with(one(R"(, "eye": [1, 2])")), "'eye' must be three whole numbers");
    says(set_with(one(R"(, "faces": [200, 0])")), "'faces' must be two whole numbers");
    says(set_with(one(R"(, "faces": [0, 120])")), "'faces' looks up by 120 degrees");
    says(set_with(one(R"(, "high": 170)")), "high");
    says(set_with(one(R"(, "tint": 3)")), "tint");
    says(set_with(one({}, "[[0, 0], [5000, 0], [5000, 20], [0, 20]]")), "a technical ceiling");
    // (A thin pane whose 'high' would have its view drawn more than 4096 units high.)
    says(set_with(one(R"(, "high": 160)", "[[0, 0], [2000, 0], [2000, 8], [0, 8]]")),
         "a technical ceiling");
    // (Panes of 1000 by 10, each of whose views is 1000 by some 3900: the fifth is too many,
    // though the boxes about their corners come to little.)
    std::string many = "[";
    for (int i = 0; i < 5; ++i)
        many += std::string(i ? "," : "") + R"({"id": "w)" + std::to_string(i) +
                R"(", "corners": [[0, 0], [1000, 0], [1000, 10], [0, 10]], "wide": 60, )" +
                R"("high": 132})";
    says(set_with(many + "]"), "windows[4]");
    says(set_with(R"([{"id": "a", "corners": [[1, 1], [5, 1], [5, 5], [1, 5]], "wide": 60},
                      {"id": "a", "corners": [[1, 1], [5, 1], [5, 5], [1, 5]], "wide": 60}])"),
         "there is a window with the id");
}

TEST(room_windows, a_flat_pane_shows_the_view_as_it_is) {
    room::window_record w;
    w.corners = {{{10, 20}, {50, 20}, {50, 45}, {10, 45}}};
    EXPECT_EQ(room::view_size(w), std::pair(40, 25));
    const auto view = chart(40, 25);
    const auto pane = room::glazed(w, view, nullptr);
    EXPECT_EQ(pane.x, 10);
    EXPECT_EQ(pane.y, 20);
    EXPECT_EQ(pane.picture.pixels, view.pixels);
}

TEST(room_windows, a_slanted_pane_shows_each_corner_of_the_view_at_its_own) {
    // (The left wall's: near at the left, farther at the right.)
    room::window_record w;
    w.corners = {{{100, 100}, {160, 130}, {160, 190}, {100, 240}}};
    w.wide = 60, w.high = 40;
    const auto [width, height] = room::view_size(w);
    EXPECT_EQ(width, 78); // (the longer of its upper and lower edges)
    EXPECT_EQ(height, static_cast<int>(std::lround(78 * std::tan(20 * std::numbers::pi / 180) /
                                                   std::tan(30 * std::numbers::pi / 180))));
    const auto pane = room::glazed(w, chart(width, height), nullptr);
    const auto& p = pane.picture;
    ASSERT_EQ(p.width, 60);
    ASSERT_EQ(p.height, 140);
    // Above the upper edge and below the lower one there is no pane.
    EXPECT_EQ(at(p, 50, 5)[3], 0);
    EXPECT_EQ(at(p, 50, 130)[3], 0);
    // The corners: top left, top right, bottom right, bottom left.
    const auto near = [&](int x, int y, int red, int green) {
        const auto* const c = at(p, x, y);
        EXPECT_EQ(c[3], 255) << x << ", " << y;
        EXPECT_NEAR(c[0], red, 16) << x << ", " << y;
        EXPECT_NEAR(c[1], green, 16) << x << ", " << y;
    };
    near(1, 3, 0, 0);
    near(58, 32, 255, 0);
    near(58, 87, 255, 255);
    near(1, 135, 0, 255);
    // The view's middle is where the pane's diagonals cross, past the middle toward the far end.
    near(42, 63, 128, 128);
}

TEST(room_windows, the_mask_keeps_what_stands_before_the_glass) {
    room::window_record w;
    w.corners = {{{0, 0}, {20, 0}, {20, 10}, {0, 10}}};
    auto mask = grey(20, 10, 255);
    for (int y = 0; y < 10; ++y)
        mask.pixels[static_cast<std::size_t>(y) * 20 +
                    7] = 0,
                    mask.pixels[static_cast<std::size_t>(y) * 20 + 8] = 100;
    EXPECT_EQ(room::mask_fault(w, mask), "");
    const auto pane = room::glazed(w, chart(20, 10), &mask);
    EXPECT_EQ(at(pane.picture, 6, 4)[3], 255);
    EXPECT_EQ(at(pane.picture, 7, 4)[3], 0);
    EXPECT_EQ(at(pane.picture, 8, 4)[3], 100);
    EXPECT_NE(room::mask_fault(w, grey(20, 11, 255)).find("20 by 11 pixels"), std::string::npos);
    auto coloured = grey(20, 10, 1);
    coloured.pal = content::palette{};
    EXPECT_NE(room::mask_fault(w, coloured).find("must be a grey picture"), std::string::npos);
}
