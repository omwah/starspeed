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

TEST(long_ebb_minds, the_sheet_names_the_cuts_of_the_gunner_and_the_wingman_in_each_state) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto sheets = json_of("pictures/sheets.cuts.json").at("sheets");
    for (const std::string mind : {"gun_mind", "wing_mind"}) {
        // The record names each, as it names the other parts'.
        EXPECT_EQ(sheets.at("room_parts").at("fixed").at(mind), mind);
        EXPECT_EQ(sheets.at("room_parts").at("broken").at(mind), "broken." + mind);
    }
}

// An empty Wingman socket shows the outline of the hornet alone, with no box round it; a fitted one
// is the picture of the Wingman as it was.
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
    const auto at = [&](int x, int y) {
        return ghost.pixels[static_cast<std::size_t>(y * ghost.w + x)];
    };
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
    for (std::size_t i = 0; i < with.size(); ++i) {
        const int x = static_cast<int>(i) % across - wingman->at.x,
                  y = static_cast<int>(i) / across - wingman->at.y;
        if (x >= 0 && x < ghost.w && y >= 0 && y < ghost.h && at(x, y) != 0) {
            ASSERT_EQ(with[i], at(x, y));
        } else {
            ASSERT_EQ(with[i], without[i]) << "only the hornet's outline is drawn";
        }
    }
    EXPECT_NE(with, without) << "the outline is drawn";
    // Fitted, the Wingman is drawn as before: the room does not use the empty picture, and what
    // stands in the socket is the sheet's `wing_mind`.
    socket.part = game.item("wing_mind");
    ship->refresh();
    ASSERT_EQ(socket.part, game.item("wing_mind"));
    const auto filled = drawn(room, *ship);
    keep(room, filled, "wingman_socket_fitted");
    EXPECT_EQ(filled, drawn(plain, *ship));
    EXPECT_NE(filled, with);
    const auto fitted = named(*assets, sheets, false, "wing_mind");
    ASSERT_EQ(fitted.w, 80);
    for (int y = 0; y < fitted.h; ++y)
        for (int x = 0; x < fitted.w; ++x)
            if (const auto p = fitted.pixels[static_cast<std::size_t>(y * fitted.w + x)]; p != 0) {
                ASSERT_EQ(filled[static_cast<std::size_t>((wingman->at.y + y) * across +
                                                          wingman->at.x + x)],
                          p);
            }
}
