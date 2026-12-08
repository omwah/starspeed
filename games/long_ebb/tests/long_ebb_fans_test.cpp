// The engine room's three vent fans turn: the blades go round under a still guard, with the game's
// clock, and nothing else of the room is drawn any differently for it. EBB_SHOTS names a folder the
// room's pictures with the fans a step further on are written to.
#include "formats/modern/png.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/screens/engine_room.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <set>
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

/// The square a fan's pictures cover.
room_layout::box box_of(const room_layout::fan& fan) {
    return {fan.at.x, fan.at.y, fan.at.x + fan.frames[0].w - 1, fan.at.y + fan.frames[0].h - 1};
}

/// Whether the point is in the disc that fills the fan's square: what of the room turns.
bool in_disc(const room_layout::fan& fan, int x, int y) {
    const double radius = fan.frames[0].w / 2.0;
    const double dx = x + 0.5 - (fan.at.x + radius), dy = y + 0.5 - (fan.at.y + radius);
    return dx * dx + dy * dy <= radius * radius;
}

bool overlap(const room_layout::box& a, const room_layout::box& b) {
    return a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1;
}

/// The room drawn for the ship after `ticks` of the clock, everything else as it is at first.
content::image drawn(const games::screens::engine_room& room,
                     const games::combat::declared_ship& ship, int ticks) {
    auto an = room.start();
    an.fan_ticks = ticks;
    render::indexed_renderer r(room.data().space);
    r.set_palette(0, room.palette().colors);
    room.draw(r, ship, an, -100, -100);
    content::image out;
    out.width = room.data().space.width, out.height = room.data().space.height;
    const auto pixels = r.pixels(0);
    out.pixels.assign(pixels.begin(), pixels.end());
    out.pal = room.palette();
    return out;
}

} // namespace

TEST(long_ebb_fans, the_room_has_three_fans_clear_of_everything_that_is_pointed_at_or_read) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_fans_places");
    ASSERT_TRUE(game.begin());
    const auto* const assets = game.run.game->engine_room_assets();
    ASSERT_NE(assets, nullptr);
    ASSERT_EQ(assets->fans.size(), 3u);
    ASSERT_NE(assets->fan_sheet, nullptr);
    std::set<std::pair<int, int>> paces;
    for (const auto& fan : assets->fans) {
        const auto box = box_of(fan);
        EXPECT_GE(box.x0, 0);
        EXPECT_GE(box.y0, 0);
        EXPECT_LT(box.x1, assets->space.width);
        // It is over the machines, clear of the console's bed where the tip is written.
        EXPECT_LT(box.y1, assets->tip.y);
        for (const auto& frame : fan.frames) {
            EXPECT_EQ(frame.w, fan.frames[0].w);
            EXPECT_EQ(frame.h, frame.w) << "a fan's pictures are squares of one size";
            EXPECT_LE(frame.x + frame.w, assets->fan_sheet->width);
            EXPECT_LE(frame.y + frame.h, assets->fan_sheet->height);
        }
        // No socket, part, light, cell of the rack, arrow or button is under it.
        for (const auto& group : assets->picks)
            for (const auto& pick : group)
                EXPECT_FALSE(overlap(box, pick.area));
        for (const auto& place : assets->board)
            EXPECT_FALSE(
                overlap(box, {place.at.x - 16, place.at.y - 16, place.at.x + 95, place.at.y + 95}));
        for (const auto& light : assets->lights.places)
            EXPECT_FALSE(overlap(box, {light.x, light.y, light.x + 31, light.y + 31}));
        for (const auto& cell : assets->rack.cells)
            EXPECT_FALSE(overlap(box, cell));
        EXPECT_FALSE(overlap(box, assets->rack.up));
        EXPECT_FALSE(overlap(box, assets->rack.down));
        EXPECT_FALSE(overlap(box, assets->refit.area));
        paces.insert({static_cast<int>(fan.frames.size()) * fan.hold, fan.start});
        // An easy pace: a blade takes the place of the next (a fifth of a turn) in a quarter to
        // half a second of the clock's 70 ticks, in steps short enough to look smooth.
        const int ticks = static_cast<int>(fan.frames.size()) * fan.hold;
        EXPECT_GE(ticks, 17);
        EXPECT_LE(ticks, 35);
        EXPECT_LE(fan.hold, 2);
        EXPECT_GE(fan.frames.size(), 8u);
    }
    EXPECT_EQ(paces.size(), 3u) << "no two fans are in step";
}

TEST(long_ebb_fans, the_blades_turn_under_a_still_guard_and_the_room_round_them_is_as_it_was) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_fans_turning");
    ASSERT_TRUE(game.begin());
    const auto* const assets = game.run.game->engine_room_assets();
    ASSERT_NE(assets, nullptr);
    ASSERT_FALSE(assets->fans.empty());
    const auto* const ship =
        games::common::campaign_view_adapter(*game.run.game).player_model().declared();
    ASSERT_NE(ship, nullptr);
    const games::screens::engine_room room(*assets);
    auto bare = *assets;
    bare.fans.clear();
    bare.pictures.fans.clear();
    bare.fan_sheet.reset();
    const games::screens::engine_room still(bare);
    const auto without = drawn(still, *ship, 0);
    const int across = without.width;
    int longest = 1;
    for (const auto& fan : assets->fans)
        longest = std::max(longest, static_cast<int>(fan.frames.size()) * fan.hold);
    std::vector<content::image> frames;
    for (int ticks = 0; ticks < longest; ++ticks)
        frames.push_back(drawn(room, *ship, ticks));
    for (const int at : {0, 2, 4, 6, 8, 10})
        keep(frames[static_cast<std::size_t>(std::min(at, longest - 1))],
             "engine_room_fans_" + std::to_string(at));
    // Outside the fans' discs every picture is the room without fans, to the pixel.
    for (std::size_t t = 0; t < frames.size(); ++t) {
        ASSERT_EQ(frames[t].pixels.size(), without.pixels.size());
        std::size_t outside = 0;
        for (int y = 0; y < without.height; ++y)
            for (int x = 0; x < across; ++x) {
                const auto i = static_cast<std::size_t>(y * across + x);
                if (frames[t].pixels[i] != without.pixels[i] &&
                    std::ranges::none_of(assets->fans, [&](const room_layout::fan& fan) {
                        return in_disc(fan, x, y);
                    }))
                    ++outside;
            }
        EXPECT_EQ(outside, 0u) << "after " << t << " ticks";
    }
    for (std::size_t f = 0; f < assets->fans.size(); ++f) {
        const auto& fan = assets->fans[f];
        const auto box = box_of(fan);
        const int side = fan.frames[0].w, count = static_cast<int>(fan.frames.size());
        const auto pixel = [&](int ticks, int x, int y) {
            return frames[static_cast<std::size_t>(ticks)]
                .pixels[static_cast<std::size_t>((box.y0 + y) * across + box.x0 + x)];
        };
        // Every picture differs from the one before it, by a good part of the blades and not by
        // the whole disc: the blades move a step, the hub and the guard's ring stand.
        for (int k = 0; k < count; ++k) {
            const int now = k * fan.hold, next = ((k + 1) % count) * fan.hold;
            int moved = 0, in_all = 0;
            for (int y = 0; y < side; ++y)
                for (int x = 0; x < side; ++x)
                    if (in_disc(fan, box.x0 + x, box.y0 + y)) {
                        ++in_all;
                        moved += pixel(now, x, y) != pixel(next, x, y);
                    }
            EXPECT_GT(moved, in_all / 12) << "fan " << f << " picture " << k;
            EXPECT_LT(moved, in_all * 3 / 4) << "fan " << f << " picture " << k;
            // (A picture is held for the fan's ticks.)
            for (int held = 1; held < fan.hold; ++held)
                for (int y = 0; y < side; y += 3)
                    for (int x = 0; x < side; x += 3)
                        ASSERT_EQ(pixel(now, x, y), pixel(now + held, x, y));
        }
        // The hub, in the middle, is never anything but its brass: the same few colours in
        // every picture, and most of its pixels the very same.
        int hub_same = 0, hub_all = 0;
        for (int y = side / 2 - side / 10; y < side / 2 + side / 10; ++y)
            for (int x = side / 2 - side / 10; x < side / 2 + side / 10; ++x) {
                ++hub_all;
                bool same = true;
                for (int k = 1; k < count; ++k)
                    same = same && pixel(k * fan.hold, x, y) == pixel(0, x, y);
                hub_same += same;
            }
        EXPECT_GT(hub_same, hub_all / 2) << "fan " << f;
    }
}

TEST(long_ebb_fans, the_fans_turn_in_the_room_a_player_opens) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_fans_played");
    ASSERT_TRUE(game.begin());
    auto opened = game.run.game->make_named("engine_room", {});
    ASSERT_NE(opened, nullptr);
    game.run.session->screens().push(std::move(opened));
    game.walk->run_ticks(3);
    const auto* const assets = game.run.game->engine_room_assets();
    ASSERT_NE(assets, nullptr);
    const content::image first = game.walk->picture();
    const auto bytes = first.pixels.size() / (static_cast<std::size_t>(first.width) *
                                              static_cast<std::size_t>(first.height));
    for (std::size_t f = 0; f < assets->fans.size(); ++f) {
        const auto& fan = assets->fans[f];
        game.walk->run_ticks(fan.hold);
        const auto& next = game.walk->picture();
        int moved = 0;
        const auto box = box_of(fan);
        for (int y = box.y0; y <= box.y1; ++y)
            for (int x = box.x0; x <= box.x1; ++x) {
                const auto i =
                    (static_cast<std::size_t>(y) * static_cast<std::size_t>(first.width) +
                     static_cast<std::size_t>(x)) *
                    bytes;
                moved += !std::equal(first.pixels.begin() + static_cast<std::ptrdiff_t>(i),
                                     first.pixels.begin() + static_cast<std::ptrdiff_t>(i + bytes),
                                     next.pixels.begin() + static_cast<std::ptrdiff_t>(i));
            }
        EXPECT_GT(moved, 100) << "fan " << f;
    }
}
