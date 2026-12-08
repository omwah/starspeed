// The engine room's gauge of the hull, in its bed under the cell bank: lamps and a number from 100
// down to 0, a warning at 30 and under, and nothing else of the room drawn differently for it.
// EBB_SHOTS names a folder the gauge at 100, 60, 30 and 0 is written to, alone and in the room.
#include "formats/modern/png.h"
#include "games/common/campaign/campaign_view_adapter.h"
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
using room_layout = games::screens::engine_room_layout;

void keep(const content::image& image, const std::string& name) {
    const char* const folder = std::getenv("EBB_SHOTS");
    if (!folder)
        return;
    if (const auto png = formats::encode_png(image)) {
        std::ofstream out(std::filesystem::path(folder) / (name + ".png"), std::ios::binary);
        out.write(reinterpret_cast<const char*>(png->data()),
                  static_cast<std::streamsize>(png->size()));
    }
}

bool overlap(const room_layout::box& a, const room_layout::box& b) {
    return a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1;
}

content::image drawn(const games::screens::engine_room& room,
                     const games::combat::declared_ship& ship, int hull, int x = -100,
                     int y = -100) {
    auto an = room.start();
    an.hull = hull;
    render::indexed_renderer r(room.data().space);
    r.set_palette(0, room.palette().colors);
    room.draw(r, ship, an, x, y);
    content::image out;
    out.width = room.data().space.width, out.height = room.data().space.height;
    const auto pixels = r.pixels(0);
    out.pixels.assign(pixels.begin(), pixels.end());
    out.pal = room.palette();
    return out;
}

/// A part of a picture: `w` x `h` from (`x`, `y`).
content::image part(const content::image& from, int x, int y, int w, int h) {
    content::image out;
    out.width = w, out.height = h, out.pal = from.pal;
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i)
            out.pixels.push_back(
                from.pixels[static_cast<std::size_t>((y + j) * from.width + x + i)]);
    return out;
}

} // namespace

TEST(long_ebb_hull_gauge,
     the_gauge_reads_from_whole_to_nothing_and_the_room_round_it_is_as_it_was) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_gauge");
    ASSERT_TRUE(game.begin());
    const auto* const assets = game.run.game->engine_room_assets();
    ASSERT_NE(assets, nullptr);
    ASSERT_TRUE(assets->hull.present);
    const auto& h = assets->hull;
    // It is clear of everything else that is pointed at or read, and of the fans.
    for (const auto& group : assets->picks)
        for (const auto& pick : group)
            EXPECT_FALSE(overlap(h.area, pick.area));
    for (const auto& place : assets->board)
        EXPECT_FALSE(overlap(h.area, {place.outline_at.x, place.outline_at.y,
                                      place.outline_at.x + 103, place.outline_at.y + 103}));
    for (const auto& cell : assets->rack.cells)
        EXPECT_FALSE(overlap(h.area, cell));
    for (const auto& fan : assets->fans)
        EXPECT_FALSE(overlap(
            h.area, {fan.at.x, fan.at.y, fan.at.x + fan.frames[0].w, fan.at.y + fan.frames[0].h}));
    EXPECT_FALSE(overlap(h.area, assets->refit.area));
    EXPECT_LT(h.area.y1, assets->tip.y);
    // The lamps and the number are inside its box, the number as wide as "100%" at most.
    EXPECT_GT(h.bar.x0, h.area.x0 + 2);
    EXPECT_LT(h.bar.x1, h.area.x1 - 2);
    EXPECT_GT(h.number.y, h.bar.y1);
    render::indexed_renderer measure;
    EXPECT_LT(measure.text_width(assets->font, "100%"), h.area.x1 - h.area.x0 - 8);
    EXPECT_LT(h.number.y + assets->font.units(assets->font.rows()), h.area.y1 - 1);
    // The backdrop has a dark bed there for it.
    int dark = 0, all = 0;
    for (int y = h.area.y0; y <= h.area.y1; ++y)
        for (int x = h.area.x0; x <= h.area.x1; ++x, ++all)
            dark += assets->backdrop
                        ->pixels[static_cast<std::size_t>(y * assets->backdrop->width + x)] == 1;
    EXPECT_EQ(dark, all);

    const auto* const ship =
        games::common::campaign_view_adapter(*game.run.game).player_model().declared();
    ASSERT_NE(ship, nullptr);
    auto bare = *assets;
    bare.hull = {};
    const games::screens::engine_room room(*assets), plain(bare);
    const auto without = drawn(plain, *ship, 100);
    const int across = without.width;
    const int wide = h.area.x1 - h.area.x0 + 1, tall = h.area.y1 - h.area.y0 + 1;
    content::image strip;
    strip.width = 4 * (wide + 24), strip.height = tall + 24, strip.pal = without.pal;
    strip.pixels.assign(static_cast<std::size_t>(strip.width * strip.height), 1);
    int column = 0;
    std::vector<content::image> shown;
    for (const int value : {100, 60, 30, 0}) {
        const auto now = drawn(room, *ship, value);
        keep(now, "engine_room_hull_" + std::to_string(value));
        // Outside its box the room is the room without a gauge, to the pixel.
        std::size_t outside = 0;
        for (int y = 0; y < without.height; ++y)
            for (int x = 0; x < across; ++x)
                if (x < h.area.x0 || x > h.area.x1 || y < h.area.y0 || y > h.area.y1)
                    outside += now.pixels[static_cast<std::size_t>(y * across + x)] !=
                               without.pixels[static_cast<std::size_t>(y * across + x)];
        EXPECT_EQ(outside, 0u) << value;
        // The lamps: a tenth of a hundred each, green while the hull is sound and red at 30 and
        // under; none at nothing.
        const int each = (h.bar.x1 - h.bar.x0 + 1 - h.gap * 9) / 10;
        for (int i = 0; i < 10; ++i) {
            const auto p = now.pixels[static_cast<std::size_t>((h.bar.y0 + 4) * across + h.bar.x0 +
                                                               i * (each + h.gap) + each / 2)];
            EXPECT_EQ(p, i * 10 < value ? (value <= 30 ? h.warn : h.fill) : h.dim)
                << "lamp " << i << " at " << value;
        }
        const auto gauge = part(now, h.area.x0 - 12, h.area.y0 - 12, wide + 24, tall + 24);
        for (int y = 0; y < gauge.height; ++y)
            for (int x = 0; x < gauge.width; ++x)
                strip.pixels[static_cast<std::size_t>(y * strip.width + column * gauge.width + x)] =
                    gauge.pixels[static_cast<std::size_t>(y * gauge.width + x)];
        ++column;
        shown.push_back(part(now, h.area.x0, h.area.y0, wide, tall));
    }
    keep(strip, "engine_room_hull_strip");
    // Each reading is told from the next at a glance: by a good many pixels of its box.
    for (std::size_t i = 0; i + 1 < shown.size(); ++i) {
        int differ = 0;
        for (std::size_t k = 0; k < shown[i].pixels.size(); ++k)
            differ += shown[i].pixels[k] != shown[i + 1].pixels[k];
        EXPECT_GT(differ, 700) << i;
    }
    // Pointed at, its frame is the pointer's colour.
    const auto pointed =
        drawn(room, *ship, 60, (h.area.x0 + h.area.x1) / 2, (h.area.y0 + h.area.y1) / 2);
    EXPECT_EQ(pointed.pixels[static_cast<std::size_t>(h.area.y0 * across + h.area.x0 + 20)],
              h.point);
    keep(part(pointed, h.area.x0 - 12, h.area.y0 - 12, wide + 24, tall + 24),
         "engine_room_hull_pointed");
}

TEST(long_ebb_hull_gauge, the_room_a_player_opens_shows_a_whole_hull_until_the_game_says) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_hull_gauge_played");
    ASSERT_TRUE(game.begin());
    auto opened = game.run.game->make_named("engine_room", {});
    ASSERT_NE(opened, nullptr);
    auto* const screen = dynamic_cast<games::screens::engine_room_screen*>(opened.get());
    ASSERT_NE(screen, nullptr);
    game.run.session->screens().push(std::move(opened));
    game.walk->run_ticks(3);
    const auto& h = screen->room().data().hull;
    const auto lamp = [&](int i) {
        const auto& picture = game.walk->picture();
        const auto bytes = picture.pixels.size() / (static_cast<std::size_t>(picture.width) *
                                                    static_cast<std::size_t>(picture.height));
        const int each = (h.bar.x1 - h.bar.x0 + 1 - h.gap * 9) / 10;
        const auto at =
            (static_cast<std::size_t>(h.bar.y0 + 4) * static_cast<std::size_t>(picture.width) +
             static_cast<std::size_t>(h.bar.x0 + i * (each + h.gap) + each / 2)) *
            bytes;
        return std::vector<std::uint8_t>(picture.pixels.begin() + static_cast<std::ptrdiff_t>(at),
                                         picture.pixels.begin() +
                                             static_cast<std::ptrdiff_t>(at + bytes));
    };
    const auto lit = lamp(0);
    EXPECT_EQ(lamp(9), lit) << "all ten lamps are lit";
    // Told a number, it shows it.
    screen->set_hull([] { return 40; });
    game.walk->run_ticks(2);
    EXPECT_EQ(lamp(3), lit);
    EXPECT_NE(lamp(4), lit);
}
