// The Long Ebb's star map in three dimensions: the heights of its systems, which leave every
// journey as many legs as it had (and so its days and its fuel), what the player sees and does on
// the map, and a game saved while the systems lay nearly level.
#include "games/common/campaign/encounters.h"
#include "games/common/campaign/travel.h"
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
#include <vector>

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

TEST(long_ebb_star_map, every_journey_has_the_legs_it_had_and_none_is_near_to_another_number) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_star_map_legs");
    ASSERT_TRUE(game.begin());
    const auto* const table = game.run.host->data().encounters_of(1);
    ASSERT_NE(table, nullptr);
    const int leg = table->leg_length;
    for (const auto& [from, to, legs] : journeys) {
        const auto &a = game.info(from), &b = game.info(to);
        const std::string where = a.name + " to " + b.name;
        EXPECT_EQ(games::common::even_journey_legs(length_between(a, b), leg).size(),
                  static_cast<std::size_t>(legs))
            << where;
        // (Three units of room to the lengths where a leg more, or one less, would begin.)
        const double length = std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
        EXPECT_LT(length, legs * leg + 1 - 3) << where;
        if (legs > 1) {
            EXPECT_GT(length, (legs - 1) * leg + 1 + 3) << where;
        }
    }
    // And there is depth to see: the heights go over more than half of how far the systems reach.
    int lowest = 0x7fff, highest = 0;
    for (int i = 0; i < 7; ++i)
        lowest = std::min<int>(lowest, game.info(i).z),
        highest = std::max<int>(highest, game.info(i).z);
    EXPECT_GE(highest - lowest, 78);
}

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

TEST(long_ebb_star_map, it_fills_the_glass_and_stays_as_large_while_it_turns) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_star_map_fills");
    ASSERT_TRUE(game.begin());
    const auto* const map = chart_of(game);
    ASSERT_NE(map, nullptr);
    const auto layout = json_of("layouts/chart.json");
    const int width = layout.at("view").at("width").get<int>(),
              height = layout.at("view").at("height").get<int>();
    int left = width, right = 0, top = height, bottom = 0;
    const double distance = map->space_motion()->eye().distance;
    for (int second = 0; second < 40; ++second) {
        for (int i = 0; i < 7; ++i) {
            const auto at = map->shown_at(game.system(i));
            ASSERT_TRUE(at);
            left = std::min(left, at->x), right = std::max(right, at->x);
            top = std::min(top, at->y), bottom = std::max(bottom, at->y);
        }
        game.walk->run_ticks(70);
        EXPECT_EQ(map->space_motion()->eye().distance, distance);
    }
    EXPECT_GT((right - left) * 100, width * 82) << "of the glass's width";
    EXPECT_GT((bottom - top) * 100, height * 78) << "and of its height, less the names' room";
    EXPECT_GE(left, 80);
    EXPECT_LE(right, width - 80);
    EXPECT_GE(top, 78);
    EXPECT_LE(bottom, height - 40);
}

TEST(long_ebb_star_map, every_name_is_shown_through_a_whole_turn_and_seldom_changes_its_place) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_star_map_names");
    ASSERT_TRUE(game.begin());
    auto* const map = chart_of(game);
    ASSERT_NE(map, nullptr);
    for (const int chosen : {harbour, margin, anvil, lowwater}) {
        ASSERT_TRUE(map->select(game.system(chosen)));
        // (Forty seconds of seventy ticks, a picture every fifth tick.)
        std::vector<int> before;
        std::array<int, 7> since{};
        int hidden = 0, far = 0, changes = 0, hasty = 0;
        since.fill(1000);
        for (int picture = 0; picture < 560; ++picture) {
            game.walk->run_ticks(5);
            (void)game.walk->picture();
            const auto now = map->name_places();
            ASSERT_EQ(now.size(), 7u);
            for (std::size_t i = 0; i < 7; ++i) {
                hidden += now[i] < 0, far += now[i] >= 12;
                ++since[i];
                if (!before.empty() && now[i] != before[i])
                    ++changes, hasty += since[i] < 6, since[i] = 0;
            }
            before = now;
        }
        EXPECT_EQ(hidden, 0) << game.info(chosen).name << " chosen";
        EXPECT_EQ(far, 0) << game.info(chosen).name << " chosen: each name is by its system";
        EXPECT_LE(changes, 24) << game.info(chosen).name << " chosen: of seven names in 40 seconds";
        // (Where three systems pass one another at once, one name may go twice.)
        EXPECT_LE(hasty, 1) << game.info(chosen).name
                            << " chosen: moved twice in four tenths of a second";
    }
}

TEST(long_ebb_star_map, its_look_gives_each_sun_a_colour_and_draws_no_line_but_the_course) {
    SKIP_WITHOUT_LARGE_FILES();
    play game("starspeed_long_ebb_star_map_look");
    ASSERT_TRUE(game.begin());
    const auto look = game.run.game->content_of_game().star_map();
    ASSERT_TRUE(look);
    using shape = games::supply::star_map_look::shape;
    using which_lines = games::supply::star_map_look::which_lines;
    EXPECT_EQ(look->lines.which, which_lines::none);
    // (A faint disc and small lights that turn with the map show which way it goes.)
    EXPECT_EQ(look->grid.form, games::supply::star_map_look::grid_look::shape::disc);
    EXPECT_FALSE(look->grid.uprights);
    EXPECT_LT(std::max({look->grid.colour.r, look->grid.colour.g, look->grid.colour.b}), 120);
    EXPECT_GT(look->dust.count, 0);
    EXPECT_EQ(look->turn.height_drawn, 100) << "the lengths seen are those the tug travels";
    for (int i = 0; i < 7; ++i) {
        auto name = game.info(i).name;
        std::ranges::transform(name, name.begin(),
                               [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; });
        const auto* const own = look->of(name);
        ASSERT_NE(own, nullptr) << name;
        EXPECT_TRUE(own->colour) << name;
        EXPECT_EQ(look->shape_of(own), shape::ball) << name;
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
