#include <gtest/gtest.h>

#include "games/common/world/world_fields.h"

#include <set>

using namespace starspeed::games::common;

TEST(world_fields, no_two_places_among_the_records_share_a_name) {
    std::set<std::string> names;
    for (unsigned at = 0; at < rows_start + 31 * row_size; ++at)
        ASSERT_TRUE(names.insert(state_field(at)).second) << state_field(at);
    for (int species = 2; species <= 18; ++species)
        for (unsigned i = 0; i < row_size; ++i)
            ASSERT_TRUE(names.insert(tally_field(species, i)).second) << tally_field(species, i);
}

TEST(world_fields, a_species_record_is_named_by_species_and_field) {
    EXPECT_EQ(species_field(5, 1), "species.5.standing");
    EXPECT_EQ(species_field(2, 10), "species.2.met");
    EXPECT_EQ(species_field(5, 8), "species.5.treaty");
    EXPECT_EQ(species_field(5, 20), "species.5.f14");
    EXPECT_EQ(tally_field(5, 1), "tally.5.1");
    EXPECT_EQ(species_field(9, 0), "species.9.stage");
}

TEST(world_fields, a_position_runs_on_from_a_record_into_the_next_ones_and_the_rows) {
    EXPECT_EQ(species_field(2, record_size + 1), "species.3.standing");
    EXPECT_EQ(state_field(rows_start), "row.0.0");
    EXPECT_EQ(state_field(rows_start + 9 * row_size + 8), "row.9.8");
}

TEST(world_fields, a_place_the_program_also_knows_by_name_has_that_name) {
    // (The philosophical circuit the conversations give is the one the status page lists.)
    EXPECT_EQ(state_field(0xF6), "carries_item");
    EXPECT_EQ(state_field(0x112), "panels_broken");
    EXPECT_EQ(tally_field(11, 8), "panels_mended");
}

TEST(world_fields, a_species_can_name_a_field_for_itself) {
    EXPECT_EQ(species_field(17, 0x0F), "species.17.vow_vorticella");
    EXPECT_EQ(species_field(18, 0x0F), "species.18.f0f"); // another species' byte keeps its place name
}
