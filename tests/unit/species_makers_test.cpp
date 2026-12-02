#include "games/common/campaign/default_rules.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/combat/species_makers.h"
#include "games/originals/combat/original_species.h"
#include "games/originals/originals.h"

#include <gtest/gtest.h>
#include <string>

using namespace starspeed::games::combat;

TEST(species_makers, build_every_coded_species_under_the_number_the_data_gives_its_maker) {
    const auto data = starspeed::games::common::shipped_game_data("starspeed.hyperspeed").value();
    int made = 0;
    for (const auto& species : data.species_list)
        if (const auto rules =
                original_species_makers().make(species.fight, original_stats_book())) {
            EXPECT_EQ(rules->number(), species.number) << species.fight;
            ++made;
        }
    EXPECT_EQ(made, 24); // (the other five come from the player's data files)
    EXPECT_EQ(original_species_makers().names().size(), 24u);
}

TEST(species_makers, ships_numbers_can_serve_under_another_name) {
    const auto& book = original_stats_book();
    EXPECT_TRUE(book.can_serve("fel", "fel"));
    EXPECT_FALSE(book.can_serve("didin", "fel"));
    EXPECT_FALSE(book.can_serve("nobody", "fel"));
    const auto other = book.serving("fel", "didin");
    EXPECT_EQ(other.at("didin", "carrier").hull, book.at("fel", "carrier").hull);
}

TEST(species_makers, a_maker_can_be_added_or_replaced) {
    auto makers = original_species_makers();
    EXPECT_FALSE(makers.has("brood"));
    EXPECT_EQ(makers.make("brood", original_stats_book()), nullptr);
    const auto fel = makers.make("fel", original_stats_book());
    makers.add("brood", [fel](const stats_book&) { return fel; });
    EXPECT_EQ(makers.make("brood", original_stats_book()), fel);
}

TEST(species_makers, the_games_rules_are_those_of_the_species_asked_for) {
    namespace common = starspeed::games::common;
    namespace originals = starspeed::games::originals;
    const auto data = common::shipped_game_data("starspeed.lightspeed").value();
    const auto registry = originals::default_rules();
    const auto service =
        starspeed::ext::service_ref<starspeed::games::hooks::fight_rules>(*registry);
    const starspeed::games::hooks::fight_data asked{
        original_stats_book(), {}, [&](int number) { return data.traits(number); }};
    for (const int number :
         {3, 4}) { // (whichever is asked for, a wrapper's change of number included)
        const auto rules = service->species(number, asked);
        ASSERT_NE(rules, nullptr) << number;
        EXPECT_EQ(rules->number(), number);
    }
}
