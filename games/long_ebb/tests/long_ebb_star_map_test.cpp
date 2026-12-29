// The Long Ebb's star map in three dimensions: the heights of its systems, which leave every
// journey as many legs as it had (and so its days and its fuel), what the player sees and does on
// the map, and a game saved while the systems lay nearly level.
#include "games/common/hooks/game_data.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/screens/star_map_view.h"
#include "games/common/supply/content_source.h"
#include "games/long_ebb/tests/long_ebb_play.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <string>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;

/// Two systems by their places in the cluster's file, and the legs of the journey between them.
struct journey {
    int from, to, legs;
};
constexpr int harbour = 0, margin = 1, lectern = 2, anvil = 3, slag = 4, shepherd = 5, lowwater = 6;
constexpr std::array<journey, 21> journeys{
    {{harbour, margin, 1},   {harbour, lectern, 2},  {harbour, anvil, 2},    {harbour, slag, 2},
     {harbour, shepherd, 2}, {harbour, lowwater, 2}, {margin, lectern, 1},   {margin, anvil, 2},
     {margin, slag, 3},      {margin, shepherd, 3},  {margin, lowwater, 2},  {lectern, anvil, 3},
     {lectern, slag, 3},     {lectern, shepherd, 3}, {lectern, lowwater, 3}, {anvil, slag, 1},
     {anvil, shepherd, 2},   {anvil, lowwater, 3},   {slag, shepherd, 2},    {slag, lowwater, 3},
     {shepherd, lowwater, 2}}};

/// The heights the systems had while the chart was a flat picture, in the file's order.
constexpr std::array<std::int16_t, 7> level_heights{20, 10, 35, 25, 5, 30, 15};

games::screens::starmap_screen* chart_of(play& game) {
    return dynamic_cast<games::screens::starmap_screen*>(game.run.session->screens().top());
}

int length_between(const games::star_system_info& a, const games::star_system_info& b) {
    return games::common::system_distance(b.x - a.x, b.y - a.y, b.z - a.z);
}

} // namespace

TEST(long_ebb_star_map, it_turns_stands_when_told_and_is_seen_from_above_by_a_key) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_star_map_turns");
    ASSERT_TRUE(game.begin());
    const auto* const map = chart_of(game);
    ASSERT_NE(map, nullptr);
    ASSERT_TRUE(map->is_space());
    const auto& motion = *map->space_motion();
    EXPECT_TRUE(motion.turning()) << "it turns by itself as it opens";
    const auto turned = [&] {
        const double before = motion.eye().turn;
        game.walk->run_ticks(70);
        return std::abs(motion.eye().turn - before) > .5;
    };
    EXPECT_TRUE(turned());
    ASSERT_TRUE(press(*game.walk, "key:space"));
    EXPECT_FALSE(turned()) << "the space bar stops it";
    const double tilt = motion.eye().tilt;
    ASSERT_TRUE(press(*game.walk, "key:home"));
    game.walk->run_ticks(140);
    EXPECT_TRUE(motion.above());
    EXPECT_GT(motion.eye().tilt, 89) << "from straight above, as the flat chart was";
    ASSERT_TRUE(press(*game.walk, "key:home"));
    game.walk->run_ticks(140);
    EXPECT_NEAR(motion.eye().tilt, tilt, .5);
}

TEST(long_ebb_star_map,
     turned_on_the_way_to_the_view_from_above_or_back_it_shows_every_system_again) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const bool level : {false, true}) {
        play game("starspeed_long_ebb_star_map_way");
        ASSERT_TRUE(game.begin());
        if (level)
            for (int i = 0; i < 7; ++i)
                game.run.game->world().get<games::star_system_info>(game.system(i)).z =
                    level_heights[static_cast<std::size_t>(i)];
        auto chart = game.run.game->make_named("chart", {});
        auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
        ASSERT_NE(map, nullptr);
        game.run.session->screens().push(std::move(chart));
        game.walk->run_ticks(2);
        const auto layout = json_of("layouts/chart.json");
        const int width = layout.at("view").at("width").get<int>(),
                  height = layout.at("view").at("height").get<int>();
        for (const bool back : {false, true})
            for (const int ticks : {1, 9, 18, 26}) {
                if (back) {
                    ASSERT_TRUE(press(*game.walk, "key:home"));
                    game.walk->run_ticks(60);
                }
                ASSERT_TRUE(press(*game.walk, "key:home"));
                game.walk->run_ticks(ticks);
                game.walk->feed(key("key:d", true));
                game.walk->run_ticks(3);
                game.walk->feed(key("key:d", false));
                game.walk->run_ticks(300);
                EXPECT_FALSE(map->space_motion()->above())
                    << (level ? "level, " : "") << (back ? "back, " : "") << ticks;
                for (int i = 0; i < 7; ++i) {
                    const auto at = map->shown_at(game.system(i));
                    ASSERT_TRUE(at);
                    EXPECT_TRUE(at->x > 80 && at->x < width - 80 && at->y > 78 &&
                                at->y < height - 40)
                        << (level ? "level, " : "") << (back ? "back, " : "") << ticks << ": "
                        << game.info(i).name << " " << at->x << " " << at->y;
                }
            }
    }
}

TEST(long_ebb_star_map, a_game_saved_with_the_systems_level_keeps_its_heights) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_star_map_saved");
    ASSERT_TRUE(game.begin());
    const auto new_height = game.info(harbour).z;
    ASSERT_NE(new_height, level_heights[harbour]);
    // The game as it was saved before: the systems at their old heights.
    for (int i = 0; i < 7; ++i)
        game.run.game->world().get<games::star_system_info>(game.system(i)).z =
            level_heights[static_cast<std::size_t>(i)];
    const auto file = game.run.game->save_file_named("level");
    ASSERT_TRUE(game.run.game->save_to(file));
    // A new game has the new heights again, and the saved one its own.
    play later("starspeed_long_ebb_star_map_loaded");
    ASSERT_TRUE(later.begin());
    ASSERT_EQ(later.info(harbour).z, new_height);
    auto loaded = later.run.game->load_from(file);
    ASSERT_TRUE(loaded) << loaded.error().message;
    later.run.session->screens().push(std::move(*loaded));
    later.walk->run_ticks(10);
    for (int i = 0; i < 7; ++i)
        EXPECT_EQ(later.info(i).z, level_heights[static_cast<std::size_t>(i)]) << i;
    // Its map is in three dimensions too, and its journeys are those it was begun with.
    auto chart = later.run.game->make_named("chart", {});
    auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
    ASSERT_NE(map, nullptr);
    later.run.session->screens().push(std::move(chart));
    later.walk->run_ticks(2);
    EXPECT_TRUE(map->is_space());
    ASSERT_TRUE(map->select(later.system(margin)));
    EXPECT_NE(map->chosen_line().find("Distance: 48"), std::string::npos) << map->chosen_line();
    for (const auto& [from, to, legs] : journeys)
        EXPECT_EQ(std::max(1, (length_between(later.info(from), later.info(to)) + 59) / 60), legs)
            << from << " to " << to;
}
