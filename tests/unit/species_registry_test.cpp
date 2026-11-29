#include <gtest/gtest.h>

#include "games/common/combat/species_registry.h"

using namespace starspeed::games::combat;

TEST(species_registry, builds_every_standard_species_under_its_own_number) {
    const auto species_list = species_registry::standard();
    const auto numbers = species_list.numbers();
    EXPECT_EQ(numbers.size(), 24u);   // (the first species and the automata come from the player's data files)
    for (const int number : numbers) {
        const auto rules = species_list.make(number);
        ASSERT_TRUE(rules) << "species " << number;
        EXPECT_EQ(rules->number(), number);
    }
}

TEST(species_registry, a_species_can_be_added_or_replaced) {
    auto species_list = species_registry::standard();
    EXPECT_FALSE(species_list.has(2));
    EXPECT_EQ(species_list.make(2), nullptr);
    const auto fel = species_list.make(5);
    species_list.add(2, [fel] { return fel; });
    EXPECT_EQ(species_list.make(2), fel);
}
