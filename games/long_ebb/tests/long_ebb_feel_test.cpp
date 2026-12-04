// How the fights of The Long Ebb feel: a craft the tug launches clears the tug and is not
// destroyed by it, the tug rebounds from what it runs into, and the ships are seen from far off.
#include "content/content.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/world.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The game started to a new game on its chart, and fights opened from it.
struct feel_game {
    explicit feel_game(const char* saves) : run(fresh_dir(saves)) {}

    /// Starts the game, takes the first talk to its end and leaves the chart on top.
    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk))
            return ::testing::AssertionFailure() << "the title does not end";
        if (!press(*walk, "key:return") || walk->screen_name() != "talk" ||
            !leave_the_talk(*walk, *run.session) || walk->screen_name() != "chart")
            return ::testing::AssertionFailure() << "a new game does not open the chart";
        return ::testing::AssertionSuccess();
    }

    /// Opens a fight against `species` at `level` and runs `ticks` frames of it.
    games::screens::combat_screen* fight(int species, int level, int ticks) {
        auto screen = run.game->make_combat(species, level, false);
        auto* const combat = dynamic_cast<games::screens::combat_screen*>(screen.get());
        if (!combat)
            return nullptr;
        run.session->screens().push(std::move(screen));
        walk->run_ticks(static_cast<std::uint64_t>(ticks));
        return combat;
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
};

/// The distance between two objects' centres.
double apart(const games::combat::object& a, const games::combat::object& b) {
    return std::hypot(std::hypot(a.x - b.x, a.y - b.y), a.z - b.z);
}

/// Writes the picture, shrunk to half its size (960 x 540), as `<EBB_FEEL_SHOTS>/<name>.png`
/// (nothing when the variable is not set).
void shot(games::headless_run& walk, const std::string& name) {
    const char* const dir = std::getenv("EBB_FEEL_SHOTS");
    if (!dir)
        return;
    const auto& big = walk.picture();
    if (big.format != content::pixel_format::rgba8)
        return;
    content::image small;
    small.width = big.width / 2, small.height = big.height / 2;
    small.format = content::pixel_format::rgba8;
    small.pixels.resize(static_cast<std::size_t>(small.width) * small.height * 4);
    for (int y = 0; y < small.height; ++y)
        for (int x = 0; x < small.width; ++x)
            for (int c = 0; c < 4; ++c) {
                int sum = 0;
                for (int k = 0; k < 4; ++k)
                    sum += big.pixels[(static_cast<std::size_t>(2 * y + k / 2) * big.width +
                                       static_cast<std::size_t>(2 * x + k % 2)) *
                                          4 +
                                      static_cast<std::size_t>(c)];
                small.pixels[(static_cast<std::size_t>(y) * small.width + x) * 4 +
                             static_cast<std::size_t>(c)] = static_cast<std::uint8_t>(sum / 4);
            }
    if (const auto png = formats::encode_png(small))
        std::ofstream(std::string(dir) + "/" + name + ".png", std::ios::binary)
            .write(reinterpret_cast<const char*>(png->data()),
                   static_cast<std::streamsize>(png->size()));
}

/// How many pixels of the cockpit's view are lit (the view is black but for stars and ships; a
/// star is a pixel or four).
int ship_pixels(const content::image& picture) {
    int lit = 0;
    if (picture.format != content::pixel_format::rgba8)
        return 0;
    for (int y = 30; y < 640; ++y)
        for (int x = 140; x < 1780; ++x) {
            const auto* const at = &picture.pixels[(static_cast<std::size_t>(y) * picture.width +
                                                    static_cast<std::size_t>(x)) *
                                                   4];
            lit += (at[0] | at[1] | at[2]) > 40;
        }
    return lit;
}

/// Puts the ship at `i` `distance` units from the tug at `degrees` to the right of its heading,
/// nose to the tug, and holds the tug still.
void place_ship(games::combat::world& world, int i, double distance, double degrees) {
    auto& o = world.objects[static_cast<std::size_t>(i)];
    const double a = degrees * std::acos(-1.0) / 180;
    o.x = o.previous_x = static_cast<std::int16_t>(std::lround(distance * std::sin(a)));
    o.y = o.previous_y = static_cast<std::int16_t>(std::lround(distance * std::cos(a)));
    o.z = o.previous_z = 0;
    o.heading = static_cast<std::uint16_t>(0x8000 + std::lround(degrees / 360 * 65536));
    o.speed = 0;
}

} // namespace

TEST(long_ebb_feel, pictures_of_a_ship_off_the_view_axis) {
    SKIP_WITHOUT_LARGE_FILES();
    feel_game game("starspeed_long_ebb_feel_edge");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(3, 1, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = const_cast<games::combat::world&>(screen->world());
    int hammer = -1;
    for (int i = 2; i < world.count; ++i)
        if (world.objects[static_cast<std::size_t>(i)].category == 5) {
            if (hammer < 0)
                hammer = i;
            else
                world.remove(i);
        }
    ASSERT_GE(hammer, 0);
    const std::string tag = std::getenv("EBB_FEEL_TAG") ? std::getenv("EBB_FEEL_TAG") : "edge";
    for (const int degrees : {0, 20, 40})
        for (const int distance : {2500, 6000}) {
            place_ship(world, hammer, distance, degrees);
            world.objects[0].speed = 0;
            game.walk->run_ticks(1);
            place_ship(world, hammer, distance, degrees);
            game.walk->run_ticks(1);
            shot(*game.walk, tag + "_" + std::to_string(distance) + "_" + std::to_string(degrees));
            // (Out to 40 degrees the ship is in the view, drawn in more than a few specks.)
            EXPECT_GT(ship_pixels(game.walk->picture()), 300)
                << distance << " units, " << degrees << " degrees";
        }
}
