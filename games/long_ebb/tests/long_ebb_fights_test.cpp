// The fights of The Long Ebb: each fleet's fight opens, its ships are the script's, and the cockpit
// they are drawn in is the game's own.
#include "content/content.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/fleet_ships.h"
#include "games/common/hooks/game_data.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/space3d/view.h"
#include "games/long_ebb/tests/long_ebb_pilot.h"
#include "games/long_ebb/tests/long_ebb_run.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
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
        if (!new_game(*walk) || walk->screen_name() != "room.bridge" ||
            !leave_the_first_talk(*walk, *run.session, *run.game))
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
    const auto& sim = screen.sim();
    for (int i = 2; i < sim.count(); ++i)
        if (sim.at(i).category == 5 && sim.at(i).owner == species)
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
    auto& world = wide_world_of(screen);
    for (int i = 2; i < world.count; ++i) {
        const auto& o = world.bodies[static_cast<std::size_t>(i)];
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
    auto& world = wide_world_of(*screen);
    int first = -1;
    for (int i = 2; i < world.count && first < 0; ++i)
        if (world.bodies[static_cast<std::size_t>(i)].owner == 4)
            first = i;
    ASSERT_GE(first, 0);
    world.remove(first);
    game.walk->run_ticks(400);
    EXPECT_TRUE(ships_of(*screen, 4) == 0 || screen->sim().status().phase == 3)
        << "the rest are gone or retreating";
}

TEST(long_ebb_fights, the_sesh_run_ends_the_fight_at_the_fast_setting) {
    SKIP_WITHOUT_LARGE_FILES();
    // At the fast setting of the ships' speed (`ship_speed_percent` 1150, which the game does not
    // ship with) the skiffs are so fast that when the first is destroyed the rest are out of the
    // fight within seconds: the fight is left, whole, before the 400 ticks are out.
    fight_game game("starspeed_long_ebb_fights_flee_fast");
    at_the_fast_ship_speed(game.run);
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(game.run.host->data().fight_world.ship_speed_percent, fast_ship_speed);
    auto* const screen = game.fight(4, 1, false, 20);
    ASSERT_NE(screen, nullptr);
    const auto watching = screen->watch();
    auto& world = wide_world_of(*screen);
    int first = -1;
    for (int i = 2; i < world.count && first < 0; ++i)
        if (world.bodies[static_cast<std::size_t>(i)].owner == 4)
            first = i;
    ASSERT_GE(first, 0);
    world.remove(first);
    bool left = false;
    for (int step = 0; step < 100 && !left; ++step) {
        game.walk->run_ticks(4);
        left = watching.lock() == nullptr;
        if (!left)
            left = ships_of(*screen, 4) == 0 || screen->sim().status().phase == 3;
    }
    EXPECT_TRUE(left) << "the rest are gone or retreating, or the fight is over";
}

TEST(long_ebb_fights, the_kites_never_fire) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_kites");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, false, 600);
    ASSERT_NE(screen, nullptr);
    const auto& sim = screen->sim();
    for (int i = 0; i < sim.count(); ++i) {
        const auto o = sim.at(i);
        EXPECT_FALSE(o.category == 1 && o.owner == 2 && o.state() != 0) << "a kite fired";
    }
}

namespace {

/// Where a mesh's bow points in the fight (x across, y ahead at heading 0, z up): the model's nose
/// is along -z of the object space the painter turns by the object's orientation, and the object
/// space is (x, z, -y) of the fight.
std::array<double, 3> bow_of(const games::space3d::trig& trig, const games::combat::sim_object& o) {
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
            const auto& sim = screen->sim();
            std::vector<games::combat::sim_object> before;
            for (int i = 0; i < sim.count(); ++i)
                before.push_back(sim.at(i));
            game.walk->run_ticks(3);
            for (int i = 2; i < sim.count() && i < static_cast<int>(before.size()); ++i) {
                const auto& was = before[static_cast<std::size_t>(i)];
                const auto now = sim.at(i);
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
    auto& world = wide_world_of(*screen);
    ASSERT_EQ(screen->sim().at(0).model, 1)
        << "the tug is the second of the player's side's models";
    ASSERT_EQ(screen->sim().at(0).heading, 0) << "a fight opens with the tug heading up the field";
    ASSERT_EQ(screen->sim().at(0).pitch, 0);
    // The flown craft is launched: the view goes to it.
    ASSERT_TRUE(press(*game.walk, "key:h"));
    game.walk->run_ticks(8);
    const int craft = world.viewpoint;
    ASSERT_GE(craft, 2) << "the launched craft is flown";
    /// Puts the tug `ahead` units up the field of the craft and counts its paint in the view.
    const auto place_tug = [&](int ahead) {
        const auto me = screen->sim().at(craft);
        put_body(world, 0, me.x, me.y + ahead, me.z);
        world.bodies[0].speed = 0;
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

namespace {

/// A box of the game's collision tables: its corner and size, in the fight's units.
struct unit_box {
    std::array<int, 3> from{}, size{};
};

/// The boxes of the player's model `number` in the game's own `content/hit_boxes.json`.
std::vector<unit_box> player_boxes(int number) {
    std::ifstream in(game_dir + "/content/hit_boxes.json");
    const auto tables = nlohmann::json::parse(in);
    std::vector<unit_box> boxes;
    for (const auto& b : tables.at("player").at(static_cast<std::size_t>(number))) {
        unit_box box;
        for (std::size_t i = 0; i < 3; ++i) {
            box.from[i] = b.at("from").at(i).get<int>();
            box.size[i] = b.at("size").at(i).get<int>();
        }
        boxes.push_back(box);
    }
    return boxes;
}

/// The places the game's three kinds of craft leave from, `launch_at` of `rules/fight_shape.json`,
/// in the order of the kinds (the ram, the homing craft, the flown craft).
std::vector<std::array<int, 3>> launch_places() {
    std::ifstream in(game_dir + "/rules/fight_shape.json");
    const auto shape = nlohmann::json::parse(in);
    std::vector<std::array<int, 3>> places;
    for (const auto& kind : shape.at("launch_types")) {
        EXPECT_TRUE(kind.contains("launch_at"));
        const auto& at = kind.at("launch_at");
        places.push_back({at.at(0).get<int>(), at.at(1).get<int>(), at.at(2).get<int>()});
    }
    return places;
}

/// Whether two boxes, the second moved by `at`, share any space.
bool overlap(const unit_box& a, const unit_box& b, const std::array<int, 3>& at) {
    for (std::size_t i = 0; i < 3; ++i)
        if (a.from[i] + a.size[i] <= b.from[i] + at[i] ||
            b.from[i] + at[i] + b.size[i] <= a.from[i])
            return false;
    return true;
}

} // namespace

TEST(long_ebb_fights, each_craft_starts_clear_of_the_tug_at_the_bay_it_leaves_from) {
    // The models of the craft in the player's table (the ram, the homing craft, the flown craft),
    // and the marks of the tug's model that they leave from, in metres of the model's own frame.
    const auto places = launch_places();
    ASSERT_EQ(places.size(), 3u);
    std::ifstream in(game_dir + "/content/ships.json");
    const auto marks = nlohmann::json::parse(in).at("ships").at("tug").at("marks");
    const char* const names[3] = {"maul_bay", "gnat_magazine", "cradle"};
    const int models[3] = {14, 15, 16};
    const auto tug = player_boxes(1);
    ASSERT_EQ(tug.size(), 5u);
    for (std::size_t kind = 0; kind < 3; ++kind) {
        // (A mark's axes are the model's: x across, y up, z ahead; the fight's are x, z, y.)
        const auto& mark = marks.at(names[kind]);
        EXPECT_NEAR(places[kind][0], mark.at(0).get<double>() * 24, 1.0) << names[kind];
        EXPECT_NEAR(places[kind][1], mark.at(2).get<double>() * 24, 1.0) << names[kind];
        EXPECT_NEAR(places[kind][2], mark.at(1).get<double>() * 24, 1.0) << names[kind];
        const auto craft = player_boxes(models[kind]);
        ASSERT_FALSE(craft.empty());
        for (const auto& mine : craft)
            for (const auto& hull : tug)
                EXPECT_FALSE(overlap(hull, mine, places[kind]))
                    << names[kind] << ": the craft does not start inside the tug's boxes";
    }
    // The bays are told apart: the homing craft's is on the port keel forward; the ram and the
    // flown craft leave from the same tunnel under the hull, on the centre line amidships, the ram
    // (the larger craft, whose top just meets the hull's box) two units lower.
    EXPECT_GT(places[1][0], 100);
    EXPECT_GT(places[1][1], 300);
    EXPECT_EQ(places[0][0], 0);
    EXPECT_EQ(places[2][0], 0);
    EXPECT_EQ(places[0][1], places[2][1]);
    EXPECT_EQ(places[0][2], places[2][2] - 2);
}

TEST(long_ebb_fights, the_maul_is_pushed_down_out_of_its_bay_before_it_flies_forward) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_eject");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, false, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = wide_world_of(*screen);
    // The gnat and the fighter have no push: their drive is on from the first frame.
    for (const int kind : {1, 2}) {
        const int made = world.launch_missile(kind, -1);
        ASSERT_GE(made, 2);
        const auto& craft = world.bodies[static_cast<std::size_t>(made)];
        EXPECT_EQ(craft.eject, 0) << kind;
        // (The gnat leaves at its launch speed and its drive takes it on up from there.)
        if (kind == 1) {
            EXPECT_GT(craft.speed, 0);
            EXPECT_LT(craft.speed, craft.top_speed);
        } else {
            EXPECT_EQ(craft.speed, craft.top_speed) << kind;
        }
        world.remove(made);
    }
    const auto tug_boxes = player_boxes(1);
    const auto maul_boxes = player_boxes(14);
    // (The tug's axes as they were as the maul left: the launch kicks the tug, and it turns a
    // little on the kick, but the push is straight down in the frame it left in.)
    const auto tug_facing = world.bodies[0].facing;
    ASSERT_TRUE(press(*game.walk, "key:m"));
    game.walk->run_ticks(1);
    const int made = world.viewpoint;
    ASSERT_GE(made, 2) << "the maul is flown from the moment it leaves";
    const auto at_made = [&]() { return world.bodies[static_cast<std::size_t>(made)]; };
    // (Where the craft is in the tug's frame, in whole units.)
    const auto offset_in = [&](const auto& facing) {
        const auto& tug = world.bodies[0];
        const auto craft = at_made();
        const auto o = games::combat::wide::unrotate(
            facing, {static_cast<std::int64_t>(craft.at.x) - tug.at.x,
                     static_cast<std::int64_t>(craft.at.y) - tug.at.y,
                     static_cast<std::int64_t>(craft.at.z) - tug.at.z});
        return std::array<int, 3>{static_cast<int>(o.x >> 8), static_cast<int>(o.y >> 8),
                                  static_cast<int>(o.z >> 8)};
    };
    const auto offset = [&]() { return offset_in(world.bodies[0].facing); };
    const auto fixed = [&]() { return offset_in(tug_facing); };
    ASSERT_GT(at_made().eject, 0);
    const auto start = fixed();
    const auto heading = at_made().heading;
    int lowest = start[2], ignited = -1;
    for (int step = 0; step < 400 && ignited < 0; ++step) {
        const auto here = fixed();
        const auto live = offset();
        for (const auto& mine : maul_boxes)
            for (const auto& hull : tug_boxes)
                ASSERT_FALSE(overlap(hull, mine, live))
                    << "the maul clears the tug as it is pushed";
        if (at_made().eject > 0) {
            // (Steering is locked and the drive is off while it is pushed.)
            EXPECT_EQ(at_made().speed, 0);
            EXPECT_EQ(at_made().heading, heading);
            EXPECT_EQ(here[0], start[0]);
            EXPECT_EQ(here[1], start[1]) << "it goes straight down";
            EXPECT_LE(here[2], lowest);
            lowest = here[2];
        } else {
            ignited = step;
        }
        game.walk->run_ticks(1);
    }
    ASSERT_GE(ignited, 0) << "the drive lights";
    EXPECT_LT(lowest, start[2] - 100) << "it is well below the bay when it lights";
    // Then it accelerates forward, from a standstill, under the pilot's throttle.
    game.walk->run_ticks(4);
    const int slow = at_made().speed;
    EXPECT_GT(slow, 0);
    EXPECT_LT(slow, 250);
    game.walk->run_ticks(200);
    EXPECT_GT(at_made().speed, slow);
    EXPECT_GT(offset()[1], start[1] + 500) << "and flies forward";
}

TEST(long_ebb_fights, a_launched_craft_starts_within_a_unit_of_its_bay_and_keeps_the_heading) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_bays");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, false, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = wide_world_of(*screen);
    const auto places = launch_places();
    ASSERT_EQ(places.size(), 3u);
    for (int kind = 0; kind < 3; ++kind) {
        const int made = world.launch_missile(kind, -1);
        ASSERT_GE(made, 2) << "kind " << kind;
        const auto tug = screen->sim().at(0);
        const auto craft = screen->sim().at(made);
        const auto k = static_cast<std::size_t>(kind);
        EXPECT_NEAR(craft.x - tug.x, places[k][0], 1) << "kind " << kind;
        EXPECT_NEAR(craft.y - tug.y, places[k][1], 1) << "kind " << kind;
        EXPECT_NEAR(craft.z - tug.z, places[k][2], 1) << "kind " << kind;
        EXPECT_EQ(craft.heading, tug.heading);
        EXPECT_EQ(craft.pitch, tug.pitch);
        EXPECT_EQ(craft.previous_x, craft.x) << "it appears there";
    }
}

TEST(long_ebb_fights, the_view_of_a_craft_just_launched_is_taken_for_the_previews) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_bay_views");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, false, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = wide_world_of(*screen);
    // The flown craft leaves from the cradle and looks out of the tunnel's mouth.
    ASSERT_TRUE(press(*game.walk, "key:h"));
    game.walk->run_ticks(1);
    ASSERT_GE(world.viewpoint, 2);
    EXPECT_GT(game.walk->picture().width, 0);
    preview(*game.walk, "EBB_HORNET_LAUNCH_PREVIEW");
    // A homing craft leaves from the magazine on the port keel, ahead of the flown craft.
    const int gnat = world.launch_missile(1, -1);
    ASSERT_GE(gnat, 2);
    // (The flown craft is held still and the gnat is left to fly a frame, so that the gnat is seen
    // just out of its tube.)
    world.bodies[static_cast<std::size_t>(world.viewpoint)].speed = 0;
    game.walk->run_ticks(1);
    preview(*game.walk, "EBB_GNAT_LAUNCH_PREVIEW");
}

TEST(long_ebb_fights, a_flown_craft_whose_engines_are_stopped_is_left_with_no_drift_from_the_tug) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_stopped_drift");
    ASSERT_TRUE(game.begin());
    // The tug drifts to its side, fast, as each craft leaves it: the craft starts with that
    // velocity. Flown at its throttle and then stopped (Shift with throttle down), its engine has
    // taken the tug's velocity off, the maul's as the hornet's: it does not go on with it. (A maul
    // kept it for all its life, as an unguided shot does, so that stopped and turned it showed
    // the dust going by from wherever the tug had been going.)
    for (const char* launch : {"key:h", "key:m"}) {
        SCOPED_TRACE(launch);
        auto* const screen = game.fight(2, 1, false, 4);
        ASSERT_NE(screen, nullptr);
        auto& world = wide_world_of(*screen);
        auto& tug = world.bodies[0];
        tug.drift = {160 * 32, 0, 0}; // (160 speed units along x)
        const auto tug_going = world.velocity_in_speed_units(0);
        ASSERT_GT(std::abs(tug_going[0]), 100);
        ASSERT_TRUE(press(*game.walk, launch));
        game.walk->run_ticks(1);
        const int craft = world.viewpoint;
        ASSERT_GE(craft, 2);
        game.walk->run_ticks(240);
        ASSERT_NE(world.bodies[static_cast<std::size_t>(craft)].state(), 0);
        EXPECT_GT(world.bodies[static_cast<std::size_t>(craft)].speed, 0) << "it flew";
        ASSERT_TRUE(press_with(*game.walk, "key:left_shift", "key:_"));
        game.walk->run_ticks(240);
        const auto& o = world.bodies[static_cast<std::size_t>(craft)];
        ASSERT_NE(o.state(), 0);
        EXPECT_EQ(o.speed, 0) << "its engines are stopped";
        const auto v = world.velocity_in_speed_units(craft);
        EXPECT_LE(std::abs(v[0]) + std::abs(v[1]) + std::abs(v[2]), 2)
            << "still going at " << v[0] << ", " << v[1] << ", " << v[2];
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_fights, the_maul_leaves_and_flies_ahead_along_its_nose_whatever_the_tugs_attitude) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_maul_way");
    ASSERT_TRUE(game.begin());
    // (The tug level, climbing, upside down, turned and rolled: the craft takes the tug's axes as
    // they are as it leaves, goes down out of the bay in them, and then flies along its own nose,
    // which is the tug's, ahead of the tug.)
    const int attitudes[][3] = {
        {0, 0, 0},           {0, 0x3000, 0},      {0, 0x8000, 0},           {0, 0xB000, 0},
        {0x6000, 0x5000, 0}, {0x6000, 0, 0x4000}, {0x6000, 0x3000, 0x8000}, {0, 0xD000, 0x4000}};
    const double one = 1073741824.0; // (a facing is Q30)
    for (const auto& a : attitudes) {
        SCOPED_TRACE(testing::Message()
                     << "heading " << a[0] << " pitch " << a[1] << " roll " << a[2]);
        auto* const screen = game.fight(2, 1, false, 4);
        ASSERT_NE(screen, nullptr);
        auto& world = wide_world_of(*screen);
        turn_body(world, 0, a[0], a[1], a[2]);
        game.walk->run_ticks(2);
        const auto tug = world.bodies[0].facing;
        const std::array<double, 3> nose{tug[1] / one, tug[4] / one, tug[7] / one};
        ASSERT_TRUE(press(*game.walk, "key:m"));
        const int made = world.viewpoint;
        ASSERT_GE(made, 2);
        const auto& craft = world.bodies[static_cast<std::size_t>(made)];
        // (How fast the craft goes along the tug's nose, against the tug's own way.)
        const auto relative = [&]() {
            const auto v = world.velocity_of(craft);
            const auto t = world.velocity_of(world.bodies[0]);
            return (v.x - t.x) * nose[0] + (v.y - t.y) * nose[1] + (v.z - t.z) * nose[2];
        };
        double most_astern = 0;
        for (int step = 0; step < 250; ++step) {
            game.walk->run_ticks(1);
            most_astern = std::min(most_astern, relative());
        }
        EXPECT_GT(most_astern, -64) << "the maul is not carried astern of the tug";
        EXPECT_GT(relative(), 1000) << "it flies ahead of the tug, along its nose";
        double same = 0, way = 0;
        const auto v = world.velocity_of(craft);
        for (int k = 0; k < 3; ++k) {
            const double its = craft.facing[static_cast<std::size_t>(1 + 3 * k)] / one;
            same += nose[static_cast<std::size_t>(k)] * its;
            way += its * (k == 0 ? v.x : k == 1 ? v.y : v.z);
        }
        EXPECT_GT(same, 0.99) << "its nose is the tug's";
        EXPECT_GT(way, 0) << "it goes the way its thrusters push";
        game.run.session->screens().pop();
    }
}

TEST(long_ebb_fights, the_hornet_firing_for_seconds_does_not_spin) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_hornet_spin");
    ASSERT_TRUE(game.begin());
    auto* const screen = game.fight(2, 1, false, 4);
    ASSERT_NE(screen, nullptr);
    auto& world = wide_world_of(*screen);
    ASSERT_TRUE(press(*game.walk, "key:h"));
    const int made = world.viewpoint;
    ASSERT_GE(made, 2);
    game.walk->run_ticks(30);
    const auto& craft = world.bodies[static_cast<std::size_t>(made)];
    EXPECT_EQ(craft.spin, (games::combat::wide::vec{}));
    // The fire key is held for eight seconds with no steering: every volley pushes the craft back
    // along its nose and none turns it (the guns are not on the line of its centre of mass, and
    // nothing holds a craft that is flown).
    const int before = world.count;
    int most_bodies = before;
    game.walk->feed(key("key:return", true));
    std::int32_t most = 0;
    for (int tick = 0; tick < 8 * ticks_a_second; ++tick) {
        game.walk->run_ticks(1);
        most = std::max(
            {most, std::abs(craft.spin.x), std::abs(craft.spin.y), std::abs(craft.spin.z)});
        most_bodies = std::max(most_bodies, world.count);
    }
    game.walk->feed(key("key:return", false));
    EXPECT_GT(most_bodies, before) << "it fired";
    EXPECT_EQ(most, 0) << "firing does not spin the hornet";
}

namespace {

using fleet_file = nlohmann::json;

/// The run reads a copy of the game as its pack, with `change` made to the ships of its peoples.
void with_fleet_file(long_ebb_run& run, const char* name,
                     const std::function<void(fleet_file&)>& change) {
    const auto dir = fresh_dir(name);
    std::filesystem::copy(game_dir, dir, std::filesystem::copy_options::recursive);
    auto ships = fleet_file::parse(std::ifstream(game_dir + "/rules/fleet_ships.json"));
    change(ships["peoples"]);
    std::ofstream(dir / "rules/fleet_ships.json", std::ios::trunc) << ships.dump();
    auto source = vfs::directory_source::open(dir.string());
    ASSERT_TRUE(source);
    run.files = vfs::vfs{};
    run.files.mount("pack", std::move(*source));
}

/// `change` made to every kind of ship of every people.
std::function<void(fleet_file&)> every_ship(std::function<void(fleet_file&)> change) {
    return [change = std::move(change)](fleet_file& peoples) {
        for (auto& people : peoples)
            for (auto& ship : people["ships"])
                change(ship);
    };
}

} // namespace

// (A ship faster than its bolts has no place to aim at that they meet: what it aims at grows with
// every guess. Whatever the file may hold, the script flies on, and the ships are as fast as the
// studio says.)
TEST(long_ebb_fights, ships_and_weapons_at_the_limits_of_the_file_do_not_stop_the_script) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto slow_weapons = [](fleet_file& ship) {
        if (ship.contains("weapons"))
            for (auto& weapon : ship["weapons"])
                weapon["speed"] = 1;
    };
    const auto fast = [](fleet_file& ship) { ship["top_speed"] = 32767, ship["accel"] = 2000; };
    const struct {
        const char* name;
        std::function<void(fleet_file&)> change;
        int pace, ship_speed;
    } cases[] = {{"slow_weapons", every_ship(slow_weapons), 200, 100},
                 {"fast_ships", every_ship(fast), 200, 100},
                 {"both", every_ship([&](fleet_file& s) { slow_weapons(s), fast(s); }), 400, 5000},
                 {"fast_shots",
                  [&](fleet_file& peoples) {
                      every_ship([&](fleet_file& ship) {
                          fast(ship);
                          ship["turn_rate"] = 32767;
                          if (ship.contains("weapons"))
                              for (auto& weapon : ship["weapons"])
                                  weapon.update({{"speed", 32767},
                                                 {"reach", 32767},
                                                 {"cooldown", 0},
                                                 {"life", 32767},
                                                 {"damage", 1}});
                      })(peoples);
                      // (As far off as a ship can start, which is by the edge of the world.)
                      for (auto& people : peoples)
                          for (auto& fleet : people["fleets"])
                              fleet[0]["place"] = {-1000000, 1000000, 1000000};
                  },
                  400, 5000}};
    for (const auto& one : cases)
        for (int species = 2; species <= 4; ++species)
            for (int level = 0; level <= 1; ++level) {
                SCOPED_TRACE(std::string(one.name) + ", species " + std::to_string(species) +
                             ", level " + std::to_string(level));
                fight_game game("starspeed_long_ebb_fights_limits");
                with_fleet_file(game.run, "starspeed_long_ebb_fights_limits_pack", one.change);
                game.run.pace = one.pace;
                game.run.change_fight_world = [&](games::combat::fight_world& world) {
                    world.ship_speed_percent = one.ship_speed;
                };
                testing::internal::CaptureStderr();
                const auto begun = game.begin();
                auto* const screen = begun ? game.fight(species, level, false, 1) : nullptr;
                std::vector<games::combat::flown_engines> flown;
                if (screen)
                    for (const auto& body : wide_world_of(*screen).bodies)
                        if (body.category == 5 && body.owner == species)
                            flown.push_back({body.top_speed, body.accel});
                if (screen)
                    game.walk->run_ticks(1500);
                const auto errors = testing::internal::GetCapturedStderr();
                ASSERT_TRUE(begun);
                ASSERT_NE(screen, nullptr);
                EXPECT_EQ(errors.find("switched off"), std::string::npos) << errors;
                const auto& data = game.run.host->data();
                const auto& people = data.fleet_ships.peoples.at(data.traits(species)->name);
                const auto& fleet =
                    people.fleets[static_cast<std::size_t>(level) % people.fleets.size()];
                ASSERT_EQ(flown.size(), fleet.size());
                for (std::size_t i = 0; i < fleet.size(); ++i)
                    EXPECT_EQ(flown[i],
                              games::combat::engines_at(people.ships.at(fleet[i].kind),
                                                        people.paced ? one.ship_speed : 100,
                                                        people.paced ? one.pace : 100));
            }
}

TEST(long_ebb_fights, a_level_below_the_first_has_the_first_fleet) {
    SKIP_WITHOUT_LARGE_FILES();
    fight_game game("starspeed_long_ebb_fights_level");
    testing::internal::CaptureStderr();
    const auto begun = game.begin();
    auto* const screen = begun ? game.fight(3, -1, false, 60) : nullptr;
    const auto errors = testing::internal::GetCapturedStderr();
    ASSERT_TRUE(begun);
    ASSERT_NE(screen, nullptr);
    EXPECT_EQ(errors.find("switched off"), std::string::npos) << errors;
    int ships = 0;
    for (const auto& body : wide_world_of(*screen).bodies)
        ships += body.category == 5 && body.owner == 3 ? 1 : 0;
    EXPECT_EQ(ships, 2);
}

TEST(long_ebb_fights, a_ship_and_a_weapon_may_have_any_name_and_a_missing_weapon_is_told) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto told = [](const std::function<void(fleet_file&)>& change) {
        fight_game game("starspeed_long_ebb_fights_missing");
        with_fleet_file(game.run, "starspeed_long_ebb_fights_missing_pack", change);
        testing::internal::CaptureStderr();
        const auto started = game.run.start();
        return testing::internal::GetCapturedStderr() + started.message();
    };
    // (A ship fires the weapon it has, and is flown by its behaviour: the scripts go by no names.)
    const auto renamed = told([](fleet_file& peoples) {
        auto& weapons = peoples["orrow"]["ships"]["spark"]["weapons"];
        weapons["lamp"] = weapons["light"];
        weapons.erase("light");
        auto& sesh = peoples["sesh"];
        sesh["ships"]["raft"] = sesh["ships"]["skiff"];
        sesh["ships"].erase("skiff");
        for (auto& fleet : sesh["fleets"])
            for (auto& one : fleet)
                one["kind"] = "raft";
    });
    EXPECT_EQ(renamed.find("fleet_ships"), std::string::npos) << renamed;
    EXPECT_EQ(renamed.find("switched off"), std::string::npos) << renamed;
    const auto unarmed =
        told([](fleet_file& peoples) { peoples["orrow"]["ships"]["spark"].erase("weapons"); });
    EXPECT_NE(unarmed.find("The behaviour \"Escort another ship\" (ebb.escort) needs a weapon, and "
                           "the ship \"spark\" of \"orrow\" has none."),
              std::string::npos)
        << unarmed;
}
