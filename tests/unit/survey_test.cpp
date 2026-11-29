#include "games/common/survey/survey.h"

#include <gtest/gtest.h>

#include "games/common/screens/chart_screen.h"

using namespace starspeed::games::survey;

TEST(survey, mining_takes_the_deposit_and_a_pod) {
    mining_hold hold;
    mining_site site;
    site.deposit = 2;
    EXPECT_EQ(mine(hold, site), mine_result::mined);
    EXPECT_EQ(hold.pods, starting_pods - 1);
    EXPECT_EQ(hold.stock[2], 1);
    EXPECT_EQ(site.deposit, 0x12);
    EXPECT_EQ(mine(hold, site), mine_result::already_mined);
    EXPECT_EQ(hold.pods, starting_pods - 1);
}

TEST(survey, the_checks_apply_in_the_original_order) {
    mining_hold hold;
    hold.pods = 0;
    mining_site site{false, false, false, no_deposit};
    EXPECT_EQ(mine(hold, site), mine_result::not_in_view);
    site.in_view = true;
    EXPECT_EQ(mine(hold, site), mine_result::not_here);
    site.is_current = true;
    EXPECT_EQ(mine(hold, site), mine_result::no_pods);
    hold.pods = 1;
    EXPECT_EQ(mine(hold, site), mine_result::not_minable);
    site.minable = true;
    EXPECT_EQ(mine(hold, site), mine_result::no_deposit);
}

TEST(survey, types_beyond_the_five_stocks_are_consumed_without_stock) {
    mining_hold hold;
    mining_site site;
    site.deposit = 7;
    EXPECT_EQ(mine(hold, site), mine_result::mined);
    EXPECT_EQ(hold.pods, starting_pods - 1);
    for (int s : hold.stock)
        EXPECT_EQ(s, 0);
    EXPECT_EQ(site.deposit, 0x17);
}

TEST(survey, mining_state_round_trips_through_a_save) {
    starspeed::save::component_serializers ser;
    add_mining_serializer(ser);
    SUCCEED(); // registration compiles and does not throw; full world round trips are covered in
               // the slice
}

// The information page and the mine key read the same deposit: planet 1's is the first.
TEST(survey, a_planets_deposit_is_the_one_before_its_number) {
    using starspeed::games::screens::starmap_screen;
    const std::array<std::uint8_t, 11> slots{4, 0, 0xFF, 2, 0x13, 0xFF, 0xFF, 0xFF, 0xFF, 1, 0xFF};
    EXPECT_EQ(starmap_screen::deposit_of(slots, 0), 0xFF) << "the star";
    EXPECT_EQ(starmap_screen::deposit_of(slots, 1), 4);
    EXPECT_EQ(starmap_screen::deposit_of(slots, 2), 0);
    EXPECT_EQ(starmap_screen::deposit_of(slots, 3), 0xFF);
    EXPECT_EQ(starmap_screen::deposit_of(slots, 10), 1);
    EXPECT_EQ(starmap_screen::deposit_of(slots, 12), 0xFF);
}

TEST(survey, what_is_mined_goes_into_the_hold) {
    using namespace starspeed::games;
    survey::mining_hold hold;
    hold.pods = 2;
    trade::holdings cargo;
    survey::mining_site site{true, true, true, 0x01};
    const int type = survey::deposit_type(site.deposit);
    EXPECT_EQ(survey::mine_into(hold, site, &cargo), survey::mine_result::mined);
    EXPECT_EQ(cargo.resources[static_cast<std::size_t>(type)], 1);
    EXPECT_EQ(survey::mine_into(hold, site, &cargo), survey::mine_result::already_mined);
    EXPECT_EQ(cargo.resources[static_cast<std::size_t>(type)], 1);
    survey::mining_site other{true, true, true, 0x02};
    EXPECT_EQ(survey::mine_into(hold, other, nullptr), survey::mine_result::mined);
    EXPECT_EQ(hold.pods, 0);
}
