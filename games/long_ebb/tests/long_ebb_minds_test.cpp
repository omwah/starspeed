// The pictures of the two minds, the gunner (crosshairs) and the wingman (the hornet's shape), are
// on the engine room's sheets in every state the room shows a part in: fitted on the eyes' seat,
// loose in the rack, broken, and as the dim shape of an empty socket.
#include "formats/modern/png.h"
#include "games/common/screens/engine_room.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// A named cut of one of the room's two sheets, as the room cuts it.
struct cut_picture {
    int w = 0, h = 0;
    std::vector<std::uint8_t> pixels;
    int drawn() const {
        return static_cast<int>(std::ranges::count_if(pixels, [](auto p) { return p != 0; }));
    }
    int differing(const cut_picture& other) const {
        int n = 0;
        for (std::size_t i = 0; i < pixels.size() && i < other.pixels.size(); ++i)
            n += pixels[i] != other.pixels[i];
        return n;
    }
    /// The middle of its drawn pixels across, and how many of them are of the entries from
    /// `first` to `last`.
    int of(int first, int last) const {
        return static_cast<int>(
            std::ranges::count_if(pixels, [&](auto p) { return p >= first && p <= last; }));
    }
};

cut_picture named(const games::screens::engine_room::assets& a, const json& sheets, bool second,
                  const std::string& name) {
    const auto& sheet = sheets.at(second ? "room_marks" : "room_parts");
    const auto order = sheet.at("order").get<std::vector<std::string>>();
    const auto at = std::ranges::find(order, name);
    cut_picture out;
    if (at == order.end())
        return out;
    const auto& c = (second ? a.cuts_b : a.cuts_a)[static_cast<std::size_t>(at - order.begin())];
    const auto& from = second ? *a.sheet_b : *a.sheet_a;
    out.w = c.w, out.h = c.h;
    for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x)
            out.pixels.push_back(
                from.pixels[static_cast<std::size_t>((c.y + y) * from.width + c.x + x)]);
    return out;
}

/// The room drawn with the ship as it is, as the pixels of the whole screen.
std::vector<std::uint8_t> drawn(const games::screens::engine_room& room,
                                const games::combat::declared_ship& ship) {
    auto an = room.start();
    render::indexed_renderer r(room.data().space);
    r.set_palette(0, room.palette().colors);
    room.draw(r, ship, an, -100, -100);
    const auto pixels = r.pixels(0);
    return {pixels.begin(), pixels.end()};
}

/// With EBB_SHOTS naming a folder, the room as drawn is written there as <name>.png.
void keep(const games::screens::engine_room& room, const std::vector<std::uint8_t>& pixels,
          const std::string& name) {
    const char* const folder = std::getenv("EBB_SHOTS");
    if (!folder)
        return;
    content::image image;
    image.width = room.data().space.width, image.height = room.data().space.height;
    image.pixels = pixels;
    image.pal = room.palette();
    if (const auto png = formats::encode_png(image)) {
        std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
        out.write(reinterpret_cast<const char*>(png->data()),
                  static_cast<std::streamsize>(png->size()));
    }
}

} // namespace

TEST(long_ebb_minds, the_gunner_and_the_wingman_have_a_picture_for_every_state_the_room_shows) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_minds");
    ASSERT_TRUE(game.begin());
    const auto* const assets = game.run.game->engine_room_assets();
    ASSERT_NE(assets, nullptr);
    const auto sheets = json_of("pictures/sheets.cuts.json").at("sheets");
    const auto compass = named(*assets, sheets, false, "star_compass");
    ASSERT_EQ(compass.w, 80);
    std::vector<cut_picture> fitted_all;
    for (const std::string mind : {"gun_mind", "wing_mind"}) {
        // The record names each, as it names the other parts'.
        EXPECT_EQ(sheets.at("room_parts").at("fixed").at(mind), mind);
        EXPECT_EQ(sheets.at("room_parts").at("broken").at(mind), "broken." + mind);
        const auto fitted = named(*assets, sheets, false, mind);
        const auto spare = named(*assets, sheets, false, "spare." + mind);
        const auto broken = named(*assets, sheets, false, "broken." + mind);
        const auto ghost = named(*assets, sheets, true, "ghost." + mind);
        // The sizes of the other parts' pictures.
        EXPECT_EQ(fitted.w, 80) << mind;
        EXPECT_EQ(fitted.h, 80) << mind;
        EXPECT_EQ(spare.w, 80) << mind;
        EXPECT_EQ(spare.h, 64) << mind;
        EXPECT_EQ(broken.w, 80) << mind;
        EXPECT_EQ(broken.h, 80) << mind;
        EXPECT_EQ(ghost.w, 80) << mind;
        EXPECT_EQ(ghost.h, 80) << mind;
        // Fitted it stands on the eyes' seat, as the Ebb clock does: the seat's brass ring is
        // the same round both, and inside it the picture is its own.
        EXPECT_GT(fitted.drawn(), 3500) << mind;
        EXPECT_GT(fitted.differing(compass), 900) << mind;
        EXPECT_LT(fitted.differing(compass), 3800) << mind;
        // Loose it has no seat; broken it is the same picture wrecked, with nothing left lit; the
        // dim shape is drawn in the steel of the other parts' and is mostly clear.
        EXPECT_GT(spare.drawn(), 500) << mind;
        EXPECT_LT(spare.drawn(), 2600) << mind;
        EXPECT_GT(broken.differing(fitted), 1600) << mind;
        EXPECT_GT(broken.drawn(), 3000) << mind;
        // (Exactly: the gunner's is its drum's shape and the edge of its hairs, 807 pixels; the
        // wingman's the hornet's outline alone, 455, tilted as the wingman's own picture has it,
        // with no case round it. Both are of the two steel entries 20 and 23 only.)
        EXPECT_EQ(ghost.drawn(), mind == "gun_mind" ? 807 : 455) << mind;
        EXPECT_EQ(ghost.of(20, 20) + ghost.of(23, 23), ghost.drawn()) << mind;
        fitted_all.push_back(fitted);
    }
    // The two are told apart: the gunner's hairs are lit green (the ramp `go`, 208 to 215) and
    // the wingman's shape yellow (the bright end of `glow`, 84 on, or `mark`, 224), and neither has
    // the other's.
    EXPECT_GT(fitted_all[0].differing(fitted_all[1]), 900);
    // (Looked for in the loose pictures: the seat's brass has some of that yellow.)
    EXPECT_GT(fitted_all[0].of(208, 215), 40);
    EXPECT_LT(fitted_all[1].of(208, 215), 10);
    EXPECT_GT(named(*assets, sheets, false, "spare.wing_mind").of(224, 224) +
                  named(*assets, sheets, false, "spare.wing_mind").of(84, 95),
              120);
    EXPECT_LT(named(*assets, sheets, false, "spare.gun_mind").of(84, 95) +
                  named(*assets, sheets, false, "spare.gun_mind").of(224, 224),
              10);
    // The gunner is crosshairs: its lit hairs lie along the two lines through its middle (the
    // picture is seen a little from the side, so the lines lean), and little of them elsewhere.
    const auto spare = named(*assets, sheets, false, "spare.gun_mind");
    int lit = 0, sx = 0, sy = 0;
    for (int y = 0; y < spare.h; ++y)
        for (int x = 0; x < spare.w; ++x)
            if (const auto p = spare.pixels[static_cast<std::size_t>(y * spare.w + x)];
                p >= 208 && p <= 215)
                ++lit, sx += x, sy += y;
    ASSERT_GT(lit, 30);
    const double cx = static_cast<double>(sx) / lit, cy = static_cast<double>(sy) / lit;
    int up = 0, across = 0;
    for (int y = 0; y < spare.h; ++y)
        for (int x = 0; x < spare.w; ++x)
            if (const auto p = spare.pixels[static_cast<std::size_t>(y * spare.w + x)];
                p >= 208 && p <= 215) {
                up += std::abs(x - cx) < 4;
                across += std::abs(y - cy - (x - cx) * 0.3) < 5;
            }
    EXPECT_GT(up, lit / 4);
    EXPECT_GT(across, lit / 4);
}

// An empty Wingman socket shows the outline of the hornet alone (the dim steel of the other empty
// sockets' shapes: a thin rim and a faint hatching inside it), tilted as the hornet is on the
// Wingman's own picture and smaller than the first outline was (798 pixels, 64 across), with no box
// round it; a fitted one is the picture of the Wingman as it was.
TEST(long_ebb_minds, an_empty_wingman_socket_draws_the_hornets_outline_and_no_box) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_minds_empty_socket");
    ASSERT_TRUE(game.begin());
    const auto* const assets = game.run.game->engine_room_assets();
    ASSERT_NE(assets, nullptr);
    auto* const ship = game.view().player_model().declared();
    ASSERT_NE(ship, nullptr);
    const auto sheets = json_of("pictures/sheets.cuts.json").at("sheets");
    constexpr std::size_t eyes = 4, wingman_socket = 3;
    const auto wingman = std::ranges::find_if(assets->board, [](const auto& place) {
        return place.group == static_cast<int>(eyes) &&
               place.slot == static_cast<int>(wingman_socket);
    });
    ASSERT_NE(wingman, assets->board.end());
    ASSERT_GE(wingman->empty, 0);
    EXPECT_EQ(wingman->empty_about, "This socket takes the Wingman. Click to fit a spare.");
    // What it draws when empty is the second sheet's `ghost.wing_mind`: the hornet, nose up.
    const auto ghost = named(*assets, sheets, true, "ghost.wing_mind");
    const auto& cut = assets->cuts_b[static_cast<std::size_t>(wingman->empty)];
    ASSERT_EQ(ghost.w, cut.w);
    ASSERT_EQ(ghost.h, cut.h);
    for (int y = 0; y < cut.h; ++y)
        for (int x = 0; x < cut.w; ++x)
            ASSERT_EQ(ghost.pixels[static_cast<std::size_t>(y * ghost.w + x)],
                      assets->sheet_b->pixels[static_cast<std::size_t>(
                          (cut.y + y) * assets->sheet_b->width + cut.x + x)]);
    // Exactly: 455 pixels of two steel entries, 359 of the rim (23) and 96 of the hatching (20),
    // in rows 16 to 63 and columns 19 to 60 of its 80 x 80: 42 across and 48 down (the first
    // outline, flat and nose up, was 798 pixels in 64 across and 57 down). The hornet is seen
    // as it is on the Wingman's picture: its nose is one pixel across at the top, its left wing
    // reaches out to column 19 in rows 35 to 40 and its right wing back to column 60 in rows 49
    // to 54, so the two sides are not the same shape (602 places differ from their mirror image),
    // and the corners of the square, where a box would stand, are clear.
    EXPECT_EQ(ghost.drawn(), 455);
    EXPECT_LT(ghost.drawn(), 798);
    EXPECT_EQ(ghost.of(23, 23), 359);
    EXPECT_EQ(ghost.of(20, 20), 96);
    int first_row = ghost.h, last_row = -1, first_col = ghost.w, last_col = -1;
    const auto at = [&](int x, int y) {
        return ghost.pixels[static_cast<std::size_t>(y * ghost.w + x)];
    };
    // (How far across a row's drawn pixels reach.)
    const auto row_width = [&](int y) {
        int first = ghost.w, last = -1;
        for (int x = 0; x < ghost.w; ++x)
            if (at(x, y) != 0)
                first = std::min(first, x), last = x;
        return last - first + 1;
    };
    int unmirrored = 0;
    for (int y = 0; y < ghost.h; ++y)
        for (int x = 0; x < ghost.w; ++x) {
            if (at(x, y) != 0)
                first_row = std::min(first_row, y), last_row = std::max(last_row, y),
                first_col = std::min(first_col, x), last_col = std::max(last_col, x);
            if ((at(x, y) != 0) != (at(ghost.w - 1 - x, y) != 0))
                ++unmirrored;
        }
    EXPECT_EQ(first_row, 16);
    EXPECT_EQ(last_row, 63);
    EXPECT_EQ(first_col, 19);
    EXPECT_EQ(last_col, 60);
    EXPECT_LT(last_row - first_row + 1, 57);
    EXPECT_LT(last_col - first_col + 1, 64);
    EXPECT_EQ(row_width(16), 1);
    EXPECT_EQ(row_width(40), 35);
    EXPECT_EQ(row_width(50), 37);
    EXPECT_EQ(unmirrored, 602);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x)
            for (const int down : {0, 72})
                for (const int right : {0, 72})
                    EXPECT_EQ(at(x + right, y + down), 0);
    // Empty, the room has it drawn at the socket's place, and nothing else is drawn differently.
    auto& socket = ship->bays[eyes][wingman_socket];
    socket.part = -1;
    socket.hit = false;
    ship->refresh();
    ASSERT_EQ(socket.part, -1);
    auto bare = *assets;
    bare.board[static_cast<std::size_t>(wingman - assets->board.begin())].empty = -1;
    const games::screens::engine_room room(*assets), plain(bare);
    const auto with = drawn(room, *ship), without = drawn(plain, *ship);
    ASSERT_EQ(with.size(), without.size());
    keep(room, with, "wingman_socket_empty");
    const int across = assets->space.width;
    int changed = 0;
    for (std::size_t i = 0; i < with.size(); ++i) {
        const int x = static_cast<int>(i) % across - wingman->at.x,
                  y = static_cast<int>(i) / across - wingman->at.y;
        if (x >= 0 && x < ghost.w && y >= 0 && y < ghost.h && at(x, y) != 0) {
            ASSERT_EQ(with[i], at(x, y));
            ++changed;
        } else {
            ASSERT_EQ(with[i], without[i]) << "only the hornet's outline is drawn";
        }
    }
    EXPECT_EQ(changed, 455);
    // Fitted, the Wingman is drawn as before: the room does not use the empty picture, and what
    // stands in the socket is the sheet's `wing_mind` (4404 pixels, hashed here as it was).
    socket.part = game.item("wing_mind");
    ship->refresh();
    ASSERT_EQ(socket.part, game.item("wing_mind"));
    const auto filled = drawn(room, *ship);
    keep(room, filled, "wingman_socket_fitted");
    EXPECT_EQ(filled, drawn(plain, *ship));
    EXPECT_NE(filled, with);
    const auto fitted = named(*assets, sheets, false, "wing_mind");
    ASSERT_EQ(fitted.w, 80);
    EXPECT_EQ(fitted.drawn(), 4404);
    std::uint64_t hash = 0xcbf29ce484222325ull;
    for (const auto p : fitted.pixels)
        hash = (hash ^ p) * 0x100000001b3ull;
    EXPECT_EQ(hash, 0x818bb7227757546eull);
    for (int y = 0; y < fitted.h; ++y)
        for (int x = 0; x < fitted.w; ++x)
            if (const auto p = fitted.pixels[static_cast<std::size_t>(y * fitted.w + x)]; p != 0)
                ASSERT_EQ(filled[static_cast<std::size_t>((wingman->at.y + y) * across +
                                                          wingman->at.x + x)],
                          p);
}
