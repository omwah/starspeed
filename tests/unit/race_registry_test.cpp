#include <gtest/gtest.h>

#include "games/common/combat/race_registry.h"

using namespace starspeed::games::combat;

TEST(race_registry, builds_every_standard_race_under_its_own_number) {
    const auto races = race_registry::standard();
    const auto numbers = races.numbers();
    EXPECT_EQ(numbers.size(), 22u);   // (the first race and the automata come from the player's data files)
    for (const int number : numbers) {
        const auto rules = races.make(number);
        ASSERT_TRUE(rules) << "race " << number;
        EXPECT_EQ(rules->number(), number);
    }
}

TEST(race_registry, a_race_can_be_added_or_replaced) {
    auto races = race_registry::standard();
    EXPECT_FALSE(races.has(2));
    EXPECT_EQ(races.make(2), nullptr);
    const auto fel = races.make(5);
    races.add(2, [fel] { return fel; });
    EXPECT_EQ(races.make(2), fel);
}
