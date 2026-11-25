#include <gtest/gtest.h>

#include "games/common/world/world_fields.h"

using namespace starspeed::games::common;

TEST(world_fields, every_address_has_a_name_that_leads_back_to_it) {
    for (unsigned a = 0; a < 0x10000; ++a) {
        const auto name = variable_name(a);
        const auto back = variable_address(name);
        ASSERT_TRUE(back.has_value()) << name;
        ASSERT_EQ(*back, a) << name;
    }
}

TEST(world_fields, a_races_record_is_named_by_race_and_field) {
    EXPECT_EQ(race_field(5, 1), "race.5.standing");
    EXPECT_EQ(race_field(2, 10), "race.2.met");
    EXPECT_EQ(variable_name(0x0 + 29 * 3 + 8), "race.5.treaty");
    EXPECT_EQ(variable_name(0x0 + 29 * 3 + 20), "race.5.f14");
    EXPECT_EQ(variable_name(0xE95 + 23 * 3 + 1), "tally.5.1");
}

TEST(world_fields, known_variables_have_names_and_an_older_save_name_still_resolves) {
    EXPECT_EQ(variable_name(0x112), "panels_broken");
    EXPECT_EQ(variable_address("brood_stage"), 0x0u);
    EXPECT_EQ(variable_address("race.5.standing"), 0x58u);
    EXPECT_FALSE(variable_address("score.total").has_value());
}

TEST(world_fields, what_the_original_s_code_shows_is_named) {
    EXPECT_EQ(variable_name(0x0), "tune.shared");        // the tune the conversation routine is given
    EXPECT_EQ(variable_name(0x3BE), "hs_metal");            // the four resources are words from 0x3B8
    EXPECT_EQ(variable_name(0x62C0 + 11 + 9), "hs_spare.1.9"); // spares: tier * 11 + type
    EXPECT_EQ(variable_name(0x1105 + 50 * 3), "hs_system.3.race");
    EXPECT_EQ(variable_name(0x112A), "hs_system.0.contact");
    EXPECT_EQ(variable_name(0x7934), "emptied_mark.2");
    EXPECT_EQ(variable_name(0x0 + 0xF6), "hs_has_circuit");
    EXPECT_EQ(variable_address("hs_prize.3"), 0x0u + 0x217 + 3);
    EXPECT_EQ(variable_name(record_address(9, 0)), "race.9.stage");
}

TEST(world_fields, a_race_can_name_a_field_for_itself) {
    EXPECT_EQ(variable_name(record_address(17, 0x0F)), "race.17.vow_vorticella");
    EXPECT_EQ(variable_address("race.17.vow_vorticella"), record_address(17, 0x0F));
    EXPECT_EQ(variable_name(record_address(18, 0x0F)), "race.18.f0f"); // another race's byte keeps its place name
}
