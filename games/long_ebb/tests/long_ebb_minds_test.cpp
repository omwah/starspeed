// The pictures of the two minds, the gunner (crosshairs) and the wingman (the hornet's shape), are
// on the engine room's sheets in every state the room shows a part in: fitted on the eyes' seat,
// loose in the rack, broken, and as the dim shape of an empty socket.
#include "games/common/screens/engine_room.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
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
        EXPECT_GT(ghost.drawn(), 300) << mind;
        EXPECT_LT(ghost.drawn(), 2000) << mind;
        EXPECT_EQ(ghost.of(17, 32), ghost.drawn()) << mind;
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
