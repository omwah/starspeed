#include "assets/game_data.h"

#include <gtest/gtest.h>

using starspeed::test::split_data_list;

TEST(test_data_list, splits_as_the_systems_search_paths_do) {
#ifdef _WIN32
    const auto dirs = split_data_list("C:\\games\\one;;D:\\two");
    ASSERT_EQ(dirs.size(), 2u);
    EXPECT_EQ(dirs[0].string(), "C:\\games\\one");
    EXPECT_EQ(dirs[1].string(), "D:\\two");
#else
    const auto dirs = split_data_list("/games/one::/two");
    ASSERT_EQ(dirs.size(), 2u);
    EXPECT_EQ(dirs[0].string(), "/games/one");
    EXPECT_EQ(dirs[1].string(), "/two");
#endif
    EXPECT_TRUE(split_data_list("").empty());
}
