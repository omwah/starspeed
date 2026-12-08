// Each socket of the engine room is outlined in the colour of the one kind of part it is for: coil
// and bell by turns round the drive, fore and aft screen by turns round the screens, three
// emitters and then three lenses along the lance, four cells, and four colours round the eyes.
// Only the outline is coloured: the room inside and outside the bands is drawn as it was.
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/screens/engine_room.h"
#include "games/long_ebb/tests/long_ebb_play.h"
#include "render/indexed_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <map>
#include <set>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using room_layout = games::screens::engine_room_layout;

/// The darkest grey, which the bands' two edge lines are drawn in.
constexpr int black = 1;
/// The room's own marks: the pointer's yellow, the green of a part chosen and the red of harm.
constexpr int mark = 224, chosen = 212, harm = 220;

/// The picture of the second sheet an outline is.
content::image cut_of(const games::screens::engine_room::assets& a, int picture) {
    const auto& c = a.cuts_b[static_cast<std::size_t>(picture)];
    content::image out;
    out.width = c.w, out.height = c.h;
    for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x)
            out.pixels.push_back(a.sheet_b->pixels[static_cast<std::size_t>(
                (c.y + y) * a.sheet_b->width + c.x + x)]);
    return out;
}

/// The colour an outline is in: the entry most of its band has.
int colour_of(const content::image& outline) {
    std::map<int, int> count;
    for (const auto p : outline.pixels)
        if (p != 0 && p != black)
            ++count[p];
    int best = 0;
    for (const auto& [entry, n] : count)
        if (n > count[best])
            best = entry;
    return best;
}

std::vector<std::uint8_t> drawn(const games::screens::engine_room& room,
                                const games::combat::declared_ship& ship) {
    auto an = room.start();
    render::indexed_renderer r(room.data().space);
    r.set_palette(0, room.palette().colors);
    room.draw(r, ship, an, -100, -100);
    const auto pixels = r.pixels(0);
    return {pixels.begin(), pixels.end()};
}

} // namespace

TEST(long_ebb_outlines, every_socket_is_outlined_in_the_colour_of_its_kind_of_part) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_outlines_colours");
    ASSERT_TRUE(game.begin());
    const auto* const assets = game.run.game->engine_room_assets();
    ASSERT_NE(assets, nullptr);
    // The outline of each socket, bay by bay.
    std::map<int, std::vector<int>> bays;
    for (const auto& place : assets->board) {
        ASSERT_GE(place.outline, 0) << "group " << place.group << " slot " << place.slot;
        auto& bay = bays[place.group];
        if (static_cast<int>(bay.size()) <= place.slot)
            bay.resize(static_cast<std::size_t>(place.slot) + 1, -1);
        bay[static_cast<std::size_t>(place.slot)] = place.outline;
        // It is set about the middle of the socket's well, which is where the socket is picked.
        const auto& c = assets->cuts_b[static_cast<std::size_t>(place.outline)];
        const auto& pick = assets->picks[static_cast<std::size_t>(place.group)]
                                        [static_cast<std::size_t>(place.slot)]
                                            .area;
        EXPECT_NEAR(place.outline_at.x + c.w / 2.0, (pick.x0 + pick.x1 + 1) / 2.0, 1.0);
        EXPECT_NEAR(place.outline_at.y + c.h / 2.0, (pick.y0 + pick.y1 + 1) / 2.0, 1.0);
        // And is a band round the well: clear over all of the well and of the part's picture
        // but its corners, so that it is the socket's rim that is coloured and nothing in it.
        const auto picture = cut_of(*assets, place.outline);
        const int reach = (pick.x1 - pick.x0 + 1) / 2;
        int band = 0;
        for (int y = 0; y < c.h; ++y)
            for (int x = 0; x < c.w; ++x) {
                const double dx = x + 0.5 - c.w / 2.0, dy = y + 0.5 - c.h / 2.0;
                const bool in_well = std::max(std::abs(dx), std::abs(dy)) < reach &&
                                     std::hypot(dx, dy) < reach + 1.5;
                const auto p = picture.pixels[static_cast<std::size_t>(y * c.w + x)];
                if (in_well)
                    ASSERT_EQ(p, 0) << "group " << place.group << " slot " << place.slot;
                band += p != 0;
            }
        EXPECT_GT(band, 1200);
    }
    ASSERT_EQ(bays.size(), 5u);
    const auto& drive = bays[0];
    const auto& lance = bays[1];
    const auto& screens = bays[2];
    const auto& power = bays[3];
    const auto& eyes = bays[4];
    ASSERT_EQ(drive.size(), 8u);
    ASSERT_EQ(lance.size(), 6u);
    ASSERT_EQ(screens.size(), 6u);
    ASSERT_EQ(power.size(), 4u);
    ASSERT_EQ(eyes.size(), 4u);
    // Coil and bell by turns, fore and aft by turns; three emitters, then three lenses; four cells.
    for (std::size_t k = 0; k < 8; ++k)
        EXPECT_EQ(drive[k], drive[k % 2]);
    EXPECT_NE(drive[0], drive[1]);
    for (std::size_t k = 0; k < 6; ++k) {
        EXPECT_EQ(screens[k], screens[k % 2]);
        EXPECT_EQ(lance[k], lance[k < 3 ? 0 : 3]);
    }
    EXPECT_NE(screens[0], screens[1]);
    EXPECT_NE(lance[0], lance[3]);
    for (std::size_t k = 0; k < 4; ++k)
        EXPECT_EQ(power[k], power[0]);
    // Eleven kinds in all have an outline, each in a colour of its own that is none of the
    // room's marks; nine of them are on the board until the eyes take the two minds.
    std::set<int> used;
    for (const auto& [group, bay] : bays)
        used.insert(bay.begin(), bay.end());
    EXPECT_EQ(used.size(), 2u + 2u + 2u + 1u + std::set<int>(eyes.begin(), eyes.end()).size());
    EXPECT_EQ(std::set<int>(eyes.begin(), eyes.end()).size(), 4u) << "four kinds round the eyes";
    std::set<int> colours;
    const auto sheet = json_of("pictures/sheets.cuts.json").at("sheets").at("room_marks");
    const auto order = sheet.at("order").get<std::vector<std::string>>();
    int outlines = 0;
    for (std::size_t i = 0; i < order.size(); ++i) {
        if (order[i].rfind("outline.", 0) != 0)
            continue;
        ++outlines;
        const auto picture = cut_of(*assets, static_cast<int>(i));
        const int colour = colour_of(picture);
        EXPECT_TRUE(colours.insert(colour).second) << order[i] << " has another kind's colour";
        // (A band is one ramp's colours, lit and shaded a step or two, between its dark lines,
        // and none of it is an entry the room marks things with.)
        for (const auto p : picture.pixels)
            if (p != 0 && p != black) {
                EXPECT_LE(std::abs(static_cast<int>(p) - colour), 2) << order[i];
                for (const int taken : {mark, chosen, harm})
                    EXPECT_NE(p, taken) << order[i];
            }
    }
    EXPECT_EQ(outlines, 11);
}

TEST(long_ebb_outlines, only_the_bands_round_the_sockets_are_coloured) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_outlines_drawn");
    ASSERT_TRUE(game.begin());
    const auto* const assets = game.run.game->engine_room_assets();
    ASSERT_NE(assets, nullptr);
    const auto* const ship =
        games::common::campaign_view_adapter(*game.run.game).player_model().declared();
    ASSERT_NE(ship, nullptr);
    auto bare = *assets;
    for (auto& place : bare.board)
        place.outline = -1;
    const games::screens::engine_room room(*assets), plain(bare);
    const auto with = drawn(room, *ship), without = drawn(plain, *ship);
    ASSERT_EQ(with.size(), without.size());
    const int across = assets->space.width;
    std::size_t changed = 0;
    for (std::size_t i = 0; i < with.size(); ++i) {
        if (with[i] == without[i])
            continue;
        ++changed;
        const int x = static_cast<int>(i) % across, y = static_cast<int>(i) / across;
        // A pixel that differs is in some socket's band: in its outline's square, outside its
        // well; so no part, seat, lamp, cell of the rack or word is drawn any differently.
        bool in_a_band = false;
        for (const auto& place : assets->board) {
            const auto& c = assets->cuts_b[static_cast<std::size_t>(place.outline)];
            const double dx = x + 0.5 - (place.outline_at.x + c.w / 2.0),
                         dy = y + 0.5 - (place.outline_at.y + c.h / 2.0);
            const double far = std::max(std::abs(dx), std::abs(dy));
            in_a_band = in_a_band || (far <= c.w / 2.0 && (far > 42 || std::hypot(dx, dy) > 43.5));
        }
        ASSERT_TRUE(in_a_band) << x << ", " << y;
        for (const auto& cell : assets->rack.cells)
            ASSERT_FALSE(x >= cell.x0 && x <= cell.x1 && y >= cell.y0 && y <= cell.y1);
    }
    EXPECT_GT(changed, assets->board.size() * 1000) << "every socket has its band";
}
