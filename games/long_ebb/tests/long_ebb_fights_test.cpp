// The fights of The Long Ebb: each fleet's fight opens, its ships are the script's, and the cockpit
// they are drawn in is the game's own.
#include "content/content.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/world.h"
#include "games/common/hooks/game_data.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/space3d/object_renderer.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// The game started to a new game on its chart, and the fights opened from it.
struct fight_game {
    explicit fight_game(const char* saves) : run(fresh_dir(saves)) {}

    /// Starts the game, takes the first talk to its end, and leaves the chart on top.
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
    /// Opens a fight against `species` at `level` and runs `ticks` frames of it; the screen is
    /// null if it does not open.
    games::screens::combat_screen* fight(int species, int level, bool approach, int ticks) {
        auto screen = run.game->make_combat(species, level, approach);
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

/// How many ships of `species` the fight's table holds.
int ships_of(const games::screens::combat_screen& screen, int species) {
    int found = 0;
    const auto& world = screen.world();
    for (int i = 2; i < world.count; ++i)
        if (world.objects[static_cast<std::size_t>(i)].category == 5 &&
            world.objects[static_cast<std::size_t>(i)].owner == species)
            ++found;
    return found;
}

/// Writes the picture now to the file a person names by `variable` (nothing when it is not set).
void preview(games::headless_run& walk, const char* variable) {
    const char* const file = std::getenv(variable);
    if (!file)
        return;
    if (const auto png = formats::encode_png(walk.picture()))
        std::ofstream(file, std::ios::binary)
            .write(reinterpret_cast<const char*>(png->data()),
                   static_cast<std::streamsize>(png->size()));
}

} // namespace

TEST(long_ebb_fights, each_fleet_opens_with_its_ships_in_the_table) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_open");
    ASSERT_TRUE(game.begin());
    struct fleet {
        int species, level, ships;
    };
    for (const auto& f :
         {fleet{2, 0, 2}, fleet{3, 0, 2}, fleet{3, 1, 3}, fleet{4, 0, 2}, fleet{4, 1, 3}}) {
        const auto* const screen = game.fight(f.species, f.level, false, 4);
        ASSERT_NE(screen, nullptr) << f.species << " at level " << f.level << " does not open";
        EXPECT_EQ(ships_of(*screen, f.species), f.ships) << f.species << " at level " << f.level;
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_fights, a_hammers_fight_is_drawn_in_the_cockpit) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_preview");
    ASSERT_TRUE(game.begin());
    const auto* const screen = game.fight(3, 1, false, 30);
    ASSERT_NE(screen, nullptr);
    EXPECT_EQ(game.walk->picture().width, 1920);
    // The ships are meshes drawn over the cockpit's picture: the view is not all black.
    const auto& picture = game.walk->picture();
    int lit = 0;
    for (int y = 40; y < 640; ++y)
        for (int x = 160; x < 1760; ++x) {
            const auto* const at =
                &picture.pixels[(static_cast<std::size_t>(y) * 1920 + static_cast<std::size_t>(x)) *
                                4];
            lit += picture.format == content::pixel_format::rgba8 && (at[0] | at[1] | at[2]) > 40;
        }
    EXPECT_GT(lit, 200) << "the hammer and its sparks are drawn in the view";
    preview(*game.walk, "EBB_FIGHT_PREVIEW");
}

namespace {

/// Destroys every ship of `species` the fight holds, the way a lance that hit them would.
void destroy_fleet(games::screens::combat_screen& screen, int species) {
    auto& world = const_cast<games::combat::world&>(screen.world());
    for (int i = 2; i < world.count; ++i) {
        const auto& o = world.objects[static_cast<std::size_t>(i)];
        if (o.category == 5 && o.owner == species && o.state() != 0)
            world.remove(i);
    }
}

} // namespace

TEST(long_ebb_fights, a_fight_against_the_orrow_or_the_sesh_is_won_by_destroying_the_fleet) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_won");
    ASSERT_TRUE(game.begin());
    for (const int species : {3, 4}) {
        auto* const screen = game.fight(species, 1, false, 20);
        ASSERT_NE(screen, nullptr) << species;
        EXPECT_FALSE(screen->won()) << species << ": not won before a ship is destroyed";
        destroy_fleet(*screen, species);
        game.walk->run_ticks(240);
        EXPECT_TRUE(screen->won()) << species << ": the fleet is gone";
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_fights, the_sesh_run_when_the_first_skiff_is_destroyed) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_flee");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(4, 1, false, 20);
    ASSERT_NE(screen, nullptr);
    auto& world = const_cast<games::combat::world&>(screen->world());
    int first = -1;
    for (int i = 2; i < world.count && first < 0; ++i)
        if (world.objects[static_cast<std::size_t>(i)].owner == 4)
            first = i;
    ASSERT_GE(first, 0);
    world.remove(first);
    game.walk->run_ticks(400);
    EXPECT_TRUE(ships_of(*screen, 4) == 0 || world.phase == 3) << "the rest are gone or retreating";
}

TEST(long_ebb_fights, the_kites_never_fire) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_kites");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, false, 600);
    ASSERT_NE(screen, nullptr);
    const auto& world = screen->world();
    for (int i = 0; i < world.count; ++i) {
        const auto& o = world.objects[static_cast<std::size_t>(i)];
        EXPECT_FALSE(o.category == 1 && o.owner == 2 && o.state() != 0) << "a kite fired";
    }
}

namespace {

/// Where a mesh's bow points in the fight (x across, y ahead at heading 0, z up): the model's nose
/// is along -z of the object space the painter turns by the object's orientation, and the object
/// space is (x, z, -y) of the fight.
std::array<double, 3> bow_of(const games::space3d::trig& trig, const games::combat::object& o) {
    const auto m = games::space3d::object_orientation(
        trig, static_cast<std::uint16_t>(0 - o.heading), o.pitch, o.roll); // (as the view turns it)
    return {-double(m[2][0]), double(m[2][2]), -double(m[2][1])};
}

} // namespace

TEST(long_ebb_fights, every_ship_and_bolt_flies_with_its_bow_along_its_way) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_facing");
    ASSERT_TRUE(game.begin());
    const auto tables = games::space3d::computed_trig_tables();
    const games::space3d::trig trig(tables.tables, tables.octants);
    struct fleet {
        int species, level;
    };
    int judged = 0;
    for (const auto& f : {fleet{2, 1}, fleet{3, 1}, fleet{4, 1}}) {
        const auto* const screen = game.fight(f.species, f.level, false, 1);
        ASSERT_NE(screen, nullptr) << f.species;
        for (int step = 0; step < 160; ++step) {
            const auto& first = screen->world();
            const std::vector<games::combat::object> before(first.objects.begin(),
                                                            first.objects.begin() + first.count);
            game.walk->run_ticks(3);
            const auto& world = screen->world();
            for (int i = 2; i < world.count && i < static_cast<int>(before.size()); ++i) {
                const auto& was = before[static_cast<std::size_t>(i)];
                const auto& now = world.objects[static_cast<std::size_t>(i)];
                if (now.state() != was.state() || now.owner != f.species ||
                    (now.category != 5 && now.category != 2))
                    continue;
                const double go[3] = {double(now.x - was.x), double(now.y - was.y),
                                      double(now.z - was.z)};
                const double far = std::sqrt(go[0] * go[0] + go[1] * go[1] + go[2] * go[2]);
                const auto turned = static_cast<std::int16_t>(now.heading - was.heading);
                // (A ship hardly moving, or turning fast, has no way it is going to tell.)
                if (far < 4 || std::abs(turned) > 0x0600)
                    continue;
                const auto bow = bow_of(trig, now);
                const double length =
                    std::sqrt(bow[0] * bow[0] + bow[1] * bow[1] + bow[2] * bow[2]);
                const double cosine =
                    (bow[0] * go[0] + bow[1] * go[1] + bow[2] * go[2]) / (length * far);
                EXPECT_GT(cosine, 0.5) << "species " << f.species << " object " << i << " category "
                                       << int(now.category) << " at step " << step;
                ++judged;
            }
        }
        game.run.session->screens().pop();
    }
    EXPECT_GT(judged, 20) << "ships moved to be judged";
}

namespace {

/// How many pixels of the view the launched craft looks out of are the rust paint of the tug's hull
/// (red over green over blue, blue under half the red): no star and no kite is that colour.
int rust_in_view(const content::image& picture) {
    int found = 0;
    if (picture.format != content::pixel_format::rgba8)
        return 0;
    // (The scan below assumes a picture of 1920 x 1080: it must at least hold the area scanned.)
    EXPECT_GE(picture.width, 1720);
    EXPECT_GE(picture.height, 600);
    if (picture.width < 1720 || picture.height < 600)
        return 0;
    for (int y = 60; y < 600; ++y)
        for (int x = 200; x < 1720; ++x) {
            const auto* const at = &picture.pixels[(static_cast<std::size_t>(y) *
                                                        static_cast<std::size_t>(picture.width) +
                                                    static_cast<std::size_t>(x)) *
                                                   4];
            found += at[0] > 60 && at[1] * 20 > at[0] * 9 && at[1] * 5 < at[0] * 4 &&
                     at[2] * 20 < at[0] * 9;
        }
    return found;
}

} // namespace

TEST(long_ebb_fights, a_launched_craft_that_looks_back_sees_the_tug) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_tug_seen");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, false, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = const_cast<games::combat::world&>(screen->world());
    ASSERT_EQ(world.objects[0].model, 1) << "the tug is the second of the player's side's models";
    ASSERT_EQ(world.objects[0].heading, 0) << "a fight opens with the tug heading up the field";
    ASSERT_EQ(world.objects[0].pitch, 0);
    // The flown craft is launched: the view goes to it.
    ASSERT_TRUE(press(*game.walk, "key:f"));
    game.walk->run_ticks(8);
    const int craft = world.viewpoint;
    ASSERT_GE(craft, 2) << "the launched craft is flown";
    /// Puts the tug `ahead` units up the field of the craft and counts its paint in the view.
    const auto place_tug = [&](int ahead) {
        const auto& me = world.objects[static_cast<std::size_t>(craft)];
        auto& tug = world.objects[0];
        tug.x = tug.previous_x = me.x;
        tug.y = tug.previous_y = static_cast<std::int16_t>(me.y + ahead);
        tug.z = tug.previous_z = me.z;
        tug.speed = 0;
        game.walk->run_ticks(
            12); // (a frame of the fight has to run for the view to be taken again)
        return rust_in_view(game.walk->picture());
    };
    // (The craft keeps the tug's heading, so the tug put up the field of it is ahead of it.)
    const int ahead = place_tug(900);
    preview(*game.walk, "EBB_TUG_PREVIEW");
    const int astern = place_tug(-2600);
    EXPECT_GT(ahead, astern + 3000) << "the tug's hull fills part of the view when it is ahead";
    EXPECT_LT(astern, 200) << "and none of it when it is astern";
}
