#include <gtest/gtest.h>

#include "games/common/combat/species_makers.h"

#include <string>

using namespace starspeed::games::combat;

TEST(species_makers, build_every_coded_species_under_its_own_number) {
    int made = 0;
    for (int number = 2; number <= 30; ++number) {
        const auto name = original_fight(number);
        ASSERT_FALSE(name.empty()) << number;
        if (const auto rules = species_makers::shipped().make(name)) {
            EXPECT_EQ(rules->number(), number) << name;
            ++made;
        }
    }
    EXPECT_EQ(made, 24); // (the other five come from the player's data files)
    EXPECT_EQ(species_makers::shipped().names().size(), 24u);
    EXPECT_TRUE(original_fight(1).empty());
    EXPECT_TRUE(original_fight(31).empty());
}

TEST(species_makers, a_maker_can_be_added_or_replaced) {
    auto makers = species_makers::shipped();
    EXPECT_FALSE(makers.has("brood"));
    EXPECT_EQ(makers.make("brood"), nullptr);
    const auto fel = makers.make("fel");
    makers.add("brood", [fel](const stats_book&) { return fel; });
    EXPECT_EQ(makers.make("brood"), fel);
}
